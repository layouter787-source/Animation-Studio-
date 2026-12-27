// O que se pinta num desenho, em quadradinhos da folha: a GPU só toca onde há mesmo tinta, em vez da caixa inteira à volta.
//  - Um balde reparte-se em quadradinhos cheios (cor lisa, sem contas), vazios (não se pintam) e de borda (a conta fina).
//  - Um traço de toques cobre alguns quadradinhos da sua caixa; os outros não têm nada.
// Só contas, sem GL. O resultado no ecrã é o mesmo, píxel a píxel: cada quadradinho sabe a folga com que foi medido e, quando o
// zoom afastado a gasta, quem desenha volta à caixa inteira.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace studio::blocks {

// ---------- balde ----------

constexpr int kGroups = 4;  // um quadradinho são 4 x 4 grupos de células; à volta, um grupo de folga tem de ser igual

/** Células por lado de um grupo, para células de [unit] unidades da folha: pelo menos 8 unidades (a folga tem de se ver de longe). */
inline int groupFor(float unit) {
    int g = 8;
    while (static_cast<float>(g) * unit < 8.f && g < 1024) g *= 2;
    return g;
}

/** Quadradinhos de uma grelha, em pares (coluna, linha); a coluna -1 é a que fica antes da grelha. */
struct Fill {
    int group = 8;
    int side() const { return group * kGroups; }  // células por lado de um quadradinho
    std::vector<float> full, edge;
    // o mapa para dentro dos de borda, um valor por grupo, com um grupo a mais de cada lado:
    // 0 = vazio à volta, 255 = cheio à volta, 128 = é preciso fazer a conta
    std::vector<uint8_t> map;
    int mapW = 0, mapH = 0;
};

/** Reparte a grelha [w] x [h] (0 = vazio, 255 = pintada). Fora da grelha não há tinta. */
inline Fill split(const std::vector<uint8_t>& grid, int w, int h, float unit = 1.f) {
    Fill out;
    const int G = out.group = groupFor(unit);
    if (w <= 0 || h <= 0 || grid.size() < static_cast<size_t>(w) * h) return out;
    // por grupo: alguma célula pintada, e todas pintadas (o que sai fora da grelha conta como vazio)
    const int uw = (w + G - 1) / G, uh = (h + G - 1) / G;
    std::vector<uint8_t> any(static_cast<size_t>(uw) * uh, 0), all(static_cast<size_t>(uw) * uh, 1);
    for (int y = 0; y < h; ++y) {
        const uint8_t* g = &grid[static_cast<size_t>(y) * w];
        uint8_t* some = &any[static_cast<size_t>(y / G) * uw];
        uint8_t* every = &all[static_cast<size_t>(y / G) * uw];
        for (int x = 0; x < w; x += 8) {  // oito de cada vez; as que faltam no fim da linha ficam vazias
            uint64_t v = 0;
            if (x + 8 <= w) std::memcpy(&v, g + x, 8);
            else std::memcpy(&v, g + x, static_cast<size_t>(w - x));
            some[x / G] |= v != 0;
            every[x / G] &= v == ~uint64_t{0};
        }
    }
    if (w % G) for (int v = 0; v < uh; ++v) all[static_cast<size_t>(v + 1) * uw - 1] = 0;
    if (h % G) std::fill(all.end() - uw, all.end(), uint8_t{0});
    out.mapW = uw + 2; out.mapH = uh + 2;
    out.map.assign(static_cast<size_t>(out.mapW) * out.mapH, 0);
    for (int y = -1; y <= uh; ++y)
        for (int x = -1; x <= uw; ++x) {
            bool ink = false, full = true;
            for (int v = y - 1; v <= y + 1; ++v)
                for (int u = x - 1; u <= x + 1; ++u) {
                    if (u < 0 || v < 0 || u >= uw || v >= uh) { full = false; continue; }
                    const size_t i = static_cast<size_t>(v) * uw + u;
                    ink = ink || any[i];
                    full = full && all[i];
                }
            out.map[static_cast<size_t>(y + 1) * out.mapW + x + 1] = full ? 255 : ink ? 128 : 0;
        }
    for (int by = -1; by * out.side() < h + G; ++by)
        for (int bx = -1; bx * out.side() < w + G; ++bx) {
            bool ink = false, full = true;
            for (int y = by * kGroups; y < (by + 1) * kGroups; ++y)
                for (int x = bx * kGroups; x < (bx + 1) * kGroups; ++x) {
                    const bool in = x >= -1 && y >= -1 && x <= uw && y <= uh;
                    const uint8_t v = in ? out.map[static_cast<size_t>(y + 1) * out.mapW + x + 1] : 0;
                    ink = ink || v;
                    full = full && v == 255;
                }
            if (!ink) continue;
            std::vector<float>& to = full ? out.full : out.edge;
            to.push_back(static_cast<float>(bx));
            to.push_back(static_cast<float>(by));
        }
    return out;
}

