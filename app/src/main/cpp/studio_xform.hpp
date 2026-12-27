// Transformação da vista: ecrã = deslocamento + escala * R(ângulo) * folha. É com ela que os desenhos se pintam
// diretamente à resolução do ecrã (vetor), em vez de se esticar uma imagem da folha.
#pragma once
#include <cmath>
#include <vector>

namespace studio {

struct Xform {
    float scale = 1.f, angle = 0.f, ox = 0.f, oy = 0.f;
    bool flip = false;  // espelhado (x troca de sinal antes de rodar); a vista nunca o é, um desenho mexido com o laço pode ser

    bool operator==(const Xform& o) const { return scale == o.scale && angle == o.angle && ox == o.ox && oy == o.oy && flip == o.flip; }
    bool operator!=(const Xform& o) const { return !(*this == o); }

    void apply(float x, float y, float* sx, float* sy) const {
        const float c = std::cos(angle) * scale, s = std::sin(angle) * scale;
        if (flip) x = -x;
        *sx = ox + c * x - s * y;
        *sy = oy + s * x + c * y;
    }
    void invert(float x, float y, float* cx, float* cy) const {
        const float dx = (x - ox) / scale, dy = (y - oy) / scale;
        const float c = std::cos(angle), s = std::sin(angle);
        *cx = flip ? -(c * dx + s * dy) : c * dx + s * dy;
        *cy = -s * dx + c * dy;
    }
    /** x' = m[0]*x + m[2]*y + ox ; y' = m[1]*x + m[3]*y + oy. */
    void linear(float m[4]) const {
        const float c = std::cos(angle) * scale, s = std::sin(angle) * scale, f = flip ? -1.f : 1.f;
        m[0] = f * c; m[1] = f * s; m[2] = -s; m[3] = c;
    }
    /** O contrário de [linear]: do ecrã (já sem ox, oy) para a folha, com a mesma arrumação. */
    void inverseLinear(float m[4]) const {
        const float c = std::cos(angle) / scale, s = std::sin(angle) / scale, f = flip ? -1.f : 1.f;
        m[0] = f * c; m[1] = -s; m[2] = f * s; m[3] = c;
    }
    /** Primeiro [in], depois esta. */
    Xform after(const Xform& in) const {
        Xform o;
        o.scale = scale * in.scale;
        o.angle = std::remainder(angle + (flip ? -in.angle : in.angle), 6.2831853f);
        o.flip = flip != in.flip;
        apply(in.ox, in.oy, &o.ox, &o.oy);
        return o;
    }
    Xform inverse() const {
        Xform o;
        o.scale = 1.f / scale;
        o.angle = flip ? angle : -angle;
        o.flip = flip;
        invert(0.f, 0.f, &o.ox, &o.oy);
        return o;
    }
    bool identity() const { return *this == Xform{}; }
    static Xform shift(float dx, float dy) { Xform o; o.ox = dx; o.oy = dy; return o; }
    /** Aumenta, roda e espelha sem tirar o ponto (cx, cy) do sítio. */
    static Xform around(float cx, float cy, float scale, float angle, bool flip = false) {
        Xform o;
        o.scale = scale; o.angle = angle; o.flip = flip;
        float x, y;
        o.apply(cx, cy, &x, &y);
        o.ox = cx - x; o.oy = cy - y;
        return o;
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
                const float a = flip ? -x : x, b = y;
                x = ox + c * a - s * b;
                y = oy + s * a + c * b;
            }
            k += 1 + 2 * n;
        }
    }
};

}  // namespace studio
