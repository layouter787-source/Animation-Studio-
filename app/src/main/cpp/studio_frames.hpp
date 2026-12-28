// Vários frames escolhidos na timeline, de uma só camada: onde ficam, as pontas, o que se leva na mão e a marca de onde vai cair.
// Arrastar os escolhidos leva uma cópia; segurar neles e arrastar leva-os a eles. O resto está no painel dos frames.
// Aqui só se decide o que o dedo quer; quem muda o projeto é a sessão, num passo de desfazer por ação.
#pragma once
#include <algorithm>
#include <cmath>
#include <string>

#include "studio_lang.hpp"
#include "studio_app.hpp"
#include "studio_signs.hpp"

namespace studio::ui::frames {

enum class Part : int { Body, Left, Right };
/** O painel dos frames, pela ordem do Kotlin antigo. */
enum Act : int { PasteLeft, NewLeft, Copy, Many, Twice, Erase, NewRight, PasteRight, kActs };

struct View {
    Box strip, row;          // [row]: a linha da camada, mesmo que esteja meio fora da lista
    float cell = 1, scroll = 0;
};

class Pick {
public:
    Pick(const float& density, const font::Font& f) : d_(density), font_(f) {}

    /** Há frames escolhidos (e a camada deles continua a ser a ativa, com esses frames)? */
    bool on(const app::Session& S) const {
        return layer_ >= 0 && S.isOpen() && !S.playing() && S.layerId() == layer_ && first_ >= 0 && last_ >= first_ && last_ < size(S);
    }
    void clear() { layer_ = -1; mode_ = Mode::None; moving_ = armed_ = false; }
    bool holding() const { return mode_ != Mode::None; }
    int first() const { return first_; }
    int last() const { return last_; }
    int count() const { return last_ - first_ + 1; }
    /** Onde vai cair: antes deste frame da camada. */
    int target() const { return at_; }

    /** A célula [frame] da linha [layer] é um frame verdadeiro da camada? (não o são as repetições de um loop nem o último, a durar) */
    static bool real(const app::Session& S, int layer, int frame) {
        const pdoc::Layer& l = S.document().layers[static_cast<size_t>(layer)];
        const int64_t k = S.document().localOf(l, frame);
        return k >= 0 && k < static_cast<int64_t>(l.frames.size()) && pdoc::Doc::roundOf(l, frame) == 0;
    }
    /** Toque longo: a escolha começa neste frame da camada ativa; o dedo continua e estende-a. */
    void begin(const app::Session& S, int frame, float x) {
        layer_ = S.layerId();
        first_ = last_ = anchor_ = frame - base(S);
        moving_ = armed_ = false;
        mode_ = Mode::Extend;
        x_ = x;
    }
    /** "Vários", no painel: a partir daqui o primeiro arrasto por cima dos frames da camada escolhe, sem ser preciso segurar. */
    void arm(const app::Session& S, int frame) {
        begin(S, frame, 0.f);
        mode_ = Mode::None;
        armed_ = true;
    }
    bool armed() const { return armed_; }
    /** Segurou-se nos escolhidos: vão eles, e não uma cópia. */
    void lift() { mode_ = Mode::Carry; moving_ = true; at_ = first_; }
    /** O dedo começou a arrastar numa parte da escolha. */
    void grab(Part p) {
        mode_ = p == Part::Left ? Mode::Left : p == Part::Right ? Mode::Right : Mode::Carry;
        moving_ = false;
        at_ = first_;
    }
    void drag(const app::Session& S, const View& v, float x, float y) {
        x_ = x; y_ = y;
        const float col = (x - v.strip.x + v.scroll) / v.cell - static_cast<float>(base(S));
        const int here = std::max(0, std::min(size(S) - 1, static_cast<int>(std::floor(col))));
        switch (mode_) {
            case Mode::Extend: first_ = std::min(anchor_, here); last_ = std::max(anchor_, here); break;
            case Mode::Left: first_ = std::min(here, last_); break;
            case Mode::Right: last_ = std::max(here, first_); break;
            case Mode::Carry: at_ = std::max(0, std::min(size(S), static_cast<int>(std::lround(col)))); break;
            case Mode::None: break;
        }
    }
    /** O dedo levantou, depois de arrastar ou não. [keep] = false: não se larga nada. A escolha passa a ser o que caiu. */
    void drop(app::Session& S, bool keep) {
        const bool carried = mode_ == Mode::Carry, moved = moving_;
        mode_ = Mode::None;
        moving_ = false;
        if (!carried || !keep) return;
        const int n = count();
        if (moved ? !S.moveFrames(first_, last_, at_) : !S.copyFrames(first_, last_, at_)) return;
        choose(moved && at_ > first_ ? at_ - n : at_, n);
    }
    /** Escolhe [n] frames a partir de [first]. */
    void choose(int first, int n) { first_ = first; last_ = first + n - 1; armed_ = false; }

