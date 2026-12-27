// A janela de referência: abrir, guardar, arrastar, aumentar, ampliar, e ficar sempre dentro do ecrã.
#include <cstdio>
#include <thread>

#include "studio_reference.hpp"

using namespace studio;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHOU %s:%d: %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

int main() {
    photo::others() = [](const uint8_t* d, size_t n, png::Image* img) {
        if (n < 3 || d[0] != 'C') return false;
        img->w = d[1] * 20; img->h = d[2] * 20;
        img->rgba.resize(static_cast<size_t>(img->w) * img->h * 4);
        for (int y = 0; y < img->h; ++y) for (int x = 0; x < img->w; ++x) {
            uint8_t* p = &img->rgba[(static_cast<size_t>(y) * img->w + x) * 4];
            p[0] = x * 2 < img->w ? 200 : 20; p[1] = y * 2 < img->h ? 200 : 20; p[2] = 0; p[3] = 255;
        }
        return true;
    };
    const float density = 2.f;
    const font::Font letters;
    reference::Window w(density, letters);
    w.layout(1640, 720, 158.f);
    const auto wait = [&] { for (int i = 0; i < 5000; ++i) { if (const auto l = w.poll(); l != reference::Window::Loaded::No) return l; std::this_thread::sleep_for(std::chrono::milliseconds(1)); } return reference::Window::Loaded::No; };
    const std::string path = "/tmp/studio_reference_test.img";
    std::remove(path.c_str());
    CHECK(reference::beside("/a/b/projeto.studio") == "/a/b/referencia.img" && !reference::Window::exists(path) && !w.shown() && !w.touch(app::Down, 1, 800, 300, 0));

    // uma que não presta não deixa nada; uma fotografia grande abre reduzida e guarda-se tal como veio
    w.load([](std::vector<uint8_t>* f) { *f = {'X'}; return true; }, path);
    CHECK(wait() == reference::Window::Loaded::Failed && !w.shown() && !reference::Window::exists(path));
    w.load([](std::vector<uint8_t>* f) { *f = {'C', 200, 150}; return true; }, path);
    CHECK(wait() == reference::Window::Loaded::Yes && w.shown() && reference::Window::exists(path));
    const auto inside = [&] { const ui::Box b = w.box(); return b.x >= 0 && b.y >= 0 && b.x + b.w <= 1640.5f && b.y < 720 - 64; };
    const ui::Box first = w.box();
    CHECK(inside() && std::fabs((first.h - 64) / first.w - 0.75f) < 0.01f);

    // as cores estão no sítio, a imagem vê-se inteira, e as pontas são redondas
    std::vector<uint8_t> px(1640 * 720 * 4);
    ui::MaskCache masks;
    const auto draw = [&] { px.assign(px.size(), 90); ui::Painter g(px.data(), 1640 * 4, 1640, 720, &masks); w.draw(g); };
    const auto at = [&](float x, float y) { return &px[(static_cast<size_t>(y) * 1640 + static_cast<size_t>(x)) * 4]; };
    const auto quarter = [&](float u, float v) { const ui::Box b = w.box(); return at(b.x + b.w * u, b.y + 64 + (b.h - 64) * v); };
    draw();
    CHECK(quarter(0.25f, 0.25f)[0] == 200 && quarter(0.25f, 0.25f)[1] == 200 && quarter(0.75f, 0.25f)[0] == 20 && quarter(0.25f, 0.75f)[1] == 20 && at(first.x, first.y)[0] == 90);

    // arrastar, pela barra ou pela imagem; nunca sai do ecrã
    int64_t t = 1000;
    const auto drag = [&](float x0, float y0, float x1, float y1) {
        CHECK(w.touch(app::Down, 1, x0, y0, t += 500));
        for (int i = 1; i <= 10; ++i) w.touch(app::Move, 1, x0 + (x1 - x0) * i / 10, y0 + (y1 - y0) * i / 10, t += 8);
        CHECK(w.touch(app::Up, 1, x1, y1, t += 8) && !w.holding());
    };
    drag(first.x + 100, first.y + 10, first.x - 300, first.y + 60);
    CHECK(std::fabs(w.box().x - (first.x - 400)) < 8 && std::fabs(w.box().y - (first.y + 50)) < 8 && w.box().w == first.w);
    drag(w.box().x + 100, w.box().y + 150, -900, -900);
    CHECK(w.box().x == 0 && w.box().y == 0);
    drag(100, 100, 3000, 3000);
    CHECK(inside());
    drag(w.box().x + 100, w.box().y + 10, 200, 20);

    // o canto aumenta e diminui sem deformar, entre o mínimo e o que cabe
    const auto corner = [&](float dx, float dy) { const ui::Box b = w.box(); drag(b.x + b.w - 20, b.y + b.h - 20, b.x + b.w - 20 + dx, b.y + b.h - 20 + dy); };
    const float was = w.box().w;
    corner(60, 45);
    CHECK(w.box().w > was + 40 && std::fabs((w.box().h - 64) / w.box().w - 0.75f) < 0.01f);
    corner(3000, 3000);
    CHECK(w.box().h <= 720 && w.box().w <= 1640 * 0.8f + 1);
    corner(-3000, -3000);
    CHECK(w.box().w == 264);
    corner(300, 225);

    // dois dedos ampliam a imagem, não a janela; o ponto entre os dedos fica no sítio; dois toques repõem
    const ui::Box b = w.box();
    const float cx = b.x + b.w * 0.25f, cy = b.y + 64 + (b.h - 64) * 0.25f;
    w.touch(app::Down, 1, cx - 20, cy, t += 500);
    CHECK(w.touch(app::Down, 2, cx + 20, cy, t += 8));
    for (int i = 1; i <= 10; ++i) { w.touch(app::Move, 1, cx - 20 - 4.f * i, cy, t += 8); w.touch(app::Move, 2, cx + 20 + 4.f * i, cy, t); }
    w.touch(app::Up, 2, cx + 60, cy, t += 8);
    w.touch(app::Up, 1, cx - 60, cy, t += 8);
    CHECK(std::fabs(w.zoom() - 3.f) < 0.05f && w.box().w == b.w && w.box().x == b.x && !w.holding());
    draw();
    CHECK(quarter(0.5f, 0.25f)[0] == 20 || quarter(0.5f, 0.25f)[0] == 200);
    CHECK(quarter(0.4f, 0.4f)[0] == 200 && quarter(0.4f, 0.4f)[1] == 200);  // só se vê o quarto que estava debaixo dos dedos
    drag(cx, cy, cx - 2000, cy - 2000);  // ampliada, arrastar mexe na imagem, que nunca deixa um vazio
    draw();
    CHECK(w.box().x == b.x && quarter(0.7f, 0.5f)[0] == 20 && quarter(0.7f, 0.5f)[1] == 20);
    for (int i = 0; i < 2; ++i) { w.touch(app::Down, 1, cx, cy, t += 100); w.touch(app::Up, 1, cx, cy, t += 20); }
    CHECK(w.zoom() == 1.f);

    // opacidade em três níveis, e fechar esconde sem esquecer
    const auto tap = [&](const ui::Box& z) { w.touch(app::Down, 1, z.x + z.w / 2, z.y + z.h / 2, t += 600); w.touch(app::Up, 1, z.x + z.w / 2, z.y + z.h / 2, t += 20); };
    tap(w.opacityBox());
    CHECK(w.opacity() == 55);
    draw();
    CHECK(quarter(0.25f, 0.25f)[0] > 140 && quarter(0.25f, 0.25f)[0] < 160);
    tap(w.opacityBox()); CHECK(w.opacity() == 80);
    tap(w.opacityBox()); CHECK(w.opacity() == 100);
    tap(w.closeBox());
    CHECK(!w.shown() && w.has());
    w.show(true);
    CHECK(w.shown());

    // outra vez, do ficheiro guardado
    w.drop();
    CHECK(!w.has());
    w.reopen(path);
    CHECK(wait() == reference::Window::Loaded::Yes && w.shown());
    std::remove(path.c_str());
    std::printf(failures ? "%d falhas\n" : "studio_reference_test OK\n", failures);
    return failures ? 1 : 0;
}
