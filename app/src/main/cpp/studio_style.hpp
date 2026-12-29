// O aspeto de uma camada: como se mistura com o que está por baixo, se só se vê dentro da camada de baixo, em quadradinhos, com brilho à
// volta. Nada disto toca no desenho. Aqui estão os dados e as contas; a GPU (studio_glstyle.hpp) faz as mesmas.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "studio_xform.hpp"

namespace studio::style {

enum Mode : int32_t { Normal, Darken, Multiply, ColorBurn, Lighten, ColorDodge, Overlay, SoftLight, HardLight, Difference, Exclusion, Screen, Add, Subtract };
constexpr int kModes = 14;  // gravam-se pelo número: um novo entra no fim
constexpr const char* kNames[kModes] = {"Normal", "Escurecer", "Multiplicar", "Escurecimento de cor", "Clarear", "Esquiva de cor", "Sobrepor", "Luz suave", "Luz dura", "Diferença", "Exclusão", "Tela", "Somar", "Subtrair"};
constexpr int kMostPixel = 64, kMostGlow = 200;

struct Style {
    int32_t mode = Normal;
    bool lock = false;            // só se pinta onde já há tinta
    bool clip = false;            // só se vê dentro da camada de baixo
    int32_t pixel = 1;            // o lado dos quadradinhos, em píxeis da folha; 1 = desligado
    bool glow = false;
    int32_t size = 23, solid = 20, alpha = 81;  // píxeis da folha; %; %
    uint32_t color = 0xFFFFE14Au;
    bool operator==(const Style& o) const {
        return mode == o.mode && lock == o.lock && clip == o.clip && pixel == o.pixel && glow == o.glow && size == o.size && solid == o.solid && alpha == o.alpha && color == o.color;
    }
    bool operator!=(const Style& o) const { return !(*this == o); }
    /** Vê-se como sempre? */
    bool plain() const { return mode == Normal && !clip && pixel <= 1 && !glow; }
};
inline Style tidy(Style s) {
    const auto in = [](int32_t v, int32_t lo, int32_t hi) { return std::max(lo, std::min(hi, v)); };
    if (s.mode < 0 || s.mode >= kModes) s.mode = Normal;
    s.pixel = in(s.pixel, 1, kMostPixel);
    s.size = in(s.size, 1, kMostGlow); s.solid = in(s.solid, 0, 100); s.alpha = in(s.alpha, 1, 100);
    s.color |= 0xFF000000u;
    return s;
}

/** As fórmulas de cada modo, de 0 a 1: [b] é o que está por baixo e [s] o que se põe por cima. */
inline float blend(int mode, float b, float s) {
    switch (mode) {
        case Darken: return std::min(b, s);
        case Multiply: return b * s;
        case ColorBurn: return b >= 1.f ? 1.f : s <= 0.f ? 0.f : 1.f - std::min(1.f, (1.f - b) / s);
        case Lighten: return std::max(b, s);
        case ColorDodge: return b <= 0.f ? 0.f : s >= 1.f ? 1.f : std::min(1.f, b / (1.f - s));
        case Overlay: return b <= 0.5f ? 2.f * b * s : 1.f - 2.f * (1.f - b) * (1.f - s);
        case HardLight: return s <= 0.5f ? 2.f * b * s : 1.f - 2.f * (1.f - b) * (1.f - s);
        case SoftLight: {
            if (s <= 0.5f) return b - (1.f - 2.f * s) * b * (1.f - b);
            const float d = b <= 0.25f ? ((16.f * b - 12.f) * b + 4.f) * b : std::sqrt(b);
            return b + (2.f * s - 1.f) * (d - b);
        }
        case Difference: return std::fabs(b - s);
        case Exclusion: return b + s - 2.f * b * s;
        case Screen: return b + s - b * s;
        case Add: return std::min(1.f, b + s);
        case Subtract: return std::max(0.f, b - s);
        default: return s;
    }
}
/** Põe a cor [s] por cima de [d], ambas multiplicadas pela transparência. [inside]: só onde [d] já tem tinta. */
inline void over(float d[4], const float s[4], int mode, bool inside) {
    const float as = s[3], ab = d[3];
    if (as <= 0.f) return;
    for (int i = 0; i < 3; ++i) {
        const float both = mode == Normal || ab <= 0.f ? s[i] * ab : as * ab * blend(mode, std::min(1.f, d[i] / ab), std::min(1.f, s[i] / as));
        d[i] = d[i] * (1.f - as) + both + (inside ? 0.f : s[i] * (1.f - ab));
    }
    if (!inside) d[3] = as + ab - as * ab;
}

/** O desvio do brilho, em píxeis da folha, e a força dele depois de esbatido. */
inline float sigma(const Style& s) { return static_cast<float>(s.size) * 0.5f; }
inline float gain(const Style& s) { return 1.f / (1.f - 0.9f * static_cast<float>(s.solid) / 100.f); }

/** Uma imagem em cor multiplicada pela transparência, de 0 a 1. */
struct Plane {
    int w = 0, h = 0;
    std::vector<float> px;
    Plane(int w_, int h_) : w(w_), h(h_), px(static_cast<size_t>(w_) * static_cast<size_t>(h_) * 4, 0.f) {}
    float* at(int x, int y) { return &px[(static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4]; }
    const float* at(int x, int y) const { return const_cast<Plane*>(this)->at(x, y); }
};

/** Os quadradinhos: o desenho pinta-se com um píxel por cada um, e mostra-se aumentado, com a borda certa. */
struct Cells { bool on = false; Xform paint, show; int w = 0, h = 0; };  // [paint]: da folha para os quadradinhos; [show]: deles para o ecrã
/** Só os que se veem num alvo de [w] x [h] visto por [base]. Desligado se forem mais pequenos do que um píxel. */
inline Cells cellsOf(const Style& s, const Xform& base, int w, int h) {
    Cells c;
    const float n = static_cast<float>(s.pixel);
    if (s.pixel <= 1 || base.bent || n * base.scale <= 1.f) return c;
    float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
    for (int i = 0; i < 4; ++i) {
        float x, y;
        base.invert(i & 1 ? static_cast<float>(w) : 0.f, i & 2 ? static_cast<float>(h) : 0.f, &x, &y);
        x0 = std::min(x0, x / n); x1 = std::max(x1, x / n); y0 = std::min(y0, y / n); y1 = std::max(y1, y / n);
    }
    x0 = std::floor(x0) - 1.f; y0 = std::floor(y0) - 1.f;
    c.w = static_cast<int>(std::ceil(x1) - x0) + 1; c.h = static_cast<int>(std::ceil(y1) - y0) + 1;
    if (c.w > std::max(w, h) + 8 || c.h > std::max(w, h) + 8) return c;
    c.paint.scale = 1.f / n; c.paint.ox = -x0; c.paint.oy = -y0;
    c.show = base.after(c.paint.inverse());
    c.on = true;
    return c;
}
/** A cor dos quadradinhos [p] no ponto (u, v) deles; [f]: píxeis do ecrã por quadradinho. */
inline void cellAt(const Plane& p, float u, float v, float f, float out[4]) {
    const auto near = [f](float t, int* i) { const float q = std::floor(t - 0.5f), r = std::max(0.f, std::min(1.f, (t - 0.5f - q - 0.5f) * f + 0.5f)); *i = static_cast<int>(q); return r; };
    int x, y;
    const float a = near(u, &x), b = near(v, &y);
    const auto px = [&](int i, int j) { return p.at(std::max(0, std::min(p.w - 1, i)), std::max(0, std::min(p.h - 1, j))); };
    for (int k = 0; k < 4; ++k) out[k] = (px(x, y)[k] * (1.f - a) + px(x + 1, y)[k] * a) * (1.f - b) + (px(x, y + 1)[k] * (1.f - a) + px(x + 1, y + 1)[k] * a) * b;
}

/** Esbate [a] (um canal, w x h) com o desvio [sd]. */
inline void blur(std::vector<float>& a, int w, int h, float sd) {
    const int r = std::max(1, static_cast<int>(std::ceil(sd * 3.f)));
    std::vector<float> k(static_cast<size_t>(r) + 1), b(a.size());
    float all = 0.f;
    for (int i = 0; i <= r; ++i) all += (k[static_cast<size_t>(i)] = std::exp(-0.5f * static_cast<float>(i * i) / std::max(1e-4f, sd * sd))) * (i ? 2.f : 1.f);
    for (float& v : k) v /= all;
    for (const bool across : {true, false}) {
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
            float v = 0.f;
            for (int i = -r; i <= r; ++i) {
                const int u = across ? x + i : x, t = across ? y : y + i;
                if (u >= 0 && t >= 0 && u < w && t < h) v += k[static_cast<size_t>(std::abs(i))] * a[static_cast<size_t>(t) * static_cast<size_t>(w) + static_cast<size_t>(u)];
            }
            b[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)] = v;
        }
        a.swap(b);
    }
}
/** Põe o brilho por baixo de [p]. [scale]: píxeis de [p] por píxel da folha. [inside](x, y): conta para o brilho? */
template <class In> void shine(Plane& p, const Style& s, float scale, const In& inside) {
    std::vector<float> a(static_cast<size_t>(p.w) * static_cast<size_t>(p.h));
    for (int y = 0; y < p.h; ++y) for (int x = 0; x < p.w; ++x) a[static_cast<size_t>(y) * static_cast<size_t>(p.w) + static_cast<size_t>(x)] = inside(x, y) ? p.at(x, y)[3] : 0.f;
    blur(a, p.w, p.h, sigma(s) * scale);
    const float k = gain(s), top = static_cast<float>(s.alpha) / 100.f;
    for (size_t i = 0; i < a.size(); ++i) {
        const float g = std::min(1.f, a[i] * k) * top, left = 1.f - p.px[i * 4 + 3];
        for (int c = 0; c < 3; ++c) p.px[i * 4 + static_cast<size_t>(c)] += static_cast<float>((s.color >> (16 - 8 * c)) & 255u) / 255.f * g * left;
        p.px[i * 4 + 3] += g * left;
    }
}
/** Uma camada já pintada; [clip]: presa à última que não o esteja. */
struct Leaf { Plane px; float opacity = 1.f; Style style; bool clip = false; float scale = 1.f; };
/** Junta-as a [out], de baixo para cima. Uma camada e as que estão presas a ela contam como uma só. */
template <class In> void stack(std::vector<Leaf>& list, Plane& out, const In& inside) {
    for (size_t i = 0; i < list.size();) {
        Leaf& base = list[i++];
        for (; i < list.size() && list[i].clip; ++i) {
            Leaf& l = list[i];
            if (l.style.glow) shine(l.px, l.style, l.scale, inside);
            for (size_t p = 0; p < l.px.px.size(); p += 4) {
                float s[4];
                for (int c = 0; c < 4; ++c) s[c] = l.px.px[p + static_cast<size_t>(c)] * l.opacity;
                over(&base.px.px[p], s, l.style.mode, true);
            }
        }
        if (base.style.glow) shine(base.px, base.style, base.scale, inside);
        for (size_t p = 0; p < base.px.px.size(); p += 4) {
            float s[4];
            for (int c = 0; c < 4; ++c) s[c] = base.px.px[p + static_cast<size_t>(c)] * base.opacity;
            over(&out.px[p], s, base.style.mode, false);
        }
    }
}

/**
 * As camadas que se veem, de baixo para cima: chama [each](i, presa) para cada uma. Uma camada com máscara de corte prende-se à primeira
 * de baixo que não a tenha; se essa não se vê, ela também não. Por baixo de todas não há a que se prender: vê-se como sempre.
 */
template <class Layers, class Seen, class Each> void visible(const Layers& layers, const Seen& seen, const Each& each) {
    bool any = false, shown = false;
    for (size_t i = 0; i < layers.size(); ++i) {
        if (i && layers[i].kind != layers[i - 1].kind) any = false;  // um desenho não se prende ao cenário
        const bool held = layers[i].style.clip && any, on = seen(layers[i]);
        if (!held) { any = true; shown = on; }
        if (on && shown) each(layers[i], held);
    }
}

}  // namespace studio::style
