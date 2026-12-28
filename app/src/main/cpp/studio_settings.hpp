// As definições da aplicação, abertas na lista dos projetos: a arrumação da interface (com pré-visualização, onde se arrastam os botões, a
// timeline e as ferramentas), a transparência, a cor da interface e a de destaque. Vê-se tudo logo, mas só fica quando se confirma; sair é cancelar.
#pragma once
#include <cmath>
#include <string>
#include <utility>
#include <vector>

#include "studio_glyphs.hpp"
#include "studio_lang.hpp"
#include "studio_organize.hpp"
#include "studio_tones.hpp"

namespace studio::settings {

using ui::Box;
using ui::Painter;
using ui::Sign;
namespace theme = ui::theme;

/** O que aqui se escolhe. */
struct Choice {
    organize::Look look;
    tones::Tone tone;
    int tongue = lang::kAuto;  // a língua
    bool operator==(const Choice& o) const { return look == o.look && tone == o.tone && tongue == o.tongue; }
};

enum class Btn : int { None, Board, Side, Opacity, Tone, Hue, Accent, AccentHue, Reset, Done, Back, Tongue, Speak };
enum class End : int { Open, Kept, Left };

class Settings {
public:
    static constexpr int64_t kHoldMs = 420;

    Settings(const float& density, const font::Font& f) : density_(density), font_(f) {}
    void layout(int w, int h) { w_ = static_cast<float>(w); h_ = static_cast<float>(h); }

    void open(const Choice& now) {
        was_ = now;
        tone_ = now.tone;
        listed_ = false;
        lang::state().chosen = now.tongue;
        board_.open(now.look);
        ptr_ = -1; down_ = Zone{}; tried_ = false; told_.clear();
        tones::wear(tone_);
    }
    /** Sai sem guardar: volta a cor que estava. */
    void leave() { tones::wear(was_.tone); lang::state().chosen = was_.tongue; listed_ = false; ptr_ = -1; }
    Choice choice() const { return Choice{board_.look, tone_, lang::state().chosen}; }
    const organize::Board& board() const { return board_; }
    /** O nome do desenho que se está a segurar; lê-se uma vez. */
    std::string takeTold() { return std::exchange(told_, std::string()); }
    bool waiting() const { return ptr_ >= 0 && down_.b == Btn::Side; }

    bool tick(int64_t t) {
        const float dt = static_cast<float>(std::max<int64_t>(0, std::min<int64_t>(50, t - last_)));
        last_ = t;
        if (waiting() && !held_ && t - downT_ >= kHoldMs) {
            static constexpr const char* kSides[4] = {"Timeline em cima", "Timeline em baixo", "Ferramentas à esquerda", "Ferramentas à direita"};
            held_ = true;
            told_ = tr(kSides[down_.i]);
            return true;
        }
        return moving_ = board_.tick(dt);
    }
    bool moving() const { return moving_; }