    /** Os frames escolhidos, em píxeis (podem passar da fita). */
    Box range(const app::Session& S, const View& v) const {
        return Box{v.strip.x - v.scroll + static_cast<float>(base(S) + first_) * v.cell, v.row.y, static_cast<float>(count()) * v.cell, v.row.h};
    }
    template <class Add> void zones(const app::Session& S, const View& v, Add&& add) const {
        const Box r = range(S, v);
        const auto put = [&](Box b, Part p) {
            const float x0 = std::max(b.x, v.strip.x), x1 = std::min(b.x + b.w, v.strip.x + v.strip.w);
            if (x1 > x0) add(Box{x0, b.y, x1 - x0, b.h}, p);
        };
        put(r, Part::Body);
        if (armed_) return;
        const float in = std::min(dp(16), r.w * 0.3f), out = dp(14);  // as pontas apanham-se por fora e um bocado por dentro, sem tapar o meio
        put(Box{r.x - out, r.y, out + in, r.h}, Part::Left);
        put(Box{r.x + r.w - in, r.y, in + out, r.h}, Part::Right);
    }

    /** [photo]: pinta a miniatura de um desenho numa caixa. */
    template <class Photo> void draw(Painter& g, const app::Session& S, const View& v, Photo&& photo) const {
        const Box r = range(S, v);
        g.rrect(r, dp(theme::kCel), mode_ == Mode::Carry && moving_ ? 0xA01B1E24u : ((theme::kBlue & 0xFFFFFFu) | 0x50000000u));
        g.border(r, dp(theme::kCel), dp(2.5f), theme::kBlue);
        if (!armed_ && mode_ != Mode::Carry)
            for (const float x : {r.x, r.x + r.w - dp(8)}) {
                g.rrect(Box{x, r.y, dp(8), r.h}, dp(theme::kCel), theme::kBlue);
                g.rrect(Box{x + dp(3.25f), r.y + r.h * 0.3f, dp(1.5f), r.h * 0.4f}, dp(0.75f), theme::kWhite);
            }
        if (mode_ != Mode::Carry) {  // quantos são
            const float x0 = std::max(r.x, v.strip.x), x1 = std::min(r.x + r.w, v.strip.x + v.strip.w);
            std::string s = lang::with(count() == 1 ? tr("% frame") : tr("% frames"), static_cast<long long>(count()));
            if (font_.width(s, dp(10.5f)) + dp(30) > x1 - x0) s = std::to_string(count());
            pill(g, s, (x0 + x1) * 0.5f, r.y + r.h - dp(9));
            return;
        }
        const float mark = v.strip.x - v.scroll + static_cast<float>(base(S) + at_) * v.cell;
        const Box c = card(v);
        g.rrect(Box{c.x - dp(2), c.y - dp(1), c.w + dp(4), c.h + dp(4)}, dp(4), 0x60000000u);
        g.rrect(c, dp(theme::kCel), theme::kBar);
        photo(S.document().layers[static_cast<size_t>(S.layer())].frames[static_cast<size_t>(first_)], c);
        g.border(c, dp(theme::kCel), dp(2), theme::kBlue);
        pill(g, std::to_string(count()), c.x + c.w - dp(11), c.y + c.h - dp(9));
        // a marca por cima de tudo: é ali que cai
        g.rrect(Box{mark - dp(3), v.row.y - dp(2), dp(6), v.row.h + dp(4)}, dp(3), theme::kDark);
        g.rrect(Box{mark - dp(1.75f), v.row.y - dp(1), dp(3.5f), v.row.h + dp(2)}, dp(1.75f), kMark);
    }
private:
    static constexpr uint32_t kMark = 0xFFFFC24Bu;  // de outra cor: não se confunde com a escolha
    enum class Mode { None, Extend, Left, Right, Carry };
    float dp(float v) const { return v * d_; }
    static int size(const app::Session& S) { return static_cast<int>(S.document().layers[static_cast<size_t>(S.layer())].frames.size()); }
    static int base(const app::Session& S) { return static_cast<int>(S.document().startOf(S.document().layers[static_cast<size_t>(S.layer())])); }
    void pill(Painter& g, const std::string& s, float cx, float cy) const {
        const float ts = dp(10.5f), tw = font_.width(s, ts), w = std::max(dp(16), tw + dp(10));
        const Box b{cx - w * 0.5f, cy - dp(7.5f), w, dp(15)};
        g.rrect(b, dp(7.5f), theme::kBlue);
        g.text(font_, s, b.x + (b.w - tw) * 0.5f, b.y + b.h * 0.5f + ts * 0.36f, ts, theme::kWhite);
    }
    /** O que se leva: um cartão com o primeiro desenho e quantos são. Anda com o dedo. */
    Box card(const View& v) const {
        const float w = std::max(dp(30), std::min(dp(44), v.cell));
        return Box{std::max(v.strip.x, std::min(x_ - w * 0.5f, v.strip.x + v.strip.w - w)), v.row.y + std::max(-dp(8), std::min(dp(8), y_ - v.row.y - v.row.h * 0.5f)), w, v.row.h};
    }

    const float& d_;
    const font::Font& font_;
    int64_t layer_ = -1;
    int first_ = 0, last_ = 0, anchor_ = 0, at_ = 0;  // frames da camada
    bool moving_ = false, armed_ = false;
    Mode mode_ = Mode::None;
    float x_ = 0, y_ = 0;
};

}  // namespace studio::ui::frames
