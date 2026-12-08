// Seleção por máscara, em C++ (só C++ padrão; a ponte JNI está em studio_select_jni.hpp).
//
// A seleção é uma máscara de bytes (0 = fora, 1 = dentro) sobre uma grelha de w·h células, cada célula = 1/k de unidade da folha.
// Formas (retângulo, elipse, laço por polígono com regra do enrolamento), varinha mágica (por cor, contígua ou global),
// combinar (substituir, somar, subtrair, intersetar), inverter, expandir/contrair (disco), suavizar, caixa, recorte e contorno.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace studio::sel {

using Mask = std::vector<uint8_t>;
enum Op : int { REPLACE = 0, ADD = 1, SUBTRACT = 2, INTERSECT = 3 };

inline size_t idx(int x, int y, int w) { return static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x); }

/** Retângulo (ou elipse inscrita) com cantos em unidades da folha; uma célula está dentro se o seu centro está dentro. */
inline Mask shape(int w, int h, int k, float x0, float y0, float x1, float y1, bool ellipse) {
    Mask m(static_cast<size_t>(std::max(0, w)) * static_cast<size_t>(std::max(0, h)), 0);
    if (w <= 0 || h <= 0 || k <= 0) return m;
    const float lx = std::min(x0, x1), hx = std::max(x0, x1), ly = std::min(y0, y1), hy = std::max(y0, y1);
    const float cx = (lx + hx) / 2.f, cy = (ly + hy) / 2.f, rx = (hx - lx) / 2.f, ry = (hy - ly) / 2.f;
    if (rx <= 0.f || ry <= 0.f) return m;
    const float kk = static_cast<float>(k);
    for (int y = 0; y < h; ++y) {
        const float py = (static_cast<float>(y) + 0.5f) / kk;
        if (py < ly || py > hy) continue;
        for (int x = 0; x < w; ++x) {
            const float px = (static_cast<float>(x) + 0.5f) / kk;
            if (px < lx || px > hx) continue;
            if (ellipse) {
                const float dx = (px - cx) / rx, dy = (py - cy) / ry;
                if (dx * dx + dy * dy > 1.f) continue;
            }
            m[idx(x, y, w)] = 1;
        }
    }
    return m;
}

/** Polígono (x, y, ... em unidades da folha) com a regra do enrolamento: um laço que se cruza fica todo selecionado. */
inline Mask polygon(int w, int h, int k, const float* xy, int n) {
    Mask m(static_cast<size_t>(std::max(0, w)) * static_cast<size_t>(std::max(0, h)), 0);
    if (n < 3 || w <= 0 || h <= 0 || k <= 0) return m;
    const float kk = static_cast<float>(k);
    std::vector<float> xs(static_cast<size_t>(n));
    std::vector<int> dirs(static_cast<size_t>(n));
    for (int row = 0; row < h; ++row) {
        const float y = (static_cast<float>(row) + 0.5f) / kk;
        int cnt = 0;
        for (int i = 0; i < n; ++i) {
            const int j = (i + 1 == n) ? 0 : i + 1;
            const float ax = xy[2 * i], ay = xy[2 * i + 1], bx = xy[2 * j], by = xy[2 * j + 1];
            const bool up = ay <= y && by > y, down = by <= y && ay > y;
            if (up || down) {
                const float t = (y - ay) / (by - ay);
                xs[static_cast<size_t>(cnt)] = ax + t * (bx - ax);
                dirs[static_cast<size_t>(cnt)] = up ? 1 : -1;
                ++cnt;
            }
        }
        if (cnt < 2) continue;
        for (int i = 1; i < cnt; ++i) {  // ordenação por inserção (poucos cruzamentos por linha)
            const float xv = xs[static_cast<size_t>(i)];
            const int dv = dirs[static_cast<size_t>(i)];
            int j = i - 1;
            while (j >= 0 && xs[static_cast<size_t>(j)] > xv) {
                xs[static_cast<size_t>(j + 1)] = xs[static_cast<size_t>(j)];
                dirs[static_cast<size_t>(j + 1)] = dirs[static_cast<size_t>(j)];
                --j;
            }
            xs[static_cast<size_t>(j + 1)] = xv;
            dirs[static_cast<size_t>(j + 1)] = dv;
        }
        int winding = 0;
        for (int i = 0; i + 1 < cnt; ++i) {
            winding += dirs[static_cast<size_t>(i)];
            if (winding == 0) continue;
            const int c0 = std::clamp(static_cast<int>(std::ceil(xs[static_cast<size_t>(i)] * kk - 0.5f)), 0, w);
            const int c1 = std::clamp(static_cast<int>(std::ceil(xs[static_cast<size_t>(i + 1)] * kk - 0.5f)), 0, w);
            for (int c = c0; c < c1; ++c) m[idx(c, row, w)] = 1;
        }
    }
    return m;
}

