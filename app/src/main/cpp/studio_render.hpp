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
    std::vector<uint8_t> mask(static_cast<size_t>(f.w) * f.h, 0);
    size_t pos = 0;
    bool on = false;
    for (int r : f.runs) {
        const size_t end = std::min(mask.size(), pos + static_cast<size_t>(std::max(0, r)));
        if (on) std::fill(mask.begin() + pos, mask.begin() + end, uint8_t{255});
        pos = std::min(mask.size(), pos + static_cast<size_t>(std::max(0, r)));
        on = !on;
    }
    const int bw = box.x1 - box.x0, bh = box.y1 - box.y0;
    std::vector<uint8_t> cov(static_cast<size_t>(bw) * bh, 0);
    bool any = false;
    for (int y = 0; y < bh; ++y) {
        const int cy = static_cast<int>(std::floor((box.y0 + y + 0.5f) / f.unit)) - f.y;
        if (cy < 0 || cy >= f.h) continue;
        for (int x = 0; x < bw; ++x) {
            const int cx = static_cast<int>(std::floor((box.x0 + x + 0.5f) / f.unit)) - f.x;
            if (cx < 0 || cx >= f.w) continue;
            if (mask[static_cast<size_t>(cy) * f.w + cx]) { cov[static_cast<size_t>(y) * bw + x] = 255; any = true; }
        }
    }
    if (!any) return canvas::Rect{};
    const canvas::Layer::Op op = e.erase ? canvas::Layer::ERASE : e.mode == 1 ? canvas::Layer::ATOP : canvas::Layer::OVER;
    return L.blendCoverage(box.x0, box.y0, bw, bh, cov.data(), e.rgb, e.alpha, op);
}

inline canvas::Rect paint(canvas::Layer& L, const Element& e) {
    return isFill(e) ? paintFill(L, e) : stroke::render(L, e.spec, e.pts);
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
