// O modo Cinema dos cenários 3D: a sombra onde duas coisas quase se tocam, o brilho à volta do que tem muita luz, e o arrasto do que se mexe depressa. Faz-se
// por cima da imagem já pintada, com a profundidade dela; quem não o liga não paga nada, nem memória.
#pragma once
#include <GLES3/gl3.h>

#include <algorithm>
#include <array>
#include <cstring>

#include "studio_glport.hpp"
#include "studio_glstroke.hpp"
#include "studio_world.hpp"

namespace studio::gl {

inline bool has(const char* what) {
    GLint n = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &n);
    for (GLint i = 0; i < n; ++i) { const auto* e = reinterpret_cast<const char*>(glGetStringi(GL_EXTENSIONS, static_cast<GLuint>(i))); if (e && !std::strcmp(e, what)) return true; }
    return false;
}

class Cinema {
public:
    static constexpr int kSteps = 16;          // o máximo de imagens por frame, para o arrasto
    static constexpr float kShutter = 0.5f;    // que parte do frame fica à vista, como numa câmara a 180 graus
    bool init() {
        const char* vs = "#version 300 es\nprecision highp float;\nout vec2 t; void main(){ vec2 q = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1))*2.0; t = q; gl_Position = vec4(q*2.0 - 1.0, 0.0, 1.0); }";
        const char* near = "#version 300 es\nprecision highp float; precision highp sampler2D;\nin vec2 t; uniform sampler2D deep; uniform mat4 back; uniform vec4 how; out vec4 o;\n"
            "vec3 at(vec2 u){ vec4 q = back*vec4(vec3(u, texture(deep, u).r)*2.0 - 1.0, 1.0); return q.xyz/q.w; }\n"
            "void main(){ float z = texture(deep, t).r; if (z >= 1.0) { o = vec4(1.0); return; } vec3 p = at(t); vec2 s = 1.0/vec2(textureSize(deep, 0));\n"
            "  vec3 l = p - at(t - vec2(s.x, 0)), r = at(t + vec2(s.x, 0)) - p, d = p - at(t - vec2(0, s.y)), u = at(t + vec2(0, s.y)) - p;\n"
            "  vec3 n = normalize(cross(abs(l.z) < abs(r.z) ? l : r, abs(d.z) < abs(u.z) ? d : u)); if (dot(n, p) > 0.0) n = -n;\n"
            // [how]: o raio no cenário, e quanto vale um raio na imagem a uma unidade de distância
            "  float far = max(1e-4, how.w > 0.5 ? 1.0 : -p.z); vec2 wide = min(how.x*how.yz/far, vec2(0.12)); float turn = 6.2831853*fract(52.9829189*fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))), sum = 0.0;\n"
            "  for (int i = 0; i < 14; ++i) { float k = sqrt((float(i) + 0.5)/14.0), a = turn + float(i)*2.39996323; vec3 v = at(t + vec2(cos(a), sin(a))*k*wide) - p; float dd = dot(v, v), in_ = max(0.0, 1.0 - dd/(how.x*how.x));\n"
            "    sum += in_*max(0.0, dot(v, n) - 0.012*far*0.1 - 0.02*how.x)/sqrt(dd + 1e-6*how.x*how.x); }\n"
            "  o = vec4(vec3(clamp(1.0 - 2.3*sum/14.0, 0.0, 1.0)), 1.0); }";
        const char* lay = "#version 300 es\nprecision highp float; precision highp sampler2D;\nin vec2 t; uniform sampler2D deep, image; uniform mat4 back; out vec4 o;\n"
            "float far(vec2 u){ float z = texture(deep, u).r*2.0 - 1.0; return (back[2][2]*z + back[3][2])/(back[2][3]*z + back[3][3]); }\n"
            "void main(){ if (texture(deep, t).r >= 1.0) { o = vec4(1.0); return; } vec2 s = 1.0/vec2(textureSize(image, 0)); float z = far(t), sum = 0.0, all = 0.0;\n"
            "  for (int j = 0; j < 4; ++j) for (int i = 0; i < 4; ++i) { vec2 u = t + (vec2(i, j) - 1.5)*s; float w = exp(-abs(far(u) - z)*60.0/max(1e-4, abs(z))) + 1e-4; sum += w*texture(image, u).r; all += w; }\n"
            "  o = vec4(vec3(sum/all), 1.0); }";
        const char* down = "#version 300 es\nprecision highp float;\nin vec2 t; uniform sampler2D image; uniform vec2 how; out vec4 o; void main(){ vec2 s = 0.5/vec2(textureSize(image, 0))*how.y;\n"
            "  vec3 c = 0.25*(texture(image, t + s).rgb + texture(image, t - s).rgb + texture(image, t + vec2(s.x, -s.y)).rgb + texture(image, t - vec2(s.x, -s.y)).rgb);\n"
            "  if (how.x > 0.0) c *= smoothstep(how.x, 1.0, max(c.r, max(c.g, c.b))); o = vec4(c, max(c.r, max(c.g, c.b))); }";
        const char* same = "#version 300 es\nprecision highp float;\nin vec2 t; uniform sampler2D image; uniform float force; out vec4 o; void main(){ o = texture(image, t)*force; }";
        near_ = link(vs, near); lay_ = link(vs, lay); down_ = link(vs, down); same_ = link(vs, same);
        if (!near_ || !lay_ || !down_ || !same_) return false;
        const auto at = [](GLuint p, const char* n) { return glGetUniformLocation(p, n); };
        nearBack_ = at(near_, "back"); nearHow_ = at(near_, "how"); layBack_ = at(lay_, "back"); downHow_ = at(down_, "how"); force_ = at(same_, "force");
        for (const GLuint p : {near_, lay_, down_, same_}) { glUseProgram(p); glUniform1i(at(p, "image"), 0); glUniform1i(at(p, "deep"), 7); }
        glGenVertexArrays(1, &none_);
        fine_ = has("GL_EXT_color_buffer_float") || has("GL_EXT_color_buffer_half_float");
        return true;
    }
    void release() {
        unsize();
        for (GLuint* p : {&near_, &lay_, &down_, &same_}) { if (*p) glDeleteProgram(*p); *p = 0; }
        if (none_) glDeleteVertexArrays(1, &none_);
        none_ = 0;
    }
    void unsize() {
        for (Leaf* l : {&deep_, &dim_, &pile_}) drop(*l);
        for (Leaf& l : glow_) drop(l);
        if (aim_) glDeleteFramebuffers(1, &aim_);
        aim_ = 0; w_ = h_ = 0;
    }
    /** Consegue-se somar imagens sem perder cor? */
    bool drags() const { return fine_; }
    /** Guarda a profundidade do que está em [from]; tem de ser antes de se deitar fora. */
    void keep(GLuint from, int w, int h) {
        size(w, h);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, from);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, deep_.fbo);
        glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    }
    /** Escurece [out] onde as coisas quase se tocam. [lens]: da câmara para a imagem; [wide]: até que distância conta. */
    void corners(GLuint out, const world::Mat& lens, float wide) {
        start();
        const world::Mat back = world::inverse(lens);
        const bool flat = std::fabs(lens.m[11]) < 1e-6f;
        glActiveTexture(GL_TEXTURE7);
        glBindTexture(GL_TEXTURE_2D, deep_.tex);
        glDisable(GL_BLEND);
        glUseProgram(near_);
        glUniformMatrix4fv(nearBack_, 1, GL_FALSE, back.m.data());
        glUniform4f(nearHow_, wide, std::fabs(lens.m[0]) * 0.5f, std::fabs(lens.m[5]) * 0.5f, flat ? 1.f : 0.f);
        to(dim_.fbo, dim_.w, dim_.h);
        glEnable(GL_BLEND);
        glBlendEquation(GL_FUNC_ADD);
        glBlendFuncSeparate(GL_ZERO, GL_SRC_COLOR, GL_ZERO, GL_ONE);
        glUseProgram(lay_);
        glUniformMatrix4fv(layBack_, 1, GL_FALSE, back.m.data());
        image(dim_.tex);
        to(aim(out), w_, h_);
        glDisable(GL_BLEND);
        glActiveTexture(GL_TEXTURE7);
        glBindTexture(GL_TEXTURE_2D, 0);
        end();
    }
    /** Junta [out], uma de [steps], às que já lá estão; a [step] = 0 começa de novo. */
    void add(GLuint out, int step, int steps) {
        if (!pile_.tex) pile_ = leaf(w_, h_, GL_RGBA16F, GL_COLOR_ATTACHMENT0, GL_NEAREST);  // só a exportar é que faz falta
        start();
        glEnable(GL_BLEND);
        glBlendEquation(GL_FUNC_ADD);
        glBlendFunc(GL_ONE, GL_ONE);
        glUseProgram(same_);
        glUniform1f(force_, 1.f / static_cast<float>(steps));
        image(out);
        if (!step) { glBindFramebuffer(GL_FRAMEBUFFER, pile_.fbo); glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT); }
        to(pile_.fbo, w_, h_);
        glDisable(GL_BLEND);
        end();
    }
    void sum(GLuint out) { start(); glDisable(GL_BLEND); glUseProgram(same_); glUniform1f(force_, 1.f); image(pile_.tex); to(aim(out), w_, h_); end(); }
    /** O brilho que passa para fora do que tem muita luz. */
    void bloom(GLuint out) {
        start();
        glDisable(GL_BLEND);
        glUseProgram(down_);
        for (size_t i = 0; i < glow_.size(); ++i) {
            glUniform2f(downHow_, i ? 0.f : 0.80f, 1.f);
            image(i ? glow_[i - 1].tex : out);
            to(glow_[i].fbo, glow_[i].w, glow_[i].h);
        }
        glEnable(GL_BLEND);
        glBlendEquation(GL_FUNC_ADD);
        glBlendFunc(GL_ONE, GL_ONE);
        for (size_t i = glow_.size() - 1; i > 0; --i) { glUniform2f(downHow_, 0.f, 2.f); image(glow_[i].tex); to(glow_[i - 1].fbo, glow_[i - 1].w, glow_[i - 1].h); }
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_COLOR);
        glUseProgram(same_);
        glUniform1f(force_, 0.30f);
        image(glow_[0].tex);
        to(aim(out), w_, h_);
        glDisable(GL_BLEND);
        end();
    }

