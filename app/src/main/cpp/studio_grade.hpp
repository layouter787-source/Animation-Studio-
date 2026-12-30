// A cor de um pedaço do filme: um filtro, com a força que se quiser, e por cima os ajustes à mão. O pedaço nunca muda: isto faz-se à imagem dele
// já pintada, com as medidas do filme, por isso vê-se o mesmo no ecrã e no vídeo. A GPU (studio_glgrade.hpp) faz as mesmas contas.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "studio_xform.hpp"

namespace studio::grade {

/** Os ajustes, de -100 a 100; a zero nada muda. Gravam-se por esta ordem: um novo entra no fim. */
enum Knob : int { Light, Contrast, High, Low, Colour, Warm, Tint, Fade, Sharp, Edge, Grain, kKnobs };
constexpr const char* kKnobNames[kKnobs] = {"Brilho", "Contraste", "Luzes", "Sombras", "Saturação", "Temperatura", "Matiz", "Desvanecer", "Nitidez", "Vinheta", "Grão"};
/** Os que só andam para um lado. */
constexpr bool oneWay(int k) { return k == Fade || k == Grain; }

struct Look { const char* name; int v[kKnobs]; float low[3], high[3]; };  // [low] e [high]: a cor que entra nas sombras e nas luzes
constexpr Look kLooks[] = {
    //                    bri  con  luz  som  sat  tem  mat  des  nit  vin  grão
    {"Original",         {  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0}, {0, 0, 0}, {0, 0, 0}},
    {"Vivo",             {  6,  22,   0,  10,  42,   0,   0,   0,  10,   0,   0}, {0, 0, 0}, {0, 0, 0}},
    {"Claro",            { 28,  -8,  10,  24,   6,   4,   0,   6,   0,   0,   0}, {0, 0, 0}, {.02f, .015f, 0}},
    {"Quente",           {  4,  10,   0,   8,  14,  46,   0,   0,   0,   0,   0}, {.02f, 0, -.02f}, {.03f, .015f, -.03f}},
    {"Frio",             {  2,  12,   0,   4,  -8, -48,   0,   0,   0,   0,   0}, {-.02f, 0, .04f}, {0, 0, .02f}},
    {"Cinema",           { -4,  30, -14,  -6,  -6,   0,   0,   0,   0,  22,   0}, {-.05f, .015f, .06f}, {.07f, .025f, -.06f}},
    {"Filme",            {  4,  14, -20,  14, -16,  14,   0,  26,   0,  14,  20}, {.01f, .02f, .02f}, {.04f, .02f, -.03f}},
    {"Antigo",           {  6, -16, -14,  10, -46,  44,   0,  46,   0,  34,  38}, {.05f, .02f, -.02f}, {.05f, .02f, -.07f}},
    {"Anos 80",          {  8,  18,   0,  10,  34,  -6,  30,  16,   0,   0,  12}, {.07f, -.02f, .09f}, {.05f, 0, .03f}},
    {"Outono",           {  0,  16,  -8,   4,   4,  40,   6,   8,   0,  12,   0}, {.03f, 0, -.03f}, {.06f, .01f, -.07f}},
    {"Pôr do sol",       {  0,  18, -10,   6,  30,  58,  18,   0,   0,  14,   0}, {.06f, -.02f, .05f}, {.09f, .02f, -.06f}},
    {"Noite",            {-52,  20, -24, -12, -38, -62,   0,   0,   0,  34,   0}, {-.02f, .0f, .07f}, {-.02f, .0f, .05f}},
    {"Neve",             { 20,  10,  14,  14, -40, -34,   0,   4,   8,   0,   0}, {0, .01f, .04f}, {0, .01f, .03f}},
    {"Rosa",             { 14,  -6,   0,  16,   4,  10,  42,  12,   0,   0,   0}, {.05f, 0, .04f}, {.04f, -.01f, .01f}},
    {"Floresta",         { -6,  16,  -8,   6,  -4,  -4, -34,  10,   0,  18,   0}, {-.02f, .03f, .0f}, {.03f, .03f, -.04f}},
    {"Sonho",            { 22, -20,  12,  22,  12,  14,  16,  18, -16,   0,   0}, {.03f, .01f, .05f}, {.03f, .01f, .02f}},
    {"Preto e branco",   {  2,  18,   0,   0,-100,   0,   0,   0,   6,   0,   0}, {0, 0, 0}, {0, 0, 0}},
    {"Noir",             { -8,  62, -10, -34,-100,   0,   0,   0,  14,  48,  22}, {0, 0, 0}, {0, 0, 0}},
    {"Sépia",            {  6,   8,   0,   6,-100,   0,   0,  14,   0,  20,  10}, {.09f, .03f, -.06f}, {.10f, .03f, -.12f}},
};
constexpr int kLookCount = static_cast<int>(sizeof(kLooks) / sizeof(kLooks[0]));

/**
 * As curvas: a de todas as cores juntas e a de cada uma. Cada curva passa pelos seus pontos, de (0, 0) a (255, 255), sem nunca fazer
 * barriga entre dois; sem pontos é uma linha a direito, que não muda nada.
 */
struct Dot { int32_t x = 0, y = 0; bool operator==(const Dot& o) const { return x == o.x && y == o.y; } };
using Bend = std::vector<Dot>;
constexpr int kChannels = 4, kMostDots = 8, kSteps = 65;
constexpr const char* kChannelNames[kChannels] = {"Todas", "Vermelho", "Verde", "Azul"};
using Curves = std::array<Bend, kChannels>;
inline Bend tidy(Bend v) {
    for (Dot& d : v) { d.x = std::max(0, std::min(255, d.x)); d.y = std::max(0, std::min(255, d.y)); }
    std::stable_sort(v.begin(), v.end(), [](const Dot& a, const Dot& b) { return a.x < b.x; });
    v.erase(std::unique(v.begin(), v.end(), [](const Dot& a, const Dot& b) { return a.x == b.x; }), v.end());
    if (v.size() > static_cast<size_t>(kMostDots)) v.resize(static_cast<size_t>(kMostDots));
    if (v.size() < 2 || std::all_of(v.begin(), v.end(), [](const Dot& d) { return d.x == d.y; })) v.clear();
    return v;
}
/** A altura da curva em [x], de 0 a 1. */
inline float bent(const Bend& v, float x) {
    if (v.size() < 2) return x;
    const size_t n = v.size();
    x *= 255.f;
    if (x <= static_cast<float>(v[0].x)) return static_cast<float>(v[0].y) / 255.f;
    if (x >= static_cast<float>(v[n - 1].x)) return static_cast<float>(v[n - 1].y) / 255.f;
    const auto rise = [&](size_t i) { return static_cast<float>(v[i + 1].y - v[i].y) / static_cast<float>(v[i + 1].x - v[i].x); };
    const auto lean = [&](size_t i) {  // a inclinação num ponto: nenhuma num cimo ou num fundo
        if (i == 0) return rise(0);
        if (i + 1 == n) return rise(n - 2);
        const float a = rise(i - 1), b = rise(i);
        return a * b <= 0.f ? 0.f : 2.f * a * b / (a + b);
    };
    size_t i = 0;
    while (static_cast<float>(v[i + 1].x) < x) ++i;
    const float w = static_cast<float>(v[i + 1].x - v[i].x), t = (x - static_cast<float>(v[i].x)) / w, u = t * t, c = u * t;
    const float y = (2.f * c - 3.f * u + 1.f) * static_cast<float>(v[i].y) + (c - 2.f * u + t) * w * lean(i) + (3.f * u - 2.f * c) * static_cast<float>(v[i + 1].y) + (c - u) * w * lean(i + 1);
    return std::max(0.f, std::min(1.f, y / 255.f));
}
/** As quatro numa tabela só, para o ecrã e a CPU lerem a mesma. */
struct Table {
    std::array<float, kSteps * 3> v{};
    bool any = false;
    Table() = default;
    explicit Table(const Curves& c) : any(std::any_of(c.begin(), c.end(), [](const Bend& b) { return !b.empty(); })) {
        if (any) for (int i = 0; i < kSteps; ++i) for (size_t k = 0; k < 3; ++k) v[static_cast<size_t>(i) * 3 + k] = bent(c[k + 1], bent(c[0], static_cast<float>(i) / static_cast<float>(kSteps - 1)));
    }
    void operator()(float c[3]) const {
        for (size_t k = 0; k < 3; ++k) {
            const float x = std::max(0.f, std::min(1.f, c[k])) * static_cast<float>(kSteps - 1);
            const int i = std::min(kSteps - 2, static_cast<int>(x));
            const float t = x - static_cast<float>(i);
            c[k] = v[static_cast<size_t>(i) * 3 + k] * (1.f - t) + v[static_cast<size_t>(i + 1) * 3 + k] * t;
        }
    }
};

struct Grade {
    int32_t look = 0, strength = 100;  // o filtro e a força dele, de 0 a 100
    std::array<int32_t, kKnobs> v{};
    Curves curves;
    bool curved() const { return std::any_of(curves.begin(), curves.end(), [](const Bend& b) { return !b.empty(); }); }
    bool filtered() const { return look > 0 && strength > 0; }
    bool still() const { return !filtered() && !curved() && std::all_of(v.begin(), v.end(), [](int32_t k) { return k == 0; }); }
    bool operator==(const Grade& o) const { return look == o.look && strength == o.strength && v == o.v && curves == o.curves; }
    bool operator!=(const Grade& o) const { return !(*this == o); }
};
inline Grade tidy(Grade g) {
    if (g.look < 0 || g.look >= kLookCount) g.look = 0;
    g.strength = g.look ? std::max(0, std::min(100, g.strength)) : 100;
    for (int k = 0; k < kKnobs; ++k) g.v[static_cast<size_t>(k)] = std::max(oneWay(k) ? 0 : -100, std::min(100, g.v[static_cast<size_t>(k)]));
    for (Bend& b : g.curves) b = tidy(std::move(b));
    return g;
}

/** Quanto há ao todo de um dos que não são cor, ponto a ponto (nitidez, vinheta, grão): o do filtro mais o da mão. De -1 a 1. */
inline float whole(const Grade& g, Knob k) {
    const float a = g.filtered() ? static_cast<float>(kLooks[g.look].v[k]) * static_cast<float>(g.strength) / 100.f : 0.f;
    return std::max(oneWay(k) ? 0.f : -1.f, std::min(1.f, (a + static_cast<float>(g.v[static_cast<size_t>(k)])) / 100.f));
}

// ---------- a cor de um ponto ----------
struct Tone { float k[8] = {0, 0, 0, 0, 0, 0, 0, 0}, low[3] = {0, 0, 0}, high[3] = {0, 0, 0}; };  // [k]: de Light a Fade, de -1 a 1
inline Tone toneOf(const Grade& g) { Tone t; for (int i = 0; i < 8; ++i) t.k[i] = static_cast<float>(g.v[static_cast<size_t>(i)]) / 100.f; return t; }
inline Tone toneOf(const Look& l) { Tone t; for (int i = 0; i < 8; ++i) t.k[i] = static_cast<float>(l.v[i]) / 100.f; for (int i = 0; i < 3; ++i) { t.low[i] = l.low[i]; t.high[i] = l.high[i]; } return t; }
inline bool still(const Tone& t) { return std::all_of(t.k, t.k + 8, [](float v) { return v == 0.f; }) && std::all_of(t.low, t.low + 3, [](float v) { return v == 0.f; }) && std::all_of(t.high, t.high + 3, [](float v) { return v == 0.f; }); }
inline float unit(float v) { return std::max(0.f, std::min(1.f, v)); }
inline float smooth(float a, float b, float x) { const float t = unit((x - a) / (b - a)); return t * t * (3.f - 2.f * t); }
inline float luma(const float c[3]) { return 0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2]; }

