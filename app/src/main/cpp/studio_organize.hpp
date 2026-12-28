// A arrumação da interface: em que sítio está cada botão, de que lado ficam a timeline e as ferramentas, e a transparência dos painéis.
// Um só cálculo dos lugares (slots) serve o ecrã e a pré-visualização, por isso o que se vê ao arrumar é o que fica.
// Os botões trocam sempre de lugar entre si: nenhum se pode perder.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>

#include "studio_painter.hpp"

namespace studio::organize {

using ui::Box;

constexpr int kSlots = 16, kBarSlots = 6;  // os 6 primeiros são da timeline; o último é o do cimo das ferramentas (a cor)
constexpr int kLeast = 60;                             // opacidade mínima: daí para baixo não se lê

struct Look {
    bool bottom = false, right = false;
    int opacity = 90;                    // dos painéis, em %
    std::array<int, kSlots> places{{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15}};  // que botão está em cada lugar
    bool operator==(const Look& o) const { return bottom == o.bottom && right == o.right && opacity == o.opacity && places == o.places; }
    /** Só se aceita uma ordem em que cada botão aparece uma vez. */
    bool arrange(const int* order) {
        std::array<bool, kSlots> seen{};
        for (int i = 0; i < kSlots; ++i) {
            if (order[i] < 0 || order[i] >= kSlots || seen[static_cast<size_t>(order[i])]) return false;
            seen[static_cast<size_t>(order[i])] = true;
        }
        std::copy(order, order + kSlots, places.begin());
        return true;
    }
};

/** O painel das ferramentas, em dp: a largura de um botão e a de tudo. O dono achou-o estreito com botões de 30. */
constexpr float kTool = 40, kPanelW = 4 + kTool + 3 + kTool + 4, kPanelH = 203;

/** Os lugares dos botões na barra e no painel. [dp] = píxeis por dp. */
inline std::array<Box, kSlots> slots(const Box& bar, const Box& panel, float dp) {
    std::array<Box, kSlots> s;
    const float cell = 30 * dp, step = 33 * dp, rx = bar.x + bar.w - 67 * dp;
    for (int i = 0; i < 2; ++i) s[static_cast<size_t>(i)] = Box{bar.x + 4 * dp, bar.y + 4 * dp + static_cast<float>(i) * step, cell, cell};
    for (int i = 0; i < 4; ++i) s[static_cast<size_t>(2 + i)] = Box{rx + static_cast<float>(i % 2) * step, bar.y + 4 * dp + static_cast<float>(i / 2) * step, cell, cell};
    size_t at = kBarSlots;
    for (int row = 1; row <= 5; ++row) {
        const float y = panel.y + 4 * dp + static_cast<float>(row) * step;
        if (row == 4) { s[at++] = Box{panel.x + 4 * dp, y, (2 * kTool + 3) * dp, cell}; continue; }
        s[at++] = Box{panel.x + 4 * dp, y, kTool * dp, cell};
        s[at++] = Box{panel.x + (7 + kTool) * dp, y, kTool * dp, cell};
    }
    s[at] = Box{panel.x + (kPanelW - 30) * 0.5f * dp, panel.y + 4 * dp, cell, cell};
    return s;
}

/** A pré-visualização onde se arruma: arrastam-se os botões, a timeline e as ferramentas. Só vale quando se confirma. */
class Board {
public:
    Look look;

    void open(const Look& now) { look = now; held_ = Held::None; over_ = -1; off_ = {}; barOff_ = 0; panelOff_ = {}; }
    /** [room]: onde cabe. O ecrã tem [w] x [h] píxeis. */
    void layout(const Box& room, float w, float h, float dp) {
        k_ = std::min(room.w / w, room.h / h);
        w_ = w; h_ = h; dp_ = dp;
        screen_ = Box{std::round(room.x + (room.w - w * k_) * 0.5f), std::round(room.y + (room.h - h * k_) * 0.5f), std::round(w * k_), std::round(h * k_)};
    }
    float k() const { return k_; }
    const Box& screen() const { return screen_; }
    Box bar() const { Box b = barHome(); b.y += held_ == Held::Bar ? y_ - y0_ : barOff_; return b; }
    Box panel() const { Box b = panelHome(); b.x += held_ == Held::Panel ? x_ - x0_ : panelOff_[0]; b.y += held_ == Held::Panel ? 0.f : panelOff_[1]; return b; }
    std::array<Box, kSlots> homes() const { return slots(bar(), panel(), dp_ * k_); }
    /** Onde se desenha o botão do lugar [i] (a deslizar para lá, ou debaixo do dedo). */
    Box shown(int i) const {
        Box b = rest(i);
        const auto& o = off_[static_cast<size_t>(i)];
        b.x += o[0]; b.y += o[1];
        if (carried(i)) { b.x += x_ - x0_; b.y += y_ - y0_; }
        return b;
    }
    bool carried(int i) const { return held_ == Held::Button && from_ == i; }
    /** O lugar onde vai cair o que se arrasta; -1 = nenhum. */
    int target() const {
        if (held_ != Held::Button || !moved_) return -1;
        const auto all = homes();
        int best = -1;
        float near = 26 * dp_ * k_;
        for (int i = 0; i < kSlots; ++i) {
            const Box& b = all[static_cast<size_t>(i)];
            const float dx = std::max({b.x - x_, 0.f, x_ - b.x - b.w}), dy = std::max({b.y - y_, 0.f, y_ - b.y - b.h}), d = std::hypot(dx, dy) + (dx + dy > 0 ? 0.01f : 0.f);
            if (d < near) { near = d; best = i; }
        }
        return best == from_ ? -1 : best;
    }
    bool holding() const { return held_ != Held::None; }

