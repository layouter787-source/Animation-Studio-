// Pinta um desenho do documento em disco (traços, preenchimentos do balde, imagens) numa camada de tiles, e liga isso à composição
// (studio_dcomp.hpp): o "pintor" que o Compositor chama quando um desenho ainda não está em cache.
//
// Mesmas regras do desenho do editor:
//  - sem preenchimentos, os elementos pintam-se pela ordem, direto na camada;
//  - com preenchimentos, dois grupos isolados: primeiro os preenchimentos (e as borrachas), depois a tinta, as borrachas e as
//    imagens, que ficam por cima.
#pragma once
#include <algorithm>
#include <cstdint>
#include <map>
#include <memory>
#include <vector>

#include "studio_brushspec.hpp"
#include "studio_canvas.hpp"
#include "studio_cut.hpp"
#include "studio_dcomp.hpp"
#include "studio_image.hpp"
#include "studio_png.hpp"
#include "studio_pool.hpp"
#include "studio_pstore.hpp"
#include "studio_render.hpp"

namespace studio::dpaint {

/** Traços com este modo são linhas de fecho de falhas: invisíveis, mas o balde trata-as como tinta. */
constexpr int32_t kGapCloser = 3;

/** Um elemento do desenho pronto a pintar: tinta ou preenchimento (render::Element) ou imagem. */
struct Item {
    bool isImage = false;
    render::Element el;
    png::Image img;
    image::Affine m;
    size_t stroke = 0;  // o traço do documento de onde veio
    Xform place;        // onde o laço o pôs (pdoc::Stroke::place)
    uint32_t set = 0;   // o conjunto a que pertence (pdoc::Stroke::set)
    std::vector<std::shared_ptr<const pdoc::Cut>> cuts;  // os recortes do laço (pdoc::Stroke::cuts)
    uint64_t uid = 0;

