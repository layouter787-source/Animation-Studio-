// A luz dos cenários 3D: materiais PBR (cor, metal, rugosidade, relevo, sombra dos cantos, brilho próprio), um sol e um estúdio à volta, que é o que os
// metais e as coisas polidas refletem. O estúdio são contas, não uma imagem. As mesmas contas em C++ (capas, e quando não há GPU) e em GLSL: mexer nas duas.
#pragma once
#include <algorithm>
#include <cmath>

#include "studio_world.hpp"

namespace studio::light {

using world::Vec;
/** Um ambiente: o sol (de onde vem e a cor), a luz de baixo e a de cima, dois painéis que se veem nos reflexos, e o céu. */
struct Mood {
    const char* name;
    float sun[3], low[3], high[3], ray[3], left[3], right[3], leftInk[3], rightInk[3];
    float top[3], edge[3], floor[3];       // o céu: lá em cima, no horizonte e abaixo dele
    float disc, stars, clouds, mist;       // quanto se veem o sol, as estrelas e as nuvens, e quanto o longe se perde no horizonte
};
constexpr int kMoods = 5;
inline const Mood& mood(int i) {
    static const Mood all[kMoods] = {
        {"Estúdio", {0.4494f, 0.7990f, 0.3995f}, {0.34f, 0.31f, 0.28f}, {0.52f, 0.56f, 0.62f}, {0.64f, 0.61f, 0.56f}, {-0.5495f, 0.5495f, 0.6294f}, {0.7714f, 0.3600f, 0.5247f}, {1, 1, 1}, {1, 1, 1},
         {0.12f, 0.13f, 0.15f}, {0.46f, 0.48f, 0.52f}, {0.20f, 0.21f, 0.23f}, 0, 0, 0, 0.25f},
        {"Dia", {0.4575f, 0.7424f, 0.4893f}, {0.27f, 0.25f, 0.21f}, {0.42f, 0.55f, 0.76f}, {1.16f, 1.06f, 0.88f}, {0.4575f, 0.7424f, 0.4893f}, {-0.7714f, 0.3600f, 0.5247f}, {1.5f, 1.4f, 1.2f}, {0.5f, 0.7f, 1.1f},
         {0.11f, 0.29f, 0.66f}, {0.62f, 0.76f, 0.90f}, {0.34f, 0.33f, 0.30f}, 1, 0, 1, 0.5f},
        {"Pôr do sol", {0.6911f, 0.2765f, 0.6678f}, {0.17f, 0.11f, 0.11f}, {0.24f, 0.23f, 0.40f}, {1.55f, 0.74f, 0.32f}, {0.6911f, 0.2765f, 0.6678f}, {-0.7714f, 0.3600f, -0.5247f}, {2.6f, 1.2f, 0.45f}, {0.35f, 0.38f, 0.95f},
         {0.08f, 0.11f, 0.30f}, {1.00f, 0.42f, 0.16f}, {0.14f, 0.08f, 0.09f}, 1.4f, 0.15f, 1, 0.8f},
        {"Noite", {-0.4575f, 0.7424f, 0.4893f}, {0.030f, 0.034f, 0.052f}, {0.065f, 0.095f, 0.18f}, {0.34f, 0.43f, 0.66f}, {-0.4575f, 0.7424f, 0.4893f}, {0.7714f, 0.3600f, -0.5247f}, {0.7f, 0.9f, 1.4f}, {0.25f, 0.35f, 0.75f},
         {0.006f, 0.010f, 0.030f}, {0.055f, 0.085f, 0.17f}, {0.010f, 0.012f, 0.020f}, 0.5f, 1, 0.6f, 0.7f},
        {"Néon", {-0.2822f, 0.9407f, 0.1881f}, {0.055f, 0.030f, 0.085f}, {0.060f, 0.070f, 0.17f}, {0.24f, 0.20f, 0.42f}, {-0.8165f, 0.4082f, 0.4082f}, {0.8165f, 0.4082f, 0.4082f}, {5.0f, 0.55f, 3.2f}, {0.35f, 2.9f, 5.0f},
         {0.012f, 0.008f, 0.045f}, {0.42f, 0.07f, 0.38f}, {0.025f, 0.010f, 0.045f}, 0, 0.5f, 0.35f, 0.9f},
    };
    return all[i >= 0 && i < kMoods ? i : 0];
}
constexpr float kPolished = 0.07f;  // mais liso do que isto, o reflexo do sol era um ponto

/** Quanto se vê de um fumo onde ele olha [n] para quem está em [e], e a imagem dele diz [k]: na beira, nada. */
inline float veil(Vec n, Vec e, float k) { const float d = std::fabs(world::dot(n, e)); return d * d * (0.25f + 0.75f * k); }
inline float unit(float x) { return std::max(0.f, std::min(1.f, x)); }
/** O estúdio visto na direção [d], desfocado pela rugosidade: com 1 é a luz que chega de todo o lado. */
inline void around(const Mood& m, Vec d, float rough, float out[3]) {
    const float k = 6.f * (1.f - rough) + 1.2f, s = 1.f - rough, p = 3.f + 40.f * s * s * s;
    float u = unit(0.5f + 0.5f * d.y * k);
    u = u * u * (3.f - 2.f * u);
    const float a = std::pow(std::max(0.f, d.x * m.left[0] + d.y * m.left[1] + d.z * m.left[2]), p), b = std::pow(std::max(0.f, d.x * m.right[0] + d.y * m.right[1] + d.z * m.right[2]), p);
    const float panel = (0.02f + 0.06f * s) * (p + 2.f);
    for (int i = 0; i < 3; ++i) out[i] = (m.low[i] + (m.high[i] - m.low[i]) * u) * (1.f + 0.7f * s) + panel * (a * m.leftInk[i] + 0.6f * b * m.rightInk[i]);
}
/** A cor [c] (em luz) à luz do estúdio: [n] para fora, [e] para quem vê; [sunny]: quanto sol lá chega. */
inline void shade(const Mood& m, float c[3], float metal, float rough, float corner, float sunny, Vec n, Vec e) {
    rough = std::max(kPolished, std::min(1.f, rough));
    const Vec sun{m.sun[0], m.sun[1], m.sun[2]}, h = world::unit(sun + e);
    const float nl = std::max(0.f, world::dot(n, sun)), nv = std::max(1e-3f, world::dot(n, e)), nh = unit(world::dot(n, h)), hv = unit(world::dot(h, e));
    const float a = rough * rough, a2 = a * a, d = nh * nh * (a2 - 1.f) + 1.f, D = a2 / (d * d);  // sem o pi: a luz do sol já vem dividida por ele
    const float V = 0.5f / std::max(1e-4f, nl * std::sqrt(nv * nv * (1.f - a2) + a2) + nv * std::sqrt(nl * nl * (1.f - a2) + a2)), f = std::pow(1.f - hv, 5.f);
    const float r0 = 1.f - rough, q = std::min(r0 * r0, std::exp2(-9.28f * nv)) * r0 + 0.0425f - 0.0275f * rough, A = -1.04f * q + 1.04f - 0.572f * rough, B = 1.04f * q - 0.04f + 0.022f * rough;
    float soft[3], mirror[3];
    around(m, n, 1.f, soft);
    around(m, n * (2.f * world::dot(n, e)) - e, rough, mirror);
    for (int i = 0; i < 3; ++i) {
        const float f0 = 0.04f + (c[i] - 0.04f) * metal, body = c[i] * (1.f - metal);
        c[i] = body * (soft[i] * corner + m.ray[i] * nl * sunny) + mirror[i] * (f0 * A + B) * corner + m.ray[i] * nl * sunny * std::min(8.f, D * V) * (f0 + (1.f - f0) * f);
    }
}
/** Uma coisa com luz própria a iluminar as outras: onde está, o quadrado do tamanho dela, e a cor já com a força. */
struct Lamp { Vec at; float wide = 0; float ink[3] = {0, 0, 0}; };
constexpr int kLamps = 8;
constexpr float kGlowing = 5.f;  // quanto mais do que devia: ao lado do sol, uma lâmpada a sério nem se notava
/** O que as [many] lâmpadas dão a um ponto [p] de cor [c]. */
inline void lamps(const Lamp* all, int many, const float c[3], float metal, float rough, Vec p, Vec n, Vec e, float out[3]) {
    rough = std::max(0.12f, std::min(1.f, rough));
    const float a = rough * rough, a2 = a * a;
    for (int k = 0; k < many; ++k) {
        const Vec to = all[k].at - p;
        const float far = world::dot(to, to), nl = world::dot(n, to) / std::sqrt(std::max(1e-9f, far));
        if (nl <= 0.f) continue;
        const Vec h = world::unit(world::unit(to) + e);
        const float nh = unit(world::dot(n, h)), d = nh * nh * (a2 - 1.f) + 1.f, D = std::min(12.f, a2 / (d * d)) * (0.25f + 0.25f / std::max(0.1f, unit(world::dot(h, e))));
        for (int i = 0; i < 3; ++i) out[i] += all[k].ink[i] / (far + all[k].wide) * nl * (c[i] * (1.f - metal) + (0.04f + (c[i] - 0.04f) * metal) * D);
    }
}
/** O céu na direção [d], sem as nuvens nem as estrelas, que só a placa gráfica pinta. */
inline void sky(const Mood& m, Vec d, float out[3]) {
    const float up = std::sqrt(unit(d.y)), under = unit(-d.y * 5.f), s = std::max(0.f, d.x * m.sun[0] + d.y * m.sun[1] + d.z * m.sun[2]), halo = m.disc * (0.35f * std::pow(s, 6.f) + 0.9f * std::pow(s, 90.f)) * (1.f - under);
    for (int i = 0; i < 3; ++i) { out[i] = d.y > 0.f ? m.edge[i] + (m.top[i] - m.edge[i]) * up : m.edge[i] + (m.floor[i] - m.edge[i]) * under; out[i] += 0.45f * m.ray[i] * halo; }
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
/** Vê do sol o que está à volta de [middle], até [reach]; com [deep], conta também o que faz sombra de mais longe, até essa distância. */
inline world::Mat fromSun(const Mood& of, Vec middle, float reach, float deep = 0.f) {
    const Vec z{of.sun[0], of.sun[1], of.sun[2]}, x = world::unit(world::cross({0, 1, 0}, z)), y = world::cross(z, x);
    const float k = 1.f / (reach * 1.02f), q = deep > reach ? 1.f / (deep * 1.02f) : k;
    world::Mat m;
    m.m = {x.x * k, y.x * k, -z.x * q, 0, x.y * k, y.y * k, -z.y * q, 0, x.z * k, y.z * k, -z.z * q, 0, -world::dot(x, middle) * k, -world::dot(y, middle) * k, world::dot(z, middle) * q, 1};
    return m;
}

constexpr const char* kGlsl =
    "precision highp sampler2DShadow;\nuniform vec3 mood[8];\n#define kSun mood[0]\n#define kLow mood[1]\n#define kHigh mood[2]\n#define kRay mood[3]\n"
    "uniform int many; uniform vec4 lampAt[8]; uniform vec3 lampInk[8];\n"
    "float lit(sampler2DShadow dark, mat4 sun, vec3 p, vec3 n, float reach){\n"
    "  vec3 q = (sun * vec4(p + n*(0.0022*reach), 1.0)).xyz*0.5 + 0.5; if (any(lessThan(q, vec3(0.002))) || any(greaterThan(q, vec3(0.998)))) return 1.0;\n"
    "  q.z -= 0.0006; float s = 0.0; for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) s += texture(dark, vec3(q.xy + vec2(i, j)/2048.0, q.z)); return s/9.0; }\n"
    "vec3 around(vec3 d, float rough){\n"
    "  float s = 1.0 - rough, p = 3.0 + 40.0*s*s*s, u = clamp(0.5 + 0.5*d.y*(6.0*s + 1.2), 0.0, 1.0); u = u*u*(3.0 - 2.0*u);\n"
    "  float a = pow(max(1e-6, dot(d, mood[4])), p), b = pow(max(1e-6, dot(d, mood[5])), p);\n"
    "  return mix(kLow, kHigh, u)*(1.0 + 0.7*s) + (0.02 + 0.06*s)*(p + 2.0)*(a*mood[6] + 0.6*b*mood[7]); }\n"
    "vec3 shade(vec3 c, float metal, float rough, float corner, float sunny, vec3 n, vec3 e){\n"
    "  rough = clamp(rough, 0.07, 1.0); vec3 h = normalize(kSun + e);\n"
    "  float nl = max(0.0, dot(n, kSun)), nv = max(1e-3, dot(n, e)), nh = clamp(dot(n, h), 0.0, 1.0), hv = clamp(dot(h, e), 0.0, 1.0);\n"
    "  float a = rough*rough, a2 = a*a, d = nh*nh*(a2 - 1.0) + 1.0, D = a2/(d*d);\n"
    "  float V = 0.5/max(1e-4, nl*sqrt(nv*nv*(1.0 - a2) + a2) + nv*sqrt(nl*nl*(1.0 - a2) + a2)), g = 1.0 - hv, f = g*g*g*g*g;\n"
    "  float r0 = 1.0 - rough, q = min(r0*r0, exp2(-9.28*nv))*r0 + 0.0425 - 0.0275*rough, A = -1.04*q + 1.04 - 0.572*rough, B = 1.04*q - 0.04 + 0.022*rough;\n"
    "  vec3 f0 = mix(vec3(0.04), c, metal), ray = kRay*nl*sunny;\n"
    "  return c*(1.0 - metal)*(around(n, 1.0)*corner + ray) + around(n*(2.0*dot(n, e)) - e, rough)*(f0*A + B)*corner + ray*min(8.0, D*V)*(f0 + (1.0 - f0)*f); }\n"
    "vec3 lamps(vec3 c, float metal, float rough, vec3 p, vec3 n, vec3 e){\n"
    "  vec3 o = vec3(0.0), f0 = mix(vec3(0.04), c, metal); rough = clamp(rough, 0.12, 1.0); float a = rough*rough, a2 = a*a;\n"
    "  for (int k = 0; k < many; ++k) { vec3 to = lampAt[k].xyz - p; float far = dot(to, to), nl = dot(n, to)*inversesqrt(max(1e-9, far)); if (nl <= 0.0) continue;\n"
    "    vec3 h = normalize(normalize(to) + e); float nh = clamp(dot(n, h), 0.0, 1.0), d = nh*nh*(a2 - 1.0) + 1.0, D = min(12.0, a2/(d*d))*(0.25 + 0.25/max(0.1, clamp(dot(h, e), 0.0, 1.0)));\n"
    "    o += lampInk[k]/(far + lampAt[k].w)*nl*(c*(1.0 - metal) + f0*D); } return o; }\n"
    "vec3 develop(vec3 c){\n"
    "  float low = min(c.r, min(c.g, c.b)); c -= low < 0.08 ? low - 6.25*low*low : 0.04; float peak = max(c.r, max(c.g, c.b)); if (peak < 0.76) return c;\n"
    "  float now = 1.0 - 0.0576/(peak - 0.52), g = 1.0 - 1.0/(0.15*(peak - now) + 1.0); return mix(c*(now/peak), vec3(now), g); }\n"
    // sem tangentes no ficheiro: tiram-se do que muda de um píxel para o outro
    "vec3 raised(vec3 n, vec3 p, vec2 t, vec3 bump){\n"
    "  vec3 x = dFdx(p), y = dFdy(p); vec2 a = dFdx(t), b = dFdy(t); vec3 u = cross(y, n), v = cross(n, x); float s = dot(n, cross(x, y)) < 0.0 ? -1.0 : 1.0;\n"
    "  vec3 du = (u*a.x + v*b.x)*s, dv = (u*a.y + v*b.y)*s; float most = max(dot(du, du), dot(dv, dv)); if (!(most > 0.0)) return n;\n"
    "  float k = inversesqrt(most); return normalize(du*(k*bump.x) - dv*(k*bump.y) + n*bump.z); }\n";

/** O céu na placa: o mesmo de [sky], e por cima as nuvens e as estrelas. */
constexpr const char* kSky =
    "in vec3 d; uniform vec3 heaven[3]; uniform vec4 seen; out vec4 o;\n"
    "float dice(vec3 p){ p = fract(p*vec3(0.1031, 0.1030, 0.0973)); p += dot(p, p.yzx + 33.33); return fract((p.x + p.y)*p.z); }\n"
    "float soft(vec2 p){ vec2 i = floor(p), f = p - i; f = f*f*(3.0 - 2.0*f); vec3 a = vec3(i, 7.0); return mix(mix(dice(a), dice(a + vec3(1, 0, 0)), f.x), mix(dice(a + vec3(0, 1, 0)), dice(a + vec3(1, 1, 0)), f.x), f.y); }\n"
    "float heap(vec2 p){ float s = 0.0, k = 0.5; for (int i = 0; i < 5; ++i) { s += k*soft(p); p = mat2(1.6, 1.2, -1.2, 1.6)*p; k *= 0.5; } return s; }\n"
    "vec3 shown(vec3 v){ v = clamp(v, 0.0, 1.0); return mix(v * 12.92, 1.055 * pow(max(v, vec3(1e-6)), vec3(1.0/2.4)) - 0.055, step(0.0031308, v)); }\n"
    "void main(){ vec3 e = normalize(d); float under = clamp(-e.y*5.0, 0.0, 1.0), s = max(dot(e, kSun), 0.0);\n"
    "  vec3 c = e.y > 0.0 ? mix(heaven[1], heaven[0], sqrt(e.y)) : mix(heaven[1], heaven[2], under);\n"
    "  if (seen.y > 0.0 && e.y > 0.0) { vec3 q = e*140.0, i = floor(q), f = fract(q) - 0.5; float r = dice(i); if (r > 0.985) c += seen.y*smoothstep(0.34, 0.0, length(f))*(r - 0.985)*66.0*smoothstep(0.0, 0.25, e.y); }\n"
    "  c += 0.45*kRay*seen.x*(0.35*pow(s, 6.0) + 0.9*pow(s, 90.0))*(1.0 - under); c += kRay*seen.x*5.0*smoothstep(0.9994, 0.9997, s);\n"
    "  if (seen.z > 0.0 && e.y > 0.015) { vec2 p = e.xz/(e.y + 0.18)*1.3 + seen.w*0.012; float h = heap(p), more = heap(p + kSun.xz*0.16);\n"
    "    float a = smoothstep(0.46, 0.74, h)*seen.z*smoothstep(0.015, 0.22, e.y); vec3 w = mix(kLow + kHigh*0.45, kHigh*0.55 + kRay*(0.75 + 1.2*pow(s, 5.0)*seen.x), clamp(0.5 + (h - more)*4.5, 0.0, 1.0)); c = mix(c, w, a*0.88); }\n"
    "  o = vec4(shown(develop(c)) + (dice(vec3(gl_FragCoord.xy, 3.0)) - 0.5)/255.0, 1.0); }\n";

}  // namespace studio::light