    /** Um toque; diz como ficou. [action]: 0 desce, 1 move, 2 sobe, 3 cancela. */
    End touch(int action, int id, float x, float y, int64_t t) {
        if (action == 0) {
            if (ptr_ >= 0) return End::Open;
            ptr_ = id; downT_ = t; held_ = false; x0_ = x; y0_ = y;
            down_ = Zone{};
            for (const Zone& z : zones()) if (z.box.has(x, y)) down_ = z;
            place();
            if (down_.b == Btn::Board) { board_.down(x, y); tried_ = tried_ || board_.holding(); }
            slide(x);
            return End::Open;
        }
        if (id != ptr_ && action != 3) return End::Open;
        if (action == 1) {
            if (down_.b == Btn::Board && (dragged_ || std::hypot(x - x0_, y - y0_) > dp(6))) { dragged_ = moving_ = true; board_.drag(x, y); }
            slide(x);
            return End::Open;
        }
        const Zone d = down_;
        const bool same = action == 2 && !held_ && d.box.has(x, y);
        if (d.b == Btn::Board) { board_.up(action == 2 && dragged_); moving_ = true; }
        ptr_ = -1; down_ = Zone{}; dragged_ = false;
        if (!same) return End::Open;
        if (listed_) {  // a lista das línguas: escolher ou tocar fora fecha
            listed_ = false;
            if (d.b == Btn::Speak && d.i >= 0) lang::state().chosen = d.i - 1;
            return End::Open;
        }
        if (d.b == Btn::Tongue) {
            listed_ = true;
        } else if (d.b == Btn::Side) {
            organize::Look l = board_.look;
            if (d.i < 2) l.bottom = d.i == 1; else l.right = d.i == 3;
            board_.change(l);
            moving_ = true;
        } else if (d.b == Btn::Tone) {
            tone_.which = d.i;
            tone_.day = tone_.is().day;  // a cor própria continua clara ou escura, como o tema de onde se vem
            tones::wear(tone_);
        } else if (d.b == Btn::Accent) {
            tone_.act = d.i ? tones::kAccents[d.i - 1].hue : -1;
            tones::wear(tone_);
        } else if (d.b == Btn::Reset) {
            board_.change(organize::Look{});
            tones::wear(tone_ = tones::Tone{});
            lang::state().chosen = lang::kAuto;
            moving_ = true;
        } else if (d.b == Btn::Done) {
            was_ = choice();
            return End::Kept;
        } else if (d.b == Btn::Back) {
            return End::Left;
        }
        return End::Open;
    }