inline void tone(const Tone& t, float c[3]) {
    const float *k = t.k, gain = std::exp2(k[0]), w = k[5], m = k[6];
    const float tint[3] = {(1.f + 0.2f * w) * (1.f + 0.08f * m), (1.f + 0.02f * w) * (1.f - 0.12f * m), (1.f - 0.24f * w) * (1.f + 0.08f * m)};
    for (int i = 0; i < 3; ++i) {
        float x = c[i];
        x = gain > 1.f ? x * gain / (1.f + (gain - 1.f) * x) : x * gain;  // a clarear, o branco não rebenta
        x = unit(x * tint[i]);
        c[i] = k[1] > 0.f ? x + (x * x * (3.f - 2.f * x) - x) * k[1] * 1.3f : 0.5f + (x - 0.5f) * (1.f + 0.7f * k[1]);
        c[i] = unit(c[i]);
    }
    float l = luma(c);
    const float hi = smooth(0.3f, 1.f, l) * k[2], lo = (1.f - smooth(0.f, 0.65f, l)) * k[3];
    for (int i = 0; i < 3; ++i) {
        c[i] = hi > 0.f ? c[i] + (1.f - c[i]) * 0.55f * hi : c[i] * (1.f + 0.4f * hi);
        c[i] = c[i] * (1.f + (lo > 0.f ? 1.1f : 0.75f) * lo);
    }
    l = luma(c);
    for (int i = 0; i < 3; ++i) {
        c[i] = unit(l + (c[i] - l) * (1.f + k[4]));
        c[i] = unit(c[i] + t.low[i] * (1.f - unit(l)) + t.high[i] * unit(l));
        c[i] = c[i] * (1.f - 0.26f * k[7]) + 0.18f * k[7];
    }
}
/** O filtro, com a sua força, depois a mão e no fim as curvas. */
struct Colours {
    Tone look, hand;
    Table table;
    float mix = 0.f;
    bool any = false, own = false;
    explicit Colours(const Grade& g) : look(toneOf(kLooks[g.look])), hand(toneOf(g)), table(g.curves), mix(g.filtered() ? static_cast<float>(g.strength) / 100.f : 0.f), own(!still(hand)) { any = mix > 0.f || own || table.any; }
    void operator()(float c[3]) const {
        if (mix > 0.f) { float d[3] = {c[0], c[1], c[2]}; tone(look, d); for (int i = 0; i < 3; ++i) c[i] += (d[i] - c[i]) * mix; }
        if (own) tone(hand, c);
        if (table.any) table(c);
    }
};

