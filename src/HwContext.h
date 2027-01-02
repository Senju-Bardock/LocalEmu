#pragma once

#include <QImage>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>

#include <memory>

// A hidden OpenGL canvas for cores that draw with the graphics card.
// The core draws into a framebuffer of ours, and we copy each finished
// picture back to a QImage, so the window is painted as for any other core.
class HwContext
{
public:
    ~HwContext() { destroy(); }

    bool create(int major, int minor);   // false if the PC cannot give that version
    bool makeCurrent();                  // needed before the core touches OpenGL
    bool resize(const QSize &size);      // the framebuffer the core draws into
    void destroy();

    GLuint framebuffer() const { return m_fbo ? m_fbo->handle() : 0; }
    QFunctionPointer procAddress(const char *name) const;
    // Asks for the current picture and returns the one asked for last time,
    // so we do not wait for the graphics card. Null on the very first call
    QImage readFrame(int width, int height);

private:
    // Order matters: members are destroyed from last to first
    std::unique_ptr<QOffscreenSurface> m_surface;
    std::unique_ptr<QOpenGLContext> m_context;
    std::unique_ptr<QOpenGLFramebufferObject> m_fbo;

    // Two pixel buffers that take turns: one is being filled by the graphics
    // card while we read the other
    GLuint m_pixelBuffers[2] = {0, 0};
    QSize m_pixelSizes[2];   // picture waiting in each one, empty if none
    int m_next = 0;          // the buffer to fill now
};