    void draw(Painter& g) {
        g.rrect(Box{0, 0, w_, h_}, 0, theme::kBack);
        g.icon("M20 11H7.83l5.59-5.59L12 4l-8 8 8 8 1.41-1.41L7.83 13H20v-2z", backBox(), dp(20), down_.b == Btn::Back ? theme::kAccent : theme::kInk);
        g.text(font_, tr("Definições"), dp(54), dp(33), dp(18), theme::kStrong);
        key(g, resetBox(), tr("Repor"), Sign::Reset, Btn::Reset, theme::kCell);
        key(g, doneBox(), tr("Confirmar"), Sign::Check, Btn::Done, theme::kBlue);

        {
            const Box b = tongueBox();
            g.rrect(b, dp(theme::kKey), down_.b == Btn::Tongue || listed_ ? theme::kActive : theme::kCell);
            g.icon(kGlobe, Box{b.x + dp(9), b.y, dp(18), b.h}, dp(17), theme::kStrong);
            g.text(font_, lang::kTongueNames[lang::now()], b.x + dp(33), b.y + b.h * 0.5f + dp(theme::kText) * 0.36f, dp(theme::kText), theme::kStrong);
        }
        title(g, tr("Posição"), {}, dp(62));
        static constexpr Sign kSides[4] = {Sign::BarTop, Sign::BarBottom, Sign::ToolsLeft, Sign::ToolsRight};
        for (int i = 0; i < 4; ++i) {
            const Box b = sideBox(i);
            const bool on = i < 2 ? board_.look.bottom == (i == 1) : board_.look.right == (i == 3);
            g.rrect(b, dp(theme::kKey), on ? theme::kAccent : theme::kPaper);
            ui::sign(g, kSides[i], b, dp(18), on ? theme::kDark : theme::kInk);
        }
        title(g, tr("Transparência"), std::to_string(100 - board_.look.opacity) + "%", dp(120));
        const Box o = opacityBox();
        const float x0 = o.x + dp(9), x1 = o.x + o.w - dp(9), cy = o.y + o.h * 0.5f, at = x0 + (x1 - x0) * static_cast<float>(100 - board_.look.opacity) / static_cast<float>(100 - organize::kLeast);
        g.line(x0, cy, x1, cy, dp(4), theme::kOutline);
        g.line(x0, cy, at, cy, dp(4), theme::kBlue);
        g.circle(at, cy, dp(9), theme::kInk);
        title(g, tr("Cor da interface"), tr(tone_.is().name), dp(166));
        for (int i = 0; i < tones::kOwn; ++i) {
            const Box b = toneBox(i);
            const tones::Colors c = tones::colors(tones::Tone{i, tone_.hue});
            g.rrect(b, dp(theme::kKey), c.bar);
            g.circle(b.x + b.w * 0.5f, b.y + b.h * 0.5f, dp(6), c.act);
            g.border(b, dp(theme::kKey), tone_.which == i ? dp(2) : dp(1), tone_.which == i ? theme::kAccent : theme::kPress);
        }
        hues(g, hueBox(), tone_.hue, tone_.which == tones::kOwn, [](float hue) { return tones::fromHsl(hue, 0.55f, 0.55f); });
        title(g, tr("Cor de destaque"), tr(tone_.accentName().c_str()), dp(277));
        for (int i = 0; i <= tones::kAccentCount; ++i) {
            const Box b = accentBox(i);
            const float cx = b.x + b.w * 0.5f, cy = b.y + b.h * 0.5f;
            const bool on = tone_.act == (i ? tones::kAccents[i - 1].hue : -1);
            if (on) g.circle(cx, cy, dp(13), theme::kInk);
            if (on) g.circle(cx, cy, dp(11.5f), theme::kBack);
            const tones::Colors c = tones::plain(tone_);
            if (!i) g.circle(cx, cy, dp(9.5f), c.outline);  // a que acompanha a interface: a cor dela, com o destaque no meio
            g.circle(cx, cy, dp(i ? 9.5f : 5.5f), i ? tones::actOf(static_cast<float>(tones::kAccents[i - 1].hue)) : c.act);
        }
        bool named = tone_.act < 0;
        for (const tones::Accent& a : tones::kAccents) named = named || a.hue == tone_.act;
        hues(g, accentHueBox(), std::max(0, tone_.act), !named, tones::actOf);
        preview(g);
        if (!listed_) return;
        const Box m = listBox();
        g.rrect(m, dp(theme::kPanel), theme::kBar);
        for (int i = 0; i <= lang::kTongues; ++i) {
            const Box b = rowBox(i);
            const bool on = lang::state().chosen == i - 1;
            if (on || (down_.b == Btn::Speak && down_.i == i)) g.rrect(b, dp(theme::kKey), theme::kTintOn);
            const std::string name = i ? std::string(lang::kTongueNames[i - 1]) : lang::with(tr("Automático (%)"), {lang::kTongueNames[lang::state().device]});
            g.text(font_, name, b.x + dp(12), b.y + b.h * 0.5f + dp(theme::kText) * 0.36f, dp(theme::kText), theme::kInk);
            if (on) ui::sign(g, Sign::Check, Box{b.x + b.w - dp(28), b.y, dp(20), b.h}, dp(16), theme::kInk);
        }
    }

    /** Onde está um comando (para os testes). */
    Box boxOf(Btn b, int i = 0) const {
        for (const Zone& z : zones()) if (z.b == b && z.i == i) return z.box;
        return {};
    }

private:
    struct Zone { Box box{}; Btn b = Btn::None; int i = 0; };

    /** Uma régua de matizes; [on]: é ela que manda. */
    template <class Color> void hues(Painter& g, const Box& h, int hue, bool on, const Color& color) const {
        const float hy = h.y + h.h * 0.5f;
        constexpr int kSteps = 72;
        for (int i = 0; i < kSteps; ++i) {
            const float a = h.x + dp(9) + (h.w - dp(18)) * static_cast<float>(i) / kSteps, b = h.x + dp(9) + (h.w - dp(18)) * static_cast<float>(i + 1) / kSteps;
            g.rrect(Box{std::floor(a), hy - dp(5), std::ceil(b) - std::floor(a), dp(10)}, 0.f, color(static_cast<float>(i) * 360.f / kSteps));
        }
        const float hx = h.x + dp(9) + (h.w - dp(18)) * static_cast<float>(hue) / 359.f;
        g.circle(hx, hy, dp(on ? 11 : 9), on ? theme::kWhite : 0xB0FFFFFFu);
        g.circle(hx, hy, dp(on ? 8 : 6.5f), color(static_cast<float>(hue)));
    }

