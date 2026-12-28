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
    // o ponto à volta do qual roda, na caixa antes de [pose]; enquanto ninguém lhe mexe é o meio
    bool hinged = false;
    float hx = 0, hy = 0;
    bool sides = true, pivot = true;  // tem as pegas dos lados, e o ponto de rodar à vista?
    float pad = 8.f;                  // a folga à volta do desenho, em dp
    void hinge(float* x, float* y) const { *x = hinged ? hx : (x0 + x1) * 0.5f; *y = hinged ? hy : (y0 + y1) * 0.5f; }
};

/** O que o dedo agarra. Os cantos dão a volta: 0 em cima à esquerda, 1 em cima à direita, 2 em baixo à direita, 3 em baixo à esquerda. Os lados esticam. */
enum Grab : int { None = -1, Corner0 = 0, Corner1, Corner2, Corner3, Body, Turn, Top, Right, Bottom, Left, Hinge };

/** Tamanhos em píxeis do ecrã, por dp. */
constexpr float kLeast = 26.f, kStem = 30.f, kKnob = 5.f, kTouch = 22.f;
constexpr float kHinge = 70.f, kHingeTouch = 12.f;  // numa caixa mais pequena do que isto (meio lado maior), o meio é só para mover
constexpr float kBar = 6.f;    // meio comprimento das pegas dos lados, em dp

/** A caixa no ecrã, com folga e nunca pequena demais para o dedo: 4 cantos, a pega de rodar, o meio dos 4 lados e o ponto à volta do qual roda. */
struct OnScreen { float p[20]; bool hinge = false; };
inline OnScreen onScreen(const Frame& f, const Xform& view, float dp) {
    const Xform X = view.after(f.pose), flat = X.straight();
    const float cx = (f.x0 + f.x1) * 0.5f, cy = (f.y0 + f.y1) * 0.5f;
    // quanto cresce cada lado: esticada, a folga e o tamanho mínimo continuam a ser os mesmos no ecrã
    float kx = X.scale, ky = X.scale;
    if (X.bent) {
        float ax, ay, bx, by;
        X.apply(f.x0, cy, &ax, &ay); X.apply(f.x1, cy, &bx, &by);
        if (f.x1 > f.x0) kx = std::max(1e-4f, std::hypot(bx - ax, by - ay) / (f.x1 - f.x0));
        X.apply(cx, f.y0, &ax, &ay); X.apply(cx, f.y1, &bx, &by);
        if (f.y1 > f.y0) ky = std::max(1e-4f, std::hypot(bx - ax, by - ay) / (f.y1 - f.y0));
    }
    const float hw = std::max(kLeast * dp / kx, (f.x1 - f.x0) * 0.5f + f.pad * dp / kx), hh = std::max(kLeast * dp / ky, (f.y1 - f.y0) * 0.5f + f.pad * dp / ky);
    OnScreen o;
    const float at[8] = {-hw, -hh, hw, -hh, hw, hh, -hw, hh};
    for (int i = 0; i < 4; ++i) X.apply(cx + at[2 * i], cy + at[2 * i + 1], &o.p[2 * i], &o.p[2 * i + 1]);
    for (int i = 0; i < 4; ++i) {
        const int j = (i + 1) % 4;
        o.p[10 + 2 * i] = (o.p[2 * i] + o.p[2 * j]) * 0.5f;
        o.p[11 + 2 * i] = (o.p[2 * i + 1] + o.p[2 * j + 1]) * 0.5f;
    }
    float hx, hy;
    f.hinge(&hx, &hy);
    X.apply(hx, hy, &o.p[18], &o.p[19]);
    o.hinge = f.pivot && (f.hinged || std::max(hw * kx, hh * ky) >= kHinge * dp);
    // a haste sai a direito do lado de cima, para fora
    float ux = o.p[3] - o.p[1], uy = o.p[0] - o.p[2];
    const float len = std::max(1e-3f, std::hypot(ux, uy)), side = flat.flip ? -1.f : 1.f;
    ux *= side / len; uy *= side / len;
    o.p[8] = o.p[10] + ux * kStem * dp;
    o.p[9] = o.p[11] + uy * kStem * dp;
    return o;
}

inline Grab hit(const Frame& f, const Xform& view, float dp, float x, float y) {
    const OnScreen o = onScreen(f, view, dp);
    static constexpr Grab kWhat[9] = {Corner0, Corner1, Corner2, Corner3, Turn, Top, Right, Bottom, Left};
    Grab best = None;
    float near = kTouch * dp;
    for (int i = 0; i < (f.sides ? 9 : 5); ++i) {
        // numa caixa pequena os cantos mandam, e o meio dela continua a servir para a mover
        const float d = std::hypot(x - o.p[2 * i], y - o.p[2 * i + 1]) * (i > 4 ? 1.5f : 1.f);
        if (d < near) { near = d; best = kWhat[i]; }
    }
    if (best != None) return best;
    if (o.hinge && std::hypot(x - o.p[18], y - o.p[19]) < kHingeTouch * dp) return Hinge;
    int pos = 0, neg = 0;
    for (int i = 0; i < 4; ++i) {
        const int j = (i + 1) % 4;
        const float side = (o.p[2 * j] - o.p[2 * i]) * (y - o.p[2 * i + 1]) - (o.p[2 * j + 1] - o.p[2 * i + 1]) * (x - o.p[2 * i]);
        side >= 0.f ? ++pos : ++neg;
    }
    return pos == 4 || neg == 4 ? Body : None;
}

