// Malha dos traços para a GPU (só geometria, sem GL, por isso testa-se no computador).
//
// O traço vai como a UNIÃO de peças simples, todas viradas para o mesmo lado:
//  - uma faixa de quadriláteros ao longo da linha central (os dois bordos à distância do raio);
//  - um leque nas curvas onde a normal roda muito de um ponto para o seguinte;
//  - um círculo nas duas pontas.
// A GPU pinta cada amostra uma só vez, numa única passagem: não conta voltas (o contador só vai até 255 e um traço grosso
// com muitas peças no mesmo sítio dava um fio branco) nem empilha um círculo em cada ponto de uma curva (custava o ecrã
// várias vezes por traço). A faixa é aligeirada (Douglas-Peucker nos dois bordos ao mesmo tempo) sem se afastar mais do
// que [tol] do original.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "studio_ink.hpp"

namespace studio::gl {

/** Um traço pronto a desenhar: os seus índices e a caixa que ocupa (na folha). */
struct Stroke {
    int first = 0, count = 0;  // índices
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;  // a caixa, na folha (o que está fora do ecrã nem se envia à GPU)
};

struct Mesh {
    std::vector<float> verts;   // x, y
    std::vector<float> tones;   // um por vértice, só nas malhas com sombra (studio_tone.hpp)
    std::vector<uint32_t> idx;  // três por triângulo
};

namespace detail {

using V = ink::detail::V;

/** Distância ao quadrado de p ao segmento ab. */
inline float away(V p, V a, V b) {
    const float dx = b.x - a.x, dy = b.y - a.y, l2 = dx * dx + dy * dy;
    const float px = p.x - a.x, py = p.y - a.y;
    const float t = l2 > 0.f ? std::min(1.f, std::max(0.f, (px * dx + py * dy) / l2)) : 0.f;
    const float ex = px - t * dx, ey = py - t * dy;
    return ex * ex + ey * ey;
}

struct Builder {
    Mesh& m;
    Stroke& s;
    uint32_t vertex(V p) {
        m.verts.push_back(p.x);
        m.verts.push_back(p.y);
        s.x0 = std::min(s.x0, p.x); s.x1 = std::max(s.x1, p.x);
        s.y0 = std::min(s.y0, p.y); s.y1 = std::max(s.y1, p.y);
        return static_cast<uint32_t>(m.verts.size() / 2 - 1);
    }
    /** Um triângulo, sempre virado para o mesmo lado (o dos círculos e das faixas do contorno). */
    void triangle(uint32_t a, uint32_t b, uint32_t c) {
        const float ax = m.verts[2 * a], ay = m.verts[2 * a + 1];
        const float cross = (m.verts[2 * b] - ax) * (m.verts[2 * c + 1] - ay) - (m.verts[2 * c] - ax) * (m.verts[2 * b + 1] - ay);
        if (cross > 0.f) std::swap(b, c);
        m.idx.insert(m.idx.end(), {a, b, c});
    }
    /** Lados para que um arco de raio [r] e [angle] radianos não se afaste mais do que [tol] do círculo. */
    static int sides(float r, float angle, float tol) {
        const float each = tol > 0.f && r > tol ? 2.f * std::acos(1.f - tol / r) : ink::detail::kPi / 4.f;
        return std::max(1, static_cast<int>(std::ceil(angle / std::max(0.02f, each))));
    }
    void circle(V c, float r, float tol) {
        const int n = std::max(8, std::min(128, sides(r, 2.f * ink::detail::kPi, tol)));
        uint32_t first = 0, last = 0;
        for (int i = 0; i < n; ++i) {
            const float a = 2.f * ink::detail::kPi * static_cast<float>(i) / static_cast<float>(n);
            const uint32_t v = vertex({c.x + r * std::cos(a), c.y + r * std::sin(a)});
            if (i == 0) first = v;
            else if (i > 1) triangle(first, last, v);
            last = v;
        }
    }
    /** Leque à volta de [c], de c + u*r até c + w*r (u e w unitários, pelo lado mais curto). */
    void fan(V c, float r, V u, V w, float tol) {
        const float angle = std::atan2(u.x * w.y - u.y * w.x, u.x * w.x + u.y * w.y);
        const int n = std::min(64, sides(r, std::fabs(angle), tol));
        const uint32_t hub = vertex(c);
        uint32_t last = vertex({c.x + u.x * r, c.y + u.y * r});
        for (int i = 1; i <= n; ++i) {
            const float a = angle * static_cast<float>(i) / static_cast<float>(n), cs = std::cos(a), sn = std::sin(a);
            const uint32_t v = vertex({c.x + (u.x * cs - u.y * sn) * r, c.y + (u.x * sn + u.y * cs) * r});
            triangle(hub, last, v);
            last = v;
        }
    }
};

}  // namespace detail

/** Junta à malha o traço [sp]; [tol]: desvio máximo do contorno, nas unidades da folha. */
inline Stroke append(Mesh& m, const ink::Spine& sp, float tol) {
    using detail::V;
    Stroke s;
    s.first = static_cast<int>(m.idx.size());
    const size_t N = sp.c.size();
    if (!N) return s;
    s.x0 = s.y0 = 1e30f;
    s.x1 = s.y1 = -1e30f;
    detail::Builder b{m, s};
    if (N == 1) {
        b.circle(sp.c[0], sp.r[0], tol);
        s.count = static_cast<int>(m.idx.size()) - s.first;
        return s;
    }
    auto edge = [&](size_t i, V n, float sign) { return V{sp.c[i].x + n.x * sp.r[i] * sign, sp.c[i].y + n.y * sp.r[i] * sign}; };
    std::vector<V> left(N), right(N);
    for (size_t i = 0; i < N; ++i) { left[i] = edge(i, sp.nrm[i], 1.f); right[i] = edge(i, sp.nrm[i], -1.f); }

    // as juntas onde a normal roda tanto que um quadrilátero cortaria a curva: ficam fixas e levam um leque
    std::vector<uint8_t> keep(N, 0), turn(N, 0);
    keep[0] = keep[N - 1] = 1;
    for (size_t i = 0; i + 1 < N; ++i) {
        const float dot = std::min(1.f, std::max(-1.f, sp.nrm[i].x * sp.nrm[i + 1].x + sp.nrm[i].y * sp.nrm[i + 1].y));
        const float half = std::sqrt(0.5f * (1.f + dot));  // cos de metade do ângulo entre as duas normais
        if (sp.r[i] * (1.f - half) > tol) { turn[i] = 1; keep[i] = keep[i + 1] = 1; }
    }
    // aligeira cada troço entre pontos fixos, a olhar para os dois bordos ao mesmo tempo
    std::vector<std::pair<size_t, size_t>> stack;
    for (size_t from = 0, i = 1; i < N; ++i) {
        if (!keep[i]) continue;
        stack.push_back({from, i});
        from = i;
    }
    while (!stack.empty()) {
        const auto [i, j] = stack.back();
        stack.pop_back();
        float worst = tol * tol;
        size_t at = 0;
        for (size_t k = i + 1; k < j; ++k) {
            const float d = std::max(detail::away(left[k], left[i], left[j]), detail::away(right[k], right[i], right[j]));
            if (d > worst) { worst = d; at = k; }
        }
        if (!at) continue;
        keep[at] = 1;
        stack.push_back({i, at});
        stack.push_back({at, j});
    }

    b.circle(sp.c[0], sp.r[0], tol);
    uint32_t l = b.vertex(left[0]), r = b.vertex(right[0]);
    for (size_t prev = 0, i = 1; i < N; ++i) {
        if (!keep[i]) continue;
        V nl = left[i], nr = right[i];
        if (turn[prev] && i == prev + 1) {  // roda primeiro à volta do ponto, depois segue já com a normal seguinte
            const V u = sp.nrm[prev], w = sp.nrm[i];
            b.fan(sp.c[prev], sp.r[prev], u, w, tol);
            b.fan(sp.c[prev], sp.r[prev], {-u.x, -u.y}, {-w.x, -w.y}, tol);
            l = b.vertex(edge(prev, w, 1.f));
            r = b.vertex(edge(prev, w, -1.f));
        }
        const uint32_t l2 = b.vertex(nl), r2 = b.vertex(nr);
        b.triangle(l, l2, r2);
        b.triangle(l, r2, r);
        l = l2;
        r = r2;
        prev = i;
    }
    b.circle(sp.c[N - 1], sp.r[N - 1], tol);
    s.count = static_cast<int>(m.idx.size()) - s.first;
    return s;
}

/** Junta à malha polígonos convexos [n, x0, y0, ...] (studio_shapes.hpp): cada um é um leque a partir do primeiro ponto. */
inline Stroke append(Mesh& m, const std::vector<float>& polys, const std::vector<float>* tones = nullptr) {
    if (tones) m.tones.insert(m.tones.end(), tones->begin(), tones->end());
    Stroke s;
    s.first = static_cast<int>(m.idx.size());
    if (polys.empty()) return s;
    s.x0 = s.y0 = 1e30f;
    s.x1 = s.y1 = -1e30f;
    m.verts.reserve(m.verts.size() + polys.size());
    m.idx.reserve(m.idx.size() + polys.size() * 3 / 2);
    detail::Builder b{m, s};
    for (size_t k = 0; k < polys.size();) {
        const size_t n = static_cast<size_t>(polys[k]);
        if (n < 3 || k + 1 + 2 * n > polys.size()) break;
        const uint32_t first = b.vertex({polys[k + 1], polys[k + 2]});
        uint32_t last = b.vertex({polys[k + 3], polys[k + 4]});
        for (size_t i = 2; i < n; ++i) {
            const uint32_t v = b.vertex({polys[k + 1 + 2 * i], polys[k + 2 + 2 * i]});
            b.triangle(first, last, v);
            last = v;
        }
        k += 1 + 2 * n;
    }
    s.count = static_cast<int>(m.idx.size()) - s.first;
    return s;
}

}  // namespace studio::gl
