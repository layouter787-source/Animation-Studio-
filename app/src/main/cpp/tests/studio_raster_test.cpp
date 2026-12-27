#include <cmath>
#include <cstdio>
#include <algorithm>
#include <utility>
#include <vector>
#include "../studio_glmesh.hpp"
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
    // Malha para a GPU: a união dos triângulos é o mesmo desenho do contorno e estão todos virados para o mesmo lado.
    {
        struct Case { float width, swing, step; };
        for (const Case cs : {Case{16.f, 1.f, 3.f}, Case{40.f, 0.f, 0.f}}) {
            std::vector<ink::Sample> in;
            if (cs.step > 0.f) {  // traço comprido que se dobra
                for (int i = 0; i < 60; ++i) in.push_back({20.f + i * cs.step + 30.f * std::sin(i * 0.5f), 80.f + 50.f * std::sin(i * 0.31f), 1.f, i * 8.f});
            } else {  // mancha: traço grosso com o dedo quase parado (era onde os círculos se empilhavam)
                for (int i = 0; i < 80; ++i) in.push_back({128.f + 6.f * std::sin(i * 2.1f) + i * 0.1f, 80.f + 5.f * std::cos(i * 1.3f), 1.f, i * 8.f});
            }
            ink::Params P;
            P.width = cs.width;
            P.scale = 8.f;
            const std::vector<float> polys = ink::outline(in, P);
            const raster::Mask want = raster::fillNonZero(polys, 256, 160);
            gl::Mesh m;
            const gl::Stroke st = gl::append(m, ink::spine(in, P), 0.015f);
            CHECK(st.count > 0 && st.count % 3 == 0 && st.x1 > st.x0 && st.y1 > st.y0);
            // união por pontos, como faz a GPU: um ponto está pintado se cair em algum triângulo
            constexpr int W = 256 * 2, H = 160 * 2;  // meio píxel entre pontos
            std::vector<uint8_t> got(W * H, 0), in0(W * H, 0);
            double triArea = 0.0;
            bool sameSide = true;
            for (int i = st.first; i < st.first + st.count; i += 3) {
                float x[3], y[3];
                for (int c = 0; c < 3; ++c) { const uint32_t v = m.idx[static_cast<size_t>(i + c)]; x[c] = m.verts[2 * v]; y[c] = m.verts[2 * v + 1]; }
                const double a = 0.5 * ((x[1] - x[0]) * static_cast<double>(y[2] - y[0]) - (x[2] - x[0]) * static_cast<double>(y[1] - y[0]));
                sameSide = sameSide && a <= 1e-3;
                triArea += std::fabs(a);
                const int x0 = std::max(0, static_cast<int>(2 * std::min({x[0], x[1], x[2]}))), x1 = std::min(W - 1, static_cast<int>(2 * std::max({x[0], x[1], x[2]})) + 1);
                const int y0 = std::max(0, static_cast<int>(2 * std::min({y[0], y[1], y[2]}))), y1 = std::min(H - 1, static_cast<int>(2 * std::max({y[0], y[1], y[2]})) + 1);
                for (int py = y0; py <= y1; ++py)
                    for (int px = x0; px <= x1; ++px) {
                        const float qx = 0.5f * px + 0.251f, qy = 0.5f * py + 0.249f;
                        bool in = true;
                        for (int e = 0; e < 3 && in; ++e) in = (x[(e + 1) % 3] - x[e]) * (qy - y[e]) - (y[(e + 1) % 3] - y[e]) * (qx - x[e]) <= 1e-4f;
                        if (in) got[static_cast<size_t>(py) * W + px] = 1;
                    }
            }
            // o mesmo ponto no contorno da CPU (regra não-zero)
            for (int py = 0; py < H; ++py) {
                const float qy = 0.5f * py + 0.249f;
                std::vector<std::pair<float, int>> cross;
                for (size_t k = 0; k < polys.size(); k += 1 + 2 * static_cast<size_t>(polys[k])) {
                    const int n = static_cast<int>(polys[k]);
                    for (int i = 0; i < n; ++i) {
                        const float ax = polys[k + 1 + 2 * i], ay = polys[k + 2 + 2 * i], bx = polys[k + 1 + 2 * ((i + 1) % n)], by = polys[k + 2 + 2 * ((i + 1) % n)];
                        if ((ay <= qy) != (by <= qy)) cross.push_back({ax + (bx - ax) * (qy - ay) / (by - ay), by > ay ? 1 : -1});
                    }
                }
                std::sort(cross.begin(), cross.end());
                size_t at = 0;
                int wind = 0;
                for (int px = 0; px < W; ++px) {
                    while (at < cross.size() && cross[at].first <= 0.5f * px + 0.251f) wind += cross[at++].second;
                    in0[static_cast<size_t>(py) * W + px] = wind != 0;
                }
            }
            CHECK(sameSide);
            // só conta o que está a mais de um píxel da borda
            int holes = 0, extra = 0;
            for (int y = 2; y < H - 2; ++y)
                for (int x = 2; x < W - 2; ++x) {
                    int n = 0;
                    for (int dy = -2; dy <= 2; ++dy)
                        for (int dx = -2; dx <= 2; ++dx) n += in0[static_cast<size_t>(y + dy) * W + x + dx];
                    if (n == 25 && !got[static_cast<size_t>(y) * W + x]) ++holes;
                    if (n == 0 && got[static_cast<size_t>(y) * W + x]) ++extra;
                }
            CHECK(holes == 0);
            CHECK(extra == 0);
            if (holes || extra) std::printf("    faltam %d, sobram %d\n", holes, extra);
            std::printf("    malha: %d triangulos, pilha media x%.1f\n", st.count / 3, triArea / area(want));
            // um traço normal quase não se sobrepõe; na mancha (o dedo vai e vem) sobram os leques das voltas
            CHECK(triArea < area(want) * (cs.step > 0.f ? 1.5 : 45.0));
        }
    }
    std::printf(fails ? "FALHOU (%d)\n" : "OK\n", fails);
    return fails ? 1 : 0;
}
