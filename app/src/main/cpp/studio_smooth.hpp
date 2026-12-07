// Suavização adaptativa para os traços de todos os pincéis.
// A força varia com a velocidade: movimentos lentos recebem mais estabilização; movimentos rápidos
// preservam a resposta da mão. A geometria é reamostrada por Catmull-Rom centrípeta, sem cortar cantos
// como Chaikin. Pressão e tempo são interpolados separadamente para não destruir a dinâmica do traço.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

namespace studio::smooth {

constexpr int kMaxPoints = 6000;

struct V { float x, y; };

inline float distance(V a, V b) { return std::hypot(b.x - a.x, b.y - a.y); }

inline V catmull(V p0, V p1, V p2, V p3, float t) {
    auto knot = [](V a, V b) { return std::max(1e-3f, std::sqrt(distance(a, b))); };
    const float t0 = 0.f;
    const float t1 = t0 + knot(p0, p1);
    const float t2 = t1 + knot(p1, p2);
    const float t3 = t2 + knot(p2, p3);
    const float u = t1 + (t2 - t1) * t;
    auto mixAt = [](V a, V b, float ta, float tb, float at) {
        const float f = (at - ta) / std::max(1e-5f, tb - ta);
        return V{a.x + (b.x - a.x) * f, a.y + (b.y - a.y) * f};
    };
    const V a1 = mixAt(p0, p1, t0, t1, u);
    const V a2 = mixAt(p1, p2, t1, t2, u);
    const V a3 = mixAt(p2, p3, t2, t3, u);
    const V b1 = mixAt(a1, a2, t0, t2, u);
    const V b2 = mixAt(a2, a3, t1, t3, u);
    return mixAt(b1, b2, t1, t2, u);
}

inline std::vector<float> smooth(const std::vector<float>& points, float amount) {
    const float a = std::clamp(amount, 0.f, 1.f);
    const size_t n = points.size() / 4;
    if (points.size() % 4 != 0 || a < 0.01f || n < 3 || n > kMaxPoints) return points;

    std::vector<V> raw(n), filtered(n);
    std::vector<float> pressure(n), time(n);
    for (size_t i = 0; i < n; ++i) {
        raw[i] = {points[4 * i], points[4 * i + 1]};
        pressure[i] = points[4 * i + 2];
        time[i] = points[4 * i + 3];
    }

    // Suavização espacial adaptativa, semelhante ao controlo por velocidade do Krita.
    // Amostras lentas usam uma janela maior; traços rápidos mantêm mais resposta e detalhe.
    filtered.front() = raw.front();
    filtered.back() = raw.back();
    for (size_t i = 1; i + 1 < n; ++i) {
        const size_t lo = i > 1 ? i - 2 : 0;
        const size_t hi = std::min(n - 1, i + 2);
        const float dt = std::max(0.001f, time[hi] - time[lo]);
        const float speed = distance(raw[lo], raw[hi]) / dt;
        const float speed01 = std::clamp(speed / 2.2f, 0.f, 1.f);
        const float localStrength = a * (1.f - 0.62f * speed01);
        const int radius = std::clamp(static_cast<int>(std::lround(localStrength * 4.f)), 0, 4);
        if (radius == 0) { filtered[i] = raw[i]; continue; }

        const float sigma = std::max(0.65f, radius * 0.58f);
        float sx = 0.f, sy = 0.f, sum = 0.f;
        const int begin = std::max(0, static_cast<int>(i) - radius);
        const int end = std::min(static_cast<int>(n) - 1, static_cast<int>(i) + radius);
        for (int j = begin; j <= end; ++j) {
            const float d = static_cast<float>(j - static_cast<int>(i));
            const float w = std::exp(-0.5f * d * d / (sigma * sigma));
            sx += raw[static_cast<size_t>(j)].x * w;
            sy += raw[static_cast<size_t>(j)].y * w;
            sum += w;
        }
        filtered[i] = {sx / std::max(1e-5f, sum), sy / std::max(1e-5f, sum)};
        // A pressão é filtrada muito menos do que a posição para preservar os gestos de tinta.
        const float pressureBlend = 0.12f * a * (1.f - 0.35f * speed01);
        pressure[i] = points[4 * i + 2] * (1.f - pressureBlend) +
            (points[4 * (i - 1) + 2] + points[4 * (i + 1) + 2]) * (0.5f * pressureBlend);
    }

    std::vector<float> out;
    out.reserve(std::min(static_cast<size_t>(kMaxPoints), n * 3) * 4);
    out.insert(out.end(), {points[0], points[1], points[2], points[3]});

    // Reamostragem por comprimento com Catmull-Rom centrípeta. A curva passa pelos pontos,
    // mantém os extremos e não cria a sensação de cantos cortados por subdivisão poligonal.
    const float targetStep = std::max(0.7f, 2.35f - 1.55f * a);
    for (size_t i = 0; i + 1 < n && out.size() / 4 < kMaxPoints; ++i) {
        const V p1 = filtered[i], p2 = filtered[i + 1];
        const V p0 = i > 0 ? filtered[i - 1] : V{2.f * p1.x - p2.x, 2.f * p1.y - p2.y};
        const V p3 = i + 2 < n ? filtered[i + 2] : V{2.f * p2.x - p1.x, 2.f * p2.y - p1.y};
        const float len = distance(p1, p2);
        const int desired = std::clamp(static_cast<int>(std::ceil(len / targetStep)), 1, 16);
        const int remaining = kMaxPoints - static_cast<int>(out.size() / 4);
        const int remainingSegments = static_cast<int>(n - (i + 2));
        // Reserva um ponto por segmento restante para nunca perder o último ponto real em traços longos.
        const int maxStepsHere = std::max(1, remaining - remainingSegments);
        const int steps = std::max(1, std::min(desired, maxStepsHere));
        for (int k = 1; k <= steps; ++k) {
            const float u = static_cast<float>(k) / static_cast<float>(steps);
            const V q = k == steps ? p2 : catmull(p0, p1, p2, p3, u);
            const float pr = k == steps ? points[4 * (i + 1) + 2]
                : pressure[i] + (pressure[i + 1] - pressure[i]) * u;
            const float tm = k == steps ? points[4 * (i + 1) + 3]
                : time[i] + (time[i + 1] - time[i]) * u;
            out.push_back(q.x);
            out.push_back(q.y);
            out.push_back(pr);
            out.push_back(tm);
        }
    }
    return out;
}

}  // namespace studio::smooth
