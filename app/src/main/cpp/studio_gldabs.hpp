// Pincéis com textura na GPU: lápis, óleo, aerógrafo, aguarela (toques redondos ou de cerdas), com o grão do papel.
//
// Um traço destes são centenas de toques que se acumulam. Cada toque é um quadrado que a GPU pinta numa página de cobertura do
// tamanho do ecrã (a' = a + (1 - a) * toque, a conta de studio_dabs.hpp); no fim a cobertura passa uma só vez pelos dentes do
// papel e entra no desenho com a cor do traço.
//  - Os toques calculam-se uma vez, nas unidades da folha: o zoom muda só a matriz, nunca o sítio nem o número de toques.
//  - O papel está preso à folha. A altura do papel interpola-se antes do corte, por isso ampliar mostra grão nítido, não quadrados.
//    Ao aproximar juntam-se fibras mais finas às mesmas manchas (como num papel visto de perto); a 100 % é o papel da CPU.
//  - Uma página guarda três traços (um por canal, 10 bits) e traços que não se tocam no ecrã partilham o canal.
// As páginas pintam-se antes do alvo com várias amostras: a GPU do telemóvel não o larga a meio para voltar a ele.
#pragma once
#include <GLES3/gl3.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "studio_glport.hpp"
#include "studio_blocks.hpp"
#include "studio_dabs.hpp"
#include "studio_glblocks.hpp"
#include "studio_glstroke.hpp"
#include "studio_grain.hpp"
#include "studio_stroke.hpp"

