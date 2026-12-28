// Balde de tinta sobre o documento: lê o desenho como o utilizador o vê (tinta, preenchimentos anteriores e linhas de fecho de falhas),
// calcula a região com o algoritmo de studio_fill.hpp (fecha frestas, enche por baixo das linhas) e acrescenta o preenchimento ao
// desenho pelo editor com histórico, por isso desfaz-se como qualquer traço.
//
// Linhas de fecho de falhas (como a ferramenta "Close Gap" do Harmony): traços de modo dpaint::kGapCloser. Nunca se veem, mas aqui
// valem como tinta e fecham uma fresta que nenhum fecho automático tapa. Desenham-se com os mesmos pontos e largura de um traço.
//
// Arrastar para preencher (como no Procreate Dreams): o dedo passa por várias regiões e cada uma é preenchida uma vez, num só passo
// de desfazer.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "studio_dedit.hpp"
#include "studio_dpaint.hpp"
#include "studio_fill.hpp"
#include "studio_fillaa.hpp"

namespace studio::dfill {

/** A folha do desenho como vista pelo balde: ARGB (não premultiplicado), W x H, com as linhas de fecho a valer como tinta preta. */
inline std::vector<uint32_t> flatten(pstore::Project& P, int64_t drawingId, int W, int H, bool inkOnly = false) {
    std::vector<uint32_t> out(static_cast<size_t>(W) * H, 0u);
    auto d = P.doc.drawings.find(drawingId);
    if (d == P.doc.drawings.end() || W < 1 || H < 1) return out;
    canvas::Layer L(W, H);
    if (!inkOnly) {
        dpaint::paintDrawing(P, drawingId, L);
    } else {  // só a tinta (sem preenchimentos nem imagens): o que é parede para quem arrasta
        for (size_t i = 0; i < d->second.strokes.size(); ++i) {
            dpaint::Item it;
            if (dpaint::itemAt(P, drawingId, i, true, &it, dpaint::sizeOnly) && !it.isImage && !render::isFill(it.el) && !render::isErase(it.el)) dpaint::paintItem(L, it);
        }
    }
    // linhas de fecho: tinta opaca, só para o balde
    for (const pdoc::Stroke& s : d->second.strokes) {
        if (s.mode != dpaint::kGapCloser || s.pts.size() < 1) continue;
        pdoc::Stroke c = s;
        c.mode = 0; c.erase = false; c.brush.clear(); c.color = 0xFF000000u; c.hardness = 1.f; c.taper = 0.f;
        c.tune.reset();
        c.fillBlob = c.imageBlob = -1;
        dpaint::Item it;
        if (dpaint::inkItem(c, false, &it)) dpaint::paintItem(L, it);
    }
    // Paredes da geometria: o eixo de cada traço de tinta marca os píxeis que atravessa (mesmo que a tinta renderizada ali tenha opacidade 0:
    // pontas afiladas, linhas de espessura 0,3, extremidades). Assim nenhuma linha, por mais fina que seja, deixa vãos. Uma borracha
    // de píxeis posterior abre a parede onde apagou (o utilizador abriu de propósito).
    std::vector<uint32_t> axis(static_cast<size_t>(W) * H, 0u);
    auto stamp = [&](int x, int y, uint32_t argb, float radius) {
        const int r = static_cast<int>(std::ceil(radius));
        for (int yy = std::max(0, y - r); yy <= std::min(H - 1, y + r); ++yy)
            for (int xx = std::max(0, x - r); xx <= std::min(W - 1, x + r); ++xx) {
                if (radius > 0.f) {
                    const float dx = xx - x, dy = yy - y;
                    if (dx * dx + dy * dy > radius * radius) continue;
                }
                axis[static_cast<size_t>(yy) * W + xx] = argb;
            }
    };
    // as paredes de um conjunto (o que o laço levou) fazem-se à parte: as borrachas dele não abrem as outras
    std::vector<uint32_t> rest;
    uint32_t set = 0;
    auto enter = [&](uint32_t next) {
        if (next == set) return;
        if (set) {
            for (size_t i = 0; i < axis.size(); ++i) if (axis[i]) rest[i] = axis[i];
            axis.swap(rest);
        }
        if (next) rest.assign(axis.size(), 0u), axis.swap(rest);
        set = next;
    };
    for (const pdoc::Stroke& s : d->second.strokes) {
        if (s.fillBlob >= 0 || s.imageBlob >= 0 || s.pts.empty()) continue;
        enter(s.set);
        const bool erase = s.erase && s.mode != dpaint::kGapCloser;
        if (s.mode == dpaint::kGapCloser) continue;  // já pintadas acima
        const uint32_t col = erase ? 0u : ((s.color & 0x00FFFFFFu) | 0x01000000u);
        for (std::vector<pdoc::Pt>& pts : cut::pieces(s)) {
        // no sítio mais fino: apagar de mais aqui abria uma falha na linha
        float thin = pdoc::widthOf(s);
        if (erase && s.place.bent) for (size_t i = 0; i < pts.size(); ++i) thin = std::min(thin, pdoc::widthAt(s, pts, i));
        const float rad = erase ? thin * 0.5f + 0.5f : 0.f;
        for (pdoc::Pt& p : pts) s.place.apply(p.x, p.y, &p.x, &p.y);
        float px = pts[0].x, py = pts[0].y;
        stamp(static_cast<int>(std::floor(px)), static_cast<int>(std::floor(py)), col, rad);
        for (size_t i = 1; i < pts.size(); ++i) {
            const float qx = pts[i].x, qy = pts[i].y;
            const float len = std::hypot(qx - px, qy - py);
            const int steps = std::max(1, static_cast<int>(std::ceil(len / 0.4f)));
            for (int t = 1; t <= steps; ++t) {
                const float u = static_cast<float>(t) / steps;
                stamp(static_cast<int>(std::floor(px + (qx - px) * u)), static_cast<int>(std::floor(py + (qy - py) * u)), col, rad);
            }
            px = qx; py = qy;
        }
        }
    }
    enter(0);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            uint8_t p[4];
            L.pixel(x, y, p);
            const int a = p[3];
            if (a == 0) {
                const uint32_t ax = axis[static_cast<size_t>(y) * W + x];
                if (ax) out[static_cast<size_t>(y) * W + x] = ax;  // opacidade 1: parede quase invisível
                continue;
            }
            const int r = std::min(255, (p[0] * 255 + a / 2) / a), g = std::min(255, (p[1] * 255 + a / 2) / a), b = std::min(255, (p[2] * 255 + a / 2) / a);
            out[static_cast<size_t>(y) * W + x] = (static_cast<uint32_t>(a) << 24) | (static_cast<uint32_t>(r) << 16) | (static_cast<uint32_t>(g) << 8) | static_cast<uint32_t>(b);
        }
    return out;
}

