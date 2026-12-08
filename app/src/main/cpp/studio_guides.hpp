// Réguas e ferramentas de apoio ao desenho, em C++.
//  - Régua (guia): reta, elipse/círculo ou retângulo/quadrado, com posição, tamanho e rotação. O traço pode ser puxado
//    para a régua: cada ponto vai para o ponto mais próximo do contorno dela (como a régua do FlipaClip: o traço segue a forma).
//  - Régua de simetria: eixo (reflexão) ou N eixos (radial); devolve as cópias espelhadas de um traço.
//  - Ferramentas de apoio: dados dois pontos do arrasto, gera o contorno de uma linha, retângulo, quadrado, elipse ou círculo.
// Só C++ padrão; sem dependências.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

namespace studio {
namespace guides {

constexpr float kPi = 3.14159265358979323846f;

enum Kind : int { NONE = 0, LINE = 1, ELLIPSE = 2, RECT = 3, MIRROR = 4 };
enum Shape : int { S_LINE = 1, S_RECT = 2, S_SQUARE = 3, S_ELLIPSE = 4, S_CIRCLE = 5 };

/** Guia: centro (cx, cy), meias-dimensões (a, b), rotação [rot] (rad). Reta/espelho: o eixo passa pelo centro com direção [rot]. */
struct Guide {
    int kind = NONE;
    float cx = 0, cy = 0, a = 100, b = 100, rot = 0;
    int count = 2;  // espelho: número de eixos/cópias (2 = reflexão simples; >2 = radial)
};

namespace detail {
struct V { float x, y; };

inline V toLocal(const Guide& g, float x, float y) {
    const float c = std::cos(g.rot), s = std::sin(g.rot), dx = x - g.cx, dy = y - g.cy;
    return {dx * c + dy * s, -dx * s + dy * c};
}
inline V toWorld(const Guide& g, float lx, float ly) {
    const float c = std::cos(g.rot), s = std::sin(g.rot);
    return {g.cx + lx * c - ly * s, g.cy + lx * s + ly * c};
}

/** Ponto mais próximo de (px, py) na elipse x²/a² + y²/b² = 1 (coordenadas locais): varredura grossa + refinamento. */
inline V nearestOnEllipse(float a, float b, float px, float py) {
    a = std::max(a, 1e-3f);
    b = std::max(b, 1e-3f);
    auto dist2 = [&](float t) { const float x = a * std::cos(t) - px, y = b * std::sin(t) - py; return x * x + y * y; };
    int best = 0;
    float bd = 1e30f;
    const int N = 360;
    for (int i = 0; i < N; ++i) {
        const float d = dist2(2.f * kPi * static_cast<float>(i) / N);
        if (d < bd) { bd = d; best = i; }
    }
    float lo = 2.f * kPi * static_cast<float>(best - 1) / N, hi = 2.f * kPi * static_cast<float>(best + 1) / N;
    for (int it = 0; it < 30; ++it) {  // seção áurea
        const float m1 = lo + (hi - lo) * 0.382f, m2 = lo + (hi - lo) * 0.618f;
        if (dist2(m1) < dist2(m2)) hi = m2; else lo = m1;
    }
    const float t = 0.5f * (lo + hi);
    return {a * std::cos(t), b * std::sin(t)};
}

inline V nearestOnSegment(V p, V q, float x, float y) {
    const float dx = q.x - p.x, dy = q.y - p.y, l2 = dx * dx + dy * dy;
    float t = l2 > 0.f ? ((x - p.x) * dx + (y - p.y) * dy) / l2 : 0.f;
    t = std::min(1.f, std::max(0.f, t));
    return {p.x + dx * t, p.y + dy * t};
}
}  // namespace detail

/** Ponto mais próximo de (x, y) no contorno da régua; [dist] recebe a distância. Sem régua devolve o próprio ponto. */
inline void snap(const Guide& g, float x, float y, float* ox, float* oy, float* dist) {
    using namespace detail;
    V r{x, y};
    if (g.kind == LINE || g.kind == MIRROR) {
        const V l = toLocal(g, x, y);
        r = toWorld(g, l.x, 0.f);
    } else if (g.kind == ELLIPSE) {
        const V l = toLocal(g, x, y);
        const V n = nearestOnEllipse(g.a, g.b, l.x, l.y);
        r = toWorld(g, n.x, n.y);
    } else if (g.kind == RECT) {
        const V l = toLocal(g, x, y);
        const V c[4] = {{-g.a, -g.b}, {g.a, -g.b}, {g.a, g.b}, {-g.a, g.b}};
        float bd = 1e30f;
        V bp = c[0];
        for (int i = 0; i < 4; ++i) {
            const V p = nearestOnSegment(c[i], c[(i + 1) % 4], l.x, l.y);
            const float d = (p.x - l.x) * (p.x - l.x) + (p.y - l.y) * (p.y - l.y);
            if (d < bd) { bd = d; bp = p; }
        }
        r = toWorld(g, bp.x, bp.y);
    }
    *ox = r.x;
    *oy = r.y;
    *dist = std::hypot(r.x - x, r.y - y);
}

/**
 * Cópias espelhadas de um traço (sem o original). Reflexão: uma cópia. Radial (count > 2): count - 1 cópias rodadas em
 * torno do centro. Formato: pontos x, y seguidos, uma cópia a seguir à outra, cada uma com os mesmos n pontos.
 */
inline std::vector<float> mirror(const Guide& g, const float* xy, int n) {
    std::vector<float> out;
    if (g.kind != MIRROR || n <= 0) return out;
    const int copies = g.count <= 2 ? 1 : g.count - 1;
    out.reserve(static_cast<size_t>(copies) * n * 2);
    for (int k = 1; k <= copies; ++k) {
        for (int i = 0; i < n; ++i) {
            const float x = xy[2 * i], y = xy[2 * i + 1];
            if (g.count <= 2) {
                const detail::V l = detail::toLocal(g, x, y);
                const detail::V w = detail::toWorld(g, l.x, -l.y);  // reflexão no eixo local x
                out.push_back(w.x); out.push_back(w.y);
            } else {
                const float ang = 2.f * kPi * static_cast<float>(k) / static_cast<float>(g.count);
                const float c = std::cos(ang), s = std::sin(ang), dx = x - g.cx, dy = y - g.cy;
                out.push_back(g.cx + dx * c - dy * s);
                out.push_back(g.cy + dx * s + dy * c);
            }
        }
    }
    return out;
}

/** Contorno (pontos x, y) da ferramenta de apoio para o arrasto de (x0, y0) a (x1, y1); [step] = distância entre pontos. */
inline std::vector<float> shape(int kind, float x0, float y0, float x1, float y1, float step) {
    std::vector<float> o;
    step = std::max(0.5f, step);
    auto push = [&](float x, float y) { o.push_back(x); o.push_back(y); };
    auto seg = [&](float ax, float ay, float bx, float by, bool first) {
        const float l = std::hypot(bx - ax, by - ay);
        const int n = std::max(1, static_cast<int>(std::ceil(l / step)));
        for (int i = first ? 0 : 1; i <= n; ++i) {
            const float t = static_cast<float>(i) / n;
            push(ax + (bx - ax) * t, ay + (by - ay) * t);
        }
    };
    float dx = x1 - x0, dy = y1 - y0;
    if (kind == S_SQUARE || kind == S_CIRCLE) {
        const float m = std::max(std::fabs(dx), std::fabs(dy));
        dx = dx < 0.f ? -m : m;
        dy = dy < 0.f ? -m : m;
    }
    const float ex = x0 + dx, ey = y0 + dy;
    if (kind == S_LINE) {
        seg(x0, y0, x1, y1, true);
    } else if (kind == S_RECT || kind == S_SQUARE) {
        seg(x0, y0, ex, y0, true);
        seg(ex, y0, ex, ey, false);
        seg(ex, ey, x0, ey, false);
        seg(x0, ey, x0, y0, false);
    } else if (kind == S_ELLIPSE || kind == S_CIRCLE) {
        const float cx = (x0 + ex) * 0.5f, cy = (y0 + ey) * 0.5f, rx = std::fabs(dx) * 0.5f, ry = std::fabs(dy) * 0.5f;
        const float per = kPi * (3.f * (rx + ry) - std::sqrt((3.f * rx + ry) * (rx + 3.f * ry)));  // Ramanujan
        const int n = std::max(8, static_cast<int>(std::ceil(per / step)));
        for (int i = 0; i <= n; ++i) {
            const float t = 2.f * kPi * static_cast<float>(i) / n;
            push(cx + rx * std::cos(t - kPi / 2.f), cy + ry * std::sin(t - kPi / 2.f));
        }
    }
    return o;
}

}  // namespace guides
}  // namespace studio