    float dp(float v) const { return v * density_; }
    static constexpr const char* kGlobe = "M11.99 2C6.47 2 2 6.48 2 12s4.47 10 9.99 10C17.52 22 22 17.52 22 12S17.52 2 11.99 2zm6.93 6h-2.95c-.32-1.25-.78-2.45-1.38-3.56 1.84.63 3.37 1.91 4.33 3.56zM12 4.04c.83 1.2 1.48 2.53 1.91 3.96h-3.82c.43-1.43 1.08-2.76 1.91-3.96zM4.26 14C4.1 13.36 4 12.69 4 12s.1-1.36.26-2h3.38c-.08.66-.14 1.32-.14 2s.06 1.34.14 2H4.26zm.82 2h2.95c.32 1.25.78 2.45 1.38 3.56-1.84-.63-3.37-1.9-4.33-3.56zm2.95-8H5.08c.96-1.66 2.49-2.93 4.33-3.56C8.81 5.55 8.35 6.75 8.03 8zM12 19.96c-.83-1.2-1.48-2.53-1.91-3.96h3.82c-.43 1.43-1.08 2.76-1.91 3.96zM14.34 14H9.66c-.09-.66-.16-1.32-.16-2s.07-1.35.16-2h4.68c.09.65.16 1.32.16 2s-.07 1.34-.16 2zm.25 5.56c.6-1.11 1.06-2.31 1.38-3.56h2.95c-.96 1.65-2.49 2.93-4.33 3.56zM16.36 14c.08-.66.14-1.32.14-2s-.06-1.34-.14-2h3.38c.16.64.26 1.31.26 2s-.1 1.36-.26 2h-3.38z";
    static constexpr float kSide = 196.f;
    float column() const { return w_ - dp(16 + kSide); }
    Box backBox() const { return Box{dp(10), dp(9), dp(36), dp(36)}; }
    Box doneBox() const { return Box{w_ - dp(16 + 122), dp(10), dp(122), dp(34)}; }
    Box resetBox() const { return Box{doneBox().x - dp(10 + 92), dp(10), dp(92), dp(34)}; }
    Box four(int i, float y, float h) const { const float w = (dp(kSide) - 3 * dp(6)) / 4.f; return Box{column() + static_cast<float>(i) * (w + dp(6)), y, w, h}; }
    Box tongueBox() const { return Box{resetBox().x - dp(10 + 116), dp(10), dp(116), dp(34)}; }
    Box listBox() const { const float w = dp(232), h = dp(8) + static_cast<float>(lang::kTongues + 1) * dp(36); return Box{std::round((w_ - w) * 0.5f), std::round((h_ - h) * 0.5f), w, h}; }
    Box rowBox(int i) const { const Box m = listBox(); return Box{m.x + dp(4), m.y + dp(4) + static_cast<float>(i) * dp(36), m.w - dp(8), dp(36)}; }
    Box sideBox(int i) const { return four(i, dp(80), dp(34)); }
    Box opacityBox() const { return Box{column(), dp(134), dp(kSide), dp(28)}; }
    Box toneBox(int i) const { const float w = (dp(kSide) - 4 * dp(6)) / 5.f; return Box{column() + static_cast<float>(i % 5) * (w + dp(6)), dp(184) + static_cast<float>(i / 5) * dp(33), w, dp(28)}; }
    Box hueBox() const { return Box{column(), dp(247), dp(kSide), dp(26)}; }
    Box accentBox(int i) const { const float w = dp(kSide) / (tones::kAccentCount + 1); return Box{column() + static_cast<float>(i) * w, dp(294), w, dp(28)}; }
    Box accentHueBox() const { return Box{column(), dp(324), dp(kSide), dp(28)}; }
    Box room() const { const float w = column() - dp(16 + 16); return Box{dp(16), dp(66), w, std::min(h_ - dp(66 + 14), w * h_ / std::max(1.f, w_))}; }  // encostada em cima, como a coluna ao lado
    void place() { board_.layout(room(), w_, h_, density_); }

