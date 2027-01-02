#include "HwContext.h"

#include <QOpenGLExtraFunctions>
#include <QSurfaceFormat>

bool HwContext::create(int major, int minor)
{
    if (m_context)
        return true;

    QSurfaceFormat format;
    format.setRenderableType(QSurfaceFormat::OpenGL);
    format.setProfile(QSurfaceFormat::CoreProfile);
    format.setVersion(major, minor);

    auto context = std::make_unique<QOpenGLContext>();
    context->setFormat(format);
    if (!context->create() || context->format().version() < qMakePair(major, minor))
        return false;

    // OpenGL always needs a surface, even if nothing is shown on it
    auto surface = std::make_unique<QOffscreenSurface>();
    surface->setFormat(context->format());
    surface->create();
    if (!surface->isValid() || !context->makeCurrent(surface.get()))
        return false;

    m_surface = std::move(surface);
    m_context = std::move(context);
    return true;
}

bool HwContext::makeCurrent()
{
    return m_context && m_context->makeCurrent(m_surface.get());
}

bool HwContext::resize(const QSize &size)
{
    if (!makeCurrent())
        return false;
    m_fbo = std::make_unique<QOpenGLFramebufferObject>(
        size, QOpenGLFramebufferObject::CombinedDepthStencil);
    return m_fbo->isValid();
}

void HwContext::destroy()
{
    makeCurrent();   // OpenGL objects must be freed inside their own context
    if (m_context && m_pixelBuffers[0])
        m_context->extraFunctions()->glDeleteBuffers(2, m_pixelBuffers);
    m_pixelBuffers[0] = m_pixelBuffers[1] = 0;
    m_pixelSizes[0] = m_pixelSizes[1] = QSize();
    m_next = 0;
    m_fbo.reset();
    if (m_context)
        m_context->doneCurrent();
    m_context.reset();
    m_surface.reset();
}

QFunctionPointer HwContext::procAddress(const char *name) const
{
    return m_context ? m_context->getProcAddress(name) : nullptr;
}

QImage HwContext::readFrame(int width, int height)
{
    if (!m_fbo || width <= 0 || height <= 0
        || width > m_fbo->width() || height > m_fbo->height() || !makeCurrent())
        return QImage();

    QOpenGLExtraFunctions *gl = m_context->extraFunctions();
    if (!m_pixelBuffers[0])
        gl->glGenBuffers(2, m_pixelBuffers);

    // The core remembers what it left bound, so put it back afterwards
    GLint previousFramebuffer = 0, previousBuffer = 0;
    gl->glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &previousFramebuffer);
    gl->glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &previousBuffer);

    // 1. Ask for this picture. With a pixel buffer bound, glReadPixels writes
    // into it and returns at once, without waiting for the drawing to finish
    gl->glBindFramebuffer(GL_READ_FRAMEBUFFER, m_fbo->handle());
    gl->glBindBuffer(GL_PIXEL_PACK_BUFFER, m_pixelBuffers[m_next]);
    gl->glBufferData(GL_PIXEL_PACK_BUFFER, qsizetype(width) * height * 4, nullptr, GL_STREAM_READ);
    gl->glPixelStorei(GL_PACK_ALIGNMENT, 4);
    gl->glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    // GL_BGRA with bytes is exactly how Format_RGB32 sits in memory
    gl->glReadPixels(0, 0, width, height, 0x80E1 /* GL_BGRA */, GL_UNSIGNED_BYTE, nullptr);
    gl->glFlush();   // make the graphics card start now
    m_pixelSizes[m_next] = QSize(width, height);
    m_next = 1 - m_next;

    // 2. Collect the one asked for last time, which should be ready by now
    QImage image;
    const QSize size = m_pixelSizes[m_next];
    if (!size.isEmpty()) {
        gl->glBindBuffer(GL_PIXEL_PACK_BUFFER, m_pixelBuffers[m_next]);
        const qsizetype bytes = qsizetype(size.width()) * size.height() * 4;
        const auto *pixels = static_cast<const QRgb *>(
            gl->glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, bytes, GL_MAP_READ_BIT));
        if (pixels) {
            image = QImage(size, QImage::Format_RGB32);
            for (int y = 0; y < size.height(); ++y) {
                // OpenGL counts rows from the bottom
                const QRgb *from = pixels + qsizetype(size.height() - 1 - y) * size.width();
                auto *to = reinterpret_cast<QRgb *>(image.scanLine(y));
                // Format_RGB32 requires opaque pixels, and the core may leave any alpha
                for (int x = 0; x < size.width(); ++x)
                    to[x] = from[x] | 0xff000000;
            }
            gl->glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
        }
    }

    gl->glBindBuffer(GL_PIXEL_PACK_BUFFER, static_cast<GLuint>(previousBuffer));
    gl->glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(previousFramebuffer));
    return image;
}
