// Os efeitos do editor de vídeo na GPU. O texto de cada um é o de studio_effects.hpp; aqui só se lhe dá a imagem e o sítio.
#pragma once
#include <GLES3/gl3.h>

#include <map>
#include <string>

#include "studio_effects.hpp"
#include "studio_glblocks.hpp"
#include "studio_glgrade.hpp"
#include "studio_glstroke.hpp"

namespace studio::gl {

class Effects {
public:
    /** Larga tudo o que está na GPU. */
    void release() {
        for (auto& p : made_) if (p.second.is) glDeleteProgram(p.second.is);
        made_.clear();
        rest();
        if (fbo_) glDeleteFramebuffers(1, &fbo_);
        if (near_) glDeleteSamplers(1, &near_);
        fbo_ = near_ = 0;
    }
    /** Larga as texturas. */
    void rest() { if (spare_) glDeleteTextures(1, &spare_); spare_ = 0; w_ = h_ = 0; }

    /** Pinta [tex] (o pedaço sozinho, w x h) com o efeito [l] no alvo ligado, com a mistura ligada; [flipH] como em [Grades::draw]. */
    void draw(GLuint tex, const fx::Live& l, const fx::Where& at, int w, int h, float flipH, Grades& grades, GLuint vao) {
        const fx::Entry& e = fx::kEntries[l.kind];
        const Program& last = of(*e.is);
        if (!last.is) return;
        const fx::Setup s = fx::setup(l, at, 0, 0, w, h);
        if (!near_) {
            glGenSamplers(1, &near_);
            for (const GLenum p : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glSamplerParameteri(near_, p, GL_LINEAR);
            for (const GLenum p : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glSamplerParameteri(near_, p, GL_CLAMP_TO_EDGE);
        }
        GLuint soft = tex;
        int n = 1;
        if (s.spread > 0.f) {
            GLint target = 0;
            glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &target);
            glDisable(GL_BLEND);
            if (e.pre) {
                room(w, h);
                glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
                glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, spare_, 0);
                glViewport(0, 0, w, h);
                run(of(*e.pre), s, tex, tex, 1, 0.f, false, vao);
            }
            soft = grades.soften(e.pre ? spare_ : tex, w, h, s.spread, &n, vao);
            glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(target));
            glViewport(0, 0, w, h);
            glEnable(GL_BLEND);
        }
        run(last, s, tex, soft, n, flipH, s.rows.bound, vao);
    }

private:
    struct Program { GLuint is = 0; BlockProgram at; std::map<std::string, GLint> u; };
    const Program& of(const fx::Recipe& r) {
        const auto had = made_.find(r.text);
        if (had != made_.end()) return had->second;
        Program& p = made_[r.text];
        p.is = link(kBlockVs, (std::string("#version 300 es\nprecision highp float; precision highp int; precision highp sampler2D;\n#define STUDIO_CONST\n") + fx::kBaseText + fx::kSharedText + "\nvec4 fx(vec2 p) " + r.text +
            "\nout vec4 o;\nvoid main(){ vec2 f = gl_FragCoord.xy; if (flipH > 0.0) f.y = flipH - f.y; vec2 p = pm * f + po; vec4 c = fx(p);\n"
            "  if (bound > 0) { vec2 k = clamp((H - abs(p)) * unit + 0.5, 0.0, 1.0); c *= k.x * k.y; }\n"
            "  float a = clamp(c.a, 0.0, 1.0); o = vec4(clamp(c.rgb, vec3(0.0), vec3(a)), a); }").c_str());
        if (!p.is) return p;
        p.at.find(p.is);
        for (const char* n : {"t", "st", "F", "D", "T", "small", "opacity", "inset", "flipH", "unit", "H", "lo", "hi", "fill", "bound", "pm", "fm", "po", "fo", "Ka", "Kb"}) p.u[n] = glGetUniformLocation(p.is, n);
        return p;
    }
    void run(const Program& p, const fx::Setup& s, GLuint tex, GLuint soft, int n, float flipH, bool bound, GLuint vao) const {
        if (!p.is) return;
        const auto u = [&](const char* k) { return p.u.at(k); };
        glUseProgram(p.is);
        glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, soft); glBindSampler(1, near_);
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, tex); glBindSampler(0, near_);
        glUniform1i(u("t"), 0); glUniform1i(u("st"), 1);
        glUniform1f(u("F"), s.base.F); glUniform1f(u("D"), s.base.D); glUniform1f(u("T"), s.base.T);
        glUniform1f(u("small"), static_cast<float>(n)); glUniform1f(u("opacity"), s.base.opacity); glUniform1f(u("inset"), s.base.inset);
        glUniform1f(u("flipH"), flipH); glUniform1f(u("unit"), s.rows.unit);
        glUniform2f(u("H"), s.base.H.x, s.base.H.y); glUniform2f(u("lo"), s.base.lo.x, s.base.lo.y); glUniform2f(u("hi"), s.base.hi.x, s.base.hi.y);
        glUniform1i(u("fill"), s.base.fill ? 1 : 0); glUniform1i(u("bound"), bound ? 1 : 0);
        glUniformMatrix2fv(u("pm"), 1, GL_FALSE, s.rows.pm); glUniform2f(u("po"), s.rows.po[0], s.rows.po[1]);
        glUniformMatrix2fv(u("fm"), 1, GL_FALSE, s.base.m); glUniform2f(u("fo"), s.base.o[0], s.base.o[1]);
        glUniform4f(u("Ka"), s.base.Ka.r, s.base.Ka.g, s.base.Ka.b, s.base.Ka.a); glUniform4f(u("Kb"), s.base.Kb.r, s.base.Kb.g, s.base.Kb.b, s.base.Kb.a);
        p.at.whole(vao);
        glBindSampler(0, 0); glBindSampler(1, 0);
    }
    void room(int w, int h) {
        if (!fbo_) glGenFramebuffers(1, &fbo_);
        if (spare_ && w == w_ && h == h_) return;
        rest();
        w_ = w; h_ = h;
        glGenTextures(1, &spare_);
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, spare_);
        glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, w, h);
    }
    std::map<const char*, Program> made_;
    GLuint fbo_ = 0, spare_ = 0, near_ = 0;
    int w_ = 0, h_ = 0;
};

}  // namespace studio::gl
