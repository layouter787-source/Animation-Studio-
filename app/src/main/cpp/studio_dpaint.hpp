// Pinta um desenho do documento em disco (traços, preenchimentos do balde, imagens) numa camada de tiles, e liga isso à composição
// (studio_dcomp.hpp): o "pintor" que o Compositor chama quando um desenho ainda não está em cache.
//
// Mesmas regras do desenho do editor:
//  - sem preenchimentos, os elementos pintam-se pela ordem, direto na camada;
//  - com preenchimentos, dois grupos isolados: primeiro os preenchimentos (e as borrachas), depois a tinta, as borrachas e as
//    imagens, que ficam por cima. A tinta "só dentro" pinta-se nos dois (só pega no que cada um já tem) e a "por trás" fica no
//    fundo do primeiro: as contas dão exatamente o mesmo que pintá-las no desenho inteiro, como se veem enquanto se desenha.
#pragma once
#include <algorithm>
#include <cstdint>
#include <map>
#include <functional>
#include <memory>
#include <vector>

#include "studio_flex.hpp"
#include "studio_brushspec.hpp"
#include "studio_canvas.hpp"
#include "studio_cut.hpp"
#include "studio_dcomp.hpp"
#include "studio_image.hpp"
#include "studio_photo.hpp"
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
    int64_t blob = -1;  // a imagem no ficheiro do projeto
    bool waiting = false;  // a imagem ainda não se abriu: [img] só tem o tamanho que ela diz ter
    std::shared_ptr<const std::vector<uint8_t>> packed;  // o ficheiro dela, para quem a abrir depois
    size_t stroke = 0;  // o traço do documento de onde veio
    Xform place;        // onde o laço o pôs (pdoc::Stroke::place)
    uint32_t set = 0;   // o conjunto a que pertence (pdoc::Stroke::set)
    std::vector<std::shared_ptr<const pdoc::Cut>> cuts;  // os recortes do laço (pdoc::Stroke::cuts)
    uint64_t uid = 0;

    /** Como se vê: o lugar do item e depois a vista [X] (nula = a folha). */
    Xform seen(const Xform* X) const { return X ? place.identity() ? *X : X->after(place) : place; }
};

/**
 * Como se abre uma imagem ([it->blob], [file]): quem já a tem põe em it->img o tamanho, com ou sem píxeis; quem a abre depois marca
 * it->waiting. false = não se consegue. Sem isto abre-se logo.
 */
using Known = std::function<bool(const std::vector<uint8_t>& file, Item* it)>;
/** Quem só quer saber que é uma imagem. */
inline bool sizeOnly(const std::vector<uint8_t>&, Item* it) { return it->waiting = true; }

/** A imagem do item passa a ter w x h píxeis: ocupa o mesmo lugar na folha. */
inline void resizeImage(Item* it, int w, int h) {
    const float kx = static_cast<float>(it->img.w) / std::max(1, w), ky = static_cast<float>(it->img.h) / std::max(1, h);
    it->m.a *= kx; it->m.b *= kx; it->m.c *= ky; it->m.d *= ky;
    it->img.w = w; it->img.h = h;
}

inline bool imageOf(const pstore::StrokeOut& so, Item* it, const Known& known = {}) {
    it->blob = so.s.imageBlob;
    if (known ? !known(so.image.png, it) : !photo::open(so.image.png.data(), so.image.png.size(), &it->img)) return false;
    it->isImage = true;
    it->m.a = so.image.m[0]; it->m.b = so.image.m[1]; it->m.c = so.image.m[2];
    it->m.d = so.image.m[3]; it->m.tx = so.image.m[4]; it->m.ty = so.image.m[5];
    // uma fotografia enorme abre-se mais pequena: o lugar na folha é o mesmo
    const int w = it->waiting ? so.image.w : it->img.w, h = it->waiting ? so.image.h : it->img.h;
    if (so.image.w > 0 && so.image.h > 0) { it->img.w = so.image.w; it->img.h = so.image.h; }
    resizeImage(it, w, h);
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
    info.tune = s.tune;
    stroke::Spec S;
    if (!brushspec::make(info, pts, taperEnds, live, &S)) return false;
    out->place = s.place;
    out->cuts = s.cuts;
    render::Element& e = out->el;
    e = render::Element{};
    e.kind = render::Element::INK;
    e.spec = S;
    e.pts = std::move(pts);
    return true;
}

