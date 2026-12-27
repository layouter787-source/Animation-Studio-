// Transformação da vista: ecrã = deslocamento + escala * R(ângulo) * folha. É com ela que os desenhos se pintam
// diretamente à resolução do ecrã (vetor), em vez de se esticar uma imagem da folha.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

namespace studio {

/** Uma projeção do plano (3x3, linha a linha): leva retas a retas. Estica só para um lado, inclina ou dá perspetiva. */
struct Bend {
    float m[9] = {1.f, 0.f, 0.f, 0.f, 1.f, 0.f, 0.f, 0.f, 1.f};
    bool operator==(const Bend& o) const { return std::equal(m, m + 9, o.m); }
    void apply(float x, float y, float* sx, float* sy) const {
        const float z = std::max(1e-6f, m[6] * x + m[7] * y + m[8]);  // para lá do horizonte não há nada: fica muito longe
        const float u = (m[0] * x + m[1] * y + m[2]) / z, v = (m[3] * x + m[4] * y + m[5]) / z;
        *sx = std::max(-1e7f, std::min(1e7f, u));
        *sy = std::max(-1e7f, std::min(1e7f, v));
    }
    /** Primeiro [b], depois esta. */
    Bend after(const Bend& b) const {
        Bend o;
        for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) o.m[3 * r + c] = static_cast<float>(static_cast<double>(m[3 * r]) * b.m[c] + static_cast<double>(m[3 * r + 1]) * b.m[3 + c] + static_cast<double>(m[3 * r + 2]) * b.m[6 + c]);
        return o;
    }
    Bend inverse() const {
        const double a = m[0], b = m[1], c = m[2], d = m[3], e = m[4], f = m[5], g = m[6], h = m[7], i = m[8];
        const double det = a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g), k = det != 0. ? 1. / det : 0.;
        const double v[9] = {e * i - f * h, c * h - b * i, b * f - c * e, f * g - d * i, a * i - c * g, c * d - a * f, d * h - e * g, b * g - a * h, a * e - b * d};
        Bend o;
        for (int q = 0; q < 9; ++q) o.m[q] = static_cast<float>(v[q] * k);
        return o;
    }
};

struct Xform {
    float scale = 1.f, angle = 0.f, ox = 0.f, oy = 0.f;
    bool flip = false;  // espelhado (x troca de sinal antes de rodar); a vista nunca o é, um desenho mexido com o laço pode ser

    // Esticado ou em perspetiva: por cima de tudo o resto, onde ele o deixou. Quem pinta desenha primeiro como se não houvesse e só no fim leva
    // cada ponto ao seu sítio; por isso [scale], [angle] e [linear] não o contam.
    bool bent = false;
    Bend bend;

    bool operator==(const Xform& o) const { return scale == o.scale && angle == o.angle && ox == o.ox && oy == o.oy && flip == o.flip && bent == o.bent && (!bent || bend == o.bend); }
    bool operator!=(const Xform& o) const { return !(*this == o); }

