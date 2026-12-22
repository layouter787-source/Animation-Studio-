// Interface em C++: barras flutuantes arredondadas, semitransparentes, com ícones Lucide desenhados por studio_icon.
// Regra de ouro: não poluir a área de desenho. Só há três peças pequenas: desfazer/refazer (canto superior esquerdo),
// ferramentas (coluna fina à esquerda, centrada) e a linha do tempo (pílula em baixo). A cor e a espessura abrem num
// popover que desaparece ao tocar fora. Desenha-se por cima do buffer final (janela), nunca no buffer da folha.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>
#include "studio_app.hpp"
#include "studio_icon.hpp"

namespace studio::ui {

struct Box {
    float x = 0, y = 0, w = 0, h = 0;
    bool has(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; }
};

enum class Btn : int {
    None, Undo, Redo, Pen, Eraser, Bucket, EraseStroke, Color, Prev, Next, Play, First, AddFrame, DupFrame, DelFrame, Layer, AddLayer,
    Swatch, Size
};

struct Hit { Btn b = Btn::None; int arg = 0; };

namespace detail {

inline const char* glyph(char c) {
    switch (c) {
        case '0': return "M1.5 8a3.5 6.5 0 1 0 7 0a3.5 6.5 0 1 0-7 0";
        case '1': return "M3 4l3-2.5V14.5";
        case '2': return "M1.8 5a3.3 3.3 0 0 1 6.4 .2c0 2.3-2 3.6-6.4 9.3H8.5";
        case '3': return "M2 2.5h6L4.5 7a3.2 3.2 0 1 1-2.6 5";
        case '4': return "M7 14.5v-14L1.5 10.5h7.5";
        case '5': return "M8 1.5H2.5L2 7.5a3.4 3.4 0 1 1 .3 5";
        case '6': return "M8 2.5C5 1.5 2 4 2 9a3.3 3.3 0 1 0 6.6 0 3.3 3.3 0 0 0-6.6 0";
        case '7': return "M1.5 1.5h7l-4.5 13";
        case '8': return "M2.4 4.2a2.6 2.6 0 1 0 5.2 0a2.6 2.6 0 1 0-5.2 0 M1.8 11a3.2 3.2 0 1 0 6.4 0a3.2 3.2 0 1 0-6.4 0";
        case '9': return "M2 13.5C5 14.5 8 12 8 7a3.3 3.3 0 1 0-6.6 0 3.3 3.3 0 0 0 6.6 0";
        case '/': return "M7.5 1.5l-5 13";
        default: return nullptr;
    }
}

inline void blend(uint8_t* px, uint32_t argb, int cov) {
    const int a = static_cast<int>(((argb >> 24) & 255) * cov / 255);
    if (a <= 0) return;
    const int r = (argb >> 16) & 255, g = (argb >> 8) & 255, b = argb & 255;
    px[0] = static_cast<uint8_t>((r * a + px[0] * (255 - a)) / 255);
    px[1] = static_cast<uint8_t>((g * a + px[1] * (255 - a)) / 255);
    px[2] = static_cast<uint8_t>((b * a + px[2] * (255 - a)) / 255);
    px[3] = 255;
}

struct Surface {
    uint8_t* p; int stride, w, h;  // RGBA8888, stride em bytes
    void mask(const raster::Mask& m, uint32_t argb) {
        for (int y = 0; y < m.h; ++y) {
            const int yy = m.y0 + y;
            if (yy < 0 || yy >= h) continue;
            for (int x = 0; x < m.w; ++x) {
                const int xx = m.x0 + x, c = m.cov[static_cast<size_t>(y) * m.w + x];
                if (c && xx >= 0 && xx < w) blend(p + static_cast<size_t>(yy) * stride + xx * 4, argb, c);
            }
        }
    }
    void rrect(const Box& b, float r, uint32_t argb) {
        r = std::min(r, std::min(b.w, b.h) * 0.5f);
        std::vector<float> poly;
        const int seg = std::max(6, static_cast<int>(r * 0.7f));
        std::vector<float> pts;
        const float cx[4] = {b.x + b.w - r, b.x + b.w - r, b.x + r, b.x + r}, cy[4] = {b.y + r, b.y + b.h - r, b.y + b.h - r, b.y + r};
        for (int k = 0; k < 4; ++k)
            for (int i = 0; i <= seg; ++i) {
                const float a = (k * 90 + 90.f * i / seg - 90.f) * 3.14159265f / 180.f;
                pts.push_back(cx[k] + r * std::cos(a)); pts.push_back(cy[k] + r * std::sin(a));
            }
        poly.push_back(static_cast<float>(pts.size() / 2));
        poly.insert(poly.end(), pts.begin(), pts.end());
        mask(raster::fillNonZero(poly, w, h), argb);
    }
    void circle(float x, float y, float r, uint32_t argb) { rrect(Box{x - r, y - r, 2 * r, 2 * r}, r, argb); }
    void icon(icon::Id id, const Box& b, float size, uint32_t argb, float stroke = 2.f) {
        mask(icon::render(id, b.x + (b.w - size) * 0.5f, b.y + (b.h - size) * 0.5f, size, stroke, w, h), argb);
    }
    // texto de números e "/" com o tipo vetorial acima; devolve a largura desenhada
    float text(const char* s, float x, float y, float height, uint32_t argb) {
        const float sc = height / 16.f, adv = 10.5f * sc;
        float cx = x;
        for (; *s; ++s) {
            if (*s == ' ') { cx += adv * 0.6f; continue; }
            const char* g = glyph(*s);
            if (!g) continue;
            std::vector<std::vector<icon::Polyline>> paths{icon::parse(g, 0.03f)};
            mask(icon::rasterize(paths, cx, y, sc, std::max(1.4f, 1.7f), w, h), argb);
            cx += adv;
        }
        return cx - x;
    }
    static float textWidth(const char* s, float height) {
        float n = 0;
        for (; *s; ++s) n += (*s == ' ') ? 0.6f : 1.f;
        return n * 10.5f * height / 16.f;
    }
};

}  // namespace detail

class Ui {
public:
    float density = 2.6f;  // píxeis por dp
    static constexpr uint32_t kBar = 0xE61B1D24u, kInk = 0xF2F4F7FFu, kDim = 0x99C6CBD6u, kAccent = 0xFF7C8CFFu, kPress = 0x40FFFFFFu;