/** Lê o traço [i] do desenho e converte-o. false se o traço não é desenhável (pincel antigo, imagem ilegível). */
inline bool itemAt(pstore::Project& P, int64_t drawingId, size_t i, bool taperEnds, Item* out, const Known& known = {}) {
    pstore::StrokeOut so;
    if (!P.strokeAt(drawingId, i, &so)) return false;
    if (so.s.mode == kGapCloser) return false;  // fecho de falhas: só existe para o balde, nunca se vê
    out->stroke = i;
    out->place = so.s.place;
    out->set = so.s.set;
    out->cuts = so.s.cuts;
    out->uid = so.s.uid;
    if (so.hasImage) return imageOf(so, out, known);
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
    enum Kind { NONE, SHAPE, MASK, FILL_VIEW, IMAGE, PIXELS } kind = NONE;
    const Item* it = nullptr;
    Xform view;             // a vista com o lugar do item
    raster::Shape shape;    // tinta lisa: arestas do contorno no ecrã
    bool twice = false;     // borracha cheia: passa duas vezes (tira o fio de anti-aliasing)
    raster::Mask mask;      // pincéis com textura e preenchimentos à resolução da folha
    render::FillView fill;
    image::Ready img;
    std::vector<uint8_t> rgba;     // PIXELS: uma imagem já no sítio, na caixa de [mask]
    std::vector<cut::Trim> trims;  // os recortes, no ecrã
    int y0 = 0, y1 = 0;     // linhas que toca
};

inline canvas::Layer::Op inkOp(const stroke::Spec& S) {
    return S.erase ? canvas::Layer::ERASE : S.mode == stroke::ATOP ? canvas::Layer::ATOP : S.mode == stroke::UNDER ? canvas::Layer::UNDER : canvas::Layer::OVER;
}

/**
 * O que está esticado ou em perspetiva e não é um contorno: pinta-se direito, num quadro à parte com o tamanho com que se vê, e cada píxel do
 * ecrã vai lá buscar o seu. Só na CPU (miniaturas, capas); a GPU leva os pontos.
 */
