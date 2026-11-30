// Traço ao vivo na GPU (EGL + OpenGL ES 3). Antes, a cada movimento da caneta: o C++ refazia o traço inteiro na CPU, copiava-o
// para o Kotlin, criava um bitmap e o Compose redesenhava a folha. Agora o fio de execução da GPU recebe só os toques novos,
// carimba-os numa textura de cobertura (acumulada, como em studio_dabs.hpp) e apresenta-a por cima da folha:
//  - A: cobertura dos toques já estáveis (só se acrescenta);
//  - B: A mais os toques da ponta, que ainda mudam com a suavização (refaz-se a cada imagem, copiando A);
//  - apresentação: grão do papel (a mesma fórmula do C++ da CPU), cor e vista (zoom/rotação) num só passo de shader.
// A matemática é a de studio_dabs.hpp (máscara do toque, composição a' = a + (1 - a) * x, grão uma só vez no fim).
// Se o EGL ou os shaders falham, ready() fica falso e o Kotlin continua a desenhar pelo caminho antigo.
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <android/log.h>
#include <android/native_window.h>
#include <android/native_window_jni.h>
#include <jni.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "studio_dabs.hpp"

#ifndef EGL_OPENGL_ES3_BIT
#define EGL_OPENGL_ES3_BIT 0x00000040
#endif

#define GL_TAG "StudioGL"
#define GLOGE(...) __android_log_print(ANDROID_LOG_ERROR, GL_TAG, __VA_ARGS__)

namespace {

const char* kDabVs = R"(#version 300 es
precision highp float;
layout(location = 0) in vec2 corner;
layout(location = 1) in vec4 d0;
layout(location = 2) in float d1;
uniform vec2 sheet;
out vec2 vLocal;
out float vR;
out float vA;
void main() {
    float r = d0.z * 0.5;
    float m = r + 1.5;
    float c = cos(d0.w), s = sin(d0.w);
    vec2 l = corner * m;
    vec2 p = d0.xy + vec2(c * l.x - s * l.y, s * l.x + c * l.y);
    vLocal = l;
    vR = r;
    vA = d1;
    gl_Position = vec4(p.x / sheet.x * 2.0 - 1.0, p.y / sheet.y * 2.0 - 1.0, 0.0, 1.0);
}
)";

const char* kDabFs = R"(#version 300 es
precision highp float;
in vec2 vLocal;
in float vR;
in float vA;
uniform int kind;
uniform float hd;
uniform float flow;
uniform float k;
uniform sampler2D strand;
out vec4 o;
float sm(float x) { x = clamp(x, 0.0, 1.0); return x * x * (3.0 - 2.0 * x); }
void main() {
    float dist = length(vLocal);
    float edge = clamp((vR - dist) * k + 0.5, 0.0, 1.0);
    float u = dist / max(vR, 1e-4);
    float a;
    if (kind == 1) {
        float mask = u >= 1.0 ? 0.0 : sm((1.0 - u) / 0.3);
        float v = clamp(vLocal.y / (2.0 * vR) * 64.0 + 31.5, 0.0, 62.999);
        float st = texture(strand, vec2((v + 0.5) / 64.0, 0.5)).r;
        a = flow * mask * st;
    } else {
        float mask = u >= 1.0 ? 0.0 : (u <= hd ? 1.0 : sm((1.0 - u) / max(1.0 - hd, 1e-4)));
        a = flow * vA * mask * edge;
    }
    if (a <= 0.0) discard;
    o = vec4(a, 0.0, 0.0, 1.0);
}
)";

const char* kResVs = R"(#version 300 es
precision highp float;
layout(location = 0) in vec2 corner;
uniform vec2 sheet;
uniform vec3 m0;
uniform vec3 m1;
uniform vec2 vp;
out vec2 vS;
void main() {
    vec2 s = corner * sheet;
    vec2 sc = vec2(m0.x * s.x + m0.y * s.y + m0.z, m1.x * s.x + m1.y * s.y + m1.z);
    vS = s;
    gl_Position = vec4(sc.x / vp.x * 2.0 - 1.0, 1.0 - sc.y / vp.y * 2.0, 0.0, 1.0);
}
)";

