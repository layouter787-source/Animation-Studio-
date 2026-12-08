// Recolor dos pincéis de cor própria (chama de vela, fogo, luzes...): a cor escolhida passa a valer para todos.
// Sem imagens nem tabelas: mapeia a luminância de cada píxel numa rampa da cor do utilizador (escuro -> cor -> claro).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace studio::recolor {

inline float luma(float r, float g, float b) { return 0.299f * r + 0.587f * g + 0.114f * b; }

// Rampa: l=0 preto; l=kMid cor do utilizador; l=1 quase branco (brilho quente do núcleo mantém-se).
constexpr float kMid = 0.5f;

inline void ramp(float l, const float rgb[3], float out[3]) {
    if (l <= kMid) {
        const float k = l / kMid;
        for (int i = 0; i < 3; ++i) out[i] = rgb[i] * k;
    } else {
        const float lu = luma(rgb[0], rgb[1], rgb[2]);
        const float t = std::min(1.f, (l - kMid) / (1.f - kMid)) * (0.85f * lu);  // cor escura (preto) não ganha núcleo branco
        for (int i = 0; i < 3; ++i) out[i] = rgb[i] + (1.f - rgb[i]) * t;
    }
}

// A luminância de uma cor própria está normalmente acima de kMid (luz aditiva): normaliza para que a cor
// escolhida apareça no corpo do traço e não só nos brilhos.
inline void recolorPixels(uint32_t* px, size_t n, const float rgb[3], float fixedMax = 0.f) {
    float maxL = fixedMax;
    if (maxL <= 0.f) for (size_t i = 0; i < n; ++i) {
        const uint32_t p = px[i];
        if ((p >> 24) == 0) continue;
        maxL = std::max(maxL, luma(((p >> 16) & 255) / 255.f, ((p >> 8) & 255) / 255.f, (p & 255) / 255.f));
    }
    if (maxL < 1e-3f) return;
    const float norm = 0.9f / maxL;  // o ponto mais claro do traço chega a 0.9 (perto do branco), o corpo fica na cor
    for (size_t i = 0; i < n; ++i) {
        const uint32_t p = px[i];
        const uint32_t a = p >> 24;
        if (a == 0) continue;
        float l = luma(((p >> 16) & 255) / 255.f, ((p >> 8) & 255) / 255.f, (p & 255) / 255.f) * norm;
        l = std::min(1.f, l);
        float o[3];
        ramp(l, rgb, o);
        auto c = [](float v) { return static_cast<uint32_t>(std::lround(std::clamp(v, 0.f, 1.f) * 255.f)); };
        px[i] = (a << 24) | (c(o[0]) << 16) | (c(o[1]) << 8) | c(o[2]);
    }
}

// Decide se um pincel tem cor própria: pinta-se um traço de teste magenta; se a média das cores sair longe do magenta,
// o pincel ignora a cor pedida. Média ponderada pelo alfa.
inline bool isOwnColor(const uint32_t* px, size_t n) {
    double sr = 0, sg = 0, sb = 0, sw = 0;
    for (size_t i = 0; i < n; ++i) {
        const uint32_t p = px[i];
        const double a = (p >> 24) / 255.0;
        if (a <= 0) continue;
        sr += a * ((p >> 16) & 255) / 255.0;
        sg += a * ((p >> 8) & 255) / 255.0;
        sb += a * (p & 255) / 255.0;
        sw += a;
    }
    if (sw <= 0) return false;
    sr /= sw; sg /= sw; sb /= sw;
    // magenta puro (1,0,1): cor própria se o verde domina o bruto ou se falta vermelho/azul
    const double d = std::fabs(sr - 1.0) + std::fabs(sg - 0.0) + std::fabs(sb - 1.0);
    return d > 0.9;
}

}  // namespace studio::recolor