/** Perspetiva: só o canto [g] vai com o dedo, os outros ficam. [view] e [dp]: para usar os cantos que se veem. */
inline Xform leanFor(const Frame& f, Grab g, const Xform& view, float dp, float ax, float ay, float bx, float by) {
    if (g < Corner0 || g > Corner3) return {};
    const OnScreen o = onScreen(f, view, dp);
    float from[8], to[8];
    for (int i = 0; i < 4; ++i) view.invert(o.p[2 * i], o.p[2 * i + 1], &from[2 * i], &from[2 * i + 1]);
    const auto turns = [](const float* q, int i) {
        const int j = (i + 1) % 4, k = (i + 2) % 4;
        return (q[2 * j] - q[2 * i]) * (q[2 * k + 1] - q[2 * j + 1]) - (q[2 * j + 1] - q[2 * i + 1]) * (q[2 * k] - q[2 * j]);
    };
    // o canto para antes de a forma se dobrar sobre si: aí deixava de ser uma vista do desenho
    const auto fits = [&](float t) {
        std::copy(from, from + 8, to);
        to[2 * g] += (bx - ax) * t; to[2 * g + 1] += (by - ay) * t;
        for (int i = 0; i < 4; ++i) if (turns(to, i) * turns(from, i) <= 0.f || std::fabs(turns(to, i)) < 0.06f * std::fabs(turns(from, i))) return false;
        return true;
    };
    float t = 1.f;
    if (!fits(1.f)) {
        float lo = 0.f, hi = 1.f;
        for (int k = 0; k < 24; ++k) { const float m = (lo + hi) * 0.5f; (fits(m) ? lo : hi) = m; }
        t = lo;
    }
    if (t <= 0.f || (ax == bx && ay == by)) return {};
    fits(t);
    return Xform::corners(from, to);
}

/** Leva o ponto de rodar para (x, y) da folha; perto do meio encaixa no meio. [near]: esse perto, na folha. */
inline void setHinge(Frame* f, float x, float y, float near) {
    float mx, my;
    f->pose.apply((f->x0 + f->x1) * 0.5f, (f->y0 + f->y1) * 0.5f, &mx, &my);
    f->hinged = std::hypot(x - mx, y - my) > near;
    if (f->hinged) f->pose.invert(x, y, &f->hx, &f->hy);
}

/** O movimento, na folha, de levar o dedo de (ax, ay) a (bx, by) (folha) com [g] agarrado. */
inline Xform moveFor(const Frame& f, Grab g, float ax, float ay, float bx, float by) {
    if (g == Body) return Xform::shift(bx - ax, by - ay);
    float cx, cy;
    if (g == Turn) {
        f.hinge(&cx, &cy);
        f.pose.apply(cx, cy, &cx, &cy);
        float turn = std::atan2(by - cy, bx - cx) - std::atan2(ay - cy, ax - cx);
        // direito, deitado ou de pernas para o ar: encaixa
        const float now = f.pose.angle + turn, straight = std::round(now / 1.5707963f) * 1.5707963f;
        if (std::fabs(now - straight) < 0.05f) turn = straight - f.pose.angle;
        return Xform::around(cx, cy, 1.f, std::remainder(turn, 6.2831853f));
    }
    if (g >= Top && g <= Left) {  // estica ou comprime só para esse lado; o lado contrário fica no sítio
        float lx, ly, mx, my;
        f.pose.invert(ax, ay, &lx, &ly);
        f.pose.invert(bx, by, &mx, &my);
        const bool wide = g == Left || g == Right;
        const float still = g == Right ? f.x0 : g == Left ? f.x1 : g == Bottom ? f.y0 : f.y1;
        const float size = std::max(1e-3f, wide ? f.x1 - f.x0 : f.y1 - f.y0), pull = (wide ? mx - lx : my - ly) * (g == Right || g == Bottom ? 1.f : -1.f);
        const float k = std::min(1000.f, std::max(std::min(1.f, 1.f / size), 1.f + pull / size));  // o lado anda o que o dedo anda; nunca chega a zero
        if (k == 1.f) return {};
        return f.pose.after(Xform::stretch(wide ? still : 0.f, wide ? 0.f : still, wide ? k : 1.f, wide ? 1.f : k)).after(f.pose.inverse());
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
    const float r = 0.5f * dp, edge = 0.4f * dp;
    marks::line(out, std::vector<float>(o.p, o.p + 8), r, edge, 0.f, true);
    if (busy) return;
    marks::line(out, {(o.p[0] + o.p[2]) * 0.5f, (o.p[1] + o.p[3]) * 0.5f, o.p[8], o.p[9]}, r, edge);
    if (o.hinge) {  // um alvo: não se confunde com as pegas
        marks::dot(out, o.p[18], o.p[19], kKnob * dp, 0.9f * dp);
        out.push_back({o.p[18], o.p[19], o.p[18], o.p[19], (kKnob - 2.5f) * dp, 0xFF6E96FFu});
    }
    for (int i = 0; f.sides && i < 4; ++i) {  // as dos lados são compridas, ao longo do lado: não se confundem com os cantos
        const int j = (i + 1) % 4;
        const float dx = o.p[2 * j] - o.p[2 * i], dy = o.p[2 * j + 1] - o.p[2 * i + 1], len = std::max(1e-3f, std::hypot(dx, dy));
        const float half = std::min(kBar * dp, len * 0.12f), ux = dx / len * half, uy = dy / len * half, mx = o.p[10 + 2 * i], my = o.p[11 + 2 * i];
        marks::bar(out, mx - ux, my - uy, mx + ux, my + uy, (kKnob - 1.5f) * dp, 0.9f * dp);
    }
    for (int i = 0; i < 5; ++i) marks::dot(out, o.p[2 * i], o.p[2 * i + 1], (i == 4 ? kKnob + 1.f : kKnob) * dp, 0.9f * dp);
}

}  // namespace studio::pick
