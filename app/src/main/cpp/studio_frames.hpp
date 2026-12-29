// Os frames na mão, na timeline, como no Kotlin antigo (pedido do dono): segurar num frame levanta-o, e arrasta-se para qualquer lugar, também noutra camada.
// "Vários", no painel, escolhe uma faixa a arrastar: arrastar a faixa deixa uma cópia onde cair; segurar nela e arrastar leva-a a ela.
// Aqui só se decide o que o dedo quer; quem muda o projeto é a sessão, num passo de desfazer por ação.
#pragma once
#include <algorithm>
#include <cmath>
#include <string>

#include "studio_lang.hpp"
#include "studio_app.hpp"
#include "studio_signs.hpp"

namespace studio::ui::frames {

/** O painel dos frames, pela ordem do Kotlin antigo. */
enum Act : int { PasteLeft, NewLeft, Copy, Many, Twice, Between, Erase, NewRight, PasteRight, kActs };

struct View {
    Box strip, row;          // [row]: a linha da camada, mesmo que esteja meio fora da lista
    float cell = 1, scroll = 0;
    Box onto{};              // a linha da camada por baixo do dedo
    int layer = -1;          // e qual é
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
    /** Vão na mão? */
    bool carrying() const { return mode_ == Mode::Carry; }
    /** Onde vão cair: a camada, e o lugar dela. */
    int onto() const { return onto_; }
    int target() const { return at_; }

    /** A célula [frame] da linha [layer] é um frame verdadeiro da camada? (não o são as repetições de um loop nem o último, a durar) */
    static bool real(const app::Session& S, int layer, int frame) {
        const pdoc::Layer& l = S.document().layers[static_cast<size_t>(layer)];
        const int64_t k = S.document().localOf(l, frame);
        return k >= 0 && k < static_cast<int64_t>(l.frames.size()) && pdoc::Doc::roundOf(l, frame) == 0;
    }
    /** A escolha começa neste frame da camada ativa; o dedo continua e estende-a. */
    void begin(const app::Session& S, int frame, float x) {
        layer_ = S.layerId();
        first_ = last_ = anchor_ = frame - base(S, S.layer());
        moving_ = armed_ = false;
        mode_ = Mode::Extend;
        x_ = x;
    }
    /** "Vários", no painel: a partir daqui arrastar por cima dos frames da camada escolhe. */
    void arm(const app::Session& S, int frame) {
        begin(S, frame, 0.f);
        mode_ = Mode::None;
        armed_ = true;
    }
    bool armed() const { return armed_; }
    /** Segurou-se num frame da camada ativa: levanta-se, com o tempo todo que o desenho dele dura. */
    void lift(const app::Session& S, const View& v, int frame, float x, float y) {
        begin(S, frame, x);
        const std::vector<int64_t>& f = S.document().layers[static_cast<size_t>(S.layer())].frames;
        const auto same = [&](int i) { return f[static_cast<size_t>(i)] >= 0 && f[static_cast<size_t>(i)] == f[static_cast<size_t>(anchor_)]; };
        while (first_ > 0 && same(first_ - 1)) --first_;
        while (last_ + 1 < size(S) && same(last_ + 1)) ++last_;
        grab(S, v, x, y, true);
    }
    /** O dedo pegou nos escolhidos: vão eles ([moving]) ou uma cópia. */
    void grab(const app::Session& S, const View& v, float x, float y, bool moving) {
        mode_ = Mode::Carry;
        moving_ = moving;
        at_ = first_;
        onto_ = S.layer();
        x_ = x; y_ = y;
        inX_ = x - range(S, v).x;
        inY_ = y - v.row.y;
    }
    void drag(const app::Session& S, const View& v, float x, float y) {
        x_ = x; y_ = y;
        const float col = (x - v.strip.x + v.scroll) / v.cell;
        if (mode_ == Mode::Extend) {
            const int here = std::max(0, std::min(size(S) - 1, static_cast<int>(std::floor(col)) - base(S, S.layer())));
            first_ = std::min(anchor_, here); last_ = std::max(anchor_, here);
        } else if (mode_ == Mode::Carry) {
            onto_ = v.layer >= 0 ? v.layer : S.layer();
            // um só cai no lugar por baixo do dedo; uma faixa, onde estiver a ponta esquerda dela
            at_ = std::max(0, static_cast<int>(count() == 1 ? std::floor(col) : std::lround(col - inX_ / v.cell)) - base(S, onto_));
            if (moving_ && onto_ == S.layer()) at_ = std::min(at_, size(S) - count());
            const pdoc::Layer& l = S.document().layers[static_cast<size_t>(onto_)];
            if (pdoc::Doc::loops(l)) at_ = std::min(at_, static_cast<int>(l.frames.size()));
        }
    }
    /** O dedo levantou. [keep] = false: não se larga nada. Depois de cair, a escolha acaba. */
    void drop(app::Session& S, bool keep) {
        const bool carried = mode_ == Mode::Carry, moved = moving_;
        mode_ = Mode::None;
        moving_ = false;
        if (!carried) return;
        if (!keep) { if (moved) clear(); return; }
        S.dropFrames(first_, last_, onto_, at_, !moved);
        clear();
    }
    /** Escolhe [n] frames a partir de [first]. */
    void choose(int first, int n) { first_ = first; last_ = first + n - 1; armed_ = false; }

