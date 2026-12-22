// Transformação da vista: ecrã = deslocamento + escala * R(ângulo) * folha. É com ela que os desenhos se pintam
// diretamente à resolução do ecrã (vetor), em vez de se esticar uma imagem da folha.
#pragma once
#include <cmath>
#include <vector>

namespace studio {

struct Xform {
    float scale = 1.f, angle = 0.f, ox = 0.f, oy = 0.f;

    bool operator==(const Xform& o) const { return scale == o.scale && angle == o.angle && ox == o.ox && oy == o.oy; }
    bool operator!=(const Xform& o) const { return !(*this == o); }

    void apply(float x, float y, float* sx, float* sy) const {
        const float c = std::cos(angle) * scale, s = std::sin(angle) * scale;
        *sx = ox + c * x - s * y;
        *sy = oy + s * x + c * y;
    }
    void invert(float x, float y, float* cx, float* cy) const {
        const float dx = (x - ox) / scale, dy = (y - oy) / scale;
        const float c = std::cos(angle), s = std::sin(angle);
        *cx = c * dx + s * dy;
        *cy = -s * dx + c * dy;
    }
    /** Aplica a uma lista de polígonos [n, x0, y0, ...] (formato de studio_raster.hpp). */
    void applyPolys(std::vector<float>& p) const {
        const float c = std::cos(angle) * scale, s = std::sin(angle) * scale;
        for (size_t k = 0; k < p.size();) {
            const size_t n = static_cast<size_t>(p[k]);
            if (k + 1 + 2 * n > p.size()) break;
            for (size_t i = 0; i < n; ++i) {
                float& x = p[k + 1 + 2 * i];
                float& y = p[k + 2 + 2 * i];
                const float a = x, b = y;
                x = ox + c * a - s * b;
                y = oy + s * a + c * b;
            }
            k += 1 + 2 * n;
        }
    }
};

}  // namespace studio
