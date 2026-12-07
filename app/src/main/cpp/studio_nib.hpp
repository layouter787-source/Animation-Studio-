// Toques de lápis, carvão e pincéis suaves com pontas naturais, em C++.
//  - A espessura e a opacidade ao longo do traço dependem da distância às pontas e da VELOCIDADE real do traço (tempo de cada
//    ponto): a ponta tem o comprimento que a mão andou nos últimos ~90 ms (rápido = ponta longa e fina; lento = curta).
//  - O espaçamento acompanha o tamanho do toque (pontas finas levam toques mais juntos), por isso não há "bolas" na ponta.
//  - Cada toque: x, y, tamanho (diâmetro), rotação (rad, direção do traço), opacidade (5 floats, ver studio_dabs.hpp).
// Só C++ padrão.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "studio_brush.hpp"

namespace studio {
namespace nib {

struct S {
    float x = 0, y = 0, p = 1, t = 0;  // t: ms desde o início do traço
};

struct Params {
    float width = 4.f;        // diâmetro máximo
    float spacing = 0.07f;    // distância entre toques, fração do tamanho do toque
    float jitter = 0.f;       // irregularidade da posição/tamanho (fração)
    float minSize = 0.12f;    // tamanho da ponta, fração da espessura (0 = agulha)
    float minAlpha = 0.25f;   // opacidade na ponta
    float startTip = 1.f;     // 0 desliga a ponta do início; escala o seu comprimento
    float endTip = 1.f;       // idem para a do fim
    float tipMs = 90.f;       // tempo que a mão leva a andar o comprimento da ponta
    float minTipW = 1.2f;     // comprimento mínimo da ponta, em espessuras
    float maxTipW = 9.f;      // comprimento máximo da ponta, em espessuras
    float speedSize = 0.f;    // 0..1: quanto a velocidade afina o traço
    float speedAlpha = 0.f;   // 0..1: quanto a velocidade reduz a densidade do traço
    float pressureAlpha = 0.f; // 0..1: quanto a pressão altera a densidade, sem alterar o tamanho
    float scale = 1.f;        // píxeis do ecrã por unidade da folha (a velocidade mede-se em píxeis do ecrã)
    int32_t seed = 1;
};

namespace detail {
inline float ease(float u) {  // sobe depressa e acaba suave: a ponta é afiada e o corpo cheio
    u = std::min(1.f, std::max(0.f, u));
    const float a = 1.f - u;
    return 1.f - a * a;
}
}  // namespace detail

inline std::vector<float> dabs(const std::vector<S>& in, const Params& P) {
    std::vector<float> out;
    if (in.empty()) return out;
    const float w = std::max(0.2f, P.width);
    if (in.size() < 2) {
        const float pressure = std::min(1.f, std::max(0.f, in[0].p));
        const float alpha = 1.f - std::min(1.f, std::max(0.f, P.pressureAlpha)) * (1.f - pressure);
        brush::put(out, in[0].x, in[0].y, w, 0.f, alpha);
        return out;
    }

    // Comprimento acumulado e velocidade (px do ecrã por ms) de cada ponto de entrada, suavizada numa janela de ~40 ms.
    const size_t N = in.size();
    std::vector<float> arc(N, 0.f), tm(N, 0.f), spd(N, 0.f);
    bool hasTime = false;
    for (size_t i = 1; i < N; ++i) {
        arc[i] = arc[i - 1] + std::hypot(in[i].x - in[i - 1].x, in[i].y - in[i - 1].y);
        if (in[i].t - in[i - 1].t > 0.01f) hasTime = true;
    }
    for (size_t i = 0; i < N; ++i) tm[i] = hasTime ? in[i].t : 8.f * static_cast<float>(i);
    for (size_t i = 0; i < N; ++i) {
        size_t lo = i, hi = i;
        while (lo > 0 && tm[i] - tm[lo] < 20.f) --lo;
        while (hi + 1 < N && tm[hi] - tm[i] < 20.f) ++hi;
        const float dt = tm[hi] - tm[lo];
        spd[i] = dt > 1e-3f ? (arc[hi] - arc[lo]) * P.scale / dt : 0.f;
    }
    const float total0 = arc[N - 1];
    if (total0 <= 0.f) { brush::put(out, in[0].x, in[0].y, w, 0.f, 1.f); return out; }

    std::vector<brush::P2> pts(N);
    for (size_t i = 0; i < N; ++i) pts[i] = {in[i].x, in[i].y};
    const std::vector<brush::P2> sm = brush::sample(pts, std::max(0.4f, w * P.spacing * 0.5f));
    const size_t M = sm.size();
    std::vector<float> cum(M, 0.f);
    for (size_t i = 1; i < M; ++i) cum[i] = cum[i - 1] + std::hypot(sm[i].x - sm[i - 1].x, sm[i].y - sm[i - 1].y);
    const float total = cum[M - 1];
    if (total <= 0.f) { brush::put(out, in[0].x, in[0].y, w, 0.f, 1.f); return out; }

    // Velocidade à distância s da curva suave (mapeada para o comprimento da linha de entrada).
    auto speedAt = [&](float s) {
        const float a = s / total * total0;
        size_t k = std::upper_bound(arc.begin(), arc.end(), a) - arc.begin();
        if (k == 0) return spd[0];
        if (k >= N) return spd[N - 1];
        const float f = (a - arc[k - 1]) / std::max(1e-6f, arc[k] - arc[k - 1]);
        return spd[k - 1] + (spd[k] - spd[k - 1]) * f;
    };
    // Pressão interpolada no mesmo arco usado pelos carimbos; não depende da espessura.
    auto pressureAt = [&](float s) {
        const float a = s / total * total0;
        size_t k = std::upper_bound(arc.begin(), arc.end(), a) - arc.begin();
        if (k == 0) return in[0].p;
        if (k >= N) return in[N - 1].p;
        const float f = (a - arc[k - 1]) / std::max(1e-6f, arc[k] - arc[k - 1]);
        return in[k - 1].p + (in[k].p - in[k - 1].p) * f;
    };
    auto tipLen = [&](float v, float scale) {
        const float len = v * P.tipMs / std::max(0.01f, P.scale) * scale;  // unidades da folha
        const float floorLen = std::min(P.minTipW * w, 6.f + 0.4f * w);  // pincéis largos: pontas mais curtas (não viram folha)
        return std::min(std::min(total * 0.45f, P.maxTipW * w), std::max(floorLen, len));
    };
    const float Ls = P.startTip > 0.f ? tipLen(speedAt(0.f), P.startTip) : 0.f;
    const float Le = P.endTip > 0.f ? tipLen(speedAt(total), P.endTip) : 0.f;

    brush::JavaRandom rnd(P.seed);
    size_t seg = 1;
    float s = 0.f;
    while (s <= total + 1e-3f) {
        while (seg < M - 1 && cum[seg] < s) ++seg;
        const brush::P2 a = sm[seg - 1], b = sm[seg];
        const float sl = std::max(1e-6f, cum[seg] - cum[seg - 1]);
        const float f = std::min(1.f, std::max(0.f, (s - cum[seg - 1]) / sl));
        const float tx = (b.x - a.x) / sl, ty = (b.y - a.y) / sl;
        const float x = a.x + (b.x - a.x) * f, y = a.y + (b.y - a.y) * f;

        float e = 1.f;
        if (Ls > 0.f) e = std::min(e, detail::ease(s / Ls));
        if (Le > 0.f) e = std::min(e, detail::ease((total - s) / Le));
        const float v = std::min(1.f, std::max(0.f, (speedAt(s) - 0.4f) / 1.6f));
        const float minS = std::max(P.minSize, 0.35f * std::min(1.f, w / 60.f));  // largos: ponta mais romba
        float size = w * (minS + (1.f - minS) * e) * (1.f - P.speedSize * std::sqrt(v) * 0.6f);
        const float pressure = std::min(1.f, std::max(0.f, pressureAt(s)));
        const float pressureFactor = 1.f - std::min(1.f, std::max(0.f, P.pressureAlpha)) * (1.f - pressure);
        const float speedFactor = 1.f - std::min(1.f, std::max(0.f, P.speedAlpha)) * v * 0.5f;
        const float alpha = std::min(1.f, std::max(0.f,
            (P.minAlpha + (1.f - P.minAlpha) * std::pow(e, 0.8f)) * pressureFactor * speedFactor));
        float px = x, py = y;
        if (P.jitter > 0.f) {
            const float lat = (rnd.nextFloat() - 0.5f) * 2.f * P.jitter * size * 0.5f;
            size *= 1.f + (rnd.nextFloat() - 0.5f) * 2.f * P.jitter;
            px = x - ty * lat;
            py = y + tx * lat;
        }
        size = std::max(0.5f, size);
        brush::put(out, px, py, size, std::atan2(ty, tx), alpha);
        if (brush::count(out) >= brush::kMaxStamps) break;
        s += std::max(0.5f, size * P.spacing);
    }
    return out;
}

}  // namespace nib
}  // namespace studio