    std::vector<Zone> zones() const {
        std::vector<Zone> z{{room(), Btn::Board}, {backBox(), Btn::Back}, {resetBox(), Btn::Reset}, {doneBox(), Btn::Done}, {opacityBox(), Btn::Opacity}, {hueBox(), Btn::Hue}, {accentHueBox(), Btn::AccentHue}, {tongueBox(), Btn::Tongue}};
        for (int i = 0; i < 4; ++i) z.push_back({sideBox(i), Btn::Side, i});
        for (int i = 0; i < tones::kOwn; ++i) z.push_back({toneBox(i), Btn::Tone, i});
        for (int i = 0; i <= tones::kAccentCount; ++i) z.push_back({accentBox(i), Btn::Accent, i});
        if (listed_) {
            z.push_back({Box{0, 0, w_, h_}, Btn::Speak, -1});
            for (int i = 0; i <= lang::kTongues; ++i) z.push_back({rowBox(i), Btn::Speak, i});
        }
        return z;
    }
    void slide(float x) {
        const Box& b = down_.box;
        const float u = std::max(0.f, std::min(1.f, (x - b.x - dp(9)) / std::max(1.f, b.w - dp(18))));
        if (down_.b == Btn::Opacity) board_.look.opacity = 100 - static_cast<int>(std::lround(u * static_cast<float>(100 - organize::kLeast)));
        if (down_.b == Btn::Hue) { tone_.which = tones::kOwn; tone_.hue = static_cast<int>(std::lround(u * 359.f)); tones::wear(tone_); }
        if (down_.b == Btn::AccentHue) { tone_.act = static_cast<int>(std::lround(u * 359.f)); tones::wear(tone_); }
    }

    void title(Painter& g, const char* s, const std::string& value, float y) const {
        const float ts = dp(theme::kNote);
        g.text(font_, s, column(), y + ts, ts, theme::kSoft);
        if (!value.empty()) g.text(font_, value, column() + dp(kSide) - font_.width(value, ts), y + ts, ts, theme::kInk);
    }
    void key(Painter& g, const Box& b, const char* s, Sign icon, Btn k, uint32_t color) const {
        const bool on = down_.b == k;
        const uint32_t ink = on ? theme::kDark : color == theme::kBlue ? theme::kWhite : theme::kStrong;
        const float ts = dp(theme::kText), wide = font_.width(s, ts) + dp(22), x = b.x + (b.w - wide) * 0.5f;
        g.rrect(b, dp(theme::kKey), on ? theme::kAccent : color);
        ui::sign(g, icon, Box{x - dp(2), b.y, dp(18), b.h}, dp(17), ink);
        g.text(font_, s, x + dp(22), b.y + b.h * 0.5f + ts * 0.36f, ts, ink);
    }

