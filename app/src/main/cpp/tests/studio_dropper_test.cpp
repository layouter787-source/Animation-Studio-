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
        // quem usa escolhe quanto se segura; com 2 segundos, antes disso não há lupa: larga-se e fica um ponto, como sempre
        s.dropMs = 2000;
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
        // tempos curtos, ao centésimo: abre a essa hora, e um traço devagar continua a ser um traço
        for (const int ms : {250, 300, 1230}) {
            s.dropMs = ms; s.color = 0xFF0000FFu;
            const float mx = (ax + bx) * 0.5f;
            const int64_t from = t;
            s.pointer(app::Down, 1, mx, ay, 1.f, t);
            while (t - from < ms - 20) { run(16); CHECK(!s.dropper().on); }
            run(40);
            CHECK(s.dropper().on);
            run(200);
            CHECK(d.open() && s.color == 0xFFC03020u);
            s.pointer(app::Up, 1, mx, ay, 1.f, t += 8);
            run(40);
        }
        s.dropMs = 250; s.color = 0xFF0000FFu;
        const size_t before = strokes();
        s.pointer(app::Down, 1, ax, py, 1.f, t);
        for (int i = 1; i <= 60; ++i) { s.pointer(app::Move, 1, ax + 0.4f * static_cast<float>(i), py, 1.f, t); run(16); CHECK(!s.dropper().on); }
        s.pointer(app::Up, 1, ax + 24.f, py, 1.f, t += 8);
        run(40);
        CHECK(strokes() == before + 1);
        // a lupa vai com o dedo: encostada a ele, seja onde for
        {
            std::vector<uint8_t> px4(400 * 300 * 4);
            ui::MaskCache masks;
            font::Font none;
            s.pointer(app::Down, 1, 200, 200, 1.f, t);
            run(400);
            for (const float x : {120.f, 200.f, 290.f}) for (const float y : {130.f, 170.f, 220.f}) {
                s.pointer(app::Move, 1, x, y, 1.f, t += 8);
                run(16);
                std::fill(px4.begin(), px4.end(), 0);
                ui::Painter g(px4.data(), 400 * 4, 400, 300, &masks);
                d.draw(g, none, 400.f, 1.f, 0.f, s.color);
                int low = 0, left = 400, right = 0;  // a beira de baixo da lupa e os lados
                for (int j = 0; j < 300; ++j) for (int i = 0; i < 400; ++i) if (static_cast<float>(j) < y - 8.f && px4[static_cast<size_t>(j * 400 + i) * 4 + 2] > 30) { low = std::max(low, j); left = std::min(left, i); right = std::max(right, i); }
                CHECK(y - static_cast<float>(low) < 16.f && std::fabs(static_cast<float>(left + right) * 0.5f - x) < 6.f);
            }
            s.pointer(app::Up, 1, 200, 200, 1.f, t += 8);
            run(40);
        }
        // a ler do ecrã: abre à hora certa, já com a cor, sem pintar nada antes; vê-se com qualquer vista, e fora da folha a cor não muda
        {
            int shots = 0;
            bool can = true;
            d.shot = [&](app::Session& S, cover::Picture* p) {
                if (!can) return false;
                ++shots;
                *p = cover::paint(cover::sceneAt(S, S.frame(), S.view(), 400, 300));
                return true;
            };
            const Xform home = s.view();
            for (const float zoom : {0.5f, 1.f, 3.f}) {
                Xform v;
                v.scale = zoom * home.scale; v.angle = 0.2f;
                float cx, cy;
                v.apply(0.45f * static_cast<float>(s.sheetW()), 0.5f * static_cast<float>(s.sheetH()), &cx, &cy);
                v.ox = 200.f - cx; v.oy = 150.f - cy;
                s.setView(v);
                s.dropMs = 300; s.color = 0xFF0000FFu; shots = 0;
                s.pointer(app::Down, 1, 200, 150, 1.f, t);
                for (int ms = 0; ms < 288; ms += 16) { s.tick(t += 16); d.tick(s, [](uint32_t, uint32_t) {}); }
                CHECK(!d.open() && !shots);
                s.tick(t += 16);
                CHECK(d.tick(s, [](uint32_t, uint32_t) {}) && d.open() && shots == 1 && s.color == 0xFFC03020u);
                s.pointer(app::Move, 1, 201, 151, 1.f, t += 8);
                run(40);
                CHECK(shots == 1);
                s.pointer(app::Up, 1, 201, 151, 1.f, t += 8);
                run(40);
                CHECK(!d.open() && s.color == 0xFFC03020u);
            }
            can = false;  // não deu para ler: pinta-se à parte, como sem GPU
            s.setView(home);
            s.color = 0xFF0000FFu;
            s.pointer(app::Down, 1, (ax + bx) * 0.5f, ay, 1.f, t);
            run(700);
            CHECK(d.open() && s.color == 0xFFC03020u);
            s.pointer(app::Up, 1, (ax + bx) * 0.5f, ay, 1.f, t += 8);
            run(40);
        }
        s.close();
    }
    ::unlink(file.c_str());
    std::printf(fails ? "%d falhas\n" : "studio_dropper_test OK\n", fails);
    return fails ? 1 : 0;
}
