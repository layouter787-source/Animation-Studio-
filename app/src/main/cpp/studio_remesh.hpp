// Refaz a malha de uma peça com quadrados todos do mesmo tamanho, para se poder esculpir em qualquer sítio dela. As peças metidas umas nas outras ficam
// uma só. Só contas. Como: vê-se, numa grelha fina, o que está dentro e o que está fora, e põe-se um ponto em cada cubo por onde passa a pele, no meio dos
// sítios exatos em que ela corta as arestas dele. Num cubo com duas peles põem-se dois pontos: a malha nunca se pega onde não deve.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

#include "studio_solid.hpp"

namespace studio::solid {

namespace detail {
/** Para cada maneira de os 8 cantos estarem dentro ou fora: a que pele pertence cada uma das 12 arestas (-1 = nenhuma), e quantas peles há. */
struct Skins {
    std::array<std::array<int8_t, 12>, 256> of{};
    std::array<int8_t, 256> many{};
    static constexpr int kEnds[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3}, {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
    Skins() {
        for (int c = 0; c < 256; ++c) {
            int who[8];
            for (int i = 0; i < 8; ++i) who[i] = i;
            const auto root = [&](int i) { while (who[i] != i) i = who[i]; return i; };
            for (int a = 0; a < 8; ++a) for (int b = a + 1; b < 8; ++b) {
                const int d = a ^ b, apart = (d & 1) + (d >> 1 & 1) + (d >> 2 & 1);
                const bool in = c >> a & 1, same = in == static_cast<bool>(c >> b & 1);
                if (same && (apart == 1 || (apart == 2 && !in))) who[root(a)] = root(b);  // o que está fora também se junta em diagonal; o que está dentro não
            }
            int seen[12], n = 0;
            for (int e = 0; e < 12; ++e) {
                of[static_cast<size_t>(c)][static_cast<size_t>(e)] = -1;
                int a = kEnds[e][0], b = kEnds[e][1];
                if ((c >> a & 1) == (c >> b & 1)) continue;
                if (!(c >> a & 1)) std::swap(a, b);
                const int k = root(a) * 8 + root(b);
                int s = 0;
                while (s < n && seen[s] != k) ++s;
                if (s == n) seen[n++] = k;
                of[static_cast<size_t>(c)][static_cast<size_t>(e)] = static_cast<int8_t>(s);
            }
            many[static_cast<size_t>(c)] = static_cast<int8_t>(n);
        }
    }
};
/** Onde a peça corta uma linha da grelha; [turn]: +1 a entrar, -1 a sair. */
struct Cross { float at; int16_t turn; int face; };
}  // namespace detail

/** O tamanho do quadrado que dá mais ou menos [faces] faces nesta peça. */
inline float cellFor(const Mesh& m, int faces) {
    double all = 0;
    for (const Face& f : m.faces) { float a; normal(m, f, &a); all += a; }
    return static_cast<float>(std::sqrt(all / std::max(1, faces)));
}
/**
 * A mesma forma, com quadrados de lado [cell]. Só para peças fechadas (o que não tem dentro não aparece): devolve vazia se não houver nada, ou se a
 * grelha ficasse maior do que [most] cubos. As cores das faces passam para as novas.
 */
inline Mesh remeshed(const Mesh& m, float cell, size_t most = 24000000) {
    Mesh out;
    if (m.at.empty() || cell <= 0) return out;
    Vec lo = m.at[0], hi = lo;
    for (const Vec& p : m.at) { lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)}; hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)}; }
    // a grelha fica um nada ao lado de tudo o que é redondo, para nunca passar mesmo por uma aresta
    const float from[3] = {lo.x - cell * 1.4137f, lo.y - cell * 1.3719f, lo.z - cell * 1.4391f};
    const double size[3] = {(hi.x - lo.x) / cell + 4.0, (hi.y - lo.y) / cell + 4.0, (hi.z - lo.z) / cell + 4.0};
    if (size[0] * size[1] * size[2] > static_cast<double>(most)) return out;
    const int n[3] = {static_cast<int>(size[0]), static_cast<int>(size[1]), static_cast<int>(size[2])};
    std::vector<std::array<Vec, 3>> tri;
    std::vector<int> paint;
    {
        std::vector<std::array<int, 3>> t;
        for (const Face& f : m.faces) {
            t.clear();
            triangles(m, f, &t);
            for (const auto& c : t) {
                std::array<Vec, 3> q;
                for (size_t i = 0; i < 3; ++i) { const Vec& p = m.p(c[i]); q[i] = {(p.x - from[0]) / cell, (p.y - from[1]) / cell, (p.z - from[2]) / cell}; }
                tri.push_back(q);
                paint.push_back(f.paint);
            }
        }
    }
    // as linhas da grelha em cada eixo, e onde a peça as corta
    std::array<std::vector<uint32_t>, 3> start;
    std::array<std::vector<detail::Cross>, 3> cuts;
    const auto part = [](const Vec& v, int a) { return a == 0 ? v.x : a == 1 ? v.y : v.z; };
    for (int a = 0; a < 3; ++a) {
        const int u = (a + 1) % 3, v = (a + 2) % 3;
        std::vector<std::pair<uint32_t, detail::Cross>> all;
        for (size_t t = 0; t < tri.size(); ++t) {
            const double x[3] = {part(tri[t][0], u), part(tri[t][1], u), part(tri[t][2], u)}, y[3] = {part(tri[t][0], v), part(tri[t][1], v), part(tri[t][2], v)};
            const double area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
            if (area == 0) continue;
            const int j0 = std::max(0, static_cast<int>(std::ceil(std::min({y[0], y[1], y[2]})))), j1 = std::min(n[v] - 1, static_cast<int>(std::floor(std::max({y[0], y[1], y[2]}))));
            for (int j = j0; j <= j1; ++j) {
                // entre que colunas passa esta linha
                double l = 1e30, r = -1e30;
                for (int e = 0; e < 3; ++e) {
                    const int f = (e + 1) % 3;
                    if ((y[e] <= j) == (y[f] <= j)) continue;
                    // sempre do mesmo canto para o outro: as duas faces de uma aresta fazem a mesma conta
                    const bool up = y[e] < y[f] || (y[e] == y[f] && x[e] < x[f]);
                    const double ax = up ? x[e] : x[f], ay = up ? y[e] : y[f], bx = up ? x[f] : x[e], by = up ? y[f] : y[e];
                    const double at = ax + (bx - ax) * (j - ay) / (by - ay);
                    l = std::min(l, at); r = std::max(r, at);
                }
                for (int i = std::max(0, static_cast<int>(std::ceil(l))); i < n[u] && i < r; ++i) {
                    const double p = ((i - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (j - y[0])) / area, q = ((x[1] - x[0]) * (j - y[0]) - (i - x[0]) * (y[1] - y[0])) / area;
                    const float at = static_cast<float>(part(tri[t][0], a) + p * (part(tri[t][1], a) - part(tri[t][0], a)) + q * (part(tri[t][2], a) - part(tri[t][0], a)));
                    all.push_back({static_cast<uint32_t>(j) * static_cast<uint32_t>(n[u]) + static_cast<uint32_t>(i), {at, static_cast<int16_t>(area > 0 ? -1 : 1), static_cast<int>(t)}});
                }
            }
        }
        std::vector<uint32_t>& s = start[static_cast<size_t>(a)];
        s.assign(static_cast<size_t>(n[u]) * static_cast<size_t>(n[v]) + 1, 0);
        for (const auto& c : all) ++s[c.first + 1];
        for (size_t i = 1; i < s.size(); ++i) s[i] += s[i - 1];
        cuts[static_cast<size_t>(a)].resize(all.size());
        std::vector<uint32_t> next(s.begin(), s.end() - 1);
        for (const auto& c : all) cuts[static_cast<size_t>(a)][next[c.first]++] = c.second;
        for (size_t i = 0; i + 1 < s.size(); ++i) if (s[i + 1] - s[i] > 1)
            std::sort(cuts[static_cast<size_t>(a)].begin() + s[i], cuts[static_cast<size_t>(a)].begin() + s[i + 1], [](const detail::Cross& p, const detail::Cross& q) { return p.at < q.at || (p.at == q.at && p.turn > q.turn); });
    }
    // dentro: contam-se as entradas e as saídas ao longo de X
    const size_t row = static_cast<size_t>(n[0]), slice = row * static_cast<size_t>(n[1]);
    std::vector<uint8_t> in(slice * static_cast<size_t>(n[2]), 0);
    for (int z = 0; z < n[2]; ++z) for (int y = 0; y < n[1]; ++y) {
        const size_t line = static_cast<size_t>(z) * static_cast<size_t>(n[1]) + static_cast<size_t>(y);
        const uint32_t b = start[0][line], e = start[0][line + 1];
        if (b == e) continue;
        int deep = 0, x = 0;
        uint8_t* to = &in[static_cast<size_t>(z) * slice + static_cast<size_t>(y) * row];
        for (uint32_t c = b; c < e; ++c) {
            const int stop = std::min(n[0] - 1, static_cast<int>(std::ceil(cuts[0][c].at)));
            for (; x < stop; ++x) to[x] = deep > 0;
            deep += cuts[0][c].turn;
        }
        // uma linha que não fecha é de uma peça aberta: para lá do último corte está-se fora
    }
    // onde a pele corta a aresta que sai de (x, y, z) pelo eixo [a]; e a cor de lá
    const auto cut = [&](int a, int x, int y, int z, bool rising, int* color) {
        const int g[3] = {x, y, z}, u = (a + 1) % 3, v = (a + 2) % 3;
        const size_t line = static_cast<size_t>(g[v]) * static_cast<size_t>(n[u]) + static_cast<size_t>(g[u]);
        const auto& list = cuts[static_cast<size_t>(a)];
        float at = 0.5f;
        for (uint32_t c = start[static_cast<size_t>(a)][line]; c < start[static_cast<size_t>(a)][line + 1]; ++c) {
            const float k = list[c].at - static_cast<float>(g[a]);
            if (k < 0) continue;
            if (k > 1) break;
            if ((list[c].turn > 0) != rising) continue;
            at = k; *color = paint[static_cast<size_t>(list[c].face)];
            if (rising) break;  // a entrar é a primeira; a sair, a última
        }
        return at;
    };
    static const detail::Skins skins;
    static constexpr int kAxis[12] = {0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2};
    const auto inside = [&](int x, int y, int z) { return in[static_cast<size_t>(z) * slice + static_cast<size_t>(y) * row + static_cast<size_t>(x)] != 0; };
    std::vector<int> was(slice, -1), now(slice, -1);      // o primeiro ponto de cada cubo, no andar de baixo e neste
    std::vector<uint8_t> wasOf(slice, 0), nowOf(slice, 0);
    std::vector<int> tone;                                // a cor de cada ponto
    const auto vertex = [&](const std::vector<int>& first, const std::vector<uint8_t>& kind, int x, int y, int e) {
        const size_t i = static_cast<size_t>(y) * row + static_cast<size_t>(x);
        return first[i] + skins.of[kind[i]][static_cast<size_t>(e)];
    };
    const auto quad = [&](std::array<int, 4> v, bool turn) {
        if (!turn) std::swap(v[1], v[3]);
        // a cor em que mais cantos estão de acordo
        int best = tone[static_cast<size_t>(v[0])], score = 0;
        for (const int i : v) { int k = 0; for (const int j : v) k += tone[static_cast<size_t>(i)] == tone[static_cast<size_t>(j)]; if (k > score) { score = k; best = tone[static_cast<size_t>(i)]; } }
        out.faces.push_back({{v[0], v[1], v[2], v[3]}, best});
    };
    for (int z = 0; z + 1 < n[2]; ++z) {
        std::swap(was, now); std::swap(wasOf, nowOf);
        std::fill(now.begin(), now.end(), -1);
        for (int y = 0; y + 1 < n[1]; ++y) {
            const uint8_t* const r[4] = {&in[static_cast<size_t>(z) * slice + static_cast<size_t>(y) * row], &in[static_cast<size_t>(z) * slice + static_cast<size_t>(y + 1) * row],
                                         &in[static_cast<size_t>(z + 1) * slice + static_cast<size_t>(y) * row], &in[static_cast<size_t>(z + 1) * slice + static_cast<size_t>(y + 1) * row]};
            for (int x = 0; x + 1 < n[0]; ++x) {
                const int c = r[0][x] | r[0][x + 1] << 1 | r[1][x] << 2 | r[1][x + 1] << 3 | r[2][x] << 4 | r[2][x + 1] << 5 | r[3][x] << 6 | r[3][x + 1] << 7;
                if (c == 0 || c == 255) continue;
                const size_t i = static_cast<size_t>(y) * row + static_cast<size_t>(x);
                now[i] = static_cast<int>(out.at.size()); nowOf[i] = static_cast<uint8_t>(c);
                std::array<Vec, 4> sum{};
                std::array<int, 4> many{}, color{};
                for (int e = 0; e < 12; ++e) {
                    const int s = skins.of[static_cast<size_t>(c)][static_cast<size_t>(e)];
                    if (s < 0) continue;
                    const int k = detail::Skins::kEnds[e][0], px = x + (k & 1), py = y + (k >> 1 & 1), pz = z + (k >> 2);
                    int own = 0;
                    const float at = cut(kAxis[e], px, py, pz, !(c >> k & 1), &own);
                    Vec p{static_cast<float>(px), static_cast<float>(py), static_cast<float>(pz)};
                    (kAxis[e] == 0 ? p.x : kAxis[e] == 1 ? p.y : p.z) += at;
                    sum[static_cast<size_t>(s)] = sum[static_cast<size_t>(s)] + p;
                    if (!many[static_cast<size_t>(s)]++) color[static_cast<size_t>(s)] = own;
                }
                for (int s = 0; s < skins.many[static_cast<size_t>(c)]; ++s) {
                    const Vec p = sum[static_cast<size_t>(s)] * (1.f / static_cast<float>(many[static_cast<size_t>(s)]));
                    out.at.push_back({from[0] + p.x * cell, from[1] + p.y * cell, from[2] + p.z * cell});
                    tone.push_back(color[static_cast<size_t>(s)]);
                }
            }
        }
        // cada aresta cortada é um quadrado entre os quatro cubos à volta dela
        for (int y = 0; y + 1 < n[1]; ++y) for (int x = 0; x + 1 < n[0]; ++x) {
            const size_t i = static_cast<size_t>(y) * row + static_cast<size_t>(x);
            if (now[i] < 0) continue;
            const bool a = inside(x, y, z);
            if (z > 0 && y > 0 && a != inside(x + 1, y, z)) quad({vertex(was, wasOf, x, y - 1, 3), vertex(was, wasOf, x, y, 2), vertex(now, nowOf, x, y, 0), vertex(now, nowOf, x, y - 1, 1)}, a);
            if (z > 0 && x > 0 && a != inside(x, y + 1, z)) quad({vertex(was, wasOf, x - 1, y, 7), vertex(was, wasOf, x, y, 6), vertex(now, nowOf, x, y, 4), vertex(now, nowOf, x - 1, y, 5)}, !a);
            if (y > 0 && x > 0 && a != inside(x, y, z + 1)) quad({vertex(now, nowOf, x - 1, y - 1, 11), vertex(now, nowOf, x, y - 1, 10), vertex(now, nowOf, x, y, 8), vertex(now, nowOf, x - 1, y, 9)}, a);
        }
    }
    return out;
}

}  // namespace studio::solid
