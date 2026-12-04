// Rasterização do traço de carimbos procedurais numa só imagem (ver studio_stamps.hpp).
#pragma once
#include "studio_stamps.hpp"

namespace studio::stamps {

// ---- Rasterização do traço inteiro ---------------------------------------------------------------------------
// Imagem de alfa (branco com alfa, ARGB) que cobre todos os carimbos; o Kotlin pinta-a com a cor atual (tingimento SrcIn),
// por isso a cor escolhida vale sempre. Resolução limitada a [maxPixels] para o custo e a memória ficarem fixos.
struct Raster {
    int w = 0, h = 0;
    float x0 = 0, y0 = 0, scale = 1;
    std::vector<uint32_t> argb;
};

inline Raster raster(const float* pts, int count, const Params& p, int maskSize = 128, double maxPixels = 2.0e6) {
    Raster r;
    const std::vector<Placed> pl = place(pts, std::min(count, 6000), p);
    if (pl.empty()) return r;
    float minX = 1e30f, minY = 1e30f, maxX = -1e30f, maxY = -1e30f;
    for (const auto& s : pl) {
        const float e = s.size * 0.75f + 1.f;  // meia diagonal do carimbo (rotação livre)
        minX = std::min(minX, s.x - e); maxX = std::max(maxX, s.x + e);
        minY = std::min(minY, s.y - e); maxY = std::max(maxY, s.y + e);
    }
    const double area = static_cast<double>(maxX - minX) * (maxY - minY);
    if (!(area > 0)) return r;
    const float sc = area > maxPixels ? static_cast<float>(std::sqrt(maxPixels / area)) : 1.f;
    r.scale = sc; r.x0 = std::floor(minX); r.y0 = std::floor(minY);
    r.w = std::max(1, static_cast<int>(std::ceil((maxX - r.x0) * sc)));
    r.h = std::max(1, static_cast<int>(std::ceil((maxY - r.y0) * sc)));
    std::vector<float> acc(static_cast<size_t>(r.w) * r.h, 0.f);
    std::vector<uint8_t> masks[4];
    for (int v = 0; v < 4; ++v) masks[v] = generate(p.kind, maskSize, p.seed + static_cast<uint32_t>(v) * 131u);
    const int M = maskSize;
    auto sample = [&](const std::vector<uint8_t>& m, float u, float v) {  // u,v em [-1,1], bilinear
        const float fx = (u + 1.f) * 0.5f * M - 0.5f, fy = (1.f - v) * 0.5f * M - 0.5f;  // v para cima na máscara
        const int ix = static_cast<int>(std::floor(fx)), iy = static_cast<int>(std::floor(fy));
        const float tx = fx - ix, ty = fy - iy;
        auto at = [&](int x, int y) { return (x < 0 || y < 0 || x >= M || y >= M) ? 0.f : m[static_cast<size_t>(y) * M + x] / 255.f; };
        return (at(ix, iy) * (1 - tx) + at(ix + 1, iy) * tx) * (1 - ty) + (at(ix, iy + 1) * (1 - tx) + at(ix + 1, iy + 1) * tx) * ty;
    };
    for (const auto& s : pl) {
        const float half = s.size * 0.5f, cs = std::cos(s.rot), sn = std::sin(s.rot);
        const float e = half * 1.42f + 1.f;
        const int ix0 = std::max(0, static_cast<int>(std::floor((s.x - e - r.x0) * sc)));
        const int ix1 = std::min(r.w - 1, static_cast<int>(std::ceil((s.x + e - r.x0) * sc)));
        const int iy0 = std::max(0, static_cast<int>(std::floor((s.y - e - r.y0) * sc)));
        const int iy1 = std::min(r.h - 1, static_cast<int>(std::ceil((s.y + e - r.y0) * sc)));
        const auto& m = masks[s.variant & 3];
        for (int j = iy0; j <= iy1; ++j)
            for (int i = ix0; i <= ix1; ++i) {
                const float dx = (i + 0.5f) / sc + r.x0 - s.x, dy = (j + 0.5f) / sc + r.y0 - s.y;
                const float lx = dx * cs + dy * sn, ly = -dx * sn + dy * cs;  // inverso da rotação
                const float u = lx / half, v = -ly / half;
                if (u < -1.f || u > 1.f || v < -1.f || v > 1.f) continue;
                const float a = sample(m, u, v) * s.alpha;
                if (a <= 0.f) continue;
                float& d = acc[static_cast<size_t>(j) * r.w + i];
                d = d + a * (1.f - d);
            }
    }
    r.argb.resize(acc.size());
    for (size_t i = 0; i < acc.size(); ++i) {
        const uint32_t a = static_cast<uint32_t>(std::lround(std::clamp(acc[i], 0.f, 1.f) * 255.f));
        // píxel não pré-multiplicado, branco: o Kotlin tinge-o
        r.argb[i] = (a << 24) | 0x00FFFFFFu;
    }
    return r;
}

}  // namespace studio::stamps
