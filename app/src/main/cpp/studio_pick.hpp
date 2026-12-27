// A caixa à volta do que o laço apanhou: onde estão os cantos e a pega de rodar no ecrã, o que o dedo agarrou e que movimento isso
// dá na folha. Só geometria: quem muda o desenho é studio_dlasso.hpp.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

#include "studio_marks.hpp"
#include "studio_xform.hpp"

namespace studio::pick {

/** A caixa com que se escolheu (na folha) e tudo o que se lhe fez desde então: roda e cresce com o desenho. */
struct Frame {
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    Xform pose;
};

/** O que o dedo agarra. Os cantos dão a volta: 0 em cima à esquerda, 1 em cima à direita, 2 em baixo à direita, 3 em baixo à esquerda. */
enum Grab : int { None = -1, Corner0 = 0, Corner1, Corner2, Corner3, Body, Turn };

/** Tamanhos em píxeis do ecrã, por dp. */
constexpr float kPad = 8.f, kLeast = 26.f, kStem = 30.f, kKnob = 6.f, kTouch = 22.f;

/** A caixa no ecrã, com folga e nunca pequena demais para o dedo: 4 cantos e a pega de rodar (x, y seguidos). */
struct OnScreen { float p[10]; };
inline OnScreen onScreen(const Frame& f, const Xform& view, float dp) {
    const Xform X = view.after(f.pose);
    const float cx = (f.x0 + f.x1) * 0.5f, cy = (f.y0 + f.y1) * 0.5f;
    const float hw = std::max(kLeast * dp, (f.x1 - f.x0) * 0.5f * X.scale + kPad * dp), hh = std::max(kLeast * dp, (f.y1 - f.y0) * 0.5f * X.scale + kPad * dp);
    float mx, my;
    X.apply(cx, cy, &mx, &my);
    const float c = std::cos(X.angle), s = std::sin(X.angle), side = X.flip ? -1.f : 1.f;
    OnScreen o;
    const float at[10] = {-hw, -hh, hw, -hh, hw, hh, -hw, hh, 0.f, -hh - kStem * dp};
    for (int i = 0; i < 5; ++i) {
        const float x = at[2 * i] * side, y = at[2 * i + 1];
        o.p[2 * i] = mx + c * x - s * y;
        o.p[2 * i + 1] = my + s * x + c * y;
    }
    return o;
}

inline Grab hit(const Frame& f, const Xform& view, float dp, float x, float y) {
    const OnScreen o = onScreen(f, view, dp);
    Grab best = None;
    float near = kTouch * dp;
    for (int i = 0; i < 5; ++i) {
        const float d = std::hypot(x - o.p[2 * i], y - o.p[2 * i + 1]);
        if (d < near) { near = d; best = i == 4 ? Turn : static_cast<Grab>(i); }
    }
    if (best != None) return best;
    int pos = 0, neg = 0;
    for (int i = 0; i < 4; ++i) {
        const int j = (i + 1) % 4;
        const float side = (o.p[2 * j] - o.p[2 * i]) * (y - o.p[2 * i + 1]) - (o.p[2 * j + 1] - o.p[2 * i + 1]) * (x - o.p[2 * i]);
        side >= 0.f ? ++pos : ++neg;
    }
    return pos == 4 || neg == 4 ? Body : None;
}

/** O movimento, na folha, de levar o dedo de (ax, ay) a (bx, by) (folha) com [g] agarrado. */
inline Xform moveFor(const Frame& f, Grab g, float ax, float ay, float bx, float by) {
    if (g == Body) return Xform::shift(bx - ax, by - ay);
    float cx, cy;
    if (g == Turn) {
        f.pose.apply((f.x0 + f.x1) * 0.5f, (f.y0 + f.y1) * 0.5f, &cx, &cy);
        float turn = std::atan2(by - cy, bx - cx) - std::atan2(ay - cy, ax - cx);
        // direito, deitado ou de pernas para o ar: encaixa
        const float now = f.pose.angle + turn, straight = std::round(now / 1.5707963f) * 1.5707963f;
        if (std::fabs(now - straight) < 0.05f) turn = straight - f.pose.angle;
        return Xform::around(cx, cy, 1.f, std::remainder(turn, 6.2831853f));
    }
    if (g < Corner0 || g > Corner3) return {};
    // o canto do outro lado fica no sítio; conta só o que o dedo anda na diagonal, por isso a caixa nunca se vira do avesso
    const bool left = g == Corner0 || g == Corner3, top = g == Corner0 || g == Corner1;
    f.pose.apply(left ? f.x1 : f.x0, top ? f.y1 : f.y0, &cx, &cy);
    const float dx = ax - cx, dy = ay - cy, d2 = dx * dx + dy * dy;
    if (d2 <= 0.f) return {};
    const float k = ((bx - cx) * dx + (by - cy) * dy) / d2;
    const float least = 0.02f / f.pose.scale, most = 50.f / f.pose.scale;
    return Xform::around(cx, cy, std::min(std::max(k, std::max(0.02f, least)), most), 0.f);
}

/** O que se vê da caixa. [busy]: com o dedo a mexer, só o contorno (as pegas não tapam o desenho). */
inline void show(std::vector<marks::Mark>& out, const Frame& f, const Xform& view, float dp, bool busy) {
    const OnScreen o = onScreen(f, view, dp);
    const float r = 0.75f * dp, edge = 0.75f * dp;
    marks::line(out, std::vector<float>(o.p, o.p + 8), r, edge, 0.f, true);
    if (busy) return;
    marks::line(out, {(o.p[0] + o.p[2]) * 0.5f, (o.p[1] + o.p[3]) * 0.5f, o.p[8], o.p[9]}, r, edge);
    for (int i = 0; i < 5; ++i) marks::dot(out, o.p[2 * i], o.p[2 * i + 1], (i == 4 ? kKnob + 1.f : kKnob) * dp, 1.25f * dp);
}

}  // namespace studio::pick