private:
    struct Leaf { GLuint tex = 0, fbo = 0; int w = 0, h = 0; };
    static void drop(Leaf& l) { if (l.tex) glDeleteTextures(1, &l.tex); if (l.fbo) glDeleteFramebuffers(1, &l.fbo); l = {}; }
    static Leaf leaf(int w, int h, GLenum kind, GLenum where, GLenum filter) {
        Leaf l;
        l.w = std::max(1, w); l.h = std::max(1, h);
        glGenTextures(1, &l.tex);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, l.tex);
        glTexStorage2D(GL_TEXTURE_2D, 1, kind, l.w, l.h);
        for (const GLenum q : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, q, static_cast<GLint>(filter));
        for (const GLenum q : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, q, GL_CLAMP_TO_EDGE);
        glGenFramebuffers(1, &l.fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, l.fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, where, GL_TEXTURE_2D, l.tex, 0);
        if (where == GL_DEPTH_ATTACHMENT) { const GLenum no = GL_NONE; glDrawBuffers(1, &no); glReadBuffer(GL_NONE); }
        return l;
    }
    void size(int w, int h) {
        if (w == w_ && h == h_) return;
        unsize();
        w_ = w; h_ = h;
        deep_ = leaf(w, h, GL_DEPTH_COMPONENT24, GL_DEPTH_ATTACHMENT, GL_NEAREST);
        dim_ = leaf(w / 2, h / 2, GL_RGBA8, GL_COLOR_ATTACHMENT0, GL_LINEAR);
        for (size_t i = 0; i < glow_.size(); ++i) glow_[i] = leaf(w >> (i + 1), h >> (i + 1), fine_ ? GL_RGBA16F : GL_RGBA8, GL_COLOR_ATTACHMENT0, GL_LINEAR);
        glGenFramebuffers(1, &aim_);
    }
    GLuint aim(GLuint out) { glBindFramebuffer(GL_FRAMEBUFFER, aim_); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, out, 0); return aim_; }
    void image(GLuint t) { glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, t); for (const GLenum q : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, q, GL_CLAMP_TO_EDGE); }
    static void to(GLuint fbo, int w, int h) { glBindFramebuffer(GL_FRAMEBUFFER, fbo); gl::port(0, 0, w, h); glDrawArrays(GL_TRIANGLES, 0, 3); }
    void start() { glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_SCISSOR_TEST); glBindVertexArray(none_); }
    static void end() { glBindVertexArray(0); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, 0); glBindFramebuffer(GL_FRAMEBUFFER, 0); }
    GLuint near_ = 0, lay_ = 0, down_ = 0, same_ = 0, none_ = 0, aim_ = 0;
    GLint nearBack_ = -1, nearHow_ = -1, layBack_ = -1, downHow_ = -1, force_ = -1;
    Leaf deep_, dim_, pile_;
    std::array<Leaf, 6> glow_;
    int w_ = 0, h_ = 0;
    bool fine_ = false;
};

}  // namespace studio::gl