// ---------- a nitidez e o desfocado ----------
/** O esbatido em píxeis do alvo; [side]: o lado menor do filme nele. A desfocar cresce devagar ao princípio; a dar nitidez é sempre pequeno. */
inline float spread(float sharp, float side) { const float u = -sharp; return sharp < 0.f ? u * std::sqrt(u) * 0.07f * side : std::max(0.7f, side * 0.0022f); }
inline float bite(float sharp) { return sharp > 0.f ? sharp * 2.f : 0.f; }
constexpr float kMostSpread = 4.f;  // esbate-se em ponto pequeno, onde nunca passa disto
inline int shrink(float sd) { int n = 1; while (sd / static_cast<float>(n) > kMostSpread && n < 64) n *= 2; return n; }
constexpr int kTaps = 13;
/** Os pesos do esbatido, do meio para fora; devolve quantos são. */
inline int weights(float sd, float out[kTaps]) {
    const int r = std::min(kTaps - 1, std::max(1, static_cast<int>(std::ceil(sd * 3.f))));
    float all = 0.f;
    for (int i = 0; i <= r; ++i) all += (out[i] = std::exp(-0.5f * static_cast<float>(i * i) / std::max(1e-4f, sd * sd))) * (i ? 2.f : 1.f);
    for (int i = 0; i <= r; ++i) out[i] /= all;
    return r + 1;
}

