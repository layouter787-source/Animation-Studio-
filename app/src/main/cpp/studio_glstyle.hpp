// O aspeto das camadas na GPU: os modos de mistura, a máscara de corte, os quadradinhos e o brilho. As contas são as de studio_style.hpp.
#pragma once
#include <GLES3/gl3.h>

#include <cmath>
#include <vector>

#include "studio_glblocks.hpp"
#include "studio_glstroke.hpp"
#include "studio_style.hpp"

namespace studio::gl {

/** Uma conta "x' = m x + o" para um shader. */
struct Affine {
    float m[4] = {1.f, 0.f, 0.f, 1.f}, o[2] = {0.f, 0.f};
    /** [f](x, y, &u, &v) tem de ser direita (sem perspetiva). */
    template <class F> static Affine of(const F& f) {
        Affine a;
        float x[2], y[2];
        f(0.f, 0.f, &a.o[0], &a.o[1]); f(1.f, 0.f, &x[0], &x[1]); f(0.f, 1.f, &y[0], &y[1]);
        a.m[0] = x[0] - a.o[0]; a.m[1] = x[1] - a.o[1]; a.m[2] = y[0] - a.o[0]; a.m[3] = y[1] - a.o[1];
        return a;
    }
    void send(GLint mat, GLint off) const { glUniformMatrix2fv(mat, 1, GL_FALSE, m); glUniform2f(off, o[0], o[1]); }
};

class Styles {
public:
    /** O brilho de uma camada: a textura (um canal), a ida do ecrã para ela e o que dela se usa. */
    struct Glow { GLuint tex = 0; Affine to; float r = 0, g = 0, b = 0, alpha = 0, gain = 1; };