    /** O ecrã de desenho em ponto pequeno: a folha e um traço por trás, para se ver a transparência. */
    void preview(Painter& g) {
        organize::Board& b = board_;
        place();
        const float k = b.k();
        const Box& s = b.screen();
        g.clip(s);
        g.rrect(s, 0.f, tones::colors(tone_).around);
        const float ph = s.h * 0.92f, pw = std::min(s.w * 0.86f, ph * 16.f / 9.f);
        g.rrect(Box{s.x + (s.w - pw) * 0.5f, s.y + (s.h - ph) * 0.5f, pw, ph}, 0.f, theme::kWhite);
        float px = 0, py = 0;
        for (int i = 0; i <= 60; ++i) {
            const float u = static_cast<float>(i) / 60.f, x = s.x + s.w * (0.02f + 0.96f * u), y = s.y + s.h * (0.5f + 0.42f * std::sin(u * 12.6f));
            if (i) g.line(px, py, x, y, dp(5) * k, 0xFF4A4E56u);
            px = x; py = y;
        }
        const uint32_t back = (theme::kBar & 0xFFFFFFu) | static_cast<uint32_t>(b.look.opacity * 255 / 100) << 24;
        for (const Box& c : {b.bar(), b.panel()}) g.rrect(c, dp(theme::kPanel) * k, back);
        const Box B = b.bar();
        for (int row = 0; row < 2; ++row) {
            const float y = B.y + (dp(4) + static_cast<float>(row) * dp(33)) * k, right = B.x + B.w - dp(70) * k;
            const Box n{B.x + dp(37) * k, y, dp(92) * k, dp(30) * k};
            g.rrect(n, dp(theme::kKey) * k, row ? theme::kTint : theme::kTintOn);
            g.text(font_, row ? tr("Camada 1") : tr("Camada 2"), n.x + dp(8) * k, n.y + n.h * 0.5f + dp(4) * k, dp(11) * k, theme::kStrong);
            for (float x = B.x + dp(133.5f) * k; x + dp(38) * k <= right; x += dp(41) * k) g.rrect(Box{x, y, dp(38) * k, dp(30) * k}, dp(theme::kCel) * k, theme::kTint);
        }
        const int to = b.target();
        if (to >= 0) { const Box t = b.homes()[static_cast<size_t>(to)]; g.rrect(t.inset(-dp(2) * k), dp(theme::kKey) * k, theme::kBlue); }
        for (int i = 0; i < organize::kSlots; ++i) if (!b.carried(i)) button(g, b.look.places[static_cast<size_t>(i)], b.shown(i), k);
        for (int i = 0; i < organize::kSlots; ++i) {
            if (!b.carried(i)) continue;
            Box c = b.shown(i);
            c = Box{c.x + c.w * 0.5f - dp(18) * k, c.y - dp(3) * k, dp(36) * k, dp(36) * k};  // na mão fica um pouco maior
            g.rrect(c, dp(theme::kKey) * k, theme::kBar);
            button(g, b.look.places[static_cast<size_t>(i)], c, k * 1.2f);
            g.border(c, dp(theme::kKey) * k, dp(1.5f), theme::kBlue);
        }
        g.unclip();
        if (!tried_) {
            const char* const hint = tr("Arrasta os botões, a timeline ou as ferramentas");
            const float hs = dp(theme::kNote), hw = font_.width(hint, hs) + dp(20);
            const Box h{s.x + (s.w - hw) * 0.5f, s.y + (s.h - dp(26)) * 0.5f, hw, dp(26)};
            g.rrect(h, dp(theme::kKey), 0xE01B1E24u);
            g.text(font_, hint, h.x + dp(10), h.y + h.h * 0.5f + hs * 0.36f, hs, theme::kWhite);
        }
    }
    void button(Painter& g, int which, const Box& b, float k) const {
        if (static_cast<ui::Tool>(which) == ui::Tool::Swatch) {
            g.circle(b.x + b.w * 0.5f, b.y + b.h * 0.5f, dp(15) * k, theme::kInk);
            g.circle(b.x + b.w * 0.5f, b.y + b.h * 0.5f, dp(13) * k, 0xFF26282Cu);
            return;
        }
        g.rrect(b, dp(theme::kKey) * k, theme::kTint);
        ui::glyph(g, static_cast<ui::Tool>(which), b, dp(b.w > dp(35) * k ? 18.f : 15.f) * k, dp(k), theme::kInk);
    }

    const float& density_;
    const font::Font& font_;
    float w_ = 1, h_ = 1;
    organize::Board board_;
    tones::Tone tone_;
    Choice was_;
    Zone down_;
    int ptr_ = -1;
    float x0_ = 0, y0_ = 0;
    int64_t downT_ = 0, last_ = 0;
    bool listed_ = false;  // a lista das línguas está aberta
    bool held_ = false, dragged_ = false, tried_ = false, moving_ = false;
    std::string told_;
};

}  // namespace studio::settings
