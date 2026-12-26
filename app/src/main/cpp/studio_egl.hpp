// Ligação do desenho na GPU ao Android: cria o contexto OpenGL ES 3 e a superfície da janela. Só EGL; quem desenha é studio_gpu.hpp.
#pragma once
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <android/native_window.h>

#include <cstring>
#include <string>

#include "studio_gpu.hpp"

namespace studio::gpu {

class Egl {
public:
    /** Contexto ativo (ainda sem janela). false = esta GPU não se usa. */
    bool start() {
        display_ = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        if (display_ == EGL_NO_DISPLAY || !eglInitialize(display_, nullptr, nullptr)) return false;
        const EGLint want[] = {EGL_RENDERABLE_TYPE, 0x0040 /* ES3 */, EGL_SURFACE_TYPE, EGL_WINDOW_BIT | EGL_PBUFFER_BIT,
                               EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_NONE};
        EGLint n = 0;
        if (!eglChooseConfig(display_, want, &config_, 1, &n) || n < 1) return false;
        const EGLint es3[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
        context_ = eglCreateContext(display_, config_, EGL_NO_CONTEXT, es3);
        const EGLint one[] = {EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE};
        idle_ = eglCreatePbufferSurface(display_, config_, one);
        return context_ != EGL_NO_CONTEXT && idle_ != EGL_NO_SURFACE && eglMakeCurrent(display_, idle_, idle_, context_);
    }
    /** As funções de MSAA resolvido na GPU, se este aparelho as tem. */
    Msaa msaa() const {
        Msaa m;
        const GLubyte* e = glGetString(GL_EXTENSIONS);
        if (e && std::strstr(reinterpret_cast<const char*>(e), "GL_EXT_multisampled_render_to_texture")) {
            m.texture2D = reinterpret_cast<decltype(m.texture2D)>(eglGetProcAddress("glFramebufferTexture2DMultisampleEXT"));
            m.renderbufferStorage = reinterpret_cast<decltype(m.renderbufferStorage)>(eglGetProcAddress("glRenderbufferStorageMultisampleEXT"));
            if (!m.texture2D || !m.renderbufferStorage) m = Msaa{};
        }
        return m;
    }
    static std::string name() {
        const GLubyte* r = glGetString(GL_RENDERER);
        return r ? reinterpret_cast<const char*>(r) : "?";
    }
    bool attach(ANativeWindow* window) {
        detach();
        EGLint format = 0;
        eglGetConfigAttrib(display_, config_, EGL_NATIVE_VISUAL_ID, &format);
        ANativeWindow_setBuffersGeometry(window, 0, 0, format);
        surface_ = eglCreateWindowSurface(display_, config_, window, nullptr);
        return surface_ != EGL_NO_SURFACE && eglMakeCurrent(display_, surface_, surface_, context_);
    }
    void detach() {
        if (surface_ == EGL_NO_SURFACE) return;
        eglMakeCurrent(display_, idle_, idle_, context_);
        eglDestroySurface(display_, surface_);
        surface_ = EGL_NO_SURFACE;
    }
    bool attached() const { return surface_ != EGL_NO_SURFACE; }
    bool swap() { return eglSwapBuffers(display_, surface_) == EGL_TRUE; }
    void stop() {
        if (display_ == EGL_NO_DISPLAY) return;
        eglMakeCurrent(display_, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (surface_ != EGL_NO_SURFACE) eglDestroySurface(display_, surface_);
        if (idle_ != EGL_NO_SURFACE) eglDestroySurface(display_, idle_);
        if (context_ != EGL_NO_CONTEXT) eglDestroyContext(display_, context_);
        eglTerminate(display_);
        display_ = EGL_NO_DISPLAY;
        surface_ = idle_ = EGL_NO_SURFACE;
        context_ = EGL_NO_CONTEXT;
    }

private:
    EGLDisplay display_ = EGL_NO_DISPLAY;
    EGLConfig config_ = nullptr;
    EGLContext context_ = EGL_NO_CONTEXT;
    EGLSurface surface_ = EGL_NO_SURFACE, idle_ = EGL_NO_SURFACE;
};

}  // namespace studio::gpu