/** Máscara (1 = preencher) -> dados do preenchimento: x, y, w, h, bits da unidade (1.0), corridas alternadas começando por "desligado". Vazio se a máscara está vazia. */
inline std::vector<int32_t> encode(const std::vector<uint8_t>& mask, int W, int H) {
    if (W < 1 || H < 1 || mask.size() != static_cast<size_t>(W) * H) return {};
    int x0 = W, y0 = H, x1 = -1, y1 = -1;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x)
            if (mask[static_cast<size_t>(y) * W + x]) { x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); }
    if (x1 < 0) return {};
    const int bw = x1 - x0 + 1, bh = y1 - y0 + 1;
    std::vector<int32_t> out = {x0, y0, bw, bh, 0};
    const float unit = 1.f;
    std::memcpy(&out[4], &unit, 4);
    bool on = false;
    int32_t run = 0;
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            const bool v = mask[static_cast<size_t>(y) * W + x] != 0;
            if (v == on) { ++run; continue; }
            out.push_back(run);
            run = 1;
            on = v;
        }
    out.push_back(run);
    return out;
}

/** Região que o balde preenche ao tocar em (sx, sy) sobre a folha [img]; vazia se não há onde. */
inline std::vector<uint8_t> region(const std::vector<uint32_t>& img, int W, int H, int sx, int sy, const FillParams& P) {
    return computeFill(img.data(), W, H, sx, sy, P);
}

/** Eixos das linhas de tinta do desenho (e das linhas de fecho de falhas), para o balde seguir a linha com precisão de sub-píxel. */
inline std::vector<fillaa::Seg> wallSegments(pstore::Project& P, int64_t drawingId) {
    std::vector<fillaa::Seg> segs;
    auto d = P.doc.drawings.find(drawingId);
    if (d == P.doc.drawings.end()) return segs;
    std::vector<float> xy;
    for (const pdoc::Stroke& s : d->second.strokes) {
        if (s.fillBlob >= 0 || s.imageBlob >= 0 || s.pts.size() < 2) continue;
        if (s.erase && s.mode != dpaint::kGapCloser) continue;
        for (const std::vector<pdoc::Pt>& piece : cut::pieces(s)) {
            if (piece.size() < 2) continue;
            xy.clear();
            for (const pdoc::Pt& p : piece) { float x, y; s.place.apply(p.x, p.y, &x, &y); xy.push_back(x); xy.push_back(y); }
            if (!s.place.bent) { fillaa::addPolyline(segs, xy.data(), piece.size(), pdoc::widthOf(s)); continue; }
            std::vector<float> wide;
            for (size_t i = 0; i < piece.size(); ++i) wide.push_back(pdoc::widthAt(s, piece, i));
            fillaa::addPolyline(segs, xy.data(), piece.size(), 0.f, wide.data());
        }
    }
    return segs;
}

