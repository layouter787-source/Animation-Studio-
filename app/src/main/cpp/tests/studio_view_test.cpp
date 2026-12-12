#include <cmath>
#include <cstdio>
#include "../studio_view.hpp"
using namespace studio::canvas;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

// Área vermelha (em pixéis do ecrã) de uma vista.
static double redArea(const std::vector<uint8_t>& o) {
    double a = 0;
    for (size_t i = 0; i < o.size(); i += 4) a += ((double)o[i] - o[i + 1]) / 255.0;  // vermelho puro: R-G = 255; fundo e cinzento: 0
    return a;
}

int main() {
    Layer L(256, 256);
    uint8_t red[3] = {255, 0, 0};
    L.stampDab(128, 128, 40, 1.f, 1.f, red, false);
    Pyramid P(L);
    CHECK(P.levelCount() >= 2);
    CHECK(P.levelFor(1.5f) == 0 && P.levelFor(1.f) == 0);
    CHECK(P.levelFor(0.5f) == 1 && P.levelFor(0.25f) == 2);

    uint8_t white[3] = {255, 255, 255}, grey[3] = {40, 40, 40};
    const double disc = 3.14159265 * 40 * 40;
    std::vector<uint8_t> out;
    // A mesma folha em vários zooms: a área vermelha tem de acompanhar scale^2 (sem saltos entre níveis).
    for (float s : {0.2f, 0.3f, 0.5f, 0.7f, 1.f, 1.5f, 2.f, 3.f}) {
        View v{s, 10.f, 10.f, (int)(256 * s) + 20, (int)(256 * s) + 20};
        composeView({&P}, {&L}, {1.f}, white, grey, v, out);
        double a = redArea(out), want = disc * s * s;
        CHECK(std::fabs(a - want) / want < 0.06);
        // O centro do disco é vermelho opaco e um canto da folha é o fundo.
        int cx = (int)(10 + 128 * s), cy = (int)(10 + 128 * s);
        const uint8_t* c = &out[((size_t)cy * v.w + cx) * 4];
        CHECK(c[0] == 255 && c[1] == 0 && c[2] == 0);
        const uint8_t* e = &out[((size_t)(10 + 2) * v.w + (10 + 2)) * 4];
        CHECK(e[0] == 255 && e[1] == 255 && e[2] == 255);
        // Fora da folha vê-se a cor de fora.
        CHECK(out[0] == 40);
    }
    // Zonas sujas: apagar o centro e refazer só essa área actualiza os mips.
    L.beginStroke();
    uint8_t none[3] = {0, 0, 0};
    Rect r = L.stampDab(128, 128, 60, 1.f, 1.f, none, true);
    L.endStroke();
    P.refresh(r);
    View v{0.25f, 0.f, 0.f, 64, 64};
    composeView({&P}, {&L}, {1.f}, white, grey, v, out);
    CHECK(redArea(out) < 1.0);
    // Opacidade da camada.
    Layer M(128, 128);
    M.stampDab(64, 64, 30, 1.f, 1.f, red, false);
    Pyramid Q(M);
    View w{1.f, 0.f, 0.f, 128, 128};
    composeView({&Q}, {&M}, {0.5f}, white, grey, w, out);
    const uint8_t* m = &out[(64 * 128 + 64) * 4];
    CHECK(m[0] == 255 && m[1] >= 126 && m[1] <= 129);
    if (!fails) std::printf("view ok\n");
    return fails ? 1 : 0;
}