    /** Os frames escolhidos, em píxeis (podem passar da fita). */
    Box range(const app::Session& S, const View& v) const {
        return Box{v.strip.x - v.scroll + static_cast<float>(base(S, S.layer()) + first_) * v.cell, v.row.y, static_cast<float>(count()) * v.cell, v.row.h};
    }
    /** O sítio deles que se apanha com o dedo. */
    Box zone(const app::Session& S, const View& v) const {
        const Box r = range(S, v);
        const float x0 = std::max(r.x, v.strip.x), x1 = std::min(r.x + r.w, v.strip.x + v.strip.w);
        return x1 > x0 ? Box{x0, r.y, x1 - x0, r.h} : Box{};
    }

    /** [photo]: pinta a miniatura de um desenho numa caixa. */
    template <class Photo> void draw(Painter& g, const app::Session& S, const View& v, Photo&& photo) const {
        const Box r = range(S, v);
        const bool carry = mode_ == Mode::Carry;
        g.rrect(r, dp(theme::kCel), carry && moving_ ? 0xB01B1E24u : ((theme::kBlue & 0xFFFFFFu) | 0x50000000u));
        if (!carry || !moving_) g.border(r, dp(theme::kCel), dp(2.5f), theme::kBlue);
        if (!carry) {  // quantos são
            const float x0 = std::max(r.x, v.strip.x), x1 = std::min(r.x + r.w, v.strip.x + v.strip.w);
            std::string s = lang::with(count() == 1 ? tr("% frame") : tr("% frames"), static_cast<long long>(count()));
            if (font_.width(s, dp(10.5f)) + dp(30) > x1 - x0) s = std::to_string(count());
            pill(g, s, (x0 + x1) * 0.5f, r.y + r.h - dp(9));
            return;
        }
        // onde caem: cheio, os que lá estão chegam-se para o lado; só a moldura, ficam nesse lugar
        const Box m{v.strip.x - v.scroll + static_cast<float>(base(S, onto_) + at_) * v.cell + dp(1.5f), v.onto.y, r.w - dp(3), v.onto.h};
        if (S.pushes(first_, last_, onto_, at_, !moving_)) g.rrect(m, dp(theme::kCel), kMark);
        else { g.rrect(m, dp(theme::kCel), (kMark & 0xFFFFFFu) | 0x40000000u); g.border(m, dp(theme::kCel), dp(3), kMark); }
        // e eles, a seguir o dedo, um pouco levantados
        const float up = count() == 1 ? 1.1f : 1.f, h = v.row.h * up, w = (v.cell - dp(3)) * up;
        const Box c{x_ - inX_ * up + dp(1.5f), y_ - inY_ * up - dp(9), static_cast<float>(count()) * v.cell * up - dp(3), h};
        g.rrect(Box{c.x - dp(2), c.y - dp(1), c.w + dp(4), c.h + dp(4)}, dp(4), 0x60000000u);
        g.rrect(c, dp(theme::kCel), theme::kBar);
        const std::vector<int64_t>& f = S.document().layers[static_cast<size_t>(S.layer())].frames;
        for (int i = 0; i < count(); ++i) {
            const Box one{c.x + static_cast<float>(i) * v.cell * up, c.y, w, h};
            if (one.x + one.w > v.strip.x && one.x < v.strip.x + v.strip.w) photo(f[static_cast<size_t>(first_ + i)], one);
        }
        g.border(c, dp(theme::kCel), dp(2), theme::kBlue);
        if (count() > 1) pill(g, std::to_string(count()), std::max(v.strip.x + dp(11), std::min(x_, v.strip.x + v.strip.w - dp(11))), c.y + c.h - dp(9));
    }
private:
    static constexpr uint32_t kMark = 0xFF9B4458u;  // o vermelho do Kotlin: não se confunde com a escolha
    enum class Mode { None, Extend, Carry };
    float dp(float v) const { return v * d_; }
    static int size(const app::Session& S) { return static_cast<int>(S.document().layers[static_cast<size_t>(S.layer())].frames.size()); }
    static int base(const app::Session& S, int layer) { return static_cast<int>(S.document().startOf(S.document().layers[static_cast<size_t>(layer)])); }
    void pill(Painter& g, const std::string& s, float cx, float cy) const {
        const float ts = dp(10.5f), tw = font_.width(s, ts), w = std::max(dp(16), tw + dp(10));
        const Box b{cx - w * 0.5f, cy - dp(7.5f), w, dp(15)};
        g.rrect(b, dp(7.5f), theme::kBlue);
        g.text(font_, s, b.x + (b.w - tw) * 0.5f, b.y + b.h * 0.5f + ts * 0.36f, ts, theme::kWhite);
    }

    const float& d_;
    const font::Font& font_;
    int64_t layer_ = -1;
    int first_ = 0, last_ = 0, anchor_ = 0, at_ = 0, onto_ = 0;  // frames da camada; e a camada onde caem
    bool moving_ = false, armed_ = false;
    Mode mode_ = Mode::None;
    float x_ = 0, y_ = 0, inX_ = 0, inY_ = 0;  // o dedo, e onde pegou neles
};

}  // namespace studio::ui::frames
