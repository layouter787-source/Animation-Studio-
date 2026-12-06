// Skinning: move os pontos de uma malha (studio_mesh.hpp) de acordo com a pose dos ossos (studio_rig.hpp).
// Cada ponto segue os 2 ossos mais próximos em repouso, com peso inverso ao quadrado da distância ao osso (linear blend skinning).
// Assim "Pose" deforma o desenho a sério: rodar o braço leva a malha do braço atrás.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

#include "studio_mesh.hpp"
#include "studio_rig.hpp"

namespace studio::skin {

inline float distToSegment(float px, float py, const rig::World& w) {
    const float vx = w.x1 - w.x0, vy = w.y1 - w.y0, l2 = vx * vx + vy * vy;
    float t = l2 > 0.f ? ((px - w.x0) * vx + (py - w.y0) * vy) / l2 : 0.f;
    t = std::max(0.f, std::min(1.f, t));
    return std::hypot(px - (w.x0 + vx * t), py - (w.y0 + vy * t));
}

/** [out] = [rest] deformado do repouso [restPose] para a pose [cur] (mesmos ossos, mesma ordem). Falso se não há ossos. */
inline bool pose(const std::vector<mesh::P>& rest, const std::vector<rig::World>& restPose, const std::vector<rig::World>& cur,
                 std::vector<mesh::P>& out) {
    const size_t nb = std::min(restPose.size(), cur.size());
    if (nb == 0) return false;
    std::vector<float> c(nb), s(nb);
    for (size_t b = 0; b < nb; ++b) {
        const float d = cur[b].rot - restPose[b].rot;
        c[b] = std::cos(d);
        s[b] = std::sin(d);
    }
    out.resize(rest.size());
    for (size_t i = 0; i < rest.size(); ++i) {
        const mesh::P p = rest[i];
        size_t b1 = 0, b2 = 0;
        float d1 = 1e30f, d2 = 1e30f;
        for (size_t b = 0; b < nb; ++b) {
            const float d = distToSegment(p.x, p.y, restPose[b]);
            if (d < d1) { d2 = d1; b2 = b1; d1 = d; b1 = b; }
            else if (d < d2) { d2 = d; b2 = b; }
        }
        const float w1 = 1.f / (d1 * d1 + 4.f);
        const float w2 = (nb > 1 && d2 < 1e29f) ? 1.f / (d2 * d2 + 4.f) : 0.f;
        const float sum = w1 + w2;
        float x = 0.f, y = 0.f;
        const size_t bs[2] = {b1, b2};
        const float ws[2] = {w1 / sum, w2 / sum};
        for (int k = 0; k < 2; ++k) {
            if (ws[k] <= 0.f) continue;
            const size_t b = bs[k];
            const float dx = p.x - restPose[b].x0, dy = p.y - restPose[b].y0;
            x += ws[k] * (cur[b].x0 + dx * c[b] - dy * s[b]);
            y += ws[k] * (cur[b].y0 + dx * s[b] + dy * c[b]);
        }
        out[i] = {x, y};
    }
    return true;
}

}  // namespace studio::skin