// ---------- a vinheta e o grão ----------
/** Quanto a beira pesa em (u, v), de 0 a 1 na imagem do pedaço. */
inline float rim(float u, float v) { const float x = 2.f * u - 1.f, y = 2.f * v - 1.f; return smooth(0.12f, 1.f, (x * x + y * y) * 0.5f); }
inline float rimmed(float c, float r, float edge) { return edge > 0.f ? c * (1.f - 0.9f * edge * r) : c + (1.f - c) * 0.8f * -edge * r; }
constexpr int kGrainRate = 12;       // muda 12 vezes por segundo
constexpr float kGrain = 0.4f;
inline float grainCell(float side) { return std::max(1.f, side / 540.f); }  // [side]: do filme, nas medidas dele
/** Um número ao acaso, de -0,5 a 0,5, por ponto do filme. */
inline float noise(int32_t x, int32_t y, uint32_t seed) {
    uint32_t v = (static_cast<uint32_t>(x) * 1597334677u) ^ (static_cast<uint32_t>(y) * 3812015801u) ^ (seed * 2654435769u);
    v ^= v >> 15; v *= 2246822519u; v ^= v >> 13; v *= 3266489917u; v ^= v >> 16;
    return static_cast<float>(v >> 8) / 16777216.f - 0.5f;
}