/** Diferença máxima entre canais ARGB (0..255). */
inline int colorDist(uint32_t a, uint32_t b) {
    int d = 0;
    for (int s = 0; s < 32; s += 8) d = std::max(d, std::abs(static_cast<int>((a >> s) & 0xFF) - static_cast<int>((b >> s) & 0xFF)));
    return d;
}

/**
 * Varinha mágica: seleciona as células cuja cor está a menos de [tol] (0..255) da cor da célula (sx, sy).
 * [contiguous]: só a região ligada (4 vizinhos); senão, todas as células da imagem com essa cor.
 * Píxeis transparentes contam como uma cor (o alfa é um canal): tocar num vazio seleciona o vazio.
 */
inline Mask wand(const uint32_t* px, int w, int h, int sx, int sy, int tol, bool contiguous) {
    Mask m(static_cast<size_t>(std::max(0, w)) * static_cast<size_t>(std::max(0, h)), 0);
    if (w <= 0 || h <= 0 || sx < 0 || sy < 0 || sx >= w || sy >= h) return m;
    uint32_t seed = px[idx(sx, sy, w)];
    if ((seed >> 24) == 0) seed = 0;  // todos os transparentes são iguais, seja qual for o RGB
    auto same = [&](uint32_t c) {
        if ((c >> 24) == 0) c = 0;
        return colorDist(c, seed) <= tol;
    };
    if (!contiguous) {
        for (size_t i = 0; i < m.size(); ++i) m[i] = same(px[i]) ? 1 : 0;
        return m;
    }
    std::vector<int> stack;
    stack.push_back(sy * w + sx);
    m[idx(sx, sy, w)] = 1;
    while (!stack.empty()) {
        const int p = stack.back();
        stack.pop_back();
        const int x = p % w, y = p / w;
        const int nb[4][2] = {{x - 1, y}, {x + 1, y}, {x, y - 1}, {x, y + 1}};
        for (const auto& q : nb) {
            if (q[0] < 0 || q[1] < 0 || q[0] >= w || q[1] >= h) continue;
            const size_t qi = idx(q[0], q[1], w);
            if (m[qi] || !same(px[qi])) continue;
            m[qi] = 1;
            stack.push_back(q[1] * w + q[0]);
        }
    }
    return m;
}

inline Mask combine(const Mask& a, const Mask& b, int op) {
    if (op == REPLACE) return b;
    Mask r(a.size(), 0);
    for (size_t i = 0; i < a.size(); ++i) {
        const bool x = a[i] != 0, y = i < b.size() && b[i] != 0;
        bool v = false;
        if (op == ADD) v = x || y; else if (op == SUBTRACT) v = x && !y; else v = x && y;
        r[i] = v ? 1 : 0;
    }
    return r;
}

inline Mask invert(const Mask& a) {
    Mask r(a.size());
    for (size_t i = 0; i < a.size(); ++i) r[i] = a[i] ? 0 : 1;
    return r;
}

/** Expande a seleção em [r] células (disco). */
inline Mask grow(const Mask& a, int w, int h, int r) {
    if (r <= 0 || w <= 0 || h <= 0 || a.size() != static_cast<size_t>(w) * static_cast<size_t>(h)) return a;
    r = std::min(r, 256);
    Mask out(a.size(), 0);
    std::vector<int> pre(static_cast<size_t>(w) + 1);
    Mask hd(a.size());
    for (int dy = 0; dy <= r; ++dy) {
        const int hw = static_cast<int>(std::floor(std::sqrt(static_cast<float>(r * r - dy * dy)) + 1e-4f));
        for (int y = 0; y < h; ++y) {  // dilatação horizontal de largura hw na linha y
            pre[0] = 0;
            for (int x = 0; x < w; ++x) pre[static_cast<size_t>(x) + 1] = pre[static_cast<size_t>(x)] + (a[idx(x, y, w)] ? 1 : 0);
            for (int x = 0; x < w; ++x) {
                const int lo = std::max(0, x - hw), hi = std::min(w, x + hw + 1);
                hd[idx(x, y, w)] = (pre[static_cast<size_t>(hi)] - pre[static_cast<size_t>(lo)]) > 0 ? 1 : 0;
            }
        }
        for (int sign = (dy == 0 ? 1 : -1); sign <= 1; sign += 2) {
            for (int y = 0; y < h; ++y) {
                const int sy = y + sign * dy;
                if (sy < 0 || sy >= h) continue;
                for (int x = 0; x < w; ++x) if (hd[idx(x, sy, w)]) out[idx(x, y, w)] = 1;
            }
        }
    }
    return out;
}

