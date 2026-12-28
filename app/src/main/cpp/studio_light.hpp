// A luz dos cenários 3D: materiais PBR (cor, metal, rugosidade, relevo, sombra dos cantos, brilho próprio), um sol e um estúdio à volta, que é o que os
// metais e as coisas polidas refletem. O estúdio são contas, não uma imagem. As mesmas contas em C++ (capas, e quando não há GPU) e em GLSL: mexer nas duas.
#pragma once
#include <algorithm>
#include <cmath>

#include "studio_world.hpp"

namespace studio::light {

using world::Vec;
constexpr float kSun[3] = {0.4494f, 0.7990f, 0.3995f};
constexpr float kLow[3] = {0.34f, 0.31f, 0.28f}, kHigh[3] = {0.52f, 0.56f, 0.62f}, kRay[3] = {0.64f, 0.61f, 0.56f};
constexpr float kLeft[3] = {-0.5495f, 0.5495f, 0.6294f}, kRight[3] = {0.7714f, 0.3600f, 0.5247f};  // dois painéis de luz
constexpr float kPolished = 0.07f;  // mais liso do que isto, o reflexo do sol era um ponto

inline float unit(float x) { return std::max(0.f, std::min(1.f, x)); }
/** O estúdio visto na direção [d], desfocado pela rugosidade: com 1 é a luz que chega de todo o lado. */
inline void around(Vec d, float rough, float out[3]) {
    const float k = 6.f * (1.f - rough) + 1.2f, s = 1.f - rough, p = 3.f + 40.f * s * s * s;
    float u = unit(0.5f + 0.5f * d.y * k);
    u = u * u * (3.f - 2.f * u);
    const float a = std::pow(std::max(0.f, d.x * kLeft[0] + d.y * kLeft[1] + d.z * kLeft[2]), p), b = std::pow(std::max(0.f, d.x * kRight[0] + d.y * kRight[1] + d.z * kRight[2]), p);
    const float panel = (0.02f + 0.06f * s) * (p + 2.f) * (a + 0.6f * b);
    for (int i = 0; i < 3; ++i) out[i] = (kLow[i] + (kHigh[i] - kLow[i]) * u) * (1.f + 0.7f * s) + panel;
}
/** A cor [c] (em luz) à luz do estúdio: [n] para fora, [e] para quem vê; [sunny]: quanto sol lá chega. */
inline void shade(float c[3], float metal, float rough, float corner, float sunny, Vec n, Vec e) {
    rough = std::max(kPolished, std::min(1.f, rough));
    const Vec sun{kSun[0], kSun[1], kSun[2]}, h = world::unit(sun + e);
    const float nl = std::max(0.f, world::dot(n, sun)), nv = std::max(1e-3f, world::dot(n, e)), nh = unit(world::dot(n, h)), hv = unit(world::dot(h, e));
    const float a = rough * rough, a2 = a * a, d = nh * nh * (a2 - 1.f) + 1.f, D = a2 / (d * d);  // sem o pi: a luz do sol já vem dividida por ele
    const float V = 0.5f / std::max(1e-4f, nl * std::sqrt(nv * nv * (1.f - a2) + a2) + nv * std::sqrt(nl * nl * (1.f - a2) + a2)), f = std::pow(1.f - hv, 5.f);
    const float r0 = 1.f - rough, q = std::min(r0 * r0, std::exp2(-9.28f * nv)) * r0 + 0.0425f - 0.0275f * rough, A = -1.04f * q + 1.04f - 0.572f * rough, B = 1.04f * q - 0.04f + 0.022f * rough;
    float soft[3], mirror[3];
    around(n, 1.f, soft);
    around(n * (2.f * world::dot(n, e)) - e, rough, mirror);
    for (int i = 0; i < 3; ++i) {
        const float f0 = 0.04f + (c[i] - 0.04f) * metal, body = c[i] * (1.f - metal);
        c[i] = body * (soft[i] * corner + kRay[i] * nl * sunny) + mirror[i] * (f0 * A + B) * corner + kRay[i] * nl * sunny * std::min(8.f, D * V) * (f0 + (1.f - f0) * f);
    }
}
/** Da luz para o que cabe no ecrã: as cores ficam como são, e só o que passa do branco se encolhe. */
inline void develop(float c[3]) {
    const float low = std::min({c[0], c[1], c[2]}), off = low < 0.08f ? low - 6.25f * low * low : 0.04f, start = 0.76f, room = 1.f - start;
    for (int i = 0; i < 3; ++i) c[i] -= off;
    const float peak = std::max({c[0], c[1], c[2]});
    if (peak < start) return;
    const float now = 1.f - room * room / (peak + room - start), g = 1.f - 1.f / (0.15f * (peak - now) + 1.f);
    for (int i = 0; i < 3; ++i) c[i] = c[i] * (now / peak) * (1.f - g) + now * g;
}
/** O relevo [bump] (de -1 a 1) sobre a normal [n], com [du] e [dv] a dizerem para onde cresce a imagem na superfície. */
inline Vec raised(Vec n, Vec du, Vec dv, const float bump[3]) {
    const float most = std::max(world::dot(du, du), world::dot(dv, dv));
    if (!(most > 0.f) || !std::isfinite(most)) return n;
    const float k = 1.f / std::sqrt(most);
    return world::unit(du * (k * bump[0]) - dv * (k * bump[1]) + n * bump[2]);  // na imagem, o verde aponta para cima, e ela cresce para baixo
}

/** As sombras do sol: o cenário visto dele, num quadrado de [kDark] pontos que apanha tudo. */
constexpr int kDark = 2048;
constexpr float kApart = 0.0022f;  // a folga para uma coisa não fazer sombra em si própria, em partes do cenário
inline world::Mat fromSun(Vec middle, float reach) {
    const Vec z{kSun[0], kSun[1], kSun[2]}, x = world::unit(world::cross({0, 1, 0}, z)), y = world::cross(z, x);
    const float k = 1.f / (reach * 1.02f);
    world::Mat m;
    m.m = {x.x * k, y.x * k, -z.x * k, 0, x.y * k, y.y * k, -z.y * k, 0, x.z * k, y.z * k, -z.z * k, 0, -world::dot(x, middle) * k, -world::dot(y, middle) * k, world::dot(z, middle) * k, 1};
    return m;
}

constexpr const char* kGlsl =
    "precision highp sampler2DShadow;\nconst vec3 kSun = vec3(0.4494, 0.7990, 0.3995), kLow = vec3(0.34, 0.31, 0.28), kHigh = vec3(0.52, 0.56, 0.62), kRay = vec3(0.64, 0.61, 0.56);\n"
    "float lit(sampler2DShadow dark, mat4 sun, vec3 p, vec3 n, float reach){\n"
    "  vec3 q = (sun * vec4(p + n*(0.0022*reach), 1.0)).xyz*0.5 + 0.5; if (any(lessThan(q, vec3(0.002))) || any(greaterThan(q, vec3(0.998)))) return 1.0;\n"
    "  q.z -= 0.0006; float s = 0.0; for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) s += texture(dark, vec3(q.xy + vec2(i, j)/2048.0, q.z)); return s/9.0; }\n"
    "vec3 around(vec3 d, float rough){\n"
    "  float s = 1.0 - rough, p = 3.0 + 40.0*s*s*s, u = clamp(0.5 + 0.5*d.y*(6.0*s + 1.2), 0.0, 1.0); u = u*u*(3.0 - 2.0*u);\n"
    "  float a = pow(max(1e-6, dot(d, vec3(-0.5495, 0.5495, 0.6294))), p), b = pow(max(1e-6, dot(d, vec3(0.7714, 0.3600, 0.5247))), p);\n"
    "  return mix(kLow, kHigh, u)*(1.0 + 0.7*s) + (0.02 + 0.06*s)*(p + 2.0)*(a + 0.6*b); }\n"
    "vec3 shade(vec3 c, float metal, float rough, float corner, float sunny, vec3 n, vec3 e){\n"
    "  rough = clamp(rough, 0.07, 1.0); vec3 h = normalize(kSun + e);\n"
    "  float nl = max(0.0, dot(n, kSun)), nv = max(1e-3, dot(n, e)), nh = clamp(dot(n, h), 0.0, 1.0), hv = clamp(dot(h, e), 0.0, 1.0);\n"
    "  float a = rough*rough, a2 = a*a, d = nh*nh*(a2 - 1.0) + 1.0, D = a2/(d*d);\n"
    "  float V = 0.5/max(1e-4, nl*sqrt(nv*nv*(1.0 - a2) + a2) + nv*sqrt(nl*nl*(1.0 - a2) + a2)), g = 1.0 - hv, f = g*g*g*g*g;\n"
    "  float r0 = 1.0 - rough, q = min(r0*r0, exp2(-9.28*nv))*r0 + 0.0425 - 0.0275*rough, A = -1.04*q + 1.04 - 0.572*rough, B = 1.04*q - 0.04 + 0.022*rough;\n"
    "  vec3 f0 = mix(vec3(0.04), c, metal), ray = kRay*nl*sunny;\n"
    "  return c*(1.0 - metal)*(around(n, 1.0)*corner + ray) + around(n*(2.0*dot(n, e)) - e, rough)*(f0*A + B)*corner + ray*min(8.0, D*V)*(f0 + (1.0 - f0)*f); }\n"
    "vec3 develop(vec3 c){\n"
    "  float low = min(c.r, min(c.g, c.b)); c -= low < 0.08 ? low - 6.25*low*low : 0.04; float peak = max(c.r, max(c.g, c.b)); if (peak < 0.76) return c;\n"
    "  float now = 1.0 - 0.0576/(peak - 0.52), g = 1.0 - 1.0/(0.15*(peak - now) + 1.0); return mix(c*(now/peak), vec3(now), g); }\n"
    // sem tangentes no ficheiro: tiram-se do que muda de um píxel para o outro
    "vec3 raised(vec3 n, vec3 p, vec2 t, vec3 bump){\n"
    "  vec3 x = dFdx(p), y = dFdy(p); vec2 a = dFdx(t), b = dFdy(t); vec3 u = cross(y, n), v = cross(n, x); float s = dot(n, cross(x, y)) < 0.0 ? -1.0 : 1.0;\n"
    "  vec3 du = (u*a.x + v*b.x)*s, dv = (u*a.y + v*b.y)*s; float most = max(dot(du, du), dot(dv, dv)); if (!(most > 0.0)) return n;\n"
    "  float k = inversesqrt(most); return normalize(du*(k*bump.x) - dv*(k*bump.y) + n*bump.z); }\n";

}  // namespace studio::light
