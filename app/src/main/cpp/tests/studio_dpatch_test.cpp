// Pintura incremental: acrescentar traços a um desenho em cache pinta só os novos e dá exatamente o mesmo resultado que repintar tudo.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <unistd.h>
#include "studio_dedit.hpp"
#include "studio_dfill.hpp"
#include "studio_dpaint.hpp"
using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

static pdoc::Stroke wave(int seed, const char* brush, float w, bool erase = false) {
    pdoc::Stroke s; s.color = 0xFF204080u; s.width = w; s.taper = 0.5f; s.brush = brush; s.erase = erase;
    const float x0 = 10.f + (seed * 37) % 120, y0 = 15.f + (seed * 53) % 90;
    for (int i = 0; i < 40; ++i) s.pts.push_back({x0 + i * 2.f, y0 + std::sin(i * 0.3f + seed) * 12.f, 0.3f + 0.7f * std::fabs(std::sin(i * 0.1f)), i * 8.f});
    return s;
}

static bool same(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b) { return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size()) == 0; }

int main() {
    const int W = 200, H = 120;
    const std::string path = "/tmp/studio_dpatch_test_" + std::to_string(::getpid()) + ".anp";
    pstore::Project P;
    CHECK(P.create(path));
    dedit::Editor ed(&P);
    ed.addLayer(0, "A", 0);
    ed.addLayer(1, "B", 0);
    const int64_t d0 = P.doc.layers[0].frames[0], d1 = P.doc.layers[1].frames[0];

    dpaint::DocRenderer R(&P, W, H);
    ed.onDrawingChanged = [&](int64_t id) { R.drawingChanged(id); };
    ed.onStrokesAppended = [&](int64_t id, size_t first, size_t n) { R.strokesAppended(id, first, n); };
    ed.onStrokesTruncated = [&](int64_t id, size_t newSize) { R.strokesTruncated(id, newSize); };
    auto fresh = [&]() { dpaint::DocRenderer F(&P, W, H); F.render(0); return F.pixels(); };

    ed.addStroke(d1, wave(1, "", 10.f));
    ed.addStroke(d0, wave(2, "pencil_hb", 12.f));
    R.render(0);
    CHECK(same(R.pixels(), fresh()));
    const uint64_t painted0 = R.compositor().cache.painted();

    // acrescentar traços de vários tipos: continua igual a repintar tudo e não repinta desenhos
    ed.addStroke(d0, wave(3, "", 14.f));
    CHECK(!R.render(0).empty());
    CHECK(same(R.pixels(), fresh()));
    ed.addStroke(d0, wave(4, "pencil_hb", 8.f));
    R.render(0);
    CHECK(same(R.pixels(), fresh()));
    ed.addStroke(d0, wave(3, "", 24.f, true));  // borracha de píxeis por cima
    R.render(0);
    CHECK(same(R.pixels(), fresh()));
    CHECK(R.compositor().cache.painted() == painted0);  // até aqui nada foi repintado de raiz
    std::vector<uint8_t> mask(W * H, 0);
    for (int y = 60; y < 100; ++y) for (int x = 120; x < 180; ++x) mask[y * W + x] = 1;
    CHECK(dfill::addFill(ed, P, d1, dfill::encode(mask, W, H), 0xFFFF8000u));
    R.render(0);
    CHECK(same(R.pixels(), fresh()));
    CHECK(R.compositor().cache.painted() == painted0 + 1);  // com um preenchimento no desenho, repinta-se uma vez (a ordem muda)

    // desfazer repinta de raiz; refazer volta a ser incremental
    CHECK(ed.undo());
    R.render(0);
    CHECK(same(R.pixels(), fresh()));
    const uint64_t afterUndo = R.compositor().cache.painted();
    CHECK(afterUndo > painted0);  // o preenchimento sai: repinta-se (a cache tinha invalidado ao entrar)
    CHECK(ed.redo());
    R.render(0);
    CHECK(same(R.pixels(), fresh()));

    // um grupo de traços (um passo) e desfazê-lo
    ed.beginGroup();
    ed.addStroke(d0, wave(5, "", 6.f)); ed.addStroke(d0, wave(6, "pencil_hb", 9.f));
    ed.endGroup();
    R.render(0);
    CHECK(same(R.pixels(), fresh()));
    const uint64_t beforeUndoGroup = R.compositor().cache.painted();
    CHECK(ed.undo());
    R.render(0);
    CHECK(same(R.pixels(), fresh()));
    CHECK(R.compositor().cache.painted() == beforeUndoGroup);  // desfazer um acrescento volta atrás só nos tiles tocados
    // refazer o grupo de tinta é incremental (sem preenchimentos no desenho 0)
    const uint64_t beforeRedo = R.compositor().cache.painted();
    CHECK(ed.redo());
    R.render(0);
    CHECK(same(R.pixels(), fresh()));
    CHECK(R.compositor().cache.painted() == beforeRedo);

    // muitos traços e desfazer/refazer em cadeia: sempre igual a repintar tudo, sem repintar o desenho
    const uint64_t chain0 = R.compositor().cache.painted();
    for (int i = 0; i < 12; ++i) { ed.addStroke(d0, wave(20 + i, i % 2 ? "pencil_hb" : "", 5.f + i)); R.render(0); }
    CHECK(same(R.pixels(), fresh()));
    for (int i = 0; i < 12; ++i) { CHECK(ed.undo()); R.render(0); if (i % 4 == 3) CHECK(same(R.pixels(), fresh())); }
    CHECK(same(R.pixels(), fresh()));
    for (int i = 0; i < 12; ++i) { CHECK(ed.redo()); R.render(0); }
    CHECK(same(R.pixels(), fresh()));
    CHECK(R.compositor().cache.painted() == chain0);

    // desenho que não está em cache (outro frame): acrescentar não pinta nada nem falha
    ed.insertFrame(0, 1);
    const int64_t d2 = P.doc.layers[0].frames[1];
    const uint64_t before = R.compositor().cache.painted();
    ed.addStroke(d2, wave(7, "", 10.f));
    CHECK(R.compositor().cache.painted() == before);
    R.render(1);
    { dpaint::DocRenderer F(&P, W, H); F.render(1); CHECK(same(R.pixels(), F.pixels())); }

    P.close();
    std::remove(path.c_str());
    if (fails) { std::printf("studio_dpatch_test: %d falhas\n", fails); return 1; }
    std::printf("studio_dpatch_test OK\n");
    return 0;
}