    /** Como se vê: o lugar do item e depois a vista [X] (nula = a folha). */
    Xform seen(const Xform* X) const { return X ? place.identity() ? *X : X->after(place) : place; }
};

inline bool imageOf(const pstore::StrokeOut& so, Item* it) {
    if (!png::decode(so.image.png.data(), so.image.png.size(), &it->img)) return false;
    it->isImage = true;
    it->m.a = so.image.m[0]; it->m.b = so.image.m[1]; it->m.c = so.image.m[2];
    it->m.d = so.image.m[3]; it->m.tx = so.image.m[4]; it->m.ty = so.image.m[5];
    return true;
}

inline void colorOf(uint32_t argb, uint8_t rgb[3], float* alpha) {
    rgb[0] = static_cast<uint8_t>((argb >> 16) & 255);
    rgb[1] = static_cast<uint8_t>((argb >> 8) & 255);
    rgb[2] = static_cast<uint8_t>(argb & 255);
    *alpha = static_cast<float>((argb >> 24) & 255) / 255.f;
}

/** Traço de tinta do documento -> elemento pintável. false se o pincel não é reconhecido. */
inline bool inkItem(const pdoc::Stroke& s, bool taperEnds, Item* out, bool live = false) {
    std::vector<stroke::Pt> pts(s.pts.size());
    for (size_t k = 0; k < pts.size(); ++k) {
        pts[k].x = s.pts[k].x; pts[k].y = s.pts[k].y; pts[k].p = s.pts[k].p; pts[k].t = s.pts[k].t;
    }
    brushspec::StrokeInfo info;
    info.colorArgb = s.color; info.width = s.width; info.taper = s.taper; info.hardness = s.hardness;
    info.erase = s.erase; info.mode = s.mode; info.brush = s.brush.c_str();
    info.hasSeed = s.hasSeed; info.seed = s.seed;
    stroke::Spec S;
    if (!brushspec::make(info, pts, taperEnds, live, &S)) return false;
    out->place = s.place;
    render::Element& e = out->el;
    e = render::Element{};
    e.kind = render::Element::INK;
    e.spec = S;
    e.pts = std::move(pts);
    return true;
}

/** Lê o traço [i] do desenho e converte-o. false se o traço não é desenhável (pincel antigo, imagem ilegível). */
inline bool itemAt(pstore::Project& P, int64_t drawingId, size_t i, bool taperEnds, Item* out) {
    pstore::StrokeOut so;
    if (!P.strokeAt(drawingId, i, &so)) return false;
    if (so.s.mode == kGapCloser) return false;  // fecho de falhas: só existe para o balde, nunca se vê
    out->stroke = i;
    out->place = so.s.place;
    out->set = so.s.set;
    out->cuts = so.s.cuts;
    out->uid = so.s.uid;
    if (so.hasImage) return imageOf(so, out);
    if (so.hasFill) {
        render::Element& e = out->el;
        e = render::Element{};
        e.kind = render::Element::FILL;
        e.fill.x = so.fill.x; e.fill.y = so.fill.y; e.fill.w = so.fill.w; e.fill.h = so.fill.h; e.fill.unit = so.fill.unit;
        e.fill.runs.assign(so.fill.runs.begin(), so.fill.runs.end());
        colorOf(so.s.color, e.rgb, &e.alpha);
        e.erase = so.s.erase;
        e.mode = std::min(1, std::max(0, static_cast<int>(so.s.mode)));
        return true;
    }
    return inkItem(so.s, taperEnds, out);
}

/** A colocação de uma imagem no ecrã (vista [X], já com o lugar do item). */
inline image::Affine imageMatrix(const Item& it, const Xform& X) {
    image::Affine m = it.m;
    if (X.identity()) return m;
    float k[4];
    X.linear(k);
    m.a = k[0] * it.m.a + k[2] * it.m.b; m.b = k[1] * it.m.a + k[3] * it.m.b;
    m.c = k[0] * it.m.c + k[2] * it.m.d; m.d = k[1] * it.m.c + k[3] * it.m.d;
    X.apply(it.m.tx, it.m.ty, &m.tx, &m.ty);
    return m;
}

/**
 * Um item pronto a pintar numa camada de um certo tamanho, faixa a faixa. O que se faz uma vez (contorno do traço, máscara de um
 * pincel com textura, reduções de uma imagem) fica aqui; o que custa por píxel faz-se na faixa, para se repartir pelos núcleos.
 */
struct Prepared {
    enum Kind { NONE, SHAPE, MASK, FILL_VIEW, IMAGE } kind = NONE;
    const Item* it = nullptr;
    Xform view;             // a vista com o lugar do item
    raster::Shape shape;    // tinta lisa: arestas do contorno no ecrã
    bool twice = false;     // borracha cheia: passa duas vezes (tira o fio de anti-aliasing)
    raster::Mask mask;      // pincéis com textura e preenchimentos à resolução da folha
    render::FillView fill;
    image::Ready img;
    std::vector<cut::Trim> trims;  // os recortes, no ecrã
    int y0 = 0, y1 = 0;     // linhas que toca
};

inline canvas::Layer::Op inkOp(const stroke::Spec& S) {
    return S.erase ? canvas::Layer::ERASE : S.mode == stroke::ATOP ? canvas::Layer::ATOP : S.mode == stroke::UNDER ? canvas::Layer::UNDER : canvas::Layer::OVER;
}

inline Prepared prepareItem(const Item& it, int W, int H, const Xform* X) {
    Prepared p;
    p.it = &it;
    p.view = it.seen(X);
    if (X || !it.place.identity()) X = &p.view;
    if (it.isImage) {
        p.img = image::prepare(W, H, it.img.rgba.data(), it.img.w, it.img.h, imageMatrix(it, p.view));
        if (!p.img.empty()) { p.kind = Prepared::IMAGE; p.y0 = p.img.y0; p.y1 = p.img.y1; }
    } else if (it.el.kind == render::Element::INK) {
        if (stroke::isFlat(it.el.spec)) {
            p.shape = stroke::flatShape(it.el.spec, it.el.pts, W, H, X, &p.twice);
            if (!p.shape.empty()) { p.kind = Prepared::SHAPE; p.y0 = p.shape.y0; p.y1 = p.shape.y1; }
        } else {
            p.mask = stroke::prepare(it.el.spec, it.el.pts, W, H, X);
            if (!p.mask.empty()) { p.kind = Prepared::MASK; p.y0 = p.mask.y0; p.y1 = p.mask.y0 + p.mask.h; }
        }
    } else if (X) {
        p.fill = render::prepareFillView(it.el, *X, W, H);
        if (!p.fill.empty()) { p.kind = Prepared::FILL_VIEW; p.y0 = p.fill.y0; p.y1 = p.fill.y1; }
    } else {
        // grelha na folha: calcula-se uma vez
        p.mask = render::fillMaskCover(it.el, W, H);
        if (!p.mask.empty()) { p.kind = Prepared::MASK; p.y0 = p.mask.y0; p.y1 = p.mask.y0 + p.mask.h; }
    }
    if (p.kind != Prepared::NONE) p.trims = cut::trims(it.cuts, p.view, W, H);
    return p;
}

/** Pinta as linhas [from, to) de um item preparado. [from] e [to] são limites de tiles: faixas diferentes não se tocam. */
inline void paintRows(canvas::Layer& L, const Prepared& p, int from, int to) {
    if (p.kind == Prepared::NONE || p.y1 <= from || p.y0 >= to) return;
    const Item& it = *p.it;
    if (p.kind == Prepared::SHAPE) {
        raster::Mask m = raster::cover(p.shape, from, to);
        if (m.empty()) return;
        const stroke::Spec& S = it.el.spec;
        if (p.twice)
            for (auto& v : m.cov) v = static_cast<uint8_t>(255 - ((255 - v) * (255 - v) + 127) / 255);
        cut::apply(p.trims, m.x0, m.y0, m.w, m.h, m.cov.data());
        L.blendCoverageTiles(m.x0, m.y0, m.w, m.h, m.cov.data(), S.rgb, S.alpha, inkOp(S));
    } else if (p.kind == Prepared::MASK) {
        const int a = std::max(from, p.y0), b = std::min(to, p.y1);
        const uint8_t* cov = p.mask.cov.data() + static_cast<size_t>(a - p.mask.y0) * p.mask.w;
        std::vector<uint8_t> left;
        if (!p.trims.empty()) {
            left.assign(cov, cov + static_cast<size_t>(b - a) * p.mask.w);
            cut::apply(p.trims, p.mask.x0, a, p.mask.w, b - a, left.data());
            cov = left.data();
        }
        if (it.el.kind == render::Element::INK) L.blendCoverageTiles(p.mask.x0, a, p.mask.w, b - a, cov, it.el.spec.rgb, it.el.spec.alpha, inkOp(it.el.spec), stroke::dyeOf(it.el.spec, p.mask, static_cast<size_t>(a - p.mask.y0) * p.mask.w));
        else L.blendCoverageTiles(p.mask.x0, a, p.mask.w, b - a, cov, it.el.rgb, it.el.alpha, render::fillOp(it.el));
    } else if (p.kind == Prepared::FILL_VIEW) {
        raster::Mask m = render::fillViewCover(it.el, p.fill, p.view, from, to);
        if (m.empty()) return;
        cut::apply(p.trims, m.x0, m.y0, m.w, m.h, m.cov.data());
        L.blendCoverageTiles(m.x0, m.y0, m.w, m.h, m.cov.data(), it.el.rgb, it.el.alpha, render::fillOp(it.el));
    } else {
        const int a = std::max(from, p.y0), b = std::min(to, p.y1);
        std::vector<uint8_t> px = image::rows(p.img, a, b);
        cut::applyAlpha(p.trims, p.img.x0, a, p.img.x1 - p.img.x0, b - a, px.data());
        L.blendPixelsTiles(p.img.x0, a, p.img.x1 - p.img.x0, b - a, px.data(), 1.f, canvas::Layer::OVER);
    }
}

/** Pinta um item; com [X], diretamente à resolução do ecrã. É o caminho de um só traço (o traço em curso, o balde). */
inline void paintItem(canvas::Layer& L, const Item& it, const Xform* X = nullptr) {
    if (!it.cuts.empty()) { paintRows(L, prepareItem(it, L.width(), L.height(), X), 0, L.height()); return; }
    const Xform V = it.seen(X);
    if (!it.isImage) { render::paint(L, it.el, X || !V.identity() ? &V : nullptr); return; }
    image::draw(L, it.img.rgba.data(), it.img.w, it.img.h, imageMatrix(it, V));
}

/** Uma borracha (ou tinta do balde que apaga). */
inline bool erases(const Item& it) { return !it.isImage && render::isErase(it.el); }

/**
 * Pinta os [n] itens de [list], pela ordem, com todos os núcleos: primeiro prepara-se cada item (em paralelo), depois cada faixa de
 * tiles recebe, pela ordem, os itens que a tocam. O resultado é o mesmo, píxel por píxel, que pintar um a um.
 */
inline void paintList(canvas::Layer& L, const Item* const* list, size_t count, const Xform* X) {
    constexpr size_t kBatch = 96;  // limita a memória das máscaras guardadas
    for (size_t from = 0; from < count; from += kBatch) {
        const size_t n = std::min(kBatch, count - from);
        std::vector<Prepared> ready(n);
        pool::parallelFor(n, [&](size_t i) { ready[i] = prepareItem(*list[from + i], L.width(), L.height(), X); });
        pool::parallelFor(static_cast<size_t>(L.tileRows()), [&](size_t row) {
            const int y0 = static_cast<int>(row) * canvas::kTile, y1 = std::min(L.height(), y0 + canvas::kTile);
            for (const Prepared& p : ready) paintRows(L, p, y0, y1);
        });
    }
}

/** Pinta os itens escolhidos por [want]. Cada conjunto pinta-se à parte: as suas borrachas não tocam no resto. */
template <class Want>
inline void paintItems(canvas::Layer& L, const std::vector<Item>& items, const Xform* X, Want want) {
    std::vector<const Item*> list;
    list.reserve(items.size());
    for (const Item& it : items) if (want(it)) list.push_back(&it);
    for (size_t from = 0, to; from < list.size(); from = to) {
        const uint32_t set = list[from]->set;
        bool ink = false;
        for (to = from; to < list.size() && list[to]->set == set; ++to) ink = ink || !erases(*list[to]);
        if (!set) { paintList(L, list.data() + from, to - from, X); continue; }
        if (!ink) continue;
        canvas::Layer apart(L.width(), L.height());
        paintList(apart, list.data() + from, to - from, X);
        pool::parallelFor(static_cast<size_t>(L.tileRows()), [&](size_t row) { L.compositeOverRows(apart, static_cast<int>(row), static_cast<int>(row) + 1); });
    }
}

/** Os itens pintáveis de um desenho, lidos uma vez (traços convertidos, preenchimentos e imagens descodificados). */
inline bool loadDrawing(pstore::Project& P, int64_t drawingId, std::vector<Item>* items, bool taperEnds = true) {
    auto d = P.doc.drawings.find(drawingId);
    if (d == P.doc.drawings.end()) return false;
    const size_t n = d->second.strokes.size();
    items->clear();
    items->reserve(n);
    for (size_t i = 0; i < n; ++i) {
        Item it;
        if (itemAt(P, drawingId, i, taperEnds, &it)) items->push_back(std::move(it));
    }
    return true;
}

/** Pinta os itens de um desenho em [L] (vazia). */
inline void paintLoaded(canvas::Layer& L, const std::vector<Item>& items, const Xform* X = nullptr) {
    bool anyFill = false;
    for (const Item& it : items) if (!it.isImage && render::isFill(it.el)) { anyFill = true; break; }
    if (!anyFill) {
        paintItems(L, items, X, [](const Item&) { return true; });
        return;
    }
    canvas::Layer fills(L.width(), L.height()), ink(L.width(), L.height());
    paintItems(fills, items, X, [](const Item& it) { return !it.isImage && (render::isFill(it.el) || render::isErase(it.el)); });
    paintItems(ink, items, X, [](const Item& it) { return it.isImage || !render::isFill(it.el); });
    pool::parallelFor(static_cast<size_t>(L.tileRows()), [&](size_t row) {
        L.compositeOverRows(fills, static_cast<int>(row), static_cast<int>(row) + 1);
        L.compositeOverRows(ink, static_cast<int>(row), static_cast<int>(row) + 1);
    });
}

/** Pinta o desenho [drawingId] em [L] (vazia). false se o desenho não existe. */
inline bool paintDrawing(pstore::Project& P, int64_t drawingId, canvas::Layer& L, bool taperEnds = true, const Xform* X = nullptr) {
    std::vector<Item> items;
    if (!loadDrawing(P, drawingId, &items, taperEnds)) return false;
    paintLoaded(L, items, X);
    return true;
}

/** Compõe frames de um projeto em disco: o que a app pede a cada frame (e o que a exportação e as miniaturas usam). */
class DocRenderer {
public:
    /** Com [view], [w] x [h] é o ecrã e os desenhos pintam-se já transformados (quem a muda chama [viewChanged]). */
    DocRenderer(pstore::Project* project, int w, int h, size_t cacheBudget = size_t{256} << 20, const Xform* view = nullptr)
        : P_(project), view_(view), comp_(w, h, cacheBudget) {}

