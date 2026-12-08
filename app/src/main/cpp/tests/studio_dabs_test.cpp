// Testes dos toques de pincel em C++. Compilar e correr:
//   g++ -std=c++17 -O2 -I.. studio_dabs_test.cpp -o t && ./t
#include <chrono>
#include <cmath>
#include <cstdio>

#include "studio_dabs.hpp"

using namespace studio::dabs;

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHOU %s:%d  %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

static std::vector<float> line(float x0, float y0, float x1, float y1, float size, float spacing, float alpha) {
    std::vector<float> v;
    const float L = std::hypot(x1 - x0, y1 - y0);
    const int n = std::max(1, static_cast<int>(L / spacing));
    for (int i = 0; i <= n; ++i) {
        const float t = static_cast<float>(i) / n;
        v.insert(v.end(), {x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, size, 0.f, alpha});
    }
    return v;
}

static std::vector<uint32_t> run(const std::vector<float>& d, Plan& P, int kind, float hard, float flow, float bristle, float grain,
                                 const float* tex) {
    const int n = static_cast<int>(d.size() / kStride);
    P = plan(d.data(), n);
    std::vector<uint32_t> out(static_cast<size_t>(std::max(1, P.w * P.h)));
    if (P.ok) render(d.data(), n, P, kind, hard, flow, bristle, 3, grain, tex, out.data());
    return out;
}

static int alphaAt(const std::vector<uint32_t>& o, const Plan& P, float x, float y) {
    const int px = static_cast<int>((x - P.x0) * P.res), py = static_cast<int>((y - P.y0) * P.res);
    if (px < 0 || py < 0 || px >= P.w || py >= P.h) return -1;
    return static_cast<int>(o[static_cast<size_t>(py) * P.w + px] >> 24);
}

int main() {
    {  // um toque duro: cheio no meio, vazio fora
        Plan P;
        auto o = run({50, 50, 20, 0, 1}, P, 0, 1.f, 1.f, 0.f, 0.f, nullptr);
        CHECK(P.ok);
        CHECK(alphaAt(o, P, 50, 50) == 255);
        CHECK(alphaAt(o, P, 50, 61) == 0 || alphaAt(o, P, 50, 61) == -1);
        CHECK((o[0] & 0x00FFFFFFu) == 0x00FFFFFFu);   // branco
    }
    {  // uma linha de toques duros: opacidade uniforme ao longo do traço (sem buracos)
        Plan P;
        auto o = run(line(10, 40, 200, 40, 12, 1.f, 1.f), P, 0, 1.f, 1.f, 0.f, 0.f, nullptr);
        for (float x = 20; x < 190; x += 7) CHECK(alphaAt(o, P, x, 40) == 255);
    }
    {  // fluxo < 1: os toques acumulam (mais toques = mais opacidade, nunca passa de 255)
        Plan P1, P2;
        auto a = run(line(10, 40, 12, 40, 20, 4.f, 1.f), P1, 0, 1.f, 0.3f, 0.f, 0.f, nullptr);
        auto b = run(line(10, 40, 60, 40, 20, 4.f, 1.f), P2, 0, 1.f, 0.3f, 0.f, 0.f, nullptr);
        CHECK(alphaAt(b, P2, 35, 40) > alphaAt(a, P1, 11, 40));
        CHECK(alphaAt(b, P2, 35, 40) <= 255);
    }
    {  // textura: onde a textura vale 1 e o grão 1, não fica tinta
        std::vector<float> tex(65536, 0.f);
        for (int y = 0; y < 256; ++y) for (int x = 0; x < 256; x += 2) tex[y * 256 + x] = 1.f;   // colunas pares sem tinta
        Plan P;
        auto o = run({50, 50, 40, 0, 1}, P, 0, 1.f, 1.f, 0.f, 1.f, tex.data());
        CHECK(alphaAt(o, P, 51, 50) == 255 || alphaAt(o, P, 51.5f, 50) == 255);
        int zeros = 0, full = 0;
        for (int x = 40; x < 60; ++x) { const int a = alphaAt(o, P, static_cast<float>(x) + 0.25f, 50); zeros += a == 0; full += a == 255; }
        CHECK(zeros >= 8 && full >= 8);
    }
    {  // cerdas: fios com intensidades diferentes (as linhas do toque não são todas iguais)
        Plan P;
        auto o = run({60, 60, 50, 0, 1}, P, 1, 0.f, 1.f, 1.f, 0.f, nullptr);
        int lo = 255, hi = 0;
        for (float y = 45; y < 75; y += 1.f) { const int a = alphaAt(o, P, 60, y); lo = std::min(lo, a); hi = std::max(hi, a); }
        CHECK(hi - lo > 40);
    }
    {  // pincel ENORME e muito comprido: o custo fica limitado (resolução desce) e acaba depressa
        const auto t0 = std::chrono::steady_clock::now();
        Plan P;
        auto o = run(line(0, 0, 8000, 6000, 900, 54.f, 1.f), P, 0, 0.5f, 0.5f, 0.f, 0.f, nullptr);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        CHECK(P.ok && P.res < 0.5f);
        CHECK(P.w <= kMaxSide + 1 && P.h <= kMaxSide + 1);
        CHECK(ms < 1500.0);
        std::printf("  (pincel enorme: %.0f ms, res %.3f, %dx%d)\n", ms, P.res, P.w, P.h);
    }
    {  // um traço grande normal (largura 300, 3000 px): rápido
        const auto t0 = std::chrono::steady_clock::now();
        Plan P;
        auto o = run(line(0, 0, 1800, 1000, 300, 18.f, 1.f), P, 0, 0.5f, 0.5f, 0.f, 0.f, nullptr);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        CHECK(ms < 600.0);
        std::printf("  (largura 300: %.0f ms, res %.3f, %dx%d)\n", ms, P.res, P.w, P.h);
    }
    {  // entradas inválidas não rebentam
        std::vector<float> bad = {NAN, 1, 5, 0, 1, 10, 10, -3, 0, 1};
        Plan P;
        auto o = run(bad, P, 0, 1.f, 1.f, 0.f, 0.f, nullptr);
        CHECK(!P.ok || P.w > 0);
        Plan Q = plan(nullptr, 0);
        CHECK(!Q.ok);
    }
    std::printf(g_fail ? "%d falhas\n" : "tudo certo\n", g_fail);
    return g_fail ? 1 : 0;
}
