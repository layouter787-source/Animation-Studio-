// A malha de uma camada: uma rede de pontos por cima do desenho, que se puxa, empurra, incha ou torce como barro.
// Pode ser uma grade, ou pontos soltos ligados em triângulos (studio_weave.hpp): os que seguem o desenho sozinhos e os postos à mão.
//
// Cada ponto guarda quanto saiu do sítio; entre pontos passa uma superfície curva (Catmull-Rom), que toca em todos eles e não faz
// vincos. As formas marcam-se em keyframes e o ritmo entre elas é o de tudo o resto (studio_motion.hpp). O desenho nunca muda: quem
// pinta (studio_flex.hpp) volta a pintá-lo dobrado, à resolução do ecrã. A malha dobra primeiro, os ossos levam o resultado.
//
// Só contas: o dedo está em Session::Moving::Net, os botões em studio_netbar.hpp.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

#include "studio_motion.hpp"
#include "studio_weave.hpp"

namespace studio::net {

constexpr int kLeast = 2, kMost = 32;        // quadrados de cada lado
constexpr float kFarthest = 1e5f;

/** A forma num frame da animação: quanto cada ponto saiu do sítio (x, y; x, y; ...). */
struct Shape {
    int32_t at = 0, ease = motion::Smooth;
    std::vector<float> d;
    bool operator==(const Shape& o) const { return at == o.at && ease == o.ease && d == o.d; }
};

enum Kind : int { Grid, Auto, Own };

struct Net {
    int kind = Grid;
    Woven web;                               // os pontos soltos (Auto e Own); vazio = uma grade
    int many = 8;                            // quantos ao longo do lado maior, ao fazê-los
    std::vector<std::pair<int, int>> cuts;   // ligações cortadas (por ordem): os pincéis não passam para lá delas
    int cols = 0, rows = 0;                  // quadrados; os pontos são (cols + 1) x (rows + 1)
    float x0 = 0.f, y0 = 0.f, x1 = 0.f, y1 = 0.f;
    std::vector<uint8_t> held;               // os pontos presos, em que os pincéis não mexem; vazio = nenhum
    std::vector<Shape> keys;                 // por ordem, um por frame
    bool operator==(const Net& o) const { return kind == o.kind && cuts == o.cuts && many == o.many && (web == o.web || (web && o.web && web->pts == o.web->pts)) && cols == o.cols && rows == o.rows && x0 == o.x0 && y0 == o.y0 && x1 == o.x1 && y1 == o.y1 && held == o.held && keys == o.keys; }
    bool operator!=(const Net& o) const { return !(*this == o); }
    bool empty() const { return web ? !web->size() : cols <= 0 || rows <= 0; }
    size_t size() const { return empty() ? 0 : web ? web->size() : static_cast<size_t>(cols + 1) * static_cast<size_t>(rows + 1); }
    /** A distância entre dois pontos vizinhos. */
    float cellW() const { return web ? web->step : (x1 - x0) / static_cast<float>(cols); }
    float cellH() const { return web ? web->step : (y1 - y0) / static_cast<float>(rows); }
    /** O sítio de sempre do ponto [i]. */
    void rest(size_t i, float* x, float* y) const {
        if (web) { *x = web->pts[i * 2]; *y = web->pts[i * 2 + 1]; return; }
        const size_t w = static_cast<size_t>(cols + 1);
        *x = x0 + cellW() * static_cast<float>(i % w); *y = y0 + cellH() * static_cast<float>(i / w);
    }
    bool stuck(size_t i) const { return i < held.size() && held[i]; }
};

/** Uma rede nova à volta de uma caixa, com quadrados quase quadrados: [across] ao longo do lado maior. */
inline Net make(float x0, float y0, float x1, float y1, int across) {
    Net n;
    const float more = std::max(4.f, std::max(x1 - x0, y1 - y0) * 0.04f);
    n.x0 = x0 - more; n.y0 = y0 - more; n.x1 = x1 + more; n.y1 = y1 + more;
    across = std::max(kLeast, std::min(kMost, across));
    const float w = n.x1 - n.x0, h = n.y1 - n.y0, side = std::max(w, h) / static_cast<float>(across);
    n.cols = std::max(kLeast, std::min(kMost, static_cast<int>(std::lround(w / side))));
    n.rows = std::max(kLeast, std::min(kMost, static_cast<int>(std::lround(h / side))));
    return n;
}
inline int across(const Net& n) { return n.web ? n.many : std::max(n.cols, n.rows); }
/** Uma malha com estes pontos soltos. */
inline Net loose(int kind, std::vector<float> pts, int many) {
    Net n;
    n.kind = kind; n.many = many;
    n.web = weave(std::move(pts));
    n.x0 = n.web->x0; n.y0 = n.web->y0; n.x1 = n.web->x1; n.y1 = n.web->y1;
    return n;
}

/** Uma forma, pronta a perguntar-lhe para onde vai cada ponto do desenho. */
class Bent {
public:
    Bent(const Net& n, std::vector<float> d) : web_(n.web), cols_(n.cols), rows_(n.rows), x0_(n.x0), y0_(n.y0), kx_(n.web ? 0.f : static_cast<float>(n.cols) / (n.x1 - n.x0)), ky_(n.web ? 0.f : static_cast<float>(n.rows) / (n.y1 - n.y0)), d_(std::move(d)) { if (web_) sheet_ = Sheet(web_, d_); }
    void apply(float x, float y, float* ox, float* oy) const {
        if (web_) { sheet_.add(x, y, ox, oy); return; }
        const float u = std::max(0.f, std::min(static_cast<float>(cols_), (x - x0_) * kx_)), v = std::max(0.f, std::min(static_cast<float>(rows_), (y - y0_) * ky_));
        const int i = std::min(cols_ - 1, static_cast<int>(u)), j = std::min(rows_ - 1, static_cast<int>(v));
        float a[4], b[4], dx = 0.f, dy = 0.f;
        weigh(u - static_cast<float>(i), a); weigh(v - static_cast<float>(j), b);
        for (int n = 0; n < 4; ++n) {
            if (b[n] == 0.f) continue;
            float px = 0.f, py = 0.f;
            for (int m = 0; m < 4; ++m) { if (a[m] == 0.f) continue; float q[2]; at(i + m - 1, j + n - 1, q); px += a[m] * q[0]; py += a[m] * q[1]; }
            dx += b[n] * px; dy += b[n] * py;
        }
        *ox = x + dx; *oy = y + dy;
    }
    bool operator==(const Bent& o) const { return (web_ == o.web_ || (web_ && o.web_ && web_->pts == o.web_->pts)) && cols_ == o.cols_ && rows_ == o.rows_ && x0_ == o.x0_ && y0_ == o.y0_ && kx_ == o.kx_ && ky_ == o.ky_ && d_ == o.d_; }
    uint64_t mark(uint64_t h) const {
        const auto add = [&](float v) { h = (h ^ static_cast<uint64_t>(static_cast<int64_t>(std::lround(static_cast<double>(v) * 4096.)))) * 1099511628211ull; };
        for (const float v : {static_cast<float>(cols_), static_cast<float>(rows_), x0_, y0_, kx_, ky_}) add(v);
        for (const float v : d_) add(v);
        if (web_) for (const float v : web_->pts) add(v);
        return h;
    }

private:
    static void weigh(float t, float w[4]) {
        const float t2 = t * t, t3 = t2 * t;
        w[0] = 0.5f * (-t3 + 2.f * t2 - t); w[1] = 0.5f * (3.f * t3 - 5.f * t2 + 2.f); w[2] = 0.5f * (-3.f * t3 + 4.f * t2 + t); w[3] = 0.5f * (t3 - t2);
    }
    void raw(int i, int j, float q[2]) const { const float* p = &d_[(static_cast<size_t>(j) * static_cast<size_t>(cols_ + 1) + static_cast<size_t>(i)) * 2]; q[0] = p[0]; q[1] = p[1]; }
    /** O ponto (i, j); fora da rede continua a direito, para a beira não achatar. */
    void at(int i, int j, float q[2]) const {
        const int ci = std::max(0, std::min(cols_, i)), cj = std::max(0, std::min(rows_, j));
        raw(ci, cj, q);
        if (ci == i && cj == j) return;
        float r[2];
        raw(ci + (ci - i), cj + (cj - j), r);  // só se sai um passo: há sempre o ponto do outro lado
        q[0] = 2.f * q[0] - r[0]; q[1] = 2.f * q[1] - r[1];
    }
    Woven web_;
    Sheet sheet_;
    int cols_, rows_;
    float x0_, y0_, kx_, ky_;
    std::vector<float> d_;
};
using Ref = std::shared_ptr<const Bent>;     // vazio = em repouso

// ---------- keyframes ----------
/** A linha do tempo da malha, para a barra do movimento. Em dx vai o número de cada forma: ver [timed]. */
inline motion::Motion timeline(const Net& n) {
    motion::Motion m;
    m.keys.resize(n.keys.size());
    for (size_t i = 0; i < n.keys.size(); ++i) { m.keys[i].at = n.keys[i].at; m.keys[i].ease = n.keys[i].ease; m.keys[i].pose.dx = static_cast<float>(i); }
    return m;
}
inline int64_t length(const Net& n) { return n.keys.empty() ? 0 : static_cast<int64_t>(n.keys.back().at) + 1; }
inline void shift(Net& n, int32_t by) { for (Shape& k : n.keys) k.at = std::max(-motion::kLastFrame, std::min(motion::kLastFrame, k.at + by)); }

/** A forma no frame [t]. */
inline std::vector<float> formAt(const Net& n, float t) {
    const std::vector<Shape>& K = n.keys;
    if (K.empty()) return std::vector<float>(n.size() * 2, 0.f);
    if (t <= static_cast<float>(K.front().at)) return K.front().d;
    if (t >= static_cast<float>(K.back().at)) return K.back().d;
    size_t i = 0;
    while (i + 2 < K.size() && t >= static_cast<float>(K[i + 1].at)) ++i;
    const Shape &a = K[i], &b = K[i + 1];
    if (t == static_cast<float>(a.at)) return a.d;
    const float h = static_cast<float>(b.at - a.at), u = (t - static_cast<float>(a.at)) / h;
    std::vector<float> d(a.d.size());
    if (a.ease != motion::Smooth) {
        const float k = motion::glide(a.ease, u);
        for (size_t c = 0; c < d.size(); ++c) d[c] = a.d[c] + (b.d[c] - a.d[c]) * k;
        return d;
    }
    const float u2 = u * u, u3 = u2 * u, w0 = 2 * u3 - 3 * u2 + 1, w1 = 3 * u2 - 2 * u3, g0 = (u3 - 2 * u2 + u) * h, g1 = (u3 - u2) * h;
    const Shape* before = i > 0 && K[i - 1].ease != motion::Cut ? &K[i - 1] : nullptr;
    const Shape* after = i + 2 < K.size() && b.ease != motion::Cut ? &K[i + 2] : nullptr;
    const float hb = before ? static_cast<float>(a.at - before->at) : 1.f, ha = after ? static_cast<float>(after->at - b.at) : 1.f;
    for (size_t c = 0; c < d.size(); ++c) {
        if (a.d[c] == b.d[c]) { d[c] = a.d[c]; continue; }
        const float s = (b.d[c] - a.d[c]) / h;
        d[c] = w0 * a.d[c] + w1 * b.d[c] + (before ? g0 * motion::slope((a.d[c] - before->d[c]) / hb, s, hb, h) : 0.f) + (after ? g1 * motion::slope(s, (after->d[c] - b.d[c]) / ha, h, ha) : 0.f);
    }
    return d;
}
/** Marca a forma [d] no frame [at]. */
inline void put(Net& n, int32_t at, std::vector<float> d) {
    if (d.size() != n.size() * 2) return;
    for (float& v : d) v = std::isfinite(v) ? std::max(-kFarthest, std::min(kFarthest, v)) : 0.f;
    at = std::max(0, std::min(motion::kLastFrame, at));
    auto it = std::lower_bound(n.keys.begin(), n.keys.end(), at, [](const Shape& k, int32_t v) { return k.at < v; });
    if (it != n.keys.end() && it->at == at) { it->d = std::move(d); return; }
    const int32_t ease = it != n.keys.begin() ? (it - 1)->ease : static_cast<int32_t>(motion::Smooth);
    n.keys.insert(it, Shape{at, ease, std::move(d)});
}
/** Leva para a malha o que se fez na linha do tempo dela (tirar, mudar de frame, de ritmo, marcar como está). */
inline void timed(Net& n, const motion::Motion& m) {
    const Net was = n;
    n.keys.clear();
    for (const motion::Key& k : m.keys) {
        const float at = k.pose.dx;
        const size_t i = static_cast<size_t>(std::max(0.f, at));
        // um número certo é a forma que já lá estava; entre dois, é um keyframe novo a meio do caminho
        const bool own = at == std::floor(at) && i < was.keys.size();
        n.keys.push_back(Shape{k.at, k.ease, own ? was.keys[i].d : formAt(was, static_cast<float>(k.at))});
    }
}
/** A forma do frame [t], pronta a usar; vazia se está tudo no sítio. */
inline Ref bentAt(const Net& n, float t) {
    if (n.empty() || n.keys.empty()) return nullptr;
    std::vector<float> d = formAt(n, t);
    if (std::all_of(d.begin(), d.end(), [](float v) { return v == 0.f; })) return nullptr;
    return std::make_shared<const Bent>(n, std::move(d));
}
/** A mesma malha com mais ou menos pontos: cada forma continua onde estava. */
inline Net dense(const Net& n, int many) {
    if (n.empty() || n.web) return n;        // com pontos soltos, quem sabe do desenho faz outra: ver [carried]
    many = std::max(kLeast, std::min(kMost, many));
    Net o = n;
    const float w = n.x1 - n.x0, h = n.y1 - n.y0, side = std::max(w, h) / static_cast<float>(many);
    o.cols = std::max(kLeast, std::min(kMost, static_cast<int>(std::lround(w / side)))); o.rows = std::max(kLeast, std::min(kMost, static_cast<int>(std::lround(h / side))));
    if (o.cols == n.cols && o.rows == n.rows) return n;
    for (Shape& k : o.keys) {
        const Bent b(n, std::move(k.d));
        k.d.assign(o.size() * 2, 0.f);
        for (size_t i = 0; i < o.size(); ++i) { float x, y, px, py; o.rest(i, &x, &y); b.apply(x, y, &px, &py); k.d[i * 2] = px - x; k.d[i * 2 + 1] = py - y; }
    }
    if (!n.held.empty()) {
        o.held.assign(o.size(), 0);
        for (size_t i = 0; i < o.size(); ++i) {
            float x, y;
            o.rest(i, &x, &y);
            const int c = static_cast<int>(std::lround((x - n.x0) / n.cellW())), r = static_cast<int>(std::lround((y - n.y0) / n.cellH()));
            o.held[i] = n.held[static_cast<size_t>(std::min(n.rows, r)) * static_cast<size_t>(n.cols + 1) + static_cast<size_t>(std::min(n.cols, c))];
        }
    }
    return o;
}
/** A malha [to], de outros pontos, com as formas da [from]: o que se animou continua onde estava, e o que estava preso também. */
inline Net carried(const Net& from, Net to) {
    to.keys.clear();
    if (from.empty() || to.empty()) return to;
    for (const Shape& k : from.keys) {
        const Bent b(from, k.d);
        Shape o{k.at, k.ease, std::vector<float>(to.size() * 2)};
        for (size_t i = 0; i < to.size(); ++i) { float x, y, px, py; to.rest(i, &x, &y); b.apply(x, y, &px, &py); o.d[i * 2] = px - x; o.d[i * 2 + 1] = py - y; }
        to.keys.push_back(std::move(o));
    }
    return to;
}
inline bool cut(const Net& n, int a, int b) { return std::binary_search(n.cuts.begin(), n.cuts.end(), std::pair<int, int>{std::min(a, b), std::max(a, b)}); }
/** Os pontos ligados ao ponto [i], por ligações que não estejam cortadas. */
inline std::vector<uint8_t> island(const Net& n, int i) {
    if (!n.web || n.cuts.empty() || i < 0) return std::vector<uint8_t>(n.size(), 1);
    std::vector<uint8_t> in(n.size(), 0);
    std::vector<int> todo{i};
    in[static_cast<size_t>(i)] = 1;
    while (!todo.empty()) {
        const int a = todo.back();
        todo.pop_back();
        for (const int b : n.web->near[static_cast<size_t>(a)]) if (!in[static_cast<size_t>(b)] && !cut(n, a, b)) { in[static_cast<size_t>(b)] = 1; todo.push_back(b); }
    }
    return in;
}
/** Uma grade com os mesmos pontos, mas soltos: já se podem pôr, tirar e cortar. */
inline Net loosened(const Net& n) {
    if (n.web || n.empty()) return n;
    std::vector<float> p(n.size() * 2);
    for (size_t i = 0; i < n.size(); ++i) n.rest(i, &p[i * 2], &p[i * 2 + 1]);
    Net o = loose(Own, std::move(p), across(n));
    o.held = n.held; o.keys = n.keys;
    return o;
}
/** Prende os pontos do contorno [ring] (posições na malha) onde o desenho continua para lá dele, para o resto ficar quieto. */
inline void fasten(Net& n, const std::vector<int>& ring, const Ink& ink) {
    if (ring.size() < 3) return;
    std::vector<uint8_t> held = n.held.empty() ? std::vector<uint8_t>(n.size(), 0) : n.held;
    for (int j = 0; j < ink.h; j += 2) for (int i = 0; i < ink.w; i += 2) {
        if (!ink.on[static_cast<size_t>(j) * static_cast<size_t>(ink.w) + static_cast<size_t>(i)]) continue;
        const float x = ink.x0 + (static_cast<float>(i) + 0.5f) * ink.cell, y = ink.y0 + (static_cast<float>(j) + 0.5f) * ink.cell;
        bool in = false;
        float best = 1e30f;
        size_t at = 0;
        for (size_t k = 0; k < ring.size(); ++k) {
            const int a = ring[k], b = ring[(k + 1) % ring.size()];
            const float ax = n.web->x(a), ay = n.web->y(a), bx = n.web->x(b), by = n.web->y(b);
            if ((ay > y) != (by > y) && x < (bx - ax) * (y - ay) / (by - ay) + ax) in = !in;
            const float ex = bx - ax, ey = by - ay, s = std::max(0.f, std::min(1.f, ((x - ax) * ex + (y - ay) * ey) / std::max(1e-9f, ex * ex + ey * ey))), f = std::hypot(ax + ex * s - x, ay + ey * s - y);
            if (f < best) { best = f; at = k; }
        }
        if (in) continue;
        held[static_cast<size_t>(ring[at])] = held[static_cast<size_t>(ring[(at + 1) % ring.size()])] = 1;
    }
    if (std::any_of(held.begin(), held.end(), [](uint8_t v) { return v != 0; })) n.held = std::move(held);
}
/** Corta as ligações que passam por onde não há nada ([in] diz onde há): duas folhas lado a lado mexem-se cada uma por si. */
template <class In> inline void trim(Net& n, In&& in) {
    for (const auto& [a, b] : n.web->edges) {
        bool off = false;
        for (const float s : {0.25f, 0.5f, 0.75f}) off = off || !in(n.web->x(a) + (n.web->x(b) - n.web->x(a)) * s, n.web->y(a) + (n.web->y(b) - n.web->y(a)) * s);
        if (off) n.cuts.push_back({a, b});
    }
    std::sort(n.cuts.begin(), n.cuts.end());
    n.cuts.erase(std::unique(n.cuts.begin(), n.cuts.end()), n.cuts.end());
}
/** Corta as ligações atravessadas pelo risco de (ax, ay) a (bx, by). */
inline bool snip(Net& n, float ax, float ay, float bx, float by) {
    const auto side = [](float px, float py, float qx, float qy, float x, float y) { return (qx - px) * (y - py) - (qy - py) * (x - px); };
    const size_t had = n.cuts.size();
    for (const auto& [a, b] : n.web->edges) {
        const float px = n.web->x(a), py = n.web->y(a), qx = n.web->x(b), qy = n.web->y(b);
        const bool across = side(ax, ay, bx, by, px, py) * side(ax, ay, bx, by, qx, qy) < 0.f && side(px, py, qx, qy, ax, ay) * side(px, py, qx, qy, bx, by) < 0.f;
        if (!across || cut(n, a, b)) continue;
        n.cuts.push_back({a, b});
        std::inplace_merge(n.cuts.begin(), n.cuts.end() - 1, n.cuts.end());
    }
    return n.cuts.size() != had;
}
/** Mais pontos, um a menos, ou um noutro sítio (com o desenho em repouso): o que se animou nos outros fica igual. */
inline Net added(const Net& n, const std::vector<float>& more) {
    std::vector<float> p = n.web ? n.web->pts : std::vector<float>{};
    p.insert(p.end(), more.begin(), more.end());
    Net o = loose(Own, std::move(p), n.many);
    o.held = n.held; o.cuts = n.cuts;
    if (!o.held.empty()) o.held.resize(o.size(), 0);
    for (const Shape& k : n.keys) {
        Shape s = k;
        const Bent b(n, k.d);
        for (size_t i = 0; i + 1 < more.size(); i += 2) { float px, py; b.apply(more[i], more[i + 1], &px, &py); s.d.push_back(px - more[i]); s.d.push_back(py - more[i + 1]); }
        o.keys.push_back(std::move(s));
    }
    return o;
}
inline Net without(const Net& n, size_t i) {
    std::vector<float> p = n.web->pts;
    const auto drop = [&](std::vector<float>& v) { v.erase(v.begin() + static_cast<std::ptrdiff_t>(i * 2), v.begin() + static_cast<std::ptrdiff_t>(i * 2 + 2)); };
    drop(p);
    if (p.empty()) return {};
    Net o = loose(Own, std::move(p), n.many);
    o.held = n.held;
    if (!o.held.empty()) o.held.erase(o.held.begin() + static_cast<std::ptrdiff_t>(i));
    const int me = static_cast<int>(i);
    for (const auto& [a, b] : n.cuts) if (a != me && b != me) o.cuts.push_back({a - (a > me), b - (b > me)});
    o.keys = n.keys;
    for (Shape& k : o.keys) drop(k.d);
    return o;
}
inline Net placed(const Net& n, size_t i, float x, float y) {
    std::vector<float> p = n.web->pts;
    p[i * 2] = x; p[i * 2 + 1] = y;
    Net o = loose(Own, std::move(p), n.many);
    o.held = n.held; o.keys = n.keys; o.cuts = n.cuts;
    for (Shape& k : o.keys) { float px, py; Bent(n, k.d).apply(x, y, &px, &py); k.d[i * 2] = px - x; k.d[i * 2 + 1] = py - y; }
    return o;
}
/** O que veio de um ficheiro, posto em ordem. */
inline void tidy(Net& n) {
    if (n.kind < Grid || n.kind > Own) { n = {}; return; }
    n.many = std::max(kLeast, std::min(kMost, n.many));
    if (n.web && (n.web->size() == 0 || n.web->size() > kMostPoints || std::any_of(n.web->pts.begin(), n.web->pts.end(), [](float v) { return !std::isfinite(v) || std::fabs(v) > kFarthest; }))) { n = {}; return; }
    if (!n.web) n.cuts.clear();
    std::sort(n.cuts.begin(), n.cuts.end());
    n.cuts.erase(std::unique(n.cuts.begin(), n.cuts.end()), n.cuts.end());
    n.cuts.erase(std::remove_if(n.cuts.begin(), n.cuts.end(), [&](const std::pair<int, int>& e) { return e.first < 0 || e.first >= e.second || static_cast<size_t>(e.second) >= n.size(); }), n.cuts.end());
    const bool fine = n.web || (n.cols >= 1 && n.rows >= 1 && n.cols <= kMost && n.rows <= kMost && std::isfinite(n.x0) && std::isfinite(n.y0) && std::isfinite(n.x1) && std::isfinite(n.y1) && n.x1 - n.x0 > 1e-3f && n.y1 - n.y0 > 1e-3f);
    if (!fine) { n = {}; return; }
    if (n.held.size() != n.size()) n.held.clear();
    n.keys.erase(std::remove_if(n.keys.begin(), n.keys.end(), [&](const Shape& k) { return k.d.size() != n.size() * 2; }), n.keys.end());
    for (Shape& k : n.keys) {
        for (float& v : k.d) v = std::isfinite(v) ? std::max(-kFarthest, std::min(kFarthest, v)) : 0.f;
        k.at = std::max(-motion::kLastFrame, std::min(motion::kLastFrame, k.at));
        if (k.ease < 0 || k.ease >= motion::kEases) k.ease = motion::Smooth;
    }
    std::stable_sort(n.keys.begin(), n.keys.end(), [](const Shape& a, const Shape& b) { return a.at < b.at; });
    n.keys.erase(std::unique(n.keys.begin(), n.keys.end(), [](const Shape& a, const Shape& b) { return a.at == b.at; }), n.keys.end());
}

// ---------- os pincéis ----------
enum class Brush : int { Pull, Smudge, Bloat, Pinch, Twirl, Relax, Restore, Hold, kCount };

/** Onde cada ponto se vê (com os ossos a levá-lo) e como um passo na folha se traduz num passo dele. */
struct Seen { float x, y; std::array<float, 4> back; };
using Look = std::function<Seen(size_t i, float x, float y)>;  // o ponto [i], que a malha tem em (x, y)

/** Um toque do pincel: em (x, y), com o raio [r]; andou (dx, dy) desde o último; [much]: quanto faz, de 0 a 1. */
struct Dab { float x = 0.f, y = 0.f, r = 1.f, dx = 0.f, dy = 0.f, much = 1.f; };

namespace detail {
/** Nenhum quadrado à volta do ponto [i] ficou do avesso ou esmagado. */
inline bool fair(const Net& n, const std::vector<float>& d, size_t i) {
    if (n.web) {
        const Weave& w = *n.web;
        for (const int t : w.of[i]) {
            const auto& T = w.tris[static_cast<size_t>(t)];
            const auto area = [&](float k) {
                const auto x = [&](size_t c) { return w.x(T[c]) + d[static_cast<size_t>(T[c]) * 2] * k; };
                const auto y = [&](size_t c) { return w.y(T[c]) + d[static_cast<size_t>(T[c]) * 2 + 1] * k; };
                return (x(1) - x(0)) * (y(2) - y(0)) - (y(1) - y(0)) * (x(2) - x(0));
            };
            if (!n.cuts.empty() && (cut(n, T[0], T[1]) || cut(n, T[1], T[2]) || cut(n, T[2], T[0]))) continue;  // no vazio entre duas partes uma pode passar pela outra
            if (area(1.f) < area(0.f) * 0.04f) return false;
        }
        return true;
    }
    const int w = n.cols + 1, c = static_cast<int>(i) % w, r = static_cast<int>(i) / w;
    const auto at = [&](int x, int y, float* q) { const size_t k = static_cast<size_t>(y * w + x); n.rest(k, &q[0], &q[1]); q[0] += d[k * 2]; q[1] += d[k * 2 + 1]; };
    const float least = n.cellW() * n.cellH() * 0.04f;
    float o[2];
    at(c, r, o);
    for (const int sx : {-1, 1}) for (const int sy : {-1, 1}) {
        if (c + sx < 0 || c + sx > n.cols || r + sy < 0 || r + sy > n.rows) continue;
        float a[2], b[2], e[2];
        at(c + sx, r, a); at(c, r + sy, b); at(c + sx, r + sy, e);
        const float s = static_cast<float>(sx * sy);
        if (((a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])) * s < least) return false;
        if (((e[0] - a[0]) * (o[1] - a[1]) - (e[1] - a[1]) * (o[0] - a[0])) * s < least) return false;
        if (((o[0] - b[0]) * (e[1] - b[1]) - (o[1] - b[1]) * (e[0] - b[0])) * s < least) return false;
    }
    return true;
}
}  // namespace detail

