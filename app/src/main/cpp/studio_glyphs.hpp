// O desenho de cada botão que se pode arrumar. O mesmo no ecrã de desenho e na pré-visualização das definições.
#pragma once
#include "studio_signs.hpp"

namespace studio::ui {

/** Os botões que se arrumam, pela ordem de organize::Look::places. */
enum class Tool : int { Menu, More, Camera, Fit, Studio, Reference, Brush, Eraser, Lasso, AddFrame, Undo, Redo, Play, Prev, Next, Swatch };

/** O botão [t] em [b], de cor [col]. [s]: tamanho do desenho; [u]: píxeis por dp; [pause]: em vez de tocar. */
inline void glyph(Painter& g, Tool t, const Box& b, float s, float u, uint32_t col, bool pause = false) {
    const char* d = nullptr;
    switch (t) {
        case Tool::More: d = path::kMore; break;
        case Tool::Camera: d = path::kVideocam; break;
        case Tool::Fit: d = path::kFit; break;
        case Tool::Studio: d = path::kMovie; break;
        case Tool::Reference: d = path::kImage; break;
        case Tool::Brush: d = path::kBrush; break;
        case Tool::AddFrame: d = path::kAdd; break;
        case Tool::Undo: d = path::kUndo; break;
        case Tool::Redo: d = path::kRedo; break;
        case Tool::Play: d = pause ? path::kPause : path::kPlay; break;
        case Tool::Menu: {  // um painel lateral: a moldura e a divisória
            const float line = std::max(1.f, std::round(1.8f * u)), w = std::round(18 * u), h = std::round(14.5f * u);
            const Box m{std::round(b.x + (b.w - w) * 0.5f), std::round(b.y + (b.h - h) * 0.5f), w, h};
            g.border(m, 4 * u, line, col);
            g.rrect(Box{std::round(m.x + w * 0.3f), m.y + line * 0.5f, line, h - line}, 0.f, col);
            break;
        }
        case Tool::Eraser: {
            const float x = b.x + (b.w - s) * 0.5f, y = b.y + (b.h - s) * 0.5f, cx = x + s * 0.5f, cy = y + s * 0.5f;
            auto turned = [&](std::vector<float>& p, size_t from) {  // roda -45° à volta do centro
                for (size_t k = from; k < p.size();) {
                    const size_t n = static_cast<size_t>(p[k]);
                    for (size_t i = 0; i < n; ++i) {
                        const float dx = p[k + 1 + 2 * i] - cx, dy = p[k + 2 + 2 * i] - cy, q = 0.70710678f;
                        p[k + 1 + 2 * i] = cx + q * (dx + dy);
                        p[k + 2 + 2 * i] = cy + q * (dy - dx);
                    }
                    k += 1 + 2 * n;
                }
            };
            const Box body{x + s * 0.08f, y + s * 0.30f, s * 0.84f, s * 0.38f};
            std::vector<float> ring, fill;
            Painter::rrectPoly(ring, body.inset(-s * 0.04f), s * 0.12f);
            Painter::rrectPoly(ring, body.inset(s * 0.04f), s * 0.04f, true);
            turned(ring, 0);
            g.polys(ring, col);
            Painter::rrectPoly(fill, Box{body.x + body.w * 0.55f, body.y, body.w * 0.45f, body.h}, s * 0.08f);
            turned(fill, 0);
            g.polys(fill, col);
            g.line(x + s * 0.14f, y + s * 0.9f, x + s * 0.86f, y + s * 0.9f, s * 0.07f, col);
            break;
        }
        case Tool::Lasso: sign(g, Sign::Lasso, b, s, col); break;
        case Tool::Prev: case Tool::Next: {
            const bool left = t == Tool::Prev;
            const float x = b.x + (b.w - s) * 0.5f, y = b.y + (b.h - s) * 0.5f;
            const float back = left ? 0.72f : 0.28f, tip = left ? 0.24f : 0.76f;
            g.polys({3.f, x + s * back, y + s * 0.15f, x + s * tip, y + s * 0.5f, x + s * back, y + s * 0.85f}, col);
            break;
        }
        default: break;
    }
    if (d) g.icon(d, b, s, col);
}

}  // namespace studio::ui
