// Laço sobre o documento: escolhe o que está dentro de um laço (ou debaixo do dedo) e move, roda, aumenta, espelha, copia ou apaga.
//
// Qualidade: nada do que se mexe é recalculado nem recopiado. Cada traço, tinta do balde ou imagem guarda o original intacto e só o
// seu lugar muda (pdoc::Stroke::place), por isso mexer uma vez ou mil dá a mesma nitidez.
//
// O que se escolhe: traços com pelo menos metade do comprimento dentro do laço, e tinta do balde e imagens com metade da área. As
// linhas de fecho de falhas ficam onde estão.
//
// Borrachas: não se escolhem, mas o que apagaram continua apagado depois de mexer. Da primeira vez que se mexe em algo que tem
// borrachas por cima, [lift] põe-no logo acima da última delas, com uma cópia das que lhe tocam, num conjunto à parte
// (pdoc::Stroke::set): as cópias vão atrás do desenho e só apagam nele, e as antigas já não o cortam no sítio novo.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "studio_dedit.hpp"
#include "studio_derase.hpp"
#include "studio_dfill.hpp"

namespace studio::dlasso {

/** Regra par-ímpar: (x, y) dentro do polígono [poly] (n pares x,y)? */
inline bool inside(const float* poly, size_t n, float x, float y) {
    bool in = false;
    for (size_t i = 0, j = n - 1; i < n; j = i++) {
        const float xi = poly[2 * i], yi = poly[2 * i + 1], xj = poly[2 * j], yj = poly[2 * j + 1];
        if ((yi > y) != (yj > y) && x < (xj - xi) * (y - yi) / (yj - yi) + xi) in = !in;
    }
    return in;
}

inline bool isEraser(const pdoc::Stroke& s) { return s.erase && s.mode != dpaint::kGapCloser; }
/** O que se vê e se pode escolher. */
inline bool pickable(const pdoc::Stroke& s) { return !s.erase && s.mode != dpaint::kGapCloser && (s.fillBlob >= 0 || s.imageBlob >= 0 || !s.pts.empty()); }

struct Box {
    float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
    bool empty() const { return x1 < x0 || y1 < y0; }
    void add(float x, float y) { x0 = std::min(x0, x); y0 = std::min(y0, y); x1 = std::max(x1, x); y1 = std::max(y1, y); }
    void grow(float r) { x0 -= r; y0 -= r; x1 += r; y1 += r; }
    bool touches(const Box& o) const { return !empty() && !o.empty() && x0 <= o.x1 && o.x0 <= x1 && y0 <= o.y1 && o.y0 <= y1; }
};

namespace detail {

/** O contorno de uma tinta do balde ou de uma imagem no seu sistema (antes de [place]): origem e dois lados. */
struct Frame { float ox, oy, ux, uy, vx, vy; };
inline bool frameOf(const pstore::StrokeOut& so, Frame* f) {
    if (so.hasFill) {
        const float u = so.fill.unit > 0.f ? so.fill.unit : 1.f;
        *f = {so.fill.x * u, so.fill.y * u, so.fill.w * u, 0.f, 0.f, so.fill.h * u};
        return true;
    }
    if (!so.hasImage) return false;
    const float w = static_cast<float>(so.image.w), h = static_cast<float>(so.image.h);
    *f = {so.image.m[4], so.image.m[5], so.image.m[0] * w, so.image.m[1] * w, so.image.m[2] * h, so.image.m[3] * h};
    return true;
}

/** Caixa na folha, já no lugar onde está e com a espessura. */
inline Box boxOf(pstore::Project& P, int64_t drawing, size_t i, float widths = 0.5f) {
    Box b;
    const pdoc::Stroke& s = P.doc.drawings[drawing].strokes[i];
    if (s.fillBlob < 0 && s.imageBlob < 0) {
        for (const pdoc::Pt& p : s.pts) { float x, y; s.place.apply(p.x, p.y, &x, &y); b.add(x, y); }
        if (!b.empty()) b.grow(pdoc::widthOf(s) * widths);
        return b;
    }
    pstore::StrokeOut so;
    Frame f;
    if (!P.strokeAt(drawing, i, &so) || !frameOf(so, &f)) return b;
    for (int k = 0; k < 4; ++k) {
        const float u = (k & 1) ? 1.f : 0.f, v = (k & 2) ? 1.f : 0.f;
        float x, y;
        s.place.apply(f.ox + f.ux * u + f.vx * v, f.oy + f.uy * u + f.vy * v, &x, &y);
        b.add(x, y);
    }
    return b;
}

/** Parte (0..1) da tinta do balde ou da imagem que cai dentro do laço, por amostras. */
inline float areaInside(const pstore::StrokeOut& so, const float* poly, size_t n) {
    Frame f;
    if (!frameOf(so, &f)) return 0.f;
    const std::vector<uint8_t> mask = so.hasFill ? derase::maskOf(so.fill) : std::vector<uint8_t>();
    const int w = so.hasFill ? so.fill.w : 16, h = so.hasFill ? so.fill.h : 16;
    if (w < 1 || h < 1) return 0.f;
    const int step = std::max(1, static_cast<int>(std::sqrt(static_cast<float>(w) * h / 1600.f)));
    for (const int by : {step, 1}) {  // um risco fino de tinta pode escapar às amostras largas: conta-se célula a célula
        size_t all = 0, in = 0;
        for (int r = by / 2; r < h; r += by)
            for (int c = by / 2; c < w; c += by) {
                if (!mask.empty() && !mask[static_cast<size_t>(r) * w + c]) continue;
                const float u = (c + 0.5f) / w, v = (r + 0.5f) / h;
                float x, y;
                so.s.place.apply(f.ox + f.ux * u + f.vx * v, f.oy + f.uy * u + f.vy * v, &x, &y);
                ++all;
                in += inside(poly, n, x, y);
            }
        if (all) return static_cast<float>(in) / static_cast<float>(all);
    }
    return 0.f;
}

/** Parte (0..1) do comprimento de um traço que cai dentro do laço. */
inline float lengthInside(const pdoc::Stroke& s, const float* poly, size_t n) {
    const std::vector<pdoc::Pt> p = pdoc::pointsOf(s);
    float all = 0.f, in = 0.f;
    for (size_t i = 1; i < p.size(); ++i) {
        const float len = std::hypot(p[i].x - p[i - 1].x, p[i].y - p[i - 1].y);
        all += len;
        if (inside(poly, n, (p[i].x + p[i - 1].x) * 0.5f, (p[i].y + p[i - 1].y) * 0.5f)) in += len;
    }
    return all > 0.f ? in / all : inside(poly, n, p[0].x, p[0].y) ? 1.f : 0.f;
}

/** O caminho de um traço na folha com menos pontos: nenhum fica a mais de [step] do que se guardou. */
inline std::vector<float> coarse(const pdoc::Stroke& s, float step) {
    std::vector<float> o;
    for (size_t i = 0; i < s.pts.size(); ++i) {
        float x, y;
        s.place.apply(s.pts[i].x, s.pts[i].y, &x, &y);
        if (i == 0 || i + 1 == s.pts.size() || std::hypot(x - o[o.size() - 2], y - o[o.size() - 1]) >= step) { o.push_back(x); o.push_back(y); }
    }
    return o;
}

/** Até onde pode chegar a tinta de um traço, em espessuras: há pincéis que espalham. Por excesso; nunca faz mal. */
inline float reach(const pdoc::Stroke& s) { return s.brush.empty() ? 0.6f : 2.5f; }

/** A borracha [e] pode ter apagado alguma coisa de [i]? Na dúvida, sim. */
inline bool cuts(pstore::Project& P, int64_t drawing, size_t e, size_t i) {
    const auto& v = P.doc.drawings[drawing].strokes;
    if (!boxOf(P, drawing, e, reach(v[e])).touches(boxOf(P, drawing, i, reach(v[i])))) return false;
    if (v[i].fillBlob >= 0 || v[i].imageBlob >= 0 || v[e].fillBlob >= 0) return true;
    const float near = pdoc::widthOf(v[e]) * reach(v[e]) + pdoc::widthOf(v[i]) * reach(v[i]), step = std::max(0.5f, near * 0.5f);
    const std::vector<float> a = coarse(v[e], step), b = coarse(v[i], step);
    for (size_t p = 0; p < a.size(); p += 2) {
        const size_t p2 = p + 3 < a.size() ? p + 2 : p;
        for (size_t q = 0; q < b.size(); q += 2) {
            const size_t q2 = q + 3 < b.size() ? q + 2 : q;
            if (derase::distSegSeg(a[p], a[p + 1], a[p2], a[p2 + 1], b[q], b[q + 1], b[q2], b[q2 + 1]) <= near + 2.f * step) return true;
        }
    }
    return false;
}

inline uint32_t nextSet(const pdoc::Drawing& d) {
    uint32_t top = 0;
    for (const pdoc::Stroke& s : d.strokes) top = std::max(top, s.set);
    return top + 1;
}

}  // namespace detail

/** O que o laço apanha (índices por ordem). */
inline std::vector<size_t> select(pstore::Project& P, int64_t drawing, const float* poly, size_t n, float minInside = 0.5f) {
    std::vector<size_t> out;
    const auto d = P.doc.drawings.find(drawing);
    if (d == P.doc.drawings.end() || !poly || n < 3) return out;
    Box loop;
    for (size_t i = 0; i < n; ++i) loop.add(poly[2 * i], poly[2 * i + 1]);
    for (size_t i = 0; i < d->second.strokes.size(); ++i) {
        const pdoc::Stroke& s = d->second.strokes[i];
        if (!pickable(s) || !detail::boxOf(P, drawing, i, 0.f).touches(loop)) continue;
        float in = 0.f;
        if (s.fillBlob < 0 && s.imageBlob < 0) in = detail::lengthInside(s, poly, n);
        else {
            pstore::StrokeOut so;
            if (P.strokeAt(drawing, i, &so)) in = detail::areaInside(so, poly, n);
        }
        if (in > 0.f && in >= minInside) out.push_back(i);
    }
    return out;
}

/** O que está debaixo do dedo: a tinta de cima primeiro, depois imagens e tinta do balde. Vazio se não há nada a menos de [radius]. */
inline std::vector<size_t> selectAt(pstore::Project& P, int64_t drawing, float x, float y, float radius) {
    const auto d = P.doc.drawings.find(drawing);
    if (d == P.doc.drawings.end()) return {};
    const auto& v = d->second.strokes;
    for (size_t i = v.size(); i-- > 0;) {
        const pdoc::Stroke& s = v[i];
        if (!pickable(s) || s.fillBlob >= 0) continue;
        float px, py;
        s.place.invert(x, y, &px, &py);
        if (s.imageBlob < 0) {
            const float at[2] = {px, py};
            if (derase::touchesInk(s, at, 1, radius / s.place.scale)) return {i};
            continue;
        }
        pstore::StrokeOut so;
        detail::Frame f;
        if (!P.strokeAt(drawing, i, &so) || !detail::frameOf(so, &f)) continue;
        const float det = f.ux * f.vy - f.uy * f.vx, dx = px - f.ox, dy = py - f.oy;
        if (det == 0.f) continue;
        const float a = (dx * f.vy - dy * f.vx) / det, b = (f.ux * dy - f.uy * dx) / det;
        if (a >= 0.f && a <= 1.f && b >= 0.f && b <= 1.f) return {i};
    }
    for (size_t i = v.size(); i-- > 0;) {
        if (!pickable(v[i]) || v[i].fillBlob < 0) continue;
        float px, py;
        v[i].place.invert(x, y, &px, &py);
        pstore::StrokeOut so;
        if (P.strokeAt(drawing, i, &so) && so.hasFill && derase::diskTouchesFill(so.fill, derase::maskOf(so.fill), px, py, 0.f)) return {i};
    }
    return {};
}

/** Caixa que envolve os traços [idx] (espessura incluída): x0, y0, x1, y1. false se não há nenhum. */
inline bool bounds(pstore::Project& P, int64_t drawing, const std::vector<size_t>& idx, float out[4]) {
    const auto d = P.doc.drawings.find(drawing);
    if (d == P.doc.drawings.end()) return false;
    Box b;
    for (const size_t i : idx) {
        if (i >= d->second.strokes.size()) continue;
        const Box o = detail::boxOf(P, drawing, i);
        if (!o.empty()) { b.add(o.x0, o.y0); b.add(o.x1, o.y1); }
    }
    if (b.empty()) return false;
    out[0] = b.x0; out[1] = b.y0; out[2] = b.x1; out[3] = b.y1;
    return true;
}

/** Traços soltos do desenho, prontos a pôr noutro sítio: cada um com as suas borrachas. */
struct Loose {
    std::vector<pdoc::Stroke> strokes;
    std::vector<uint8_t> seen;  // 1 = escolhido; 0 = borracha que vai com ele
    bool empty() const { return strokes.empty(); }
};

/** Copia os traços [seen] (por ordem) com as borrachas que lhes tocaram. Os conjuntos novos numeram-se a partir de [set]. */
inline Loose loosen(pstore::Project& P, int64_t drawing, const std::vector<size_t>& seen, uint32_t set) {
    Loose out;
    const auto d = P.doc.drawings.find(drawing);
    if (d == P.doc.drawings.end()) return out;
    const auto& v = d->second.strokes;
    for (size_t from = 0, to; from < v.size(); from = to) {  // um conjunto de cada vez (os traços sem conjunto fazem o seu)
        const uint32_t was = v[from].set;
        for (to = from; to < v.size() && v[to].set == was; ++to) {}
        const size_t first = out.strokes.size();
        std::vector<size_t> mine;
        bool cut = false;
        for (size_t i = from; i < v.size(); ++i) {
            if (i < to && std::binary_search(seen.begin(), seen.end(), i)) {
                mine.push_back(i);
                out.strokes.push_back(v[i]);
                out.seen.push_back(1);
            } else if (isEraser(v[i]) && (i < to || !v[i].set) && std::any_of(mine.begin(), mine.end(), [&](size_t k) { return detail::cuts(P, drawing, i, k); })) {
                out.strokes.push_back(v[i]);
                out.strokes.back().uid = 0;  // é outra: a que fica no desenho continua a ser a primeira
                out.seen.push_back(0);
                cut = true;
            }
            if (i >= to && mine.empty()) break;
        }
        for (size_t k = first; k < out.strokes.size(); ++k) out.strokes[k].set = cut ? set : 0u;
        if (cut) ++set;
    }
    return out;
}

/** O que está escolhido e tudo o que vai com ele. */
struct Picked {
    std::vector<size_t> seen;  // o que a pessoa escolheu
    std::vector<size_t> all;   // e as borrachas dos seus conjuntos
};

/** Deixa os traços [p->seen] prontos a mexer (ver o princípio do ficheiro) e acerta os índices. O desenho continua igual. */
inline bool lift(dedit::Editor& ed, pstore::Project& P, int64_t drawing, Picked* p) {
    const auto d = P.doc.drawings.find(drawing);
    if (d == P.doc.drawings.end() || p->seen.empty() || p->seen.back() >= d->second.strokes.size()) return false;
    const auto& v = d->second.strokes;
    const auto chosen = [&](size_t i) { return std::binary_search(p->seen.begin(), p->seen.end(), i); };
    size_t above = 0;  // logo acima da última borracha solta
    for (size_t i = 0; i < v.size(); ++i) if (isEraser(v[i]) && !v[i].set) above = i + 1;
    bool ready = p->seen.front() >= above;
    p->all.clear();
    size_t at = above;
    std::vector<size_t> gone = p->seen;
    for (size_t from = 0, to; from < v.size(); from = to) {
        size_t mine = 0, all = 0;
        for (to = from; to < v.size() && v[to].set == v[from].set; ++to) if (!isEraser(v[to])) { ++all; mine += chosen(to); }
        if (!mine) continue;
        const bool set = v[from].set != 0;
        for (size_t i = from; i < to; ++i) {
            if (chosen(i)) { p->all.push_back(i); if (!set) at = std::max(at, i + 1); }
            else if (set && mine == all) { p->all.push_back(i); gone.push_back(i); }  // o conjunto vai inteiro, com as suas borrachas
        }
        if (set) at = std::max(at, to);
        ready = ready && (!set || mine == all);
    }
    if (ready) return true;
    Loose up = loosen(P, drawing, p->seen, detail::nextSet(d->second));
    std::sort(gone.begin(), gone.end());
    at -= static_cast<size_t>(std::lower_bound(gone.begin(), gone.end(), at) - gone.begin());
    ed.beginGroup();
    ed.removeStrokes(drawing, gone);
    ed.insertStrokes(drawing, at, up.strokes);
    ed.endGroup();
    p->seen.clear();
    p->all.clear();
    for (size_t k = 0; k < up.seen.size(); ++k) {
        p->all.push_back(at + k);
        if (up.seen[k]) p->seen.push_back(at + k);
    }
    return true;
}

/** Move, roda, aumenta ou espelha o que está escolhido, num só passo de desfazer. false se nada mudou. */
inline bool transform(dedit::Editor& ed, pstore::Project& P, int64_t drawing, Picked* p, const Xform& move) {
    if (move.identity()) return false;
    ed.beginGroup();
    const bool ok = lift(ed, P, drawing, p) && ed.placeStrokes(drawing, p->all, move);
    ed.endGroup();
    return ok;
}

/** Acrescenta por cima de tudo uma cópia de [clip], mudada por [move]; [p] passa a ser essa cópia. */
inline bool paste(dedit::Editor& ed, pstore::Project& P, int64_t drawing, const Loose& clip, const Xform& move, Picked* p) {
    const auto d = P.doc.drawings.find(drawing);
    if (d == P.doc.drawings.end() || clip.empty()) return false;
    const size_t first = d->second.strokes.size();
    uint32_t low = ~0u;
    for (const pdoc::Stroke& s : clip.strokes) if (s.set) low = std::min(low, s.set);
    const uint32_t next = detail::nextSet(d->second);
    std::vector<pdoc::Stroke> copy = clip.strokes;
    for (pdoc::Stroke& s : copy) {
        s.place = move.after(s.place);
        s.uid = 0;
        if (s.set) s.set = s.set - low + next;
    }
    if (!ed.addStrokes(drawing, std::move(copy))) return false;
    p->seen.clear();
    p->all.clear();
    for (size_t k = 0; k < clip.seen.size(); ++k) {
        p->all.push_back(first + k);
        if (clip.seen[k]) p->seen.push_back(first + k);
    }
    return true;
}

/** Apaga o que está escolhido; um conjunto que fica sem nada leva as suas borrachas. */
inline bool erase(dedit::Editor& ed, pstore::Project& P, int64_t drawing, const std::vector<size_t>& seen) {
    const auto d = P.doc.drawings.find(drawing);
    if (d == P.doc.drawings.end()) return false;
    const auto& v = d->second.strokes;
    std::vector<size_t> gone = seen;
    for (size_t from = 0, to; from < v.size(); from = to) {
        bool left = false;
        for (to = from; to < v.size() && v[to].set == v[from].set; ++to) left = left || (!isEraser(v[to]) && !std::binary_search(seen.begin(), seen.end(), to));
        if (v[from].set && !left) for (size_t i = from; i < to; ++i) gone.push_back(i);
    }
    return ed.removeStrokes(drawing, std::move(gone));
}

/** Máscara (1 = dentro) do polígono na folha de W x H, por linhas de varrimento (centro do píxel, regra par-ímpar). */
inline std::vector<uint8_t> rasterize(const float* poly, size_t n, int W, int H) {
    std::vector<uint8_t> mask(static_cast<size_t>(std::max(0, W)) * static_cast<size_t>(std::max(0, H)), 0);
    if (!poly || n < 3 || W < 1 || H < 1) return mask;
    std::vector<float> xs;
    for (int y = 0; y < H; ++y) {
        const float cy = static_cast<float>(y) + 0.5f;
        xs.clear();
        for (size_t i = 0, j = n - 1; i < n; j = i++) {
            const float yi = poly[2 * i + 1], yj = poly[2 * j + 1];
            if ((yi > cy) != (yj > cy)) xs.push_back((poly[2 * j] - poly[2 * i]) * (cy - yi) / (yj - yi) + poly[2 * i]);
        }
        std::sort(xs.begin(), xs.end());
        for (size_t k = 0; k + 1 < xs.size(); k += 2) {
            const int xa = std::max(0, static_cast<int>(std::ceil(xs[k] - 0.5f)));
            const int xb = std::min(W - 1, static_cast<int>(std::floor(xs[k + 1] - 0.5f)));
            for (int x = xa; x <= xb; ++x) mask[static_cast<size_t>(y) * W + x] = 1;
        }
    }
    return mask;
}

/** Preenche o interior do laço com [argb] (sem olhar às linhas: a tinta fica por cima). false se o laço não cobre píxeis. */
inline bool fillInside(dedit::Editor& ed, pstore::Project& P, int64_t drawingId, int W, int H, const float* poly, size_t n, uint32_t argb) {
    if (P.doc.drawings.find(drawingId) == P.doc.drawings.end()) return false;
    return dfill::addFill(ed, P, drawingId, dfill::encode(rasterize(poly, n, W, H), W, H), argb);
}

}  // namespace studio::dlasso
