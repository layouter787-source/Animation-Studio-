// Desenho de um frame inteiro no motor C++: a lista de elementos de um desenho (tinta, preenchimentos do balde), pela ordem em
// que foram feitos, numa camada de tiles. Mesmas regras do desenho antigo em Kotlin:
//  - sem preenchimentos, os elementos pintam-se pela ordem, direto na camada;
//  - com preenchimentos, dois grupos isolados: primeiro os preenchimentos (e as borrachas, pela ordem), depois a tinta (e as
//    borrachas), e a tinta fica por cima. Uma borracha feita antes de um preenchimento não o apaga; uma feita depois apaga-o;
//  - o preenchimento é uma máscara em grelha (células de `unit` unidades da folha), desenhada em píxeis nítidos, cor uniforme.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "studio_canvas.hpp"
#include "studio_stroke.hpp"

namespace studio::render {

/** Região do balde: corridas alternadas (começa por "desligado") sobre uma grelha w x h com origem (x, y) em células. */
struct FillMask {
    int x = 0, y = 0, w = 0, h = 0;
    float unit = 1.f;
    std::vector<int> runs;
};

struct Element {
    enum Kind { INK, FILL } kind = INK;
    // tinta
    stroke::Spec spec;
    std::vector<stroke::Pt> pts;
    // preenchimento
    FillMask fill;
    uint8_t rgb[3] = {0, 0, 0};
    float alpha = 1.f;
    bool erase = false;
    int mode = 0;  // 0 normal, 1 só dentro do desenho (SrcAtop); o modo 2 não existe nos preenchimentos
};

inline bool isFill(const Element& e) { return e.kind == Element::FILL; }
inline bool isErase(const Element& e) { return e.kind == Element::FILL ? e.erase : e.spec.erase; }

/** Pinta um preenchimento na camada. Devolve o retângulo alterado. */
inline canvas::Rect paintFill(canvas::Layer& L, const Element& e) {
    const FillMask& f = e.fill;
    if (f.w <= 0 || f.h <= 0 || f.unit <= 0.f) return canvas::Rect{};
    canvas::Rect box{static_cast<int>(std::floor(f.x * f.unit)), static_cast<int>(std::floor(f.y * f.unit)),
                     static_cast<int>(std::ceil((f.x + f.w) * f.unit)), static_cast<int>(std::ceil((f.y + f.h) * f.unit))};
    box.x0 = std::max(box.x0, 0); box.y0 = std::max(box.y0, 0);
    box.x1 = std::min(box.x1, L.width()); box.y1 = std::min(box.y1, L.height());
    if (box.empty()) return canvas::Rect{};
    const int bw = box.x1 - box.x0, bh = box.y1 - box.y0;
    std::vector<uint8_t> cov(static_cast<size_t>(bw) * bh, 0);
    bool any = false;
    const int k = f.unit < 0.999f ? static_cast<int>(std::lround(1.f / f.unit)) : 1;
    if (k >= 2 && k <= 8 && std::fabs(f.unit * k - 1.f) < 0.01f) {
        // Máscara supersamplada (k×k células por píxel): a cobertura do píxel é a fração de células ligadas (borda suave).
        std::vector<uint16_t> cnt(static_cast<size_t>(bw) * bh, 0);
        size_t pos = 0;
        bool on = false;
        const size_t total = static_cast<size_t>(f.w) * f.h;
        for (int r : f.runs) {
            size_t len = static_cast<size_t>(std::max(0, r));
            len = std::min(len, total - pos);
            if (on) {
                size_t p = pos, e = pos + len;
                while (p < e) {
                    const int row = static_cast<int>(p / f.w), col = static_cast<int>(p % f.w);
                    const size_t rowEnd = std::min(e, p + static_cast<size_t>(f.w - col));
                    const int gy = f.y + row;
                    const int py = (gy >= 0 ? gy / k : -((-gy + k - 1) / k)) - box.y0;
                    if (py >= 0 && py < bh) {
                        int gx = f.x + col;
                        const int gxEnd = f.x + col + static_cast<int>(rowEnd - p);
                        while (gx < gxEnd) {
                            const int px = (gx >= 0 ? gx / k : -((-gx + k - 1) / k));
                            const int pxEnd = (px + 1) * k;
                            const int n = std::min(gxEnd, pxEnd) - gx;
                            const int ix = px - box.x0;
                            if (ix >= 0 && ix < bw) cnt[static_cast<size_t>(py) * bw + ix] = static_cast<uint16_t>(cnt[static_cast<size_t>(py) * bw + ix] + n);
                            gx += n;
                        }
                    }
                    p = rowEnd;
                }
            }
            pos += len;
            on = !on;
        }
        const int full = k * k;
        for (size_t i = 0; i < cnt.size(); ++i)
            if (cnt[i]) { cov[i] = static_cast<uint8_t>(std::min(255, (cnt[i] * 255 + full / 2) / full)); any = true; }
    } else {
    std::vector<uint8_t> mask(static_cast<size_t>(f.w) * f.h, 0);
    size_t pos = 0;
    bool on = false;
    for (int r : f.runs) {
        const size_t end = std::min(mask.size(), pos + static_cast<size_t>(std::max(0, r)));
        if (on) std::fill(mask.begin() + pos, mask.begin() + end, uint8_t{255});
        pos = std::min(mask.size(), pos + static_cast<size_t>(std::max(0, r)));
        on = !on;
    }
    for (int y = 0; y < bh; ++y) {
        const int cy = static_cast<int>(std::floor((box.y0 + y + 0.5f) / f.unit)) - f.y;
        if (cy < 0 || cy >= f.h) continue;
        for (int x = 0; x < bw; ++x) {
            const int cx = static_cast<int>(std::floor((box.x0 + x + 0.5f) / f.unit)) - f.x;
            if (cx < 0 || cx >= f.w) continue;
            if (mask[static_cast<size_t>(cy) * f.w + cx]) { cov[static_cast<size_t>(y) * bw + x] = 255; any = true; }
        }
    }
    }
    if (!any) return canvas::Rect{};
    const canvas::Layer::Op op = e.erase ? canvas::Layer::ERASE : e.mode == 1 ? canvas::Layer::ATOP : canvas::Layer::OVER;
    return L.blendCoverage(box.x0, box.y0, bw, bh, cov.data(), e.rgb, e.alpha, op);
}

/**
 * Preenchimento à resolução do ecrã. A máscara é uma grelha na folha; amostra-se com interpolação e aperta-se a transição
 * para ~1 píxel do ecrã, por isso a borda fica lisa em qualquer zoom (sem escadinhas e sem desfocar).
 */
inline canvas::Rect paintFillView(canvas::Layer& L, const Element& e, const Xform& X) {
    const FillMask& f = e.fill;
    if (f.w <= 0 || f.h <= 0 || f.unit <= 0.f) return canvas::Rect{};
    const size_t total = static_cast<size_t>(f.w) * f.h;
    std::vector<uint8_t> mask(total, 0);
    size_t pos = 0;
    bool on = false;
    for (int r : f.runs) {
        const size_t end = std::min(total, pos + static_cast<size_t>(std::max(0, r)));
        if (on) std::fill(mask.begin() + pos, mask.begin() + end, uint8_t{1});
        pos = end;
        on = !on;
    }
    float minX = 1e30f, minY = 1e30f, maxX = -1e30f, maxY = -1e30f;
    for (int i = 0; i < 4; ++i) {
        float x, y;
        X.apply((f.x + ((i & 1) ? f.w : 0)) * f.unit, (f.y + ((i & 2) ? f.h : 0)) * f.unit, &x, &y);
        minX = std::min(minX, x); maxX = std::max(maxX, x); minY = std::min(minY, y); maxY = std::max(maxY, y);
    }
    const int x0 = std::max(0, static_cast<int>(std::floor(minX)) - 1), y0 = std::max(0, static_cast<int>(std::floor(minY)) - 1);
    const int x1 = std::min(L.width(), static_cast<int>(std::ceil(maxX)) + 1), y1 = std::min(L.height(), static_cast<int>(std::ceil(maxY)) + 1);
    if (x1 <= x0 || y1 <= y0) return canvas::Rect{};
    const int bw = x1 - x0, bh = y1 - y0;
    std::vector<uint8_t> cov(static_cast<size_t>(bw) * bh, 0);
    const float cellPx = f.unit * X.scale;  // tamanho de uma célula no ecrã
    const int n = cellPx >= 1.f ? 1 : std::min(4, static_cast<int>(std::ceil(1.f / cellPx)));
    const float sharp = std::max(1.f, cellPx * n);
    const float c = std::cos(X.angle), s = std::sin(X.angle), inv = 1.f / (X.scale * f.unit);
    auto cell = [&](int x, int y) -> float { return (x < 0 || y < 0 || x >= f.w || y >= f.h) ? 0.f : static_cast<float>(mask[static_cast<size_t>(y) * f.w + x]); };
    bool any = false;
    for (int y = 0; y < bh; ++y)
        for (int x = 0; x < bw; ++x) {
            float sum = 0.f;
            for (int j = 0; j < n; ++j)
                for (int i = 0; i < n; ++i) {
                    const float dx = x0 + x + (i + 0.5f) / n - X.ox, dy = y0 + y + (j + 0.5f) / n - X.oy;
                    const float gx = (c * dx + s * dy) * inv - f.x - 0.5f, gy = (-s * dx + c * dy) * inv - f.y - 0.5f;
                    if (gx <= -1.f || gy <= -1.f || gx >= f.w || gy >= f.h) continue;
                    const int ix = static_cast<int>(std::floor(gx)), iy = static_cast<int>(std::floor(gy));
                    const float tx = gx - ix, ty = gy - iy;
                    const float v = (cell(ix, iy) * (1 - tx) + cell(ix + 1, iy) * tx) * (1 - ty) + (cell(ix, iy + 1) * (1 - tx) + cell(ix + 1, iy + 1) * tx) * ty;
                    sum += std::min(1.f, std::max(0.f, (v - 0.5f) * sharp + 0.5f));
                }
            const int a = static_cast<int>(std::lround(sum * 255.f / (n * n)));
            if (a > 0) { cov[static_cast<size_t>(y) * bw + x] = static_cast<uint8_t>(a); any = true; }
        }
    if (!any) return canvas::Rect{};
    const canvas::Layer::Op op = e.erase ? canvas::Layer::ERASE : e.mode == 1 ? canvas::Layer::ATOP : canvas::Layer::OVER;
    return L.blendCoverage(x0, y0, bw, bh, cov.data(), e.rgb, e.alpha, op);
}

inline canvas::Rect paint(canvas::Layer& L, const Element& e, const Xform* X = nullptr) {
    if (isFill(e)) return X ? paintFillView(L, e, *X) : paintFill(L, e);
    return stroke::render(L, e.spec, e.pts, X);
}

/** Desenha todos os elementos de um desenho em [out] (que deve estar vazia). Devolve o retângulo alterado. */
inline canvas::Rect renderElements(canvas::Layer& out, const std::vector<Element>& els) {
    canvas::Rect changed;
    bool anyFill = false;
    for (const Element& e : els) if (isFill(e)) { anyFill = true; break; }
    if (!anyFill) {
        for (const Element& e : els) changed.add(paint(out, e));
        return changed;
    }
    canvas::Layer fills(out.width(), out.height()), ink(out.width(), out.height());
    for (const Element& e : els) if (isFill(e) || isErase(e)) paint(fills, e);
    for (const Element& e : els) if (!isFill(e)) paint(ink, e);
    changed.add(out.compositeOver(fills));
    changed.add(out.compositeOver(ink));
    return changed;
}

}  // namespace studio::render

