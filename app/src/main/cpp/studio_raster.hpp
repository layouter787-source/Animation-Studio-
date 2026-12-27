// Rasterização de polígonos em C++: preenche a união (regra "não-zero") de uma lista de polígonos com antialiasing e põe-na
// num Layer do canvas de uma só vez. É o que desenha o contorno de um traço de tinta (studio_ink::outline) sem passar pelo
// Compose: a cobertura de cada pixel é calculada UMA vez (os quadriláteros e círculos do contorno sobrepõem-se) e só depois
// se mistura com a opacidade do traço.
//
// Cobertura: 8 sub-linhas por pixel; em cada uma, os cruzamentos das arestas dão os intervalos dentro (enrolamento != 0) e a
// cobertura horizontal é exata (fração do pixel coberta). Formato dos polígonos: [n, x0, y0, ..., x(n-1), y(n-1)] seguidos.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#include "studio_canvas.hpp"

namespace studio::raster {

struct Mask {
    int x0 = 0, y0 = 0, w = 0, h = 0;
    std::vector<uint8_t> cov;  // w * h, 0..255
    std::vector<uint8_t> tone; // o tom de cada píxel (studio_tone.hpp); vazio = uma cor só
    bool empty() const { return w <= 0 || h <= 0; }
};

constexpr int kSub = 8;  // 8 sub-linhas: 32 níveis de borda, sem degraus visíveis em linhas quase horizontais

struct Edge { float x0, y0, x1, y1; int dir; };

/** As arestas de uma lista de polígonos e a caixa que ocupam, prontas a rasterizar por inteiro ou faixa a faixa. */
struct Shape {
    std::vector<Edge> edges;
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;  // recortada a [0,maxW) x [0,maxH)
    bool empty() const { return x1 <= x0 || y1 <= y0; }
};

inline Shape shape(const float* polys, size_t count, int maxW, int maxH) {
    Shape sh;
    float minX = 1e30f, minY = 1e30f, maxX = -1e30f, maxY = -1e30f;
    for (size_t k = 0; k < count;) {
        int n = (int)polys[k];
        if (n < 3 || k + 1 + 2 * (size_t)n > count) break;
        const float* p = polys + k + 1;
        for (int i = 0; i < n; ++i) {
            float ax = p[2 * i], ay = p[2 * i + 1];
            float bx = p[2 * ((i + 1) % n)], by = p[2 * ((i + 1) % n) + 1];
            minX = std::min(minX, ax); maxX = std::max(maxX, ax);
            minY = std::min(minY, ay); maxY = std::max(maxY, ay);
            if (ay == by) continue;
            if (ay < by) sh.edges.push_back({ax, ay, bx, by, 1}); else sh.edges.push_back({bx, by, ax, ay, -1});
        }
        k += 1 + 2 * (size_t)n;
    }
    if (sh.edges.empty()) return sh;
    sh.x0 = std::max(0, (int)std::floor(minX));
    sh.y0 = std::max(0, (int)std::floor(minY));
    sh.x1 = std::min(maxW, (int)std::ceil(maxX) + 1);
    sh.y1 = std::min(maxH, (int)std::ceil(maxY) + 1);
    return sh;
}

/** Cobertura das linhas [from, to) da forma. Uma linha dá o mesmo resultado seja qual for a faixa pedida. */
inline Mask cover(const Shape& sh, int from, int to) {
    Mask m;
    const int x0 = sh.x0, x1 = sh.x1, y0 = std::max(sh.y0, from), y1 = std::min(sh.y1, to);
    if (sh.edges.empty() || x1 <= x0 || y1 <= y0) return m;
    const std::vector<Edge>& edges = sh.edges;
    m.x0 = x0; m.y0 = y0; m.w = x1 - x0; m.h = y1 - y0;
    m.cov.assign((size_t)m.w * m.h, 0);

    // Arestas encadeadas pela primeira linha que tocam; em cada linha só se olha para as ativas.
    std::vector<int> head(m.h, -1), next(edges.size(), -1), active;
    for (size_t i = 0; i < edges.size(); ++i) {
        const int ra = std::max(y0, (int)std::floor(edges[i].y0));
        if (ra >= y1 || edges[i].y1 <= (float)y0) continue;
        next[i] = head[ra - y0];
        head[ra - y0] = (int)i;
    }
    // acc: pedaços de píxel nas pontas dos intervalos; run: início/fim dos píxeis inteiros (soma corrida).
    std::vector<float> acc((size_t)m.w + 1, 0.f), run((size_t)m.w + 1, 0.f);
    std::vector<std::pair<float, int>> cross;
    constexpr float kW = 1.f / kSub;
    for (int r = 0; r < m.h; ++r) {
        for (int i = head[r]; i >= 0; i = next[i]) active.push_back(i);
        if (active.empty()) continue;
        int lo = m.w, hi = 0;
        for (int s = 0; s < kSub; ++s) {
            const float sy = y0 + r + (s + 0.5f) / kSub;
            cross.clear();
            for (int ei : active) {
                const Edge& e = edges[ei];
                if (sy < e.y0 || sy >= e.y1) continue;
                const float t = (sy - e.y0) / (e.y1 - e.y0);
                cross.push_back({e.x0 + (e.x1 - e.x0) * t, e.dir});
            }
            if (cross.size() < 2) continue;
            std::sort(cross.begin(), cross.end());
            int wind = 0;
            float from = 0.f;
            for (const auto& c : cross) {
                const int before = wind;
                wind += c.second;
                if (before == 0 && wind != 0) { from = c.first; continue; }
                if (before == 0 || wind != 0) continue;
                const float xa = std::max(from - x0, 0.f), xb = std::min(c.first - x0, (float)m.w);
                if (xb <= xa) continue;
                const int ia = (int)xa, ib = (int)xb;
                if (ia == ib) acc[ia] += (xb - xa) * kW;
                else {
                    acc[ia] += (ia + 1 - xa) * kW;
                    acc[ib] += (xb - ib) * kW;
                    run[ia + 1] += kW;
                    run[ib] -= kW;
                }
                lo = std::min(lo, ia);
                hi = std::max(hi, std::min(ib + 1, m.w));
            }
        }
        const float bottom = (float)(y0 + r + 1);
        active.erase(std::remove_if(active.begin(), active.end(), [&](int ei) { return edges[ei].y1 <= bottom; }), active.end());
        uint8_t* o = m.cov.data() + (size_t)r * m.w;
        float sum = 0.f;
        for (int x = lo; x < hi; ++x) {
            sum += run[x];
            o[x] = (uint8_t)(std::min(sum + acc[x], 1.f) * 255.f + 0.5f);
            acc[x] = run[x] = 0.f;
        }
        if (hi >= 0 && hi <= m.w) acc[hi] = run[hi] = 0.f;
    }
    return m;
}

/** Cobertura da união dos polígonos, recortada a [0,maxW) x [0,maxH). */
inline Mask fillNonZero(const float* polys, size_t count, int maxW, int maxH) {
    const Shape sh = shape(polys, count, maxW, maxH);
    return cover(sh, sh.y0, sh.y1);
}

inline Mask fillNonZero(const std::vector<float>& polys, int maxW, int maxH) { return fillNonZero(polys.data(), polys.size(), maxW, maxH); }

/** Preenche os polígonos no layer com a cor e a opacidade (ou apaga). Devolve o retângulo alterado. */
inline canvas::Rect fillLayer(canvas::Layer& L, const std::vector<float>& polys, const uint8_t rgb[3], float alpha, bool erase) {
    Mask m = fillNonZero(polys, L.width(), L.height());
    if (m.empty()) return canvas::Rect{};
    return L.blendCoverage(m.x0, m.y0, m.w, m.h, m.cov.data(), rgb, alpha, erase);
}

}  // namespace studio::raster