    void down(float x, float y) {
        x_ = x0_ = x; y_ = y0_ = y; moved_ = false;
        held_ = Held::None;
        const auto all = homes();
        for (int i = 0; i < kSlots; ++i) if (all[static_cast<size_t>(i)].inset(-1.5f * dp_ * k_).has(x, y)) { held_ = Held::Button; from_ = i; return; }
        if (bar().inset(-4 * dp_).has(x, y)) { held_ = Held::Bar; barOff_ = 0; }
        else if (panel().inset(-4 * dp_).has(x, y)) { held_ = Held::Panel; panelOff_ = {}; }
    }
    /** Ao passar por cima de outro botão, esse vai logo para o lugar de onde se tirou o da mão: vê-se a troca antes de largar. */
    void drag(float x, float y) {
        x_ = x; y_ = y; moved_ = true;
        const int now = target(), was = over_;
        if (now == was) return;
        const Box a = shown(std::max(0, was)), b = shown(std::max(0, now));
        over_ = now;
        if (was >= 0) glide(was, a);
        if (now >= 0) glide(now, b);
    }
    /** Larga; [keep] = false deixa tudo como estava. */
    void up(bool keep) {
        const Held was = held_;
        if (was == Held::Button) {
            const int over = over_, to = keep ? over : -1;
            const Box a = shown(from_), b = shown(std::max(0, over));
            held_ = Held::None;
            over_ = -1;
            if (to >= 0) {
                std::swap(look.places[static_cast<size_t>(from_)], look.places[static_cast<size_t>(to)]);
                glide(to, a);
                glide(from_, b);
            } else {
                glide(from_, a);
                if (over >= 0) glide(over, b);
            }
        } else if (was == Held::Bar) {
            const Box b = bar();
            const bool to = b.y + b.h * 0.5f > screen_.y + screen_.h * 0.5f;
            held_ = Held::None;
            const Box p = panel();
            if (keep) look.bottom = to;
            barOff_ = b.y - barHome().y;
            follow(p);
        } else if (was == Held::Panel) {
            const Box p = panel();
            held_ = Held::None;
            if (keep) look.right = p.x + p.w * 0.5f > screen_.x + screen_.w * 0.5f;
            follow(p);
        }
    }
    /** Passa a [next] a deslizar. */
    void change(const Look& next) {
        const Box b = bar(), p = panel();
        std::array<Box, kSlots> were;
        for (int i = 0; i < kSlots; ++i) were[static_cast<size_t>(look.places[static_cast<size_t>(i)])] = shown(i);
        const Look old = look;
        look = next;
        barOff_ = b.y - barHome().y;
        follow(p);
        for (int i = 0; i < kSlots; ++i) if (old.places[static_cast<size_t>(i)] != look.places[static_cast<size_t>(i)]) glide(i, were[static_cast<size_t>(look.places[static_cast<size_t>(i)])]);
    }
    /** Continua a deslizar? */
    bool tick(float ms) {
        const float f = std::exp(-ms / 70.f);
        bool on = false;
        const auto ease = [&](float& v) { if (v == 0.f) return; v *= f; if (std::fabs(v) < 0.4f) v = 0.f; on = true; };
        for (auto& o : off_) { ease(o[0]); ease(o[1]); }
        ease(barOff_);
        for (float& v : panelOff_) ease(v);
        return on;
    }

private:
    enum class Held : int { None, Button, Bar, Panel };
    Box place(float x, float y, float w, float h) const { return Box{screen_.x + x * k_, screen_.y + y * k_, w * k_, h * k_}; }
    Box barHome() const {
        const float w = std::min(w_ - 16 * dp_, 530 * dp_), h = 71 * dp_;
        return place((w_ - w) * 0.5f, look.bottom ? h_ - 4 * dp_ - h : 4 * dp_, w, h);
    }
    Box panelHome() const {
        const float w = kPanelW * dp_, h = kPanelH * dp_, top = look.bottom ? 0.f : 79 * dp_, room = h_ - 79 * dp_;
        return place(look.right ? w_ - 6 * dp_ - w : 6 * dp_, std::max(top + 13 * dp_, top + (room - h) * 0.5f), w, h);
    }
    /** Onde o botão do lugar [i] acaba por parar. */
    Box rest(int i) const { return homes()[static_cast<size_t>(i >= 0 && i == over_ ? from_ : i)]; }
    void glide(int i, const Box& from) {
        const Box b = rest(i);
        off_[static_cast<size_t>(i)] = {{from.x + from.w * 0.5f - b.x - b.w * 0.5f, from.y - b.y}};
    }
    void follow(const Box& was) { const Box h = panelHome(); panelOff_ = {{was.x - h.x, was.y - h.y}}; }

    Box screen_;
    float k_ = 1.f, w_ = 1, h_ = 1, dp_ = 1;
    Held held_ = Held::None;
    int from_ = 0, over_ = -1;
    bool moved_ = false;
    float x_ = 0, y_ = 0, x0_ = 0, y0_ = 0, barOff_ = 0;
    std::array<float, 2> panelOff_{};
    std::array<std::array<float, 2>, kSlots> off_{};
};

}  // namespace studio::organize
