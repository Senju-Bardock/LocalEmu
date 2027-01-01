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
    makeCurrent();   // the framebuffer must be freed inside its own context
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

    QImage image(width, height, QImage::Format_RGB32);
    QOpenGLExtraFunctions *gl = m_context->extraFunctions();

    // The core remembers what it left bound, so put it back afterwards
    GLint previousFramebuffer = 0;
    gl->glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &previousFramebuffer);
    gl->glBindFramebuffer(GL_READ_FRAMEBUFFER, m_fbo->handle());
    gl->glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    gl->glPixelStorei(GL_PACK_ALIGNMENT, 4);
    gl->glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    // GL_BGRA with bytes is exactly how Format_RGB32 sits in memory
    gl->glReadPixels(0, 0, width, height, 0x80E1 /* GL_BGRA */, GL_UNSIGNED_BYTE, image.bits());
    gl->glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(previousFramebuffer));

    // Format_RGB32 requires opaque pixels, and the core may leave any alpha
    for (int y = 0; y < height; ++y) {
        auto *line = reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x = 0; x < width; ++x)
            line[x] |= 0xff000000;
    }
    // OpenGL counts rows from the bottom
    return image.mirrored();
}
