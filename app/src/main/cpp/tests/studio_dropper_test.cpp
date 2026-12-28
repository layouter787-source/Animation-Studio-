#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <unistd.h>
#include "studio_dropper.hpp"
using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

int main() {
    const std::string file = "/tmp/studio_dropper_" + std::to_string(::getpid()) + ".anp";
    ::unlink(file.c_str());
    {
        app::Session s;
        CHECK(s.create(file, 400, 300, 12));
        s.setViewport(400, 300);
        dropper::Dropper d;
        int64_t t = 1000;
        uint32_t was = 0, now = 0;
        int used = 0;
        const auto run = [&](int ms) {
            for (int k = 0; k < ms; k += 16) { s.tick(t += 16); d.tick(s, [&](uint32_t a, uint32_t b) { was = a; now = b; ++used; }); std::this_thread::sleep_for(std::chrono::milliseconds(2)); }
        };
        const auto sheet = [&](float x, float y, float* a, float* b) { s.view().apply(x * static_cast<float>(s.sheetW()), y * static_cast<float>(s.sheetH()), a, b); };
        const auto strokes = [&] { const auto it = s.document().drawings.find(s.drawingShown()); return it == s.document().drawings.end() ? size_t{0} : it->second.strokes.size(); };
        s.snapShapes = false;
        s.color = 0xFFC03020u; s.width = 40.f; s.opacity = 1.f;
        float ax, ay, bx, by, px, py;
        sheet(0.3f, 0.5f, &ax, &ay); sheet(0.6f, 0.5f, &bx, &by); sheet(0.5f, 0.9f, &px, &py);
        s.pointer(app::Down, 1, ax, ay, 1.f, t);
        for (int i = 1; i <= 20; ++i) s.pointer(app::Move, 1, ax + (bx - ax) * static_cast<float>(i) / 20.f, ay, 1.f, t += 8);
        s.pointer(app::Up, 1, bx, by, 1.f, t += 8);
        run(100);
        const size_t had = strokes();
        CHECK(had == 1);
        s.color = 0xFF0000FFu;
        // antes dos 2 segundos não há lupa: larga-se e fica um ponto, como sempre
        s.pointer(app::Down, 1, px, py, 1.f, t);
        run(1500);
        CHECK(!d.open() && s.color == 0xFF0000FFu);
        s.pointer(app::Up, 1, px, py, 1.f, t);
        run(60);
        CHECK(strokes() == had + 1 && s.undo() && strokes() == had && used == 0);
        for (const app::Tool tool : {app::Tool::Pen, app::Tool::Eraser, app::Tool::Bucket, app::Tool::Lasso}) {
            // com qualquer ferramenta: a cor vem sozinha, segue o dedo, e a folha fica como estava
            s.tool = tool; s.color = 0xFF0000FFu; used = 0;
            s.pointer(app::Down, 1, (ax + bx) * 0.5f, ay, 1.f, t);
            run(2300);
            CHECK(d.open() && s.color == 0xFFC03020u && strokes() == had && !used);
            s.pointer(app::Move, 1, px, py, 1.f, t += 8);
            run(40);
            CHECK(s.color == 0xFFFFFFFFu);
            s.pointer(app::Move, 1, (ax + bx) * 0.5f, ay, 1.f, t += 8);
            s.pointer(app::Up, 1, (ax + bx) * 0.5f, ay, 1.f, t += 8);
            run(40);
            CHECK(!d.open() && s.color == 0xFFC03020u && strokes() == had && used == 1 && was == 0xFF0000FFu && now == 0xFFC03020u);
        }
        // a riscar não abre, nem que se pare no fim; outro dedo desiste
        s.tool = app::Tool::Pen; s.color = 0xFF0000FFu; used = 0;
        s.pointer(app::Down, 1, ax, py, 1.f, t);
        for (int i = 1; i <= 10; ++i) s.pointer(app::Move, 1, ax + 6.f * static_cast<float>(i), py, 1.f, t += 8);
        run(2600);
        CHECK(!d.open());
        s.pointer(app::Up, 1, ax + 60.f, py, 1.f, t += 8);
        run(40);
        CHECK(strokes() == had + 1 && s.color == 0xFF0000FFu);
        s.pointer(app::Down, 1, (ax + bx) * 0.5f, ay, 1.f, t);
        run(2300);
        CHECK(d.open() && s.color == 0xFFC03020u);
        s.pointer(app::Down, 2, px, py, 1.f, t += 8);
        run(40);
        CHECK(!d.open() && s.color == 0xFF0000FFu && used == 0);
        s.pointer(app::Up, 2, px, py, 1.f, t += 8);
        s.pointer(app::Up, 1, ax, ay, 1.f, t += 8);
        s.close();
    }
    ::unlink(file.c_str());
    std::printf(fails ? "%d falhas\n" : "studio_dropper_test OK\n", fails);
    return fails ? 1 : 0;
}