/** A folga de um grupo chega para células de [cellPx] píxeis no ecrã? (píxel e meio de alcance, mais uma célula de interpolação) */
inline bool fits(int group, float cellPx) { return 1.5f + cellPx <= static_cast<float>(group) * cellPx; }

// ---------- toques ----------

/** Os quadradinhos da folha tocados por um traço: lado e pares (coluna, linha) a contar da origem da folha. */
struct Cover {
    float side = 0.f;
    std::vector<float> at;
};
constexpr float kPad = 0.5f;  // folga à volta de cada toque, em lados

/** [dabs]: [n] toques de [stride] números (x, y, diâmetro, ...); [reach]: meia diagonal, em diâmetros. Vazio se não compensa. */
inline Cover cover(const float* dabs, size_t n, size_t stride, float reach) {
    Cover out;
    if (!n) return out;
    float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f, big = 0.f;
    for (size_t i = 0; i < n; ++i) {
        const float* d = dabs + i * stride;
        if (!std::isfinite(d[0]) || !std::isfinite(d[1]) || !std::isfinite(d[2]) || d[2] <= 0.f) continue;
        x0 = std::min(x0, d[0]); x1 = std::max(x1, d[0]);
        y0 = std::min(y0, d[1]); y1 = std::max(y1, d[1]);
        big = std::max(big, d[2] * reach);
    }
    if (x1 < x0) return out;
    float side = std::max(12.f, big * 0.6f);
    side = std::max(side, std::max(x1 - x0, y1 - y0) / 200.f);  // um traço enorme não faz milhares de quadradinhos
    const float grow = big + side * kPad;
    const int cx = static_cast<int>(std::floor((x0 - grow) / side)), cy = static_cast<int>(std::floor((y0 - grow) / side));
    const int w = static_cast<int>(std::floor((x1 + grow) / side)) - cx + 1, h = static_cast<int>(std::floor((y1 + grow) / side)) - cy + 1;
    if (w * h < 12) return out;
    std::vector<uint8_t> on(static_cast<size_t>(w) * h, 0);
    int last[4] = {0, 0, -1, -1};
    for (size_t i = 0; i < n; ++i) {
        const float* d = dabs + i * stride;
        if (!std::isfinite(d[0]) || !std::isfinite(d[1]) || !std::isfinite(d[2]) || d[2] <= 0.f) continue;
        const float r = d[2] * reach + side * kPad;
        const int b[4] = {static_cast<int>(std::floor((d[0] - r) / side)) - cx, static_cast<int>(std::floor((d[1] - r) / side)) - cy,
                          static_cast<int>(std::floor((d[0] + r) / side)) - cx, static_cast<int>(std::floor((d[1] + r) / side)) - cy};
        if (std::equal(b, b + 4, last)) continue;
        std::copy(b, b + 4, last);
        for (int y = std::max(0, b[1]); y <= std::min(h - 1, b[3]); ++y)
            std::memset(&on[static_cast<size_t>(y) * w + std::max(0, b[0])], 1, static_cast<size_t>(std::max(0, std::min(w - 1, b[2]) - std::max(0, b[0]) + 1)));
    }
    const size_t count = static_cast<size_t>(std::count(on.begin(), on.end(), 1));
    if (count * 10 > on.size() * 9) return out;  // a caixa já está quase toda ocupada
    out.side = side;
    out.at.reserve(count * 2);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            if (on[static_cast<size_t>(y) * w + x]) { out.at.push_back(static_cast<float>(cx + x)); out.at.push_back(static_cast<float>(cy + y)); }
    return out;
}

/** A folga chega, com a folha a [scale]? (três píxeis: a beira do toque, o arredondamento da caixa e as amostras do píxel) */
inline bool fits(float side, float scale) { return side > 0.f && side * kPad * scale >= 3.f; }

// ---------- interface ----------

constexpr int kTile = 40;  // píxeis por lado

/** Os quadradinhos de uma imagem RGBA [w] x [h] que não são transparentes, em pares (coluna, linha). */
inline std::vector<float> painted(const uint8_t* rgba, int w, int h) {
    std::vector<float> out;
    std::vector<uint8_t> on(static_cast<size_t>(w / kTile + 1));
    for (int ty = 0; ty * kTile < h; ++ty) {
        std::fill(on.begin(), on.end(), 0);
        for (int y = ty * kTile; y < std::min(h, (ty + 1) * kTile); ++y) {
            const uint8_t* row = rgba + static_cast<size_t>(y) * w * 4;
            for (int tx = 0; tx * kTile < w; ++tx) {
                if (on[static_cast<size_t>(tx)]) continue;
                uint32_t any = 0, v;
                for (int x = tx * kTile, end = std::min(w, x + kTile); x < end; ++x) { std::memcpy(&v, row + static_cast<size_t>(x) * 4, 4); any |= v; }
                on[static_cast<size_t>(tx)] = any != 0;
            }
        }
        for (int tx = 0; tx * kTile < w; ++tx)
            if (on[static_cast<size_t>(tx)]) { out.push_back(static_cast<float>(tx)); out.push_back(static_cast<float>(ty)); }
    }
    return out;
}

}  // namespace studio::blocks
