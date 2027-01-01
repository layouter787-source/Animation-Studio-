// A montra do Pro, o 3D: grava o setor 3D da app a esculpir, pintado pela placa gráfica como no telemóvel.
// De app/src/main/cpp:  g++ -std=c++17 -O2 -pthread -I. ../../../../ferramentas/montra/grava3d.cpp -lEGL -lGLESv2 -o /tmp/grava3d
//                       EGL_PLATFORM=surfaceless /tmp/grava3d <pasta> Roboto-Regular.ttf [cheio]
#include <EGL/egl.h>
#include <array>
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include "studio_gpu.hpp"
#include "studio_workshop.hpp"
using namespace studio;
using namespace studio::ui::workshop;

static constexpr int W = 1640, H = 720, kOutW = 800, kOutH = 400;
static float mix(float a, float b, float u) { return a + (b - a) * u; }
static float ease(float u) { return u * u * (3 - 2 * u); }

int main(int argc, char** argv) {
    if (argc < 3) { std::printf("grava3d <pasta> <letras.ttf> [cheio]\n"); return 1; }
    const bool full = argc > 3 && std::string(argv[3]) == "cheio";
    lang::state().chosen = 0;
    const EGLDisplay dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    const EGLint want[] = {EGL_SURFACE_TYPE, 0, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_NONE}, es3[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    EGLConfig cfg; EGLint n = 0;
    if (!eglInitialize(dpy, nullptr, nullptr) || !eglChooseConfig(dpy, want, &cfg, 1, &n) || n < 1) { std::printf("sem EGL\n"); return 2; }
    eglBindAPI(EGL_OPENGL_ES_API);
    if (!eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, es3))) { std::printf("sem contexto\n"); return 2; }
    gpu::Renderer R;
    if (!R.init({})) return 3;
    GLuint tex, fbo;
    glGenTextures(1, &tex); glBindTexture(GL_TEXTURE_2D, tex); glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, W, H);
    glGenFramebuffers(1, &fbo); glBindFramebuffer(GL_FRAMEBUFFER, fbo); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    float density = 2.f;
    font::Font font;
    if (!font.load(argv[2])) return 4;
    Workshop w(density, font);
    w.layout(W, H);
    int64_t t = 1000;
    std::vector<uint8_t> px(static_cast<size_t>(W) * H * 4), ui(px.size());
    ui::MaskCache masks;
    float fx = -99, fy = -99, press = 0;
    FILE* pipe = nullptr;
    const auto shot = [&] {
        std::fill(ui.begin(), ui.end(), 0);
        w.draw(ui.data(), W * 4);
        R.setUi(ui.data(), W, H);
        R.drawBench(w.sight(), W, H, ui::theme::kBack, fbo, false);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        if (fx > -50) {
            ui::Painter g(px.data(), W * 4, W, H, &masks);
            g.circle(fx, fy, 26 - 5 * press, 0x505B86FF);
            g.circle(fx, fy, 15 - 2 * press, press > 0 ? 0xE05B86FF : 0x905B86FF);
            g.border(ui::Box{fx - 16, fy - 16, 32, 32}, 16, 2.5f, 0xFFFFFFFF);
        }
        if (pipe) std::fwrite(px.data(), 1, px.size(), pipe);
    };
    const auto wait = [&](int frames) { for (int i = 0; i < frames; ++i) { t += 33; w.tick(t); shot(); } };
    const auto glide = [&](float x, float y, int frames) { const float a = fx < -50 ? x + 60 : fx, b = fy < -50 ? y + 160 : fy; for (int i = 1; i <= frames; ++i) { const float e = ease(i / float(frames)); fx = mix(a, x, e); fy = mix(b, y, e); wait(1); } };
    const auto tap = [&](float x, float y, bool seen) {
        if (seen) glide(x, y, 9);
        press = 1; w.touch(app::Down, 0, x, y, t += 40); if (seen) wait(2);
        w.touch(app::Up, 0, x, y, t += 40); press = 0; if (seen) wait(1);
    };
    const auto key = [&](Act a, int i, bool seen) {
        for (int k = 0; k < 4; ++k) {
            const auto z = w.wayTo(a, i);
            if (z.box.w <= 0) { std::printf("sem botão %d %d\n", (int)a, i); return false; }
            tap(z.box.x + z.box.w * 0.5f, z.box.y + z.box.h * 0.5f, seen);
            if (z.act == a && z.i == i) return true;
        }
        return false;
    };
    const auto ready = [&] { for (int i = 0; i < 4000 && w.sculptor().busy(); ++i) { std::this_thread::sleep_for(std::chrono::milliseconds(5)); w.tick(t += 5); } w.tick(t += 5); return w.sculptor().ready(); };
    using Way = std::vector<std::array<float, 2>>;
    const auto stroke = [&](const Way& p, int frames) {
        glide(p[0][0], p[0][1], 9);
        press = 1; w.touch(app::Down, 0, fx, fy, t += 40); wait(1);
        for (int i = 1; i <= frames; ++i) {
            const float u = ease(i / float(frames)) * static_cast<float>(p.size() - 1);
            const size_t k = std::min(p.size() - 2, static_cast<size_t>(u));
            fx = mix(p[k][0], p[k + 1][0], u - k); fy = mix(p[k][1], p[k + 1][1], u - k);
            w.touch(app::Move, 0, fx, fy, t += 16); wait(1);
        }
        w.touch(app::Up, 0, fx, fy, t += 16); press = 0; wait(2);
    };
    const auto at = [&](world::Vec v) { float x, y; w.lens().project(v, &x, &y); return std::array<float, 2>{x, y}; };

    // uma esfera, no modo de esculpir, com simetria: o que se faz de um lado faz-se do outro
    w.open({}, {});
    key(Act::Add, 0, false); key(Act::Shape, 1, false); key(Act::Mode, 4, false);
    if (!ready()) { std::printf("o barro não ficou pronto\n"); return 5; }
    key(Act::Look, 2, false); key(Act::Fit, 0, false); key(Act::Even, 0, false); key(Act::Side, 0, false); key(Act::Even, 0, false);
    for (int i = 0; i < 30; ++i) w.tick(t += 33);
    { auto a = at({0, 0, 0}), b = at({0, 0.5f, 0}); std::printf("meio %g,%g topo %g,%g\n", a[0], a[1], b[0], b[1]); }
    const std::string name = std::string(argv[1]) + "/3d" + (full ? "-cheio" : "") + ".mp4";
    const std::string crop = full ? "" : "-vf crop=1300:650:170:0,scale=" + std::to_string(kOutW) + ":" + std::to_string(kOutH) + ":flags=lanczos:out_color_matrix=bt709:out_range=tv,format=yuv420p ";
    pipe = popen(("ffmpeg -loglevel error -y -f rawvideo -pix_fmt rgba -s 1640x720 -r 30 -i - " + crop + "-c:v libx264 -profile:v main -preset veryslow -crf 26 -g 45 -pix_fmt yuv420p -colorspace bt709 -color_primaries bt709 -color_trc bt709 -color_range tv -movflags +faststart -an " + name).c_str(), "w");
    wait(10);
    // a cara, de frente: com a simetria, cada traço de um lado faz-se do outro
    const auto c = at({0, 0.5f, 0});
    const float r = std::fabs(at({0, 1.f, 0})[1] - c[1]);
    const auto p = [&](float x, float y) { return std::array<float, 2>{c[0] + r * x, c[1] + r * y}; };
    key(Act::Brush, 0, true);
    stroke({p(0.12f, -0.36f), p(0.3f, -0.44f), p(0.5f, -0.4f)}, 18);           // sobrancelha
    stroke({p(0.0f, -0.05f), p(0.0f, 0.12f)}, 12);                             // nariz
    key(Act::Brush, 2, true);
    stroke({p(0.42f, 0.14f), p(0.46f, 0.2f), p(0.4f, 0.22f)}, 14);            // bochecha
    key(Act::Invert, 0, true); key(Act::Brush, 0, true);
    stroke({p(0.24f, -0.16f), p(0.27f, -0.13f), p(0.24f, -0.1f)}, 12);        // olho
    key(Act::Invert, 0, true);
    key(Act::Brush, 3, true);
    stroke({p(0.0f, 0.42f), p(0.18f, 0.41f), p(0.34f, 0.33f)}, 16);           // boca
    // andar à volta: arrastar fora da peça
    stroke({p(1.9f, 0.7f), p(1.4f, 0.62f), p(0.9f, 0.7f)}, 46);
    wait(20);
    pclose(pipe);
    return 0;
}
