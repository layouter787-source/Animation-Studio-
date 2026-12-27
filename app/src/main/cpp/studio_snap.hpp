#pragma once
/**
 * Desenhar e segurar: um traço parado no fim vira a forma que parece ser (reta, arco, círculo, elipse, triângulo, quadrilátero ou
 * retângulo). Aqui só há contas: recebe os pontos da mão, em qualquer unidade, e devolve o contorno limpo, a começar onde a mão
 * começou e no mesmo sentido. Se não se parece bem com nenhuma, não muda nada.
 */
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

namespace studio::snap {

struct V { float x = 0, y = 0; };
inline V operator+(V a, V b) { return {a.x + b.x, a.y + b.y}; }
inline V operator-(V a, V b) { return {a.x - b.x, a.y - b.y}; }
inline V operator*(V a, float k) { return {a.x * k, a.y * k}; }
inline float dot(V a, V b) { return a.x * b.x + a.y * b.y; }
inline float cross(V a, V b) { return a.x * b.y - a.y * b.x; }
inline float len(V a) { return std::hypot(a.x, a.y); }

enum Kind : int { NONE, LINE, ARC, ELLIPSE, CIRCLE, TRIANGLE, QUAD, RECT };

struct Shape {
    Kind kind = NONE;
    std::vector<V> outline;  // pontos do contorno; nos cantos vêm juntos, para a curva da caneta não os arredondar
    V pivot;                 // o que fica quieto quando se arrasta: o princípio (aberta) ou o centro (fechada)
    bool closed() const { return kind >= ELLIPSE; }
};

namespace detail {

constexpr float kPi = 3.14159265f;
constexpr int kN = 96;

/** [n] pontos à mesma distância uns dos outros. */
inline std::vector<V> even(const std::vector<V>& p, int n) {
    std::vector<float> at(p.size(), 0.f);
    for (size_t i = 1; i < p.size(); ++i) at[i] = at[i - 1] + len(p[i] - p[i - 1]);
    std::vector<V> out;
    size_t k = 1;
    for (int i = 0; i < n; ++i) {
        const float s = at.back() * static_cast<float>(i) / static_cast<float>(n - 1);
        while (k + 1 < p.size() && at[k] < s) ++k;
        const float d = at[k] - at[k - 1];
        out.push_back(p[k - 1] + (p[k] - p[k - 1]) * (d > 0.f ? std::min(1.f, std::max(0.f, (s - at[k - 1]) / d)) : 0.f));
    }
    return out;
}

inline float toSegment(V p, V a, V b) {
    const V d = b - a;
    const float l = dot(d, d);
    return len(p - (a + d * (l > 0.f ? std::min(1.f, std::max(0.f, dot(p - a, d) / l)) : 0.f)));
}

/** Afastamento médio e maior dos pontos à linha quebrada [q]. */
inline void gap(const std::vector<V>& p, const std::vector<V>& q, float* mean, float* worst) {
    *mean = *worst = 0.f;
    for (const V& a : p) {
        float best = 1e30f;
        for (size_t i = 1; i < q.size(); ++i) best = std::min(best, toSegment(a, q[i - 1], q[i]));
        *mean += best / static_cast<float>(p.size());
        *worst = std::max(*worst, best);
    }
}

/** Cantos de uma volta: os pontos que mais se afastam das cordas (índices por ordem). */
inline std::vector<int> corners(const std::vector<V>& p, float tol) {
    const int n = static_cast<int>(p.size());
    int a = 0, b = 0;
    float far = -1.f;
    for (int i = 0; i < n; ++i) for (int j = i + 1; j < n; ++j) if (len(p[i] - p[j]) > far) { far = len(p[i] - p[j]); a = i; b = j; }
    std::vector<int> out{a, b};
    std::vector<std::pair<int, int>> todo{{a, b}, {b, a + n}};
    while (!todo.empty()) {
        const auto [i, j] = todo.back();
        todo.pop_back();
        float most = tol;
        int at = -1;
        for (int k = i + 1; k < j; ++k) {
            const float d = toSegment(p[k % n], p[i % n], p[j % n]);
            if (d > most) { most = d; at = k; }
        }
        if (at < 0) continue;
        out.push_back(at % n);
        todo.push_back({i, at});
        todo.push_back({at, j});
    }
    std::sort(out.begin(), out.end());
    while (out.size() > 3) {  // um tremor a meio de um lado não é um canto: quase não vira
        const size_t m = out.size();
        size_t flat = m;
        float least = 0.35f;
        for (size_t k = 0; k < m; ++k) {
            const V u = p[out[k]] - p[out[(k + m - 1) % m]], v = p[out[(k + 1) % m]] - p[out[k]];
            const float turn = std::fabs(std::atan2(cross(u, v), dot(u, v)));
            if (turn < least) { least = turn; flat = k; }
        }
        if (flat == m) break;
        out.erase(out.begin() + static_cast<std::ptrdiff_t>(flat));
    }
    return out;
}

/** A reta de cada lado ajusta-se ao meio dele; os cantos são onde elas se cruzam. */
inline std::vector<V> sharpen(const std::vector<V>& p, const std::vector<int>& c) {
    const int n = static_cast<int>(p.size()), m = static_cast<int>(c.size());
    std::vector<V> o, d, out;
    for (int k = 0; k < m; ++k) {
        const int i = c[k], j = c[(k + 1) % m] + (k + 1 == m ? n : 0), cut = (j - i) / 6;
        V mid;
        int count = 0;
        for (int q = i + cut; q <= j - cut; ++q, ++count) mid = mid + p[q % n];
        mid = mid * (1.f / static_cast<float>(count));
        float xx = 0, xy = 0, yy = 0;
        for (int q = i + cut; q <= j - cut; ++q) { const V e = p[q % n] - mid; xx += e.x * e.x; xy += e.x * e.y; yy += e.y * e.y; }
        const float a = 0.5f * std::atan2(2.f * xy, xx - yy);
        o.push_back(mid);
        d.push_back({std::cos(a), std::sin(a)});
    }
    for (int k = 0; k < m; ++k) {
        const int b = (k + m - 1) % m;  // o canto k está entre o lado anterior e o lado k
        const float x = cross(d[b], d[k]);
        out.push_back(std::fabs(x) < 0.15f ? p[c[k]] : o[b] + d[b] * (cross(o[k] - o[b], d[k]) / x));
    }
    return out;
}

/** Com os quatro cantos quase retos, o retângulo que lhes assenta melhor; quase direito, fica direito. */
inline bool squareUp(std::vector<V>* q) {
    float s = 0, c = 0;
    for (int k = 0; k < 4; ++k) {
        const V a = (*q)[(k + 1) % 4] - (*q)[k], b = (*q)[(k + 2) % 4] - (*q)[(k + 1) % 4];
        if (std::fabs(dot(a, b)) > 0.26f * len(a) * len(b)) return false;  // 15 graus
        const float t = 4.f * std::atan2(a.y, a.x);
        s += std::sin(t) * len(a); c += std::cos(t) * len(a);
    }
    float turn = std::atan2(s, c) * 0.25f;
    if (std::fabs(turn) < 0.09f) turn = 0.f;
    const V u{std::cos(turn), std::sin(turn)}, v{-u.y, u.x};
    V mid;
    for (const V& p : *q) mid = mid + p * 0.25f;
    float w = 0, h = 0;
    for (const V& p : *q) { w += std::fabs(dot(p - mid, u)) * 0.25f; h += std::fabs(dot(p - mid, v)) * 0.25f; }
    if (std::min(w, h) > 0.92f * std::max(w, h)) w = h = (w + h) * 0.5f;  // quase quadrado
    for (V& p : *q) p = mid + u * std::copysign(w, dot(p - mid, u)) + v * std::copysign(h, dot(p - mid, v));
    return true;
}

/** Volta pelos cantos [q], a começar no ponto do contorno mais perto de [from]. */
inline std::vector<V> around(const std::vector<V>& q, V from) {
    const size_t m = q.size();
    size_t side = 0;
    float best = 1e30f, all = 0.f;
    for (size_t k = 0; k < m; ++k) {
        const float d = toSegment(from, q[k], q[(k + 1) % m]);
        if (d < best) { best = d; side = k; }
        all += len(q[(k + 1) % m] - q[k]);
    }
    size_t first = side;  // começa num canto: assim o princípio e o fim fecham-no
    if (len(from - q[(side + 1) % m]) < len(from - q[side])) first = (side + 1) % m;
    std::vector<V> out;
    for (size_t k = 0; k < m; ++k) {
        const V a = q[(first + k) % m], b = q[(first + k + 1) % m];
        const int n = std::max(4, static_cast<int>(len(b - a) / all * 96.f));
        out.push_back(a);
        for (const float t : {0.004f, 0.012f}) out.push_back(a + (b - a) * t);
        for (int i = 1; i < n; ++i) out.push_back(a + (b - a) * (static_cast<float>(i) / static_cast<float>(n)));
        for (const float t : {0.988f, 0.996f}) out.push_back(a + (b - a) * t);
    }
    out.push_back(q[first]);
    return out;
}

inline Shape open(const std::vector<V>& p, float size) {
    Shape s;
    V a = p.front(), b = p.back();
    s.pivot = a;
    const float chord = len(b - a);
    float mean, worst;
    gap(p, {a, b}, &mean, &worst);
    if (chord > 0.f && worst < 0.055f * chord) {
        s.kind = LINE;
        const V d = b - a;
        if (std::fabs(d.y) < 0.035f * chord) b.y = a.y;  // quase na horizontal ou na vertical: fica certa
        else if (std::fabs(d.x) < 0.035f * chord) b.x = a.x;
        for (int i = 0; i <= 32; ++i) s.outline.push_back(a + (b - a) * (static_cast<float>(i) / 32.f));
        return s;
    }
    // arco: a circunferência pelas pontas e pelo ponto a meio
    const V m = p[p.size() / 2], u = m - a, w = b - a;
    const float x = 2.f * cross(u, w);
    if (std::fabs(x) < 1e-6f) return s;
    const V c{a.x + (w.y * dot(u, u) - u.y * dot(w, w)) / x, a.y + (u.x * dot(w, w) - w.x * dot(u, u)) / x};
    const float r = len(a - c), a0 = std::atan2(a.y - c.y, a.x - c.x);
    float turn = 0.f;
    for (size_t i = 1; i < p.size(); ++i) turn += std::atan2(cross(p[i - 1] - c, p[i] - c), dot(p[i - 1] - c, p[i] - c));
    for (int i = 0; i <= 64; ++i) {
        const float t = a0 + turn * static_cast<float>(i) / 64.f;
        s.outline.push_back({c.x + r * std::cos(t), c.y + r * std::sin(t)});
    }
    gap(p, s.outline, &mean, &worst);
    if (mean < 0.022f * size && worst < 0.06f * size) s.kind = ARC;
    else s.outline.clear();
    return s;
}

inline Shape closed(const std::vector<V>& p, float size) {
    // elipse com a mesma área, o mesmo centro e a mesma inclinação que a volta
    float area = 0, cx = 0, cy = 0, xx = 0, xy = 0, yy = 0;
    const V o = p[0];
    for (size_t i = 0; i < p.size(); ++i) {
        const V a = p[i] - o, b = p[(i + 1) % p.size()] - o;
        const float k = cross(a, b);
        area += k * 0.5f;
        cx += (a.x + b.x) * k / 6.f; cy += (a.y + b.y) * k / 6.f;
        xx += (a.x * a.x + a.x * b.x + b.x * b.x) * k / 12.f;
        yy += (a.y * a.y + a.y * b.y + b.y * b.y) * k / 12.f;
        xy += (a.x * b.y + 2.f * a.x * a.y + 2.f * b.x * b.y + b.x * a.y) * k / 24.f;
    }
    Shape s;
    if (std::fabs(area) < 0.02f * size * size) return s;
    cx /= area; cy /= area;
    xx = xx / area - cx * cx; yy = yy / area - cy * cy; xy = xy / area - cx * cy;
    const V c = o + V{cx, cy};
    const float mid = (xx + yy) * 0.5f, off = std::hypot((xx - yy) * 0.5f, xy);
    float ra = 2.f * std::sqrt(std::max(0.f, mid + off)), rb = 2.f * std::sqrt(std::max(0.f, mid - off));
    float turn = 0.5f * std::atan2(2.f * xy, xx - yy);
    Shape e;
    e.kind = ELLIPSE;
    e.pivot = c;
    if (rb > 0.86f * ra) { ra = rb = std::sqrt(ra * rb); e.kind = CIRCLE; }
    const V u{std::cos(turn), std::sin(turn)}, v{-u.y, u.x};
    const V first = p[0] - c;
    const float t0 = std::atan2(dot(first, v) / std::max(1e-6f, rb), dot(first, u) / std::max(1e-6f, ra)), way = area > 0.f ? 1.f : -1.f;
    for (int i = 0; i <= 96; ++i) {
        const float t = t0 + way * 2.f * kPi * static_cast<float>(i) / 96.f;
        e.outline.push_back(c + u * (ra * std::cos(t)) + v * (rb * std::sin(t)));
    }
    float roundMean, roundWorst;
    gap(p, e.outline, &roundMean, &roundWorst);

    // ou uma forma de três ou quatro cantos
    const std::vector<int> at = corners(p, 0.075f * size);
    float mean = 1e30f, worst = 1e30f;
    if (at.size() == 3 || at.size() == 4) {
        std::vector<V> q = sharpen(p, at);
        s.kind = q.size() == 3 ? TRIANGLE : squareUp(&q) ? RECT : QUAD;
        for (const V& a : q) s.pivot = s.pivot + a * (1.f / static_cast<float>(q.size()));
        s.outline = around(q, p[0]);
        gap(p, s.outline, &mean, &worst);
    }
    if (mean < roundMean && mean < 0.03f * size && worst < 0.1f * size) return s;
    if (roundMean < 0.03f * size && roundWorst < 0.1f * size) return e;
    return Shape{};
}

}  // namespace detail

/** A forma que o traço [hand] parece ser. */
inline Shape recognize(const std::vector<V>& hand) {
    if (hand.size() < 3) return {};
    float total = 0.f;
    V lo = hand[0], hi = hand[0];
    for (size_t i = 1; i < hand.size(); ++i) {
        total += len(hand[i] - hand[i - 1]);
        lo = {std::min(lo.x, hand[i].x), std::min(lo.y, hand[i].y)};
        hi = {std::max(hi.x, hand[i].x), std::max(hi.y, hand[i].y)};
    }
    const float size = len(hi - lo);
    if (!(size > 0.f) || total > 4.5f * size) return {};  // um rabisco
    std::vector<V> p = detail::even(hand, detail::kN);
    const bool round = len(p.back() - p.front()) < 0.16f * total;
    if (!round) return detail::open(p, size);
    p.pop_back();
    return detail::closed(p, size);
}

/** O contorno com o ponto [from] levado para [to]: roda e estica à volta do que fica quieto. */
inline std::vector<V> pulled(const Shape& s, V from, V to) {
    const V a = from - s.pivot, b = to - s.pivot;
    const float l = dot(a, a);
    if (!(l > 0.f)) return s.outline;
    const float c = dot(a, b) / l, k = cross(a, b) / l;
    std::vector<V> out;
    out.reserve(s.outline.size());
    for (const V& p : s.outline) { const V d = p - s.pivot; out.push_back({s.pivot.x + c * d.x - k * d.y, s.pivot.y + k * d.x + c * d.y}); }
    return out;
}

}  // namespace studio::snap
