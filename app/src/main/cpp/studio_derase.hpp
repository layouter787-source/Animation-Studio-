// Borracha de traço inteiro (módulo do documento): o dedo passa por cima de um traço de tinta ou de um preenchimento e ele
// desaparece por inteiro (não deixa restos de píxeis). Complementa a borracha de píxeis, que é um traço de apagar normal.
// Tudo passa pelo editor com histórico: um arrasto = um só passo de desfazer.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "studio_dedit.hpp"
#include "studio_dpaint.hpp"

namespace studio::derase {

/** O que a borracha apanha. */
constexpr int kInk = 1;
constexpr int kFill = 2;
constexpr int kBoth = kInk | kFill;

inline float distPointSeg(float px, float py, float ax, float ay, float bx, float by) {
    const float dx = bx - ax, dy = by - ay;
    const float l2 = dx * dx + dy * dy;
    float t = l2 > 0.f ? ((px - ax) * dx + (py - ay) * dy) / l2 : 0.f;
    t = std::max(0.f, std::min(1.f, t));
    const float cx = ax + t * dx - px, cy = ay + t * dy - py;
    return std::sqrt(cx * cx + cy * cy);
}

inline bool segCross(float ax, float ay, float bx, float by, float cx, float cy, float dx, float dy) {
    auto o = [](float px, float py, float qx, float qy, float rx, float ry) { return (qx - px) * (ry - py) - (qy - py) * (rx - px); };
    const float d1 = o(cx, cy, dx, dy, ax, ay), d2 = o(cx, cy, dx, dy, bx, by);
    const float d3 = o(ax, ay, bx, by, cx, cy), d4 = o(ax, ay, bx, by, dx, dy);
    return ((d1 > 0) != (d2 > 0)) && ((d3 > 0) != (d4 > 0));
}

/** Distância mínima entre dois segmentos. */
inline float distSegSeg(float ax, float ay, float bx, float by, float cx, float cy, float dx, float dy) {
    if (segCross(ax, ay, bx, by, cx, cy, dx, dy)) return 0.f;
    return std::min(std::min(distPointSeg(ax, ay, cx, cy, dx, dy), distPointSeg(bx, by, cx, cy, dx, dy)),
                    std::min(distPointSeg(cx, cy, ax, ay, bx, by), distPointSeg(dx, dy, ax, ay, bx, by)));
}

/** O caminho do dedo [xy] (n pontos) toca no traço de tinta [s]? O raio da borracha soma-se a metade da largura do traço. */
inline bool touchesInk(const pdoc::Stroke& s, const float* xy, size_t n, float radius) {
    if (!s.cuts.empty()) {  // só conta o que se vê
        pdoc::Stroke part;
        part.width = s.width;
        for (std::vector<pdoc::Pt>& p : cut::pieces(s)) {
            part.pts = std::move(p);
            if (touchesInk(part, xy, n, radius)) return true;
        }
        return false;
    }
    const float reach = radius + s.width * 0.5f;
    for (size_t k = 0; k < n; ++k) {
        const float ex = xy[2 * k], ey = xy[2 * k + 1];
        const float ex2 = k + 1 < n ? xy[2 * k + 2] : ex, ey2 = k + 1 < n ? xy[2 * k + 3] : ey;
        if (s.pts.size() == 1) {
            if (distPointSeg(s.pts[0].x, s.pts[0].y, ex, ey, ex2, ey2) <= reach) return true;
            continue;
        }
        for (size_t j = 0; j + 1 < s.pts.size(); ++j)
            if (distSegSeg(ex, ey, ex2, ey2, s.pts[j].x, s.pts[j].y, s.pts[j + 1].x, s.pts[j + 1].y) <= reach) return true;
    }
    return false;
}

/** O disco (cx, cy, radius) toca em alguma célula ligada do preenchimento? */
inline bool diskTouchesFill(const pimport::FillBlob& f, const std::vector<uint8_t>& mask, float cx, float cy, float radius) {
    const float u = f.unit > 0.f ? f.unit : 1.f;
    const int c0 = static_cast<int>(std::floor((cx - radius) / u)) - f.x, c1 = static_cast<int>(std::floor((cx + radius) / u)) - f.x;
    const int r0 = static_cast<int>(std::floor((cy - radius) / u)) - f.y, r1 = static_cast<int>(std::floor((cy + radius) / u)) - f.y;
    for (int r = std::max(r0, 0); r <= std::min(r1, f.h - 1); ++r)
        for (int c = std::max(c0, 0); c <= std::min(c1, f.w - 1); ++c) {
            if (!mask[static_cast<size_t>(r) * f.w + c]) continue;
            const float mx = (f.x + c + 0.5f) * u - cx, my = (f.y + r + 0.5f) * u - cy;
            if (std::sqrt(mx * mx + my * my) <= radius + u * 0.7072f) return true;
        }
    return false;
}

inline std::vector<uint8_t> maskOf(const pimport::FillBlob& f) {
    std::vector<uint8_t> mask(static_cast<size_t>(std::max(f.w, 0)) * std::max(f.h, 0), 0);
    size_t pos = 0;
    bool on = false;
    for (int r : f.runs) {
        const size_t len = static_cast<size_t>(std::max(0, r));
        const size_t end = std::min(mask.size(), pos + len);
        if (on) std::fill(mask.begin() + pos, mask.begin() + end, uint8_t{1});
        pos = end;
        on = !on;
    }
    return mask;
}

/** A máscara de uma tinta do balde, sem o que os recortes do laço escondem. */
inline std::vector<uint8_t> shownMask(const pstore::StrokeOut& so) {
    std::vector<uint8_t> mask = maskOf(so.fill);
    cut::trimCells(so.s.cuts, so.fill.x, so.fill.y, so.fill.w, so.fill.h, so.fill.unit > 0.f ? so.fill.unit : 1.f, &mask);
    return mask;
}

/** Índices (por ordem) dos traços que o caminho do dedo apanha. Traços de apagar, linhas de fecho de falhas e imagens ficam de fora. */
inline std::vector<size_t> hit(pstore::Project& P, int64_t drawingId, const float* finger, size_t n, float reach, int kinds = kBoth) {
    std::vector<size_t> out;
    auto d = P.doc.drawings.find(drawingId);
    if (d == P.doc.drawings.end() || !finger || n == 0) return out;
    reach = std::max(reach, 0.5f);
    for (size_t i = 0; i < d->second.strokes.size(); ++i) {
        const pdoc::Stroke& s = d->second.strokes[i];
        if (s.erase || s.imageBlob >= 0 || s.mode == dpaint::kGapCloser) continue;
        // o que o laço mexeu está noutro lugar: leva-se o dedo ao sítio do original
        std::vector<float> path(finger, finger + 2 * n);
        for (size_t k = 0; k < n && !s.place.identity(); ++k) s.place.invert(finger[2 * k], finger[2 * k + 1], &path[2 * k], &path[2 * k + 1]);
        const float* xy = path.data();
        const float radius = reach / s.place.growth(path[0], path[1]);
        if (s.fillBlob >= 0) {
            if (!(kinds & kFill)) continue;
            pstore::StrokeOut so;
            if (!P.strokeAt(drawingId, i, &so) || !so.hasFill) continue;
            const std::vector<uint8_t> mask = shownMask(so);
            bool touched = false;
            for (size_t k = 0; k < n && !touched; ++k) {
                const float ax = xy[2 * k], ay = xy[2 * k + 1];
                const float bx = k + 1 < n ? xy[2 * k + 2] : ax, by = k + 1 < n ? xy[2 * k + 3] : ay;
                const float len = std::sqrt((bx - ax) * (bx - ax) + (by - ay) * (by - ay));
                const int steps = std::max(1, static_cast<int>(std::ceil(len / std::max(radius * 0.5f, 1.f))));
                for (int q = 0; q <= steps && !touched; ++q) {
                    const float t = static_cast<float>(q) / static_cast<float>(steps);
                    touched = diskTouchesFill(so.fill, mask, ax + (bx - ax) * t, ay + (by - ay) * t, radius);
                }
            }
            if (touched) out.push_back(i);
            continue;
        }
        if (!(kinds & kInk) || s.pts.empty()) continue;
        if (touchesInk(s, xy, n, radius)) out.push_back(i);
    }
    return out;
}

/** Apaga por inteiro o que o caminho do dedo apanha. Devolve quantos traços saíram (0 = nada mudou, o histórico fica igual). */
inline int eraseWhole(dedit::Editor& ed, pstore::Project& P, int64_t drawingId, const float* xy, size_t n, float radius, int kinds = kBoth) {
    std::vector<size_t> idx = hit(P, drawingId, xy, n, radius, kinds);
    if (idx.empty()) return 0;
    const int count = static_cast<int>(idx.size());
    return ed.removeStrokes(drawingId, std::move(idx)) ? count : 0;
}

}  // namespace studio::derase
