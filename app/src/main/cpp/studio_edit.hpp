// Geometria do editor em C++ padrão: ponto em polígono, elipse, super-amostragem do laço, passo da reprodução e
// transformação em perspetiva (quadrilátero de 4 cantos: 0 topo-esq, 1 topo-dir, 2 baixo-dir, 3 baixo-esq).
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace studio::edit {

constexpr long long MAX_LIFT_PIXELS = 9000000LL;

inline bool pointInPolygon(float px, float py, const float* xy, int n) {
    bool inside = false;
    int j = n - 1;
    for (int i = 0; i < n; ++i) {
        const float ax = xy[2 * i], ay = xy[2 * i + 1], bx = xy[2 * j], by = xy[2 * j + 1];
        if ((ay > py) != (by > py) && px < (bx - ax) * (py - ay) / (by - ay) + ax) inside = !inside;
        j = i;
    }
    return inside;
}

inline std::vector<float> ellipse(float ax, float ay, float bx, float by, int steps) {
    std::vector<float> o;
    const float cx = (ax + bx) / 2.f, cy = (ay + by) / 2.f, rx = std::fabs(bx - ax) / 2.f, ry = std::fabs(by - ay) / 2.f;
    for (int i = 0; i < steps; ++i) {
        const double t = 2.0 * 3.14159265358979323846 * i / steps;
        o.push_back(cx + static_cast<float>(std::cos(t) * rx));
        o.push_back(cy + static_cast<float>(std::sin(t) * ry));
    }
    return o;
}

/** Fator de super-amostragem do laço (1..8), limitado por MAX_LIFT_PIXELS. */
inline int supersample(int w, int h, float zoom) {
    const long long area = std::max(1LL, static_cast<long long>(w) * static_cast<long long>(h));
    int k = std::clamp(static_cast<int>(std::ceil(zoom * 1.5f)), 2, 8);
    while (k > 1 && area * k * k > MAX_LIFT_PIXELS) --k;
    return k;
}

struct Step { int index, direction, finished; };

/** mode: 0 uma vez, 1 loop, 2 ping-pong (os extremos não se repetem). */
inline Step playbackStep(int index, int count, int mode, int direction) {
    if (mode == 0) {
        const int n = index + 1;
        return n >= count ? Step{index, 1, 1} : Step{n, 1, 0};
    }
    if (mode == 1) return {(index + 1) % std::max(1, count), 1, 0};
    int d = direction >= 0 ? 1 : -1;
    int n = index + d;
    if (n >= count) { d = -1; n = index - 1; } else if (n < 0) { d = 1; n = index + 1; }
    return {std::clamp(n, 0, std::max(0, count - 1)), d, 0};
}

using Quad = std::array<float, 8>;  // x0,y0, x1,y1, x2,y2, x3,y3

inline void centroid(const Quad& q, float* ox, float* oy) {
    const float x1 = q[0], y1 = q[1], x2 = q[4], y2 = q[5], x3 = q[2], y3 = q[3], x4 = q[6], y4 = q[7];
    const float den = (x1 - x2) * (y3 - y4) - (y1 - y2) * (x3 - x4);
    if (std::fabs(den) < 1e-6f) { *ox = (x1 + x2 + x3 + x4) / 4.f; *oy = (y1 + y2 + y3 + y4) / 4.f; return; }
    const float t = ((x1 - x3) * (y3 - y4) - (y1 - y3) * (x3 - x4)) / den;
    *ox = x1 + t * (x2 - x1);
    *oy = y1 + t * (y2 - y1);
}

inline void edgeMid(const Quad& q, int i, float* ox, float* oy) {
    const int j = (i + 1) % 4;
    *ox = (q[2 * i] + q[2 * j]) / 2.f;
    *oy = (q[2 * i + 1] + q[2 * j + 1]) / 2.f;
}

inline void outwardNormal(const Quad& q, int i, float* ox, float* oy) {
    const int j = (i + 1) % 4;
    const float ex = q[2 * j] - q[2 * i], ey = q[2 * j + 1] - q[2 * i + 1];
    const float len = std::hypot(ex, ey);
    if (len < 1e-6f) { *ox = 0.f; *oy = -1.f; return; }
    float nx = ey / len, ny = -ex / len, cx, cy, mx, my;
    centroid(q, &cx, &cy);
    edgeMid(q, i, &mx, &my);
    if ((mx - cx) * nx + (my - cy) * ny < 0.f) { nx = -nx; ny = -ny; }
    *ox = nx; *oy = ny;
}

inline Quad dragEdge(Quad q, int i, float dx, float dy) {
    float nx, ny;
    outwardNormal(q, i, &nx, &ny);
    const float amt = dx * nx + dy * ny;
    const int j = (i + 1) % 4;
    for (int k : {i, j}) { q[2 * k] += nx * amt; q[2 * k + 1] += ny * amt; }
    return q;
}

inline Quad rotate(Quad q, float px, float py, float rad) {
    const float c = std::cos(rad), s = std::sin(rad);
    for (int k = 0; k < 4; ++k) {
        const float x = q[2 * k] - px, y = q[2 * k + 1] - py;
        q[2 * k] = px + c * x - s * y;
        q[2 * k + 1] = py + s * x + c * y;
    }
    return q;
}

inline float area(const Quad& q) {
    float s = 0.f;
    for (int i = 0; i < 4; ++i) {
        const int j = (i + 1) % 4;
        s += q[2 * i] * q[2 * j + 1] - q[2 * j] * q[2 * i + 1];
    }
    return std::fabs(s) / 2.f;
}

}  // namespace studio::edit