const char* kResFs = R"(#version 300 es
precision highp float;
in vec2 vS;
uniform sampler2D acc;
uniform sampler2D tooth;
uniform vec2 sheet;
uniform vec3 col;
uniform float alphaMul;
uniform float g;
uniform int useTooth;
out vec4 o;
float sm(float x) { x = clamp(x, 0.0, 1.0); return x * x * (3.0 - 2.0 * x); }
float deposit(float c, float gg, float t) {
    float ge = gg * (0.2 + 0.8 * (1.0 - c));
    float x = (0.8 * c + t - 0.45 - 0.55 * ge) / 0.45;
    return min(1.0, (0.35 + 0.65 * c) * sm(x));
}
void main() {
    float c = texture(acc, vS / sheet).r;
    if (c <= 0.0) discard;
    float a = c;
    if (useTooth == 1) {
        ivec2 ti = ivec2(mod(floor(vS), 256.0));
        float t = 1.0 - texelFetch(tooth, ti, 0).r;
        a = deposit(c, g, t);
    }
    a *= alphaMul;
    o = vec4(col * a, a);
}
)";

GLuint compile(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetShaderInfoLog(s, sizeof(log), nullptr, log);
        GLOGE("shader: %s", log);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

GLuint program(const char* vs, const char* fs) {
    GLuint v = compile(GL_VERTEX_SHADER, vs), f = compile(GL_FRAGMENT_SHADER, fs);
    if (!v || !f) return 0;
    GLuint p = glCreateProgram();
    glAttachShader(p, v);
    glAttachShader(p, f);
    glLinkProgram(p);
    glDeleteShader(v);
    glDeleteShader(f);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetProgramInfoLog(p, sizeof(log), nullptr, log);
        GLOGE("link: %s", log);
        glDeleteProgram(p);
        return 0;
    }
    return p;
}

using Floats = std::shared_ptr<std::vector<float>>;

struct Gl {
    std::thread th;
    std::mutex mu;
    std::condition_variable cv;
    std::deque<std::function<void()>> q;
    bool quit = false;
    std::atomic<bool> ready{false};

    // Só o fio de execução da GPU mexe no que está abaixo.
    EGLDisplay dpy = EGL_NO_DISPLAY;
    EGLContext ctx = EGL_NO_CONTEXT;
    EGLSurface surf = EGL_NO_SURFACE;
    EGLConfig cfg = nullptr;
    ANativeWindow* win = nullptr;
    bool glInit = false, glBad = false;
    int vw = 0, vh = 0;
    float sw = 0.f, sh = 0.f, k = 1.f;
    int aw = 0, ah = 0;
    GLuint progDab = 0, progRes = 0, vaoDab = 0, vaoRes = 0, vboQuad = 0, vboUnit = 0, vboInst = 0;
    GLuint texA = 0, texB = 0, fboA = 0, fboB = 0, texTooth = 0, texStrand = 0;
    GLint accInternal = GL_R8;
    GLenum accFormat = GL_RED, accType = GL_UNSIGNED_BYTE;
    float m[6] = {1.f, 0.f, 0.f, 1.f, 0.f, 0.f};
    bool active = false, dirty = false;
    int kind = 0;
    float col[3] = {0.f, 0.f, 0.f}, alphaMul = 1.f, hd = 0.5f, flow = 1.f, grain = 0.f;
    bool useTooth = false;
    std::vector<float> tail;
    int tailN = 0;

    Gl() { th = std::thread([this] { run(); }); }

    ~Gl() {
        {
            std::lock_guard<std::mutex> lk(mu);
            quit = true;
        }
        cv.notify_all();
        if (th.joinable()) th.join();
    }

    void post(std::function<void()> f) {
        {
            std::lock_guard<std::mutex> lk(mu);
            q.push_back(std::move(f));
        }
        cv.notify_one();
    }

    // Espera que o fio da GPU acabe [f] (para soltar a superfície antes de o Android a libertar).
    void postSync(std::function<void()> f) {
        std::mutex m2;
        std::condition_variable c2;
        bool done = false;
        post([&] {
            f();
            std::lock_guard<std::mutex> lk(m2);
            done = true;
            c2.notify_all();
        });
        std::unique_lock<std::mutex> lk(m2);
        c2.wait_for(lk, std::chrono::milliseconds(1500), [&] { return done; });
    }

