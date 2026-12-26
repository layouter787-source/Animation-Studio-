// Pergunta à GPU do aparelho o que sabe fazer (versão do OpenGL ES e amostras de anti-aliasing), num contexto EGL à parte que
// se cria e destrói: não toca na janela. Serve para escolher como desenhar os traços na GPU em cada telemóvel.
#pragma once
#include <EGL/egl.h>
#include <GLES3/gl3.h>

#include <cstring>
#include <string>

namespace studio::gpu {

struct Info {
    bool ok = false;
    std::string renderer, version;
    int samples = 0;       // máximo de amostras por píxel num alvo RGBA8
    bool onTile = false;   // GL_EXT_multisampled_render_to_texture: MSAA resolvido na própria GPU, quase de graça
};

inline Info query() {
    Info out;
    const EGLDisplay d = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (d == EGL_NO_DISPLAY || !eglInitialize(d, nullptr, nullptr)) return out;
    const EGLint want[] = {EGL_RENDERABLE_TYPE, 0x0040 /* ES3 */, EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_NONE};
    const EGLint size[] = {EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE};
    const EGLint es3[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    EGLConfig cfg = nullptr;
    EGLint n = 0;
    if (eglChooseConfig(d, want, &cfg, 1, &n) && n > 0) {
        const EGLSurface s = eglCreatePbufferSurface(d, cfg, size);
        const EGLContext c = eglCreateContext(d, cfg, EGL_NO_CONTEXT, es3);
        if (s != EGL_NO_SURFACE && c != EGL_NO_CONTEXT && eglMakeCurrent(d, s, s, c)) {
            auto text = [](GLenum name) {
                const GLubyte* t = glGetString(name);
                return std::string(t ? reinterpret_cast<const char*>(t) : "?");
            };
            out.renderer = text(GL_RENDERER);
            out.version = text(GL_VERSION);
            GLint count = 0, first = 0;
            glGetInternalformativ(GL_RENDERBUFFER, GL_RGBA8, GL_NUM_SAMPLE_COUNTS, 1, &count);
            if (count > 0) glGetInternalformativ(GL_RENDERBUFFER, GL_RGBA8, GL_SAMPLES, 1, &first);  // vêm do maior para o menor
            out.samples = first;
            out.onTile = text(GL_EXTENSIONS).find("GL_EXT_multisampled_render_to_texture") != std::string::npos;
            out.ok = true;
            eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        }
        if (c != EGL_NO_CONTEXT) eglDestroyContext(d, c);
        if (s != EGL_NO_SURFACE) eglDestroySurface(d, s);
    }
    eglTerminate(d);
    return out;
}

/** Uma linha curta para mostrar no ecrã. */
inline std::string describe(const Info& i) {
    if (!i.ok) return "GPU: não respondeu";
    std::string v = i.version;  // "OpenGL ES 3.2 v1.r38…" -> "ES 3.2"
    const size_t at = v.find("ES ");
    if (at != std::string::npos) v = v.substr(at, 6);
    return i.renderer + " · " + v + " · MSAA " + std::to_string(i.samples) + "x" + (i.onTile ? " · tile" : "");
}

}  // namespace studio::gpu
