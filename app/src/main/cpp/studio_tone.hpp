// O tom de um traço: a mesma cor com sombra, luz ou calor, píxel a píxel. Um traço normal tem uma cor só; um pincel com volume
// leva, além da cobertura, um tom de 0 a 1, e daqui sai a cor. As mesmas contas estão nos shaders (kGlsl).
//  VOLUME  0 = sombra funda, 2/3 = a cor escolhida, 1 = luz. A sombra perde vermelho mais depressa do que azul (é o céu que a
//          ilumina) e a luz puxa para quente (é o sol).
//  FIRE    o tom é a cobertura: quanto gás quente há neste ponto. Cada canal satura à sua velocidade, 1 - exp(-calor), por isso
//          pouco gás dá vermelho, mais dá laranja e muito dá amarelo quase branco. Com azul escolhido, a chama é azul.
//  CEL     o mesmo fogo em três cores chapadas e um halo.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace studio::tone {

enum Dye : int { FLAT = 0, LAMP = 1, VOLUME = 2, FIRE = 3, CEL = 4, STONE = 5 };

/** O tom vem de cada peça ou toque (e não da densidade): guarda-se ao lado da cobertura. */
inline bool perPiece(int dye) { return dye == VOLUME || dye == STONE; }

constexpr float kBase = 2.f / 3.f;  // o tom da cor escolhida, em VOLUME
/** De tom (-2 sombra funda .. 0 cor .. 1 luz) para 0..1. */
inline float pack(float t) { return (std::min(1.f, std::max(-2.f, t)) + 2.f) / 3.f; }

inline float smooth(float x) { x = std::min(1.f, std::max(0.f, x)); return x * x * (3.f - 2.f * x); }

inline void volume(const float in[3], float v, float out[3]) {
    static constexpr float dark[3] = {0.24f, 0.37f, 0.54f}, light[3] = {0.44f, 0.42f, 0.22f};
    const float t = v * 3.f - 2.f;
    for (int i = 0; i < 3; ++i) out[i] = t < 0.f ? in[i] * std::pow(dark[i], -t) : 1.f - (1.f - in[i]) * (1.f - t * light[i]);
}
/** A cor do gás com densidade [c]. Preto, branco e cinzento não têm chama própria: ardem como lenha. */
inline void burn(const float ink[3], float c, float out[3]) {
    static constexpr float wood[3] = {1.f, 0.46f, 0.08f};
    const float hue = smooth((std::max({ink[0], ink[1], ink[2]}) - std::min({ink[0], ink[1], ink[2]}) - 0.06f) / 0.14f);
    const float in[3] = {wood[0] + (ink[0] - wood[0]) * hue, wood[1] + (ink[1] - wood[1]) * hue, wood[2] + (ink[2] - wood[2]) * hue};
    const float left = std::max(0.004f, 1.f - c);
    float top = 1e-4f;
    for (int i = 0; i < 3; ++i) {
        const float heat = -2.f * std::log(1.f - std::min(0.985f, std::max(0.02f, in[i])));
        out[i] = 1.f - std::pow(left, heat);
        top = std::max(top, out[i]);
    }
    for (int i = 0; i < 3; ++i) out[i] /= top;
}
/** Pedra: o tom é só quão claro é o sítio, entre a cor escurecida e a cor clareada. Seja qual for a cor, o desenho é o mesmo. */
inline void stone(const float in[3], float v, float out[3]) {
    for (int i = 0; i < 3; ++i) { const float lo = in[i] * 0.4f, hi = in[i] + (1.f - in[i]) * 0.6f; out[i] = lo + (hi - lo) * v; }
}
constexpr float kCel[3] = {0.34f, 0.62f, 0.9f}, kCelSoft = 0.02f;  // onde muda de cor
inline float celLevel(float c) { return 0.12f + 0.38f * smooth((c - kCel[0]) / kCelSoft) + 0.42f * smooth((c - kCel[1]) / kCelSoft) + 0.07f * smooth((c - kCel[2]) / kCelSoft); }
/** A opacidade do gás com densidade [c]. */
inline float veil(int dye, float c) {
    if (dye == FIRE) return 1.f - std::pow(1.f - std::min(1.f, c), 2.2f);
    const float halo = 0.9f * c;
    return halo * halo * 2.f * (1.f - smooth((c - kCel[0]) / kCelSoft)) + smooth((c - kCel[0]) / kCelSoft);
}
/** Luz: quanto o miolo fica branco, pela cobertura. */
inline float white(float c) { return smooth((c - 0.8f) / 0.18f); }

