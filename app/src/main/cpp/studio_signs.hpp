// Os sinais da interface: um desenho por ação, para não haver palavras onde um desenho chega. O nome aparece ao tocar e segurar.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

#include "studio_painter.hpp"
#include "studio_pro.hpp"

namespace studio::ui {

enum class Sign : int {
    Lasso, Rect, Copy, Paste, All, None_, Lean, Trash,
    Picture, Zip, Out, Arrange, Projects, BarTop, BarBottom, ToolsLeft, ToolsRight, Reset, Close, Check,
    Music, Speaker, Muted, Split, Twice, NewLeft, NewRight, PasteLeft, PasteRight, Many, Guides, Wand, Bucket, Invert, FlipH, FlipV, Mouth, Between, Soft, Cube
};

namespace path {  // ícones Material (Apache 2.0)
constexpr const char* kCopy = "M16 1H4c-1.1 0-2 .9-2 2v14h2V3h12V1zm3 4H8c-1.1 0-2 .9-2 2v14c0 1.1.9 2 2 2h11c1.1 0 2-.9 2-2V7c0-1.1-.9-2-2-2zm0 16H8V7h11v14z";
constexpr const char* kTwice = "M4 6H2v14c0 1.1.9 2 2 2h14v-2H4V6zm16-4H8c-1.1 0-2 .9-2 2v12c0 1.1.9 2 2 2h12c1.1 0 2-.9 2-2V4c0-1.1-.9-2-2-2zm-1 9h-4v4h-2v-4H9V9h4V5h2v4h4v2z";
constexpr const char* kLoop = "M12 4V1L8 5l4 4V6c3.31 0 6 2.69 6 6 0 1.01-.25 1.97-.7 2.8l1.46 1.46C19.54 15.03 20 13.57 20 12c0-4.42-3.58-8-8-8zm0 14c-3.31 0-6-2.69-6-6 0-1.01.25-1.97.7-2.8L5.24 7.74C4.46 8.97 4 10.43 4 12c0 4.42 3.58 8 8 8v3l4-4-4-4v3z";
constexpr const char* kPin = "M16 9V4h1c.55 0 1-.45 1-1s-.45-1-1-1H7c-.55 0-1 .45-1 1s.45 1 1 1h1v5c0 1.66-1.34 3-3 3v2h5.97v7l1 1 1-1v-7H19v-2c-1.66 0-3-1.34-3-3z";
constexpr const char* kPaste = "M19 2h-4.18C14.4.84 13.3 0 12 0c-1.3 0-2.4.84-2.82 2H5c-1.1 0-2 .9-2 2v16c0 1.1.9 2 2 2h14c1.1 0 2-.9 2-2V4c0-1.1-.9-2-2-2zm-7 0c.55 0 1 .45 1 1s-.45 1-1 1-1-.45-1-1 .45-1 1-1zm7 18H5V4h2v3h10V4h2v16z";
constexpr const char* kTrash = "M6 19c0 1.1.9 2 2 2h8c1.1 0 2-.9 2-2V7H6v12zM19 4h-3.5l-1-1h-5l-1 1H5v2h14V4z";
constexpr const char* kOut = "M9 16h6v-6h4l-7-7-7 7h4zm-4 2h14v2H5z";
constexpr const char* kTune = "M3 17v2h6v-2H3zM3 5v2h10V5H3zm10 16v-2h8v-2h-8v-2h-2v6h2zM7 9v2H3v2h4v2h2V9H7zm14 4v-2H11v2h10zm-6-4h2V7h4V5h-4V3h-2v6z";
constexpr const char* kGrid = "M4 4h7v7H4zm9 0h7v7h-7zM4 13h7v7H4zm9 0h7v7h-7z";
constexpr const char* kCheck = "M9 16.17L4.83 12l-1.42 1.41L9 19 21 7l-1.41-1.41z";
constexpr const char* kReset = "M12 5V1L7 6l5 5V7c3.31 0 6 2.69 6 6s-2.69 6-6 6-6-2.69-6-6H4c0 4.42 3.58 8 8 8s8-3.58 8-8-3.58-8-8-8z";
constexpr const char* kMusic = "M12 3v10.55c-.59-.34-1.27-.55-2-.55-2.21 0-4 1.79-4 4s1.79 4 4 4 4-1.79 4-4V7h4V3h-6z";
constexpr const char* kSpeaker = "M3 9v6h4l5 5V4L7 9H3zm13.5 3c0-1.77-1.02-3.29-2.5-4.03v8.05c1.48-.73 2.5-2.25 2.5-4.02z";
constexpr const char* kMuted = "M16.5 12c0-1.77-1.02-3.29-2.5-4.03v2.21l2.45 2.45c.03-.2.05-.41.05-.63zm2.5 0c0 .94-.2 1.82-.54 2.64l1.51 1.51C20.63 14.91 21 13.5 21 12c0-4.28-2.99-7.86-7-8.77v2.06c2.89.86 5 3.54 5 6.71zM4.27 3L3 4.27 7.73 9H3v6h4l5 5v-6.73l4.25 4.25c-.67.52-1.42.93-2.25 1.18v2.06c1.38-.31 2.63-.95 3.69-1.81L19.73 21 21 19.73l-9-9L4.27 3zM12 4L9.91 6.09 12 8.18V4z";
}  // namespace path

inline void dashed(Painter& g, const std::vector<float>& xy, float on, float off, float width, uint32_t c) {
    float at = 0.f;
    for (size_t i = 0; i + 3 < xy.size(); i += 2) {
        const float dx = xy[i + 2] - xy[i], dy = xy[i + 3] - xy[i + 1], len = std::hypot(dx, dy);
        for (float s = 0.f; s < len - 1e-3f;) {
            const float phase = std::fmod(at + s, on + off), left = phase < on ? on - phase : on + off - phase, e = std::min(len, s + std::max(0.05f, left));
            if (phase < on) g.line(xy[i] + dx * s / len, xy[i + 1] + dy * s / len, xy[i] + dx * e / len, xy[i + 1] + dy * e / len, width, c);
            s = e;
        }
        at += len;
    }
}

/** Desenha [what] ao centro de [b], com [s] de lado. */
/** A marca do que é do Pro, para quem não o tem: uma etiqueta que acaba em [right], com o meio em [cy]. */
inline float proMark(Painter& g, const font::Font& f, float right, float cy, float dp) {
    if (pro::may()) return 0.f;
    const float size = 8.f * dp, w = f.width("Pro", size) + 8.f * dp, h = 12.f * dp;
    g.rrect(Box{right - w, cy - h * 0.5f, w, h}, 4.f * dp, theme::kBlue);
    g.text(f, "Pro", right - w + 4.f * dp, cy + size * 0.36f, size, theme::kWhite);
    return w;
}

inline void sign(Painter& g, Sign what, const Box& b, float s, uint32_t c) {
    const float x = b.x + (b.w - s) * 0.5f, y = b.y + (b.h - s) * 0.5f, t = std::max(1.f, s * 0.09f);
    const auto frame = [&](float l, float u, float r, float d) { return std::vector<float>{x + s * l, y + s * u, x + s * r, y + s * u, x + s * r, y + s * d, x + s * l, y + s * d, x + s * l, y + s * u}; };
    const auto screen = [&](const Box& filled) {  // um ecrã com uma parte cheia
        const Box o{x - s * 0.1f, y + s * 0.08f, s * 1.2f, s * 0.84f};
        g.border(o, s * 0.16f, t, c);
        g.rrect(Box{o.x + o.w * filled.x, o.y + o.h * filled.y, o.w * filled.w, o.h * filled.h}, s * 0.05f, c);
    };
    switch (what) {
        case Sign::Copy: g.icon(path::kCopy, b, s, c); break;
        case Sign::NewLeft: case Sign::NewRight: case Sign::PasteLeft: case Sign::PasteRight: {  // um frame a tracejado, com o que entra, e para que lado
            const bool paste = what == Sign::PasteLeft || what == Sign::PasteRight, right = what == Sign::NewRight || what == Sign::PasteRight;
            const float cx = x + s * 0.5f, cy = y + s * 0.4f, w = s * 0.08f, tip = x + s * (right ? 0.82f : 0.18f), back = right ? -1.f : 1.f, low = y + s * 0.93f;
            dashed(g, frame(0.16f, 0.06f, 0.84f, 0.74f), s * 0.13f, s * 0.09f, w, c);
            if (paste) g.icon(path::kPaste, Box{cx - s * 0.25f, cy - s * 0.25f, s * 0.5f, s * 0.5f}, s * 0.46f, c);
            else { g.line(cx - s * 0.15f, cy, cx + s * 0.15f, cy, w, c); g.line(cx, cy - s * 0.15f, cx, cy + s * 0.15f, w, c); }
            g.line(x + s * 0.18f, low, x + s * 0.82f, low, w, c);
            g.line(tip, low, tip + back * s * 0.13f, low - s * 0.11f, w, c);
            g.line(tip, low, tip + back * s * 0.13f, low + s * 0.11f, w, c);
            break;
        }
        case Sign::Many:  // três frames seguidos
            for (int i = 0; i < 3; ++i) g.rrect(Box{x + s * (0.02f + 0.34f * static_cast<float>(i)), y + s * 0.18f, s * 0.28f, s * 0.64f}, s * 0.06f, c);
            break;
        case Sign::Twice: g.icon(path::kTwice, b, s, c); break;
        case Sign::Paste: g.icon(path::kPaste, b, s, c); break;
        case Sign::Music: g.icon(path::kMusic, b, s, c); break;
        case Sign::Speaker: g.icon(path::kSpeaker, b, s, c); break;
        case Sign::Muted: g.icon(path::kMuted, b, s, c); break;
        case Sign::Split:  // um pedaço que passa a dois
            g.rrect(Box{x, y + s * 0.26f, s * 0.36f, s * 0.48f}, s * 0.1f, c);
            g.rrect(Box{x + s * 0.64f, y + s * 0.26f, s * 0.36f, s * 0.48f}, s * 0.1f, c);
            g.line(x + s * 0.5f, y + s * 0.06f, x + s * 0.5f, y + s * 0.94f, t, c);
            break;
        case Sign::Between:  // dois desenhos e o do meio
            for (const float u : {0.f, 0.72f}) g.border(Box{x + s * u, y + s * 0.2f, s * 0.28f, s * 0.6f}, s * 0.07f, t, c);
            g.circle(x + s * 0.5f, y + s * 0.5f, s * 0.1f, c);
            break;
        case Sign::Soft: {  // devagar, depressa, devagar
            float px = x, py = y + s * 0.88f;
            for (int i = 1; i <= 16; ++i) { const float u = static_cast<float>(i) / 16.f, nx = x + s * u, ny = y + s * (0.88f - 0.76f * u * u * (3.f - 2.f * u)); g.line(px, py, nx, ny, t, c); px = nx; py = ny; }
            break;
        }
        case Sign::Mouth: {  // dois lábios abertos
            std::vector<float> in;
            for (int i = 0; i <= 32; ++i) { const float a = static_cast<float>(i) * 6.2831853f / 32; in.push_back(x + s * (0.5f + 0.46f * std::cos(a))); in.push_back(y + s * (0.5f + (std::sin(a) < 0 ? 0.24f : 0.32f) * std::sin(a))); }
            for (size_t i = 0; i + 3 < in.size(); i += 2) g.line(in[i], in[i + 1], in[i + 2], in[i + 3], t, c);
            g.line(x + s * 0.2f, y + s * 0.44f, x + s * 0.8f, y + s * 0.44f, t, c);
            break;
        }
        case Sign::Trash: g.icon(path::kTrash, b, s, c); break;
        case Sign::Cube: g.icon(path::kCube, b, s, c); break;
        case Sign::Picture: g.icon(path::kImage, b, s, c); break;
        case Sign::Out: g.icon(path::kOut, b, s, c); break;
        case Sign::Arrange: g.icon(path::kTune, b, s, c); break;
        case Sign::Projects: g.icon(path::kGrid, b, s, c); break;
        case Sign::Reset: g.icon(path::kReset, b, s, c); break;
        case Sign::Close: g.icon(path::kClose, b, s, c); break;
        case Sign::Check: g.icon(path::kCheck, b, s, c); break;
        case Sign::Zip: {
            g.icon(path::kFolder, b, s, c);
            for (int i = 0; i < 4; ++i) g.rrect(Box{x + s * (i % 2 ? 0.66f : 0.58f), y + s * (0.36f + 0.1f * static_cast<float>(i)), s * 0.08f, s * 0.08f}, 0.f, theme::kBar);  // o fecho
            break;
        }
        case Sign::Lasso: {  // oval tracejada, nó e ponta
            const float ox = x + s * 0.5f, oy = y + s * 0.375f, rx = s * 0.42f, ry = s * 0.275f;
            std::vector<float> oval;
            for (int i = 0; i <= 64; ++i) { const float a = static_cast<float>(i) * 6.2831853f / 64; oval.push_back(ox + rx * std::cos(a)); oval.push_back(oy + ry * std::sin(a)); }
            dashed(g, oval, s * 0.14f, s * 0.09f, s * 0.08f, c);
            for (int i = 0; i < 16; ++i) {
                const float a = static_cast<float>(i) * 6.2831853f / 16, e = static_cast<float>(i + 1) * 6.2831853f / 16, r = s * 0.08f, kx = x + s * 0.30f, ky = y + s * 0.84f;
                g.line(kx + r * std::cos(a), ky + r * std::sin(a), kx + r * std::cos(e), ky + r * std::sin(e), s * 0.06f, c);
            }
            g.line(x + s * 0.36f, y + s * 0.77f, x + s * 0.46f, y + s * 0.64f, s * 0.06f, c);
            break;
        }
        case Sign::Wand: {  // a vara e três brilhos
            g.line(x + s * 0.1f, y + s * 0.9f, x + s * 0.56f, y + s * 0.44f, s * 0.13f, c);
            const auto spark = [&](float cx, float cy, float r) {
                for (int i = 0; i < 4; ++i) { const float a = static_cast<float>(i) * 0.7853982f, l = i % 2 ? r * 0.55f : r; g.line(x + s * (cx - l * std::cos(a)), y + s * (cy - l * std::sin(a)), x + s * (cx + l * std::cos(a)), y + s * (cy + l * std::sin(a)), s * 0.07f, c); }
            };
            spark(0.72f, 0.28f, 0.2f); spark(0.32f, 0.2f, 0.11f); spark(0.84f, 0.7f, 0.11f);
            break;
        }
        case Sign::Bucket: {  // o balde a entornar e a gota
            const float p[4][2] = {{0.42f, 0.1f}, {0.78f, 0.46f}, {0.42f, 0.82f}, {0.06f, 0.46f}};
            for (int i = 0; i < 4; ++i) g.line(x + s * p[i][0], y + s * p[i][1], x + s * p[(i + 1) % 4][0], y + s * p[(i + 1) % 4][1], t, c);
            for (float v = 0.5f; v < 0.8f; v += 0.05f) g.line(x + s * (0.42f - (0.82f - v)), y + s * v, x + s * (0.42f + (0.82f - v)), y + s * v, s * 0.07f, c);
            g.circle(x + s * 0.88f, y + s * 0.78f, s * 0.1f, c);
            g.line(x + s * 0.88f, y + s * 0.6f, x + s * 0.88f, y + s * 0.76f, s * 0.07f, c);
            break;
        }
        case Sign::FlipH: case Sign::FlipV: {  // o eixo a tracejado: de um lado a forma cheia, do outro a virada
            const auto to = [&](float u, float v) { return what == Sign::FlipH ? std::pair<float, float>{x + s * u, y + s * v} : std::pair<float, float>{x + s * v, y + s * u}; };
            const auto stroke = [&](float u0, float v0, float u1, float v1, float w) { const auto a = to(u0, v0), b_ = to(u1, v1); g.line(a.first, a.second, b_.first, b_.second, w, c); };
            for (float v = 0.02f; v < 0.95f; v += 0.21f) stroke(0.5f, v, 0.5f, v + 0.11f, s * 0.08f);
            const auto a = to(0.36f, 0.14f), b_ = to(0.36f, 0.86f), d = to(0.f, 0.86f);
            g.polys({3.f, a.first, a.second, b_.first, b_.second, d.first, d.second}, c);
            stroke(0.66f, 0.2f, 0.66f, 0.84f, s * 0.07f); stroke(0.66f, 0.84f, 0.96f, 0.84f, s * 0.07f); stroke(0.96f, 0.84f, 0.66f, 0.2f, s * 0.07f);
            break;
        }
        case Sign::Invert: {  // o que era fundo passa a escolhido
            g.border(Box{x + s * 0.08f, y + s * 0.08f, s * 0.84f, s * 0.84f}, s * 0.1f, t, c);
            for (float v = 0.f; v < 0.84f; v += 0.04f) g.line(x + s * (0.92f - v), y + s * (0.08f + v), x + s * 0.9f, y + s * (0.08f + v), s * 0.055f, c);
            break;
        }
        case Sign::Rect: dashed(g, frame(0.06f, 0.16f, 0.94f, 0.84f), s * 0.15f, s * 0.11f, t, c); break;
        case Sign::Guides:  // o quadro com a cruz ao meio
            g.border(Box{x + s * 0.04f, y + s * 0.16f, s * 0.92f, s * 0.68f}, s * 0.04f, s * 0.08f, c);
            g.line(x + s * 0.36f, y + s * 0.5f, x + s * 0.64f, y + s * 0.5f, s * 0.07f, c);
            g.line(x + s * 0.5f, y + s * 0.36f, x + s * 0.5f, y + s * 0.64f, s * 0.07f, c);
            break;
        case Sign::All:  // tudo o que está dentro
            dashed(g, frame(0.06f, 0.06f, 0.94f, 0.94f), s * 0.12f, s * 0.1f, t, c);
            g.rrect(Box{x + s * 0.27f, y + s * 0.27f, s * 0.46f, s * 0.46f}, s * 0.06f, c);
            break;
        case Sign::None_:
            dashed(g, frame(0.06f, 0.06f, 0.94f, 0.94f), s * 0.12f, s * 0.1f, t, c);
            g.line(x + s * 0.32f, y + s * 0.32f, x + s * 0.68f, y + s * 0.68f, t, c);
            g.line(x + s * 0.68f, y + s * 0.32f, x + s * 0.32f, y + s * 0.68f, t, c);
            break;
        case Sign::Lean: {  // um quadriculado a fugir
            const float up = 0.28f;
            for (int i = 0; i <= 2; ++i) { const float u = static_cast<float>(i) / 2.f; g.line(x + s * (up + (1 - 2 * up) * u), y + s * 0.14f, x + s * u, y + s * 0.86f, t, c); }
            for (const float v : {0.f, 0.42f, 1.f}) { const float in = up * (1 - v); g.line(x + s * in, y + s * (0.14f + 0.72f * v), x + s * (1 - in), y + s * (0.14f + 0.72f * v), t, c); }
            break;
        }
        case Sign::BarTop: screen(Box{0.16f, 0.17f, 0.68f, 0.2f}); break;
        case Sign::BarBottom: screen(Box{0.16f, 0.63f, 0.68f, 0.2f}); break;
        case Sign::ToolsLeft: screen(Box{0.13f, 0.2f, 0.18f, 0.6f}); break;
        case Sign::ToolsRight: screen(Box{0.69f, 0.2f, 0.18f, 0.6f}); break;
    }
}

}  // namespace studio::ui