/** Positivo expande, negativo contrai (as bordas da folha não contam como seleção). */
inline Mask resize(const Mask& a, int w, int h, int r) {
    if (r > 0) return grow(a, w, h, r);
    if (r < 0) return invert(grow(invert(a), w, h, -r));
    return a;
}

/** Suaviza o contorno (média de caixa de raio [r] e limiar a 50%): tira dentes e buracos pequenos. */
inline Mask smooth(const Mask& a, int w, int h, int r) {
    if (r <= 0 || w <= 0 || h <= 0 || a.size() != static_cast<size_t>(w) * static_cast<size_t>(h)) return a;
    r = std::min(r, 64);
    std::vector<int> tmp(a.size());
    std::vector<int> pre(static_cast<size_t>(std::max(w, h)) + 1);
    for (int y = 0; y < h; ++y) {
        pre[0] = 0;
        for (int x = 0; x < w; ++x) pre[static_cast<size_t>(x) + 1] = pre[static_cast<size_t>(x)] + (a[idx(x, y, w)] ? 1 : 0);
        for (int x = 0; x < w; ++x) tmp[idx(x, y, w)] = pre[static_cast<size_t>(std::min(w, x + r + 1))] - pre[static_cast<size_t>(std::max(0, x - r))];
    }
    Mask out(a.size(), 0);
    const int full = (2 * r + 1) * (2 * r + 1);
    for (int x = 0; x < w; ++x) {
        pre[0] = 0;
        for (int y = 0; y < h; ++y) pre[static_cast<size_t>(y) + 1] = pre[static_cast<size_t>(y)] + tmp[idx(x, y, w)];
        for (int y = 0; y < h; ++y) {
            const int s = pre[static_cast<size_t>(std::min(h, y + r + 1))] - pre[static_cast<size_t>(std::max(0, y - r))];
            out[idx(x, y, w)] = (2 * s >= full) ? 1 : 0;
        }
    }
    return out;
}

struct Box { int x0 = 0, y0 = 0, x1 = 0, y1 = 0; long long count = 0; };  // [x0, x1) × [y0, y1); vazio: count = 0

inline Box bounds(const Mask& a, int w, int h) {
    Box b;
    b.x0 = w; b.y0 = h; b.x1 = 0; b.y1 = 0;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            if (!a[idx(x, y, w)]) continue;
            ++b.count;
            b.x0 = std::min(b.x0, x); b.x1 = std::max(b.x1, x + 1);
            b.y0 = std::min(b.y0, y); b.y1 = std::max(b.y1, y + 1);
        }
    }
    if (b.count == 0) { b.x0 = b.y0 = b.x1 = b.y1 = 0; }
    return b;
}

inline Mask crop(const Mask& a, int w, int h, int x0, int y0, int x1, int y1) {
    x0 = std::clamp(x0, 0, w); x1 = std::clamp(x1, 0, w); y0 = std::clamp(y0, 0, h); y1 = std::clamp(y1, 0, h);
    if (x1 <= x0 || y1 <= y0) return {};
    Mask r(static_cast<size_t>(x1 - x0) * static_cast<size_t>(y1 - y0));
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) r[static_cast<size_t>(y - y0) * static_cast<size_t>(x1 - x0) + static_cast<size_t>(x - x0)] = a[idx(x, y, w)];
    return r;
}

/** Contorno: segmentos (x0, y0, x1, y1, ...) em unidades da folha, juntando células seguidas do mesmo lado. */
inline std::vector<float> outline(const Mask& a, int w, int h, int k) {
    std::vector<float> o;
    const float inv = 1.f / static_cast<float>(std::max(1, k));
    auto at = [&](int x, int y) { return x >= 0 && y >= 0 && x < w && y < h && a[idx(x, y, w)] != 0; };
    for (int y = 0; y <= h; ++y) {  // arestas horizontais entre a linha y-1 e a y
        int start = -1;
        for (int x = 0; x <= w; ++x) {
            const bool edge = x < w && (at(x, y - 1) != at(x, y));
            if (edge && start < 0) start = x;
            if (!edge && start >= 0) {
                o.push_back(start * inv); o.push_back(y * inv); o.push_back(x * inv); o.push_back(y * inv);
                start = -1;
            }
        }
    }
    for (int x = 0; x <= w; ++x) {  // arestas verticais entre a coluna x-1 e a x
        int start = -1;
        for (int y = 0; y <= h; ++y) {
            const bool edge = y < h && (at(x - 1, y) != at(x, y));
            if (edge && start < 0) start = y;
            if (!edge && start >= 0) {
                o.push_back(x * inv); o.push_back(start * inv); o.push_back(x * inv); o.push_back(y * inv);
                start = -1;
            }
        }
    }
    return o;
}

}  // namespace studio::sel