    void run() {
        for (;;) {
            std::deque<std::function<void()>> local;
            {
                std::unique_lock<std::mutex> lk(mu);
                cv.wait(lk, [&] { return quit || !q.empty(); });
                if (quit && q.empty()) break;
                local.swap(q);
            }
            for (auto& f : local) f();
            if (dirty) { dirty = false; draw(); }
        }
        teardown();
    }

    // ---------------------------------------------------------------- EGL / recursos

    bool ensureContext() {
        if (ctx != EGL_NO_CONTEXT) return true;
        dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        if (dpy == EGL_NO_DISPLAY || !eglInitialize(dpy, nullptr, nullptr)) { GLOGE("eglInitialize"); return false; }
        const EGLint ca[] = {EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
                             EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_NONE};
        EGLint n = 0;
        if (!eglChooseConfig(dpy, ca, &cfg, 1, &n) || n < 1) { GLOGE("eglChooseConfig"); return false; }
        const EGLint xa[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
        ctx = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, xa);
        if (ctx == EGL_NO_CONTEXT) { GLOGE("eglCreateContext"); return false; }
        return true;
    }

    void dropSurface() {
        if (dpy != EGL_NO_DISPLAY) eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (surf != EGL_NO_SURFACE) { eglDestroySurface(dpy, surf); surf = EGL_NO_SURFACE; }
        if (win) { ANativeWindow_release(win); win = nullptr; }
        ready = false;
    }

    void setSurface(ANativeWindow* w, int width, int height) {
        dropSurface();
        if (!w) return;
        win = w;
        vw = width;
        vh = height;
        if (glBad || !ensureContext()) { glBad = true; return; }
        surf = eglCreateWindowSurface(dpy, cfg, win, nullptr);
        if (surf == EGL_NO_SURFACE) { GLOGE("eglCreateWindowSurface"); glBad = true; return; }
        if (!eglMakeCurrent(dpy, surf, surf, ctx)) { GLOGE("eglMakeCurrent"); glBad = true; return; }
        if (!glInit && !initGl()) { glBad = true; return; }
        glClearColor(0.f, 0.f, 0.f, 0.f);
        glClear(GL_COLOR_BUFFER_BIT);
        eglSwapBuffers(dpy, surf);
        ready = true;
    }

