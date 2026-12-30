// O retoque de fotografias: cada pincel faz o que diz, só onde o dedo passou, desfaz-se sem perder nada, e não faz esperar numa fotografia grande.
#include <chrono>
#include <cstdio>
#include "studio_retouch.hpp"
using namespace studio;
using namespace studio::retouch;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)
static double ms() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

/** Uma parede às riscas com grão. */
static png::Image wall(int w, int h) {
    png::Image i;
    i.w = w; i.h = h;
    i.rgba.resize(static_cast<size_t>(w) * static_cast<size_t>(h) * 4);
    std::mt19937 r(5);
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        uint8_t* q = &i.rgba[(static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4];
        const int g = static_cast<int>(r() % 13) - 6, s = (x / 16) % 2 ? 30 : 0;
        q[0] = static_cast<uint8_t>(150 + s + g); q[1] = static_cast<uint8_t>(110 + s + g); q[2] = static_cast<uint8_t>(80 + s + g); q[3] = 255;
    }
    return i;
}
static const uint8_t* at(const png::Image& i, int x, int y) { return &i.rgba[(static_cast<size_t>(y) * static_cast<size_t>(i.w) + static_cast<size_t>(x)) * 4]; }
static float luma(const png::Image& i, int x0, int y0, int x1, int y1) { double s = 0; for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x) { const uint8_t* q = at(i, x, y); s += 0.2126 * q[0] + 0.7152 * q[1] + 0.0722 * q[2]; } return static_cast<float>(s / ((x1 - x0) * (y1 - y0))); }
static float rough(const png::Image& i, int x0, int y0, int x1, int y1) { double s = 0; for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x) s += std::abs(at(i, x, y)[1] - at(i, x, y + 1)[1]); return static_cast<float>(s / ((x1 - x0) * (y1 - y0))); }
static void swipe(Bench& b, Tool t, const Brush& k, float x0, float y0, float x1, float y1) { CHECK(b.down(t, k, x0, y0)); for (int i = 1; i <= 20; ++i) b.move(x0 + (x1 - x0) * static_cast<float>(i) / 20.f, y0 + (y1 - y0) * static_cast<float>(i) / 20.f); b.up(); }

