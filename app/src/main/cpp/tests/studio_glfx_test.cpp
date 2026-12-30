// Cada efeito do editor de vídeo, na placa e no processador: têm de dar a mesma imagem. Precisa de EGL (surfaceless).
#include <EGL/egl.h>
#include <cstdio>
#include <vector>

#include "studio_gleffects.hpp"
using namespace studio;

int main() {
    const EGLDisplay d = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    eglInitialize(d, nullptr, nullptr);
    const EGLint want[] = {EGL_RENDERABLE_TYPE, 0x40, EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_NONE}, version[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    EGLConfig config;
    EGLint n = 0;
    eglChooseConfig(d, want, &config, 1, &n);
    eglBindAPI(EGL_OPENGL_ES_API);
    const EGLContext c = eglCreateContext(d, n ? config : nullptr, EGL_NO_CONTEXT, version);
    if (!eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, c)) { std::printf("sem GPU\n"); return 1; }
    constexpr int W = 160, H = 100;
    std::vector<uint8_t> raw(W * H * 4);
    GLuint tex[2], fbo, vao;
    glGenTextures(2, tex); glGenFramebuffers(1, &fbo); glGenVertexArrays(1, &vao);
    gl::Grades grades;
    gl::Effects effects;
    int fails = grades.init() ? 0 : 1;
    for (int n = 0; n < fx::kKinds + 24; ++n) for (int turn = 0; turn < 2; ++turn) {
        const int k = n < fx::kKinds ? n : fx::kMasking, form = n < fx::kKinds ? 3 : n - fx::kKinds + 1;  // as últimas são todas as formas de uma máscara, certas e esbatidas
        fx::Where at;
        at.fill = !fx::kEntries[k].free && !turn;
        at.in.w = at.in.iw = W; at.in.h = at.in.ih = H;
        at.opacity = at.fill ? 0.8f : 1.f;
        if (turn) at.in.piece = Xform::around(W / 2.f, H / 2.f, 0.8f, 0.4f);
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
            const float r = std::hypot(x - W * 0.5f, y - H * 0.5f) / H, a = at.fill ? 0.8f : std::max(0.f, std::min(1.f, (0.33f - r) * 20.f));
            const float v[3] = {0.5f + 0.5f * std::sin(x * 0.11f + y * 0.03f), static_cast<float>(y) / H, 0.5f + 0.4f * std::cos(x * 0.05f - y * 0.09f)};
            for (int i = 0; i < 4; ++i) raw[static_cast<size_t>((y * W + x) * 4 + i)] = static_cast<uint8_t>((i < 3 ? v[i] * a : a) * 255.f + 0.5f);
        }
        for (int i = 0; i < 2; ++i) {
            glBindTexture(GL_TEXTURE_2D, tex[i]);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, i ? nullptr : raw.data());
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        }
        fx::Effect e = fx::fresh(k);
        std::vector<fx::Live> live = fx::liveOf({e}, 1.37, 0.f);
        if (k == fx::kCropping) live[0].more = {0.1f, 0.2f, 0.15f, 0.05f};
        if (k == fx::kMasking) { live[0].time = static_cast<float>(form > 12 ? form - 12 : form); live[0].size = static_cast<float>(form % 2); live[0].more = {0.1f, -0.05f, 0.4f, 0.3f, 0.5f, form > 12 ? 0.2f : 0.f}; }
        if (k == fx::kFolding) { const warp::Net n = warp::ready(turn ? 6 : 1); live[0].net.assign(n.begin(), n.end()); }
        std::vector<float> cpu(raw.begin(), raw.end());
        fx::apply(live, at, cpu, 0, 0, W, H, 255.f);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex[1], 0);
        glViewport(0, 0, W, H);
        glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT);
        glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        effects.draw(tex[0], live[0], at, W, H, 0.f, grades, vao);
        std::vector<uint8_t> gpu(raw.size());
        glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, gpu.data());
        double sum = 0; int far = 0;
        for (size_t i = 0; i < gpu.size(); ++i) { const float q = std::fabs(cpu[i] - static_cast<float>(gpu[i])); sum += q; far += q > 24.f; }
        const double mean = sum / static_cast<double>(gpu.size()), part = 100. * far / static_cast<double>(gpu.size());
        const bool bad = glGetError() != GL_NO_ERROR || mean > 3. || part > 1.5;
        if (bad) { std::printf("FALHA %s%s: média %.2f, longe %.2f%%\n", fx::kEntries[k].name, turn ? " (rodado)" : "", mean, part); ++fails; }
    }
    effects.release(); grades.release();
    std::printf(fails ? "%d falhas\n" : "studio_glfx_test OK\n", fails);
    return fails ? 1 : 0;
}
