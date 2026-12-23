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
#include <atomic>
#include <memory>
#include <thread>
#include <vector>

#include "studio_brushspec.hpp"
#include "studio_canvas.hpp"
#include "studio_dcomp.hpp"
#include "studio_image.hpp"
#include "studio_png.hpp"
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

/** Pinta um item; com [X], diretamente à resolução do ecrã. */
inline void paintItem(canvas::Layer& L, const Item& it, const Xform* X = nullptr) {
    if (!it.isImage) { render::paint(L, it.el, X); return; }
    image::Affine m = it.m;
    if (X) {
        const float c = std::cos(X->angle) * X->scale, s = std::sin(X->angle) * X->scale;
        m.a = c * it.m.a - s * it.m.b; m.b = s * it.m.a + c * it.m.b;
        m.c = c * it.m.c - s * it.m.d; m.d = s * it.m.c + c * it.m.d;
        X->apply(it.m.tx, it.m.ty, &m.tx, &m.ty);
    }
    image::draw(L, it.img.rgba.data(), it.img.w, it.img.h, m);
}

/**
 * Pinta os itens escolhidos por [want], pela ordem. A forma de cada traço (a parte cara) calcula-se em vários núcleos,
 * em lotes para não gastar memória; a mistura na camada é sempre pela ordem, por isso o resultado é o mesmo.
 */
template <class Want>
inline void paintItems(canvas::Layer& L, const std::vector<Item>& items, const Xform* X, Want want) {
    std::vector<const Item*> list;
    list.reserve(items.size());
    for (const Item& it : items) if (want(it)) list.push_back(&it);
    const unsigned cores = std::max(1u, std::min(6u, std::thread::hardware_concurrency()));
    constexpr size_t kBatch = 48;
    for (size_t from = 0; from < list.size(); from += kBatch) {
        const size_t n = std::min(kBatch, list.size() - from);
        auto ink = [&](size_t i) { return !list[from + i]->isImage && list[from + i]->el.kind == render::Element::INK; };
        std::vector<raster::Mask> masks(n);
        std::atomic<size_t> next{0};
        auto work = [&]() {
            for (size_t i = next.fetch_add(1); i < n; i = next.fetch_add(1))
                if (ink(i)) masks[i] = stroke::prepare(list[from + i]->el.spec, list[from + i]->el.pts, L.width(), L.height(), X);
        };
        std::vector<std::thread> pool;
        for (unsigned t = 1; t < cores && n >= 8; ++t) pool.emplace_back(work);
        work();
        for (auto& th : pool) th.join();
        for (size_t i = 0; i < n; ++i) {
            if (ink(i)) stroke::blend(L, list[from + i]->el.spec, masks[i]);
            else paintItem(L, *list[from + i], X);
        }
    }
}

/** Pinta o desenho [drawingId] em [L] (vazia). false se o desenho não existe. */
inline bool paintDrawing(pstore::Project& P, int64_t drawingId, canvas::Layer& L, bool taperEnds = true, const Xform* X = nullptr) {
    auto d = P.doc.drawings.find(drawingId);
    if (d == P.doc.drawings.end()) return false;
    const size_t n = d->second.strokes.size();
    std::vector<Item> items;
    items.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        Item it;
        if (itemAt(P, drawingId, i, taperEnds, &it)) items.push_back(std::move(it));
    }
    bool anyFill = false;
    for (const Item& it : items) if (!it.isImage && render::isFill(it.el)) { anyFill = true; break; }
    if (!anyFill) {
        paintItems(L, items, X, [](const Item&) { return true; });
        return true;
    }
    canvas::Layer fills(L.width(), L.height()), ink(L.width(), L.height());
    paintItems(fills, items, X, [](const Item& it) { return !it.isImage && (render::isFill(it.el) || render::isErase(it.el)); });
    paintItems(ink, items, X, [](const Item& it) { return it.isImage || !render::isFill(it.el); });
    L.compositeOver(fills);
    L.compositeOver(ink);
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
        return comp_.compose(P_->doc, frame, [this](int64_t id, canvas::Layer& L) { return paintDrawing(*P_, id, L, true, view_); });
    }
    /** O desenho foi editado. */
    void drawingChanged(int64_t id) { comp_.invalidateDrawing(id); }
    /** Os traços do fim do desenho (a partir de [newSize]) foram tirados. */
    void strokesTruncated(int64_t id, size_t newSize) {
        if (!comp_.unpatchDrawing(id, newSize)) comp_.invalidateDrawing(id);
    }
    /** Traços [first, first+count) foram acrescentados no fim do desenho: pinta só esses por cima da cache (se existir). */
    void strokesAppended(int64_t id, size_t first, size_t count) {
        // Com preenchimentos, o desenho pinta-os por baixo da tinta (ver paintDrawing): acrescentar não é só pintar por cima.
        auto d = P_->doc.drawings.find(id);
        if (d == P_->doc.drawings.end()) { comp_.invalidateDrawing(id); return; }
        for (const pdoc::Stroke& s : d->second.strokes)
            if (s.fillBlob >= 0) { comp_.invalidateDrawing(id); return; }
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
    pstore::Project* P_;
    const Xform* view_;
    dcomp::Compositor comp_;
};

}  // namespace studio::dpaint