/** Região do toque já com a borda suave (k×k células por píxel); vazio se não há onde. */
inline std::vector<int32_t> regionSmooth(const std::vector<uint32_t>& img, int W, int H, int sx, int sy, const FillParams& P, const std::vector<fillaa::Seg>* segs = nullptr) {
    FillDetail d;
    const std::vector<uint8_t> m = computeFill(img.data(), W, H, sx, sy, P, &d);
    if (m.empty()) return {};
    fillaa::Params ap;
    ap.growCap = static_cast<float>(P.growCap);
    const std::vector<int32_t> out = fillaa::encode(d, W, H, segs, ap);
    return out.empty() ? encode(m, W, H) : out;
}

inline bool addFill(dedit::Editor& ed, pstore::Project& P, int64_t drawingId, const std::vector<int32_t>& data, uint32_t argb, bool inside = false, cut::Cuts cuts = {}) {
    if (data.empty()) return false;
    pstore::StrokeIn in;
    in.color = argb;
    in.fill = data.data();
    in.fillLen = data.size();
    pdoc::Stroke s;
    P.makeStroke(in, &s);
    if (inside) s.mode = 1;  // só onde já há tinta
    s.cuts = std::move(cuts);
    return ed.addStroke(drawingId, std::move(s));
}

/** Um toque: preenche a região de (sx, sy) com [argb]. false se não há região (parede, fora da folha). */
inline bool bucket(dedit::Editor& ed, pstore::Project& P, int64_t drawingId, int W, int H, int sx, int sy, uint32_t argb, const FillParams& params = FillParams{}, bool inside = false, cut::Cuts cuts = {}) {
    if (P.doc.drawings.find(drawingId) == P.doc.drawings.end()) return false;
    const std::vector<uint32_t> img = flatten(P, drawingId, W, H);
    const std::vector<fillaa::Seg> segs = wallSegments(P, drawingId);
    return addFill(ed, P, drawingId, regionSmooth(img, W, H, sx, sy, params, &segs), argb, inside, std::move(cuts));
}

/**
 * Arrastar: os pontos do dedo (xy, n pares) preenchem cada região que atravessam, uma só vez, num só passo de desfazer.
 * Devolve quantas regiões foram preenchidas.
 */
inline int bucketDrag(dedit::Editor& ed, pstore::Project& P, int64_t drawingId, int W, int H, const float* xy, size_t n, uint32_t argb,
                      const FillParams& params = FillParams{}) {
    if (!xy || n == 0 || P.doc.drawings.find(drawingId) == P.doc.drawings.end()) return 0;
    const std::vector<uint32_t> img = flatten(P, drawingId, W, H);
    const std::vector<uint32_t> ink = flatten(P, drawingId, W, H, true);
    const std::vector<fillaa::Seg> segs = wallSegments(P, drawingId);
    std::vector<uint8_t> covered(static_cast<size_t>(W) * H, 0), tried(static_cast<size_t>(W) * H, 0);
    int count = 0;
    ed.beginGroup();
    auto visit = [&](int x, int y) {
        if (x < 0 || y < 0 || x >= W || y >= H) return;
        const size_t at = static_cast<size_t>(y) * W + x;
        if (covered[at] || tried[at] || (ink[at] >> 24) > static_cast<uint32_t>(params.inkAlpha)) return;  // em cima de uma linha: nada
        tried[at] = 1;
        FillDetail dd;
        const std::vector<uint8_t> m = computeFill(img.data(), W, H, x, y, params, &dd);
        if (m.empty()) return;
        // Um toque em cima de uma linha escolhe a região mais próxima, que pode já estar preenchida: não a repetir.
        size_t on = 0, already = 0;
        for (size_t i = 0; i < m.size(); ++i) if (m[i]) { ++on; if (covered[i]) ++already; }
        if (on == 0 || already * 2 > on) return;
        for (size_t i = 0; i < m.size(); ++i) if (m[i]) covered[i] = 1;
        fillaa::Params ap;
        ap.growCap = static_cast<float>(params.growCap);
        std::vector<int32_t> data = fillaa::encode(dd, W, H, &segs, ap);
        if (data.empty()) data = encode(m, W, H);
        if (addFill(ed, P, drawingId, data, argb)) ++count;
    };
    int px = static_cast<int>(std::floor(xy[0])), py = static_cast<int>(std::floor(xy[1]));
    visit(px, py);
    for (size_t i = 1; i < n; ++i) {
        const int x = static_cast<int>(std::floor(xy[2 * i])), y = static_cast<int>(std::floor(xy[2 * i + 1]));
        // pontos intermédios, para um arrasto rápido não saltar por cima de uma região fina
        const int steps = std::max(std::abs(x - px), std::abs(y - py));
        for (int s = 1; s <= steps; ++s) visit(px + (x - px) * s / steps, py + (y - py) * s / steps);
        px = x; py = y;
    }
    ed.endGroup();
    return count;
}

}  // namespace studio::dfill
