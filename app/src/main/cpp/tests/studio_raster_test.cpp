#include <cmath>
#include <cstdio>
#include "../studio_raster.hpp"
#include "../studio_ink.hpp"
using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

static double area(const raster::Mask& m) {
    double a = 0;
    for (uint8_t c : m.cov) a += c / 255.0;
    return a;
}

static void polyAdd(std::vector<float>& out, std::initializer_list<float> xy) {
    out.push_back((float)(xy.size() / 2));
    for (float v : xy) out.push_back(v);
}

int main() {
    // Quadrado alinhado: área exata; com meio pixel de desvio, a cobertura das bordas é parcial mas a área continua certa.
    {
        std::vector<float> p;
        polyAdd(p, {10.f, 10.f, 30.f, 10.f, 30.f, 30.f, 10.f, 30.f});
        CHECK(std::fabs(area(raster::fillNonZero(p, 64, 64)) - 400.0) < 0.5);
        std::vector<float> q;
        polyAdd(q, {10.5f, 10.5f, 30.5f, 10.5f, 30.5f, 30.5f, 10.5f, 30.5f});
        CHECK(std::fabs(area(raster::fillNonZero(q, 64, 64)) - 400.0) < 1.5);
    }
    // Disco (do círculo do motor de tinta): área ~ pi r^2.
    {
        std::vector<float> p;
        ink::detail::circle(p, 50.f, 50.f, 30.f);
        double a = area(raster::fillNonZero(p, 100, 100)), want = 3.14159265 * 900.0;
        CHECK(std::fabs(a - want) / want < 0.03);
    }
    // Dois quadrados com o mesmo sentido e sobrepostos: a união (não soma duas vezes).
    {
        std::vector<float> p;
        polyAdd(p, {0.f, 0.f, 20.f, 0.f, 20.f, 20.f, 0.f, 20.f});
        polyAdd(p, {10.f, 0.f, 30.f, 0.f, 30.f, 20.f, 10.f, 20.f});
        raster::Mask m = raster::fillNonZero(p, 64, 64);
        CHECK(std::fabs(area(m) - 600.0) < 0.5);
        for (uint8_t c : m.cov) CHECK(c == 0 || c == 255);
    }
    // Recorte à folha: um polígono que sai da folha só conta a parte de dentro.
    {
        std::vector<float> p;
        polyAdd(p, {-20.f, -20.f, 20.f, -20.f, 20.f, 20.f, -20.f, 20.f});
        CHECK(std::fabs(area(raster::fillNonZero(p, 64, 64)) - 400.0) < 0.5);
        std::vector<float> q;
        polyAdd(q, {100.f, 100.f, 120.f, 100.f, 120.f, 120.f, 100.f, 120.f});
        CHECK(raster::fillNonZero(q, 64, 64).empty());
    }
    // Um traço de tinta real: linha de 100 px com 10 de espessura e sem pontas -> área ~ 1000 (+ pontas redondas ~ 78).
    {
        std::vector<ink::Sample> s;
        for (int i = 0; i <= 20; ++i) s.push_back({20.f + 5.f * i, 50.f, 1.f, 10.f * i});
        ink::Params P;
        P.width = 10.f; P.startTaper = 0.f; P.endTaper = 0.f; P.smooth = 0.f;
        std::vector<float> poly = ink::outline(s, P);
        CHECK(!poly.empty());
        double a = area(raster::fillNonZero(poly, 200, 100));
        CHECK(a > 1000.0 * 0.95 && a < 1100.0 * 1.05);
    }
    // No layer: cor e opacidade; o mesmo contorno com pedaços sobrepostos não escurece onde se sobrepõem; apagar reduz o alfa.
    {
        canvas::Layer L(128, 128);
        std::vector<float> p;
        polyAdd(p, {10.f, 10.f, 70.f, 10.f, 70.f, 50.f, 10.f, 50.f});
        polyAdd(p, {40.f, 10.f, 100.f, 10.f, 100.f, 50.f, 40.f, 50.f});
        uint8_t red[3] = {200, 20, 20};
        canvas::Rect r = raster::fillLayer(L, p, red, 0.5f, false);
        CHECK(!r.empty());
        uint8_t a[4], b[4], c[4];
        L.pixel(20, 30, a);   // só no primeiro
        L.pixel(55, 30, b);   // na sobreposição
        L.pixel(90, 30, c);   // só no segundo
        CHECK(a[3] == b[3] && b[3] == c[3]);
        CHECK(std::abs((int)a[3] - 128) <= 1);
        CHECK(std::abs((int)a[0] - 100) <= 1);  // premultiplicado: 200 * 0,5
        L.pixel(5, 5, a);
        CHECK(a[3] == 0);
        // Apagar com opacidade total tira o que lá está.
        std::vector<float> e;
        polyAdd(e, {0.f, 0.f, 128.f, 0.f, 128.f, 128.f, 0.f, 128.f});
        raster::fillLayer(L, e, red, 1.f, true);
        L.pixel(55, 30, a);
        CHECK(a[3] == 0 && a[0] == 0);
    }
    std::printf(fails ? "FALHOU (%d)\n" : "OK\n", fails);
    return fails ? 1 : 0;
}
