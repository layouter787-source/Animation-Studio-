// Uma malha de pontos soltos: a que segue a forma do desenho sozinha e a que a pessoa faz à mão (a grade está em studio_net.hpp).
//
// Os pontos ligam-se em triângulos (Delaunay) e por cima deles passa uma superfície curva que toca em todos e não faz vincos
// (Clough-Tocher: cada triângulo parte-se em três, e a inclinação combina de um lado e do outro de cada aresta). Fora dos triângulos
// vale o sítio mais perto da beira, por isso não há rasgões.
//
// Só contas, sempre iguais para os mesmos pontos: no projeto guardam-se os pontos, nunca os triângulos.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <memory>
#include <utility>
#include <vector>

namespace studio::net {

constexpr size_t kMostPoints = 900;

struct Weave {
    std::vector<float> pts;                          // x, y; x, y; ...
    std::vector<std::array<int, 3>> tris;            // todos virados para o mesmo lado
    std::vector<std::pair<int, int>> rim, edges;     // as arestas de fora; todas
    std::vector<std::vector<int>> near, of;          // de cada ponto: os vizinhos e os triângulos
    float x0 = 0.f, y0 = 0.f, x1 = 0.f, y1 = 0.f;
    float step = 1.f;                                // a distância entre vizinhos, a do meio
    size_t size() const { return pts.size() / 2; }
    float x(int i) const { return pts[static_cast<size_t>(i) * 2]; }
    float y(int i) const { return pts[static_cast<size_t>(i) * 2 + 1]; }
    /** O triângulo onde está (px, py), e o peso de cada canto; -1 = fora. */
    int find(float px, float py, float b[3]) const {
        if (tris.empty() || px < x0 || py < y0 || px > x1 || py > y1) return -1;
        const int i = std::min(side_ - 1, static_cast<int>((px - x0) * kx_)), j = std::min(side_ - 1, static_cast<int>((py - y0) * ky_));
        for (const int t : cells_[static_cast<size_t>(j * side_ + i)]) {
            const auto& T = tris[static_cast<size_t>(t)];
            const float ax = x(T[0]), ay = y(T[0]), ux = x(T[1]) - ax, uy = y(T[1]) - ay, vx = x(T[2]) - ax, vy = y(T[2]) - ay, wx = px - ax, wy = py - ay, det = ux * vy - uy * vx;
            b[1] = (wx * vy - wy * vx) / det; b[2] = (ux * wy - uy * wx) / det; b[0] = 1.f - b[1] - b[2];
            if (b[0] >= -2e-5f && b[1] >= -2e-5f && b[2] >= -2e-5f) return t;
        }
        return -1;
    }