/** O ponto que está mais perto de (x, y), até [most]; -1 = nenhum. */
inline int nearest(const Net& n, const std::vector<float>& d, const Look& look, float x, float y, float most) {
    int best = -1;
    for (size_t i = 0; i < n.size(); ++i) {
        float px, py;
        n.rest(i, &px, &py);
        const Seen s = look(i, px + d[i * 2], py + d[i * 2 + 1]);
        if (const float far = std::hypot(s.x - x, s.y - y); far < most) { most = far; best = static_cast<int>(i); }
    }
    return best;
}

/** Passa o pincel pela forma [d]. Os pontos presos não mexem, e a malha nunca se dobra por cima de si. */
inline void paint(const Net& n, std::vector<float>& d, Brush how, const Dab& b, const Look& look) {
    const std::vector<float> was = d;
    const int w = n.cols + 1;
    std::vector<size_t> moved;
    for (size_t i = 0; i < n.size(); ++i) {
        if (n.stuck(i)) continue;
        float px, py;
        n.rest(i, &px, &py);
        const Seen s = look(i, px + was[i * 2], py + was[i * 2 + 1]);
        const float ex = s.x - b.x, ey = s.y - b.y, q = (ex * ex + ey * ey) / (b.r * b.r);
        if (q >= 1.f) continue;
        const float k = (1.f - q) * (1.f - q) * b.much;
        float gx = 0.f, gy = 0.f;                        // o passo na folha
        if (how == Brush::Smudge) { gx = b.dx * k; gy = b.dy * k; }
        else if (how == Brush::Bloat) { gx = ex * k; gy = ey * k; }
        else if (how == Brush::Pinch) { gx = -ex * k; gy = -ey * k; }
        else if (how == Brush::Twirl) { const float a = k * 1.5f, c = std::cos(a), z = std::sin(a); gx = ex * c - ey * z - ex; gy = ex * z + ey * c - ey; }
        float mx = s.back[0] * gx + s.back[1] * gy, my = s.back[2] * gx + s.back[3] * gy;
        if (how == Brush::Restore) { mx = -was[i * 2] * k; my = -was[i * 2 + 1] * k; }
        if (how == Brush::Relax) {                       // cada ponto chega-se à média dos vizinhos
            float ax = 0.f, ay = 0.f, many = 0.f;
            if (n.web) for (const int j : n.web->near[i]) if (!cut(n, static_cast<int>(i), j)) { ax += was[static_cast<size_t>(j) * 2]; ay += was[static_cast<size_t>(j) * 2 + 1]; many += 1.f; }
            const int c = static_cast<int>(i) % w, r = static_cast<int>(i) / w;
            if (!n.web) for (const auto& [sx, sy] : {std::pair<int, int>{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
                if (c + sx < 0 || c + sx > n.cols || r + sy < 0 || r + sy > n.rows) continue;
                const size_t j = static_cast<size_t>((r + sy) * w + c + sx);
                ax += was[j * 2]; ay += was[j * 2 + 1]; many += 1.f;
            }
            if (many == 0.f) continue;
            mx = (ax / many - was[i * 2]) * k; my = (ay / many - was[i * 2 + 1]) * k;
        }
        if (mx == 0.f && my == 0.f) continue;
        d[i * 2] += mx; d[i * 2 + 1] += my;
        moved.push_back(i);
    }
    if (how == Brush::Restore || how == Brush::Relax) return;  // esses só endireitam
    for (int round = 0; round < 4; ++round) {
        std::vector<size_t> bad;
        for (const size_t i : moved) if (!detail::fair(n, d, i) && detail::fair(n, was, i)) bad.push_back(i);
        if (bad.empty()) return;
        for (const size_t i : bad) for (int c = 0; c < 2; ++c) d[i * 2 + static_cast<size_t>(c)] = round == 3 ? was[i * 2 + static_cast<size_t>(c)] : (d[i * 2 + static_cast<size_t>(c)] + was[i * 2 + static_cast<size_t>(c)]) * 0.5f;
    }
    for (const size_t i : moved) if (!detail::fair(n, d, i) && detail::fair(n, was, i)) { d = was; return; }
}

}  // namespace studio::net
