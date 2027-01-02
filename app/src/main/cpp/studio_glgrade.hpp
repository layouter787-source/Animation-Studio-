// A cor de um pedaço do filme na GPU. As contas são as de studio_grade.hpp, uma a uma.
#pragma once
#include <GLES3/gl3.h>

#include <map>
#include <string>

#include "studio_glport.hpp"
#include "studio_glblocks.hpp"
#include "studio_glstroke.hpp"
#include "studio_glstyle.hpp"
#include "studio_grade.hpp"

namespace studio::gl {

class Grades {
public:
    bool init() {
        const std::string head = "#version 300 es\nprecision highp float; precision highp int;\n";
        fold_ = link(kBlockVs, (head +
            "uniform sampler2D t; uniform int n; uniform ivec2 size; out vec4 c;\n"
            "void main(){ ivec2 g = ivec2(gl_FragCoord.xy) * n; c = vec4(0.0);\n"
            "  for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) c += texelFetch(t, min(g + ivec2(i, j), size - 1), 0); c /= float(n * n); }").c_str());
        blur_ = link(kBlockVs, (head +
            "uniform sampler2D t; uniform ivec2 way; uniform float k[13]; uniform int n; out vec4 c;\n"
            "void main(){ ivec2 q = ivec2(gl_FragCoord.xy), top = textureSize(t, 0) - 1; c = k[0] * texelFetch(t, q, 0);\n"
            "  for (int i = 1; i < n; ++i) c += k[i] * (texelFetch(t, clamp(q + way * i, ivec2(0), top), 0) + texelFetch(t, clamp(q - way * i, ivec2(0), top), 0)); }").c_str());
        last_ = link(kBlockVs, (head +
            "uniform sampler2D t, soft; uniform float flipH, sharp, bite, shrink, look, hand, edge, grain, cell; uniform float k[16]; uniform vec3 tints[4];\n"
            "uniform mat2 pm, fm; uniform vec2 po, fo; uniform vec4 box; uniform uint seed; uniform int bent; uniform vec3 table[65]; out vec4 o;\n"
            "float luma(vec3 c){ return dot(c, vec3(0.2126, 0.7152, 0.0722)); }\n"
            "vec3 unit(vec3 c){ return clamp(c, 0.0, 1.0); }\n"
            "vec3 tone(vec3 c, int a, int b){\n"
            "  float gain = exp2(k[a]), w = k[a + 5], m = k[a + 6];\n"
            "  c = gain > 1.0 ? c * gain / (1.0 + (gain - 1.0) * c) : c * gain;\n"
            "  c = unit(c * vec3((1.0 + 0.2 * w) * (1.0 + 0.08 * m), (1.0 + 0.02 * w) * (1.0 - 0.12 * m), (1.0 - 0.24 * w) * (1.0 + 0.08 * m)));\n"
            "  c = unit(k[a + 1] > 0.0 ? c + (c * c * (3.0 - 2.0 * c) - c) * k[a + 1] * 1.3 : 0.5 + (c - 0.5) * (1.0 + 0.7 * k[a + 1]));\n"
            "  float l = luma(c), hi = smoothstep(0.3, 1.0, l) * k[a + 2], lo = (1.0 - smoothstep(0.0, 0.65, l)) * k[a + 3];\n"
            "  c = hi > 0.0 ? c + (1.0 - c) * 0.55 * hi : c * (1.0 + 0.4 * hi);\n"
            "  c *= 1.0 + (lo > 0.0 ? 1.1 : 0.75) * lo;\n"
            "  l = luma(c);\n"
            "  c = unit(l + (c - l) * (1.0 + k[a + 4]));\n"
            "  l = clamp(l, 0.0, 1.0);\n"
            "  c = unit(c + tints[b] * (1.0 - l) + tints[b + 1] * l);\n"
            "  return c * (1.0 - 0.26 * k[a + 7]) + 0.18 * k[a + 7]; }\n"
            "float noise(ivec2 q){ uint v = (uint(q.x) * 1597334677u) ^ (uint(q.y) * 3812015801u) ^ (seed * 2654435769u);\n"
            "  v ^= v >> 15; v *= 2246822519u; v ^= v >> 13; v *= 3266489917u; v ^= v >> 16; return float(v >> 8) / 16777216.0 - 0.5; }\n"
            "void main(){ vec2 f = gl_FragCoord.xy; if (flipH > 0.0) f.y = flipH - f.y;\n"
            "  vec4 d = texelFetch(t, ivec2(f), 0);\n"
            "  if (sharp != 0.0) { vec4 s = texture(soft, f / shrink / vec2(textureSize(soft, 0))); if (sharp < 0.0) d = s; else d.rgb = clamp(d.rgb + bite * (d.rgb - s.rgb), vec3(0.0), vec3(d.a)); }\n"
            "  if (d.a <= 0.0) { o = vec4(0.0); return; }\n"
            "  vec3 c = min(vec3(1.0), d.rgb / d.a);\n"
            "  if (look > 0.0) c += (tone(c, 0, 0) - c) * look;\n"
            "  if (hand > 0.0) c = tone(c, 8, 2);\n"
            "  if (bent > 0) { vec3 x = unit(c) * 64.0; ivec3 i = min(ivec3(x), ivec3(63)); vec3 f = x - vec3(i);\n"
            "    c = vec3(mix(table[i.r].r, table[i.r + 1].r, f.r), mix(table[i.g].g, table[i.g + 1].g, f.g), mix(table[i.b].b, table[i.b + 1].b, f.b)); }\n"
            "  if (edge != 0.0) { vec2 q = 2.0 * (pm * f + po - box.xy) / box.zw - 1.0; float r = smoothstep(0.12, 1.0, dot(q, q) * 0.5);\n"
            "    c = edge > 0.0 ? c * (1.0 - 0.9 * edge * r) : c - (1.0 - c) * 0.8 * edge * r; }\n"
            "  if (grain > 0.0) c = unit(c + grain * noise(ivec2(floor((fm * f + fo) / cell))));\n"
            "  o = vec4(c * d.a, d.a); }").c_str());
        if (!fold_ || !blur_ || !last_) return false;
        atFold_.find(fold_); atBlur_.find(blur_); atLast_.find(last_);
        glUseProgram(last_); glUniform1i(u(last_, "soft"), 1);
        glGenFramebuffers(1, &fbo_);
        return true;
    }
    void release() {
        for (GLuint* p : {&fold_, &blur_, &last_}) { if (*p) glDeleteProgram(*p); *p = 0; }
        rest();
        if (fbo_) glDeleteFramebuffers(1, &fbo_);
        fbo_ = 0;
    }
    /** Larga as texturas do esbatido. */
    void rest() { for (auto& s : small_) glDeleteTextures(2, s.second.t); small_.clear(); }