    /** Compõe o frame; devolve o retângulo de píxeis que mudou (vazio se nada mudou). */
    canvas::Rect render(int64_t frame) {
        return comp_.compose(P_->doc, frame, [this](int64_t id, canvas::Layer& L) { return paint(id, L); });
    }
    /** O desenho foi editado. */
    void drawingChanged(int64_t id) {
        items_.erase(id);
        comp_.invalidateDrawing(id);
    }
    /** Os traços mudaram só de lugar (o laço): os itens já lidos servem. */
    void strokesPlaced(int64_t id) {
        auto it = items_.find(id);
        const auto d = P_->doc.drawings.find(id);
        if (it != items_.end() && d != P_->doc.drawings.end())
            for (Item& i : it->second) i.place = d->second.strokes[i.stroke].place;
        comp_.invalidateDrawing(id);
    }
    /** Mostra os traços [picked] (por ordem) mudados por [move], sem mexer no documento, até [strokesPlaced]. */
    void lift(int64_t id, const std::vector<size_t>& picked, const Xform& move) {
        auto it = load(id);
        const auto d = P_->doc.drawings.find(id);
        if (it == items_.end() || d == P_->doc.drawings.end()) return;
        for (Item& i : it->second)
            if (std::binary_search(picked.begin(), picked.end(), i.stroke)) i.place = move.after(d->second.strokes[i.stroke].place);
        comp_.invalidateDrawing(id);
    }
    /** Os traços do fim do desenho (a partir de [newSize]) foram tirados. */
    void strokesTruncated(int64_t id, size_t newSize) {
        items_.erase(id);
        if (!comp_.unpatchDrawing(id, newSize)) comp_.invalidateDrawing(id);
    }
    /** Traços [first, first+count) foram acrescentados no fim do desenho: pinta só esses por cima da cache (se existir). */
    void strokesAppended(int64_t id, size_t first, size_t count) {
        items_.erase(id);
        // Com preenchimentos, o desenho pinta-os por baixo da tinta (ver paintDrawing): acrescentar não é só pintar por cima.
        auto d = P_->doc.drawings.find(id);
        if (d == P_->doc.drawings.end()) { comp_.invalidateDrawing(id); return; }
        for (size_t i = 0; i < d->second.strokes.size(); ++i)
            if (d->second.strokes[i].fillBlob >= 0 || (i >= first && (d->second.strokes[i].set || !d->second.strokes[i].cuts.empty()))) { comp_.invalidateDrawing(id); return; }
        comp_.patchDrawing(id, first, [&](canvas::Layer& L) {
            for (size_t i = first; i < first + count; ++i) {
                Item it;
                if (itemAt(*P_, id, i, true, &it)) paintItem(L, it, view_);
            }
        });
    }
    /** A vista mudou: tudo o que estava pintado deixa de servir. */
    void viewChanged() { comp_.cache.clear(); comp_.invalidateAll(); }
    dcomp::Compositor& compositor() { return comp_; }
    const std::vector<uint8_t>& pixels() const { return comp_.pixels(); }

private:
    /** Pinta um desenho: os itens leem-se do documento só na primeira vez e ficam guardados até ele mudar (o zoom não relê nada). */
    bool paint(int64_t id, canvas::Layer& L) {
        const auto it = load(id);
        if (it == items_.end()) return false;
        paintLoaded(L, it->second, view_);
        return true;
    }
    std::map<int64_t, std::vector<Item>>::iterator load(int64_t id) {
        const auto it = items_.find(id);
        if (it != items_.end()) return it;
        std::vector<Item> items;
        return loadDrawing(*P_, id, &items) ? items_.emplace(id, std::move(items)).first : items_.end();
    }

    std::map<int64_t, std::vector<Item>> items_;
    pstore::Project* P_;
    const Xform* view_;
    dcomp::Compositor comp_;
};

}  // namespace studio::dpaint
