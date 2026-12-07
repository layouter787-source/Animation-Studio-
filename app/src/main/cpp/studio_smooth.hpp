// Suavização do traço por percentagem (0..1): média móvel ponderada + corte de cantos de Chaikin.
// Pontos em blocos de 4 floats (x, y, pressão, tempo). Os extremos ficam onde estavam.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

namespace studio::smooth {

constexpr int kMaxPoints = 6000;

inline std::vector<float> movingAverage(const std::vector<float>& p, int radius) {
    const int n = static_cast<int>(p.size() / 4);
    std::vector<float> out(p.size());
    for (int i = 0; i < n; ++i) {
        const int r = std::min(radius, std::min(i, n - 1 - i));
        if (r == 0) { std::copy(p.begin() + 4 * i, p.begin() + 4 * i + 4, out.begin() + 4 * i); continue; }
        float s[4] = {0, 0, 0, 0}, sw = 0;
        for (int j = -r; j <= r; ++j) {
            const float w = static_cast<float>(r + 1 - std::abs(j));
            for (int c = 0; c < 4; ++c) s[c] += p[4 * (i + j) + c] * w;
            sw += w;
        }
        for (int c = 0; c < 4; ++c) out[4 * i + c] = s[c] / sw;
    }
    return out;
}

inline std::vector<float> chaikin(const std::vector<float>& p) {
    const int n = static_cast<int>(p.size() / 4);
    std::vector<float> out;
    out.reserve(p.size() * 2);
    out.insert(out.end(), p.begin(), p.begin() + 4);
    for (int i = 0; i + 1 < n; ++i) {
        for (int c = 0; c < 4; ++c) out.push_back(p[4 * i + c] * 0.75f + p[4 * (i + 1) + c] * 0.25f);
        for (int c = 0; c < 4; ++c) out.push_back(p[4 * i + c] * 0.25f + p[4 * (i + 1) + c] * 0.75f);
    }
    out.insert(out.end(), p.end() - 4, p.end());
    return out;
}

inline std::vector<float> smooth(const std::vector<float>& points, float amount) {
    const float a = std::clamp(amount, 0.f, 1.f);
    if (a < 0.01f || points.size() / 4 < 3) return points;
    std::vector<float> pts = points;
    const int radius = static_cast<int>(std::lround(a * 4.f));
    if (radius > 0) pts = movingAverage(pts, radius);
    const int iterations = a < 0.25f ? 1 : (a < 0.6f ? 2 : 3);
    for (int k = 0; k < iterations; ++k)
        if (pts.size() / 4 >= 3 && (pts.size() / 4) * 2 <= static_cast<size_t>(kMaxPoints)) pts = chaikin(pts);
    return pts;
}

}  // namespace studio::smooth