    static constexpr uint32_t kSwatches[10] = {0xFF111111u, 0xFFFFFFFFu, 0xFFE5484Du, 0xFFF76B15u, 0xFFFFC53Du, 0xFF30A46Cu, 0xFF12A594u, 0xFF3E63DDu, 0xFF8E4EC6u, 0xFFD6409Fu};
    static constexpr float kSizes[4] = {1.f, 3.f, 8.f, 20.f};

    void layout(int w, int h, float insetTop = 0.f, float insetBottom = 0.f) {
        w_ = w; h_ = h;
        const float d = density, m = 10 * d, s = 44 * d;
        // desfazer/refazer
        const float top = m + insetTop;
        undoBox_ = Box{m, top, s, s}; redoBox_ = Box{m + s + 4 * d, top, s, s};
        colorBox_ = Box{w - m - s, top, s, s};
        // ferramentas: coluna centrada à esquerda
        const float tools = 4.f;
        const float ty = std::max(top + s + 12 * d, (h - tools * s) * 0.5f);
        for (int i = 0; i < 4; ++i) toolBox_[i] = Box{m, ty + i * s, s, s};
        toolBar_ = Box{m - 4 * d, ty - 4 * d, s + 8 * d, tools * s + 8 * d};
        // linha do tempo: pílula em baixo, centrada
        const float bw = std::min(w - 2 * m, 12.f * s + 2 * d * 10), bh = s + 8 * d;
        timeBar_ = Box{(w - bw) * 0.5f, h - m - insetBottom - bh, bw, bh};
        const float cell = (bw - 8 * d) / 11.f;
        for (int i = 0; i < 11; ++i) tl_[i] = Box{timeBar_.x + 4 * d + i * cell, timeBar_.y + 4 * d, cell, s};
        // popover da cor
        const float pw = std::min(w - 2 * m, 5 * s + 8 * d), ph = 3 * s + 20 * d;
        pop_ = Box{std::max(m, w - m - pw), top + s + 8 * d, pw, ph};
    }

