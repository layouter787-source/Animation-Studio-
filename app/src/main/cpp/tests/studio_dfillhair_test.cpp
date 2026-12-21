// Balde com linhas finíssimas (espessura 0,3, pontas afiladas): não vaza, enche até à linha e a borda sai suave (sem degraus).
#include <cmath>
#include <cstdio>
#include <string>
#include <unistd.h>
#include "studio_dedit.hpp"
#include "studio_dfill.hpp"
#include "studio_dpaint.hpp"
using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

static pdoc::Stroke poly(const std::vector<std::pair<float, float>>& p, float w, float taper) {
    pdoc::Stroke s; s.color = 0xFF000000u; s.width = w; s.taper = taper;
    for (size_t i = 0; i < p.size(); ++i) s.pts.push_back({p[i].first, p[i].second, 0.8f, static_cast<float>(i) * 8.f});
    return s;
}
static std::vector<std::pair<float, float>> circle(float cx, float cy, float r, float gapDeg = 0.f, int n = 240) {
    std::vector<std::pair<float, float>> p;
    const float total = (360.f - gapDeg) * 3.14159265f / 180.f;
    for (int i = 0; i <= n; ++i) { const float a = total * i / n; p.push_back({cx + r * std::cos(a), cy + r * std::sin(a)}); }
    return p;
}

// A folha é opaca (fundo branco): para medir a cobertura do preenchimento pinta-se com cor e lê-se o canal vermelho (preto/branco/vermelho).
static int redness(dpaint::DocRenderer& R, int W, int x, int y) {  // 0 = branco, 255 = vermelho cheio
    const uint8_t* p = &R.pixels()[(static_cast<size_t>(y) * W + x) * 4];
    return 255 - p[1];  // o fundo branco tem G=255; o vermelho (255,0,0) tem G=0
}

static void scenario(const char* name, const std::vector<std::pair<float, float>>& shape, float w, float taper, float cx, float cy, float inR, float outR) {
    const int W = 240, H = 240;
    const std::string path = "/tmp/studio_dfillhair_" + std::to_string(::getpid()) + ".anp";
    pstore::Project P;
    CHECK(P.create(path));
    dedit::Editor ed(&P);
    ed.addLayer(0, "A", 0);
    const int64_t d0 = P.doc.layers[0].frames[0];
    ed.addStroke(d0, poly(shape, w, taper));
    CHECK(dfill::bucket(ed, P, d0, W, H, static_cast<int>(cx), static_cast<int>(cy), 0xFFFF0000u));
    dpaint::DocRenderer R(&P, W, H);
    R.render(0);
    int holes = 0, leaks = 0, levels[256] = {0};
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const float dist = std::hypot(x + 0.5f - cx, y + 0.5f - cy);
            const int red = redness(R, W, x, y);
            if (dist < inR && red < 250) ++holes;           // dentro: totalmente preenchido
            if (dist > outR && red > 0) ++leaks;            // fora: nada
            if (dist >= inR && dist <= outR) ++levels[red];
        }
    int distinct = 0;
    for (int v = 1; v < 255; ++v) if (levels[v]) ++distinct;
    std::printf("%s: buracos=%d vazamentos=%d níveis intermédios na borda=%d\n", name, holes, leaks, distinct);
    CHECK(holes == 0);
    CHECK(leaks == 0);
    CHECK(distinct >= 3);  // borda suave, não binária
    std::remove(path.c_str());
}

// Suavidade: com a tinta branca (invisível no papel branco) só se vê o preenchimento; compara a cobertura com a de um círculo ideal.
static double edgeError(float radius, float gapDeg) {
    const int W = 240, H = 240;
    const std::string path = "/tmp/studio_dfillhair3_" + std::to_string(::getpid()) + ".anp";
    pstore::Project P;
    P.create(path);
    dedit::Editor ed(&P);
    ed.addLayer(0, "A", 0);
    const int64_t d0 = P.doc.layers[0].frames[0];
    pdoc::Stroke st = poly(circle(120, 120, radius, gapDeg), 0.3f, 0.5f);
    st.color = 0xFFFFFFFFu;
    ed.addStroke(d0, st);
    dfill::bucket(ed, P, d0, W, H, 120, 120, 0xFFFF0000u);
    dpaint::DocRenderer R(&P, W, H);
    R.render(0);
    // posição da borda direita em cada linha (soma da cobertura), menos a do círculo ideal: o que sobra são os degraus
    std::vector<double> res;
    for (int y = 80; y <= 160; ++y) {
        double edge = 0;
        for (int x = 121; x < W; ++x) edge += redness(R, W, x, y) / 255.0;
        const double dy = y + 0.5 - 120.0;
        res.push_back(edge - (std::sqrt(static_cast<double>(radius) * radius - dy * dy) - 0.5));
    }
    double mean = 0, var = 0;
    for (double v : res) mean += v;
    mean /= res.size();
    for (double v : res) var += (v - mean) * (v - mean);
    const double rms = std::sqrt(var / res.size());
    const double sum = rms; const int n = 1;
    std::remove(path.c_str());
    return n ? sum / n : 1.0;
}

int main() {
    const double err = edgeError(60.f, 0.f);
    std::printf("rugosidade da borda em píxeis (rms; degraus de píxel ≈ 0,29): %.3f\n", err);
    CHECK(err < 0.12);  // degraus de píxel dão ~0,29
    // círculo de espessura 0,3 com pontas afiladas que quase se tocam
    scenario("círculo 0,3 fechado", circle(120, 120, 60, 0.f), 0.3f, 0.5f, 120, 120, 58.f, 62.5f);
    // as pontas ficam a ~1,5 px uma da outra (vão real mínimo): tem de continuar sem vazar (fecho de frestas)
    scenario("círculo 0,3 com fresta de 3 graus", circle(120, 120, 60, 3.f), 0.3f, 0.5f, 120, 120, 58.f, 62.5f);
    // pentágono fino (diagonais, onde um traço de 0,3 tem píxeis com opacidade 0)
    std::vector<std::pair<float, float>> pent;
    for (int i = 0; i <= 5; ++i) { const float a = (i * 72.f - 90.f) * 3.14159265f / 180.f; pent.push_back({120 + 70 * std::cos(a), 125 + 70 * std::sin(a)}); }
    {
        const int W = 240, H = 240;
        const std::string path = "/tmp/studio_dfillhair2_" + std::to_string(::getpid()) + ".anp";
        pstore::Project P;
        CHECK(P.create(path));
        dedit::Editor ed(&P);
        ed.addLayer(0, "A", 0);
        const int64_t d0 = P.doc.layers[0].frames[0];
        ed.addStroke(d0, poly(pent, 0.3f, 0.5f));
        CHECK(dfill::bucket(ed, P, d0, W, H, 120, 125, 0xFFFF0000u));
        dpaint::DocRenderer R(&P, W, H);
        R.render(0);
        CHECK(redness(R, W, 120, 125) > 250);
        CHECK(redness(R, W, 5, 5) == 0);
        CHECK(redness(R, W, 235, 235) == 0);
        CHECK(redness(R, W, 5, 235) == 0);
        CHECK(redness(R, W, 235, 5) == 0);
        std::remove(path.c_str());
    }
    if (fails) { std::printf("%d falhas\n", fails); return 1; }
    std::printf("studio_dfillhair_test OK\n");
    return 0;
}
