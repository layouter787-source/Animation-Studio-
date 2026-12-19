// Laço sobre o documento: seleciona os traços de tinta de um desenho que o laço apanha, move/roda/escala a seleção (uma só ação de
// desfazer) e preenche o interior do laço. Apagar a seleção usa Editor::removeStrokes.
//
// Seleção: um traço entra se pelo menos [minInside] dos seus pontos estão dentro do laço (regra par-ímpar, por isso um laço que se
// cruza deixa buracos). Só traços de tinta: os preenchimentos do balde e as imagens ficam onde estão.
//
// Transformar: a matriz atua nos pontos; a largura do traço escala com a raiz do |determinante| (escala média). O traço mantém o
// seu lugar na ordem de pintura. A textura dos pincéis de cerdas, lápis e carimbos vem de uma semente que, ao mover o traço, fica
// fixada na original (Stroke::seed), por isso o aspeto não muda.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "studio_dedit.hpp"
#include "studio_dfill.hpp"

namespace studio::dlasso {

/** x' = a*x + c*y + tx ; y' = b*x + d*y + ty. */
struct Xf {
    float a = 1.f, b = 0.f, c = 0.f, d = 1.f, tx = 0.f, ty = 0.f;
    static Xf translate(float dx, float dy) { Xf m; m.tx = dx; m.ty = dy; return m; }
    static Xf scale(float sx, float sy, float cx, float cy) { Xf m; m.a = sx; m.d = sy; m.tx = cx - sx * cx; m.ty = cy - sy * cy; return m; }
    static Xf rotate(float radians, float cx, float cy) {
        Xf m;
        const float cs = std::cos(radians), sn = std::sin(radians);
        m.a = cs; m.b = sn; m.c = -sn; m.d = cs;
        m.tx = cx - (cs * cx - sn * cy);
        m.ty = cy - (sn * cx + cs * cy);
        return m;
    }
    float det() const { return a * d - b * c; }
};

/** Regra par-ímpar: (x, y) dentro do polígono [poly] (n pares x,y)? */
inline bool inside(const float* poly, size_t n, float x, float y) {
    bool in = false;
    for (size_t i = 0, j = n - 1; i < n; j = i++) {
        const float xi = poly[2 * i], yi = poly[2 * i + 1], xj = poly[2 * j], yj = poly[2 * j + 1];
        if ((yi > y) != (yj > y) && x < (xj - xi) * (y - yi) / (yj - yi) + xi) in = !in;
    }
    return in;
}

inline bool isInk(const pdoc::Stroke& s) { return s.fillBlob < 0 && s.imageBlob < 0 && !s.pts.empty() && s.mode != dpaint::kGapCloser; }

/** Índices (por ordem) dos traços de tinta que o laço apanha. */
inline std::vector<size_t> select(pstore::Project& P, int64_t drawingId, const float* poly, size_t n, float minInside = 0.5f) {
    std::vector<size_t> out;
    auto d = P.doc.drawings.find(drawingId);
    if (d == P.doc.drawings.end() || !poly || n < 3) return out;
    for (size_t i = 0; i < d->second.strokes.size(); ++i) {
        const pdoc::Stroke& s = d->second.strokes[i];
        if (!isInk(s)) continue;
        size_t in = 0;
        for (const pdoc::Pt& p : s.pts) if (inside(poly, n, p.x, p.y)) ++in;
        if (static_cast<float>(in) >= minInside * static_cast<float>(s.pts.size())) out.push_back(i);
    }
    return out;
}

/** Caixa que envolve os traços [idx] (largura incluída): x0, y0, x1, y1. false se não há nenhum. */
inline bool bounds(pstore::Project& P, int64_t drawingId, const std::vector<size_t>& idx, float out[4]) {
    auto d = P.doc.drawings.find(drawingId);
    if (d == P.doc.drawings.end()) return false;
    float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
    bool any = false;
    for (size_t i : idx) {
        if (i >= d->second.strokes.size()) continue;
        const pdoc::Stroke& s = d->second.strokes[i];
        const float r = s.width * 0.5f;
        for (const pdoc::Pt& p : s.pts) {
            x0 = std::min(x0, p.x - r); y0 = std::min(y0, p.y - r); x1 = std::max(x1, p.x + r); y1 = std::max(y1, p.y + r);
            any = true;
        }
    }
    if (!any) return false;
    out[0] = x0; out[1] = y0; out[2] = x1; out[3] = y1;
    return true;
}

/** Aplica [m] aos traços [idx], numa só ação de desfazer. false se nada mudou. */
inline bool transform(dedit::Editor& ed, pstore::Project& P, int64_t drawingId, const std::vector<size_t>& idx, const Xf& m) {
    auto d = P.doc.drawings.find(drawingId);
    if (d == P.doc.drawings.end()) return false;
    const float k = std::sqrt(std::fabs(m.det()));
    std::vector<std::pair<size_t, pdoc::Stroke>> repl;
    for (size_t i : idx) {
        if (i >= d->second.strokes.size() || !isInk(d->second.strokes[i])) continue;
        pdoc::Stroke s = d->second.strokes[i];
        if (!s.hasSeed && !s.brush.empty()) {
            std::vector<stroke::Pt> first(1);
            first[0].x = s.pts[0].x; first[0].y = s.pts[0].y;
            s.seed = brushspec::seedOf(first);
            s.hasSeed = true;
        }
        for (pdoc::Pt& p : s.pts) {
            const float x = p.x, y = p.y;
            p.x = m.a * x + m.c * y + m.tx;
            p.y = m.b * x + m.d * y + m.ty;
        }
        // A textura (cerdas, lápis, carimbos) vem da semente: fixa a original antes de mexer nos pontos.
        s.width = std::max(0.1f, s.width * (k > 0.f ? k : 1.f));
        repl.emplace_back(i, std::move(s));
    }
    return !repl.empty() && ed.replaceStrokes(drawingId, std::move(repl));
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