    int side_ = 1;
    float kx_ = 0.f, ky_ = 0.f;
    std::vector<std::vector<int>> cells_;
};
using Woven = std::shared_ptr<const Weave>;

/** Liga os pontos em triângulos. */
inline Woven weave(std::vector<float> points) {
    auto out = std::make_shared<Weave>();
    Weave& w = *out;
    w.pts = std::move(points);
    const int n = static_cast<int>(w.size());
    w.near.resize(static_cast<size_t>(n)); w.of.resize(static_cast<size_t>(n));
    if (!n) return out;
    w.x0 = w.x1 = w.x(0); w.y0 = w.y1 = w.y(0);
    for (int i = 1; i < n; ++i) { w.x0 = std::min(w.x0, w.x(i)); w.x1 = std::max(w.x1, w.x(i)); w.y0 = std::min(w.y0, w.y(i)); w.y1 = std::max(w.y1, w.y(i)); }
    const double big = std::max({static_cast<double>(w.x1 - w.x0), static_cast<double>(w.y1 - w.y0), 1e-3}), mx = (w.x0 + w.x1) * 0.5, my = (w.y0 + w.y1) * 0.5;
    // pontos em fila ou em roda dão empates: um desvio minúsculo, sempre o mesmo, só nesta conta, desfaz-os
    std::vector<double> X(static_cast<size_t>(n) + 3), Y(static_cast<size_t>(n) + 3);
    uint32_t r = 2463534242u;
    const auto shake = [&] { r ^= r << 13; r ^= r >> 17; r ^= r << 5; return (static_cast<double>(r) / 4294967295. - 0.5) * 2e-6; };
    for (int i = 0; i < n; ++i) { X[static_cast<size_t>(i)] = (w.x(i) - mx) / big + shake(); Y[static_cast<size_t>(i)] = (w.y(i) - my) / big + shake(); }
    const size_t N = static_cast<size_t>(n);
    X[N] = -3000.; Y[N] = -2000.; X[N + 1] = 3000.; Y[N + 1] = -2000.; X[N + 2] = 0.; Y[N + 2] = 4000.;
    struct Tri { int a, b, c; double cx, cy, rr; };
    const auto round = [&](int a, int b, int c) {
        const size_t A = static_cast<size_t>(a), B = static_cast<size_t>(b), C = static_cast<size_t>(c);
        const double bx = X[B] - X[A], by = Y[B] - Y[A], cx = X[C] - X[A], cy = Y[C] - Y[A], d = 2. * (bx * cy - by * cx), bb = bx * bx + by * by, cc = cx * cx + cy * cy;
        if (std::fabs(d) < 1e-300) return Tri{a, b, c, 0., 0., 1e300};
        const double ux = (cy * bb - by * cc) / d, uy = (bx * cc - cx * bb) / d;
        return Tri{a, b, c, X[A] + ux, Y[A] + uy, ux * ux + uy * uy};
    };
    std::vector<Tri> live{round(n, n + 1, n + 2)}, rest;
    std::vector<std::pair<int, int>> open;
    for (int i = 0; i < n; ++i) {
        open.clear(); rest.clear();
        const double px = X[static_cast<size_t>(i)], py = Y[static_cast<size_t>(i)];
        for (const Tri& t : live) {
            const double ex = px - t.cx, ey = py - t.cy;
            if (ex * ex + ey * ey >= t.rr) { rest.push_back(t); continue; }
            for (const auto& e : {std::pair<int, int>{t.a, t.b}, {t.b, t.c}, {t.c, t.a}}) {
                const auto twin = std::find(open.begin(), open.end(), std::pair<int, int>{e.second, e.first});
                if (twin != open.end()) open.erase(twin); else open.push_back(e);
            }
        }
        for (const auto& e : open) rest.push_back(round(e.first, e.second, i));
        live.swap(rest);
    }
    for (const Tri& t : live) {
        if (t.a >= n || t.b >= n || t.c >= n) continue;
        const double area = static_cast<double>(w.x(t.b) - w.x(t.a)) * (w.y(t.c) - w.y(t.a)) - static_cast<double>(w.y(t.b) - w.y(t.a)) * (w.x(t.c) - w.x(t.a));
        if (area > 1e-5 * big * big / static_cast<double>(n)) w.tris.push_back({t.a, t.b, t.c});  // os esmagados só existem por causa do desvio
    }
    std::map<std::pair<int, int>, int> seen;
    for (size_t t = 0; t < w.tris.size(); ++t)
        for (int e = 0; e < 3; ++e) {
            const int a = w.tris[t][static_cast<size_t>(e)], b = w.tris[t][static_cast<size_t>((e + 1) % 3)];
            ++seen[{std::min(a, b), std::max(a, b)}];
            w.of[static_cast<size_t>(a)].push_back(static_cast<int>(t));
        }
    if (w.tris.empty() && n > 1) {                   // dois pontos, ou todos em fila: uma linha
        std::vector<int> row(N);
        for (int i = 0; i < n; ++i) row[static_cast<size_t>(i)] = i;
        const bool wide = w.x1 - w.x0 >= w.y1 - w.y0;
        std::sort(row.begin(), row.end(), [&](int a, int b) { return wide ? w.x(a) < w.x(b) : w.y(a) < w.y(b); });
        for (size_t i = 0; i + 1 < N; ++i) seen[{std::min(row[i], row[i + 1]), std::max(row[i], row[i + 1])}] = 1;
    }
    std::vector<float> longs;
    for (const auto& [e, many] : seen) {
        w.edges.push_back(e);
        if (many == 1) w.rim.push_back(e);
        w.near[static_cast<size_t>(e.first)].push_back(e.second); w.near[static_cast<size_t>(e.second)].push_back(e.first);
        longs.push_back(std::hypot(w.x(e.first) - w.x(e.second), w.y(e.first) - w.y(e.second)));
    }
    if (!longs.empty()) { std::nth_element(longs.begin(), longs.begin() + static_cast<std::ptrdiff_t>(longs.size() / 2), longs.end()); w.step = std::max(1e-3f, longs[longs.size() / 2]); }
    if (w.tris.empty()) return out;
    w.side_ = std::max(1, std::min(48, static_cast<int>(std::sqrt(static_cast<float>(w.tris.size())))));
    w.kx_ = static_cast<float>(w.side_) / std::max(1e-6f, w.x1 - w.x0); w.ky_ = static_cast<float>(w.side_) / std::max(1e-6f, w.y1 - w.y0);
    w.cells_.resize(static_cast<size_t>(w.side_ * w.side_));
    for (size_t t = 0; t < w.tris.size(); ++t) {
        const auto& T = w.tris[t];
        const auto cell = [&](float v, float k) { return std::max(0, std::min(w.side_ - 1, static_cast<int>(std::floor(v * k)))); };
        const float ax = std::min({w.x(T[0]), w.x(T[1]), w.x(T[2])}), bx = std::max({w.x(T[0]), w.x(T[1]), w.x(T[2])}), ay = std::min({w.y(T[0]), w.y(T[1]), w.y(T[2])}), by = std::max({w.y(T[0]), w.y(T[1]), w.y(T[2])});
        for (int j = cell(ay - w.y0 - 1e-3f, w.ky_); j <= cell(by - w.y0 + 1e-3f, w.ky_); ++j) for (int i = cell(ax - w.x0 - 1e-3f, w.kx_); i <= cell(bx - w.x0 + 1e-3f, w.kx_); ++i) w.cells_[static_cast<size_t>(j * w.side_ + i)].push_back(static_cast<int>(t));
    }
    return out;
}

/** A superfície por cima dos triângulos: para onde vai cada sítio, sabendo quanto saiu cada ponto ([d]). */
class Sheet {
public:
    Sheet() = default;
    Sheet(Woven w, const std::vector<float>& d) : w_(std::move(w)) {
        const Weave& W = *w_;
        std::vector<float> g(W.size() * 4, 0.f);     // a inclinação em cada ponto, pelos vizinhos
        if (!W.tris.empty())
            for (size_t i = 0; i < W.size(); ++i) {
                double a = 0., b = 0., c = 0., r[4] = {0., 0., 0., 0.};
                for (const int j : W.near[i]) {
                    const double ex = W.x(j) - W.pts[i * 2], ey = W.y(j) - W.pts[i * 2 + 1], k = 1. / std::max(1e-9, ex * ex + ey * ey);
                    a += k * ex * ex; b += k * ex * ey; c += k * ey * ey;
                    for (size_t m = 0; m < 2; ++m) { const double f = d[static_cast<size_t>(j) * 2 + m] - d[i * 2 + m]; r[m] += k * ex * f; r[2 + m] += k * ey * f; }
                }
                const double det = a * c - b * b;
                if (det < 1e-6 * (a + c) * (a + c)) continue;
                for (size_t m = 0; m < 2; ++m) { g[i * 4 + m] = static_cast<float>((c * r[m] - b * r[2 + m]) / det); g[i * 4 + 2 + m] = static_cast<float>((a * r[2 + m] - b * r[m]) / det); }
            }
        // quanto muda do ponto [i] andando (x, y)
        const auto go = [&](int i, float x, float y, size_t m) { return (g[static_cast<size_t>(i) * 4 + m] * x + g[static_cast<size_t>(i) * 4 + 2 + m] * y) / 3.f; };
        const auto at = [&](int i, size_t m) { return d[static_cast<size_t>(i) * 2 + m]; };
        part_.resize(W.tris.size());
        for (size_t t = 0; t < W.tris.size(); ++t) {
            const auto& T = W.tris[t];
            const float cx = (W.x(T[0]) + W.x(T[1]) + W.x(T[2])) / 3.f, cy = (W.y(T[0]) + W.y(T[1]) + W.y(T[2])) / 3.f;
            for (size_t m = 0; m < 2; ++m) {
                Part& p = part_[t][m];
                float in[3];
                for (size_t k = 0; k < 3; ++k) { p.f[k] = at(T[k], m); in[k] = p.c[k] = p.f[k] + go(T[k], cx - W.x(T[k]), cy - W.y(T[k]), m); }
                for (size_t k = 0; k < 3; ++k) {
                    const size_t l = (k + 1) % 3;
                    const float ex = W.x(T[l]) - W.x(T[k]), ey = W.y(T[l]) - W.y(T[k]);
                    p.a[k] = p.f[k] + go(T[k], ex, ey, m); p.b[k] = p.f[l] + go(T[l], -ex, -ey, m);
                    // a inclinação a atravessar a aresta anda a direito de uma ponta à outra: é o que a faz igual dos dois lados
                    const float s = ((cx - W.x(T[k])) * ex + (cy - W.y(T[k])) * ey) / std::max(1e-9f, ex * ex + ey * ey);
                    const float q0 = in[k] - (1.f - s) * p.f[k] - s * p.a[k], q2 = in[l] - (1.f - s) * p.b[k] - s * p.f[l];
                    p.m[k] = (q0 + q2) * 0.5f + (1.f - s) * p.a[k] + s * p.b[k];
                }
                for (size_t k = 0; k < 3; ++k) p.i[k] = (p.c[k] + p.m[k] + p.m[(k + 2) % 3]) / 3.f;
                p.o = (p.i[0] + p.i[1] + p.i[2]) / 3.f;
            }
        }
        rim_.resize(W.rim.size());
        for (size_t e = 0; e < W.rim.size(); ++e) {
            const auto [i, j] = W.rim[e];
            const float ex = W.x(j) - W.x(i), ey = W.y(j) - W.y(i);
            for (size_t m = 0; m < 2; ++m) {
                const float a = at(i, m), b = at(j, m);
                rim_[e][m] = W.tris.empty() ? std::array<float, 4>{a, a + (b - a) / 3.f, b - (b - a) / 3.f, b} : std::array<float, 4>{a, a + go(i, ex, ey, m), b - go(j, ex, ey, m), b};
            }
        }
        if (W.size() == 1) lone_ = {d[0], d[1]};
    }
    void add(float x, float y, float* ox, float* oy) const {
        const Weave& W = *w_;
        float b[3], q[2] = {lone_[0], lone_[1]};
        if (const int t = W.find(x, y, b); t >= 0) {
            // em qual dos três: o do canto que menos pesa é o que está em frente dele
            const size_t far = b[0] <= b[1] && b[0] <= b[2] ? 0 : b[1] <= b[2] ? 1 : 2, k = (far + 1) % 3, l = (far + 2) % 3;
            const float w = 3.f * std::max(0.f, b[far]), u = b[k] - b[far], v = b[l] - b[far];
            for (size_t m = 0; m < 2; ++m) {
                const Part& p = part_[static_cast<size_t>(t)][m];
                q[m] = u * u * u * p.f[k] + v * v * v * p.f[l] + w * w * w * p.o + 3.f * (u * u * v * p.a[k] + u * v * v * p.b[k] + u * u * w * p.c[k] + v * v * w * p.c[l] + u * w * w * p.i[k] + v * w * w * p.i[l]) + 6.f * u * v * w * p.m[k];
            }
        } else if (!W.rim.empty()) {
            float best = 1e30f, at = 0.f;
            size_t which = 0;
            for (size_t e = 0; e < W.rim.size(); ++e) {
                const float ax = W.x(W.rim[e].first), ay = W.y(W.rim[e].first), ex = W.x(W.rim[e].second) - ax, ey = W.y(W.rim[e].second) - ay;
                const float s = std::max(0.f, std::min(1.f, ((x - ax) * ex + (y - ay) * ey) / std::max(1e-12f, ex * ex + ey * ey))), fx = ax + ex * s - x, fy = ay + ey * s - y, f = fx * fx + fy * fy;
                if (f < best) { best = f; which = e; at = s; }
            }
            const float s = at, z = 1.f - s;
            for (size_t m = 0; m < 2; ++m) { const auto& c = rim_[which][m]; q[m] = z * z * z * c[0] + 3.f * (z * z * s * c[1] + z * s * s * c[2]) + s * s * s * c[3]; }
        }
        *ox = x + q[0]; *oy = y + q[1];
    }

private:
    struct Part { float f[3], a[3], b[3], c[3], m[3], i[3], o; };  // os cantos, as arestas, para o meio, o meio de cada terço, à volta do centro, o centro
    Woven w_;
    std::vector<std::array<Part, 2>> part_;
    std::vector<std::array<std::array<float, 4>, 2>> rim_;
    std::array<float, 2> lone_{{0.f, 0.f}};
};

/** O ponto está dentro do contorno fechado [xy]? */
inline bool inside(const std::vector<float>& xy, float x, float y) {
    bool in = false;
    const size_t n = xy.size() / 2;
    for (size_t i = 0, j = n - 1; i < n; j = i++)
        if ((xy[i * 2 + 1] > y) != (xy[j * 2 + 1] > y) && x < (xy[j * 2] - xy[i * 2]) * (y - xy[i * 2 + 1]) / (xy[j * 2 + 1] - xy[i * 2 + 1]) + xy[i * 2]) in = !in;
    return in;
}
/** Um contorno fechado, com pontos de [step] em [step]. */
inline std::vector<float> evenly(const std::vector<float>& xy, float step) {
    const size_t n = xy.size() / 2;
    std::vector<float> out;
    float all = 0.f;
    for (size_t i = 0; i < n; ++i) { const size_t j = (i + 1) % n; all += std::hypot(xy[j * 2] - xy[i * 2], xy[j * 2 + 1] - xy[i * 2 + 1]); }
    if (n < 3 || !(all > 0.f)) return out;
    const int many = std::max(4, static_cast<int>(std::lround(all / step)));
    const float gap = all / static_cast<float>(many);
    float gone = 0.f;
    int k = 0;
    for (size_t i = 0; i < n && k < many; ++i) {
        const size_t j = (i + 1) % n;
        const float dx = xy[j * 2] - xy[i * 2], dy = xy[j * 2 + 1] - xy[i * 2 + 1], len = std::hypot(dx, dy);
        while (k < many && static_cast<float>(k) * gap <= gone + len && len > 0.f) { const float s = (static_cast<float>(k) * gap - gone) / len; out.push_back(xy[i * 2] + dx * s); out.push_back(xy[i * 2 + 1] + dy * s); ++k; }
        gone += len;
    }
    return out;
}
/** Os pontos de uma malha para dentro destes contornos: primeiro os da beira ([rim] diz quantos), depois os de dentro, de [step] em [step].
 *  Não os põe em cima dos que já lá estão ([had]). */
inline std::vector<float> seed(const std::vector<std::vector<float>>& loops, float step, size_t* rim, const std::vector<float>& had = {}) {
    std::vector<float> p;
    const size_t room = kMostPoints * 2 - std::min(kMostPoints * 2, had.size());
    const auto clear = [&](float x, float y, float r) { for (size_t k = 0; k + 1 < had.size(); k += 2) if (std::hypot(had[k] - x, had[k + 1] - y) <= r) return false; return true; };
    for (int tries = 0; tries < 12; ++tries, step *= 1.2f) {
        p.clear();
        std::vector<std::vector<float>> edge;
        for (const auto& l : loops) {
            edge.push_back(evenly(l, step));
            const std::vector<float>& e = edge.back();
            for (size_t i = 0; i + 1 < e.size(); i += 2) {
                bool free = clear(e[i], e[i + 1], step * 0.4f);
                for (size_t k = 0; k + 1 < p.size() && free; k += 2) free = std::hypot(p[k] - e[i], p[k + 1] - e[i + 1]) > step * 0.4f;
                if (free) { p.push_back(e[i]); p.push_back(e[i + 1]); }
            }
        }
        if (rim) *rim = p.size() / 2;
        const size_t outer = p.size();
        const float high = step * 0.8660254f;
        for (const auto& e : edge) {
            if (e.size() < 6) continue;
            float x0 = e[0], y0 = e[1], x1 = x0, y1 = y0;
            for (size_t i = 0; i + 1 < e.size(); i += 2) { x0 = std::min(x0, e[i]); x1 = std::max(x1, e[i]); y0 = std::min(y0, e[i + 1]); y1 = std::max(y1, e[i + 1]); }
            const int rows = static_cast<int>((y1 - y0) / high) + 1, cols = static_cast<int>((x1 - x0) / step) + 2;
            const float top = (y0 + y1 - high * static_cast<float>(rows - 1)) * 0.5f, left = (x0 + x1 - step * static_cast<float>(cols - 1)) * 0.5f;
            for (int j = 0; j < rows; ++j) for (int i = 0; i < cols && p.size() <= room; ++i) {
                const float x = left + step * (static_cast<float>(i) + (j % 2 ? 0.25f : -0.25f)), y = top + high * static_cast<float>(j);
                if (!inside(e, x, y)) continue;
                bool free = clear(x, y, step * 0.62f);
                for (size_t k = 0; k + 1 < p.size() && free; k += 2) free = std::hypot(p[k] - x, p[k + 1] - y) > step * (k < outer ? 0.62f : 0.9f);
                if (free) { p.push_back(x); p.push_back(y); }
            }
        }
        if (p.size() <= room) break;
    }
    if (p.size() > room) p.resize(room);
    if (rim) *rim = std::min(*rim, p.size() / 2);
    return p;
}

/** Onde há tinta, numa grelha de w x h quadradinhos: o (i, j) está na folha em x0 + (i + 0,5) * cell, y0 + (j + 0,5) * cell. */
struct Ink {
    int w = 0, h = 0;
    float x0 = 0.f, y0 = 0.f, cell = 1.f;
    std::vector<uint8_t> on;
};
/** A mancha do desenho com os buracos tapados e [more] quadradinhos de folga à volta: o que uma malha tem de cobrir. */
inline std::vector<uint8_t> body(const Ink& k, float more) {
    const size_t n = k.on.size();
    const int w = k.w, h = k.h;
    std::vector<float> far(n, 1e9f);
    for (size_t i = 0; i < n; ++i) if (k.on[i]) far[i] = 0.f;
    const auto at = [&](int x, int y) -> float& { return far[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)]; };
    const auto low = [&](int x, int y, int dx, int dy, float d) { if (x + dx >= 0 && x + dx < w && y + dy >= 0 && y + dy < h) at(x, y) = std::min(at(x, y), at(x + dx, y + dy) + d); };
    for (int y = 0; y < h; ++y) { for (int x = 0; x < w; ++x) { low(x, y, -1, 0, 1.f); low(x, y, 0, -1, 1.f); low(x, y, -1, -1, 1.4142f); low(x, y, 1, -1, 1.4142f); } }
    for (int y = h; y-- > 0;) { for (int x = w; x-- > 0;) { low(x, y, 1, 0, 1.f); low(x, y, 0, 1, 1.f); low(x, y, 1, 1, 1.4142f); low(x, y, -1, 1, 1.4142f); } }
    std::vector<uint8_t> in(n, 1);
    std::vector<int> todo;
    const auto out = [&](int x, int y) { const size_t i = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x); if (in[i] && far[i] > more) { in[i] = 0; todo.push_back(static_cast<int>(i)); } };
    for (int x = 0; x < w; ++x) { out(x, 0); out(x, h - 1); }
    for (int y = 0; y < h; ++y) { out(0, y); out(w - 1, y); }
    while (!todo.empty()) {
        const int i = todo.back(), x = i % w, y = i / w;
        todo.pop_back();
        if (x) out(x - 1, y);
        if (x + 1 < w) out(x + 1, y);
        if (y) out(x, y - 1);
        if (y + 1 < h) out(x, y + 1);
    }
    return in;
}

}  // namespace studio::net