namespace studio::gl {

/** Um traço de toques pronto a desenhar: os seus toques na lista e a caixa que ocupa, na folha. */
struct DabStroke {
    int first = 0, count = 0;
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0, big = 0;  // caixa; diâmetro do maior toque
    int kind = 0, variant = 0;
    float hardness = 1.f, flow = 1.f, bristle = 0.f;
    dabs::detail::TipShape tip;
    int cells = 0, cellCount = 0;  // os quadradinhos da folha que ele toca (0 = usa-se a caixa inteira)
    float cellSide = 0.f;
};

/** Meia diagonal de um toque, em diâmetros. */
inline float reachOf(const dabs::detail::TipShape& t) { return 0.5f * (t.square ? std::sqrt(1.f + t.round * t.round) : 1.f); }

/** Os toques de um traço, nas unidades da folha. */
inline stroke::DabRecipe sheetDabs(const stroke::Spec& S, const std::vector<stroke::Pt>& pts) {
    if (!stroke::isDabs(S)) return {};
    std::vector<brush::P2> xy(pts.size());
    for (size_t i = 0; i < pts.size(); ++i) xy[i] = {pts[i].x, pts[i].y};
    return stroke::dabRecipe(S, xy, S.width, pts);
}

/** Junta os toques à lista [all] (dabs::kStride valores por toque). */
inline DabStroke append(std::vector<float>& all, const stroke::DabRecipe& r) {
    DabStroke s;
    s.first = static_cast<int>(all.size() / dabs::kStride);
    s.kind = r.kind;
    s.variant = r.variant;
    s.hardness = std::min(1.f, std::max(0.f, std::round(r.hardness * 20.f) / 20.f));  // os mesmos degraus da CPU
    s.bristle = std::min(1.f, std::max(0.f, std::round(r.bristle * 20.f) / 20.f));
    s.flow = r.flow;
    s.tip = r.tip;
    const float reach = reachOf(r.tip);
    s.x0 = s.y0 = 1e30f;
    s.x1 = s.y1 = -1e30f;
    for (size_t i = 0; i + dabs::kStride <= r.dabs.size(); i += dabs::kStride) {
        const float* d = &r.dabs[i];
        if (!std::isfinite(d[0]) || !std::isfinite(d[1]) || !std::isfinite(d[2]) || d[2] <= 0.f) continue;
        all.insert(all.end(), d, d + dabs::kStride);
        const float h = d[2] * reach;
        s.big = std::max(s.big, d[2]);
        s.x0 = std::min(s.x0, d[0] - h); s.x1 = std::max(s.x1, d[0] + h);
        s.y0 = std::min(s.y0, d[1] - h); s.y1 = std::max(s.y1, d[1] + h);
        ++s.count;
    }
    return s;
}

/** Mede de novo a caixa de [s], só com os toques que tem agora. */
inline void fit(const std::vector<float>& all, DabStroke* s) {
    const float reach = reachOf(s->tip);
    s->x0 = s->y0 = 1e30f;
    s->x1 = s->y1 = -1e30f;
    for (int i = s->first; i < s->first + s->count; ++i) {
        const float* d = &all[static_cast<size_t>(i) * dabs::kStride];
        const float h = d[2] * reach;
        s->x0 = std::min(s->x0, d[0] - h); s->x1 = std::max(s->x1, d[0] + h);
        s->y0 = std::min(s->y0, d[1] - h); s->y1 = std::max(s->y1, d[1] + h);
    }
}

/** Os toques de um desenho na memória da GPU. */
struct DabBuffer {
    GLuint vao = 0;
    Growing data;
    size_t count() const { return data.used / (dabs::kStride * sizeof(float)); }
    /** Troca tudo por estes. */
    void upload(const std::vector<float>& all) { upload(all.data(), all.size()); }
    void upload(const float* v, size_t n) { data.restart(); add(v, n); }
    /** Junta estes ao fim. */
    void add(const float* v, size_t n) {
        if (!vao) glGenVertexArrays(1, &vao);
        data.add(v, n * sizeof(float));
    }
    void copy(const DabBuffer& o) { data.copy(o.data); if (data.used && !vao) glGenVertexArrays(1, &vao); }
    void release() {
        if (vao) glDeleteVertexArrays(1, &vao);
        vao = 0;
        data.release();
    }
};

/** Retângulo do ecrã, em píxeis: [x0, x1) x [y0, y1). */
struct Box {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool empty() const { return x1 <= x0 || y1 <= y0; }
    bool touches(const Box& o) const { return x0 < o.x1 && o.x0 < x1 && y0 < o.y1 && o.y0 < y1; }
};

inline Box join(const Box& a, const Box& b) {
    if (a.empty()) return b;
    if (b.empty()) return a;
    return {std::min(a.x0, b.x0), std::min(a.y0, b.y0), std::max(a.x1, b.x1), std::max(a.y1, b.y1)};
}

inline Box screenBox(const DabStroke& s, const Xform& X, int w, int h) {
    if (s.count <= 0) return {};
    float lx = 1e30f, ly = 1e30f, hx = -1e30f, hy = -1e30f;
    for (int i = 0; i < 4; ++i) {
        float x, y;
        X.apply(i & 1 ? s.x1 : s.x0, i & 2 ? s.y1 : s.y0, &x, &y);
        lx = std::min(lx, x); hx = std::max(hx, x);
        ly = std::min(ly, y); hy = std::max(hy, y);
    }
    // limita antes de passar a inteiros: com muito zoom os valores são enormes
    const float W = static_cast<float>(w), H = static_cast<float>(h);
    auto in = [](float v, float hi) { return static_cast<int>(std::min(hi, std::max(0.f, v))); };
    const float rim = X.bent ? 6.f : 1.f;  // a borda suave também estica
    return {in(std::floor(lx) - rim, W), in(std::floor(ly) - rim, H), in(std::ceil(hx) + rim, W), in(std::ceil(hy) + rim, H)};
}

/** Lugar de um traço nas páginas de cobertura. */
struct Slot {
    int page = -1, channel = 0;
    Box box;
    bool pair = false;  // o canal seguinte leva o tom
};

/** Reparte os traços pelos canais das páginas (só contas, sem GL). */
class Slots {
public:
    static constexpr int kPages = 4, kChannels = 3;
    void clear() {
        for (auto& u : used_) u.clear();
    }
    /** false = não há canal livre: pinta-se o que já está e recomeça-se. */
    /** [pair]: dois canais seguidos da mesma página (cobertura e tom). */
    bool place(const Box& b, Slot* out, bool pair = false) {
        for (int i = 0; i < kPages * kChannels; ++i) {
            if (pair && i % kChannels == kChannels - 1) continue;
            bool ok = true;
            for (int j = i; j <= i + (pair ? 1 : 0); ++j)
                for (const Box& o : used_[j]) if (o.touches(b)) { ok = false; break; }
            if (!ok) continue;
            used_[i].push_back(b);
            if (pair) used_[i + 1].push_back(b);
            *out = {i / kChannels, i % kChannels, b, pair};
            return true;
        }
        return false;
    }

private:
    std::vector<Box> used_[kPages * kChannels];
};

/** As texturas do papel: a altura crua e os "dentes" equalizados, uma vez por tipo de grão. */
class Papers {
public:
    GLuint raw(int kind) {
        kind = clampKind(kind);
        if (!raw_[kind]) raw_[kind] = make(grain::texture(kind));
        return raw_[kind];
    }
    GLuint tooth(int kind) {
        kind = clampKind(kind);
        if (!tooth_[kind]) tooth_[kind] = make(dabs::detail::tooth(grain::texture(kind).data(), stroke::gritOf(kind)));
        return tooth_[kind];
    }
    /** O desenho de uma ponta: a Lua ou, com [hairs], os fios do fumo. */
    GLuint skin(bool hairs) {
        GLuint& t = skin_[hairs];
        if (t) return t;
        const dabs::Skin& s = hairs ? face::hairs() : face::moon();
        glGenTextures(1, &t);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, t);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        for (int l = 0; l < static_cast<int>(s.levels.size()); ++l)
            glTexImage2D(GL_TEXTURE_2D, l, GL_R8, s.wide(l), s.high(l), 0, GL_RED, GL_UNSIGNED_BYTE, s.levels[static_cast<size_t>(l)].data());
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, static_cast<GLint>(s.levels.size()) - 1);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        for (GLenum p : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, p, GL_CLAMP_TO_EDGE);
        glActiveTexture(GL_TEXTURE0);
        return t;
    }
    void release() {
        for (GLuint& t : skin_) if (t) { glDeleteTextures(1, &t); t = 0; }
        for (GLuint* t : {raw_, tooth_})
            for (int i = 0; i < grain::kKinds; ++i)
                if (t[i]) { glDeleteTextures(1, &t[i]); t[i] = 0; }
    }