int main() {
    const png::Image clean = wall(400, 300);
    // tudo o que se faz desfaz-se, píxel por píxel, e longe do dedo nada muda
    for (int t = 0; t < kTools; ++t) {
        Bench b;
        png::Image in = clean;
        for (int y = 140; y < 160; ++y) for (int x = 190; x < 210; ++x) { uint8_t* q = &in.rgba[(static_cast<size_t>(y) * 400 + static_cast<size_t>(x)) * 4]; q[0] = 220; q[1] = 30; q[2] = 30; }
        b.open(in, std::make_shared<const png::Image>(clean));
        b.takeDirty();
        if (t == Clone) { CHECK(!b.down(Clone, {}, 200, 150)); b.source(120, 150); }
        swipe(b, static_cast<Tool>(t), {60, 0.5f, 0.8f}, 160, 150, 240, 150);
        const Box d = b.takeDirty();
        CHECK(!d.empty() && d.x0 >= 128 - 2 && d.x1 <= 272 + 2 && d.y0 >= 118 && d.y1 <= 182);
        bool far = true, same = true;
        for (int y = 0; y < 300; ++y) for (int x = 0; x < 400; ++x) { const bool eq = !std::memcmp(at(b.image(), x, y), at(in, x, y), 4); if (y < 118 || y > 182 || x < 126 || x > 274) far = far && eq; else same = same && eq; }
        CHECK(far);
        CHECK(!same);
        const png::Image after = b.image();
        CHECK(b.canUndo() && b.undo() && !b.canUndo() && b.image().rgba == in.rgba);
        CHECK(b.redo() && b.image().rgba == after.rgba);
        // a meio, dois dedos: não conta
        const png::Image was = b.image();
        CHECK(b.down(static_cast<Tool>(t), {60, 0.5f, 0.8f}, 160, 80)); b.move(220, 90); b.cancel();
        CHECK(b.image().rgba == was.rgba);
    }
    const auto after = [&](Tool t, Brush k = {80, 0.6f, 1.f}) { Bench b; b.open(clean); if (t == Clone) b.source(100 + 32, 150); swipe(b, t, k, 180, 150, 220, 150); return b.image(); };
    const float was = luma(clean, 185, 140, 215, 160);
    CHECK(luma(after(Lighten), 185, 140, 215, 160) > was + 15 && luma(after(Darken), 185, 140, 215, 160) < was - 15);
    const float grain = rough(clean, 185, 140, 215, 160);
    CHECK(rough(after(Soften), 185, 140, 215, 160) < grain * 0.6f && rough(after(Sharpen), 185, 140, 215, 160) > grain * 1.4f);
    { // alisar tira o grão mas deixa as riscas
        const png::Image s = after(Smooth);
        CHECK(rough(s, 185, 140, 215, 160) < grain * 0.6f);
        CHECK(luma(s, 180, 140, 188, 160) - luma(s, 196, 140, 204, 160) > 18 || luma(s, 196, 140, 204, 160) - luma(s, 180, 140, 188, 160) > 18);
    }
    { const png::Image g = after(Grey), v = after(Vivid); const uint8_t *a = at(g, 200, 150), *b = at(v, 200, 150), *c = at(clean, 200, 150); CHECK(std::abs(a[0] - a[2]) <= 1 && b[0] - b[2] > c[0] - c[2] + 20); }
    { // o carimbo traz exatamente o que lá estava
        const png::Image c = after(Clone); CHECK(!std::memcmp(at(c, 200, 150), at(clean, 200 - 48, 150), 4)); }
    { const png::Image e = after(Erase); CHECK(at(e, 200, 150)[3] == 0 && at(e, 200, 60)[3] == 255); }
    // tirar uma mancha: no lugar dela fica a parede, com riscas e com grão
    {
        Bench b;
        png::Image in = clean;
        for (int y = 120; y < 160; ++y) for (int x = 180; x < 220; ++x) if (std::hypot(x - 200.f, y - 140.f) < 18) { uint8_t* q = &in.rgba[(static_cast<size_t>(y) * 400 + static_cast<size_t>(x)) * 4]; q[0] = 20; q[1] = 20; q[2] = 25; }
        b.open(in);
        CHECK(b.down(Heal, {52, 0.8f, 1.f}, 200, 140)); b.move(201, 140);
        CHECK(b.marked(200, 140) > 0.9f && !std::memcmp(at(b.image(), 200, 140), at(in, 200, 140), 4));
        b.up();
        double off = 0; int n = 0;
        for (int y = 122; y < 158; ++y) for (int x = 182; x < 218; ++x) { off += std::abs(at(b.image(), x, y)[1] - at(clean, x, y)[1]); ++n; }
        std::printf("mancha: diferença média da parede verdadeira %.1f, grão %.1f (era %.1f)\n", off / n, static_cast<double>(rough(b.image(), 185, 125, 215, 155)), static_cast<double>(rough(clean, 185, 125, 215, 155)));
        CHECK(off / n < 7.5 && rough(b.image(), 185, 125, 215, 155) > grain * 0.45f);
    }
    // tirar o fundo: sai a parede, fica a bola
    {
        Bench b;
        png::Image in = clean;
        for (int y = 0; y < 300; ++y) for (int x = 0; x < 400; ++x) if (std::hypot(x - 200.f, y - 150.f) < 40) { uint8_t* q = &in.rgba[(static_cast<size_t>(y) * 400 + static_cast<size_t>(x)) * 4]; q[0] = 20; q[1] = 60; q[2] = 230; }
        b.open(in);
        swipe(b, Cut, {70, 0.9f, 0.4f}, 130, 80, 130, 220);
        CHECK(at(b.image(), 140, 150)[3] < 30 && at(b.image(), 163, 150)[3] == 255);
        // e o Repor traz tudo de volta
        swipe(b, Restore, {200, 0.9f, 1.f}, 130, 60, 130, 240);
        CHECK(!std::memcmp(at(b.image(), 140, 150), at(in, 140, 150), 4));
    }
    { // empurrar leva a imagem com o dedo, e para o lado para onde ele vai
        Bench b;
        png::Image in = clean;
        for (int y = 0; y < 300; ++y) for (int x = 196; x < 204; ++x) std::memset(&in.rgba[(static_cast<size_t>(y) * 400 + static_cast<size_t>(x)) * 4], 0, 3);
        b.open(in);
        swipe(b, Push, {120, 0.5f, 1.f}, 200, 150, 230, 150);
        CHECK(at(b.image(), 200, 150)[0] > 100 && at(b.image(), 200, 40)[0] == 0);
        int dark = 0; for (int x = 205; x < 240; ++x) dark += at(b.image(), x, 150)[0] < 60;
        CHECK(dark >= 2);
    }
    // uma fotografia do tamanho que a app abre, com pincéis grandes: nenhuma passagem do dedo espera
    {
        const png::Image big = wall(3464, 2598);
        for (int t = 0; t < kTools; ++t) {
            Bench b;
            b.open(big);
            b.source(500, 500);
            double worst = 0, sum = 0;
            const Brush k{t == Heal ? 160.f : 400.f, 0.5f, 0.7f};
            double a = ms();
            b.down(static_cast<Tool>(t), k, 900, 900);
            const double first = ms() - a;
            for (int i = 1; i <= 40; ++i) { a = ms(); b.move(900.f + 22.f * static_cast<float>(i), 900.f + 9.f * static_cast<float>(i)); const double q = ms() - a; worst = std::max(worst, q); sum += q; }
            a = ms(); b.up();
            const double up = ms() - a;
            std::printf("%-16s pousar %.0f ms, mexer %.1f (pior %.0f), largar %.0f\n", kInfo[t].name, first, sum / 40, worst, up);
            CHECK(sum / 40 < 120 && up < 4000);
        }
    }
    if (fails) { std::printf("studio_retouch_test: %d falhas\n", fails); return 1; }
    std::printf("studio_retouch_test OK\n");
}
