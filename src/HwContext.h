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
    QImage readFrame(int width, int height);

private:
    // Order matters: members are destroyed from last to first
    std::unique_ptr<QOffscreenSurface> m_surface;
    std::unique_ptr<QOpenGLContext> m_context;
    std::unique_ptr<QOpenGLFramebufferObject> m_fbo;
};
