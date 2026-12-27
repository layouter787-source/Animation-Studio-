// Laço sobre o documento: escolhe o que está dentro de um risco (ou debaixo do dedo) e move, roda, aumenta, espelha, copia ou apaga.
//
// Corta exatamente pelo risco. O que fica todo dentro vai inteiro; o que a linha atravessa parte-se em dois, na primeira vez que se
// mexe: o que fica e o que vai são o mesmo traço, cada um com o seu recorte (pdoc::Cut), o contrário um do outro.
//
// Qualidade: nada do que se mexe é recalculado nem recopiado. Cada traço, tinta do balde ou imagem guarda o original intacto e só o
// seu lugar muda (pdoc::Stroke::place), por isso mexer uma vez ou mil dá a mesma nitidez.
//
// O que se escolhe é o que se vê: olha-se para a tinta de cada traço (com as borrachas e os recortes que já tem), não para os pontos.
// As linhas de fecho de falhas ficam onde estão.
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

using cut::inside;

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

/** Caixa na folha do traço inteiro, já no lugar onde está e com a espessura. */
inline Box wholeBox(pstore::Project& P, int64_t drawing, size_t i, float widths = 0.5f) {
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

/** O mesmo, sem o que os recortes deixam de fora. */
inline Box boxOf(pstore::Project& P, int64_t drawing, size_t i, float widths = 0.5f) {
    Box b = wholeBox(P, drawing, i, widths);
    const pdoc::Stroke& s = P.doc.drawings[drawing].strokes[i];
    for (const auto& c : s.cuts) {
        if (!c->keep || c->area.all) continue;
        Box in;
        for (const pdoc::Loop& l : c->area.loops)
            for (size_t k = 0; !l.off && k + 1 < l.xy.size(); k += 2) { float x, y; s.place.apply(l.xy[k], l.xy[k + 1], &x, &y); in.add(x, y); }
        b.x0 = std::max(b.x0, in.x0); b.y0 = std::max(b.y0, in.y0); b.x1 = std::min(b.x1, in.x1); b.y1 = std::min(b.y1, in.y1);
    }
    return b;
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

/** Faz os pedaços. Os traços no mesmo sítio cortados pela mesma zona ficam com o mesmo recorte (guarda-se e pinta-se uma vez só). */
struct Cutter {
    struct Made { const pdoc::Region* zone; Xform place; std::shared_ptr<const pdoc::Cut> in, out; };
    std::vector<Made> made;
    pdoc::Stroke part(const pdoc::Stroke& s, const std::shared_ptr<const pdoc::Region>& zone, bool in) {
        auto it = std::find_if(made.begin(), made.end(), [&](const Made& m) { return m.zone == zone.get() && m.place == s.place; });
        if (it == made.end()) {
            const pdoc::Region local = cut::localOf(*zone, s.place);
            made.push_back({zone.get(), s.place, std::make_shared<const pdoc::Cut>(pdoc::Cut{true, local}), std::make_shared<const pdoc::Cut>(pdoc::Cut{false, local})});
            it = made.end() - 1;
        }
        pdoc::Stroke out = s;
        out.uid = 0;  // é outro
        out.cuts.push_back(in ? it->in : it->out);
        return out;
    }
};

}  // namespace detail

/** O que está escolhido e tudo o que vai com ele. */
struct Picked {
    using Part = std::shared_ptr<const pdoc::Region>;
    std::vector<size_t> seen;  // o que a pessoa escolheu
    std::vector<Part> part;    // vazio, ou um por cada um de [seen]: só o que está nesta zona da folha (nulo = inteiro)
    std::vector<size_t> all;   // e as borrachas dos seus conjuntos
    bool split() const { return std::any_of(part.begin(), part.end(), [](const Part& p) { return p != nullptr; }); }
    const pdoc::Region* partOf(size_t k) const { return k < part.size() ? part[k].get() : nullptr; }
};

/** Quanto do traço [i] se vê dentro e fora da zona [area] (nula = a folha toda), e a caixa do que está dentro. */
struct Look {
    float in = 0.f, out = 0.f;  // em píxeis de um quadro à medida do traço
    Box box;
    bool any() const { return in >= 1.f; }
    bool whole() const { return out < 1.f; }
};
inline Look look(pstore::Project& P, int64_t drawing, size_t i, const pdoc::Region* area) {
    Look r;
    auto& v = P.doc.drawings[drawing].strokes;
    const Box b = detail::boxOf(P, drawing, i, v[i].fillBlob >= 0 || v[i].imageBlob >= 0 ? 0.f : detail::reach(v[i]));
    std::vector<dpaint::Item> items(1);
    if (b.empty() || !dpaint::itemAt(P, drawing, i, true, &items[0])) return r;
    // pinta-se só este traço, e as borrachas que lhe tocam, num quadro à sua medida
    constexpr float kSide = 700.f;
    Xform X;
    X.scale = std::min(2.f, kSide / std::max(1.f, std::max(b.x1 - b.x0, b.y1 - b.y0)));
    X.ox = 2.f - b.x0 * X.scale; X.oy = 2.f - b.y0 * X.scale;
    const int w = static_cast<int>(std::ceil((b.x1 - b.x0) * X.scale)) + 4, h = static_cast<int>(std::ceil((b.y1 - b.y0) * X.scale)) + 4;
    if (items[0].isImage) {}
    else if (items[0].el.kind == render::Element::INK) items[0].el.spec.mode = stroke::NORMAL;  // "só onde há tinta" não tem aqui a tinta dos outros
    else items[0].el.mode = 0;
    for (size_t e = i + 1; e < v.size(); ++e) {
        dpaint::Item it;
        if (isEraser(v[e]) && (!v[e].set || v[e].set == v[i].set) && detail::cuts(P, drawing, e, i) && dpaint::itemAt(P, drawing, e, true, &it)) items.push_back(std::move(it));
    }
    canvas::Layer L(w, h);
    for (const dpaint::Item& it : items) dpaint::paintItem(L, it, &X);
    const std::vector<uint8_t> zone = area ? cut::shown(cut::trim(*area, true, X, w, h), 0, 0, w, h) : std::vector<uint8_t>();
    Box seen;
    for (int ty = 0; ty * canvas::kTile < h; ++ty)
        for (int tx = 0; tx * canvas::kTile < w; ++tx) {
            const canvas::Tile* tile = L.tile(tx, ty);
            if (!tile) continue;
            for (int y = 0; y < canvas::kTile && ty * canvas::kTile + y < h; ++y)
                for (int x = 0; x < canvas::kTile && tx * canvas::kTile + x < w; ++x) {
                    const float a = tile->data()[(static_cast<size_t>(y) * canvas::kTile + x) * 4 + 3] / 255.f;
                    if (a < 0.01f) continue;
                    const int px = tx * canvas::kTile + x, py = ty * canvas::kTile + y;
                    const float in = zone.empty() ? 1.f : zone[static_cast<size_t>(py) * w + px] / 255.f;
                    r.in += a * in; r.out += a * (1.f - in);
                    if (in >= 0.5f) { seen.add(static_cast<float>(px), static_cast<float>(py)); seen.add(px + 1.f, py + 1.f); }
                }
        }
    if (!seen.empty()) {
        X.invert(seen.x0, seen.y0, &r.box.x0, &r.box.y0);
        X.invert(seen.x1, seen.y1, &r.box.x1, &r.box.y1);
    }
    return r;
}

enum class Join { New, Add, Take };  // o risco escolhe de novo, junta ao que está escolhido, ou tira

/**
 * O que fica escolhido depois do risco [loop] (n pontos na folha). [whole]: não corta; vai inteiro o que tem pelo menos metade dentro.
 * [box] (se não é nulo) fica com a caixa do que se vê do que está escolhido.
 */
inline Picked select(pstore::Project& P, int64_t drawing, const float* loop, size_t n, const Picked& had = {}, Join join = Join::New, bool whole = false, Box* box = nullptr) {
    Picked out;
    const auto d = P.doc.drawings.find(drawing);
    if (d == P.doc.drawings.end() || !loop || n < 3) return join == Join::New ? out : had;
    const auto& v = d->second.strokes;
    const auto zone = std::make_shared<const pdoc::Region>(pdoc::Region{false, {{false, std::vector<float>(loop, loop + 2 * n)}}});
    Box reach;
    for (size_t i = 0; i < n; ++i) reach.add(loop[2 * i], loop[2 * i + 1]);
    struct Try { size_t i = 0; Picked::Part part; bool was = false, touched = false, keep = false; Box box; };
    std::vector<Try> all;
    for (size_t i = 0; i < v.size(); ++i) {
        if (!pickable(v[i])) continue;
        Try t;
        t.i = i;
        const auto at = std::lower_bound(had.seen.begin(), had.seen.end(), i);
        t.was = join != Join::New && at != had.seen.end() && *at == i;
        if (t.was && !had.part.empty()) t.part = had.part[static_cast<size_t>(at - had.seen.begin())];
        t.touched = detail::boxOf(P, drawing, i, v[i].fillBlob >= 0 || v[i].imageBlob >= 0 ? 0.f : detail::reach(v[i])).touches(reach);
        if (t.was && !t.part && join == Join::Add) t.touched = false;  // já lá está inteiro
        if (!t.was && (join == Join::Take || !t.touched)) continue;
        all.push_back(std::move(t));
    }
    // cada um à parte, em paralelo; ler o documento (imagens, baldes) é seguro porque ninguém o muda agora
    std::vector<Look> looks(all.size());
    pool::parallelFor(all.size(), [&](size_t k) {
        Try& t = all[k];
        if (!t.touched) { t.keep = true; if (box) t.box = t.part ? look(P, drawing, t.i, t.part.get()).box : detail::boxOf(P, drawing, t.i); return; }
        if (whole) {
            const Look l = look(P, drawing, t.i, zone.get());
            const bool most = l.any() && l.in >= l.out;
            t.keep = join == Join::Take ? !most : most || t.was;
            if (most) t.part = nullptr;
            t.box = t.part ? look(P, drawing, t.i, t.part.get()).box : detail::boxOf(P, drawing, t.i);
            return;
        }
        if (!t.was) t.part = zone;
        else {
            pdoc::Region r = t.part ? *t.part : pdoc::Region{true, {}};
            r.loops.push_back({join == Join::Take, zone->loops[0].xy});
            t.part = std::make_shared<const pdoc::Region>(std::move(r));
        }
        const Look l = look(P, drawing, t.i, t.part.get());
        t.keep = l.any();
        t.box = l.box;
        if (l.whole()) t.part = nullptr;
    });
    Box seen;
    for (Try& t : all) {
        if (!t.keep) continue;
        out.seen.push_back(t.i);
        out.part.push_back(t.part);
        if (!t.box.empty()) { seen.add(t.box.x0, t.box.y0); seen.add(t.box.x1, t.box.y1); }
    }
    if (!out.split()) out.part.clear();
    if (box) *box = seen;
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
        if (a >= 0.f && a <= 1.f && b >= 0.f && b <= 1.f && cut::shows(s.cuts, px, py)) return {i};
    }
    for (size_t i = v.size(); i-- > 0;) {
        if (!pickable(v[i]) || v[i].fillBlob < 0) continue;
        float px, py;
        v[i].place.invert(x, y, &px, &py);
        pstore::StrokeOut so;
        if (P.strokeAt(drawing, i, &so) && so.hasFill && derase::diskTouchesFill(so.fill, derase::shownMask(so), px, py, 0.f)) return {i};
    }
    return {};
}