private:
    static int clampKind(int k) { return std::min(grain::kKinds - 1, std::max(0, k)); }
    static GLuint make(const std::vector<float>& v) {
        std::vector<uint8_t> px(v.size());
        for (size_t i = 0; i < v.size(); ++i) px[i] = static_cast<uint8_t>(std::lround(std::min(1.f, std::max(0.f, v[i])) * 255.f));
        GLuint t = 0;
        glGenTextures(1, &t);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, t);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, grain::kSize, grain::kSize, 0, GL_RED, GL_UNSIGNED_BYTE, px.data());
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        for (GLenum p : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, p, GL_LINEAR);
        for (GLenum p : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, p, GL_REPEAT);
        glActiveTexture(GL_TEXTURE0);
        return t;
    }
    GLuint skin_[2] = {};
    GLuint raw_[grain::kKinds] = {}, tooth_[grain::kKinds] = {};
};

/** Força do grão, nos degraus da CPU. */
inline float grainOf(const stroke::Spec& S) { return std::round(std::min(1.f, std::max(0.f, S.grain)) * 20.f) / 20.f; }
/** Ao afastar, um píxel cobre vários pontos do papel: amostra-se n x n para o grão não cintilar. */
inline int grainSamples(float scale) { return scale >= 0.999f ? 1 : std::min(4, static_cast<int>(std::ceil(1.f / std::max(scale, 0.01f)))); }

/** Quanto pesa uma camada de fibras finas: nada até [from] de zoom, tudo a partir de [full]. */
inline float grainDetail(float scale, float from, float full) { return 0.55f * dabs::detail::smooth((scale - from) / (full - from)); }

