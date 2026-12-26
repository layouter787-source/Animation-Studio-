// Malha dos traços para a GPU (só geometria, sem GL, por isso testa-se no computador):
//  1. o contorno é aligeirado (Douglas-Peucker) sem se afastar mais do que [tol] do original;
//  2. cada polígono é cosido em triângulos curtos, da largura do traço. Com o stencil a contar com sinal, o número de voltas
//     em cada ponto é exatamente o do polígono, mesmo onde o traço se dobra;
//  3. os vértices vão uma só vez e os triângulos por índices.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace studio::gl {

/** Um traço pronto a desenhar: os seus índices e os seis vértices da caixa que ocupa (na folha). */
struct Stroke {
    int first = 0, count = 0;  // índices
    int cover = 0;             // primeiro dos seis vértices da caixa
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;  // a caixa, na folha (o que está fora do ecrã nem se envia à GPU)
    float rgba[4] = {0, 0, 0, 1};  // cor direta e opacidade
    bool erase = false;
};

struct Mesh {
    std::vector<float> verts;   // x, y
    std::vector<uint32_t> idx;  // três por triângulo
};

namespace detail {

/** Marca em [keep] os pontos a manter no troço aberto [a, b] (índices módulo [n]). */
inline void thin(const float* p, int n, int a, int b, float tol2, std::vector<uint8_t>& keep, std::vector<std::pair<int, int>>& stack) {
    stack.clear();
    stack.push_back({a, b});
    while (!stack.empty()) {
        const auto [i, j] = stack.back();
        stack.pop_back();
        const float ax = p[2 * (i % n)], ay = p[2 * (i % n) + 1];
        const float dx = p[2 * (j % n)] - ax, dy = p[2 * (j % n) + 1] - ay, l2 = dx * dx + dy * dy;
        float worst = tol2;
        int at = -1;
        for (int k = i + 1; k < j; ++k) {
            const float px = p[2 * (k % n)] - ax, py = p[2 * (k % n) + 1] - ay;
            const float t = l2 > 0.f ? std::min(1.f, std::max(0.f, (px * dx + py * dy) / l2)) : 0.f;
            const float ex = px - t * dx, ey = py - t * dy, d = ex * ex + ey * ey;
            if (d > worst) { worst = d; at = k; }
        }
        if (at < 0) continue;
        keep[static_cast<size_t>(at % n)] = 1;
        stack.push_back({i, at});
        stack.push_back({at, j});
    }
}

}  // namespace detail

/** Junta à malha os polígonos [n, x0, y0, …]; [tol]: desvio máximo do contorno, nas mesmas unidades (0 = não aligeirar). */
inline Stroke append(Mesh& m, const std::vector<float>& polys, float tol) {
    Stroke s;
    s.first = static_cast<int>(m.idx.size());
    float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
    std::vector<uint8_t> keep;
    std::vector<std::pair<int, int>> stack;
    for (size_t k = 0; k < polys.size();) {
        const int n = static_cast<int>(polys[k]);
        if (n < 3 || k + 1 + 2 * static_cast<size_t>(n) > polys.size()) break;
        const float* p = polys.data() + k + 1;
        k += 1 + 2 * static_cast<size_t>(n);
        keep.assign(static_cast<size_t>(n), tol > 0.f ? 0 : 1);
        if (tol > 0.f) {  // fecha-se em dois troços: do primeiro ponto ao mais afastado dele, e de volta
            int far = 0;
            float best = -1.f;
            for (int i = 1; i < n; ++i) {
                const float d = (p[2 * i] - p[0]) * (p[2 * i] - p[0]) + (p[2 * i + 1] - p[1]) * (p[2 * i + 1] - p[1]);
                if (d > best) { best = d; far = i; }
            }
            keep[0] = keep[static_cast<size_t>(far)] = 1;
            detail::thin(p, n, 0, far, tol * tol, keep, stack);
            detail::thin(p, n, far, n, tol * tol, keep, stack);
        }
        const uint32_t base = static_cast<uint32_t>(m.verts.size() / 2);
        for (int i = 0; i < n; ++i) {
            if (!keep[static_cast<size_t>(i)]) continue;
            m.verts.push_back(p[2 * i]);
            m.verts.push_back(p[2 * i + 1]);
            x0 = std::min(x0, p[2 * i]); x1 = std::max(x1, p[2 * i]);
            y0 = std::min(y0, p[2 * i + 1]); y1 = std::max(y1, p[2 * i + 1]);
        }
        const uint32_t end = static_cast<uint32_t>(m.verts.size() / 2);
        if (end - base < 3) { m.verts.resize(base * 2); continue; }  // mais fino do que a tolerância
        // cose das duas extremidades para o meio, sempre pela diagonal mais curta
        auto d2 = [&](uint32_t a, uint32_t b) {
            const float dx = m.verts[2 * a] - m.verts[2 * b], dy = m.verts[2 * a + 1] - m.verts[2 * b + 1];
            return dx * dx + dy * dy;
        };
        for (uint32_t i = base, j = end - 1; j - i >= 2;) {
            if (d2(i + 1, j) <= d2(i, j - 1)) { m.idx.insert(m.idx.end(), {i, i + 1, j}); ++i; }
            else { m.idx.insert(m.idx.end(), {i, j - 1, j}); --j; }
        }
    }
    s.count = static_cast<int>(m.idx.size()) - s.first;
    s.cover = static_cast<int>(m.verts.size() / 2);
    s.x0 = x0; s.y0 = y0; s.x1 = x1; s.y1 = y1;
    if (s.count > 0) m.verts.insert(m.verts.end(), {x0, y0, x1, y0, x0, y1, x0, y1, x1, y0, x1, y1});
    return s;
}

}  // namespace studio::gl