    bool initGl() {
        progDab = program(kDabVs, kDabFs);
        progRes = program(kResVs, kResFs);
        if (!progDab || !progRes) return false;
        const float quad[] = {-1.f, -1.f, 1.f, -1.f, -1.f, 1.f, 1.f, 1.f};
        const float unit[] = {0.f, 0.f, 1.f, 0.f, 0.f, 1.f, 1.f, 1.f};
        glGenBuffers(1, &vboQuad);
        glBindBuffer(GL_ARRAY_BUFFER, vboQuad);
        glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
        glGenBuffers(1, &vboUnit);
        glBindBuffer(GL_ARRAY_BUFFER, vboUnit);
        glBufferData(GL_ARRAY_BUFFER, sizeof(unit), unit, GL_STATIC_DRAW);
        glGenBuffers(1, &vboInst);
        glGenVertexArrays(1, &vaoDab);
        glBindVertexArray(vaoDab);
        glBindBuffer(GL_ARRAY_BUFFER, vboQuad);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
        glBindBuffer(GL_ARRAY_BUFFER, vboInst);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, studio::dabs::kStride * 4, nullptr);
        glVertexAttribDivisor(1, 1);
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, studio::dabs::kStride * 4, reinterpret_cast<void*>(16));
        glVertexAttribDivisor(2, 1);
        glGenVertexArrays(1, &vaoRes);
        glBindVertexArray(vaoRes);
        glBindBuffer(GL_ARRAY_BUFFER, vboUnit);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
        glBindVertexArray(0);

        glGenTextures(1, &texTooth);
        glBindTexture(GL_TEXTURE_2D, texTooth);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glGenTextures(1, &texStrand);
        glBindTexture(GL_TEXTURE_2D, texStrand);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        {  // valores iniciais (substituídos em cada traço)
            std::vector<uint8_t> z(256 * 256, 0);
            glBindTexture(GL_TEXTURE_2D, texTooth);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, 256, 256, 0, GL_RED, GL_UNSIGNED_BYTE, z.data());
            glBindTexture(GL_TEXTURE_2D, texStrand);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, 64, 1, 0, GL_RED, GL_UNSIGNED_BYTE, z.data());
        }
        glInit = true;
        return true;
    }

    GLuint makeAcc(GLint internal, GLenum fmt, GLenum type, GLuint* fbo) {
        GLuint t = 0;
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, internal, aw, ah, 0, fmt, type, nullptr);
        glGenFramebuffers(1, fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, *fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0);
        return t;
    }

    void freeAcc() {
        if (fboA) { glDeleteFramebuffers(1, &fboA); fboA = 0; }
        if (fboB) { glDeleteFramebuffers(1, &fboB); fboB = 0; }
        if (texA) { glDeleteTextures(1, &texA); texA = 0; }
        if (texB) { glDeleteTextures(1, &texB); texB = 0; }
    }

    // Texturas de cobertura do tamanho da folha (até 2048 px de lado). Meia precisão se a GPU deixa desenhar nela
    // (os toques de pouca opacidade somam-se sem se perderem em 8 bits); senão 8 bits.
    bool ensureAcc() {
        if (sw <= 0.f || sh <= 0.f) return false;
        const float nk = std::min(1.f, 2048.f / std::max(sw, sh));
        const int naw = std::max(1, static_cast<int>(std::ceil(sw * nk))), nah = std::max(1, static_cast<int>(std::ceil(sh * nk)));
        if (texA && naw == aw && nah == ah) return true;
        freeAcc();
        k = nk;
        aw = naw;
        ah = nah;
        GLuint f1 = 0;
        texA = makeAcc(GL_R16F, GL_RED, GL_HALF_FLOAT, &f1);
        fboA = f1;
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) {
            accInternal = GL_R16F; accFormat = GL_RED; accType = GL_HALF_FLOAT;
        } else {
            freeAcc();
            texA = makeAcc(GL_R8, GL_RED, GL_UNSIGNED_BYTE, &f1);
            fboA = f1;
            accInternal = GL_R8; accFormat = GL_RED; accType = GL_UNSIGNED_BYTE;
            if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) { GLOGE("fbo A"); return false; }
        }
        GLuint f2 = 0;
        texB = makeAcc(accInternal, accFormat, accType, &f2);
        fboB = f2;
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) { GLOGE("fbo B"); return false; }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return true;
    }

    void clearFbo(GLuint fbo) {
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        const float z[4] = {0.f, 0.f, 0.f, 0.f};
        glClearBufferfv(GL_COLOR, 0, z);
    }

    // ---------------------------------------------------------------- comandos (fio da GPU)

    void doSheet(float w, float h) {
        sw = w;
        sh = h;
        if (glInit && eglGetCurrentContext() != EGL_NO_CONTEXT) ensureAcc();
    }

    void doBegin(const float* c3, float alpha, int knd, float hardness, float fl, float bristle, int variant, float gr, const Floats& tex) {
        if (!ready || !ensureAcc()) return;
        col[0] = c3[0]; col[1] = c3[1]; col[2] = c3[2];
        alphaMul = alpha;
        kind = knd;
        hd = std::min(1.f, std::max(0.f, std::round(hardness * 20.f) / 20.f));
        flow = fl;
        grain = std::min(1.f, std::max(0.f, std::round(gr * 20.f) / 20.f));
        useTooth = grain > 0.f && tex && tex->size() >= 256 * 256;
        if (useTooth) {
            std::vector<float> t = studio::dabs::detail::tooth(tex->data());
            std::vector<uint8_t> b(t.size());
            for (size_t i = 0; i < t.size(); ++i) b[i] = static_cast<uint8_t>(std::lround(std::min(1.f, std::max(0.f, t[i])) * 255.f));
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glBindTexture(GL_TEXTURE_2D, texTooth);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, 256, 256, 0, GL_RED, GL_UNSIGNED_BYTE, b.data());
        }
        if (kind == 1) {
            std::vector<float> s = studio::dabs::detail::strands(variant, std::round(bristle * 20.f) / 20.f);
            std::vector<uint8_t> b(64, 255);
            for (size_t i = 0; i < s.size() && i < 64; ++i) b[i] = static_cast<uint8_t>(std::lround(std::min(1.f, std::max(0.f, s[i])) * 255.f));
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glBindTexture(GL_TEXTURE_2D, texStrand);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, 64, 1, 0, GL_RED, GL_UNSIGNED_BYTE, b.data());
        }
        clearFbo(fboA);
        clearFbo(fboB);
        tail.clear();
        tailN = 0;
        active = true;
        dirty = true;
    }

    void stamp(GLuint fbo, const float* d, int n) {
        if (n <= 0) return;
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glViewport(0, 0, aw, ah);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glEnable(GL_BLEND);
        glBlendEquation(GL_FUNC_ADD);
        glBlendFunc(GL_ONE_MINUS_DST_COLOR, GL_ONE);  // x' = x + (1 - x) * a
        glUseProgram(progDab);
        glUniform2f(glGetUniformLocation(progDab, "sheet"), sw, sh);
        glUniform1i(glGetUniformLocation(progDab, "kind"), kind);
        glUniform1f(glGetUniformLocation(progDab, "hd"), hd);
        glUniform1f(glGetUniformLocation(progDab, "flow"), flow);
        glUniform1f(glGetUniformLocation(progDab, "k"), k);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, texStrand);
        glUniform1i(glGetUniformLocation(progDab, "strand"), 1);
        glBindVertexArray(vaoDab);
        glBindBuffer(GL_ARRAY_BUFFER, vboInst);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(n) * studio::dabs::kStride * 4, d, GL_STREAM_DRAW);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, n);
        glBindVertexArray(0);
        glActiveTexture(GL_TEXTURE0);
        glDisable(GL_BLEND);
    }

    void doDabs(const Floats& stable, int ns, const Floats& tl, int nt) {
        if (!ready || !active || !texA) return;
        if (ns > 0 && stable) stamp(fboA, stable->data(), ns);
        tail.clear();
        tailN = 0;
        if (nt > 0 && tl) { tail.assign(tl->begin(), tl->begin() + static_cast<size_t>(nt) * studio::dabs::kStride); tailN = nt; }
        dirty = true;
    }

    void doView(const float* v) {
        for (int i = 0; i < 6; ++i) m[i] = v[i];
        dirty = true;
    }

    void doEnd() {
        active = false;
        tail.clear();
        tailN = 0;
        dirty = true;
    }

    // ---------------------------------------------------------------- imagem

    void draw() {
        if (!ready || surf == EGL_NO_SURFACE) return;
        GLuint show = texA;
        if (active && texA && tailN > 0) {
            // B = A + toques da ponta.
            glBindFramebuffer(GL_READ_FRAMEBUFFER, fboA);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fboB);
            glBlitFramebuffer(0, 0, aw, ah, 0, 0, aw, ah, GL_COLOR_BUFFER_BIT, GL_NEAREST);
            stamp(fboB, tail.data(), tailN);
            show = texB;
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, vw, vh);
        glDisable(GL_SCISSOR_TEST);
        glClearColor(0.f, 0.f, 0.f, 0.f);
        glClear(GL_COLOR_BUFFER_BIT);
        if (active && show) {
            glDisable(GL_BLEND);
            glUseProgram(progRes);
            glUniform2f(glGetUniformLocation(progRes, "sheet"), sw, sh);
            glUniform3f(glGetUniformLocation(progRes, "m0"), m[0], m[2], m[4]);
            glUniform3f(glGetUniformLocation(progRes, "m1"), m[1], m[3], m[5]);
            glUniform2f(glGetUniformLocation(progRes, "vp"), static_cast<float>(vw), static_cast<float>(vh));
            glUniform3f(glGetUniformLocation(progRes, "col"), col[0], col[1], col[2]);
            glUniform1f(glGetUniformLocation(progRes, "alphaMul"), alphaMul);
            glUniform1f(glGetUniformLocation(progRes, "g"), grain);
            glUniform1i(glGetUniformLocation(progRes, "useTooth"), useTooth ? 1 : 0);
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, show);
            glUniform1i(glGetUniformLocation(progRes, "acc"), 0);
            glActiveTexture(GL_TEXTURE2);
            glBindTexture(GL_TEXTURE_2D, texTooth);
            glUniform1i(glGetUniformLocation(progRes, "tooth"), 2);
            glBindVertexArray(vaoRes);
            glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
            glBindVertexArray(0);
            glActiveTexture(GL_TEXTURE0);
        }
        eglSwapBuffers(dpy, surf);
    }

    void teardown() {
        if (ctx != EGL_NO_CONTEXT && surf != EGL_NO_SURFACE) eglMakeCurrent(dpy, surf, surf, ctx);
        dropSurface();
        if (dpy != EGL_NO_DISPLAY) {
            if (ctx != EGL_NO_CONTEXT) eglDestroyContext(dpy, ctx);
            eglTerminate(dpy);
        }
        ctx = EGL_NO_CONTEXT;
        dpy = EGL_NO_DISPLAY;
    }
};