inline Prepared prepareItem(const Item& it, int W, int H, const Xform* X);
inline Prepared prepareBent(const Item& it, int W, int H, const Xform& V) {
    Prepared p;
    p.it = &it;
    p.view = V;
    // que parte do quadro direito se vê: a do ecrã levada para lá, e a do próprio item
    const Bend back = V.bend.inverse();
    float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
    const Xform flat = V.straight();
    const auto add = [&](float x, float y) { flat.apply(x, y, &x, &y); x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); };
    float room = 4.f;
    if (it.isImage) for (int i = 0; i < 4; ++i) {
        const float u = i & 1 ? static_cast<float>(it.img.w) : 0.f, v = i & 2 ? static_cast<float>(it.img.h) : 0.f;
        add(it.m.a * u + it.m.c * v + it.m.tx, it.m.b * u + it.m.d * v + it.m.ty);
    } else if (it.el.kind == render::Element::INK) {
        for (const auto& q : it.el.pts) add(q.x, q.y);
        room += (it.el.spec.width + it.el.spec.eraserBleed) * flat.scale * stroke::reachOf(it.el.spec);
    } else for (int i = 0; i < 4; ++i) add((it.el.fill.x + (i & 1 ? it.el.fill.w : 0)) * it.el.fill.unit, (it.el.fill.y + (i & 2 ? it.el.fill.h : 0)) * it.el.fill.unit);
    if (x1 < x0) return p;
    x0 -= room; y0 -= room; x1 += room; y1 += room;
    float sx0 = 1e30f, sy0 = 1e30f, sx1 = -1e30f, sy1 = -1e30f;  // a caixa dele no ecrã
    for (int i = 0; i < 4; ++i) { float x, y; V.bend.apply(i & 1 ? x1 : x0, i & 2 ? y1 : y0, &x, &y); sx0 = std::min(sx0, x); sx1 = std::max(sx1, x); sy0 = std::min(sy0, y); sy1 = std::max(sy1, y); }
    const auto in = [](float v, int hi) { return static_cast<int>(std::min(static_cast<float>(hi), std::max(0.f, v))); };
    const int ax = in(std::floor(sx0), W), ay = in(std::floor(sy0), H), bx = in(std::ceil(sx1), W), by = in(std::ceil(sy1), H);
    if (bx <= ax || by <= ay) return p;
    bool near = true;  // o ecrã todo do lado de cá do horizonte: basta a parte que se vê
    float vx0 = 1e30f, vy0 = 1e30f, vx1 = -1e30f, vy1 = -1e30f;
    for (int i = 0; i < 4; ++i) {
        const float x = static_cast<float>(i & 1 ? bx : ax), y = static_cast<float>(i & 2 ? by : ay);
        near = near && back.m[6] * x + back.m[7] * y + back.m[8] > 1e-5f;
        float u, v;
        back.apply(x, y, &u, &v);
        vx0 = std::min(vx0, u); vx1 = std::max(vx1, u); vy0 = std::min(vy0, v); vy1 = std::max(vy1, v);
    }
    if (near) { x0 = std::max(x0, vx0 - 2.f); y0 = std::max(y0, vy0 - 2.f); x1 = std::min(x1, vx1 + 2.f); y1 = std::min(y1, vy1 + 2.f); }
    if (x1 - x0 < 1.f || y1 - y0 < 1.f) return p;
    // com o dobro do detalhe, quando cabe, para o lado que cresceu não ficar mole
    const float k = std::min(2.f, 3000.f / std::max(x1 - x0, y1 - y0));
    Xform zoom; zoom.scale = k; zoom.ox = -std::floor(x0 * k); zoom.oy = -std::floor(y0 * k);
    const Xform at = zoom.after(flat);
    const int w = static_cast<int>(std::ceil((x1 - x0) * k)) + 2, h = static_cast<int>(std::ceil((y1 - y0) * k)) + 2;
    Item direct = it;
    direct.place = Xform{};
    direct.cuts.clear();
    Prepared q = prepareItem(direct, w, h, &at);
    if (q.kind == Prepared::NONE) return p;
    const bool image = q.kind == Prepared::IMAGE;
    std::vector<uint8_t> src;
    int qx = q.mask.x0, qy = q.mask.y0, qw = q.mask.w, qh = q.mask.h;
    if (image) { src = image::rows(q.img, q.y0, q.y1); qx = q.img.x0; qy = q.y0; qw = q.img.x1 - qx; qh = q.y1 - qy; }
    else if (q.kind == Prepared::FILL_VIEW) { q.mask = render::fillViewCover(direct.el, q.fill, q.view, q.y0, q.y1); qx = q.mask.x0; qy = q.mask.y0; qw = q.mask.w; qh = q.mask.h; }
    if (qw <= 0 || qh <= 0) return p;
    p.kind = image ? Prepared::PIXELS : Prepared::MASK;
    p.mask.x0 = ax; p.mask.y0 = ay; p.mask.w = bx - ax; p.mask.h = by - ay;
    p.y0 = ay; p.y1 = by;
    const size_t n = static_cast<size_t>(bx - ax) * (by - ay);
    const bool toned = !q.mask.tone.empty();
    if (image) p.rgba.assign(n * 4, 0); else p.mask.cov.assign(n, 0);
    if (toned) p.mask.tone.assign(n, 0);
    constexpr int kSub = 3;
    for (int y = ay; y < by; ++y)
        for (int x = ax; x < bx; ++x) {
            int sum[4] = {0, 0, 0, 0}, tones = 0;
            for (int s = 0; s < kSub * kSub; ++s) {
                const float px = x + (s % kSub + 0.5f) / kSub, py = y + (s / kSub + 0.5f) / kSub;
                if (back.m[6] * px + back.m[7] * py + back.m[8] <= 0.f) continue;
                float u, v;
                back.apply(px, py, &u, &v);
                zoom.apply(u, v, &u, &v);
                const int c = static_cast<int>(std::floor(u)) - qx, r = static_cast<int>(std::floor(v)) - qy;
                if (c < 0 || r < 0 || c >= qw || r >= qh) continue;
                const size_t o = static_cast<size_t>(r) * qw + c;
                if (image) { const int a = src[o * 4 + 3]; for (int j = 0; j < 3; ++j) sum[j] += src[o * 4 + j] * a; sum[3] += a; }
                else { const int a = q.mask.cov[o]; sum[3] += a; if (toned) tones += q.mask.tone[o] * a; }
            }
            if (!sum[3]) continue;
            const size_t o = static_cast<size_t>(y - ay) * (bx - ax) + (x - ax);
            const uint8_t a = static_cast<uint8_t>((sum[3] + kSub * kSub / 2) / (kSub * kSub));
            if (image) { for (int j = 0; j < 3; ++j) p.rgba[o * 4 + j] = static_cast<uint8_t>(sum[j] / sum[3]); p.rgba[o * 4 + 3] = a; }
            else { p.mask.cov[o] = a; if (toned) p.mask.tone[o] = static_cast<uint8_t>(tones / sum[3]); }
        }
    p.trims = cut::trims(it.cuts, V, W, H);
    return p;
}