    Box colorBox() const { return colorBox_; }
    /** Altura ocupada em baixo pela linha do tempo (a folha ajusta-se acima dela). */
    float bottomReserve() const { return h_ - timeBar_.y; }

    /** Desenha as barras por cima de dst (RGBA). */
    void draw(uint8_t* dst, int stride, const app::Session& S) {
        detail::Surface g{dst, stride, w_, h_};
        const float d = density, ic = 22 * d;
        auto shadow = [&](const Box& b, float r) {
            for (int i = 3; i >= 1; --i) g.rrect(Box{b.x - i * 2 * d, b.y - i * 2 * d + 2 * d, b.w + i * 4 * d, b.h + i * 4 * d}, r + i * 2 * d, 0x0A000000u);
        };
        auto pill = [&](const Box& b, float r) { shadow(b, r); g.rrect(b, r, kBar); };
        auto press = [&](Btn k, int arg, const Box& b, float r) { if (down_.b == k && down_.arg == arg) g.rrect(b, r, kPress); };

        // desfazer / refazer
        pill(Box{undoBox_.x - 2 * d, undoBox_.y - 2 * d, redoBox_.x + redoBox_.w - undoBox_.x + 4 * d, undoBox_.h + 4 * d}, 24 * d);
        press(Btn::Undo, 0, undoBox_, 22 * d); press(Btn::Redo, 0, redoBox_, 22 * d);
        g.icon(icon::Undo, undoBox_, ic, S.canUndo() ? kInk : kDim);
        g.icon(icon::Redo, redoBox_, ic, S.canRedo() ? kInk : kDim);

        // cor atual
        shadow(colorBox_, 22 * d);
        g.circle(colorBox_.x + colorBox_.w * 0.5f, colorBox_.y + colorBox_.h * 0.5f, 22 * d, kBar);
        g.circle(colorBox_.x + colorBox_.w * 0.5f, colorBox_.y + colorBox_.h * 0.5f, 13 * d, 0xFFFFFFFFu);
        g.circle(colorBox_.x + colorBox_.w * 0.5f, colorBox_.y + colorBox_.h * 0.5f, 11 * d, S.color | 0xFF000000u);

        // ferramentas
        pill(toolBar_, 26 * d);
        static const icon::Id ti[4] = {icon::Pencil, icon::Eraser, icon::PaintBucket, icon::Eraser};
        static const app::Tool tt[4] = {app::Tool::Pen, app::Tool::Eraser, app::Tool::Bucket, app::Tool::EraseStroke};
        static const Btn tb[4] = {Btn::Pen, Btn::Eraser, Btn::Bucket, Btn::EraseStroke};
        for (int i = 0; i < 4; ++i) {
            const bool on = S.tool == tt[i];
            if (on) g.rrect(Box{toolBox_[i].x + 2 * d, toolBox_[i].y + 2 * d, toolBox_[i].w - 4 * d, toolBox_[i].h - 4 * d}, 18 * d, kAccent);
            press(tb[i], 0, toolBox_[i], 20 * d);
            const uint32_t col = on ? 0xFF10131Au : kInk;
            g.icon(ti[i], toolBox_[i], i == 3 ? ic * 0.86f : ic, col);
            if (i == 3) g.icon(icon::Close, Box{toolBox_[i].x + toolBox_[i].w * 0.56f, toolBox_[i].y + toolBox_[i].h * 0.1f, 14 * d, 14 * d}, 11 * d, col, 3.f);
        }

        // linha do tempo
        pill(timeBar_, 28 * d);
        char buf[32];
        g.icon(icon::SkipBack, tl_[0], ic * 0.9f, kInk);
        g.icon(icon::ChevronLeft, tl_[1], ic, kInk);
        g.icon(S.playing() ? icon::Pause : icon::Play, tl_[2], ic, 0xFFFFFFFFu);
        g.icon(icon::ChevronRight, tl_[3], ic, kInk);
        std::snprintf(buf, sizeof buf, "%d/%d", S.frame() + 1, S.length());
        const Box cnt{tl_[4].x, tl_[4].y, tl_[4].w * 2, tl_[4].h};
        const float th = 16 * d, tw = detail::Surface::textWidth(buf, th);
        g.text(buf, cnt.x + (cnt.w - tw) * 0.5f, cnt.y + (cnt.h - th) * 0.5f, th, kInk);
        g.icon(icon::Plus, tl_[6], ic, kInk);
        g.icon(icon::Copy, tl_[7], ic * 0.9f, kInk);
        g.icon(icon::Trash, tl_[8], ic * 0.9f, kDim);
        g.icon(icon::Layers, tl_[9], ic, kInk);
        std::snprintf(buf, sizeof buf, "%d", S.layer() + 1);
        g.circle(tl_[9].x + tl_[9].w * 0.82f, tl_[9].y + tl_[9].h * 0.24f, 8 * d, kAccent);
        g.text(buf, tl_[9].x + tl_[9].w * 0.82f - detail::Surface::textWidth(buf, 9 * d) * 0.5f, tl_[9].y + tl_[9].h * 0.24f - 4.5f * d, 9 * d, 0xFF10131Au);
        g.icon(icon::Layers, tl_[10], ic * 0.8f, kDim);
        g.icon(icon::Plus, Box{tl_[10].x + tl_[10].w * 0.55f, tl_[10].y + tl_[10].h * 0.1f, 14 * d, 14 * d}, 12 * d, kInk, 3.f);
        for (int i = 0; i < 11; ++i) {
            static const Btn tbn[11] = {Btn::First, Btn::Prev, Btn::Play, Btn::Next, Btn::None, Btn::None, Btn::AddFrame, Btn::DupFrame, Btn::DelFrame, Btn::Layer, Btn::AddLayer};
            if (tbn[i] != Btn::None) press(tbn[i], 0, tl_[i], 20 * d);
        }

        // popover da cor e da espessura
        if (popOpen_) {
            pill(pop_, 22 * d);
            for (int i = 0; i < 10; ++i) {
                const Box b = swatchBox(i);
                const bool on = (S.color | 0xFF000000u) == kSwatches[i];
                if (on) g.circle(b.x + b.w * 0.5f, b.y + b.h * 0.5f, 19 * d, kAccent);
                g.circle(b.x + b.w * 0.5f, b.y + b.h * 0.5f, 15 * d, 0xFFFFFFFFu);
                g.circle(b.x + b.w * 0.5f, b.y + b.h * 0.5f, 13.5f * d, kSwatches[i]);
            }
            for (int i = 0; i < 4; ++i) {
                const Box b = sizeBox(i);
                const bool on = std::fabs(S.width - kSizes[i]) < 0.01f;
                if (on) g.rrect(Box{b.x + 2 * d, b.y + 2 * d, b.w - 4 * d, b.h - 4 * d}, 16 * d, 0x33FFFFFFu);
                g.circle(b.x + b.w * 0.5f, b.y + b.h * 0.5f, std::max(1.5f * d, std::min(15.f * d, 1.2f * d * std::sqrt(kSizes[i]) * 2.2f)), on ? kAccent : kInk);
            }
        }
    }