Floats copyFloats(JNIEnv* env, jfloatArray a, jint count) {
    auto v = std::make_shared<std::vector<float>>();
    if (a != nullptr && count > 0) {
        const jint len = env->GetArrayLength(a);
        const jint n = std::min(len, count);
        v->resize(static_cast<size_t>(n));
        env->GetFloatArrayRegion(a, 0, n, v->data());
    }
    return v;
}

}  // namespace

extern "C" {

JNIEXPORT jlong JNICALL Java_com_animationstudio_ui_GpuInkNative_nCreate(JNIEnv*, jclass) {
    return reinterpret_cast<jlong>(new Gl());
}

JNIEXPORT void JNICALL Java_com_animationstudio_ui_GpuInkNative_nDestroy(JNIEnv*, jclass, jlong h) {
    delete reinterpret_cast<Gl*>(h);
}

JNIEXPORT jboolean JNICALL Java_com_animationstudio_ui_GpuInkNative_nReady(JNIEnv*, jclass, jlong h) {
    return h != 0 && reinterpret_cast<Gl*>(h)->ready.load() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_com_animationstudio_ui_GpuInkNative_nSurface(JNIEnv* env, jclass, jlong h, jobject surface, jint w, jint hgt) {
    Gl* g = reinterpret_cast<Gl*>(h);
    if (!g) return;
    ANativeWindow* win = surface ? ANativeWindow_fromSurface(env, surface) : nullptr;
    if (win) g->post([g, win, w, hgt] { g->setSurface(win, w, hgt); });
    else g->postSync([g] { g->setSurface(nullptr, 0, 0); });  // espera: o Android liberta a superfície logo a seguir
}

JNIEXPORT void JNICALL Java_com_animationstudio_ui_GpuInkNative_nSheet(JNIEnv*, jclass, jlong h, jfloat w, jfloat hgt) {
    Gl* g = reinterpret_cast<Gl*>(h);
    if (g) g->post([g, w, hgt] { g->doSheet(w, hgt); });
}

JNIEXPORT void JNICALL Java_com_animationstudio_ui_GpuInkNative_nView(JNIEnv*, jclass, jlong h, jfloat a, jfloat b, jfloat c, jfloat d, jfloat tx, jfloat ty) {
    Gl* g = reinterpret_cast<Gl*>(h);
    if (!g) return;
    const float v[6] = {a, b, c, d, tx, ty};
    g->post([g, v] { g->doView(v); });
}

JNIEXPORT void JNICALL Java_com_animationstudio_ui_GpuInkNative_nBegin(JNIEnv* env, jclass, jlong h, jfloat r, jfloat gr, jfloat b, jfloat alpha, jint kind,
                                                                        jfloat hardness, jfloat flow, jfloat bristle, jint variant, jfloat grain,
                                                                        jfloatArray tex) {
    Gl* g = reinterpret_cast<Gl*>(h);
    if (!g) return;
    Floats t = tex != nullptr && grain > 0.f ? copyFloats(env, tex, 256 * 256) : Floats();
    const float c3[3] = {r, gr, b};
    g->post([=] { g->doBegin(c3, alpha, kind, hardness, flow, bristle, variant, grain, t); });
}

JNIEXPORT void JNICALL Java_com_animationstudio_ui_GpuInkNative_nDabs(JNIEnv* env, jclass, jlong h, jfloatArray stable, jint ns, jfloatArray tail, jint nt) {
    Gl* g = reinterpret_cast<Gl*>(h);
    if (!g) return;
    Floats s = copyFloats(env, stable, ns * studio::dabs::kStride), t = copyFloats(env, tail, nt * studio::dabs::kStride);
    g->post([=] { g->doDabs(s, ns, t, nt); });
}

JNIEXPORT void JNICALL Java_com_animationstudio_ui_GpuInkNative_nEnd(JNIEnv*, jclass, jlong h) {
    Gl* g = reinterpret_cast<Gl*>(h);
    if (g) g->post([g] { g->doEnd(); });
}

}  // extern "C"