inline Prepared prepareItem(const Item& it, int W, int H, const Xform* X) {
    Prepared p;
    p.it = &it;
    p.view = it.seen(X);
    if (p.view.bent && (it.isImage || it.el.kind != render::Element::INK || !stroke::isFlat(it.el.spec))) return prepareBent(it, W, H, p.view);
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

/** Pinta as linhas [from, to) de um item preparado e diz o que mudou. [from] e [to] são limites de tiles: faixas diferentes não se tocam. */
inline canvas::Rect paintRows(canvas::Layer& L, const Prepared& p, int from, int to) {
    if (p.kind == Prepared::NONE || p.y1 <= from || p.y0 >= to) return {};
    const Item& it = *p.it;
    if (p.kind == Prepared::SHAPE) {
        raster::Mask m = raster::cover(p.shape, from, to);
        if (m.empty()) return {};
        const stroke::Spec& S = it.el.spec;
        if (p.twice)
            for (auto& v : m.cov) v = static_cast<uint8_t>(255 - ((255 - v) * (255 - v) + 127) / 255);
        cut::apply(p.trims, m.x0, m.y0, m.w, m.h, m.cov.data());
        return L.blendCoverageTiles(m.x0, m.y0, m.w, m.h, m.cov.data(), S.rgb, S.alpha, inkOp(S));
    } else if (p.kind == Prepared::MASK) {
        const int a = std::max(from, p.y0), b = std::min(to, p.y1);
        const uint8_t* cov = p.mask.cov.data() + static_cast<size_t>(a - p.mask.y0) * p.mask.w;
        std::vector<uint8_t> left;
        if (!p.trims.empty()) {
            left.assign(cov, cov + static_cast<size_t>(b - a) * p.mask.w);
            cut::apply(p.trims, p.mask.x0, a, p.mask.w, b - a, left.data());
            cov = left.data();
        }
        if (it.el.kind == render::Element::INK) return L.blendCoverageTiles(p.mask.x0, a, p.mask.w, b - a, cov, it.el.spec.rgb, it.el.spec.alpha, inkOp(it.el.spec), stroke::dyeOf(it.el.spec, p.mask, static_cast<size_t>(a - p.mask.y0) * p.mask.w));
        else return L.blendCoverageTiles(p.mask.x0, a, p.mask.w, b - a, cov, it.el.rgb, it.el.alpha, render::fillOp(it.el));
    } else if (p.kind == Prepared::FILL_VIEW) {
        raster::Mask m = render::fillViewCover(it.el, p.fill, p.view, from, to);
        if (m.empty()) return {};
        cut::apply(p.trims, m.x0, m.y0, m.w, m.h, m.cov.data());
        return L.blendCoverageTiles(m.x0, m.y0, m.w, m.h, m.cov.data(), it.el.rgb, it.el.alpha, render::fillOp(it.el));
    } else if (p.kind == Prepared::PIXELS) {
        const int a = std::max(from, p.y0), b = std::min(to, p.y1);
        const auto line = [&](int y) { return p.rgba.begin() + static_cast<long>(y - p.y0) * p.mask.w * 4; };
        std::vector<uint8_t> px(line(a), line(b));
        cut::applyAlpha(p.trims, p.mask.x0, a, p.mask.w, b - a, px.data());
        return L.blendPixelsTiles(p.mask.x0, a, p.mask.w, b - a, px.data(), 1.f, canvas::Layer::OVER);
    } else {
        const int a = std::max(from, p.y0), b = std::min(to, p.y1);
        std::vector<uint8_t> px = image::rows(p.img, a, b);
        cut::applyAlpha(p.trims, p.img.x0, a, p.img.x1 - p.img.x0, b - a, px.data());
        return L.blendPixelsTiles(p.img.x0, a, p.img.x1 - p.img.x0, b - a, px.data(), 1.f, canvas::Layer::OVER);
    }
    return {};
}

/** Pinta um item; com [X], diretamente à resolução do ecrã. É o caminho de um só traço (o traço em curso, o balde). */
inline void paintItem(canvas::Layer& L, const Item& it, const Xform* X = nullptr) {
    if (!it.cuts.empty() || it.seen(X).bent) { L.markDirty(paintRows(L, prepareItem(it, L.width(), L.height(), X), 0, L.height())); return; }
    const Xform V = it.seen(X);
    if (!it.isImage) { render::paint(L, it.el, X || !V.identity() ? &V : nullptr); return; }
    image::draw(L, it.img.rgba.data(), it.img.w, it.img.h, imageMatrix(it, V));
}

/** Uma borracha (ou tinta do balde que apaga). */
inline bool erases(const Item& it) { return !it.isImage && render::isErase(it.el); }
inline canvas::Layer::Op opOf(const Item& it) {
    return it.isImage ? canvas::Layer::OVER : it.el.kind == render::Element::INK ? inkOp(it.el.spec) : render::fillOp(it.el);
}
/** Num desenho com baldes, em que grupos se pinta: o de baixo (os baldes) e o de cima (a tinta). */
inline bool below(const Item& it) { return (!it.isImage && render::isFill(it.el)) || opOf(it) != canvas::Layer::OVER; }
inline bool above(const Item& it) { return it.isImage || (!render::isFill(it.el) && opOf(it) != canvas::Layer::UNDER); }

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
    paintItems(fills, items, X, below);
    paintItems(ink, items, X, above);
    pool::parallelFor(static_cast<size_t>(L.tileRows()), [&](size_t row) {
        L.compositeOverRows(fills, static_cast<int>(row), static_cast<int>(row) + 1);
        L.compositeOverRows(ink, static_cast<int>(row), static_cast<int>(row) + 1);
    });
}

