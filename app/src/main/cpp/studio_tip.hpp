// A ponta de um pincel, descrita por números (nunca por uma imagem), e os toques que ela deixa ao longo do traço.
//  - Forma: redonda, achatada (elipse) ou de bordo direito (giz, pincel chato), a um ângulo fixo ou a acompanhar a mão.
//  - Densidade: diz-se quão cheio fica o traço por onde a ponta passa; a força de cada toque sai daí, seja qual for o
//    espaçamento e a direção (uma ponta achatada não escurece por andar de lado).
//  - Mão: pontas que afinam ou esbatem, irregularidade, tinta que acaba (cerdas que vão secando uma a uma).
//  - Spray: vários pontos soltos por posição.
// Cada toque são os 5 números de studio_dabs.hpp. O traço só cresce no fim: os toques já dados nunca mudam de sítio.
// Só C++ padrão.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "studio_brush.hpp"

namespace studio::tip {

enum Mode : int {
    NONE = 0,    // o pincel não usa isto
    PEN = 1,     // tinta: o contorno da caneta natural (studio_ink.hpp)
    DABS = 2,    // toques calculados
    SHAPES = 3,  // geometria (studio_shapes.hpp)
};

struct Tip {
    int mode = NONE;
    float spacing = 0.08f;     // distância entre posições, fração da espessura
    float density = 0.95f;     // cobertura no meio do traço (0..1)
    float round = 1.f;         // espessura da ponta / comprimento (1 = redonda)
    float angle = 0.f;         // graus: inclinação da ponta na folha (ou em relação ao traço, se [follow])
    bool follow = false;       // a ponta vira com o traço
    bool square = false;       // bordo direito
    float scatter = 0.f;       // afastamento da linha, fração da espessura
    int count = 1;             // pontos por posição (spray); formas por posição
    float dot = 1.f;           // tamanho de cada toque, fração da espessura
    float sizeJitter = 0.f, alphaJitter = 0.f;
    float fade = 0.f;          // as pontas esbatem ao longo de [fade] espessuras
    float taper = 0.f;         // as pontas afinam ao longo de [taper] espessuras
    float dry = 0.f;           // 0..1: a tinta acaba pelo caminho
    float bristle = 0.f;       // 0..1: falhas entre as cerdas
    float wet = 0.f;           // 0..1: borda molhada (pigmento que se junta na beira)
    float speed = 0.2f;        // PEN: quanto a velocidade afina o traço
    int shape = 0;             // SHAPES: a forma
    float turn = 0.f;          // SHAPES: rotação livre de cada forma, graus
};

namespace detail {
/** Ruído suave ao longo do traço, 0..1. */
inline float along(uint32_t seed, float x) {
    auto h = [&](int32_t i) {
        uint32_t v = seed * 2654435761u ^ static_cast<uint32_t>(i) * 2246822519u;
        v ^= v >> 15; v *= 0x85EBCA77u; v ^= v >> 13; v *= 0xC2B2AE3Du; v ^= v >> 16;
        return static_cast<float>(v & 0xFFFFFF) / static_cast<float>(0x1000000);
    };
    const float f = std::floor(x);
    const float t = brush::smooth(x - f);
    return h(static_cast<int32_t>(f)) * (1.f - t) + h(static_cast<int32_t>(f) + 1) * t;
}
}  // namespace detail

/** Comprimento da ponta (eixo maior [size]) medido na direção do traço, que faz [phi] radianos com o eixo maior. */
inline float chord(const Tip& T, float size, float phi) {
    const float a = std::fabs(std::cos(phi)), b = std::fabs(std::sin(phi)), r = std::max(0.02f, T.round);
    if (T.square) return size * std::min(a > 1e-4f ? 1.f / a : 1e4f, b > 1e-4f ? r / b : 1e4f);
    return size * r / std::sqrt(r * r * a * a + b * b);
}

/** Os toques do traço [points] com a espessura [width]. */
inline std::vector<float> dabs(const std::vector<brush::P2>& points, float width, const Tip& T, int32_t seed) {
    std::vector<float> out;
    if (points.empty() || width <= 0.f) return out;
    const float step = std::max(0.35f, width * std::max(0.01f, T.spacing));
    const float fixed = -(T.angle + 90.f) * brush::kPi / 180.f;  // o eixo maior é o y do toque; na folha o y cresce para baixo
    const float density = std::min(0.997f, std::max(0.f, T.density));
    const bool spray = T.count > 1 || T.dot < 0.5f, brushy = T.bristle > 0.f;
    brush::JavaRandom rnd(seed);
    float total = 0.f;
    auto emit = [&](float x, float y, float tx, float ty, float s) {
        const float dir = std::atan2(ty, tx), rot = T.follow ? dir + T.angle * brush::kPi / 180.f : fixed;
        float body = 1.f, thin = 1.f;
        if (T.fade > 0.f && total > 0.f) {
            const float len = std::min(total / 2.2f, width * T.fade);
            body *= 0.12f + 0.88f * brush::smooth(std::min(s, total - s) / std::max(1e-3f, len));
        }
        if (T.taper > 0.f && total > 0.f) {
            const float len = std::min(total / 2.2f, width * T.taper);
            const float u = 1.f - std::min(1.f, std::max(0.f, std::min(s, total - s) / std::max(1e-3f, len)));
            thin = 0.12f + 0.88f * std::sqrt(std::max(0.f, 1.f - u * u));
        }
        if (T.dry > 0.f) {
            const float run = brush::smooth(s / (width * 16.f));
            body *= 1.f - T.dry * (0.75f * run + 0.45f * (1.f - run * 0.5f) * detail::along(static_cast<uint32_t>(seed), s / (width * 0.8f)));
        }
        for (int k = 0; k < std::max(1, T.count); ++k) {
            if (brush::count(out) >= brush::kMaxStamps) return;
            const float j0 = rnd.nextFloat(), j1 = rnd.nextFloat(), j2 = rnd.nextFloat(), j3 = rnd.nextFloat();
            float px = x, py = y;
            const float size = std::max(0.5f, width * T.dot * thin * (1.f - T.sizeJitter * j2));
            if (spray) {  // pontos soltos num disco, mais juntos no meio
                const float a = j0 * 2.f * brush::kPi, r = T.scatter * width * 0.5f * thin * std::pow(j1, 0.75f);
                px += std::cos(a) * r; py += std::sin(a) * r;
            } else if (T.scatter > 0.f) {
                const float lat = (j0 - 0.5f) * T.scatter * size, lon = (j1 - 0.5f) * T.scatter * size * 0.5f;
                px += -ty * lat + tx * lon; py += tx * lat + ty * lon;
            }
            const float m = std::max(0.f, body * (1.f - T.alphaJitter * j3));
            float alpha;
            if (spray) alpha = density * m;
            else if (brushy) alpha = m;  // nas cerdas é a carga de tinta; a força vai no fluxo
            else {
                const float n = chord(T, size, dir - rot - brush::kPi * 0.5f) / step;
                alpha = 1.f - std::pow(1.f - density * std::min(1.f, m), 1.f / std::max(1.f, n));
            }
            brush::put(out, px, py, size, rot, alpha);
        }
    };
    const std::vector<brush::P2> s = brush::sample(points, std::max(0.4f, step * 0.5f));
    total = brush::pathLength(s);
    if (s.size() < 2 || total <= 0.f) {
        emit(points[0].x, points[0].y, 1.f, 0.f, 0.f);
        // um toque só tem de ficar tão cheio como um traço
        if (!spray && !brushy) for (size_t i = 4; i < out.size(); i += 5) out[i] = density;
        return out;
    }
    float next = 0.f, travelled = 0.f;
    for (size_t i = 1; i < s.size(); ++i) {
        const brush::P2 a = s[i - 1], b = s[i];
        const float seg = std::hypot(b.x - a.x, b.y - a.y);
        if (seg == 0.f) continue;
        const float tx = (b.x - a.x) / seg, ty = (b.y - a.y) / seg;
        while (next <= travelled + seg) {
            const float d = next - travelled;
            emit(a.x + tx * d, a.y + ty * d, tx, ty, next);
            next += step;
            if (brush::count(out) >= brush::kMaxStamps) return out;
        }
        travelled += seg;
    }
    return out;
}

/** Força de cada toque de cerdas para o traço chegar à densidade pedida. */
inline float bristleFlow(const Tip& T) {
    const float n = (T.follow ? std::max(0.02f, T.round) : 1.f) * T.dot / std::max(0.01f, T.spacing);
    return 1.f - std::pow(1.f - std::min(0.997f, std::max(0.f, T.density)), 1.f / std::max(1.f, n * 0.6f));
}

}  // namespace studio::tip