    /** [tex] (w x h) esbatida por [all] píxeis, [n] vezes mais pequena. Muda o alvo; a mistura tem de estar desligada. */
    GLuint soften(GLuint tex, int w, int h, float all, int* n, GLuint vao) {
        *n = grade::shrink(all);
        const int lw = (w + *n - 1) / *n, lh = (h + *n - 1) / *n;
        Small& s = small_[*n];
        if (s.w != lw || s.h != lh) { if (s.t[0]) glDeleteTextures(2, s.t); make(s, lw, lh); }
        gl::port(0, 0, lw, lh);
        into(s.t[0]);
        glUseProgram(fold_); bind(tex);
        glUniform1i(u(fold_, "n"), *n); glUniform2i(u(fold_, "size"), w, h);
        atFold_.whole(vao);
        float k[grade::kTaps] = {};
        const int taps = grade::weights(all / static_cast<float>(*n), k);
        glUseProgram(blur_);
        glUniform1fv(u(blur_, "k"), grade::kTaps, k); glUniform1i(u(blur_, "n"), taps);
        for (int i = 0; i < 2; ++i) { into(s.t[1 - i]); bind(s.t[i]); glUniform2i(u(blur_, "way"), i ? 0 : 1, i ? 1 : 0); atBlur_.whole(vao); }
        return s.t[0];
    }
    /** Pinta [tex] (o pedaço sozinho, w x h) com a sua cor no alvo ligado, com a mistura ligada; [flipH]: a altura do alvo, se ele for de pernas para o ar. */
    void draw(GLuint tex, const grade::Grade& g, const grade::Where& at, int w, int h, float flipH, GLuint vao) {
        const float side = std::min(at.w, at.h), sharp = grade::whole(g, grade::Sharp);
        int n = 1;
        GLuint soft = 0;
        if (sharp != 0.f) {
            GLint target = 0;
            glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &target);
            glDisable(GL_BLEND);
            soft = soften(tex, w, h, grade::spread(sharp, side * at.film.scale), &n, vao);
            glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(target));
            gl::port(0, 0, w, h);
            glEnable(GL_BLEND);
        }
        const grade::Colours c(g);
        float k[16], tints[12];
        for (int i = 0; i < 8; ++i) { k[i] = c.look.k[i]; k[8 + i] = c.hand.k[i]; }
        for (int i = 0; i < 3; ++i) { tints[i] = c.look.low[i]; tints[3 + i] = c.look.high[i]; tints[6 + i] = c.hand.low[i]; tints[9 + i] = c.hand.high[i]; }
        glUseProgram(last_);
        glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, soft);
        bind(tex);
        glUniform1f(u(last_, "flipH"), flipH);
        glUniform1f(u(last_, "sharp"), sharp); glUniform1f(u(last_, "bite"), grade::bite(sharp)); glUniform1f(u(last_, "shrink"), static_cast<float>(n));
        glUniform1f(u(last_, "look"), c.mix); glUniform1f(u(last_, "hand"), c.own ? 1.f : 0.f);
        glUniform1f(u(last_, "edge"), grade::whole(g, grade::Edge)); glUniform1f(u(last_, "grain"), grade::whole(g, grade::Grain) * grade::kGrain);
        glUniform1f(u(last_, "cell"), grade::grainCell(side)); glUniform1ui(u(last_, "seed"), at.seed);
        glUniform1fv(u(last_, "k"), 16, k); glUniform3fv(u(last_, "tints"), 4, tints);
        glUniform1i(u(last_, "bent"), c.table.any ? 1 : 0);
        if (c.table.any) glUniform3fv(u(last_, "table"), grade::kSteps, c.table.v.data());
        glUniform4f(u(last_, "box"), at.x, at.y, at.iw, at.ih);
        Affine::of([&](float x, float y, float* a, float* b) { at.piece.invert(x, y, a, b); }).send(u(last_, "pm"), u(last_, "po"));
        Affine::of([&](float x, float y, float* a, float* b) { at.film.invert(x, y, a, b); }).send(u(last_, "fm"), u(last_, "fo"));
        atLast_.whole(vao);
    }

private:
    struct Small { GLuint t[2] = {0, 0}; int w = 0, h = 0; };
    static GLint u(GLuint p, const char* n) { return glGetUniformLocation(p, n); }
    static void bind(GLuint tex) { glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, tex); }
    void into(GLuint t) { glBindFramebuffer(GL_FRAMEBUFFER, fbo_); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0); }
    static void make(Small& s, int w, int h) {
        s.w = w; s.h = h;
        glGenTextures(2, s.t);
        for (const GLuint t : s.t) {
            bind(t);
            glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, w, h);
            for (const GLenum p : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, p, GL_LINEAR);
            for (const GLenum p : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, p, GL_CLAMP_TO_EDGE);
        }
    }
    GLuint fold_ = 0, blur_ = 0, last_ = 0, fbo_ = 0;
    BlockProgram atFold_, atBlur_, atLast_;
    std::map<int, Small> small_;
};

}  // namespace studio::gl
