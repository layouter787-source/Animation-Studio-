// Miniaturas: reduz uma imagem RGBA por média de área (cada píxel pequeno é a média exata dos píxeis grandes que cobre),
// determinístico e sem filtros externos. Serve a timeline, a lista de projetos e as pré-visualizações.
#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>

namespace studio::dthumb {

/** Tamanho da miniatura que cabe em [maxW] x [maxH] mantendo a proporção de [w] x [h] (nunca amplia, mínimo 1x1). */
inline void fit(int w, int h, int maxW, int maxH, int* tw, int* th) {
    if (w < 1 || h < 1 || maxW < 1 || maxH < 1) { *tw = *th = 1; return; }
    const double s = std::min(1.0, std::min(static_cast<double>(maxW) / w, static_cast<double>(maxH) / h));
    *tw = std::max(1, static_cast<int>(w * s + 0.5));
    *th = std::max(1, static_cast<int>(h * s + 0.5));
    *tw = std::min(*tw, maxW);
    *th = std::min(*th, maxH);
}

/** Média de área de [src] (RGBA, w x h) para [dst] (RGBA, tw x th). Funciona também a ampliar (cada pequeno píxel cobre menos de um grande). */
inline void downscale(const uint8_t* src, int w, int h, uint8_t* dst, int tw, int th) {
    if (w < 1 || h < 1 || tw < 1 || th < 1) return;
    // Coordenadas fixas (16.16) das fronteiras de cada píxel pequeno no espaço grande.
    std::vector<uint32_t> xs(static_cast<size_t>(tw) + 1), ys(static_cast<size_t>(th) + 1);
    for (int i = 0; i <= tw; ++i) xs[static_cast<size_t>(i)] = static_cast<uint32_t>((static_cast<uint64_t>(i) * w << 16) / tw);
    for (int j = 0; j <= th; ++j) ys[static_cast<size_t>(j)] = static_cast<uint32_t>((static_cast<uint64_t>(j) * h << 16) / th);
    for (int j = 0; j < th; ++j) {
        const uint32_t y0 = ys[static_cast<size_t>(j)], y1 = ys[static_cast<size_t>(j) + 1];
        for (int i = 0; i < tw; ++i) {
            const uint32_t x0 = xs[static_cast<size_t>(i)], x1 = xs[static_cast<size_t>(i) + 1];
            uint64_t acc[4] = {0, 0, 0, 0}, wsum = 0;
            for (uint32_t y = y0 >> 16; y <= std::min<uint32_t>((y1 - 1) >> 16, static_cast<uint32_t>(h - 1)); ++y) {
                const uint32_t ya = std::max(y0, y << 16), yb = std::min(y1, (y + 1) << 16);
                if (yb <= ya) continue;
                for (uint32_t x = x0 >> 16; x <= std::min<uint32_t>((x1 - 1) >> 16, static_cast<uint32_t>(w - 1)); ++x) {
                    const uint32_t xa = std::max(x0, x << 16), xb = std::min(x1, (x + 1) << 16);
                    if (xb <= xa) continue;
                    const uint64_t wt = static_cast<uint64_t>(xb - xa) * (yb - ya);
                    const uint8_t* p = src + (static_cast<size_t>(y) * w + x) * 4;
                    for (int c = 0; c < 4; ++c) acc[c] += wt * p[c];
                    wsum += wt;
                }
            }
            uint8_t* o = dst + (static_cast<size_t>(j) * tw + i) * 4;
            for (int c = 0; c < 4; ++c) o[c] = wsum ? static_cast<uint8_t>((acc[c] + wsum / 2) / wsum) : 0;
        }
    }
}

}  // namespace studio::dthumb