/** Um toque no traço [i]: passa a estar escolhido, inteiro, ou deixa de estar. */
inline void tap(Picked* p, size_t i, bool add) {
    const auto at = std::lower_bound(p->seen.begin(), p->seen.end(), i);
    const auto k = at - p->seen.begin();
    const bool had = at != p->seen.end() && *at == i, parts = !p->part.empty();
    if (add && !had) {
        p->seen.insert(at, i);
        if (parts) p->part.insert(p->part.begin() + k, nullptr);
    } else if (add) {
        if (parts) p->part[static_cast<size_t>(k)] = nullptr;
    } else if (had) {
        p->seen.erase(at);
        if (parts) p->part.erase(p->part.begin() + k);
    }
    p->all.clear();
}

/** A caixa do que se vê do que está escolhido. */
inline Box seenBox(pstore::Project& P, int64_t drawing, const Picked& what) {
    Box all;
    for (size_t k = 0; k < what.seen.size(); ++k) {
        const Box b = look(P, drawing, what.seen[k], what.partOf(k)).box;
        if (!b.empty()) { all.add(b.x0, b.y0); all.add(b.x1, b.y1); }
    }
    return all;
}

/** Traços soltos do desenho, prontos a pôr noutro sítio: cada um com as suas borrachas. */
struct Loose {
    std::vector<pdoc::Stroke> strokes;
    std::vector<uint8_t> seen;  // 1 = escolhido; 0 = borracha que vai com ele
    bool empty() const { return strokes.empty(); }
};

