// O ecrã de modelar pintado na GPU: a cena é a mesma que se pinta sem ela, as linhas ficam tapadas pelo que está à frente, e mexer só nos botões não a
// volta a pintar. [letra] [pasta das imagens]
#include <EGL/egl.h>
#include <chrono>
#include <chrono>
#include <cstdio>
#include <thread>
#include "studio_gpu.hpp"
#include "studio_workshop.hpp"
using namespace studio;
using namespace studio::ui::workshop;
#define OK(x) do { if (!(x)) { std::printf("falhou na linha %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main(int argc, char** argv) {
    const EGLDisplay dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    const EGLint want[] = {EGL_SURFACE_TYPE, 0, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_NONE}, es3[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    EGLConfig cfg; EGLint n = 0;
    if (!eglInitialize(dpy, nullptr, nullptr) || !eglChooseConfig(dpy, want, &cfg, 1, &n) || n < 1) { std::printf("sem EGL\n"); return 2; }
    eglBindAPI(EGL_OPENGL_ES_API);
    if (!eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, es3))) { std::printf("sem contexto\n"); return 2; }
    constexpr int W = 1640, H = 720;
    gpu::Renderer R;
    OK(R.init({}));
    GLuint tex, fbo;
    glGenTextures(1, &tex); glBindTexture(GL_TEXTURE_2D, tex); glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, W, H);
    glGenFramebuffers(1, &fbo); glBindFramebuffer(GL_FRAMEBUFFER, fbo); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    float density = 2.f;
    font::Font font;
    if (argc > 1) OK(font.load(argv[1]));
    Workshop w(density, font);
    w.layout(W, H);
    int64_t t = 1000;
    const auto tap = [&](float x, float y) { w.touch(app::Down, 0, x, y, t += 400); w.touch(app::Up, 0, x, y, t += 30); };
    const auto key = [&](Act a, int i = 0) { for (int n = 0; n < 4; ++n) { const auto z = w.wayTo(a, i); if (z.box.w <= 0) return false; tap(z.box.x + z.box.w * 0.5f, z.box.y + z.box.h * 0.5f); if (z.act == a && z.i == i) return true; } return false; };
    std::vector<uint8_t> px(static_cast<size_t>(W) * H * 4), ui(px.size());
    const auto paint = [&](const char* name) {
        std::fill(ui.begin(), ui.end(), 0);
        w.draw(ui.data(), W * 4);
        R.setUi(ui.data(), W, H);
        R.drawBench(w.sight(), W, H, ui::theme::kBack, fbo, false);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        if (argc > 2 && name) if (std::FILE* f = std::fopen((std::string(argv[2]) + "/" + name + ".ppm").c_str(), "wb")) { std::fprintf(f, "P6\n%d %d\n255\n", W, H); for (size_t i = 0; i < px.size(); i += 4) std::fwrite(&px[i], 1, 3, f); std::fclose(f); }
        return !gpu::Renderer::failed();
    };
    const auto at = [&](Vec p) { float x, y; w.lens().project(p, &x, &y); return &px[(static_cast<size_t>(y) * W + static_cast<size_t>(x)) * 4]; };
    const auto orange = [](const uint8_t* c) { return c[0] > 170 && c[2] < 110 && c[0] > c[1] + 50; };
    w.open({}, {});
    OK(paint("g-vazio"));
    OK(key(Act::Add) && key(Act::Shape, 0) && paint("g-cubo"));
    OK(orange(at({-0.5f, 0.25f, 0.5f})));    // a aresta da frente vê-se
    OK(!orange(at({0.5f, 0.35f, -0.5f})));  // a de trás está tapada pelo cubo
    const uint8_t* arrow = at(Vec{0, 0.5f, 0} + Vec{w.lens().unit({0, 0.5f, 0}) * 100.f, 0, 0});
    OK(arrow[1] > arrow[0] + 50 && arrow[1] > arrow[2] + 40);  // e a pega vê-se sempre: este lado é o Y, que é verde
    OK(key(Act::Mode, 1) && paint("g-pontos") && key(Act::Mode, 3));
    { float x, y; w.lens().project({0, 1, 0}, &x, &y); tap(x, y); }
    OK(w.picked().sides.size() == 1 && paint("g-face"));
    OK(key(Act::Bevel) && paint("g-chanfrar") && w.back());
    // sem nada escolhido, é a mesma cena que se pinta sem GPU
    w.back();
    tap(1200, 560);
    OK(w.chosen().empty() && key(Act::Add) && key(Act::Shape, 1) && key(Act::Tool, 1) && paint("g-rodar") && key(Act::Soft) && key(Act::Level, 1) && paint("g-liso"));
    {   // esculpir: a peça que está na mão pinta-se igual à que fica na cena
        const auto ready = [&] { for (int i = 0; i < 4000 && w.sculptor().busy(); ++i) { std::this_thread::sleep_for(std::chrono::milliseconds(5)); w.tick(t += 5); } w.tick(t += 5); return w.sculptor().ready(); };
        const auto drag = [&](float x, float y, float dx, float dy) { w.touch(app::Down, 0, x, y, t += 400); for (int i = 1; i <= 24; ++i) w.touch(app::Move, 0, x + dx * static_cast<float>(i) / 24.f, y + dy * static_cast<float>(i) / 24.f, t += 16); };
        const auto up = [&](float x, float y) { w.touch(app::Up, 0, x, y, t += 16); };
        w.open({}, {});
        OK(key(Act::Add) && key(Act::Shape, 1) && key(Act::Mode, 4) && ready() && key(Act::Fit) && paint("g-esculpir"));
        OK(key(Act::Even) && key(Act::Side, 0) && paint("g-simetria") && key(Act::Look, 2));
        drag(900, 300, 60, 10); OK(paint("g-traco")); up(960, 310);
        OK(key(Act::Brush, 3)); drag(860, 440, -80, 20); up(780, 460);
        OK(key(Act::Brush, 7)); drag(960, 230, 60, -90); up(1020, 140);
        OK(key(Act::Brush, 8)); drag(822, 380, 0, 40); up(822, 420);
        OK(key(Act::Brush, 9)); drag(700, 560, 240, 0); up(940, 560);
        OK(paint("g-mascara") && key(Act::Detail) && paint("g-detalhe") && key(Act::Detail));
        OK(key(Act::Brush, 9) && key(Act::Unmask) && key(Act::Brush, 0));
        // sem sombras nem tinta por cima: o barro e a peça acabada dão a mesma imagem
        const auto photo = [&] { R.drawBench(w.sight(), W, H, ui::theme::kBack, fbo, false); glBindFramebuffer(GL_FRAMEBUFFER, fbo); glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px.data()); return px; };
        const std::vector<uint8_t> live = photo();
        OK(w.back());
        tap(1300, 600);
        const std::vector<uint8_t> done = photo();
        size_t apart = 0;
        for (size_t i = 0; i < live.size(); i += 4) apart += std::abs(live[i] - done[i]) + std::abs(live[i + 1] - done[i + 1]) + std::abs(live[i + 2] - done[i + 2]) > 24;
        std::printf("barro e peça acabada: %zu pontos diferentes\n", apart);
        OK(apart < live.size() / 4 / 200);
        OK(paint("g-acabada") && key(Act::List) && key(Act::Row, 0) && paint("g-fina"));
        // um objeto fino anda de um lado para o outro sem voltar a enviar os pontos
        const auto from = std::chrono::steady_clock::now();
        const std::pair<float, float> c = [&] { float x, y; w.lens().project(w.bench().scene().things[0].place.at, &x, &y); return std::make_pair(x, y); }();
        w.touch(app::Down, 0, c.first, c.second, t += 400);
        for (int i = 1; i <= 20; ++i) { w.touch(app::Move, 0, c.first + static_cast<float>(i) * 6, c.second, t += 16); w.sight(); }
        w.touch(app::Up, 0, c.first + 120, c.second, t += 16);
        const double each = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count() / 20;
        std::printf("levar uma peça fina: %.2f ms por imagem, sem a GPU\n", each);
        OK(each < 12);
        w.open({}, {});
        OK(key(Act::Add) && key(Act::Shape, 1));
    }
    {   // a animar: a cena sobe para dar lugar à linha do tempo, e a peça e as linhas dela continuam juntas; a reproduzir só mudam os lugares
        w.open({}, {});
        OK(key(Act::Add) && key(Act::Shape, 0) && key(Act::Mode, 5) && paint("g-animar") && orange(at({-0.5f, 0.25f, 0.5f})) && !orange(at({0.5f, 0.35f, -0.5f})));
        const auto drag = [&](float x, float y, float to) { w.touch(app::Down, 0, x, y, t += 400); for (int i = 1; i <= 8; ++i) w.touch(app::Move, 0, x + (to - x) * static_cast<float>(i) / 8.f, y, t += 16); w.touch(app::Up, 0, to, y, t += 16); };
        const ui::Box r = w.sheet().ruler();
        drag(w.sheet().x(w.bench().scene(), 0), r.y + 10, w.sheet().x(w.bench().scene(), 24));
        OK(w.sheet().now == 24 && key(Act::Look, 2));
        float x, y;
        w.lens().project({w.lens().unit({0, 0.5f, 0}) * 148.f, 0.5f, 0}, &x, &y);
        drag(x, y, x + 260);
        const float gone = w.bench().scene().things[0].place.at.x;
        OK(gone > 0.5f && w.bench().scene().things[0].keys.size() == 2);
        const auto is = w.sight().is;
        OK(key(Act::Play));
        w.tick(t += 500);  // 12 frames depois... do princípio, que já estava no fim
        OK(w.playing() && w.sheet().now == 12 && w.sight().is == is && paint("g-reproduzir"));
        const uint8_t* on = at({gone * 0.5f + 0.4f, 0.8f, 0.5f});
        OK(on[0] > 90 && std::abs(on[0] - on[2]) < 60);
        const uint8_t* off = at({gone * 0.5f + 0.75f, 0.8f, 0.5f});
        OK(off[0] < 90);
        OK(key(Act::Play) && key(Act::Film) && paint("g-camara") && w.back());
        w.open({}, {});
        OK(key(Act::Add) && key(Act::Shape, 1));
    }
    const uint64_t was = w.sight().serial;
    OK(key(Act::List) && paint("g-lista") && key(Act::Desk) && paint("g-modos") && key(Act::Gear) && paint("g-menu") && w.panel() == Open::Gear && w.sight().serial == was);  // abrir um painel não pinta a cena
    OK(key(Act::Kin) && w.panel() == Open::Kin && paint("g-familia") && key(Act::Grid) && !w.sight().ground && key(Act::Grid) && w.sight().ground);
    OK(key(Act::Flat) && key(Act::Fit) && paint("g-direito"));
    // o material e a luz: o que se escolhe vê-se, e desfaz-se
    OK(key(Act::Flat) && key(Act::Color) && key(Act::Tab, 1) && w.panel() == Open::Stuff && key(Act::Fabric, fabric::Stone) && paint("g-material"));
    { const float k = 4.f * density; for (const auto& z : w.zones()) if (z.act == Act::Grain) tap(z.box.x + k, z.box.y + z.box.h * 0.5f); }
    OK(paint("g-material2") && key(Act::Light) && w.panel() == Open::Light && paint("g-luz"));
    for (int i = 1; i < light::kMoods; ++i) { OK(key(Act::Mood, i)); if (i == 1) OK(key(Act::Sky) && key(Act::Cinema)); OK(paint(("g-luz" + std::to_string(i)).c_str())); }
    OK(key(Act::Undo) && key(Act::Fabric, fabric::Scratched) && paint("g-metal") && w.back());
    // o tempo de andar à volta
    const auto t0 = std::chrono::steady_clock::now();
    w.touch(app::Down, 0, 1300, 600, t += 400);
    for (int i = 0; i < 30; ++i) { w.touch(app::Move, 0, 1300.f - static_cast<float>(i) * 10.f, 600, t += 16); std::fill(ui.begin(), ui.end(), 0); w.draw(ui.data(), W * 4); w.sight(); }
    std::printf("botoes e linhas: %.1f ms por imagem\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 30);
    std::printf("studio_workgl_test OK\n");
}
