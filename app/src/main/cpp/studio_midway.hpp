// Pôr na camada os desenhos do meio (studio_tween.hpp): os lugares deles no tempo, e os baldes pintados outra vez em cada um.
//
// Um balde não se torce: em cada desenho novo pinta-se de novo, no ponto para onde foi o meio dele, e fica certo até às linhas. Se aí a
// tinta fosse sair (a linha não fecha), não se pinta.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

#include "studio_cut.hpp"
#include "studio_dedit.hpp"
#include "studio_dfill.hpp"
#include "studio_tween.hpp"

namespace studio::tween {

/** De que desenho para que desenho: os frames [from, to) da camada mostram o primeiro, e em [to] começa o segundo. */
struct Gap {
    int64_t a = -1, b = -1;
    int from = 0, to = 0;
};
/** O que há a partir do frame [at] da camada. false = não há um desenho aqui, ou não há outro a seguir. */
inline bool gapAt(const pdoc::Layer& l, int at, Gap* g) {
    const int n = static_cast<int>(l.frames.size());
    if (at < 0 || at >= n || l.frames[static_cast<size_t>(at)] < 0) return false;
    g->a = l.frames[static_cast<size_t>(at)];
    g->from = at;
    while (g->from > 0 && l.frames[static_cast<size_t>(g->from - 1)] == g->a) --g->from;
    for (g->to = at + 1; g->to < n; ++g->to) if (const int64_t id = l.frames[static_cast<size_t>(g->to)]; id >= 0 && id != g->a) { g->b = id; return true; }
    return false;
}

/** Um balde: a cor, o ponto mais dentro dele, e quanto pinta (em píxeis da folha). */
struct Paint { uint32_t color = 0; C at; double area = 0; };

inline std::vector<Paint> paintsOf(pstore::Project& P, int64_t drawing, int W, int H) {
    std::vector<Paint> out;
    const auto d = P.doc.drawings.find(drawing);
    if (d == P.doc.drawings.end()) return out;
    const int step = std::max(1, std::max(W, H) / 480), w = (W + step - 1) / step, h = (H + step - 1) / step;
    std::vector<int> deep(static_cast<size_t>(w) * static_cast<size_t>(h));
    for (size_t i = 0; i < d->second.strokes.size(); ++i) {
        const pdoc::Stroke& s = d->second.strokes[i];
        dpaint::Item it;
        if (s.fillBlob < 0 || s.erase || !dpaint::itemAt(P, drawing, i, true, &it)) continue;
        const raster::Mask m = render::fillMaskCover(it.el, W, H);
        if (m.empty()) continue;
        // a que distância da borda está cada ponto, por alto: ida e volta
        double area = 0;
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
            int& v = deep[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)];
            v = 0;
            float px = static_cast<float>(x * step), py = static_cast<float>(y * step);
            if (!s.place.identity()) s.place.invert(px, py, &px, &py);
            const int mx = static_cast<int>(std::lround(px)) - m.x0, my = static_cast<int>(std::lround(py)) - m.y0;
            if (mx < 0 || my < 0 || mx >= m.w || my >= m.h || m.cov[static_cast<size_t>(my) * static_cast<size_t>(m.w) + static_cast<size_t>(mx)] < 128) continue;
            bool in = true;
            for (const auto& c : s.cuts) in = in && cut::inside(c->area, px, py) == c->keep;
            if (!in) continue;
            ++area;
            v = x && y ? 3 + std::min({deep[static_cast<size_t>(y - 1) * static_cast<size_t>(w) + static_cast<size_t>(x)], deep[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x - 1)], deep[static_cast<size_t>(y - 1) * static_cast<size_t>(w) + static_cast<size_t>(x - 1)] + 1}) : 3;
        }
        int most = 0;
        size_t best = 0;
        for (int y = h - 1; y >= 0; --y) for (int x = w - 1; x >= 0; --x) {
            const size_t k = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
            if (!deep[k]) continue;
            const int right = x + 1 < w ? deep[k + 1] : 0, down = y + 1 < h ? deep[k + static_cast<size_t>(w)] : 0, both = x + 1 < w && y + 1 < h ? deep[k + static_cast<size_t>(w) + 1] : 0;
            deep[k] = std::min(deep[k], 3 + std::min({right, down, both + 1}));
            if (deep[k] > most) { most = deep[k]; best = k; }
        }
        if (most) out.push_back({s.color, C(static_cast<double>(best % static_cast<size_t>(w)) * step, static_cast<double>(best / static_cast<size_t>(w)) * step), area * step * step});
    }
    return out;
}