    void apply(float x, float y, float* sx, float* sy) const {
        const float c = std::cos(angle) * scale, s = std::sin(angle) * scale;
        if (flip) x = -x;
        *sx = ox + c * x - s * y;
        *sy = oy + s * x + c * y;
        if (bent) bend.apply(*sx, *sy, sx, sy);
    }
    void invert(float x, float y, float* cx, float* cy) const {
        if (bent) bend.inverse().apply(x, y, &x, &y);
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
    /** Sem o [bend]. */
    Xform straight() const { Xform o = *this; o.bent = false; o.bend = Bend{}; return o; }
    /** Sem o [bend], como projeção. */
    Bend plain() const {
        float k[4];
        linear(k);
        Bend b;
        b.m[0] = k[0]; b.m[1] = k[2]; b.m[2] = ox; b.m[3] = k[1]; b.m[4] = k[3]; b.m[5] = oy;
        return b;
    }
    /** Quanto cresce, no máximo, uma coisa pequena que está em (x, y). */
    float growth(float x, float y) const {
        if (!bent) return scale;
        float ax, ay, bx, by, cx, cy;
        const float e = 0.5f;
        apply(x, y, &ax, &ay); apply(x + e, y, &bx, &by); apply(x, y + e, &cx, &cy);
        const float p = (bx - ax) / e, q = (cx - ax) / e, r = (by - ay) / e, t = (cy - ay) / e;
        const float sum = p * p + q * q + r * r + t * t, det = p * t - q * r;
        return std::sqrt(0.5f * (sum + std::sqrt(std::max(0.f, sum * sum - 4.f * det * det))));
    }
    /** Primeiro [in], depois esta. */
    Xform after(const Xform& in) const {
        Xform o;
        o.scale = scale * in.scale;
        o.angle = std::remainder(angle + (flip ? -in.angle : in.angle), 6.2831853f);
        o.flip = flip != in.flip;
        straight().apply(in.ox, in.oy, &o.ox, &o.oy);
        if (in.bent) { const Bend s = plain(); o.bend = s.after(in.bend).after(s.inverse()); o.bent = true; }
        if (bent) { o.bend = bend.after(o.bend); o.bent = true; }
        return o;
    }
    Xform inverse() const {
        Xform o;
        o.scale = 1.f / scale;
        o.angle = flip ? angle : -angle;
        o.flip = flip;
        straight().invert(0.f, 0.f, &o.ox, &o.oy);
        if (bent) { o.bend = o.plain().after(bend.inverse()).after(plain()); o.bent = true; }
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
    /** Estica [kx] para os lados e [ky] em altura, sem tirar (cx, cy) do sítio. */
    static Xform stretch(float cx, float cy, float kx, float ky) {
        Xform o = around(cx, cy, std::sqrt(kx * ky), 0.f);
        Bend whole;
        whole.m[0] = kx; whole.m[2] = cx - kx * cx; whole.m[4] = ky; whole.m[5] = cy - ky * cy;
        o.bend = whole.after(o.plain().inverse());
        o.bent = kx != ky;
        if (!o.bent) o.bend = Bend{};
        return o;
    }
    /** Leva os 4 cantos [from] aos cantos [to] (x, y seguidos, à volta). Os dois têm de ser convexos e dar a volta para o mesmo lado. */
    static Xform corners(const float from[8], const float to[8]) {
        const auto area = [](const float* q) { float a = 0.f; for (int i = 0; i < 4; ++i) { const int j = (i + 1) % 4; a += q[2 * i] * q[2 * j + 1] - q[2 * j] * q[2 * i + 1]; } return std::fabs(a); };
        float cx = 0.f, cy = 0.f;
        for (int i = 0; i < 4; ++i) { cx += from[2 * i] * 0.25f; cy += from[2 * i + 1] * 0.25f; }
        // o tamanho vai em [scale], para o detalhe com que se pinta ser o que se vê
        Xform o = around(cx, cy, std::sqrt(area(to) / std::max(1e-6f, area(from))), 0.f);
        o.bend = square(to).after(square(from).inverse()).after(o.plain().inverse());
        o.bent = true;
        return o;
    }
    /** Do quadrado (0,0) (1,0) (1,1) (0,1) para [q]. */
    static Bend square(const float q[8]) {
        const double x0 = q[0], y0 = q[1], x1 = q[2], y1 = q[3], x2 = q[4], y2 = q[5], x3 = q[6], y3 = q[7];
        const double dx1 = x1 - x2, dx2 = x3 - x2, dx3 = x0 - x1 + x2 - x3, dy1 = y1 - y2, dy2 = y3 - y2, dy3 = y0 - y1 + y2 - y3;
        const double det = dx1 * dy2 - dx2 * dy1, g = det != 0. ? (dx3 * dy2 - dx2 * dy3) / det : 0., h = det != 0. ? (dx1 * dy3 - dx3 * dy1) / det : 0.;
        Bend b;
        const double v[9] = {x1 - x0 + g * x1, x3 - x0 + h * x3, x0, y1 - y0 + g * y1, y3 - y0 + h * y3, y0, g, h, 1.};
        for (int i = 0; i < 9; ++i) b.m[i] = static_cast<float>(v[i]);
        return b;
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
                if (bent) bend.apply(x, y, &x, &y);
            }
            k += 1 + 2 * n;
        }
    }
};

}  // namespace studio