/** Uma imagem esbatida, em ponto pequeno: [n] vezes menor. */
struct Small { std::vector<float> px; int w = 0, h = 0, n = 1; };
/** Esbate [sd] pontos a imagem [px], w x h, de quatro canais. Fora dela conta como a beira. */
inline Small soften(const std::vector<float>& px, int w, int h, float sd) {
    Small s;
    const int n = s.n = shrink(sd), lw = s.w = (w + n - 1) / n, lh = s.h = (h + n - 1) / n;
    s.px.assign(static_cast<size_t>(lw) * static_cast<size_t>(lh) * 4, 0.f);
    std::vector<float> other(s.px.size());
    const auto low = [lw](int x, int y) { return (static_cast<size_t>(y) * static_cast<size_t>(lw) + static_cast<size_t>(x)) * 4; };
    for (int y = 0; y < lh; ++y) for (int x = 0; x < lw; ++x) for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) {
        const size_t q = (static_cast<size_t>(std::min(h - 1, y * n + j)) * static_cast<size_t>(w) + static_cast<size_t>(std::min(w - 1, x * n + i))) * 4;
        for (size_t c = 0; c < 4; ++c) s.px[low(x, y) + c] += px[q + c] / static_cast<float>(n * n);
    }
    float k[kTaps];
    const int taps = weights(sd / static_cast<float>(n), k);
    for (const bool across : {true, false}) {
        for (int y = 0; y < lh; ++y) for (int x = 0; x < lw; ++x) for (size_t c = 0; c < 4; ++c) {
            float v = k[0] * s.px[low(x, y) + c];
            for (int i = 1; i < taps; ++i) {
                const auto near = [&](int d) { return across ? low(std::max(0, std::min(lw - 1, x + d)), y) : low(x, std::max(0, std::min(lh - 1, y + d))); };
                v += k[i] * (s.px[near(i) + c] + s.px[near(-i) + c]);
            }
            other[low(x, y) + c] = v;
        }
        s.px.swap(other);
    }
    return s;
}

/** Onde se está: do filme para o alvo ([film]), do pedaço para o alvo ([piece]), a medida do filme e o que nele ocupa a imagem do pedaço. */
struct Where { Xform film, piece; float w = 1.f, h = 1.f, x = 0.f, y = 0.f, iw = 1.f, ih = 1.f; uint32_t seed = 0; };

/**
 * Faz a cor à imagem [px], w x h, multiplicada pela transparência e de 0 a [full]. O canto dela está em ([x0], [y0]) do alvo.
 * Fora dela conta como a beira: um vídeo desfocado não fica com a borda transparente.
 */