/** A caixa, na folha, do que há em [items] (com folga: o que a tinta espalha à volta do risco). false = nada. */
inline bool boundsOf(const std::vector<Item>& items, float box[4]) {
    box[0] = box[1] = 1e30f; box[2] = box[3] = -1e30f;
    const auto add = [&](const Xform& at, float x0, float y0, float x1, float y1) {
        for (int i = 0; i < 4; ++i) {
            float x, y;
            at.apply(i & 1 ? x1 : x0, i & 2 ? y1 : y0, &x, &y);
            box[0] = std::min(box[0], x); box[1] = std::min(box[1], y); box[2] = std::max(box[2], x); box[3] = std::max(box[3], y);
        }
    };
    for (const Item& it : items) {
        if (it.isImage) {
            const float w = static_cast<float>(it.img.w), h = static_cast<float>(it.img.h);
            for (int i = 0; i < 4; ++i) { const float x = i & 1 ? w : 0.f, y = i & 2 ? h : 0.f, u = it.m.a * x + it.m.c * y + it.m.tx, v = it.m.b * x + it.m.d * y + it.m.ty; add(it.place, u, v, u, v); }
        } else if (it.el.kind == render::Element::INK) {
            if (it.el.pts.empty()) continue;
            float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f, more = it.el.spec.width * 2.f + 8.f;
            for (const auto& p : it.el.pts) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); y0 = std::min(y0, p.y); y1 = std::max(y1, p.y); }
            if (it.el.spec.kind == stroke::SHAPES && shapes::scattered(it.el.spec.tip)) for (const shapes::Cast& c : stroke::shapeCasts(it.el.spec, it.el.pts)) more = std::max(more, c.reach() + it.el.spec.width);
            add(it.place, x0 - more, y0 - more, x1 + more, y1 + more);
        } else {
            const auto& f = it.el.fill;
            add(it.place, static_cast<float>(f.x) * f.unit, static_cast<float>(f.y) * f.unit, static_cast<float>(f.x + f.w) * f.unit, static_cast<float>(f.y + f.h) * f.unit);
        }
    }
    return box[2] > box[0] && box[3] > box[1];
}

