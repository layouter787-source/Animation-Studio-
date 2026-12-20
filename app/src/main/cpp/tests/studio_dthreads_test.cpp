// Composição com desenhos pintados em paralelo: dá exatamente os mesmos píxeis que pintar um a um, e todos os desenhos entram na cache.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <unistd.h>
#include "studio_dedit.hpp"
#include "studio_dpaint.hpp"
using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

static pdoc::Stroke wave(int seed, const char* brush, float w) {
    pdoc::Stroke s; s.color = 0xFF204080u; s.width = w; s.taper = 0.5f; s.brush = brush;
    const float x0 = 20.f + (seed * 37) % 200, y0 = 30.f + (seed * 53) % 200;
    for (int i = 0; i < 60; ++i) s.pts.push_back({x0 + i * 3.f, y0 + std::sin(i * 0.3f + seed) * 20.f, 0.3f + 0.7f * std::fabs(std::sin(i * 0.1f)), i * 8.f});
    return s;
}

int main() {
    const int W = 420, H = 320;
    const std::string path = "/tmp/studio_dthreads_test_" + std::to_string(::getpid()) + ".anp";
    pstore::Project P;
    CHECK(P.create(path));
    dedit::Editor ed(&P);
    const char* brushes[] = {"", "pencil_hb", "charcoal_comp", "marker", "ink_sumi", "flat", "eraser_texture", ""};
    for (int i = 0; i < 8; ++i) {
        ed.addLayer(i, "L" + std::to_string(i), 0);
        for (int k = 0; k < 3; ++k) ed.addStroke(P.doc.layers[static_cast<size_t>(i)].frames[0], wave(i * 5 + k, brushes[(i + k) % 8], 8.f + 3.f * k));
    }
    dpaint::DocRenderer seq(&P, W, H), par(&P, W, H);
    seq.compositor().threads = 1;
    par.compositor().threads = 4;
    seq.render(0);
    par.render(0);
    CHECK(seq.pixels().size() == par.pixels().size());
    CHECK(std::memcmp(seq.pixels().data(), par.pixels().data(), seq.pixels().size()) == 0);
    CHECK(par.compositor().cache.painted() == 8);
    CHECK(par.compositor().cache.count() == 8);
    // segunda composição: tudo em cache, nada repintado
    par.compositor().invalidateAll();
    par.render(0);
    CHECK(par.compositor().cache.painted() == 8);
    CHECK(std::memcmp(seq.pixels().data(), par.pixels().data(), seq.pixels().size()) == 0);
    std::remove(path.c_str());
    if (fails) { std::printf("%d falhas\n", fails); return 1; }
    std::printf("studio_dthreads_test OK\n");
    return 0;
}