/** Para onde vai um ponto que não é de linha nenhuma: com as linhas à volta dele, as de mais perto a puxar mais. */
class Carry {
public:
    explicit Carry(const Plan& p) : plan_(p) {}
    /** O ponto [z], do primeiro desenho (ou do segundo, com [second]), quando se vai em [u]. */
    C operator()(C z, bool second, double u) const {
        C sum;
        double weight = 0;
        for (const Pair& p : plan_.pairs) for (int i = 0; i <= kSteps; i += 3) {
            const double v = static_cast<double>(i) / kSteps;
            const C a = p.a.point(v), b = p.b.point(p.way(p.to[static_cast<size_t>(i)]));
            const C grow = plan_.all.part(u).turn * Turn{p.turn.turn / plan_.all.turn, {}}.part(u).turn, center = plan_.all.part(u)(p.a.center) + u * (p.turn(p.a.center) - plan_.all(p.a.center));
            const C off = a - p.a.center, now = center + grow * (off + u * ((b - p.turn(p.a.center)) / p.turn.turn - off));
            const double near = std::norm(z - (second ? b : a)) + 4., w = (p.a.length + 1.) / (near * near);
            sum += (now - (second ? b : a)) * w;
            weight += w;
        }
        if (weight <= 0) return second ? plan_.all.part(u)((z - plan_.all.move) / plan_.all.turn) : plan_.all.part(u)(z);
        return z + sum / weight;
    }

private:
    const Plan& plan_;
};

/** Um balde que há nos dois desenhos, ou só num deles. */
struct Bath { int a = -1, b = -1; };
inline std::vector<Bath> match(const std::vector<Paint>& a, const std::vector<Paint>& b, const Carry& carry, double size) {
    std::vector<Bath> out;
    std::vector<char> used(b.size());
    for (size_t i = 0; i < a.size(); ++i) {
        const C there = carry(a[i].at, false, 1.);
        int best = -1;
        double least = 0.3;
        for (size_t j = 0; j < b.size(); ++j) if (!used[j] && a[i].color == b[j].color) {
            const double c = std::abs(there - b[j].at) / size + 0.08 * std::fabs(std::log(a[i].area / b[j].area));
            if (c < least) { least = c; best = static_cast<int>(j); }
        }
        if (best >= 0) used[static_cast<size_t>(best)] = 1;
        out.push_back({static_cast<int>(i), best});
    }
    for (size_t j = 0; j < b.size(); ++j) if (!used[j]) out.push_back({-1, static_cast<int>(j)});
    return out;
}

/** Onde e quanto se pinta, a [u] do caminho. */
struct Dip { uint32_t color; int x, y; double area; };
inline std::vector<Dip> dips(const std::vector<Paint>& a, const std::vector<Paint>& b, const std::vector<Bath>& all, const Carry& carry, double u) {
    std::vector<Dip> out;
    for (const Bath& k : all) {
        if ((k.a < 0 && u < 0.5) || (k.b < 0 && u >= 0.5)) continue;
        const Paint* const p = k.a >= 0 ? &a[static_cast<size_t>(k.a)] : nullptr;
        const Paint* const q = k.b >= 0 ? &b[static_cast<size_t>(k.b)] : nullptr;
        const C z = p && q ? (1. - u) * carry(p->at, false, u) + u * carry(q->at, true, u) : p ? carry(p->at, false, u) : carry(q->at, true, u);
        out.push_back({p ? p->color : q->color, static_cast<int>(std::lround(z.real())), static_cast<int>(std::lround(z.imag())), std::max(p ? p->area : 0., q ? q->area : 0.)});
    }
    return out;
}

/** Pinta os [dips] num desenho acabado de fazer. As linhas leem-se uma só vez. Devolve quantos não couberam. */
inline int bathe(dedit::Editor& ed, pstore::Project& P, int64_t drawing, int W, int H, const std::vector<Dip>& dips) {
    if (dips.empty()) return 0;
    int missed = 0;
    const dfill::Sheet sheet = dfill::read(P, drawing, W, H);
    for (const Dip& d : dips) {
        FillDetail detail;
        std::vector<int32_t> data;
        if (d.x >= 0 && d.y >= 0 && d.x < W && d.y < H) data = dfill::regionSmooth(sheet, d.x, d.y, {}, &detail);
        double area = 0;
        for (size_t i = 6; i < data.size(); i += 2) area += data[i];
        if (data.size() > 4) { float unit; std::memcpy(&unit, &data[4], 4); area *= static_cast<double>(unit) * unit; }
        if (data.empty() || detail.onInk || area > d.area * 2.2 + 400.) { ++missed; continue; }
        dfill::addFill(ed, P, drawing, data, d.color);
    }
    return missed;
}

}  // namespace studio::tween
