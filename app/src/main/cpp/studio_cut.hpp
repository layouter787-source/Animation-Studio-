// O corte do laço (pdoc::Cut): um traço, uma tinta do balde ou uma imagem que só se vê dentro, ou só fora, de uma zona riscada. O
// original fica inteiro; o corte calcula-se sempre da forma e nunca de uma imagem, por isso é nítido em qualquer zoom, e as duas metades
// do mesmo corte são exatamente o contrário uma da outra.
//
// Dentro de um risco: regra do "não zero" (voltar a passar por cima do princípio, ao fechá-lo, não abre buracos).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

#include "studio_pdoc.hpp"
#include "studio_raster.hpp"

namespace studio::cut {

using Cuts = std::vector<std::shared_ptr<const pdoc::Cut>>;

/** (x, y) dentro do risco [xy] (n pontos)? */
inline bool inside(const float* xy, size_t n, float x, float y) {
    int turns = 0;
    for (size_t i = 0, j = n - 1; i < n; j = i++) {
        const float ax = xy[2 * j], ay = xy[2 * j + 1], bx = xy[2 * i], by = xy[2 * i + 1];
        if ((ay > y) == (by > y)) continue;
        if (x < (bx - ax) * (y - ay) / (by - ay) + ax) turns += by > ay ? 1 : -1;
    }
    return turns != 0;
}
inline bool inside(const pdoc::Region& r, float x, float y) {
    bool in = r.all;
    for (const pdoc::Loop& l : r.loops) if (inside(l.xy.data(), l.xy.size() / 2, x, y)) in = !l.off;
    return in;
}
/** O ponto (x, y), no sistema do traço, vê-se? */
inline bool shows(const Cuts& cuts, float x, float y) {
    return std::all_of(cuts.begin(), cuts.end(), [&](const auto& c) { return inside(c->area, x, y) == c->keep; });
}

/** A zona [r] da folha, no sistema do que está em [place]. */
inline pdoc::Region localOf(const pdoc::Region& r, const Xform& place) {
    pdoc::Region out = r;
    if (!place.identity())
        for (pdoc::Loop& l : out.loops)
            for (size_t i = 0; i + 1 < l.xy.size(); i += 2) place.invert(l.xy[i], l.xy[i + 1], &l.xy[i], &l.xy[i + 1]);
    return out;
}

// ---------- pintar na CPU ----------

/** Um recorte pronto a aplicar num ecrã de um certo tamanho. */
struct Trim {
    bool keep = true, all = false;
    std::vector<std::pair<bool, raster::Shape>> loops;  // tira?, arestas
};
inline Trim trim(const pdoc::Region& r, bool keep, const Xform& view, int W, int H) {
    Trim t;
    t.keep = keep;
    t.all = r.all;
    for (const pdoc::Loop& l : r.loops) {
        std::vector<float> polys = {static_cast<float>(l.xy.size() / 2)};
        polys.resize(1 + l.xy.size());
        for (size_t i = 0; i + 1 < l.xy.size(); i += 2) view.apply(l.xy[i], l.xy[i + 1], &polys[1 + i], &polys[2 + i]);
        t.loops.push_back({l.off, raster::shape(polys.data(), polys.size(), W, H)});
    }
    return t;
}
inline std::vector<Trim> trims(const Cuts& cuts, const Xform& view, int W, int H) {
    std::vector<Trim> out;
    for (const auto& c : cuts) out.push_back(trim(c->area, c->keep, view, W, H));
    return out;
}
/** Quanto se vê (0..255) de cada píxel do retângulo. */
inline std::vector<uint8_t> shown(const Trim& t, int x0, int y0, int w, int h) {
    std::vector<uint8_t> a(static_cast<size_t>(w) * h, t.all ? 255 : 0);
    for (const auto& l : t.loops) {
        const raster::Mask m = raster::cover(l.second, y0, y0 + h);
        if (m.empty()) continue;
        const int xa = std::max(x0, m.x0), xb = std::min(x0 + w, m.x0 + m.w);
        for (int y = std::max(y0, m.y0); y < std::min(y0 + h, m.y0 + m.h); ++y)
            for (int x = xa; x < xb; ++x) {
                const uint8_t c = m.cov[static_cast<size_t>(y - m.y0) * m.w + (x - m.x0)];
                uint8_t& v = a[static_cast<size_t>(y - y0) * w + (x - x0)];
                v = l.first ? std::min<uint8_t>(v, static_cast<uint8_t>(255 - c)) : std::max(v, c);
            }
    }
    if (!t.keep) for (uint8_t& v : a) v = static_cast<uint8_t>(255 - v);
    return a;
}
inline void apply(const std::vector<Trim>& trims, int x0, int y0, int w, int h, uint8_t* cov) {
    if (w <= 0 || h <= 0) return;
    for (const Trim& t : trims) {
        const std::vector<uint8_t> a = shown(t, x0, y0, w, h);
        for (size_t i = 0; i < a.size(); ++i) cov[i] = static_cast<uint8_t>((cov[i] * a[i] + 127) / 255);
    }
}
/** O mesmo no alfa de uma imagem RGBA (não premultiplicada). */
inline void applyAlpha(const std::vector<Trim>& trims, int x0, int y0, int w, int h, uint8_t* rgba) {
    if (w <= 0 || h <= 0) return;
    for (const Trim& t : trims) {
        const std::vector<uint8_t> a = shown(t, x0, y0, w, h);
        for (size_t i = 0; i < a.size(); ++i) rgba[4 * i + 3] = static_cast<uint8_t>((rgba[4 * i + 3] * a[i] + 127) / 255);
    }
}

// ---------- o que se vê, para as outras ferramentas ----------

/** Os pedaços visíveis de um traço de tinta, cada um com os seus pontos (no sistema do traço). Sem recortes é o próprio. */
inline std::vector<std::vector<pdoc::Pt>> pieces(const pdoc::Stroke& s) {
    if (s.cuts.empty()) return {s.pts};
    std::vector<std::vector<pdoc::Pt>> out;
    bool on = false;
    auto put = [&](const pdoc::Pt& p) {
        const bool see = shows(s.cuts, p.x, p.y);
        if (see && !on) out.emplace_back();
        if (see) out.back().push_back(p);
        on = see;
    };
    for (size_t i = 0; i < s.pts.size(); ++i) {
        if (i) {
            const pdoc::Pt &a = s.pts[i - 1], &b = s.pts[i];
            const int n = std::max(1, std::min(4000, static_cast<int>(std::ceil(std::hypot(b.x - a.x, b.y - a.y) * 2.f))));
            for (int k = 1; k < n; ++k) {
                const float t = static_cast<float>(k) / static_cast<float>(n);
                put({a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.p + (b.p - a.p) * t, a.t + (b.t - a.t) * t});
            }
        }
        put(s.pts[i]);
    }
    return out;
}
/** Apaga da grelha de uma tinta do balde (origem x, y em células de [unit]) as células que não se veem. */
inline void trimCells(const Cuts& cuts, int x, int y, int w, int h, float unit, std::vector<uint8_t>* mask) {
    if (cuts.empty()) return;
    for (int r = 0; r < h; ++r)
        for (int c = 0; c < w; ++c) {
            uint8_t& m = (*mask)[static_cast<size_t>(r) * w + c];
            if (m && !shows(cuts, (x + c + 0.5f) * unit, (y + r + 0.5f) * unit)) m = 0;
        }
}

/**
 * O risco do dedo como curva: passa por todos os pontos, com os cantos onde ele os fez. É esta a linha que se mostra e por onde se
 * corta, para de perto não se verem os bicos entre um ponto e o seguinte. [tolerance]: quanto se pode afastar.
 */
inline std::vector<float> smooth(const std::vector<float>& xy, float tolerance) {
    const size_t n = xy.size() / 2;
    if (n < 4) return xy;
    std::vector<float> dx(n - 1), dy(n - 1), len(n - 1), out;
    for (size_t i = 0; i + 1 < n; ++i) {
        dx[i] = xy[2 * i + 2] - xy[2 * i]; dy[i] = xy[2 * i + 3] - xy[2 * i + 1];
        len[i] = std::max(1e-6f, std::hypot(dx[i], dy[i]));
        dx[i] /= len[i]; dy[i] /= len[i];
    }
    const auto corner = [&](size_t i) { return i == 0 || i + 1 == n || dx[i - 1] * dx[i] + dy[i - 1] * dy[i] < 0.6f; };
    for (size_t i = 0; i + 1 < n; ++i) {
        const auto way = [&](size_t at, float* x, float* y) {  // para onde vai a curva no ponto [at], vista deste troço
            *x = dx[i]; *y = dy[i];
            if (corner(at)) return;
            const float a = len[at], b = len[at - 1];  // o troço mais curto manda mais
            *x = dx[at - 1] * a + dx[at] * b; *y = dy[at - 1] * a + dy[at] * b;
            const float l = std::max(1e-6f, std::hypot(*x, *y));
            *x /= l; *y /= l;
        };
        float ax, ay, bx, by;
        way(i, &ax, &ay);
        way(i + 1, &bx, &by);
        // a altura da curva sobre a corda anda por len/8 vezes a diferença das direções; com k troços cai para 1/k²
        const float bow = len[i] * std::hypot(bx - ax, by - ay) * 0.125f + len[i] * std::hypot(ax - dx[i], ay - dy[i]) * 0.125f;
        const int k = std::max(1, std::min(32, static_cast<int>(std::ceil(std::sqrt(bow / std::max(1e-4f, tolerance))))));
        for (int q = 0; q < k; ++q) {
            const float t = static_cast<float>(q) / static_cast<float>(k), t2 = t * t, t3 = t2 * t;
            const float h0 = 2 * t3 - 3 * t2 + 1, h1 = (t3 - 2 * t2 + t) * len[i], h2 = 3 * t2 - 2 * t3, h3 = (t3 - t2) * len[i];
            out.push_back(h0 * xy[2 * i] + h1 * ax + h2 * xy[2 * i + 2] + h3 * bx);
            out.push_back(h0 * xy[2 * i + 1] + h1 * ay + h2 * xy[2 * i + 3] + h3 * by);
        }
    }
    out.push_back(xy[2 * n - 2]);
    out.push_back(xy[2 * n - 1]);
    return out;
}

}  // namespace studio::cut