/** O mesmo que [paintLoaded] com os ossos a dobrar o desenho (studio_flex.hpp). */
inline void paintPosed(canvas::Layer& L, const std::vector<Item>& items, const Xform* X, const bones::Ref& skin) {
    if (!skin) { paintLoaded(L, items, X); return; }
    float box[4];
    if (!boundsOf(items, box)) return;
    const int w = L.width(), h = L.height();
    for (const flex::Page& page : flex::pages(*skin, X ? *X : Xform{}, box, w, h)) {
        std::vector<uint8_t> px(static_cast<size_t>(w) * static_cast<size_t>(h) * 4, 0);
        for (const flex::Look& k : page.looks) {
            canvas::Layer one(w, h);
            paintLoaded(one, items, &k.view);
            for (int y = k.y0; y < k.y1; ++y) for (int x = k.x0; x < k.x1; ++x)
                if (const canvas::Tile* t = one.tile(x / canvas::kTile, y / canvas::kTile)) std::memcpy(&px[(static_cast<size_t>(y) * w + x) * 4], t->data() + ((y % canvas::kTile) * canvas::kTile + x % canvas::kTile) * 4, 4);
        }
        const auto at = [&](int x, int y) { return &px[(static_cast<size_t>(std::max(0, std::min(h - 1, y))) * w + std::max(0, std::min(w - 1, x))) * 4]; };
        for (size_t i = 0; i + 11 < page.tri.size(); i += 12) {
            const float *a = &page.tri[i], *b = a + 4, *c = a + 8;
            const double area = (static_cast<double>(b[0]) - a[0]) * (static_cast<double>(c[1]) - a[1]) - (static_cast<double>(b[1]) - a[1]) * (static_cast<double>(c[0]) - a[0]);
            if (area == 0.) continue;
            if (area < 0.) std::swap(b, c);
            // um píxel no meio de dois triângulos é só de um: numa beira conta a de cima ou a da esquerda
            const auto side = [](const float* p, const float* q, double x, double y) { return (static_cast<double>(q[0]) - p[0]) * (y - p[1]) - (static_cast<double>(q[1]) - p[1]) * (x - p[0]); };
            const auto owns = [](const float* p, const float* q, double e) { return e > 0. || (e == 0. && (p[1] > q[1] || (p[1] == q[1] && p[0] < q[0]))); };
            const int x0 = std::max(0, static_cast<int>(std::floor(std::min({a[0], b[0], c[0]})))), x1 = std::min(w - 1, static_cast<int>(std::ceil(std::max({a[0], b[0], c[0]}))));
            const int y0 = std::max(0, static_cast<int>(std::floor(std::min({a[1], b[1], c[1]})))), y1 = std::min(h - 1, static_cast<int>(std::ceil(std::max({a[1], b[1], c[1]}))));
            for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) {
                const double e0 = side(b, c, x + 0.5, y + 0.5), e1 = side(c, a, x + 0.5, y + 0.5), e2 = side(a, b, x + 0.5, y + 0.5);
                if (!owns(b, c, e0) || !owns(c, a, e1) || !owns(a, b, e2)) continue;
                const double k = 1. / std::fabs(area);
                const float u = static_cast<float>((e0 * a[2] + e1 * b[2] + e2 * c[2]) * k) - 0.5f, v = static_cast<float>((e0 * a[3] + e1 * b[3] + e2 * c[3]) * k) - 0.5f;
                const int iu = static_cast<int>(std::floor(u)), iv = static_cast<int>(std::floor(v));
                const float fu = u - static_cast<float>(iu), fv = v - static_cast<float>(iv);
                const uint8_t *p = at(iu, iv), *q = at(iu + 1, iv), *r = at(iu, iv + 1), *s = at(iu + 1, iv + 1);
                uint8_t o[4];
                for (int n = 0; n < 4; ++n) o[n] = static_cast<uint8_t>((p[n] * (1.f - fu) + q[n] * fu) * (1.f - fv) + (r[n] * (1.f - fu) + s[n] * fu) * fv + 0.5f);
                L.over(x, y, o);
            }
        }
    }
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
        // cada camada vê-se de onde está neste frame, e os fantasmas dela também: um desenho pintado noutro sítio pinta-se de novo
        for (const pdoc::Layer& l : P_->doc.layers) {
            const Seen to{motion::xformAt(l.move, frame), l.id == resting || resting == kAll ? nullptr : P_->doc.skinOf(l, static_cast<float>(frame))};
            for (const int64_t id : l.drawingIds) {
                const auto was = moved_.find(id);
                if (was == moved_.end() ? to.plain() : was->second == to) continue;
                if (to.plain()) moved_.erase(was); else moved_[id] = to;
                comp_.invalidateDrawing(id);
            }
        }
        return comp_.compose(P_->doc, frame, [this](int64_t id, canvas::Layer& L) { return paint(id, L); });
    }
    static constexpr int64_t kAll = -2;
    int64_t resting = -1;  // a camada que se vê sem os ossos a dobrarem (está-se a desenhar nela); kAll = todas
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
        if (posed(id) || !comp_.unpatchDrawing(id, newSize)) comp_.invalidateDrawing(id);
    }
    /** Traços [first, first+count) foram acrescentados no fim do desenho: pinta só esses por cima da cache (se existir). */
    void strokesAppended(int64_t id, size_t first, size_t count) {
        items_.erase(id);
        // Com preenchimentos, o desenho pinta-os por baixo da tinta (ver paintDrawing): acrescentar não é só pintar por cima.
        auto d = P_->doc.drawings.find(id);
        if (d == P_->doc.drawings.end() || posed(id)) { comp_.invalidateDrawing(id); return; }
        for (size_t i = 0; i < d->second.strokes.size(); ++i)
            if (d->second.strokes[i].fillBlob >= 0 || (i >= first && (d->second.strokes[i].set || !d->second.strokes[i].cuts.empty()))) { comp_.invalidateDrawing(id); return; }
        Xform v;
        comp_.patchDrawing(id, first, [&](canvas::Layer& L) {
            for (size_t i = first; i < first + count; ++i) {
                Item it;
                if (itemAt(*P_, id, i, true, &it)) paintItem(L, it, seen(id, &v));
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
        Xform v;
        const auto m = moved_.find(id);
        paintPosed(L, it->second, seen(id, &v), m == moved_.end() ? nullptr : m->second.pose);
        return true;
    }
    /** Por onde se vê o desenho [id]: a vista e o movimento da camada dele ([v] é onde se faz a conta). */
    const Xform* seen(int64_t id, Xform* v) const {
        const auto m = moved_.find(id);
        if (m == moved_.end()) return view_;
        *v = view_ ? view_->after(m->second.at) : m->second.at;
        return v;
    }
    std::map<int64_t, std::vector<Item>>::iterator load(int64_t id) {
        const auto it = items_.find(id);
        if (it != items_.end()) return it;
        std::vector<Item> items;
        return loadDrawing(*P_, id, &items) ? items_.emplace(id, std::move(items)).first : items_.end();
    }

    std::map<int64_t, std::vector<Item>> items_;
    /** Onde está um desenho, e como está dobrado. */
    struct Seen {
        Xform at;
        bones::Ref pose;
        bool plain() const { return at.identity() && !pose; }
        bool operator==(const Seen& o) const { return at == o.at && bones::same(pose, o.pose); }
    };
    bool posed(int64_t id) const { const auto m = moved_.find(id); return m != moved_.end() && m->second.pose; }
    std::map<int64_t, Seen> moved_;  // os das camadas que andam ou que os ossos dobram
    pstore::Project* P_;
    const Xform* view_;
    dcomp::Compositor comp_;
};

}  // namespace studio::dpaint
