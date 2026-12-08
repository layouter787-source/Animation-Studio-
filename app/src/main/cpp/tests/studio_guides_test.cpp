// Testes das réguas e ferramentas de apoio. Compilar e correr:
//   g++ -std=c++17 -O2 -I.. studio_guides_test.cpp -o t && ./t
#include <cmath>
#include <cstdio>

#include "studio_guides.hpp"

using namespace studio::guides;

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHOU %s:%d  %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

int main() {
    float x, y, d;
    {  // reta horizontal por (0,50): o ponto cai na reta
        Guide g; g.kind = LINE; g.cx = 0; g.cy = 50; g.rot = 0;
        snap(g, 30, 57, &x, &y, &d);
        CHECK(std::fabs(x - 30) < 1e-4f && std::fabs(y - 50) < 1e-4f && std::fabs(d - 7) < 1e-4f);
        g.rot = 3.14159265f / 4.f;  // diagonal
        snap(g, 10, 0, &x, &y, &d);
        CHECK(std::fabs((y - 50) - (x - 0)) < 1e-3f);   // pertence à diagonal
    }
    {  // círculo de raio 100: o ponto fica a 100 do centro, na mesma direção
        Guide g; g.kind = ELLIPSE; g.cx = 200; g.cy = 200; g.a = 100; g.b = 100;
        snap(g, 330, 200, &x, &y, &d);
        CHECK(std::fabs(x - 300) < 0.05f && std::fabs(y - 200) < 0.05f);
        snap(g, 200, 120, &x, &y, &d);   // por dentro
        CHECK(std::fabs(x - 200) < 0.05f && std::fabs(y - 100) < 0.05f);
    }
    {  // elipse 100x50 rodada 90°: o semieixo maior fica na vertical
        Guide g; g.kind = ELLIPSE; g.cx = 0; g.cy = 0; g.a = 100; g.b = 50; g.rot = 3.14159265f / 2.f;
        snap(g, 0, 300, &x, &y, &d);
        CHECK(std::fabs(x) < 0.1f && std::fabs(y - 100) < 0.1f);
    }
    {  // retângulo 80x40 (meias-dimensões): ponto fora vai para a aresta
        Guide g; g.kind = RECT; g.cx = 0; g.cy = 0; g.a = 40; g.b = 20;
        snap(g, 100, 5, &x, &y, &d);
        CHECK(std::fabs(x - 40) < 1e-3f && std::fabs(y - 5) < 1e-3f);
        snap(g, 10, 0, &x, &y, &d);       // por dentro, mais perto da aresta de cima/baixo
        CHECK(std::fabs(std::fabs(y) - 20) < 1e-3f);
    }
    {  // espelho vertical (eixo local x rodado 90° = eixo vertical em x=100): (60,30) -> (140,30)
        Guide g; g.kind = MIRROR; g.cx = 100; g.cy = 0; g.rot = 3.14159265f / 2.f;
        const float p[2] = {60, 30};
        auto m = mirror(g, p, 1);
        CHECK(m.size() == 2 && std::fabs(m[0] - 140) < 1e-3f && std::fabs(m[1] - 30) < 1e-3f);
        g.count = 6;
        auto r = mirror(g, p, 1);
        CHECK(r.size() == 10);   // 5 cópias radiais
        CHECK(std::fabs(std::hypot(r[0] - 100, r[1]) - std::hypot(-40.f, 30.f)) < 1e-2f);
    }
    {  // ferramentas de apoio
        auto sq = shape(S_SQUARE, 10, 10, 60, 30, 1.f);   // quadrado de lado 50 (maior arrasto)
        float mnx = 1e9, mxx = -1e9, mny = 1e9, mxy = -1e9;
        for (size_t i = 0; i + 1 < sq.size(); i += 2) { mnx = std::min(mnx, sq[i]); mxx = std::max(mxx, sq[i]); mny = std::min(mny, sq[i + 1]); mxy = std::max(mxy, sq[i + 1]); }
        CHECK(std::fabs((mxx - mnx) - 50) < 1e-3f && std::fabs((mxy - mny) - 50) < 1e-3f);
        CHECK(std::fabs(sq[0] - sq[sq.size() - 2]) < 1e-3f && std::fabs(sq[1] - sq[sq.size() - 1]) < 1e-3f);   // fecha
        auto re = shape(S_RECT, 0, 0, 80, 20, 1.f);
        mxx = -1e9; mxy = -1e9;
        for (size_t i = 0; i + 1 < re.size(); i += 2) { mxx = std::max(mxx, re[i]); mxy = std::max(mxy, re[i + 1]); }
        CHECK(std::fabs(mxx - 80) < 1e-3f && std::fabs(mxy - 20) < 1e-3f);
        auto el = shape(S_ELLIPSE, 0, 0, 100, 40, 1.f);
        for (size_t i = 0; i + 1 < el.size(); i += 2) {
            const float u = (el[i] - 50) / 50, v = (el[i + 1] - 20) / 20;
            CHECK(std::fabs(u * u + v * v - 1) < 1e-3f);
        }
        auto ci = shape(S_CIRCLE, 0, 0, 100, 40, 1.f);   // círculo: diâmetro = maior arrasto
        for (size_t i = 0; i + 1 < ci.size(); i += 2) CHECK(std::fabs(std::hypot(ci[i] - 50, ci[i + 1] - 50) - 50) < 1e-2f);
        auto ln = shape(S_LINE, 0, 0, 30, 40, 1.f);
        CHECK(ln.size() >= 4 && std::fabs(ln[ln.size() - 2] - 30) < 1e-3f && std::fabs(ln[ln.size() - 1] - 40) < 1e-3f);
        CHECK(shape(0, 0, 0, 1, 1, 1.f).empty());
    }
    std::printf(g_fail ? "%d falhas\n" : "tudo certo\n", g_fail);
    return g_fail ? 1 : 0;
}
