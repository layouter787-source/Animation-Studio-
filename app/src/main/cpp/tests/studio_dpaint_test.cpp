// Teste do pintor de documento: um projeto em disco com tinta, balde e camadas independentes, composto em frames.
#include <cstdio>
#include <cstdlib>
#include <string>
#include <unistd.h>

#include "studio_dpaint.hpp"

using namespace studio;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHOU %s:%d: %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static bool is(const std::vector<uint8_t>& px, int w, int x, int y, int r, int g, int b, int tol = 2) {
    const uint8_t* p = px.data() + (static_cast<size_t>(y) * w + x) * 4;
    return std::abs(p[0] - r) <= tol && std::abs(p[1] - g) <= tol && std::abs(p[2] - b) <= tol;
}

int main() {
    const int W = 200, H = 120;
    const std::string dir = "/tmp/studio_dpaint_test_" + std::to_string(::getpid());
    CHECK(::system(("mkdir -p " + dir).c_str()) == 0);
    pstore::Project p;
    CHECK(p.create(dir + "/p.anp"));
    p.setScene(0, 0, 100);
    pdoc::Layer bg; bg.id = 1; bg.name = "Fundo"; bg.frames = {10}; bg.drawingIds = {10}; bg.tail = pdoc::TailHold;
    pdoc::Layer ink; ink.id = 2; ink.name = "Tinta"; ink.frames = {11, 12}; ink.drawingIds = {11, 12}; ink.tail = pdoc::TailEmpty;
    p.setLayer(0, bg); p.setLayer(1, ink);

    // desenho 10: balde azul (células de 10 unidades; 4x3 células ligadas a partir de (2,2))
    p.beginDrawing(10);
    {
        std::vector<float> xy = {0, 0};
        const int32_t fill[] = {2, 2, 4, 3, 0x41200000 /* 10.0f */, 0, 12};  // desligado 0, ligado 12 = tudo
        pstore::StrokeIn s;
        s.color = 0xFF0000FFu; s.xy = xy.data(); s.n = 1; s.fill = fill; s.fillLen = 7;
        CHECK(p.addStroke(s));
    }
    p.endDrawing();
    // desenhos 11 e 12: um traço preto contínuo, em sítios diferentes
    for (int k = 0; k < 2; ++k) {
        p.beginDrawing(11 + k);
        std::vector<float> xy, pr, tm;
        for (int i = 0; i <= 30; ++i) { xy.push_back(100.f + i * 2.f); xy.push_back(20.f + k * 60.f); pr.push_back(1.f); tm.push_back(i * 8.f); }
        pstore::StrokeIn s;
        s.color = 0xFF000000u; s.width = 10.f; s.taper = 0.f; s.hardness = 1.f; s.brush = "";
        s.xy = xy.data(); s.pressure = pr.data(); s.time = tm.data(); s.n = 31;
        CHECK(p.addStroke(s));
        p.endDrawing();
    }
    CHECK(p.commit().ok);

    dpaint::DocRenderer r(&p, W, H);
    canvas::Rect ch = r.render(0);
    CHECK(!ch.empty());
    CHECK(is(r.pixels(), W, 30, 30, 0, 0, 255));          // balde
    CHECK(is(r.pixels(), W, 130, 20, 0, 0, 0));           // tinta, frame 0
    CHECK(is(r.pixels(), W, 130, 80, 255, 255, 255));     // a tinta do frame 1 ainda não
    CHECK(is(r.pixels(), W, 5, 5, 255, 255, 255));        // fora de tudo
    r.render(1);
    CHECK(is(r.pixels(), W, 130, 20, 255, 255, 255));
    CHECK(is(r.pixels(), W, 130, 80, 0, 0, 0));
    CHECK(is(r.pixels(), W, 30, 30, 0, 0, 255));          // o fundo (1 frame, segura) continua no frame 1
    r.render(2);                                          // depois do fim da camada de tinta: some; o fundo fica
    CHECK(is(r.pixels(), W, 130, 80, 255, 255, 255));
    CHECK(is(r.pixels(), W, 30, 30, 0, 0, 255));
    CHECK(r.render(2).empty());
    if (failures) { std::printf("studio_dpaint_test: %d falhas\n", failures); return 1; }
    std::printf("studio_dpaint_test OK\n");
    return 0;
}
