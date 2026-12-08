// g++ -std=c++17 -O2 -Wall -I.. studio_select_test.cpp -o t && ./t
#include <cstdio>
#include "studio_select.hpp"

using namespace studio::sel;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHOU %s:%d  %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)
static long long count(const Mask& m) { long long n = 0; for (auto v : m) n += v ? 1 : 0; return n; }

int main() {
    const int W = 40, H = 30;
    {  // retângulo e elipse (k=1)
        Mask r = shape(W, H, 1, 5, 5, 15, 15, false);
        CHECK(count(r) == 100);
        Mask e = shape(W, H, 1, 5, 5, 15, 15, true);
        CHECK(count(e) < 100 && count(e) > 60);
        CHECK(e[idx(10, 10, W)] == 1 && e[idx(5, 5, W)] == 0);
        Mask r2 = shape(W * 2, H * 2, 2, 5, 5, 15, 15, false);  // k=2: mesma área em unidades da folha
        CHECK(count(r2) == 400);
        CHECK(count(shape(W, H, 1, 5, 5, 5, 15, false)) == 0);
    }
    {  // polígono: triângulo; laço que se cruza fica todo selecionado
        const float tri[] = {0, 0, 20, 0, 0, 20};
        Mask t = polygon(W, H, 1, tri, 3);
        CHECK(count(t) > 180 && count(t) < 220);
        CHECK(t[idx(2, 2, W)] == 1 && t[idx(18, 18, W)] == 0);
        const float bow[] = {0, 0, 10, 10, 10, 0, 0, 10};  // gravata: dois triângulos
        CHECK(count(polygon(W, H, 1, bow, 4)) > 40);
        CHECK(count(polygon(W, H, 1, tri, 2)) == 0);
    }
    {  // varinha
        std::vector<uint32_t> px(W * H, 0xFFFFFFFFu);
        for (int y = 5; y < 15; ++y) for (int x = 5; x < 15; ++x) px[idx(x, y, W)] = 0xFF000000u;       // quadrado preto
        for (int y = 20; y < 25; ++y) for (int x = 20; x < 25; ++x) px[idx(x, y, W)] = 0xFF000000u;    // outro preto, separado
        Mask a = wand(px.data(), W, H, 8, 8, 10, true);
        CHECK(count(a) == 100);
        Mask g = wand(px.data(), W, H, 8, 8, 10, false);
        CHECK(count(g) == 125);
        Mask bg = wand(px.data(), W, H, 0, 0, 10, true);
        CHECK(count(bg) == W * H - 125);
        std::vector<uint32_t> soft(W * H, 0xFF808080u);
        soft[idx(1, 1, W)] = 0xFF8A8A8Au;
        CHECK(count(wand(soft.data(), W, H, 0, 0, 5, true)) == W * H - 1);
        CHECK(count(wand(soft.data(), W, H, 0, 0, 12, true)) == W * H);
        std::vector<uint32_t> clear(W * H, 0x00123456u);
        clear[idx(3, 3, W)] = 0x00FFFFFFu;  // transparente com RGB diferente: mesmo vazio
        CHECK(count(wand(clear.data(), W, H, 0, 0, 0, true)) == W * H);
        CHECK(count(wand(px.data(), W, H, -1, 0, 10, true)) == 0);
    }
    {  // combinar e inverter
        Mask a = shape(W, H, 1, 0, 0, 10, 10, false), b = shape(W, H, 1, 5, 5, 15, 15, false);
        CHECK(count(combine(a, b, ADD)) == 175);
        CHECK(count(combine(a, b, SUBTRACT)) == 75);
        CHECK(count(combine(a, b, INTERSECT)) == 25);
        CHECK(count(combine(a, b, REPLACE)) == 100);
        CHECK(count(invert(a)) == W * H - 100);
    }
    {  // expandir, contrair, suavizar
        Mask a = shape(W, H, 1, 10, 10, 20, 20, false);
        Mask g = grow(a, W, H, 3);
        CHECK(count(g) > 100 && count(g) < 16 * 16);               // disco: cantos arredondados
        CHECK(g[idx(7, 15, W)] == 1 && g[idx(6, 15, W)] == 0 && g[idx(7, 7, W)] == 0);
        Mask s = resize(a, W, H, -2);
        CHECK(count(s) == 36);
        CHECK(count(resize(a, W, H, 0)) == 100);
        Mask dente = a;
        dente[idx(15, 9, W)] = 1;                                  // dente de 1 célula
        Mask sm = smooth(dente, W, H, 2);
        CHECK(sm[idx(15, 9, W)] == 0);
        CHECK(sm[idx(15, 15, W)] == 1);
        Mask hole = a;
        hole[idx(15, 15, W)] = 0;
        CHECK(smooth(hole, W, H, 2)[idx(15, 15, W)] == 1);          // buraco tapado
    }
    {  // caixa, recorte, contorno
        Mask a = shape(W, H, 1, 10, 12, 20, 18, false);
        Box b = bounds(a, W, H);
        CHECK(b.x0 == 10 && b.x1 == 20 && b.y0 == 12 && b.y1 == 18 && b.count == 60);
        Box e = bounds(Mask(W * H, 0), W, H);
        CHECK(e.count == 0 && e.x1 == 0);
        Mask c = crop(a, W, H, 10, 12, 20, 18);
        CHECK(c.size() == 60 && count(c) == 60);
        CHECK(crop(a, W, H, 5, 5, 5, 9).empty());
        std::vector<float> o = outline(a, W, H, 1);
        CHECK(o.size() == 4 * 4);  // um retângulo: 4 segmentos
        std::vector<float> o2 = outline(shape(W * 2, H * 2, 2, 10, 12, 20, 18, false), W * 2, H * 2, 2);
        CHECK(o2.size() == 16 && o2[0] == 10.f);  // em unidades da folha
        CHECK(outline(Mask(W * H, 0), W, H, 1).empty());
    }
    if (g_fail == 0) std::printf("TUDO OK\n");
    return g_fail == 0 ? 0 : 1;
}
