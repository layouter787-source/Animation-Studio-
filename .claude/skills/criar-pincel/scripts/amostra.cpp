// Folha de amostras de pincéis, feita pelo motor verdadeiro (GPU por programa). Uma linha por pincel: em papel branco, em fundo escuro e ampliado.
// Compila-se a partir de app/src/main/cpp; amostra.sh trata de tudo.
#include <EGL/egl.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "studio_gpu.hpp"
#include "studio_library.hpp"
using namespace studio;

static constexpr int W = 520, H = 250;

static std::vector<uint8_t> cell(gpu::Renderer& R, const library::Brush& b, bool dark, float zoom, uint32_t rgb) {
    app::Session s;
    const std::string path = "/tmp/amostra" + std::to_string(::getpid());
    s.create(path, W, H, 12);
    ::unlink(path.c_str());
    s.setGpu(true); s.setViewport(W, H); s.setView(Xform{}); s.onion = false; s.stabilizer = 0.f; s.tool = app::Tool::Pen;
    int64_t t = 1000;
    if (dark) {
        s.brush = "tinta.tecnica"; s.width = H * 2.2f; s.taper = 0.f; s.color = 0xFF16202Eu;
        s.pointer(app::Down, 1, 0, H / 2, 1, t);
        for (int i = 1; i <= 8; ++i) s.pointer(app::Move, 1, W * i / 8.f, H / 2, 1, t += 8);
        s.pointer(app::Up, 1, W, H / 2, 1, t += 8);
        t += 500;
    }
    const auto& p = b.preset;
    s.brush = p.id; s.width = std::min(p.size, 110.f); s.taper = p.taper; s.hardness = p.hardness;
    s.color = (static_cast<uint32_t>(p.opacity * 255) << 24) | rgb;
    const float k = 1.f / zoom;  // ampliado: o mesmo caminho no ecrã, num bocado pequeno da folha
    auto X = [&](float u) { return 60 + (W - 120) * u * k; };
    auto Y = [&](float u) { return H * 0.55f + H * 0.2f * std::sin(u * 6.28f) * k; };
    s.pointer(app::Down, 1, X(0), Y(0), 1, t);
    for (int i = 1; i <= 60; ++i) { const float u = i / 60.f, q = u * u * (3 - 2 * u); s.pointer(app::Move, 1, X(q), Y(q), 1, t += 8); }
    s.pointer(app::Up, 1, X(1), Y(1), 1, t += 8);
    if (zoom != 1.f) s.setView(Xform{zoom, 0.f, 60 - 60 * zoom, H * 0.55f * (1 - zoom)});
    s.render();
    GLuint tex = 0, fbo = 0;
    glGenTextures(1, &tex); glBindTexture(GL_TEXTURE_2D, tex); glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, W, H);
    glGenFramebuffers(1, &fbo); glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    R.draw(s, fbo, false);
    std::vector<uint8_t> px(static_cast<size_t>(W) * H * 4);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    glDeleteFramebuffers(1, &fbo); glDeleteTextures(1, &tex);
    return px;
}

int main(int argc, char** argv) {
    if (argc < 3) { std::printf("uso: amostra saida.ppm id [id ...]\n"); return 2; }
    EGLDisplay d = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    EGLint n = 0;
    EGLConfig cfg{};
    const EGLint want[] = {EGL_RENDERABLE_TYPE, 0x0040, EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_NONE}, es3[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    if (!eglInitialize(d, nullptr, nullptr) || !eglChooseConfig(d, want, &cfg, 1, &n) || n < 1) { std::printf("sem EGL (EGL_PLATFORM=surfaceless?)\n"); return 2; }
    eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, eglCreateContext(d, cfg, EGL_NO_CONTEXT, es3));
    gpu::Renderer R;
    if (!R.init(gpu::Msaa{})) { std::printf("a GPU não arrancou\n"); return 2; }
    const char* c = std::getenv("COR");
    const uint32_t light = c ? static_cast<uint32_t>(std::strtoul(c, nullptr, 16)) : 0x1B1E24u, dark = c ? light : 0xF1F2F5u;
    std::vector<const library::Brush*> list;
    for (int i = 2; i < argc; ++i) {
        const library::Brush* b = library::find(argv[i]);
        if (!b) { std::printf("não existe na biblioteca: %s\n", argv[i]); return 1; }
        list.push_back(b);
    }
    const int rows = static_cast<int>(list.size());
    std::vector<uint8_t> out(static_cast<size_t>(W) * 3 * H * rows * 3);
    for (int r = 0; r < rows; ++r)
        for (int k = 0; k < 3; ++k) {
            // formas espalhadas ampliam-se menos: a quatro vezes caíam quase todas fora da imagem
            const float near = list[static_cast<size_t>(r)]->preset.tip.mode == tip::SHAPES ? 2.f : 4.f;
            const std::vector<uint8_t> px = cell(R, *list[static_cast<size_t>(r)], k == 1, k == 2 ? near : 1.f, k == 1 ? dark : light);
            for (int y = 0; y < H; ++y)
                for (int x = 0; x < W; ++x)
                    for (int q = 0; q < 3; ++q)
                        out[((static_cast<size_t>(r) * H + y) * W * 3 + k * W + x) * 3 + q] = px[(static_cast<size_t>(y) * W + x) * 4 + q];
        }
    std::FILE* f = std::fopen(argv[1], "wb");
    if (!f) return 1;
    std::fprintf(f, "P6 %d %d 255\n", W * 3, H * rows);
    std::fwrite(out.data(), 1, out.size(), f);
    std::fclose(f);
    if (gpu::Renderer::failed()) { std::printf("erro do OpenGL\n"); return 1; }
    for (int r = 0; r < rows; ++r) std::printf("linha %d: %s (%s)\n", r + 1, list[static_cast<size_t>(r)]->name, list[static_cast<size_t>(r)]->preset.id);
    return 0;
}