inline void apply(const Grade& g, const Where& at, std::vector<float>& px, int x0, int y0, int w, int h, float full = 1.f) {
    if (g.still() || w <= 0 || h <= 0) return;
    const auto idx = [w](int x, int y) { return (static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4; };
    const float side = std::min(at.w, at.h), sharp = whole(g, Sharp), edge = whole(g, Edge), grain = whole(g, Grain) * kGrain;
    if (full != 1.f) for (float& v : px) v /= full;
    if (sharp != 0.f) {
        const Small small = soften(px, w, h, spread(sharp, side * at.film.scale));
        const int n = small.n, lw = small.w, lh = small.h;
        const auto low = [lw](int x, int y) { return (static_cast<size_t>(y) * static_cast<size_t>(lw) + static_cast<size_t>(x)) * 4; };
        const float f = bite(sharp);
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
            const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(n) - 0.5f, v = (static_cast<float>(y) + 0.5f) / static_cast<float>(n) - 0.5f;
            const int i = static_cast<int>(std::floor(u)), j = static_cast<int>(std::floor(v));
            const float a = u - static_cast<float>(i), b = v - static_cast<float>(j);
            const int i0 = std::max(0, i), i1 = std::min(lw - 1, i + 1), j0 = std::max(0, j), j1 = std::min(lh - 1, j + 1);
            float* const d = &px[idx(x, y)];
            for (size_t c = 0; c < 4; ++c) {
                const float s = (small.px[low(i0, j0) + c] * (1.f - a) + small.px[low(i1, j0) + c] * a) * (1.f - b) + (small.px[low(i0, j1) + c] * (1.f - a) + small.px[low(i1, j1) + c] * a) * b;
                if (sharp < 0.f) d[c] = s; else if (c < 3) d[c] = std::max(0.f, std::min(d[3], d[c] + f * (d[c] - s)));
            }
        }
    }
    const Colours colour(g);
    const float cell = grainCell(side);
    if (colour.any || edge != 0.f || grain > 0.f) for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        float* const d = &px[idx(x, y)];
        if (d[3] <= 0.f) continue;
        const float X = static_cast<float>(x + x0) + 0.5f, Y = static_cast<float>(y + y0) + 0.5f;
        float c[3] = {std::min(1.f, d[0] / d[3]), std::min(1.f, d[1] / d[3]), std::min(1.f, d[2] / d[3])}, u, v;
        if (colour.any) colour(c);
        if (edge != 0.f) {
            at.piece.invert(X, Y, &u, &v);
            const float r = rim((u - at.x) / at.iw, (v - at.y) / at.ih);
            for (float& i : c) i = rimmed(i, r, edge);
        }
        if (grain > 0.f) {
            at.film.invert(X, Y, &u, &v);
            const float q = grain * noise(static_cast<int32_t>(std::floor(u / cell)), static_cast<int32_t>(std::floor(v / cell)), at.seed);
            for (float& i : c) i = unit(i + q);
        }
        for (int i = 0; i < 3; ++i) d[i] = c[i] * d[3];
    }
    if (full != 1.f) for (float& v : px) v *= full;
}
/** Uma miniatura opaca com esta cor (sem nitidez nem grão, que ali não se veem). */
inline std::vector<uint8_t> tinted(const Grade& g, const std::vector<uint8_t>& rgba, int w, int h) {
    std::vector<uint8_t> out = rgba;
    const Colours colour(g);
    const float edge = whole(g, Edge);
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        uint8_t* const d = &out[(static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4];
        float c[3] = {static_cast<float>(d[0]) / 255.f, static_cast<float>(d[1]) / 255.f, static_cast<float>(d[2]) / 255.f};
        colour(c);
        const float r = edge != 0.f ? rim((static_cast<float>(x) + 0.5f) / static_cast<float>(w), (static_cast<float>(y) + 0.5f) / static_cast<float>(h)) : 0.f;
        for (int i = 0; i < 3; ++i) d[i] = static_cast<uint8_t>(unit(edge != 0.f ? rimmed(c[i], r, edge) : c[i]) * 255.f + 0.5f);
    }
    return out;
}

}  // namespace studio::grade
