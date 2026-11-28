// Testes da geração dos toques em C++. Compilar e correr:
//   g++ -std=c++17 -O2 -I.. studio_brush_test.cpp -o t && ./t
#include <cmath>
#include <cstdio>

#include "studio_brush.hpp"

using namespace studio::brush;

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHOU %s:%d  %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

int main() {
    {  // java.util.Random: new Random(42).nextFloat() == 0.7275637 (valor de referência do Java)
        JavaRandom r(42);
        CHECK(std::fabs(r.nextFloat() - 0.7275637f) < 1e-6f);
    }
    std::vector<P2> line;
    for (int i = 0; i <= 50; ++i) line.push_back({10.f + 6.f * i, 50.f + 10.f * std::sin(i / 5.f)});
    {  // toques: espaçados, dentro do limite, tamanho cheio no meio e menor nas pontas com taper
        const auto d = dabs(line, 10.f, 0.5f, 0.1f);
        CHECK(count(d) > 100 && count(d) <= kMaxStamps);
        CHECK(d[2] < 10.f);                         // ponta mais pequena
        CHECK(std::fabs(d[(count(d) / 2) * 5 + 2] - 10.f) < 1e-3f);
    }
    {  // o mesmo traço e a mesma semente dão os mesmos toques; outra semente, outros
        const auto a = penDabs(line, 8.f, 0.07f, 3.f, 0.25f, 0.05f, 7), b = penDabs(line, 8.f, 0.07f, 3.f, 0.25f, 0.05f, 7);
        const auto c = penDabs(line, 8.f, 0.07f, 3.f, 0.25f, 0.05f, 8);
        CHECK(a == b && a != c);
        CHECK(a[4] < 0.5f);                          // começa esbatido
    }
    {  // limite de carimbos: um traço enorme com muita densidade nunca passa de kMaxStamps
        std::vector<P2> big = {{0, 0}, {50000, 0}};
        CHECK(count(stamps(big, 20.f, GRAIN, 8, 1.f, 0.05f, 0.f, 1)) <= kMaxStamps);
        CHECK(count(dabs(big, 1.f, 0.f, 0.01f)) <= kMaxStamps);
    }
    {  // entradas vazias e um ponto
        CHECK(dabs({}, 5.f, 0.f, 0.1f).empty());
        CHECK(count(dabs({{1, 2}}, 5.f, 0.f, 0.1f)) == 1);
        CHECK(count(stamps({{1, 2}}, 5.f, DOT, 2, 0.f, 0.2f, 0.f, 1)) == 2);
    }
    {  // linhas paralelas: n linhas, mesmo número de pontos, afastadas
        const auto p = parallel(line, 20.f, 3);
        CHECK(p[2] == 3.f);
        const int m = static_cast<int>(p[1]);
        CHECK(static_cast<int>(p.size()) == 3 + 3 * m * 2);
        const float y0 = p[3 + 1], y1 = p[3 + m * 2 + 1];
        CHECK(std::fabs(y0 - y1) > 5.f);
    }
    std::printf(g_fail ? "%d falhas\n" : "tudo certo\n", g_fail);
    return g_fail ? 1 : 0;
}