/** As 256 cores de um traço. */
struct Palette {
    uint8_t rgb[256][3];
    Palette(int dye, const uint8_t base[3]) {
        const float in[3] = {base[0] / 255.f, base[1] / 255.f, base[2] / 255.f};
        for (int k = 0; k < 256; ++k) {
            const float v = static_cast<float>(k) / 255.f;
            float o[3] = {in[0], in[1], in[2]};
            if (dye == LAMP) for (float& x : o) x += (1.f - x) * white(v);
            else if (dye == VOLUME) volume(in, v, o);
            else if (dye == FIRE) burn(in, v, o);
            else if (dye == STONE) stone(in, v, o);
            else if (dye == CEL) burn(in, celLevel(v), o);
            for (int i = 0; i < 3; ++i) rgb[k][i] = static_cast<uint8_t>(std::lround(std::min(1.f, std::max(0.f, o[i])) * 255.f));
        }
    }
};

inline constexpr const char* kGlsl =
    "float soft(float x){ x = clamp(x, 0.0, 1.0); return x*x*(3.0 - 2.0*x); }\n"
    "vec3 volume(vec3 q, float v){ float t = v*3.0 - 2.0;\n"
    "  return t < 0.0 ? q * pow(vec3(0.24, 0.37, 0.54), vec3(-t)) : 1.0 - (1.0 - q)*(1.0 - t*vec3(0.44, 0.42, 0.22)); }\n"
    "vec3 burn(vec3 q, float c){\n"
    "  q = mix(vec3(1.0, 0.46, 0.08), q, soft((max(q.r, max(q.g, q.b)) - min(q.r, min(q.g, q.b)) - 0.06)/0.14));\n"
    "  vec3 e = 1.0 - pow(vec3(max(0.004, 1.0 - c)), -2.0*log(1.0 - clamp(q, 0.02, 0.985)));\n"
    "  return e / max(1e-4, max(e.r, max(e.g, e.b))); }\n"
    "float celLevel(float c){ return 0.12 + 0.38*soft((c - 0.34)/0.02) + 0.42*soft((c - 0.62)/0.02) + 0.07*soft((c - 0.9)/0.02); }\n"
    "float veil(int dye, float c){ if (dye == 3) return 1.0 - pow(1.0 - min(1.0, c), 2.2);\n"
    "  float k = soft((c - 0.34)/0.02); return 1.62*c*c*(1.0 - k) + k; }\n";

/** Cobertura e tom de uma caixa da imagem. */
struct Field {
    int x0 = 0, y0 = 0, w = 0, h = 0;
    std::vector<uint8_t> cov, tone;
};

/**
 * Peças convexas com um tom em cada vértice, da frente para trás: cada amostra (8 x 8 por píxel) fica com a primeira peça que a
 * apanha. É o que a GPU faz com a marca do stencil. [polys]: n, x0, y0, ...; [tones]: um valor 0..1 por vértice.
 */