    /** Toque. Devolve true se a interface consumiu o evento (a sessão não o vê). */
    bool touch(app::Session& S, int action, int id, float x, float y, int64_t tMs) {
        if (action == app::Down) {
            if (ptr_ >= 0) return false;  // 2.º dedo: gestos da sessão
            Hit h = hit(x, y);
            if (h.b == Btn::None) {
                if (popOpen_ && !pop_.has(x, y)) { popOpen_ = false; }
                return false;
            }
            ptr_ = id; down_ = h;
            return true;
        }
        if (id != ptr_) return false;
        if (action == app::Move) return true;
        const Hit h = hit(x, y), d = down_;
        ptr_ = -1; down_ = Hit{};
        if (action == app::Up && h.b == d.b && h.arg == d.arg) apply(S, d, tMs);
        return true;
    }

    bool popoverOpen() const { return popOpen_; }
    /** Há um dedo a carregar num botão. */
    bool holding() const { return ptr_ >= 0; }

private:
    Box swatchBox(int i) const {
        const float s = 44 * density, c = pop_.w / 5.f;
        return Box{pop_.x + (i % 5) * c + (c - s) * 0.5f, pop_.y + 8 * density + (i / 5) * s, s, s};
    }
    Box sizeBox(int i) const {
        const float s = 44 * density, c = pop_.w / 4.f;
        return Box{pop_.x + i * c + (c - s) * 0.5f, pop_.y + 12 * density + 2 * s, s, s};
    }
    Hit hit(float x, float y) const {
        if (popOpen_ && pop_.has(x, y)) {
            for (int i = 0; i < 10; ++i) if (swatchBox(i).has(x, y)) return {Btn::Swatch, i};
            for (int i = 0; i < 4; ++i) if (sizeBox(i).has(x, y)) return {Btn::Size, i};
            return {Btn::Swatch, -1};  // consome o toque no popover
        }
        if (undoBox_.has(x, y)) return {Btn::Undo, 0};
        if (redoBox_.has(x, y)) return {Btn::Redo, 0};
        if (colorBox_.has(x, y)) return {Btn::Color, 0};
        static const Btn tb[4] = {Btn::Pen, Btn::Eraser, Btn::Bucket, Btn::EraseStroke};
        for (int i = 0; i < 4; ++i) if (toolBox_[i].has(x, y)) return {tb[i], 0};
        static const Btn tbn[11] = {Btn::First, Btn::Prev, Btn::Play, Btn::Next, Btn::None, Btn::None, Btn::AddFrame, Btn::DupFrame, Btn::DelFrame, Btn::Layer, Btn::AddLayer};
        for (int i = 0; i < 11; ++i) if (tbn[i] != Btn::None && tl_[i].has(x, y)) return {tbn[i], 0};
        if (timeBar_.has(x, y)) return {Btn::Swatch, -1};  // consome (contador)
        return {};
    }
    void apply(app::Session& S, const Hit& h, int64_t t) {
        switch (h.b) {
            case Btn::Undo: S.undo(); break;
            case Btn::Redo: S.redo(); break;
            case Btn::Pen: S.tool = app::Tool::Pen; break;
            case Btn::Eraser: S.tool = app::Tool::Eraser; break;
            case Btn::Bucket: S.tool = app::Tool::Bucket; break;
            case Btn::EraseStroke: S.tool = app::Tool::EraseStroke; break;
            case Btn::Color: popOpen_ = !popOpen_; break;
            case Btn::First: S.setFrame(0); break;
            case Btn::Prev: S.setFrame(S.frame() - 1); break;
            case Btn::Next: S.setFrame(S.frame() + 1); break;
            case Btn::Play: S.play(!S.playing(), t); break;
            case Btn::AddFrame: S.addFrame(); break;
            case Btn::DupFrame: S.duplicateFrame(); break;
            case Btn::DelFrame: S.removeFrame(); break;
            case Btn::Layer: S.setLayer((S.layer() + 1) % std::max(1, S.layerCount())); break;
            case Btn::AddLayer: S.addLayer(); break;
            case Btn::Swatch: if (h.arg >= 0) { S.color = kSwatches[h.arg]; popOpen_ = false; } break;
            case Btn::Size: S.width = kSizes[h.arg]; break;
            default: break;
        }
    }

    int w_ = 0, h_ = 0;
    Box undoBox_, redoBox_, colorBox_, toolBar_, timeBar_, pop_, toolBox_[4], tl_[11];
    bool popOpen_ = false;
    int ptr_ = -1;
    Hit down_;
};

}  // namespace studio::ui
