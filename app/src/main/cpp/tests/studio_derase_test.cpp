#include <cmath>
#include <cstdio>
#include <string>
#include <unistd.h>
#include "studio_derase.hpp"
#include "studio_dfill.hpp"
using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

static pdoc::Stroke line(float x0, float y0, float x1, float y1, float w = 6.f) {
    pdoc::Stroke s; s.color = 0xFF000000u; s.width = w; s.taper = 0.f;
    for (int i = 0; i <= 20; ++i) s.pts.push_back({x0 + (x1 - x0) * i / 20.f, y0 + (y1 - y0) * i / 20.f, 1.f, i * 8.f});
    return s;
}

int main() {
    const int W = 100, H = 100;
    const std::string path = "/tmp/studio_derase_test_" + std::to_string(::getpid()) + ".anp";
    pstore::Project P;
    CHECK(P.create(path));
    dedit::Editor ed(&P);
    ed.addLayer(0, "L", 0);
    const int64_t d = P.doc.layers[0].frames[0];
    ed.addStroke(d, line(10, 20, 90, 20));   // 0: horizontal
    ed.addStroke(d, line(10, 60, 90, 60));   // 1: horizontal, mais abaixo
    ed.addStroke(d, line(50, 5, 50, 95));    // 2: vertical, cruza 0 e 1
    // 3: preenchimento num quadrado 70..90 x 70..90
    std::vector<uint8_t> mask(W * H, 0);
    for (int y = 70; y < 90; ++y) for (int x = 70; x < 90; ++x) mask[y * W + x] = 1;
    CHECK(dfill::addFill(ed, P, d, dfill::encode(mask, W, H), 0xFFFF0000u));
    // 4: traço de apagar (nunca é apanhado)
    { pdoc::Stroke e = line(10, 40, 90, 40, 8.f); e.erase = true; ed.addStroke(d, e); }
    ed.clearHistory();

    // geometria
    CHECK(std::fabs(derase::distPointSeg(5, 5, 0, 0, 10, 0) - 5.f) < 1e-4f);
    CHECK(derase::distSegSeg(0, 0, 10, 10, 0, 10, 10, 0) == 0.f);
    CHECK(std::fabs(derase::distSegSeg(0, 0, 10, 0, 0, 5, 10, 5) - 5.f) < 1e-4f);

    // um toque longe de tudo não apanha nada
    const float far[] = {30, 40};
    CHECK(derase::hit(P, d, far, 1, 2.f).empty());
    CHECK(derase::eraseWhole(ed, P, d, far, 1, 2.f) == 0 && ed.undoCount() == 0);

    // um risco que atravessa só o traço 1 (rápido: dois pontos afastados, o traço está entre eles)
    const float sweep[] = {20, 50, 20, 70};
    std::vector<size_t> h = derase::hit(P, d, sweep, 2, 2.f);
    CHECK(h.size() == 1 && h[0] == 1);
    // a borracha larga apanha-o a uma certa distância, a fina não
    const float near[] = {30, 66};
    CHECK(derase::hit(P, d, near, 1, 2.f).empty());
    CHECK(!derase::hit(P, d, near, 1, 4.f).empty());

    // o traço vertical corta os dois horizontais: apaga os 3 de uma vez e é um só passo
    const float cut[] = {50, 0, 50, 100};
    CHECK(derase::eraseWhole(ed, P, d, cut, 2, 1.f) == 3);
    CHECK(P.doc.drawings[d].strokes.size() == 2 && ed.undoCount() == 1);
    CHECK(ed.undo());
    CHECK(P.doc.drawings[d].strokes.size() == 5);

    // só tinta: não toca no preenchimento; só preenchimento: não toca na tinta
    const float over[] = {80, 80};
    CHECK(derase::hit(P, d, over, 1, 2.f, derase::kInk).empty());
    std::vector<size_t> hf = derase::hit(P, d, over, 1, 2.f, derase::kFill);
    CHECK(hf.size() == 1 && hf[0] == 3);
    const float outside[] = {60, 80};  // a 10 do quadrado
    CHECK(derase::hit(P, d, outside, 1, 3.f, derase::kFill).empty());
    // atravessar o quadrado de lado a lado sem parar nele
    const float across[] = {60, 80, 100, 80};
    CHECK(!derase::hit(P, d, across, 2, 1.f, derase::kFill).empty());

    // o traço de apagar nunca é apanhado, mesmo por cima
    const float onErase[] = {30, 40};
    CHECK(derase::hit(P, d, onErase, 1, 3.f).empty());

    // apagar o preenchimento e voltar atrás
    CHECK(derase::eraseWhole(ed, P, d, over, 1, 2.f, derase::kFill) == 1);
    CHECK(P.doc.drawings[d].strokes.size() == 4);
    CHECK(ed.undo() && P.doc.drawings[d].strokes.size() == 5);

    // desenho inexistente / sem pontos
    CHECK(derase::hit(P, 9999, cut, 2, 1.f).empty() && derase::hit(P, d, nullptr, 0, 1.f).empty());

    P.close();
    std::remove(path.c_str());
    if (fails) { std::printf("studio_derase_test: %d falhas\n", fails); return 1; }
    std::printf("studio_derase_test OK\n");
    return 0;
}