inline Field fill(const std::vector<float>& polys, const std::vector<float>& tones, int W, int H) {
    Field f;
    float lx = 1e30f, ly = 1e30f, hx = -1e30f, hy = -1e30f;
    for (size_t k = 0; k < polys.size();) {
        const size_t n = static_cast<size_t>(polys[k]);
        for (size_t i = 0; i < n; ++i) { lx = std::min(lx, polys[k + 1 + 2 * i]); hx = std::max(hx, polys[k + 1 + 2 * i]); ly = std::min(ly, polys[k + 2 + 2 * i]); hy = std::max(hy, polys[k + 2 + 2 * i]); }
        k += 1 + 2 * n;
    }
    if (!(hx > 0.f && hy > 0.f && lx < static_cast<float>(W) && ly < static_cast<float>(H))) return f;
    f.x0 = std::max(0, static_cast<int>(std::floor(lx))); f.y0 = std::max(0, static_cast<int>(std::floor(ly)));
    f.w = std::min(W, static_cast<int>(std::ceil(hx))) - f.x0; f.h = std::min(H, static_cast<int>(std::ceil(hy))) - f.y0;
    if (f.w <= 0 || f.h <= 0) { f.w = f.h = 0; return f; }
    const size_t N = static_cast<size_t>(f.w) * f.h;
    std::vector<uint64_t> taken(N, 0), now(static_cast<size_t>(f.w));
    std::vector<float> sum(N, 0.f);
    size_t v = 0;
    for (size_t k = 0; k < polys.size();) {
        const size_t n = static_cast<size_t>(polys[k]);
        const float* p = &polys[k + 1];
        for (size_t i = 1; i + 1 < n; ++i) {
            const float x[3] = {p[0] - f.x0, p[2 * i] - f.x0, p[2 * i + 2] - f.x0}, y[3] = {p[1] - f.y0, p[2 * i + 1] - f.y0, p[2 * i + 3] - f.y0};
            const float t[3] = {tones[v], tones[v + i], tones[v + i + 1]};
            const float area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
            if (std::fabs(area) < 1e-9f) continue;
            const float gx = ((t[1] - t[0]) * (y[2] - y[0]) - (t[2] - t[0]) * (y[1] - y[0])) / area, gy = ((t[2] - t[0]) * (x[1] - x[0]) - (t[1] - t[0]) * (x[2] - x[0])) / area;
            const float tlo = std::min({t[0], t[1], t[2]}), thi = std::max({t[0], t[1], t[2]});
            const int ya = std::max(0, static_cast<int>(std::floor(std::min({y[0], y[1], y[2]})))), yb = std::min(f.h - 1, static_cast<int>(std::floor(std::max({y[0], y[1], y[2]}))));
            for (int py = ya; py <= yb; ++py) {
                int from = f.w, to = -1;
                for (int s = 0; s < 8; ++s) {
                    const float sy = static_cast<float>(py) + (static_cast<float>(s) + 0.5f) / 8.f;
                    float a = 1e30f, b = -1e30f;
                    for (int e = 0; e < 3; ++e) {
                        const int q = (e + 1) % 3;
                        if ((y[e] <= sy) == (y[q] <= sy)) continue;
                        const float cx = x[e] + (x[q] - x[e]) * (sy - y[e]) / (y[q] - y[e]);
                        a = std::min(a, cx); b = std::max(b, cx);
                    }
                    if (a > b) continue;
                    // amostras em (i + desvio) / 8, com um desvio diferente em cada linha
                    const float shift = (static_cast<float>((s * 3) & 7) + 0.5f) / 8.f;
                    const int ia = std::max(0, static_cast<int>(std::ceil(std::max(-1.f, a) * 8.f - shift))), ib = static_cast<int>(std::ceil(std::min(static_cast<float>(f.w), b) * 8.f - shift)) - 1;
                    if (ia > ib) continue;
                    const int pa = ia >> 3, pb = std::min(f.w - 1, ib >> 3);
                    for (int c = pa; c <= pb; ++c) {
                        const int l = c == pa ? ia & 7 : 0, r = c == ib >> 3 ? ib & 7 : 7;
                        now[static_cast<size_t>(c)] |= static_cast<uint64_t>((0xFFu >> (7 - r)) & (0xFFu << l) & 0xFFu) << (8 * s);
                    }
                    from = std::min(from, pa); to = std::max(to, pb);
                }
                uint64_t* row = &taken[static_cast<size_t>(py) * f.w];
                for (int c = from; c <= to; ++c) {
                    uint64_t& m = now[static_cast<size_t>(c)];
                    const uint64_t got = m & ~row[c];
                    m = 0;
                    if (!got) continue;
                    row[c] |= got;
                    const float q = t[0] + gx * (static_cast<float>(c) + 0.5f - x[0]) + gy * (static_cast<float>(py) + 0.5f - y[0]);
                    sum[static_cast<size_t>(py) * f.w + c] += static_cast<float>(__builtin_popcountll(got)) * std::min(thi, std::max(tlo, q));
                }
            }
        }
        v += n;
        k += 1 + 2 * n;
    }
    f.cov.resize(N); f.tone.resize(N);
    for (size_t i = 0; i < N; ++i) {
        const int c = __builtin_popcountll(taken[i]);
        f.cov[i] = static_cast<uint8_t>((c * 255 + 32) / 64);
        f.tone[i] = c ? static_cast<uint8_t>(std::lround(sum[i] / static_cast<float>(c) * 255.f)) : 0;
    }
    return f;
}

}  // namespace studio::tone
