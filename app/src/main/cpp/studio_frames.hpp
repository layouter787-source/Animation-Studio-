// Vários frames escolhidos na timeline, de uma só camada: onde ficam, as pontas, o menu, a cópia na mão e a marca de onde vai cair.
// Aqui só se decide o que o dedo quer; quem muda o projeto é a sessão, num passo de desfazer por ação.
#pragma once
#include <algorithm>
#include <cmath>
#include <string>

#include "studio_app.hpp"
#include "studio_signs.hpp"

namespace studio::ui::frames {

enum class Part : int { Body, Left, Right, Card, Menu };
enum Act : int { Copy, Twice, Erase, Leave, kActs };

struct View {
    Box bar, strip, row;     // [row]: a linha da camada, mesmo que esteja meio fora da lista
    float cell = 1, scroll = 0;
    bool above = false;      // o menu cabe por cima (e não por baixo) da linha
};

class Pick {
public:
    Pick(const float& density, const font::Font& f) : d_(density), font_(f) {}

    /** Há frames escolhidos (e a camada deles continua a ser a ativa, com esses frames)? */
    bool on(const app::Session& S) const {
        return layer_ >= 0 && S.isOpen() && !S.playing() && S.layerId() == layer_ && first_ >= 0 && last_ >= first_ && last_ < size(S);
    }
    void clear() { layer_ = -1; mode_ = Mode::None; copying_ = false; }
    bool holding() const { return mode_ != Mode::None; }
    bool copying() const { return copying_; }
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
        copying_ = false;
        mode_ = Mode::Extend;
        x_ = x;
    }
    /** O dedo começou a arrastar numa parte da escolha. */
    void grab(Part p) {
        if (p == Part::Menu) return;
        mode_ = !copying_ && p == Part::Left ? Mode::Left : !copying_ && p == Part::Right ? Mode::Right : Mode::Carry;
        if (!copying_) at_ = first_;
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
    /** O dedo levantou. [keep] = false: não se larga nada. */
    void drop(app::Session& S, bool keep) {
        const bool carried = mode_ == Mode::Carry;
        mode_ = Mode::None;
        if (carried && keep) land(S);
        else if (carried && copying_) at_ = last_ + 1;
    }
    /** Copiar: a cópia fica à espera a seguir à escolha, para se arrastar (ou tocar nela, e fica logo ali). */
    void copy() { copying_ = true; at_ = last_ + 1; }
    /** Larga o que se leva em [target]; a escolha passa a ser o que caiu. */
    bool land(app::Session& S) {
        const int n = count();
        const bool copied = copying_;
        copying_ = false;
        if (copied ? !S.copyFrames(first_, last_, at_) : !S.moveFrames(first_, last_, at_)) return false;
        first_ = copied || at_ <= first_ ? at_ : at_ - n;
        last_ = first_ + n - 1;
        return true;
    }
    bool twice(app::Session& S) { copy(); return land(S); }
    bool erase(app::Session& S) { const bool ok = S.removeFrames(first_, last_); clear(); return ok; }

    /** Com a cópia à espera no fim da fita, a fita precisa deste espaço a mais. */
    float room(const app::Session& S, float cell) const { return on(S) && copying_ ? cardW(cell) + dp(6) : 0.f; }
    /** Os frames escolhidos, em píxeis (podem passar da fita). */
    Box range(const app::Session& S, const View& v) const {
        return Box{v.strip.x - v.scroll + static_cast<float>(base(S) + first_) * v.cell, v.row.y, static_cast<float>(count()) * v.cell, v.row.h};
    }
    Box menu(const app::Session& S, const View& v) const {
        const Box r = range(S, v);
        const float w = dp(copying_ ? 128 : 60 + 33 * kActs);
        const float x0 = std::max(r.x, v.strip.x), x1 = std::min(r.x + r.w, v.strip.x + v.strip.w);
        return Box{std::max(v.bar.x + dp(4), std::min((x0 + x1 - w) * 0.5f, v.bar.x + v.bar.w - dp(4) - w)), v.row.y + (v.above ? -dp(33) : dp(33)), w, dp(30)};
    }
    Box action(const Box& m, int i) const { return copying_ ? Box{m.x + m.w - dp(33), m.y, dp(33), m.h} : Box{m.x + dp(60) + static_cast<float>(i) * dp(33), m.y, dp(33), m.h}; }

    template <class Add> void zones(const app::Session& S, const View& v, Add&& add) const {
        const Box r = range(S, v);
        const auto put = [&](Box b, Part p, int i = -1) {
            const float x0 = std::max(b.x, v.strip.x), x1 = std::min(b.x + b.w, v.strip.x + v.strip.w);
            if (x1 > x0) add(Box{x0, b.y, x1 - x0, b.h}, p, i);
        };
        put(r, Part::Body);
        if (copying_) put(card(S, v), Part::Card);
        else {  // as pontas apanham-se por fora e um bocado por dentro, sem tapar o meio
            const float in = std::min(dp(16), r.w * 0.3f), out = dp(14);
            put(Box{r.x - out, r.y, out + in, r.h}, Part::Left);
            put(Box{r.x + r.w - in, r.y, in + out, r.h}, Part::Right);
        }
        if (holding()) return;
        const Box m = menu(S, v);
        add(m, Part::Menu, -1);
        for (int i = copying_ ? Leave : Copy; i < kActs; ++i) add(action(m, i), Part::Menu, i);
    }

    /** [photo]: pinta a miniatura de um desenho numa caixa. */
    template <class Photo> void draw(Painter& g, const app::Session& S, const View& v, Photo&& photo) const {
        const Box r = range(S, v);
        g.rrect(r, dp(8), mode_ == Mode::Carry && !copying_ ? 0xA01B1E24u : 0x503B82F6u);
        g.border(r, dp(8), dp(2.5f), theme::kBlue);
        if (!copying_ && mode_ != Mode::Carry)
            for (const float x : {r.x, r.x + r.w - dp(8)}) {
                g.rrect(Box{x, r.y, dp(8), r.h}, dp(4), theme::kBlue);
                g.rrect(Box{x + dp(3.25f), r.y + r.h * 0.3f, dp(1.5f), r.h * 0.4f}, dp(0.75f), theme::kWhite);
            }
        if (!copying_ && mode_ != Mode::Carry) return;
        const float mark = v.strip.x - v.scroll + static_cast<float>(base(S) + at_) * v.cell;
        const Box c = card(S, v);
        g.rrect(Box{c.x - dp(2), c.y - dp(1), c.w + dp(4), c.h + dp(4)}, dp(9), 0x60000000u);
        g.rrect(c, dp(8), theme::kBar);
        photo(S.document().layers[static_cast<size_t>(S.layer())].frames[static_cast<size_t>(first_)], c);
        g.border(c, dp(8), dp(2), theme::kBlue);
        const std::string n = std::to_string(count());
        const float ts = dp(10.5f), w = std::max(dp(16), font_.width(n, ts) + dp(8));
        const Box b{c.x + c.w - w - dp(2), c.y + c.h - dp(17), w, dp(15)};
        g.rrect(b, dp(7.5f), theme::kBlue);
        g.text(font_, n, b.x + (b.w - font_.width(n, ts)) * 0.5f, b.y + b.h * 0.5f + ts * 0.36f, ts, theme::kWhite);
        // a marca por cima de tudo: é ali que cai
        g.rrect(Box{mark - dp(3), v.row.y - dp(2), dp(6), v.row.h + dp(4)}, dp(3), theme::kDark);
        g.rrect(Box{mark - dp(1.75f), v.row.y - dp(1), dp(3.5f), v.row.h + dp(2)}, dp(1.75f), kMark);
    }
    template <class Down> void drawMenu(Painter& g, const app::Session& S, const View& v, Down&& down) const {
        if (mode_ == Mode::Carry) return;
        static constexpr Sign kSigns[kActs] = {Sign::Copy, Sign::Twice, Sign::Trash, Sign::Close};
        const Box m = menu(S, v);
        g.rrect(m, dp(9), theme::kBar);
        g.border(m, dp(9), dp(1.5f), theme::kBlue);
        const float ts = dp(11);
        g.text(font_, copying_ ? "Arrasta a cópia" : std::to_string(count()) + (count() == 1 ? " frame" : " frames"), m.x + dp(9), m.y + m.h * 0.5f + ts * 0.36f, ts, theme::kWhite);
        for (int i = copying_ ? Leave : Copy; i < kActs; ++i) {
            const Box b = action(m, i);
            if (down(i)) g.rrect(b, dp(9), theme::kTintOn);
            sign(g, kSigns[i], b, dp(17), theme::kInk);
        }
    }

private:
    static constexpr uint32_t kMark = 0xFFFFC24Bu;  // de outra cor: não se confunde com a escolha
    enum class Mode { None, Extend, Left, Right, Carry };
    float dp(float v) const { return v * d_; }
    static int size(const app::Session& S) { return static_cast<int>(S.document().layers[static_cast<size_t>(S.layer())].frames.size()); }
    static int base(const app::Session& S) { return static_cast<int>(S.document().startOf(S.document().layers[static_cast<size_t>(S.layer())])); }
    float cardW(float cell) const { return std::max(dp(30), std::min(dp(44), cell)); }
    /** O que se leva: um cartão com o primeiro desenho e quantos são. Na mão anda com o dedo. */
    Box card(const app::Session& S, const View& v) const {
        const float w = cardW(v.cell);
        if (mode_ == Mode::Carry) return Box{std::max(v.strip.x, std::min(x_ - w * 0.5f, v.strip.x + v.strip.w - w)), v.row.y + std::max(-dp(8), std::min(dp(8), y_ - v.row.y - v.row.h * 0.5f)), w, v.row.h};
        return Box{v.strip.x - v.scroll + static_cast<float>(base(S) + at_) * v.cell + dp(4), v.row.y, w, v.row.h};
    }

    const float& d_;
    const font::Font& font_;
    int64_t layer_ = -1;
    int first_ = 0, last_ = 0, anchor_ = 0, at_ = 0;  // frames da camada
    bool copying_ = false;
    Mode mode_ = Mode::None;
    float x_ = 0, y_ = 0;
};

}  // namespace studio::ui::frames