    bool init() {
        const std::string head = "#version 300 es\nprecision highp float; precision highp int;\n";
        cells_ = link(kBlockVs, (head +
            "uniform sampler2D t; uniform mat2 m; uniform vec2 o; uniform float f; out vec4 c;\n"
            "void main(){ vec2 q = m * gl_FragCoord.xy + o - 0.5, i = floor(q), r = clamp((q - i - 0.5) * f + 0.5, 0.0, 1.0);\n"
            "  c = texture(t, (i + 0.5 + r) / vec2(textureSize(t, 0))); }").c_str());
        fold_ = link(kBlockVs, (head +
            "uniform sampler2D t; uniform int n, only; out vec4 c;\n"  // [only]: só a transparência
            "void main(){ ivec2 g = ivec2(gl_FragCoord.xy) * n; c = vec4(0.0); if (g.x >= textureSize(t, 0).x || g.y >= textureSize(t, 0).y) return;\n"
            "  for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) c += texelFetch(t, g + ivec2(i, j), 0); c /= float(n * n); if (only == 1) c = vec4(c.a); }").c_str());
        gather_ = link(kBlockVs, (head +
            // [m, o]: de um ponto da textura do brilho para o ecrã; [k, p]: do ecrã para a folha, de que só o que está dentro conta; [away]: da
            // folha para [far], que a tem toda
            "uniform sampler2D t, far; uniform mat2 m, k; uniform vec2 o, p, sheet; uniform float away; uniform int n; out vec4 c;\n"
            "void main(){ float a = 0.0; vec2 size = vec2(textureSize(t, 0)), g = floor(gl_FragCoord.xy);\n"
            "  for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) {\n"
            "    vec2 s = m * (g + (vec2(i, j) + 0.5) / float(n)) + o, d = k * s + p;\n"
            "    if (d.x < 0.0 || d.y < 0.0 || d.x > sheet.x || d.y > sheet.y) continue;\n"
            "    if (s.x < 0.0 || s.y < 0.0 || s.x > size.x || s.y > size.y) { if (away > 0.0) a += texture(far, d * away / vec2(textureSize(far, 0))).r; continue; }\n"
            "    a += texture(t, s / size).a; }\n"
            "  c = vec4(a / float(n * n)); }").c_str());
        blur_ = link(kBlockVs, (head +
            // cada leitura entre dois píxeis traz os dois, já com o peso de cada um: metade das leituras, a mesma conta
            "uniform sampler2D t; uniform vec2 step_; uniform vec2 at[8]; uniform int n; out vec4 c;\n"
            "void main(){ vec2 one = 1.0 / vec2(textureSize(t, 0)), q = gl_FragCoord.xy * one; float a = at[0].y * texture(t, q).r;\n"
            "  for (int i = 1; i < n; ++i) { vec2 d = step_ * one * at[i].x; a += at[i].y * (texture(t, q + d).r + texture(t, q - d).r); }\n"
            "  c = vec4(a); }").c_str());
        mix_ = link(kBlockVs, (head +
            "uniform sampler2D t, glow, under; uniform float flipH, opacity, gain; uniform vec4 shine; uniform mat2 m; uniform vec2 o; uniform int mode, inside; out vec4 c;\n"
            "float one(float b, float s) {\n"
            "  if (mode == 1) return min(b, s);\n"
            "  if (mode == 2) return b * s;\n"
            "  if (mode == 3) return b >= 1.0 ? 1.0 : s <= 0.0 ? 0.0 : 1.0 - min(1.0, (1.0 - b) / s);\n"
            "  if (mode == 4) return max(b, s);\n"
            "  if (mode == 5) return b <= 0.0 ? 0.0 : s >= 1.0 ? 1.0 : min(1.0, b / (1.0 - s));\n"
            "  if (mode == 6) return b <= 0.5 ? 2.0 * b * s : 1.0 - 2.0 * (1.0 - b) * (1.0 - s);\n"
            "  if (mode == 7) { if (s <= 0.5) return b - (1.0 - 2.0 * s) * b * (1.0 - b); float d = b <= 0.25 ? ((16.0 * b - 12.0) * b + 4.0) * b : sqrt(b); return b + (2.0 * s - 1.0) * (d - b); }\n"
            "  if (mode == 8) return s <= 0.5 ? 2.0 * b * s : 1.0 - 2.0 * (1.0 - b) * (1.0 - s);\n"
            "  if (mode == 9) return abs(b - s);\n"
            "  if (mode == 10) return b + s - 2.0 * b * s;\n"
            "  if (mode == 11) return b + s - b * s;\n"
            "  if (mode == 12) return min(1.0, b + s);\n"
            "  return max(0.0, b - s); }\n"
            "void main(){ vec2 f = gl_FragCoord.xy; if (flipH > 0.0) f.y = flipH - f.y;\n"
            "  vec4 s = texelFetch(t, ivec2(f), 0);\n"
            "  if (shine.a > 0.0) { float g = min(1.0, texture(glow, (m * f + o) / vec2(textureSize(glow, 0))).r * gain) * shine.a * (1.0 - s.a); s += vec4(shine.rgb * g, g); }\n"
            "  s *= opacity;\n"
            "  if (mode == 0) { c = s; return; }\n"
            "  vec4 d = texelFetch(under, ivec2(gl_FragCoord.xy), 0);\n"
            "  if (s.a <= 0.0) { c = d; return; }\n"
            "  vec3 both = s.rgb * d.a;\n"
            "  if (d.a > 0.0) { vec3 b = min(vec3(1.0), d.rgb / d.a), a = min(vec3(1.0), s.rgb / s.a); both = s.a * d.a * vec3(one(b.r, a.r), one(b.g, a.g), one(b.b, a.b)); }\n"
            "  c.rgb = d.rgb * (1.0 - s.a) + both + (inside == 1 ? vec3(0.0) : s.rgb * (1.0 - d.a));\n"
            "  c.a = inside == 1 ? d.a : s.a + d.a - s.a * d.a; }").c_str());
        if (!cells_ || !fold_ || !gather_ || !blur_ || !mix_) return false;
        atCells_.find(cells_); atFold_.find(fold_); atGather_.find(gather_); atBlur_.find(blur_); atMix_.find(mix_);
        glUseProgram(gather_); glUniform1i(glGetUniformLocation(gather_, "far"), 1);
        glUseProgram(mix_); glUniform1i(glGetUniformLocation(mix_, "glow"), 1); glUniform1i(glGetUniformLocation(mix_, "under"), 2);
        glGenSamplers(1, &soft_);
        for (const GLenum p : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glSamplerParameteri(soft_, p, GL_LINEAR);
        for (const GLenum p : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glSamplerParameteri(soft_, p, GL_CLAMP_TO_EDGE);
        return true;
    }
    void release() {
        for (GLuint* p : {&cells_, &fold_, &gather_, &blur_, &mix_}) { if (*p) glDeleteProgram(*p); *p = 0; }
        if (soft_) glDeleteSamplers(1, &soft_);
        soft_ = 0;
    }

    // Todas pintam no alvo ligado, inteiro.
    /** Os quadradinhos de [tex] no ecrã; [f]: píxeis do ecrã por quadradinho. */
    void cells(GLuint tex, const Affine& back, float f, GLuint vao) {
        glUseProgram(cells_);
        bind(0, tex, soft_);
        back.send(u(cells_, "m"), u(cells_, "o"));
        glUniform1f(u(cells_, "f"), f);
        atCells_.whole(vao);
        glBindSampler(0, 0);
    }
    /** Cada píxel é a média de [n] x [n] de [tex]. */
    void fold(GLuint tex, int n, GLuint vao, bool only = false) {
        glUseProgram(fold_);
        bind(0, tex, 0);
        glUniform1i(u(fold_, "n"), n);
        glUniform1i(u(fold_, "only"), only ? 1 : 0);
        atFold_.whole(vao);
    }
    /** A transparência de [tex], reduzida; [far]: a da folha toda, a [away] píxeis por cada um da folha, para o que está fora do ecrã (0 = não falta nada). */
    void gather(GLuint tex, GLuint far, float away, const Affine& toScreen, const Affine& toSheet, float w, float h, int n, GLuint vao) {
        glUseProgram(gather_);
        bind(1, far, soft_);
        bind(0, tex, soft_);
        toScreen.send(u(gather_, "m"), u(gather_, "o"));
        toSheet.send(u(gather_, "k"), u(gather_, "p"));
        glUniform2f(u(gather_, "sheet"), w, h);
        glUniform1i(u(gather_, "n"), n);
        glUniform1f(u(gather_, "away"), far ? away : 0.f);
        atGather_.whole(vao);
        glBindSampler(1, 0);
        glBindSampler(0, 0);
    }
    void blur(GLuint tex, bool across, float sd, GLuint vao) {
        const int r = std::min(14, std::max(1, static_cast<int>(std::ceil(sd * 3.f))));
        const auto weight = [&](int i) { return i > r ? 0.f : std::exp(-0.5f * static_cast<float>(i * i) / std::max(1e-4f, sd * sd)); };
        float at[16] = {0.f, weight(0)}, all = weight(0);
        int n = 1;
        for (int i = 1; i <= r; i += 2, ++n) {
            const float a = weight(i), b = weight(i + 1);
            at[n * 2] = static_cast<float>(i) + (a + b > 0.f ? b / (a + b) : 0.f);
            at[n * 2 + 1] = a + b;
            all += 2.f * (a + b);
        }
        for (int i = 0; i < n; ++i) at[i * 2 + 1] /= all;
        glUseProgram(blur_);
        bind(0, tex, soft_);
        glUniform2f(u(blur_, "step_"), across ? 1.f : 0.f, across ? 0.f : 1.f);
        glUniform2fv(u(blur_, "at"), n, at);
        glUniform1i(u(blur_, "n"), n);
        atBlur_.whole(vao);
        glBindSampler(0, 0);
    }
    /** Uma camada com o seu brilho. No modo normal mistura a própria GPU; nos outros sai já junta com [under] e o alvo é outro. */
    void mix(GLuint tex, const Glow& g, float opacity, int mode, GLuint under, bool inside, float flipH, GLuint vao) {
        if (mode == style::Normal) blendFor(inside ? canvas::Layer::ATOP : canvas::Layer::OVER); else glDisable(GL_BLEND);
        glUseProgram(mix_);
        bind(2, mode == style::Normal ? 0 : under, 0);
        bind(1, g.tex, soft_);
        bind(0, tex, 0);
        glUniform1f(u(mix_, "flipH"), flipH);
        glUniform1f(u(mix_, "opacity"), opacity);
        glUniform1f(u(mix_, "gain"), g.gain);
        glUniform4f(u(mix_, "shine"), g.r, g.g, g.b, g.tex ? g.alpha : 0.f);
        g.to.send(u(mix_, "m"), u(mix_, "o"));
        glUniform1i(u(mix_, "mode"), mode);
        glUniform1i(u(mix_, "inside"), inside ? 1 : 0);
        atMix_.whole(vao);
        glBindSampler(1, 0);
        bind(2, 0, 0); bind(1, 0, 0);
        glActiveTexture(GL_TEXTURE0);
        blendFor(canvas::Layer::OVER);
    }

private:
    static GLint u(GLuint p, const char* n) { return glGetUniformLocation(p, n); }
    static void bind(GLuint unit, GLuint tex, GLuint sampler) { glActiveTexture(GL_TEXTURE0 + unit); glBindTexture(GL_TEXTURE_2D, tex); glBindSampler(unit, sampler); }
    GLuint cells_ = 0, fold_ = 0, gather_ = 0, blur_ = 0, mix_ = 0, soft_ = 0;
    BlockProgram atCells_, atFold_, atGather_, atBlur_, atMix_;
};

}  // namespace studio::gl