/** Copia o que está escolhido (cortado, se é só uma parte) com as borrachas que lhe tocaram. Os conjuntos novos numeram-se a partir de [set]. */
inline Loose loosen(pstore::Project& P, int64_t drawing, const Picked& what, uint32_t set) {
    Loose out;
    const std::vector<size_t>& seen = what.seen;
    detail::Cutter cutter;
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
            const auto at = std::lower_bound(seen.begin(), seen.end(), i);
            if (i < to && at != seen.end() && *at == i) {
                const size_t k = static_cast<size_t>(at - seen.begin());
                mine.push_back(i);
                out.strokes.push_back(what.partOf(k) ? cutter.part(v[i], what.part[k], true) : v[i]);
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

/**
 * Parte em dois os traços de que só se escolheu uma parte: o que fica e, logo por cima, o que se leva. Cada um é o traço inteiro com o
 * seu recorte, por isso o desenho não muda. [p] passa a ter os pedaços que se levam.
 */
inline bool split(dedit::Editor& ed, pstore::Project& P, int64_t drawing, Picked* p) {
    if (!p->split()) { p->part.clear(); return true; }
    const auto d = P.doc.drawings.find(drawing);
    if (d == P.doc.drawings.end() || p->seen.back() >= d->second.strokes.size()) return false;
    std::vector<size_t> gone, seen;
    std::vector<std::vector<pdoc::Stroke>> two;
    detail::Cutter cutter;
    for (size_t k = 0; k < p->seen.size(); ++k) {
        const size_t i = p->seen[k];
        if (!p->part[k]) { seen.push_back(i + gone.size()); continue; }
        const pdoc::Stroke& s = d->second.strokes[i];
        two.push_back({cutter.part(s, p->part[k], false), cutter.part(s, p->part[k], true)});
        gone.push_back(i);
        seen.push_back(i + gone.size());
    }
    ed.beginGroup();
    ed.removeStrokes(drawing, gone);
    for (size_t k = 0; k < gone.size(); ++k) ed.insertStrokes(drawing, gone[k] + k, std::move(two[k]));
    ed.endGroup();
    p->seen = std::move(seen);
    p->part.clear();
    return true;
}

inline bool rise(dedit::Editor& ed, pstore::Project& P, int64_t drawing, Picked* p) {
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
    Loose up = loosen(P, drawing, *p, detail::nextSet(d->second));
    std::sort(gone.begin(), gone.end());
    at -= static_cast<size_t>(std::lower_bound(gone.begin(), gone.end(), at) - gone.begin());
    ed.beginGroup();
    ed.removeStrokes(drawing, gone);
    ed.insertStrokes(drawing, at, up.strokes);
    ed.endGroup();
    p->seen.clear();
    p->part.clear();
    p->all.clear();
    for (size_t k = 0; k < up.seen.size(); ++k) {
        p->all.push_back(at + k);
        if (up.seen[k]) p->seen.push_back(at + k);
    }
    return true;
}

/** Deixa o que está escolhido pronto a mexer (ver o princípio do ficheiro) e acerta os índices. O desenho continua igual. */
inline bool lift(dedit::Editor& ed, pstore::Project& P, int64_t drawing, Picked* p) {
    ed.beginGroup();
    const bool ok = split(ed, P, drawing, p) && rise(ed, P, drawing, p);
    ed.endGroup();
    return ok;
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
    p->part.clear();
    p->all.clear();
    for (size_t k = 0; k < clip.seen.size(); ++k) {
        p->all.push_back(first + k);
        if (clip.seen[k]) p->seen.push_back(first + k);
    }
    return true;
}

/** Apaga o que está escolhido; um conjunto que fica sem nada leva as suas borrachas. */
inline bool erase(dedit::Editor& ed, pstore::Project& P, int64_t drawing, Picked what) {
    const auto d = P.doc.drawings.find(drawing);
    if (d == P.doc.drawings.end()) return false;
    ed.beginGroup();
    bool ok = split(ed, P, drawing, &what);
    const auto& v = d->second.strokes;
    const std::vector<size_t>& seen = what.seen;
    std::vector<size_t> gone = seen;
    for (size_t from = 0, to; from < v.size(); from = to) {
        bool left = false;
        for (to = from; to < v.size() && v[to].set == v[from].set; ++to) left = left || (!isEraser(v[to]) && !std::binary_search(seen.begin(), seen.end(), to));
        if (v[from].set && !left) for (size_t i = from; i < to; ++i) gone.push_back(i);
    }
    ok = ok && ed.removeStrokes(drawing, std::move(gone));
    ed.endGroup();
    return ok;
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