class Dabs {
public:
    bool init() {
        // um toque: quadrado virado com o toque, meio píxel maior do que ele
        const std::string vs = std::string("#version 300 es\nprecision highp float;\n") + kBendVs +
            "layout(location=0) in vec3 dab; layout(location=1) in vec2 turn;\n"
            "uniform vec4 m; uniform vec2 o, size, tip; uniform float scale, angle, side; uniform int solid, kind, corners;\n"
            "out vec2 at; flat out float r, alpha, light;\n"
            "void main(){\n"
            "  r = dab.z * 0.5 * scale; alpha = clamp(turn.y, 0.0, 1.0);\n"
            "  vec2 k = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1)) * 2.0 - 1.0; float more = 0.5;\n"
            // um toque redondo grande leva oito lados: os cantos do quadrado não têm tinta
            "  if (corners == 8) { int i = gl_VertexID >> 1; k = vec2(i == 0 || i == 3 ? 0.41422 : 1.0, i == 0 ? 1.0 : i == 1 ? 0.41422 : i == 2 ? -0.41422 : -1.0);\n"
            "    if ((gl_VertexID & 1) == 1) k.x = -k.x; more = 1.0; }\n"
            "  at = k * (vec2(max(kind == 4 ? 1.0 : 0.25, r * tip.x), r) + more);\n"
            "  float a = solid == 1 && kind != 3 ? 0.0 : turn.x*side + angle, c = cos(a), s = sin(a); light = turn.x;\n"
            "  vec2 q = vec2(m.x*dab.x + m.z*dab.y, m.y*dab.x + m.w*dab.y) + o + vec2(c*at.x - s*at.y, s*at.x + c*at.y);\n"
            "  if (r < 0.05) q = vec2(-10.0) * size;\n"
            "  gl_Position = bentAt(q, size); }";
        const char* fs =
            "#version 300 es\nprecision highp float;\n"
            "in vec2 at; flat in float r, alpha, light;\n"
            "uniform highp int solid, kind; uniform vec3 up; uniform sampler2D skin;\n"
            "uniform sampler2D strands; uniform vec4 channel; uniform float hard, flow, bristle, row; uniform vec2 tip; uniform float exact, side;\n"
            "out vec4 c;\n"
            "float soft(float x){ x = clamp(x, 0.0, 1.0); return x*x*(3.0 - 2.0*x); }\n"
            "void main(){\n"
            // quanto da ponta cobre este ponto (dabs::detail::tipAt): u vai de 0 no centro a 1 na beira; inside em píxeis
            "  float u, inside, rx = max(0.25, r * tip.x), a = 0.0;\n"
            "  if (tip.y > 0.0) { vec2 q = abs(at); u = max(q.x / rx, q.y / r); inside = min(rx - q.x, r - q.y); }\n"
            "  else { vec2 q = vec2(at.x * r / rx, at.y); float d = length(q); u = d / r;\n"
            "    inside = (r - d) / max(1e-4, d > 1e-4 ? length(vec2(q.x * r / rx, q.y)) / d : 1.0); }\n"
            "  if (kind == 4) {\n"  // a tira de fios: mais fina do que um píxel, alarga e enfraquece na mesma medida
            "    float thin = r * tip.x, slab = max(1.0, thin);\n"
            "    if (abs(at.y) < r) a = flow * alpha * (thin / slab) * soft(1.0 - abs(at.x) / slab) * textureLod(skin, vec2(at.y / (2.0*r) + 0.5, 0.5), log2(1024.0 / max(0.5, 2.0*r))).r;\n"
            "  } else if (kind == 1 || kind == 2) {\n"
            "    float v = clamp(at.y / (2.0*r) * 64.0 + 31.5, 0.0, 62.999);\n"
            "    float s = texture(strands, vec2((v + 0.5) / 64.0, row)).r;\n"
            "    if (kind == 2) s = soft((s - 0.62*bristle - 0.75*(1.0 - alpha) + 0.14) / 0.28); else s = 1.0 - bristle * (1.0 - s);\n"
            "    if (u < 1.0) a = flow * soft((1.0 - u) / (kind == 2 ? 0.12 : 0.3)) * s;\n"
            "  } else {\n"
            "    float mask = u >= 1.0 ? (exact > 0.0 && hard >= 1.0 ? 1.0 : 0.0) : u <= hard ? 1.0 : soft((1.0 - u) / (1.0 - hard));\n"
            "    a = flow * alpha * mask * clamp(inside + 0.5, 0.0, 1.0);\n"
            "  }\n"
            // com sombra: o toque da frente tapa o tom dos de trás (mistura com o alfa; a máscara de cor protege os outros canais)
            "  if (solid == 1) c = vec4(channel.rgb*a + vec3(0.0, channel.rg)*a*(kind == 3 ? textureLod(skin, vec2(at.x*side, at.y) / (2.0*r) + 0.5, log2(1024.0 / max(0.5, 2.0*r))).r : clamp(light + dot(at, up.xy)*up.z, 0.0, 1.0)), a);\n"
            "  else c = channel * a; }";
        // a cobertura acumulada, cortada pelos dentes do papel (dabs::detail::deposit), com a cor do traço
        const std::string ink = std::string(
            "#version 300 es\nprecision highp float; precision highp int;\n") + kBendFs + tone::kGlsl +
            "uniform highp sampler2D page; uniform sampler2D tooth; uniform vec4 channel, color, inv; uniform vec2 o; uniform vec2 fine; uniform float grain, wet, rubbed, glow; uniform int n, dye; uniform sampler2D cloud; uniform vec4 wool;\n"
            "out vec4 c;\n"
            "float wide(vec2 p){ return 0.4*texture(cloud, p*95.0/256.0).r\n"  // dabs::detail::wool
            "  + 0.3*texture(cloud, (vec2(p.x*0.8 - p.y*0.6, p.x*0.6 + p.y*0.8)*240.0 + vec2(37.0, 91.0))/256.0).r; }\n"
            "float puffs(vec2 p, float s){\n"
            "  s += 0.2*texture(cloud, (vec2(-p.x*0.28 - p.y*0.96, p.x*0.96 - p.y*0.28)*620.0 + vec2(74.0, 182.0))/256.0).r;\n"
            "  s += 0.1*texture(cloud, (vec2(p.x*0.6 + p.y*0.8, -p.x*0.8 + p.y*0.6)*1500.0 + vec2(111.0, 273.0))/256.0).r;\n"
            "  return soft((s - 0.2)/0.6); }\n"
            "void main(){\n"
            "  vec4 got = texelFetch(page, ivec2(gl_FragCoord.xy), 0);\n"
            "  float a = dot(got, channel), full = a;\n"
            "  if (a <= 0.0) discard;\n"
            "  if (grain > 0.0 || wet > 0.0) {\n"
            "    float sum = 0.0, cut = grain * (0.2 + 0.8*(1.0 - a));\n"
            "    for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) {\n"
            "      vec2 d = flatAt(floor(gl_FragCoord.xy) + (vec2(i, j) + 0.5) / float(n)) - o;\n"
            "      vec2 s = vec2(inv.x*d.x + inv.z*d.y, inv.y*d.x + inv.w*d.y);\n"
            "      float t = 1.0 - texture(tooth, s / 256.0).r;\n"
            "      if (fine.x > 0.0) t += fine.x * (0.5 - texture(tooth, s * 4.37 / 256.0 + 0.31).r);\n"
            "      if (fine.y > 0.0) t += fine.y * (0.5 - texture(tooth, s * 17.3 / 256.0 + 0.67).r);\n"
            "      if (wet > 0.0) {\n"  // dabs::detail::wetEdge
            "        float k = texture(cloud, s * 0.45 / 256.0).r, w = clamp(a + wet*1.6*(k - 0.5)*a*(1.0 - a), 0.0, 1.0);\n"
            "        sum += min(1.0, soft(w / 0.3) * (1.0 - 0.62*wet*soft((w - 0.3) / 0.6)) * (1.0 - wet*0.35*(1.0 - k)) * (1.0 - grain*0.5*(1.0 - clamp(t, 0.0, 1.0))));\n"
            "        continue; }\n"
            "      if (rubbed > 0.0) {\n"  // dabs::detail::rub
            "        float h = grain*(1.0 - clamp(t, 0.0, 1.0));\n"
            "        sum += a*(1.0 - 0.5*h)*soft((1.15*a - 0.9*h + 0.2) / 0.7);\n"
            "        continue; }\n"
            "      sum += min(1.0, (0.35 + 0.65*a) * soft((0.8*a + t - 0.45 - 0.55*cut) / 0.45));\n"
            "    }\n"
            "    a = sum / float(n * n);\n"
            "  }\n"
            "  float lit = 0.0;\n"
            "  if (wool.x > 0.0) {\n"  // dabs::detail::fleece
            "    vec2 d = flatAt(gl_FragCoord.xy) - o, p = vec2(inv.x*d.x + inv.z*d.y, inv.y*d.x + inv.w*d.y) * wool.w;\n"
            "    float k = wide(p), h = puffs(p, k);\n"
            "    a = soft((full*(1.0 + 0.35*wool.x) - wool.x*(1.0 - h)*(1.0 - 0.6*full)) / wool.y);\n"
            "    lit = wool.z * (soft((k/0.7 - 0.2)/0.6) - soft((wide(p - vec2(0.0, 0.09))/0.7 - 0.2)/0.6));\n"
            "  }\n"
            "  if (dye >= 2) {\n"
            "    vec3 q = color.rgb / color.a;\n"
            "    if (dye == 2) q = volume(q, clamp(dot(got.gb, channel.rg) / full + lit, 0.0, 1.0));\n"
            "    else if (dye == 5) q = mix(q*0.4, 0.6 + 0.4*q, clamp(dot(got.gb, channel.rg) / full, 0.0, 1.0));\n"
            "    else { q = burn(q, dye == 4 ? celLevel(a) : a); a = veil(dye, a); }\n"
            "    c = vec4(q * color.a, color.a) * a; return; }\n"
            "  float white = 0.0;\n"
            "  if (glow > 0.0) {\n"  // dabs::detail::lamp e canvas::Layer::heat
            "    float e = 1.0 - 0.45*glow, halo = 0.75*a*(0.3 + 0.7*a);\n"
            "    a = halo + (1.0 - halo)*soft((a - e) / (0.35*(1.0 - e) + 0.02));\n"
            "    white = soft((a - 0.8) / 0.18);\n"
            "  }\n"
            "  c = vec4(mix(color.rgb, vec3(color.a), white), color.a) * a; }";
        dab_ = link(vs.c_str(), fs);
        ink_ = link(kBlockVs, ink.c_str());
        if (!dab_ || !ink_) return false;
        auto D = [&](const char* n) { return glGetUniformLocation(dab_, n); };
        auto I = [&](const char* n) { return glGetUniformLocation(ink_, n); };
        dM_ = D("m"); dO_ = D("o"); dSize_ = D("size"); dScale_ = D("scale"); dAngle_ = D("angle"); dSide_ = D("side"); dChannel_ = D("channel");
        dHard_ = D("hard"); dFlow_ = D("flow"); dBristle_ = D("bristle"); dRow_ = D("row"); dKind_ = D("kind"); dTip_ = D("tip"); dExact_ = D("exact");
        dSolid_ = D("solid"); dUp_ = D("up"); dCorners_ = D("corners");
        glUseProgram(dab_);
        glUniform1i(D("strands"), 0);
        glUniform1i(D("skin"), 1);
         iDye_ = I("dye"); iWool_ = I("wool");
        iChannel_ = I("channel"); iColor_ = I("color"); iInv_ = I("inv"); iO_ = I("o"); iGrain_ = I("grain"); iN_ = I("n"); iFine_ = I("fine"); iWet_ = I("wet"); iRubbed_ = I("rubbed"); iGlow_ = I("glow");
        inkAt_.find(ink_);
        dabBend_.find(dab_);
        inkBend_.find(ink_);
        glUseProgram(ink_);
        glUniform1i(I("page"), 0);
        glUniform1i(I("tooth"), 1);
        glUniform1i(I("cloud"), 2);
        glGenVertexArrays(1, &empty_);
        glGenFramebuffers(1, &fbo_);
        // as seis disposições de cerdas, uma por linha
        std::vector<uint8_t> px;
        for (int v = 0; v < kVariants; ++v)
            for (float s : dabs::detail::strands(v, 1.f)) px.push_back(static_cast<uint8_t>(std::lround(std::min(1.f, std::max(0.f, s)) * 255.f)));
        glGenTextures(1, &strands_);
        glBindTexture(GL_TEXTURE_2D, strands_);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, 64, kVariants, 0, GL_RED, GL_UNSIGNED_BYTE, px.data());
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        for (GLenum p : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, p, GL_LINEAR);
        for (GLenum p : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, p, GL_CLAMP_TO_EDGE);
        return true;
    }

    /** O ecrã mudou de tamanho (as páginas criam-se quando fizerem falta). */
    void resize(int w, int h) {
        releasePages();
        w_ = w; h_ = h;
    }
    void releasePages() {
        for (GLuint& t : pages_) if (t) { glDeleteTextures(1, &t); t = 0; }
    }
    void release() {
        releasePages();
        if (dab_) glDeleteProgram(dab_);
        if (ink_) glDeleteProgram(ink_);
        if (empty_) glDeleteVertexArrays(1, &empty_);
        if (fbo_) glDeleteFramebuffers(1, &fbo_);
        if (copyFbo_) glDeleteFramebuffers(1, &copyFbo_);
        if (strands_) glDeleteTextures(1, &strands_);
        dab_ = ink_ = empty_ = fbo_ = copyFbo_ = strands_ = 0;
    }

    /** Começa a pintar a página [i], vazia. false = esta GPU não aceita o formato. */
    /** [clear] = false: continua por cima do que a página já tem. */
    bool beginPage(int i, bool clear = true) {
        glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
        const bool fresh = !pages_[i];
        if (fresh) {
            glGenTextures(1, &pages_[i]);
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, pages_[i]);
            glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGB10_A2, w_, h_);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        }
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, pages_[i], 0);
        if (fresh && glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) return false;
        gl::port(0, 0, w_, h_);
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_STENCIL_TEST);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glClearColor(0.f, 0.f, 0.f, 0.f);
        if (clear || fresh) glClear(GL_COLOR_BUFFER_BIT);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_COLOR);  // a' = a + (1 - a) * toque, canal a canal
        return true;
    }

    /** Passa a caixa [b] da página [from] para a [to], tal e qual. */
    void copyPage(int from, int to, const Box& b) {
        if (!copyFbo_) glGenFramebuffers(1, &copyFbo_);
        glDisable(GL_SCISSOR_TEST);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, copyFbo_);
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, pages_[from], 0);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo_);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, pages_[to], 0);
        glBlitFramebuffer(b.x0, b.y0, b.x1, b.y1, b.x0, b.y0, b.x1, b.y1, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    }

    /** Acumula os toques de um traço no seu canal da página atual. */
    void cover(const DabBuffer& b, const DabStroke& s, const Slot& at, const Xform& X, float width = 1.f) {
        // vale a pena só em toques grandes: nos pequenos seriam mais vértices do que píxeis poupados
        const bool eight = s.kind != 4 && !s.tip.square && s.tip.round >= 0.6f && s.big * X.scale >= 24.f;
        float m[4];
        X.linear(m);
        glUseProgram(dab_);
        dabBend_.set(X);
        glBindVertexArray(b.vao);
        glBindBuffer(GL_ARRAY_BUFFER, b.data.id);
        const GLsizei stride = dabs::kStride * sizeof(float);
        const size_t from = static_cast<size_t>(s.first) * stride;
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(from));
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(from + 3 * sizeof(float)));
        for (GLuint a : {0u, 1u}) { glEnableVertexAttribArray(a); glVertexAttribDivisor(a, 1); }
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, strands_);
        glUniform4f(dM_, m[0], m[1], m[2], m[3]);
        glUniform2f(dO_, X.ox, X.oy);
        glUniform2f(dSize_, static_cast<float>(w_), static_cast<float>(h_));
        glUniform1f(dScale_, X.scale);
        glUniform1f(dAngle_, X.angle);
        glUniform1f(dSide_, X.flip ? -1.f : 1.f);  // espelhado: o toque roda ao contrário e o seu desenho vira-se
        glUniform4f(dChannel_, at.channel == 0, at.channel == 1, at.channel == 2, 0.f);
        glUniform1f(dHard_, s.hardness);
        glUniform1f(dFlow_, s.flow);
        glUniform1f(dBristle_, s.bristle);
        glUniform1f(dRow_, (static_cast<float>(s.variant % kVariants) + 0.5f) / kVariants);
        glUniform1i(dKind_, s.kind);
        glUniform2f(dTip_, s.tip.round, s.tip.square ? 1.f : 0.f);
        glUniform1f(dExact_, s.tip.exact ? 1.f : 0.f);
        glUniform1i(dSolid_, at.pair ? 1 : 0);
        glUniform3f(dUp_, std::sin(X.angle), -std::cos(X.angle), tip::kFall / std::max(0.01f, width * X.scale));
        if (s.kind >= 3) {
            const GLuint t = papers.skin(s.kind == 4);
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, t);
        }
        if (at.pair) {
            glColorMask(at.channel == 0, GL_TRUE, at.channel == 1, GL_FALSE);
            glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        }
        glUniform1i(dCorners_, eight ? 8 : 4);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, eight ? 8 : 4, s.count);
        if (at.pair) {
            glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
            glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_COLOR);
        }
        glBindVertexArray(0);
    }

    /** Põe no alvo atual a cobertura já acumulada, com o papel e a cor do traço. */
    /** Com [cells], só nos quadradinhos que o traço [d] toca. */
    void ink(const Slot& at, const stroke::Spec& S, const Xform& X, canvas::Layer::Op op, const BlockBuffer* cells = nullptr, const DabStroke* d = nullptr) {
        if (at.page < 0 || S.alpha <= 0.f) return;
        const float g = grainOf(S), a = S.alpha / 255.f;
        float m[4];
        X.inverseLinear(m);
        glEnable(GL_SCISSOR_TEST);
        gl::cut(at.box.x0, at.box.y0, at.box.x1 - at.box.x0, at.box.y1 - at.box.y0);
        blendFor(op);
        const float wet = S.kind == stroke::DABS_TIP ? S.tip.wet : 0.f;
        const float fleece = S.kind == stroke::DABS_TIP ? S.tip.fleece : 0.f;
        if (wet > 0.f || fleece > 0.f) {
            const GLuint t = papers.raw(fleece > 0.f ? 13 : 4);
            glActiveTexture(GL_TEXTURE2);
            glBindTexture(GL_TEXTURE_2D, t);
        }
        if (g > 0.f) {
            const GLuint t = papers.tooth(S.grainKind);
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, t);
        }
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, pages_[at.page]);
        glUseProgram(ink_);
        inkBend_.set(X);
        glUniform4f(iChannel_, at.channel == 0, at.channel == 1, at.channel == 2, 0.f);
        glUniform4f(iColor_, S.rgb[0] * a, S.rgb[1] * a, S.rgb[2] * a, S.alpha);
        glUniform4f(iInv_, m[0], m[1], m[2], m[3]);
        glUniform2f(iO_, X.ox, X.oy);
        glUniform1f(iGrain_, g);
        glUniform1f(iWet_, wet);
        glUniform1f(iRubbed_, S.kind == stroke::DABS_TIP ? 1.f : 0.f);
        glUniform1f(iGlow_, S.kind == stroke::DABS_TIP ? S.tip.glow : 0.f);
        glUniform4f(iWool_, fleece, S.tip.edge, S.tip.relief, 1.f / std::max(0.01f, S.width));
        glUniform1i(iDye_, stroke::dyeKind(S));
        glUniform1i(iN_, grainSamples(X.scale));
        glUniform2f(iFine_, grainDetail(X.scale, 1.5f, 5.f), grainDetail(X.scale, 6.f, 20.f));
        if (cells && d && d->cellCount > 0 && blocks::fits(d->cellSide, X.scale)) {
            X.linear(m);
            inkAt_.some(*cells, d->cells, d->cellCount, d->cellSide, 0.f, 0.f, m, X, w_, h_);
        } else inkAt_.whole(empty_);
        glDisable(GL_SCISSOR_TEST);
    }

    /** Páginas do traço em curso: os toques que já não mudam, e esses com a ponta por cima. */
    static constexpr int kKept = Slots::kPages, kLive = Slots::kPages + 1;

    Papers papers;

private:
    static constexpr int kVariants = 6;
    GLuint dab_ = 0, ink_ = 0, empty_ = 0, fbo_ = 0, strands_ = 0, pages_[Slots::kPages + 2] = {}, copyFbo_ = 0;
    int w_ = 0, h_ = 0;
    BlockProgram inkAt_;
    BendAt dabBend_, inkBend_;
    GLint dM_ = -1, dO_ = -1, dSize_ = -1, dScale_ = -1, dAngle_ = -1, dSide_ = -1, dChannel_ = -1, dHard_ = -1, dFlow_ = -1, dBristle_ = -1, dRow_ = -1,
          dKind_ = -1, dTip_ = -1, dExact_ = -1, dSolid_ = -1, dUp_ = -1, dCorners_ = -1, iDye_ = -1, iWool_ = -1;
    GLint iChannel_ = -1, iColor_ = -1, iInv_ = -1, iO_ = -1, iGrain_ = -1, iN_ = -1, iFine_ = -1, iWet_ = -1, iRubbed_ = -1, iGlow_ = -1;
};

}  // namespace studio::gl
