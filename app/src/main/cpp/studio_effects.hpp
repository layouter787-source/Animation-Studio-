// Os efeitos do editor de vídeo: tremer, glitch, desfocar, distorcer, luz, retro, estilo, ambiente. Cada um escreve-se uma só vez, na língua
// que o C++ e a placa gráfica têm em comum (STUDIO_FX): o mesmo texto compila-se aqui e vai para o programa dela (studio_gleffects.hpp). Por isso
// o ecrã e o vídeo não podem sair diferentes. Um pedaço pode levar vários, uns por cima dos outros, e a força e o tamanho de cada um podem ter
// keyframes.
//
// Dentro de um efeito: [p] é o ponto a contar do meio do pedaço, com o lado menor dele a valer 1 e o y para baixo; H, metade do pedaço; F, a
// força (0 a 1); D, o segundo cursor (0 a 1); T, o tempo em segundos, já com a rapidez. pix(p) é a imagem do pedaço nesse ponto e soft(p) a mesma
// esbatida; as cores vêm e vão multiplicadas pela transparência. Tudo o que é número leva ponto ("2.0"): a placa não aceita "2" no lugar de um real.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "studio_grade.hpp"
#include "studio_warp.hpp"
#include "studio_xform.hpp"

namespace studio::fx {

// ---------- a língua comum ----------
namespace sl {
struct vec2 { float x = 0, y = 0; vec2() = default; explicit vec2(float v) : x(v), y(v) {} vec2(float a, float b) : x(a), y(b) {} };
struct vec3 { float r = 0, g = 0, b = 0; vec3() = default; explicit vec3(float v) : r(v), g(v), b(v) {} vec3(float x, float y, float z) : r(x), g(y), b(z) {} };
struct vec4 { float r = 0, g = 0, b = 0, a = 0; vec4() = default; explicit vec4(float v) : r(v), g(v), b(v), a(v) {} vec4(float x, float y, float z, float w) : r(x), g(y), b(z), a(w) {} vec4(vec3 c, float w) : r(c.r), g(c.g), b(c.b), a(w) {} };
#define STUDIO_OP(op) \
    inline vec2 operator op(vec2 a, vec2 b) { return {a.x op b.x, a.y op b.y}; } \
    inline vec2 operator op(vec2 a, float b) { return {a.x op b, a.y op b}; } \
    inline vec2 operator op(float a, vec2 b) { return {a op b.x, a op b.y}; } \
    inline vec3 operator op(vec3 a, vec3 b) { return {a.r op b.r, a.g op b.g, a.b op b.b}; } \
    inline vec3 operator op(vec3 a, float b) { return {a.r op b, a.g op b, a.b op b}; } \
    inline vec3 operator op(float a, vec3 b) { return {a op b.r, a op b.g, a op b.b}; } \
    inline vec4 operator op(vec4 a, vec4 b) { return {a.r op b.r, a.g op b.g, a.b op b.b, a.a op b.a}; } \
    inline vec4 operator op(vec4 a, float b) { return {a.r op b, a.g op b, a.b op b, a.a op b}; } \
    inline vec4 operator op(float a, vec4 b) { return {a op b.r, a op b.g, a op b.b, a op b.a}; }
STUDIO_OP(+) STUDIO_OP(-) STUDIO_OP(*) STUDIO_OP(/)
#undef STUDIO_OP
template <class V, class W> inline V& operator+=(V& a, W b) { a = a + b; return a; }
template <class V, class W> inline V& operator-=(V& a, W b) { a = a - b; return a; }
template <class V, class W> inline V& operator*=(V& a, W b) { a = a * b; return a; }
template <class V, class W> inline V& operator/=(V& a, W b) { a = a / b; return a; }
inline float sin(float v) { return std::sin(v); }
inline float cos(float v) { return std::cos(v); }
inline float exp(float v) { return std::exp(v); }
inline float sqrt(float v) { return std::sqrt(v); }
inline float pow(float a, float b) { return std::pow(a, b); }
inline float atan(float y, float x) { return std::atan2(y, x); }
inline float abs(float v) { return std::fabs(v); }
inline float floor(float v) { return std::floor(v); }
inline float fract(float v) { return v - std::floor(v); }
inline float mod(float a, float b) { return a - b * std::floor(a / b); }
inline float sign(float v) { return v > 0.f ? 1.f : v < 0.f ? -1.f : 0.f; }
inline float min(float a, float b) { return std::min(a, b); }
inline float max(float a, float b) { return std::max(a, b); }
inline float clamp(float v, float a, float b) { return std::min(std::max(v, a), b); }
inline float mix(float a, float b, float t) { return a * (1.f - t) + b * t; }
inline float step(float e, float v) { return v < e ? 0.f : 1.f; }
inline float smoothstep(float a, float b, float v) { const float t = clamp((v - a) / (b - a), 0.f, 1.f); return t * t * (3.f - 2.f * t); }
inline vec2 abs(vec2 v) { return {abs(v.x), abs(v.y)}; }
inline vec2 floor(vec2 v) { return {floor(v.x), floor(v.y)}; }
inline vec2 fract(vec2 v) { return {fract(v.x), fract(v.y)}; }
inline vec2 mod(vec2 a, vec2 b) { return {mod(a.x, b.x), mod(a.y, b.y)}; }
inline vec2 min(vec2 a, vec2 b) { return {min(a.x, b.x), min(a.y, b.y)}; }
inline vec2 max(vec2 a, vec2 b) { return {max(a.x, b.x), max(a.y, b.y)}; }
inline vec2 clamp(vec2 v, vec2 a, vec2 b) { return {clamp(v.x, a.x, b.x), clamp(v.y, a.y, b.y)}; }
inline vec2 mix(vec2 a, vec2 b, float t) { return a * (1.f - t) + b * t; }
inline vec3 mix(vec3 a, vec3 b, float t) { return a * (1.f - t) + b * t; }
inline vec4 mix(vec4 a, vec4 b, float t) { return a * (1.f - t) + b * t; }
inline vec3 floor(vec3 v) { return {floor(v.r), floor(v.g), floor(v.b)}; }
inline vec3 abs(vec3 v) { return {abs(v.r), abs(v.g), abs(v.b)}; }
inline vec3 clamp(vec3 v, float a, float b) { return {clamp(v.r, a, b), clamp(v.g, a, b), clamp(v.b, a, b)}; }
inline vec3 max(vec3 v, float a) { return {max(v.r, a), max(v.g, a), max(v.b, a)}; }
inline float dot(vec2 a, vec2 b) { return a.x * b.x + a.y * b.y; }
inline float dot(vec3 a, vec3 b) { return a.r * b.r + a.g * b.g + a.b * b.b; }
inline float length(vec2 a) { return std::sqrt(dot(a, a)); }
inline float length(vec3 a) { return std::sqrt(dot(a, a)); }

/** Uma imagem para ler: multiplicada pela transparência, de 0 a 1. */
struct Image {
    const float* px = nullptr; int w = 0, h = 0;
    vec4 at(float X, float Y) const {  // o que está entre quatro pontos, como a placa faz
        const float u = X - 0.5f, v = Y - 0.5f;
        const int i = static_cast<int>(std::floor(u)), j = static_cast<int>(std::floor(v));
        const float a = u - static_cast<float>(i), b = v - static_cast<float>(j);
        const auto in = [](int k, int n) { return static_cast<size_t>(std::max(0, std::min(n - 1, k))); };
        const float *p = px + (in(j, h) * static_cast<size_t>(w) + in(i, w)) * 4, *q = px + (in(j, h) * static_cast<size_t>(w) + in(i + 1, w)) * 4;
        const float *r = px + (in(j + 1, h) * static_cast<size_t>(w) + in(i, w)) * 4, *s = px + (in(j + 1, h) * static_cast<size_t>(w) + in(i + 1, w)) * 4;
        const auto k = [&](int c) { return (p[c] * (1.f - a) + q[c] * a) * (1.f - b) + (r[c] * (1.f - a) + s[c] * a) * b; };
        return {k(0), k(1), k(2), k(3)};
    }
};
/** O que há à volta de um efeito enquanto se faz uma imagem. */
struct Base {
    float F = 0, D = 0, T = 0;
    vec2 H{0.5f, 0.5f};
    Image image, blurred;
    float small = 1.f, opacity = 1.f, inset = 0.f;  // [small]: quantas vezes a esbatida é mais pequena
    bool fill = false;                              // o pedaço enche o quadro dele: fora da beira, a imagem dobra-se para dentro
    float m[4] = {1, 0, 0, 1}, o[2] = {0, 0};       // de [p] para os pontos da imagem
    vec2 lo{0, 0}, hi{1, 1};                        // o que do filme lá está
    vec4 Ka, Kb;                                    // as medidas de um recorte ou de uma máscara
    static float back(float v, float h) { const float k = mod(v + h, 4.f * h); return (k < 2.f * h ? k : 4.f * h - k) - h; }
    vec2 spot(vec2 p) const {
        if (fill) p = vec2(back(p.x, H.x - inset), back(p.y, H.y - inset));
        const vec2 q(m[0] * p.x + m[2] * p.y + o[0], m[1] * p.x + m[3] * p.y + o[1]), c = (lo + hi) * 0.5f, h = (hi - lo) * 0.5f;
        return vec2(back(q.x - c.x, h.x), back(q.y - c.y, h.y)) + c;
    }
    vec4 pix(vec2 p) const { const vec2 q = spot(p); return image.at(q.x, q.y); }
    vec4 soft(vec2 p) const { const vec2 q = spot(p) / small; const vec4 c = blurred.at(q.x, q.y); return fill ? c * (opacity / max(c.a, 0.001f)) : c; }
    /** Um número ao acaso, de 0 a 1, para o quadrado em que [c] está. */
    static float rnd(vec2 c, float s) { return grade::noise(static_cast<int32_t>(std::floor(c.x)), static_cast<int32_t>(std::floor(c.y)), static_cast<uint32_t>(static_cast<int32_t>(s))) + 0.5f; }
    static vec3 rgb(vec4 c) { return {c.r, c.g, c.b}; }
};
}  // namespace sl

/** O que vai para a placa antes de tudo: o mesmo que [Base], escrito para ela. */
inline constexpr const char* kBaseText =
    "uniform sampler2D t, st; uniform float F, D, T, small, opacity, inset, flipH, unit; uniform vec2 H, lo, hi; uniform int fill, bound; uniform mat2 pm, fm; uniform vec2 po, fo; uniform vec4 Ka, Kb;\n"
    "float back(float v, float h){ float k = mod(v + h, 4.0 * h); return (k < 2.0 * h ? k : 4.0 * h - k) - h; }\n"
    "vec2 spot(vec2 p){ if (fill > 0) p = vec2(back(p.x, H.x - inset), back(p.y, H.y - inset)); vec2 q = fm * p + fo, c = (lo + hi) * 0.5, h = (hi - lo) * 0.5; return vec2(back(q.x - c.x, h.x), back(q.y - c.y, h.y)) + c; }\n"
    "vec4 pix(vec2 p){ return textureLod(t, spot(p) / vec2(textureSize(t, 0)), 0.0); }\n"
    "vec4 soft(vec2 p){ vec4 c = textureLod(st, spot(p) / small / vec2(textureSize(st, 0)), 0.0); return fill > 0 ? c * (opacity / max(c.a, 0.001)) : c; }\n"
    "float rnd(vec2 c, float s){ ivec2 q = ivec2(floor(c)); uint v = (uint(q.x) * 1597334677u) ^ (uint(q.y) * 3812015801u) ^ (uint(int(s)) * 2654435769u);\n"
    "  v ^= v >> 15; v *= 2246822519u; v ^= v >> 13; v *= 3266489917u; v ^= v >> 16; return float(v >> 8) / 16777216.0; }\n"
    "vec3 rgb(vec4 c){ return c.rgb; }\n";

// O que serve a vários efeitos, também uma só vez. (Na placa, STUDIO_CONST não é nada.)
#define STUDIO_CONST const
#define STUDIO_SHARED(...) \
    namespace sl { struct Kit : Base { __VA_ARGS__ }; } \
    inline constexpr const char* kSharedText = #__VA_ARGS__;
STUDIO_SHARED(
    float lum(vec3 c) STUDIO_CONST { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }
    vec2 turn(vec2 p, float a) STUDIO_CONST { float c = cos(a); float s = sin(a); return vec2(c * p.x - s * p.y, s * p.x + c * p.y); }
    float noise(vec2 p, float s) STUDIO_CONST {
        vec2 i = floor(p); vec2 f = p - i; f = f * f * (3.0 - 2.0 * f);
        return mix(mix(rnd(i, s), rnd(i + vec2(1.0, 0.0), s), f.x), mix(rnd(i + vec2(0.0, 1.0), s), rnd(i + vec2(1.0, 1.0), s), f.x), f.y);
    }
    float cloud(vec2 p, float s) STUDIO_CONST { return noise(p, s) * 0.5 + noise(p * 2.03 + 7.1, s + 1.0) * 0.27 + noise(p * 4.1 + 3.7, s + 2.0) * 0.15 + noise(p * 8.3 + 1.9, s + 3.0) * 0.08; }
    vec3 hue(float h) STUDIO_CONST { return clamp(vec3(abs(fract(h) * 6.0 - 3.0) - 1.0, 2.0 - abs(fract(h) * 6.0 - 2.0), 2.0 - abs(fract(h) * 6.0 - 4.0)), 0.0, 1.0); }
    vec3 paint(float d) STUDIO_CONST { return d < 0.04 ? vec3(1.0) : d > 0.96 ? vec3(0.0) : hue((d - 0.04) / 0.92); }
    vec3 bare(vec4 c) STUDIO_CONST { return clamp(rgb(c) / max(c.a, 0.0001), 0.0, 1.0); }
    vec4 dye(vec3 c, float a) STUDIO_CONST { return vec4(clamp(c, 0.0, 1.0) * a, a); }
    vec4 lit(vec4 c, vec3 l) STUDIO_CONST { vec3 k = bare(c); return dye(k + l - k * clamp(l, 0.0, 1.0), c.a); }
    vec4 over(vec4 a, vec4 b) STUDIO_CONST { return a + b * (1.0 - a.a); }
    vec4 split(vec2 p, vec2 o) STUDIO_CONST { vec4 a = pix(p + o); vec4 c = pix(p); vec4 b = pix(p - o); return vec4(a.r, c.g, b.b, max(c.a, max(a.a, b.a))); }
    float beat(float t) STUDIO_CONST { return exp(-5.0 * fract(t)); }
    float edge(vec2 p, float w) STUDIO_CONST {
        float a = lum(bare(pix(p + vec2(-w, -w)))); float b = lum(bare(pix(p + vec2(0.0, -w)))); float c = lum(bare(pix(p + vec2(w, -w))));
        float d = lum(bare(pix(p + vec2(-w, 0.0)))); float e = lum(bare(pix(p + vec2(w, 0.0))));
        float f = lum(bare(pix(p + vec2(-w, w)))); float g = lum(bare(pix(p + vec2(0.0, w)))); float h = lum(bare(pix(p + vec2(w, w))));
        return length(vec2(c + 2.0 * e + h - a - 2.0 * d - f, f + 2.0 * g + h - a - 2.0 * b - c));
    }
)

/** Faz as linhas de uma imagem com um efeito: [out] fica com w x h pontos, a contar do princípio dela. */
struct Rows { float* out; int w, h; float pm[4], po[2]; float unit; bool bound; };  // [pm], [po]: do ponto da imagem para [p]; [unit]: quantos pontos da imagem vale 1
template <class E> void over(const sl::Base& b, const Rows& r) {
    E e;
    static_cast<sl::Base&>(e) = b;
    for (int y = 0; y < r.h; ++y) for (int x = 0; x < r.w; ++x) {
        const float X = static_cast<float>(x) + 0.5f, Y = static_cast<float>(y) + 0.5f;
        const sl::vec2 p(r.pm[0] * X + r.pm[2] * Y + r.po[0], r.pm[1] * X + r.pm[3] * Y + r.po[1]);
        sl::vec4 c = e.fx(p);
        if (r.bound) c = c * (sl::clamp((b.H.x - std::fabs(p.x)) * r.unit + 0.5f, 0.f, 1.f) * sl::clamp((b.H.y - std::fabs(p.y)) * r.unit + 0.5f, 0.f, 1.f));
        float* const q = r.out + (static_cast<size_t>(y) * static_cast<size_t>(r.w) + static_cast<size_t>(x)) * 4;
        q[3] = sl::clamp(c.a, 0.f, 1.f);
        q[0] = sl::clamp(c.r, 0.f, q[3]); q[1] = sl::clamp(c.g, 0.f, q[3]); q[2] = sl::clamp(c.b, 0.f, q[3]);
    }
}
struct Recipe { const char* text = nullptr; void (*run)(const sl::Base&, const Rows&) = nullptr; };
#define STUDIO_FX(name, ...) \
    namespace sl { struct name##Fx : Kit { vec4 fx(vec2 p) const __VA_ARGS__ }; } \
    inline constexpr Recipe k##name{#__VA_ARGS__, &over<sl::name##Fx>};

// ---------- movimento ----------
STUDIO_FX(Shake, { vec2 o = vec2(noise(vec2(T * 11.0, 0.5), 1.0), noise(vec2(T * 11.0, 0.5), 2.0)) - 0.5; return pix((p + o * F * 0.2) / (1.0 + F * 0.08)); })
STUDIO_FX(Quake, {
    float k = floor(T * 18.0); vec2 o = vec2(rnd(vec2(k, 0.0), 1.0), rnd(vec2(k, 0.0), 2.0)) - 0.5; float a = rnd(vec2(k, 0.0), 3.0) - 0.5;
    vec2 q = turn(p, a * F * 0.16) + o * F * 0.22; q = q / (1.0 + F * 0.12 + 0.1 * F * rnd(vec2(k, 0.0), 4.0));
    vec4 c = vec4(0.0); for (int i = 0; i < 6; ++i) c += pix(q + o * F * 0.05 * (float(i) / 5.0 - 0.5)); return c / 6.0;
})
STUDIO_FX(Hand, { vec2 o = vec2(cloud(vec2(T * 0.9, 0.5), 1.0), cloud(vec2(T * 0.9, 0.5), 9.0)) - 0.5; float a = cloud(vec2(T * 0.7, 0.5), 17.0) - 0.5; return pix(turn(p + o * F * 0.22, a * F * 0.14) / (1.0 + F * 0.07)); })
STUDIO_FX(Pulse, { return pix(p / (1.0 + F * 0.5 * beat(T * 2.0))); })
STUDIO_FX(Heart, { float t = fract(T * 1.1); float k = exp(-60.0 * (t - 0.1) * (t - 0.1)) + 0.65 * exp(-60.0 * (t - 0.38) * (t - 0.38)); return pix(p / (1.0 + F * 0.32 * k)); })
STUDIO_FX(Swing, { return pix(turn(p, sin(T * 3.1416) * F * 0.6) / (1.0 + 0.25 * F * abs(sin(T * 3.1416)))); })
STUDIO_FX(Hop, { float t = fract(T * 1.5); float y = 4.0 * t * (1.0 - t); return pix(p + vec2(0.0, y * F * 0.35)); })
STUDIO_FX(Rush, { float t = fract(T * 0.7); float z = 1.0 + F * 1.2 * t * t; vec4 c = vec4(0.0); for (int i = 0; i < 12; ++i) c += pix(p / (z * (1.0 + F * 0.16 * t * float(i) / 11.0))); return c / 12.0; })
STUDIO_FX(Whirl, { float a = T * 1.6; vec4 c = vec4(0.0); for (int i = 0; i < 12; ++i) c += pix(turn(p, a + F * 0.5 * float(i) / 11.0)); return c / 12.0; })
STUDIO_FX(Slide, { float a = D * 6.2832; float t = T * (0.1 + F * 1.4); return pix(p - vec2(cos(a), sin(a)) * t); })
STUDIO_FX(Impact, {
    float b = beat(T * 1.6); float k = floor(T * 24.0); vec2 o = (vec2(rnd(vec2(k, 0.0), 1.0), rnd(vec2(k, 0.0), 2.0)) - 0.5) * F * 0.18 * b; vec2 q = (p + o) / (1.0 + F * 0.4 * b);
    vec4 c = vec4(0.0); for (int i = 0; i < 8; ++i) c += split(q * (1.0 - F * 0.12 * b * float(i) / 7.0), q * F * 0.05 * b); c = c / 8.0; return lit(c, vec3(F * 0.35 * b * b));
})

// ---------- glitch ----------
STUDIO_FX(Split, { float a = D * 6.2832; return split(p, vec2(cos(a), sin(a)) * F * 0.09); })
STUDIO_FX(SplitBeat, { float k = floor(T * 12.0); float on = step(0.45, rnd(vec2(k, 0.0), 5.0)); vec2 o = vec2(rnd(vec2(k, 0.0), 1.0) - 0.5, (rnd(vec2(k, 0.0), 2.0) - 0.5) * 0.4); return split(p, o * F * 0.2 * on); })
STUDIO_FX(Glitch, {
    float k = floor(T * 14.0); float hot = step(0.35, rnd(vec2(k, 0.0), 6.0)); float n = 8.0 + 26.0 * rnd(vec2(k, 0.0), 7.0); float row = floor(p.y * n);
    float go = step(1.0 - 0.55 * F, rnd(vec2(row, k), 1.0)) * hot; float dx = (rnd(vec2(row, k), 2.0) - 0.5) * F * 0.7 * go;
    vec4 c = split(p + vec2(dx, 0.0), vec2(F * 0.05 * hot * (rnd(vec2(k, 0.0), 3.0) + 0.2), 0.0));
    vec2 cell = floor(p * vec2(7.0, 15.0)); float bad = step(1.0 - 0.09 * F, rnd(cell + vec2(k * 17.0, 0.0), 4.0)) * hot; vec4 z = pix(p + vec2(0.3, 0.12)); return mix(c, dye(vec3(1.0) - bare(z), z.a), bad * 0.85);
})
STUDIO_FX(Slices, {
    float k = floor(T * 7.0); float n = 3.0 + D * 26.0; float row = floor(p.y * n); float t = fract(T * 7.0); float go = step(1.0 - 0.3 - 0.6 * F, rnd(vec2(row, k), 1.0));
    return pix(p + vec2((rnd(vec2(row, k), 2.0) - 0.5) * F * 0.9 * go * (1.0 - t * t), 0.0));
})
STUDIO_FX(Blocks, {
    float k = floor(T * 9.0); float n = 4.0 + (1.0 - D) * 18.0; vec2 cell = floor(p * vec2(n * 0.6, n)); float go = step(1.0 - 0.5 * F, rnd(cell + vec2(k * 31.0, 0.0), 1.0));
    vec2 o = (vec2(rnd(cell, k + 2.0), rnd(cell, k + 40.0)) - 0.5) * go * 0.45; vec4 c = pix(p + o); vec3 v = bare(c); float w = rnd(cell, k + 80.0); return go > 0.0 ? dye(w < 0.33 ? vec3(v.g, v.b, v.r) : w < 0.66 ? v * 1.4 : v, c.a) : c;
})
STUDIO_FX(BadSignal, {
    float w = noise(vec2(p.y * 5.0 + T * 3.0, T * 2.0), 1.0); float d = (noise(vec2(p.y * 70.0, floor(T * 24.0)), 2.0) - 0.5) * F * 0.12 + (w > 0.68 ? (w - 0.68) * F * 1.6 : 0.0);
    vec4 c = split(p + vec2(d, 0.0), vec2(F * 0.014, 0.0)); float s = rnd(p * vec2(150.0, 260.0), floor(T * 24.0)); float bar = smoothstep(0.66, 0.8, noise(vec2(p.y * 7.0 - T * 2.6, floor(T * 9.0)), 3.0));
    return lit(dye(bare(c) * (1.0 - 0.3 * F * s), c.a), vec3(bar * s * F * 0.8));
})
STUDIO_FX(Roll, { float t = fract(T * 0.45); float go = smoothstep(0.55, 1.0, t); float y = p.y + H.y - go * F * H.y * 2.0; float v = mod(y, 2.0 * H.y); float gap = smoothstep(0.0, 0.03, v) * (1.0 - step(2.0 * H.y - 0.004, v)); vec4 c = pix(vec2(p.x + 0.05 * F * go * sin(p.y * 40.0), v - H.y)); return go > 0.0 ? dye(bare(c) * gap, c.a) : c; })
STUDIO_FX(Drag, { float x = (D - 0.5) * 2.0 * H.x + 0.03 * sin(T * 3.0); float n = 90.0;  float len = F * (0.3 + 0.7 * rnd(vec2(floor(p.y * n), 0.0), 1.0)) * 2.0 * H.x; float to = p.x - x; return to > 0.0 ? mix(pix(vec2(x, p.y)), pix(p), smoothstep(0.96, 1.0, to / max(len, 0.0001))) : pix(p); })
STUDIO_FX(Melt, { float col = floor(p.x * 60.0); float n = noise(vec2(col * 0.35, 0.5), 1.0) * 0.7 + rnd(vec2(col, 0.0), 2.0) * 0.3; float d = F * n * (0.35 + 0.35 * sin(T * 1.2)) * (p.y + H.y); return pix(vec2(p.x, p.y - d)); })

// ---------- desfoque ----------
STUDIO_FX(Blur, { return soft(p); })
STUDIO_FX(Smear, { float a = D * 3.1416; vec2 d = vec2(cos(a), sin(a)) * F * 0.4; vec4 c = vec4(0.0); for (int i = 0; i < 28; ++i) c += pix(p + d * (float(i) / 27.0 - 0.5)); return c / 28.0; })
STUDIO_FX(ZoomBlur, { vec4 c = vec4(0.0); float w = 0.0; for (int i = 0; i < 28; ++i) { float k = float(i) / 27.0; float g = 1.0 - 0.6 * k; c += pix(p * (1.0 - F * 0.55 * k)) * g; w += g; } return c / w; })
STUDIO_FX(SpinBlur, { vec4 c = vec4(0.0); for (int i = 0; i < 28; ++i) c += pix(turn(p, F * 0.8 * (float(i) / 27.0 - 0.5))); return c / 28.0; })
STUDIO_FX(Tilt, { float d = abs(p.y - (D - 0.5) * 1.6 * H.y) / H.y; vec4 c = mix(pix(p), soft(p), smoothstep(0.16, 0.5, d)); vec3 v = bare(c); return dye(mix(vec3(lum(v)), v, 1.0 + 0.35 * F), c.a); })
STUDIO_FX(Centre, { float d = length(p / H); return mix(pix(p), soft(p), smoothstep(0.2 + 0.8 * D, 0.5 + 0.9 * D, d)); })
STUDIO_FX(Dream, { vec4 a = pix(p); vec3 s = bare(soft(p)); vec3 k = bare(a); return dye(mix(k, vec3(1.0) - (vec3(1.0) - k) * (vec3(1.0) - s * 0.85), F) * (1.0 - 0.12 * F), a.a); })
STUDIO_FX(Frost, { float n = 60.0 + 160.0 * (1.0 - D); vec2 c = floor(p * n); vec2 o = vec2(rnd(c, 1.0), rnd(c, 2.0)) - 0.5; return pix(p + o * F * 0.16); })

// ---------- distorção ----------
STUDIO_FX(Waves, { float n = 4.0 + (1.0 - D) * 26.0; return pix(p + vec2(sin(p.y * n + T * 4.0), cos(p.x * n * 0.8 + T * 3.4)) * F * 0.1); })
STUDIO_FX(Ripple, { float r = length(p); float n = 14.0 + (1.0 - D) * 46.0; float w = sin(r * n - T * 7.0) * exp(-1.2 * r); vec2 d = p / max(r, 0.001); vec4 c = pix(p + d * w * F * 0.09); return lit(c, vec3(max(w, 0.0) * F * 0.14)); })
STUDIO_FX(Twirl, { float r = length(p); float R = 0.25 + 0.75 * D; float k = max(0.0, 1.0 - r / R); return pix(turn(p, k * k * F * 9.0)); })
STUDIO_FX(Bulge, { float r = length(p); float R = 0.2 + 0.6 * D; float k = clamp(r / R, 0.0, 1.0); return pix(p * mix(1.0, 0.35 + 0.65 * k * k, F * (1.0 - step(1.0, k)))); })
STUDIO_FX(Pinch, { float r = length(p); float R = 0.25 + 0.65 * D; float k = max(0.0, 1.0 - r / R); return pix(p * (1.0 + 2.6 * F * k * k)); })
STUDIO_FX(Fisheye, { float r = dot(p, p) / dot(H, H); return pix(p * (1.0 - F * 0.65) / max(0.05, 1.0 - F * 0.65 * r)); })
STUDIO_FX(Mirror, { float a = (D < 0.02 ? 0.0 : D) * 6.2832; vec2 q = turn(p, -a); return pix(turn(vec2(abs(q.x) * (F > 0.0 ? -1.0 : 1.0), q.y), a)); })
STUDIO_FX(Kaleido, { float n = 3.0 + floor(D * 9.0); float a = atan(p.y, p.x) + T * 0.35; float s = 6.2832 / n; a = abs(mod(a, s) - s * 0.5); float r = length(p) * (1.4 - 0.9 * F); return pix(turn(vec2(r, 0.0), a + T * 0.2)); })
STUDIO_FX(Tiles, { float n = 1.0 + floor(F * 6.0 + 0.5); vec2 q = (p + H) / (2.0 * H) * n; vec2 i = floor(q); vec2 f = fract(q); if (D > 0.5) { f.x = mod(i.x, 2.0) > 0.5 ? 1.0 - f.x : f.x; f.y = mod(i.y, 2.0) > 0.5 ? 1.0 - f.y : f.y; } return pix((f * 2.0 - 1.0) * H); })
STUDIO_FX(Heat, { vec2 o = vec2(cloud(vec2(p.x * 9.0, p.y * 6.0 + T * 2.4), 1.0), cloud(vec2(p.x * 9.0, p.y * 6.0 + T * 2.4), 21.0)) - 0.5; return pix(p + o * F * 0.12 * smoothstep(-H.y, H.y, p.y + 0.4)); })
STUDIO_FX(Endless, { float s = pow(2.6, fract(T * 0.4)); vec2 q = p / s; vec4 c = pix(q); for (int i = 0; i < 4; ++i) { q = q * 2.6; vec2 a = abs(q / H); c = max(a.x, a.y) < 1.0 ? pix(q) : c; } return mix(pix(p), c, F); })
STUDIO_FX(Reeded, { float n = 6.0 + (1.0 - D) * 44.0; float f = fract(p.x * n) - 0.5; vec4 c = pix(p + vec2(f * F * 0.28, 0.0)); return dye(bare(c) * (1.0 - 0.28 * F * abs(f) * 2.0) + vec3(0.1 * F * smoothstep(0.25, 0.0, abs(f + 0.28))), c.a); })
STUDIO_FX(Shatter, {
    float n = 3.0 + 9.0 * (1.0 - D); vec2 q = p * n; vec2 i = floor(q); float best = 9.0; float next = 9.0; vec2 who = vec2(0.0);
    for (int y = -1; y < 2; ++y) for (int x = -1; x < 2; ++x) { vec2 c = i + vec2(float(x), float(y)); float d = length(c + vec2(rnd(c, 1.0), rnd(c, 2.0)) - q); if (d < best) { next = best; best = d; who = c; } else if (d < next) { next = d; } }
    vec2 o = (vec2(rnd(who, 3.0), rnd(who, 4.0)) - 0.5) * F * 0.32; vec4 c = pix(turn(p, (rnd(who, 5.0) - 0.5) * F * 0.4) + o); float line = 1.0 - smoothstep(0.0, 0.05, next - best); return lit(c, vec3(line * 0.55 * min(1.0, F * 3.0) + (rnd(who, 6.0) - 0.4) * 0.16 * F));
})

// ---------- luz ----------
STUDIO_FX(Bright, { vec4 c = pix(p); vec3 k = bare(c); return dye(k * smoothstep(0.45, 0.85, lum(k)), c.a); })
STUDIO_FX(Glow, { vec4 c = pix(p); return lit(c, bare(soft(p)) * F * 1.5); })
STUDIO_FX(Flash, { return lit(pix(p), vec3(F * 1.1 * beat(T * 1.5))); })
STUDIO_FX(Strobe, { float on = step(0.5, fract(T * 5.0)); vec4 c = pix(p); return D < 0.5 ? dye(bare(c) * (1.0 - F * on), c.a) : lit(c, vec3(F * on)); })
STUDIO_FX(Leak, {
    float a = cloud(vec2(p.x * 0.9 + T * 0.35, p.y * 0.7 - T * 0.12), 3.0); float b = cloud(vec2(p.x * 1.1 - T * 0.25, p.y * 0.8 + T * 0.2), 13.0); float e = smoothstep(0.15, 1.1, length(p / H));
    return lit(pix(p), (vec3(1.0, 0.38, 0.1) * smoothstep(0.42, 0.8, a) + vec3(1.0, 0.12, 0.42) * smoothstep(0.48, 0.85, b)) * (0.35 + 0.9 * e) * F * 1.5);
})
STUDIO_FX(Rays, { vec2 s = vec2((D - 0.5) * 2.0 * H.x, -H.y); vec3 l = vec3(0.0); float g = 1.0; for (int i = 0; i < 32; ++i) { vec3 k = bare(soft(p + (s - p) * float(i) / 34.0)); l += k * smoothstep(0.4, 0.9, lum(k)) * g; g *= 0.955; } return lit(pix(p), l * F * 0.13); })
STUDIO_FX(Flare, {
    vec2 s = vec2((D - 0.5) * 1.7 * H.x + 0.05 * sin(T * 0.8), -0.62 * H.y); vec2 q = p - s; float r = length(q); float a = atan(q.y, q.x); vec3 l = vec3(1.0, 0.86, 0.62) * (0.05 / (r + 0.04)) + vec3(1.0, 0.7, 0.4) * exp(-7.0 * r) * (0.6 + 0.4 * noise(vec2(a * 9.0, T * 0.6), 4.0));
    l += vec3(0.35, 0.6, 1.0) * exp(-90.0 * abs(q.y)) * exp(-2.2 * abs(q.x)) * 0.8;
    for (int i = 1; i < 6; ++i) { float k = float(i) * 0.42; float z = 0.03 + 0.03 * float(i) * rnd(vec2(float(i), 0.0), 2.0) * 1.6; float d = length(p - s * (1.0 - k)); l += hue(0.08 + 0.17 * float(i)) * (1.0 - smoothstep(z * 0.82, z, d)) * 0.13; }
    return lit(pix(p), l * F * 1.3);
})
STUDIO_FX(Neon, { float e = smoothstep(0.12, 0.9, edge(p, 0.004)); vec4 c = pix(p); vec3 k = bare(c); vec3 n = D < 0.02 ? hue(p.x * 0.5 + p.y * 0.3 + T * 0.2) : paint(D); return dye(mix(k, k * 0.1 + n * e * 1.5 + n * bare(soft(p)) * 0.28, F), c.a); })
STUDIO_FX(Spot, { vec2 s = vec2(sin(T * 0.9) * 0.5 * H.x, cos(T * 0.7) * 0.4 * H.y); float R = 0.15 + 0.7 * D; vec4 c = pix(p); return dye(bare(c) * mix(1.0, 0.06 + 1.1 * (1.0 - smoothstep(R * 0.55, R, length(p - s))), F), c.a); })
STUDIO_FX(Twinkle, {
    vec4 c = pix(p); vec3 l = vec3(0.0); float n = 5.0;
    for (int y = -1; y < 2; ++y) for (int x = -1; x < 2; ++x) { vec2 i = floor(p * n) + vec2(float(x), float(y)); vec2 at = (i + vec2(rnd(i, 1.0), rnd(i, 2.0))) / n; float b = smoothstep(0.35, 0.75, lum(bare(pix(at)))); vec2 q = abs(p - at); float w = max(0.0, sin(T * 3.0 + rnd(i, 3.0) * 6.2832)); w = w * w * (0.4 + 0.6 * rnd(i, 4.0)); l += vec3(1.0, 0.96, 0.86) * b * w * (exp(-190.0 * q.x - 26.0 * q.y) + exp(-26.0 * q.x - 190.0 * q.y) + exp(-70.0 * length(q))); }
    return lit(c, l * F * 1.6);
})

// ---------- retro ----------
STUDIO_FX(Vhs, {
    float line = floor(p.y * 240.0); float k = floor(T * 24.0); float d = (rnd(vec2(line, k), 1.0) - 0.5) * 0.008 * F + 0.012 * F * sin(p.y * 9.0 + T * 2.0) * noise(vec2(T * 2.0, 0.5), 2.0); float low = smoothstep(H.y - 0.09, H.y, p.y); d += low * (rnd(vec2(line, k), 3.0) - 0.3) * 0.3 * F;
    vec2 q = p + vec2(d, 0.0); vec4 c = pix(q); vec3 v = bare(c); vec3 a = bare(pix(q + vec2(0.014 * F, 0.0))); vec3 b = bare(pix(q - vec2(0.018 * F, 0.0))); float y = lum(v); vec3 s = vec3(a.r - lum(a), v.g - y, b.b - lum(b)); v = vec3(y) + s * (1.0 + 0.3 * F);
    v = mix(v, v * vec3(1.05, 0.98, 1.08) + 0.03, F) * (1.0 - 0.14 * F * (0.5 + 0.5 * sin(p.y * 1500.0))); float bar = smoothstep(0.93, 1.0, sin(p.y * 2.2 - T * 1.1)); v += vec3((rnd(p * vec2(220.0, 240.0), k) - 0.5) * (0.16 + 0.35 * bar + 0.6 * low) * F); return dye(v, c.a);
})
STUDIO_FX(Tube, {
    vec2 u = p / H; vec2 q = p * (1.0 + 0.09 * F * dot(u, u)); vec2 w = q / H; vec4 c = split(q, vec2(0.004 * F, 0.0)); vec3 v = bare(c); float n = 110.0; float s = 0.5 + 0.5 * cos(q.y * n * 6.2832); float g = fract(q.x * n); vec3 m = vec3(1.0 - step(0.34, g), step(0.34, g) * (1.0 - step(0.67, g)), step(0.67, g));
    v = v * mix(1.0, 0.55 + 0.6 * s, F) * mix(vec3(1.0), 0.72 + 0.85 * m, F * 0.75); v = v * (1.0 + 0.05 * F * sin(T * 40.0)) * mix(1.0, 1.12 - 0.5 * dot(w, w) * 0.5, F); float in1 = (1.0 - smoothstep(0.985, 1.0, abs(w.x))) * (1.0 - smoothstep(0.985, 1.0, abs(w.y))); return dye(v * in1, c.a);
})
STUDIO_FX(OldFilm, {
    float k = floor(T * 14.0); vec2 j = (vec2(rnd(vec2(k, 0.0), 1.0), rnd(vec2(k, 0.0), 2.0)) - 0.5) * 0.012 * F; vec4 c = pix(p + j); vec3 v = bare(c); float y = lum(v); v = mix(v, vec3(y * 1.06 + 0.05, y * 0.94 + 0.03, y * 0.72), F); v = v * (1.0 - 0.22 * F * rnd(vec2(k, 0.0), 3.0));
    float s = 0.0; for (int i = 0; i < 4; ++i) { float x = (rnd(vec2(float(i), floor(k / 3.0)), 4.0) - 0.5) * 2.0 * H.x + 0.004 * sin(p.y * 20.0); s += step(0.45, rnd(vec2(float(i), floor(k / 3.0)), 5.0)) * (1.0 - smoothstep(0.0008, 0.0028, abs(p.x - x))); }
    vec2 g = p * 6.0 + vec2(k * 3.7, k * 1.9); vec2 i = floor(g); float dot1 = step(0.965, rnd(i, 6.0)) * (1.0 - smoothstep(0.03, 0.09, length(fract(g) - 0.5 + (noise(g * 9.0, 7.0) - 0.5) * 0.12))); vec2 u = p / H; return dye(v * (1.0 - 0.45 * F * smoothstep(0.35, 1.5, dot(u, u))) + vec3(s * 0.35 * F) - vec3(dot1 * 0.8 * F) + vec3((rnd(p * 300.0, k) - 0.5) * 0.2 * F), c.a);
})
STUDIO_FX(Pixels, { float n = mix(160.0, 9.0, sqrt(F)); return pix((floor(p * n) + 0.5) / n); })
STUDIO_FX(Console, {
    float n = mix(180.0, 40.0, F); vec2 i = floor(p * n); vec4 c = pix((i + 0.5) / n); vec3 v = bare(c); float d = (mod(i.x, 2.0) * 2.0 + mod(i.y, 2.0) * 3.0 - 4.0 * mod(i.x, 2.0) * mod(i.y, 2.0)) / 4.0 - 0.375; if (D < 0.5) { v = floor(v * 4.0 + 0.5 + d * 0.8) / 4.0; } else { float y = floor(lum(v) * 3.0 + 0.5 + d * 0.8) / 3.0; v = mix(vec3(0.06, 0.22, 0.06), vec3(0.62, 0.74, 0.06), y); } return dye(v, c.a);
})
STUDIO_FX(Halftone, { float n = 110.0 - 85.0 * D; vec2 q = turn(p, 0.52) * n; vec2 i = floor(q) + 0.5; vec4 c = pix(turn(i / n, -0.52)); vec4 e = pix(p); float r = sqrt(1.0 - lum(bare(c))) * 0.76; float k = 1.0 - smoothstep(r - 0.12, r + 0.12, length(q - i)); vec3 v = bare(e); return dye(mix(v, mix(vec3(0.97, 0.95, 0.9), vec3(0.07, 0.07, 0.1), k), F), e.a); })
STUDIO_FX(Copy, { vec4 c = pix(p); float y = lum(bare(c)) + (noise(p * 220.0, 1.0) - 0.5) * 0.3 + (cloud(p * 5.0, 5.0) - 0.5) * 0.18; float k = smoothstep(0.42 + 0.3 * (D - 0.5), 0.52 + 0.3 * (D - 0.5), y); return dye(mix(bare(c), vec3(0.05) + vec3(0.9, 0.89, 0.86) * k, F), c.a); })

// ---------- estilo ----------
STUDIO_FX(Comic, { vec4 c = pix(p); vec3 v = bare(soft(p)); float y = lum(v); float q = floor(y * 5.0 + 0.5) / 5.0; v = clamp(v * (q + 0.08) / max(y, 0.05), 0.0, 1.0); float m = lum(v); v = vec3(m) + (v - m) * 1.5; float e = smoothstep(0.28, 0.6, edge(p, 0.0032)); return dye(mix(bare(c), v * (1.0 - e), F), c.a); })
STUDIO_FX(Poster, { vec4 c = pix(p); vec3 v = bare(c); float n = 2.0 + floor((1.0 - D) * 6.0); return dye(mix(v, floor(v * n + 0.5) / n, F), c.a); })
STUDIO_FX(Sketch, { vec4 c = pix(p); vec3 v = bare(c); float e = clamp(edge(p, 0.0028) * 1.7, 0.0, 1.0); float y = lum(v); float a = step(0.5, fract((p.x + p.y) * 95.0)) * (1.0 - smoothstep(0.18, 0.45, y)) * 0.35 + step(0.5, fract((p.x - p.y) * 95.0)) * (1.0 - smoothstep(0.05, 0.26, y)) * 0.35; vec3 k = vec3(clamp(1.0 - e - a, 0.0, 1.0)) * vec3(0.98, 0.97, 0.93); return dye(mix(v, D > 0.5 ? k * (0.35 + 0.8 * v) : k, F), c.a); })
STUDIO_FX(Emboss, { float w = 0.002 + 0.005 * D; vec4 c = pix(p); float d = lum(bare(pix(p + vec2(w, w)))) - lum(bare(pix(p - vec2(w, w)))); return dye(mix(bare(c), vec3(0.5 + d * 1.6), F), c.a); })
STUDIO_FX(Thermal, { vec4 c = pix(p); float y = lum(bare(soft(p))) * 0.7 + lum(bare(c)) * 0.3; vec3 v = y < 0.25 ? mix(vec3(0.02, 0.0, 0.2), vec3(0.35, 0.0, 0.6), y * 4.0) : y < 0.5 ? mix(vec3(0.35, 0.0, 0.6), vec3(0.95, 0.15, 0.25), y * 4.0 - 1.0) : y < 0.75 ? mix(vec3(0.95, 0.15, 0.25), vec3(1.0, 0.75, 0.1), y * 4.0 - 2.0) : mix(vec3(1.0, 0.75, 0.1), vec3(1.0, 1.0, 0.9), y * 4.0 - 3.0); return dye(mix(bare(c), v, F), c.a); })
STUDIO_FX(Negative, { vec4 c = pix(p); vec3 v = bare(c); return dye(mix(v, vec3(1.0) - v, F), c.a); })
STUDIO_FX(Duotone, { vec4 c = pix(p); vec3 v = bare(c); vec3 a = hue(D) * 0.32; vec3 b = mix(hue(D + 0.42), vec3(1.0), 0.35); float y = lum(v); return dye(mix(v, mix(a, b, smoothstep(0.04, 0.95, y)), F), c.a); })
STUDIO_FX(Night, { vec4 c = pix(p); vec3 v = bare(c); float y = pow(lum(v), 0.7) * 1.25 + (rnd(p * 260.0, floor(T * 20.0)) - 0.5) * 0.22; vec2 u = p / H; y = y * (1.0 - 0.55 * smoothstep(0.5, 1.5, dot(u, u))) * (0.92 + 0.08 * sin(p.y * 700.0)); return dye(mix(v, vec3(0.12, 1.0, 0.25) * y, F), c.a); })
STUDIO_FX(Hues, { vec4 c = pix(p); vec3 v = bare(c); float a = D * 6.2832 + T * 1.5; float y = lum(v); vec3 d = v - y; float s = sin(a); float k = cos(a); vec3 n = vec3(0.57735); vec3 x = vec3(n.g * d.b - n.b * d.g, n.b * d.r - n.r * d.b, n.r * d.g - n.g * d.r); vec3 w = d * k + x * s + n * dot(n, d) * (1.0 - k); return dye(mix(v, vec3(y) + w * 1.15, F), c.a); })
STUDIO_FX(OneColour, { vec4 c = pix(p); vec3 v = bare(c); float y = lum(v); vec3 a = v - y; vec3 b = hue(D) - lum(hue(D)); float k = smoothstep(0.7, 0.9, dot(a, b) / max(0.0001, length(a) * length(b))) * smoothstep(0.05, 0.15, length(a)); return dye(mix(v, mix(vec3(y), v, k), F), c.a); })
STUDIO_FX(Outline, { float w = 0.004 + F * 0.05; float a = 0.0; for (int i = 0; i < 28; ++i) { float k = float(i) * 0.2244; vec2 d = vec2(cos(k), sin(k)) * w; a = max(a, max(pix(p + d).a, pix(p + d * 0.55).a)); } return over(pix(p), dye(paint(D), a)); })
STUDIO_FX(Shadow, { float a = 0.785; vec2 d = vec2(cos(a), sin(a)) * (0.015 + 0.14 * D); return over(pix(p), vec4(0.0, 0.0, 0.0, clamp(soft(p - d).a * F, 0.0, 1.0))); })
STUDIO_FX(Aura, { float a = clamp(soft(p).a * 2.4, 0.0, 1.0) * F; return over(pix(p), dye(D < 0.02 ? hue(T * 0.25) : paint(D), a)); })
STUDIO_FX(Key, { vec4 c = pix(p); vec3 v = bare(c); vec3 k = hue(D); vec3 a = v - lum(v); vec3 b = k - lum(k); float n = length(b); float along = dot(a, b) / n; float off = length(a - b / n * along); float g = along - off * 1.1; float keep = 1.0 - smoothstep(0.34 - 0.32 * F, 0.44 - 0.32 * F, g); vec3 clean = v - b / n * max(0.0, along - off) * 0.9; return dye(clean, c.a * keep); })

// ---------- ambiente ----------
STUDIO_FX(Rain, { float l = 0.0; for (int i = 0; i < 4; ++i) { float z = 1.0 + float(i) * 0.8; vec2 q = vec2(p.x + p.y * 0.12, p.y) * z * vec2(16.0, 1.6); float col = floor(q.x); q.y -= T * (4.4 + 1.4 * rnd(vec2(col, float(i)), 1.0)) + rnd(vec2(col, float(i)), 2.0) * 9.0; float f = fract(q.y); float x = abs(fract(q.x) - 0.5); l += step(1.0 - 0.75 * F, rnd(vec2(col, floor(q.y)), 3.0 + float(i))) * smoothstep(0.55, 0.98, f) * step(f, 0.985) * (1.0 - smoothstep(0.02, 0.1, x)) / z; } vec4 c = pix(p); return lit(dye(bare(c) * (1.0 - 0.18 * F), c.a), vec3(0.75, 0.85, 1.0) * l * 0.55); })
STUDIO_FX(Snow, { float l = 0.0; for (int i = 0; i < 6; ++i) { float z = 2.6 + float(i) * 1.7; vec2 q = p * z + vec2(sin(T * 0.6 + float(i)) * 0.4, 0.0 - T * (0.9 + 0.1 * float(i))); vec2 g = floor(q); vec2 o = vec2(rnd(g, 1.0 + float(i)), rnd(g, 11.0 + float(i))) * 0.6 + 0.2; o.x += 0.12 * sin(T * 1.7 + 6.0 * rnd(g, 21.0)); float r = 0.05 + 0.07 * rnd(g, 31.0); l += step(1.0 - F, rnd(g, 41.0 + float(i))) * (1.0 - smoothstep(r * 0.35, r, length(fract(q) - o))) * (1.0 - 0.09 * float(i)); } return lit(pix(p), vec3(0.95, 0.98, 1.0) * l * 0.95); })
STUDIO_FX(Embers, { vec3 l = vec3(0.0); for (int i = 0; i < 5; ++i) { float z = 3.0 + float(i) * 1.8; vec2 q = p * z + vec2(sin(p.y * 3.0 + T + float(i) * 2.0) * 0.35, T * (1.1 + 0.25 * float(i))); vec2 g = floor(q); vec2 o = vec2(rnd(g, 1.0 + float(i)), rnd(g, 11.0 + float(i))) * 0.7 + 0.15; float d = length(fract(q) - o); float w = 0.55 + 0.45 * sin(T * 9.0 + 40.0 * rnd(g, 3.0)); l += step(1.0 - 0.6 * F, rnd(g, 41.0 + float(i))) * w * (vec3(1.0, 0.75, 0.35) * (1.0 - smoothstep(0.015, 0.045, d)) + vec3(1.0, 0.28, 0.04) * exp(-16.0 * d) * 0.55); } return lit(pix(p), l * 1.2); })
STUDIO_FX(Fire, { float h = 0.25 + 0.75 * D; float y = (H.y - p.y) / h; float n = cloud(vec2(p.x * 4.5, p.y * 3.0 + T * 2.6), 1.0) * 0.75 + noise(vec2(p.x * 13.0, p.y * 8.0 + T * 4.5), 9.0) * 0.25; float k = clamp(n * 1.75 - y * 1.25, 0.0, 1.0); return lit(pix(p), (vec3(1.0, 0.24, 0.03) * smoothstep(0.02, 0.45, k) + vec3(0.6, 0.55, 0.08) * smoothstep(0.3, 0.8, k) + vec3(0.2, 0.3, 0.5) * smoothstep(0.75, 1.0, k)) * F * 1.15); })
STUDIO_FX(Fog, { float n = cloud(vec2(p.x * 1.6 + T * 0.18, p.y * 2.4), 1.0) * 0.6 + cloud(vec2(p.x * 2.7 - T * 0.12, p.y * 3.4 + 4.0), 21.0) * 0.4; vec4 c = pix(p); return dye(mix(bare(c), vec3(0.86, 0.89, 0.93), clamp(smoothstep(0.25, 0.75, n) * F * (0.65 + 0.5 * p.y / H.y), 0.0, 1.0)), c.a); })
STUDIO_FX(Stars, { vec3 l = vec3(0.0); for (int i = 0; i < 4; ++i) { float z = fract(float(i) * 0.25 + T * 0.12); vec2 q = p * mix(9.0, 1.2, z); vec2 g = floor(q + float(i) * 13.0); vec2 o = fract(q) - vec2(rnd(g, 1.0), rnd(g, 2.0)) * 0.6 - 0.2; float d = length(o); float k = step(1.0 - 0.85 * F, rnd(g, 3.0)); l += mix(vec3(0.7, 0.82, 1.0), vec3(1.0, 0.9, 0.7), rnd(g, 4.0)) * k * sin(z * 3.1416) * (0.012 / (d * d * 6.0 + 0.012) + exp(-60.0 * abs(o.x) - 9.0 * abs(o.y)) * 0.4 + exp(-60.0 * abs(o.y) - 9.0 * abs(o.x)) * 0.4); } return lit(pix(p), l); })
STUDIO_FX(Orbs, { vec3 l = vec3(0.0); for (int i = 0; i < 4; ++i) { float z = 1.5 + float(i) * 0.9; vec2 q = p * z + vec2(T * 0.1 * (float(i) - 1.5), T * 0.12); vec2 g = floor(q); vec2 o = vec2(rnd(g, 1.0 + float(i)), rnd(g, 11.0 + float(i))) * 0.4 + 0.3; float r = (0.08 + 0.18 * rnd(g, 21.0)) * (0.5 + D); float d = length(fract(q) - o); float w = 0.5 + 0.5 * sin(T * 0.9 + 6.2832 * rnd(g, 31.0)); l += step(1.0 - 0.7 * F, rnd(g, 41.0 + float(i))) * w * mix(vec3(1.0, 0.8, 0.5), hue(rnd(g, 51.0)), 0.45) * (1.0 - smoothstep(r * 0.86, r, d)) * (0.45 + 0.55 * smoothstep(r * 0.3, r, d)); } return lit(pix(p), l * 0.6); })
STUDIO_FX(Confetti, { vec4 c = pix(p); for (int i = 0; i < 5; ++i) { float z = 4.0 + float(i) * 1.5; vec2 q = p * z + vec2(sin(T * 0.8 + float(i) * 2.1) * 0.3, 0.0 - T * (1.6 + 0.3 * float(i))); vec2 g = floor(q); vec2 o = vec2(rnd(g, 1.0 + float(i)), rnd(g, 11.0 + float(i))) * 0.4 + 0.3; float a = T * (2.0 + 4.0 * rnd(g, 21.0)) + 6.2832 * rnd(g, 22.0); vec2 f = turn(fract(q) - o, a * 0.4); float s = cos(a); float w = step(abs(f.x), 0.11) * step(abs(f.y), 0.07 * abs(s) + 0.008); w *= step(1.0 - 0.7 * F, rnd(g, 41.0 + float(i))); vec3 v = hue(rnd(g, 51.0)) * (0.7 + 0.3 * s); c = mix(c, dye(v, c.a), w); } return c; })
STUDIO_FX(Hearts, { vec4 c = pix(p); for (int i = 0; i < 4; ++i) { float z = 2.6 + float(i) * 1.1; vec2 q = p * z + vec2(sin(T * 0.9 + p.y * 2.0 + float(i) * 2.1) * 0.14, T * (0.7 + 0.2 * float(i))); vec2 g = floor(q); vec2 o = vec2(rnd(g, 1.0 + float(i)), rnd(g, 11.0 + float(i))) * 0.4 + 0.3; float r = 0.09 + 0.1 * rnd(g, 21.0); vec2 f = (fract(q) - o) / r; f.y = 0.0 - f.y; f.y -= 0.72 * sqrt(abs(f.x)) - 0.25; float w = (1.0 - smoothstep(0.85, 1.0, length(f))) * step(1.0 - 0.6 * F, rnd(g, 41.0 + float(i))); c = mix(c, dye(mix(vec3(1.0, 0.16, 0.34), vec3(1.0, 0.5, 0.66), rnd(g, 31.0)), c.a), w * 0.92); } return c; })

// ---------- aparecer aos poucos ----------
// [d]: a que altura (0 a 1) cada ponto se destapa; F: até onde já se foi; T: que forma; D: 0 o que entra, 1 o que sai (somados dão sempre a imagem inteira)
STUDIO_FX(Reveal, {
    vec2 u = p / H; float d = 0.0; float s = 0.05; float x = u.x * 0.5 + 0.5; float y = u.y * 0.5 + 0.5;
    if (T < 0.5) d = x; else if (T < 1.5) d = 1.0 - x; else if (T < 2.5) d = 1.0 - y; else if (T < 3.5) d = y; else if (T < 4.5) d = (x + y) * 0.5;
    else if (T < 5.5) d = length(p) / length(H); else if (T < 6.5) d = (abs(p.x) + abs(p.y)) / (H.x + H.y);
    else if (T < 7.5) { d = fract(atan(p.x, 0.0 - p.y) / 6.2832); s = 0.02; }
    else if (T < 8.5) d = abs(u.x); else if (T < 9.5) d = fract(y * 7.0); else if (T < 10.5) { vec2 g = floor(p * 9.0 + 0.5); d = rnd(g, 3.0); s = 0.25; }
    else if (T < 11.5) { d = clamp((cloud(p * 3.2 + 5.0, 1.0) - 0.22) / 0.56, 0.0, 1.0); s = 0.1; }
    else if (T < 12.5) d = mod(floor(y * 8.0), 2.0) < 1.0 ? x : 1.0 - x;
    else if (T < 13.5) { float a = fract(atan(p.x, 0.0 - p.y) / 1.25664); float k = abs(a - 0.5) * 2.0; d = length(p) / length(H) * mix(1.0, 0.42, k); }
    else if (T < 14.5) { vec2 g = fract(p * 7.0) - 0.5; d = length(g) * 0.92 + x * 0.35; }
    else if (T < 15.5) d = x * 0.8 + 0.1 + 0.1 * sin(u.y * 9.0);
    else { d = clamp((cloud(p * 3.6 + 9.0, 5.0) - 0.22) / 0.56, 0.0, 1.0); s = 0.12; }
    float m = clamp((F * (1.0 + s) - d) / s, 0.0, 1.0); vec4 c = pix(p); float w = D < 0.5 ? m : 1.0 - m;
    if (T > 15.5) { float e = 4.0 * m * (1.0 - m); c = lit(c, vec3(1.0, 0.42, 0.08) * e * 1.3); }
    return c * w;
})

// ---------- recortar ----------
// Ka: a beira de cima à esquerda e a de baixo à direita; Kb.x: quantos pontos da imagem vale 1
STUDIO_FX(Crop, { vec2 a = vec2(Ka.r, Ka.g); vec2 b = vec2(Ka.b, Ka.a); vec2 k = clamp(min(p - a, b - p) * Kb.r + 0.5, vec2(0.0), vec2(1.0)); return pix(p) * (k.x * k.y); })
// T: que forma; D: 1 = por fora dela; Ka: o meio e metade dos lados; Kb: para onde está virada, quanto se esbate a beira e quantos pontos vale 1
STUDIO_FX(Mask, {
    vec2 q = p - vec2(Ka.r, Ka.g); q = vec2(q.x * Kb.r + q.y * Kb.g, q.y * Kb.r - q.x * Kb.g); vec2 h = vec2(Ka.b, Ka.a); float s = min(h.x, h.y); vec2 u = q / h; float d = 0.0;
    if (T < 1.5) d = max(abs(q.x) - h.x, abs(q.y) - h.y);
    else if (T < 2.5) { float r = s * 0.35; vec2 k = abs(q) - h + r; d = length(max(k, vec2(0.0))) + min(max(k.x, k.y), 0.0) - r; }
    else if (T < 3.5) d = (length(u) - 1.0) * s;
    else if (T < 4.5) d = q.y; else if (T < 5.5) d = abs(q.y) - h.y;
    else if (T < 6.5) { vec2 v = vec2(abs(u.x) * 0.6036, (1.0 - u.y) * 0.5518); vec2 w = v - vec2(0.25, 0.75); if (v.x + v.y > 1.0) d = length(w) - 0.35355; else { vec2 c = v - vec2(0.0, 1.0); vec2 e = v - max(v.x + v.y, 0.0) * 0.5; d = sqrt(min(dot(c, c), dot(e, e))) * sign(v.x - v.y); } d = d * s * 1.7; }
    else if (T < 7.5) { float k = abs(fract(atan(u.x, 0.0 - u.y) / 1.256637 + 0.5) - 0.5) * 1.256637; float l = length(u); d = ((l * cos(k) - 1.0) * 0.384 + l * sin(k) * 0.9234) * s; }
    else if (T < 8.5) d = max(u.y - 1.0, abs(u.x) * 0.8944 - (u.y + 1.0) * 0.4472) * s;
    else if (T < 9.5) d = max(abs(u.y) - 1.0, abs(u.x) * 0.866 + abs(u.y) * 0.5 - 0.866) * s;
    else d = (abs(u.x) + abs(u.y) - 1.0) * 0.7071 * s;
    float m = clamp(0.5 - d / (Kb.b + 1.0 / Kb.a), 0.0, 1.0); if (Kb.b > 0.0) m = m * m * (3.0 - 2.0 * m); if (D > 0.5) m = 1.0 - m;
    return pix(p) * m;
})

// ---------- a lista ----------
enum Group : int { Motion, Glitches, Blurs, Bends, Lights, Retro, Style, Air, kGroups, Hidden };  // [Hidden]: só as passagens e as animações os usam
constexpr const char* kGroupNames[kGroups] = {"Movimento", "Glitch", "Desfoque", "Distorção", "Luz", "Retro", "Estilo", "Ambiente"};
struct Entry {
    const char* name; int group; const Recipe* is;
    const char* what;         // o nome do segundo cursor; nullptr = não tem
    bool moves;               // muda com o tempo
    int force, size;          // como entra
    float softF = 0.f, soft0 = 0.f;    // quanto se esbate a imagem que ele lê, em partes do lado menor: por força, e sempre; 0 = não lê nenhuma
    const Recipe* pre = nullptr;       // o que se faz à imagem antes de a esbater
    bool free = false;        // sai para fora da imagem do pedaço
    bool wide = false;        // conta-se pelo quadro do filme, e não pelo do pedaço
};
/** Gravam-se pelo número: um novo entra no fim, e o painel é que os arruma por grupos. */
constexpr Entry kEntries[] = {
    {"Tremer", Motion, &kShake, nullptr, true, 45, 50},
    {"Terramoto", Motion, &kQuake, nullptr, true, 55, 50},
    {"Câmara na mão", Motion, &kHand, nullptr, true, 50, 50},
    {"Pulsar", Motion, &kPulse, nullptr, true, 45, 50},
    {"Coração a bater", Motion, &kHeart, nullptr, true, 50, 50},
    {"Baloiçar", Motion, &kSwing, nullptr, true, 40, 50},
    {"Saltitar", Motion, &kHop, nullptr, true, 45, 50},
    {"Arranque", Motion, &kRush, nullptr, true, 60, 50},
    {"Rodopio", Motion, &kWhirl, nullptr, true, 35, 50},
    {"Deslizar", Motion, &kSlide, "Direção", true, 35, 0},
    {"Impacto", Motion, &kImpact, nullptr, true, 60, 50},
    {"Cores separadas", Glitches, &kSplit, "Direção", false, 35, 0},
    {"Cores aos saltos", Glitches, &kSplitBeat, nullptr, true, 50, 50},
    {"Glitch", Glitches, &kGlitch, nullptr, true, 60, 50},
    {"Fatias", Glitches, &kSlices, "Quantidade", true, 50, 35},
    {"Blocos", Glitches, &kBlocks, "Tamanho", true, 50, 50},
    {"Sinal fraco", Glitches, &kBadSignal, nullptr, true, 60, 50},
    {"Imagem a saltar", Glitches, &kRoll, nullptr, true, 100, 50},
    {"Arrastar píxeis", Glitches, &kDrag, "Posição", true, 60, 55},
    {"Derreter", Glitches, &kMelt, nullptr, true, 45, 50},
    {"Desfocar", Blurs, &kBlur, nullptr, false, 40, 50, 0.07f, 0.0005f},
    {"Movimento", Blurs, &kSmear, "Direção", false, 40, 0},
    {"Zoom", Blurs, &kZoomBlur, nullptr, false, 45, 50},
    {"Girar", Blurs, &kSpinBlur, nullptr, false, 35, 50},
    {"Miniatura", Blurs, &kTilt, "Posição", false, 55, 50, 0.03f, 0.002f},
    {"Foco ao meio", Blurs, &kCentre, "Tamanho", false, 50, 40, 0.05f, 0.002f},
    {"Sonho", Blurs, &kDream, nullptr, false, 70, 50, 0.f, 0.03f},
    {"Vidro fosco", Blurs, &kFrost, "Tamanho", false, 35, 40},
    {"Ondas", Bends, &kWaves, "Tamanho", true, 35, 50},
    {"Gota de água", Bends, &kRipple, "Tamanho", true, 60, 50},
    {"Remoinho", Bends, &kTwirl, "Tamanho", false, 45, 60},
    {"Lupa", Bends, &kBulge, "Tamanho", false, 70, 50},
    {"Encolher", Bends, &kPinch, "Tamanho", false, 50, 60},
    {"Olho de peixe", Bends, &kFisheye, nullptr, false, 60, 50},
    {"Espelho", Bends, &kMirror, "Direção", false, 100, 0},
    {"Caleidoscópio", Bends, &kKaleido, "Quantidade", true, 60, 35},
    {"Repetir", Bends, &kTiles, "Virar", false, 20, 0},
    {"Calor", Bends, &kHeat, nullptr, true, 40, 50},
    {"Sem fim", Bends, &kEndless, nullptr, true, 100, 50},
    {"Vidro às riscas", Bends, &kReeded, "Tamanho", false, 60, 50},
    {"Vidro partido", Bends, &kShatter, "Tamanho", false, 45, 50},
    {"Brilho suave", Lights, &kGlow, nullptr, false, 60, 50, 0.f, 0.035f, &kBright},
    {"Clarão", Lights, &kFlash, nullptr, true, 65, 50},
    {"Piscar", Lights, &kStrobe, "Branco", true, 70, 0},
    {"Fuga de luz", Lights, &kLeak, nullptr, true, 65, 50},
    {"Raios de sol", Lights, &kRays, "Posição", false, 60, 65, 0.f, 0.008f},
    {"Reflexo da lente", Lights, &kFlare, "Posição", true, 60, 20},
    {"Néon", Lights, &kNeon, "Cor", true, 85, 0, 0.f, 0.02f},
    {"Holofote", Lights, &kSpot, "Tamanho", true, 80, 45},
    {"Cintilar", Lights, &kTwinkle, nullptr, true, 70, 50},
    {"Cassete", Retro, &kVhs, nullptr, true, 70, 50},
    {"Televisão antiga", Retro, &kTube, nullptr, true, 75, 50},
    {"Filme antigo", Retro, &kOldFilm, nullptr, true, 75, 50},
    {"Píxeis", Retro, &kPixels, nullptr, false, 45, 50},
    {"Consola", Retro, &kConsole, "Verde", false, 60, 0},
    {"Pontos de jornal", Retro, &kHalftone, "Tamanho", false, 100, 35},
    {"Fotocópia", Retro, &kCopy, "Escuro", false, 100, 50},
    {"Banda desenhada", Style, &kComic, nullptr, false, 85, 50, 0.f, 0.0025f},
    {"Poucas cores", Style, &kPoster, "Menos cores", false, 100, 60},
    {"Esboço", Style, &kSketch, "Com cor", false, 100, 0},
    {"Relevo", Style, &kEmboss, "Tamanho", false, 80, 30},
    {"Calor do corpo", Style, &kThermal, nullptr, false, 100, 50, 0.f, 0.008f},
    {"Negativo", Style, &kNegative, nullptr, false, 100, 50},
    {"Duas cores", Style, &kDuotone, "Cor", false, 100, 72},
    {"Visão noturna", Style, &kNight, nullptr, true, 90, 50},
    {"Arco-íris", Style, &kHues, "Cor", true, 80, 0},
    {"Uma cor só", Style, &kOneColour, "Cor", false, 100, 0},
    {"Contorno", Style, &kOutline, "Cor", false, 30, 0, 0.f, 0.f, nullptr, true},
    {"Sombra", Style, &kShadow, "Distância", false, 60, 25, 0.f, 0.014f, nullptr, true},
    {"Aura", Style, &kAura, "Cor", true, 80, 0, 0.f, 0.035f, nullptr, true},
    {"Ecrã verde", Style, &kKey, "Cor", false, 55, 33},
    {"Chuva", Air, &kRain, nullptr, true, 65, 50},
    {"Neve", Air, &kSnow, nullptr, true, 55, 50},
    {"Faíscas", Air, &kEmbers, nullptr, true, 65, 50},
    {"Fogo", Air, &kFire, "Altura", true, 85, 40},
    {"Nevoeiro", Air, &kFog, nullptr, true, 60, 50},
    {"Estrelas", Air, &kStars, nullptr, true, 60, 50},
    {"Luzes", Air, &kOrbs, "Tamanho", true, 65, 50},
    {"Confetes", Air, &kConfetti, nullptr, true, 60, 50},
    {"Corações", Air, &kHearts, nullptr, true, 60, 50},
    {"Destapar no filme", Hidden, &kReveal, nullptr, false, 50, 0, 0.f, 0.f, nullptr, true, true},
    {"Destapar", Hidden, &kReveal, nullptr, false, 50, 0, 0.f, 0.f, nullptr, true},
    {"Recorte", Hidden, &kCrop, nullptr, false, 100, 50, 0.f, 0.f, nullptr, true},
    {"Máscara", Hidden, &kMask, nullptr, false, 100, 50, 0.f, 0.f, nullptr, true},
    {"Dobra", Hidden, &kCrop, nullptr, false, 100, 50, 0.f, 0.f, nullptr, true},  // não tem conta por ponto: é uma rede (studio_warp.hpp)
};
constexpr int kKinds = static_cast<int>(sizeof(kEntries) / sizeof(kEntries[0]));
/** O número de um efeito, pelo nome. */
constexpr int named(const char* name) {
    for (int i = 0; i < kKinds; ++i) { const char *a = kEntries[i].name, *b = name; while (*a && *a == *b) { ++a; ++b; } if (*a == *b) return i; }
    return -1;
}
inline std::vector<int> inGroup(int group) { std::vector<int> v; for (int i = 0; i < kKinds; ++i) if (kEntries[i].group == group) v.push_back(i); return v; }

// ---------- o que um pedaço guarda ----------
constexpr size_t kMost = 6;  // quantos leva um pedaço
/** A força e o segundo cursor num instante da fonte (em film::kStep). */
struct Knot { int32_t at = 0, force = 0, size = 0; bool operator==(const Knot& o) const { return at == o.at && force == o.force && size == o.size; } };
struct Effect {
    int32_t kind = 0, force = 50, size = 50, speed = 50;
    std::vector<Knot> knots;  // por ordem; com algum, são eles que mandam
    bool operator==(const Effect& o) const { return kind == o.kind && force == o.force && size == o.size && speed == o.speed && knots == o.knots; }
    bool operator!=(const Effect& o) const { return !(*this == o); }
};
using List = std::vector<Effect>;
inline Effect fresh(int kind) { Effect e; e.kind = kind; e.force = kEntries[kind].force; e.size = kEntries[kind].size; return e; }
inline bool moves(const Effect& e) { return kEntries[e.kind].moves || e.knots.size() > 1; }
/** A força (0) ou o segundo cursor (1) em [at], de 0 a 100: entre dois keyframes arranca e chega devagar. */
inline float valueAt(const Effect& e, int which, float at) {
    const auto of = [&](const Knot& k) { return static_cast<float>(which ? k.size : k.force); };
    if (e.knots.empty()) return static_cast<float>(which ? e.size : e.force);
    if (at <= static_cast<float>(e.knots.front().at)) return of(e.knots.front());
    for (size_t i = 1; i < e.knots.size(); ++i) if (at < static_cast<float>(e.knots[i].at)) {
        const float u = (at - static_cast<float>(e.knots[i - 1].at)) / static_cast<float>(e.knots[i].at - e.knots[i - 1].at), k = u * u * (3.f - 2.f * u);
        return of(e.knots[i - 1]) * (1.f - k) + of(e.knots[i]) * k;
    }
    return of(e.knots.back());
}
inline int knotNear(const Effect& e, int32_t at, int32_t near) {
    int best = -1;
    for (size_t i = 0; i < e.knots.size(); ++i) if (const int32_t d = std::abs(e.knots[i].at - at); d <= near) { near = d; best = static_cast<int>(i); }
    return best;
}
/** Marca em [at] o que ele vale aí. */
inline Knot& mark(Effect& e, int32_t at) {
    const Knot k{at, static_cast<int32_t>(std::lround(valueAt(e, 0, static_cast<float>(at)))), static_cast<int32_t>(std::lround(valueAt(e, 1, static_cast<float>(at))))};
    const auto i = std::lower_bound(e.knots.begin(), e.knots.end(), at, [](const Knot& q, int32_t v) { return q.at < v; });
    if (i != e.knots.end() && i->at == at) return *i;
    return *e.knots.insert(i, k);
}
/** Tira o keyframe [i]; o último deixa o efeito como estava nele. */
inline void unmark(Effect& e, size_t i) {
    if (e.knots.size() == 1) { e.force = e.knots[0].force; e.size = e.knots[0].size; }
    e.knots.erase(e.knots.begin() + static_cast<std::ptrdiff_t>(i));
}
inline List tidy(List v) {
    const auto in = [](int32_t k) { return std::max(0, std::min(100, k)); };
    v.erase(std::remove_if(v.begin(), v.end(), [](const Effect& e) { return e.kind < 0 || e.kind >= kKinds || kEntries[e.kind].group >= kGroups; }), v.end());
    if (v.size() > kMost) v.resize(kMost);
    for (Effect& e : v) {
        e.force = in(e.force); e.size = in(e.size); e.speed = in(e.speed);
        std::stable_sort(e.knots.begin(), e.knots.end(), [](const Knot& a, const Knot& b) { return a.at < b.at; });
        e.knots.erase(std::unique(e.knots.begin(), e.knots.end(), [](const Knot& a, const Knot& b) { return a.at == b.at; }), e.knots.end());
        for (Knot& k : e.knots) { k.force = in(k.force); k.size = in(k.size); }
    }
    return v;
}

// ---------- num instante ----------
/** Um efeito pronto a fazer-se: tudo o que muda com o tempo já está aqui. */
struct Live {
    int32_t kind = 0; float force = 0, size = 0, time = 0;
    std::array<float, 8> more{};  // o recorte e a máscara têm mais medidas
    std::vector<float> net;       // e a dobra tem a rede
    bool operator==(const Live& o) const { return kind == o.kind && force == o.force && size == o.size && time == o.time && more == o.more && net == o.net; }
};
/** [seconds]: há quanto tempo se vê o pedaço, desde o princípio da fonte; [at]: os keyframes, onde se vai. */
inline std::vector<Live> liveOf(const List& v, double seconds, float at) {
    std::vector<Live> out;
    for (const Effect& e : v) {
        Live l;
        l.kind = e.kind; l.force = valueAt(e, 0, at) / 100.f; l.size = valueAt(e, 1, at) / 100.f;
        if (l.force <= 0.f) continue;
        if (kEntries[e.kind].moves) l.time = static_cast<float>(std::fmod(std::max(0., seconds) * std::exp2((e.speed - 50) / 25.), 900.));  // com horas de filme, um real já não chegava
        out.push_back(l);
    }
    return out;
}
constexpr int kCropping = named("Recorte"), kMasking = named("Máscara"), kFolding = named("Dobra");
/** Onde se está: [in] como na cor, e se o pedaço enche o quadro dele. */
struct Where { grade::Where in; bool fill = false; float opacity = 1.f; };
/** As contas de um efeito que não dependem do ponto. [x0], [y0]: o canto da imagem w x h no alvo. */
struct Setup { sl::Base base; Rows rows{}; float spread = 0.f; };
inline Setup setup(const Live& l, Where at, int x0, int y0, int w, int h) {
    const Entry& e = kEntries[l.kind];
    if (e.wide) { at.in.piece = at.in.film; at.in.x = at.in.y = 0.f; at.in.iw = at.in.w; at.in.ih = at.in.h; }
    Setup s;
    const float side = std::max(1e-3f, std::min(at.in.iw, at.in.ih)), cx = at.in.x + at.in.iw * 0.5f, cy = at.in.y + at.in.ih * 0.5f, X0 = static_cast<float>(x0), Y0 = static_cast<float>(y0);
    s.base.F = l.force; s.base.D = l.size; s.base.T = l.time;
    s.base.H = {at.in.iw / side * 0.5f, at.in.ih / side * 0.5f};
    s.base.fill = at.fill && !e.free; s.base.opacity = at.opacity;
    const auto to = [&](float x, float y, float* a, float* b) { at.in.piece.apply(cx + x * side, cy + y * side, a, b); *a -= X0; *b -= Y0; };
    const auto from = [&](float x, float y, float* a, float* b) { at.in.piece.invert(x + X0, y + Y0, a, b); *a = (*a - cx) / side; *b = (*b - cy) / side; };
    const auto affine = [](const auto& f, float m[4], float o[2]) { float x[2], y[2]; f(0.f, 0.f, &o[0], &o[1]); f(1.f, 0.f, &x[0], &x[1]); f(0.f, 1.f, &y[0], &y[1]); m[0] = x[0] - o[0]; m[1] = x[1] - o[1]; m[2] = y[0] - o[0]; m[3] = y[1] - o[1]; };
    affine(to, s.base.m, s.base.o); affine(from, s.rows.pm, s.rows.po);
    const float unit = side * at.in.piece.scale;
    const std::array<float, 8>& k = l.more;
    if (l.kind == kCropping) { const sl::vec2 H = s.base.H; s.base.Ka = {(2.f * k[0] - 1.f) * H.x, (2.f * k[1] - 1.f) * H.y, (1.f - 2.f * k[2]) * H.x, (1.f - 2.f * k[3]) * H.y}; s.base.Kb.r = unit; }
    if (l.kind == kMasking) { s.base.Ka = {k[0], k[1], k[2], k[3]}; s.base.Kb = {std::cos(k[4]), std::sin(k[4]), k[5], std::max(1e-3f, unit)}; }
    s.base.inset = std::min(0.4f * std::min(s.base.H.x, s.base.H.y), 1.f / std::max(1e-3f, unit));
    s.rows.w = w; s.rows.h = h; s.rows.unit = unit; s.rows.bound = s.base.fill;
    float ax, ay, bx, by;
    at.in.film.apply(0.f, 0.f, &ax, &ay); at.in.film.apply(at.in.w, at.in.h, &bx, &by);
    s.base.lo = {std::max(0.f, std::min(ax, bx) - X0), std::max(0.f, std::min(ay, by) - Y0)};
    s.base.hi = {std::min(static_cast<float>(w), std::max(ax, bx) - X0), std::min(static_cast<float>(h), std::max(ay, by) - Y0)};
    if (s.base.hi.x - s.base.lo.x < 1.f) { s.base.lo.x = 0.f; s.base.hi.x = static_cast<float>(w); }
    if (s.base.hi.y - s.base.lo.y < 1.f) { s.base.lo.y = 0.f; s.base.hi.y = static_cast<float>(h); }
    if (e.softF > 0.f || e.soft0 > 0.f) s.spread = std::max(0.4f, (e.softF * l.force * std::sqrt(l.force) + e.soft0) * unit);
    return s;
}
/** A rede da dobra [l], no alvo w x h que começa em ([x0], [y0]). */
inline warp::Mesh folded(const Live& l, const Where& at, int x0, int y0) {
    warp::Net n{};
    if (l.net.size() == n.size()) std::copy(l.net.begin(), l.net.end(), n.begin());
    const grade::Where& w = at.in;
    const float edge = 1.5f / std::max(1e-3f, w.piece.scale);
    return warp::mesh(n, [&](float u, float v, float* x, float* y) { w.piece.apply(w.x + u * w.iw, w.y + v * w.ih, x, y); *x -= static_cast<float>(x0); *y -= static_cast<float>(y0); }, edge / std::max(1.f, w.iw), edge / std::max(1.f, w.ih));
}
/** Faz os efeitos, por ordem, à imagem [px], w x h, multiplicada pela transparência e de 0 a [full]. */
inline void apply(const std::vector<Live>& v, const Where& at, std::vector<float>& px, int x0, int y0, int w, int h, float full = 1.f) {
    if (v.empty() || w <= 0 || h <= 0) return;
    if (full != 1.f) for (float& q : px) q /= full;
    std::vector<float> out(px.size());
    for (const Live& l : v) {
        if (l.kind == kFolding) { warp::paint(folded(l, at, x0, y0), px, out, w, h); px.swap(out); continue; }
        const Entry& e = kEntries[l.kind];
        Setup s = setup(l, at, x0, y0, w, h);
        s.base.image = {px.data(), w, h};
        s.rows.out = out.data();
        grade::Small soft;
        if (s.spread > 0.f) {
            if (e.pre) { Rows r = s.rows; r.bound = false; e.pre->run(s.base, r); }
            soft = grade::soften(e.pre ? out : px, w, h, s.spread);
            s.base.blurred = {soft.px.data(), soft.w, soft.h}; s.base.small = static_cast<float>(soft.n);
        }
        e.is->run(s.base, s.rows);
        px.swap(out);
    }
    if (full != 1.f) for (float& q : px) q *= full;
}
/** Uma miniatura opaca com o efeito [kind] como ele entra, no instante [seconds]. */
inline std::vector<uint8_t> tinted(int kind, float seconds, const std::vector<uint8_t>& rgba, int w, int h) {
    std::vector<float> px(rgba.size());
    for (size_t i = 0; i < px.size(); ++i) px[i] = static_cast<float>(rgba[i]) / 255.f;
    Where at;
    at.fill = !kEntries[kind].free;
    at.in.w = at.in.iw = static_cast<float>(w); at.in.h = at.in.ih = static_cast<float>(h);
    if (kEntries[kind].free) {  // estes vêem-se à volta de uma figura
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
            const float r = std::hypot(static_cast<float>(x) + 0.5f - static_cast<float>(w) * 0.5f, static_cast<float>(y) + 0.5f - static_cast<float>(h) * 0.5f) / static_cast<float>(std::min(w, h)), k = std::max(0.f, std::min(1.f, (0.3f - r) * static_cast<float>(std::min(w, h)) + 0.5f));
            for (size_t c = 0; c < 4; ++c) px[(static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4 + c] *= k;
        }
    }
    apply(liveOf({fresh(kind)}, seconds, 0.f), at, px, 0, 0, w, h);
    std::vector<uint8_t> out(px.size());
    for (size_t i = 0; i < px.size(); i += 4) { for (size_t c = 0; c < 3; ++c) out[i + c] = static_cast<uint8_t>(std::min(1.f, px[i + c] + (1.f - px[i + 3]) * 0.86f) * 255.f + 0.5f); out[i + 3] = 255; }
    return out;
}

}  // namespace studio::fx
