// Testes dos toques com pontas naturais. Compilar e correr: g++ -std=c++17 -O2 -I.. studio_nib_test.cpp -o t && ./t
#include <cmath>
#include <cstdio>

#include "studio_nib.hpp"

using namespace studio;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHOU %s:%d  %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

static std::vector<nib::S> line(float len, float totalMs) {  // 40 intervalos em [totalMs] ms
    std::vector<nib::S> v;
    for (int i = 0; i <= 40; ++i) v.push_back({len * i / 40.f, 0.f, 1.f, totalMs * i / 40.f});
    return v;
}

int main() {
    for (float w : {2.f, 8.f, 30.f, 120.f}) {  // espessuras pequena e grande
        nib::Params P; P.width = w; P.spacing = 0.07f; P.minAlpha = 0.25f; P.minSize = 0.15f;
        auto d = nib::dabs(line(600.f, 400.f), P);
        const int n = brush::count(d);
        CHECK(n > 8 && n <= brush::kMaxStamps);
        float maxSize = 0.f;
        for (int i = 0; i < n; ++i) { CHECK(std::isfinite(d[5 * i]) && d[5 * i + 2] >= 0.5f); maxSize = std::max(maxSize, d[5 * i + 2]); }
        CHECK(std::fabs(maxSize - w) < 0.01f * w + 0.01f || w < 1.f);   // o corpo tem a espessura cheia
        CHECK(d[2] < w * 0.5f);                  // ponta do início afinada
        CHECK(d[5 * (n - 1) + 2] < w * 0.6f);    // e a do fim
        CHECK(d[4] < 0.5f);                      // e mais clara
        CHECK(d[5 * (n / 2) + 4] > 0.95f);       // o meio tem opacidade total
    }
    {   // velocidade: mão rápida = ponta mais comprida (mais toques afinados)
        nib::Params P; P.width = 10.f;
        auto fast = nib::dabs(line(600.f, 150.f), P), slow = nib::dabs(line(600.f, 1500.f), P);
        auto tipCount = [](const std::vector<float>& d) { int k = 0; const int n = brush::count(d); while (k < n && d[5 * k + 2] < 9.99f) ++k; return k; };
        CHECK(tipCount(fast) > tipCount(slow));
    }
    {   // pressão altera a densidade, mas mantém o diâmetro rigorosamente constante.
        nib::Params P;
        P.width = 6.f; P.spacing = 0.08f; P.startTip = 0.f; P.endTip = 0.f;
        P.minSize = 1.f; P.speedAlpha = 0.f; P.pressureAlpha = 0.8f;
        std::vector<nib::S> varying;
        for (int i = 0; i <= 20; ++i) varying.push_back({i * 5.f, 0.f, 0.15f + 0.85f * i / 20.f, i * 8.f});
        auto d = nib::dabs(varying, P);
        CHECK(brush::count(d) > 10);
        float lowAlpha = d[4];
        float highAlpha = d[5 * (brush::count(d) - 1) + 4];
        CHECK(highAlpha > lowAlpha + 0.4f);
        for (int i = 0; i < brush::count(d); ++i) CHECK(std::fabs(d[5 * i + 2] - 6.f) < 0.001f);
    }
    {   // velocidade pode variar a densidade sem afinar o corpo da linha.
        nib::Params P; P.width = 6.f; P.startTip = 0.f; P.endTip = 0.f; P.minSize = 1.f; P.speedAlpha = 1.f;
        auto fast = nib::dabs(line(600.f, 150.f), P);
        auto slow = nib::dabs(line(600.f, 1500.f), P);
        CHECK(fast[4] < slow[4]);
        CHECK(std::fabs(fast[2] - slow[2]) < 0.001f);
    }
    {   // determinismo e um só ponto
        nib::Params P; P.width = 6.f; P.jitter = 0.05f; P.seed = 7;
        auto a = nib::dabs(line(300.f, 300.f), P), b = nib::dabs(line(300.f, 300.f), P);
        CHECK(a == b);
        auto one = nib::dabs({{5.f, 5.f, 1.f, 0.f}}, P);
        CHECK(brush::count(one) == 1);
        CHECK(nib::dabs({}, P).empty());
    }
    std::printf(g_fail ? "%d falhas\n" : "tudo certo\n", g_fail);
    return g_fail ? 1 : 0;
}
