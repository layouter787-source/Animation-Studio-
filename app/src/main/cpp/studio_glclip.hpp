// Pinta na GPU uma imagem de vídeo: luz e cor vão tal como saem do descodificador e as contas da cor fazem-se lá (as de studio_yuv.hpp).
#pragma once
#include <GLES3/gl3.h>

#include <algorithm>
#include <cstdint>
#include <map>
#include <memory>

#include "studio_clip.hpp"
#include "studio_glblocks.hpp"
#include "studio_glstroke.hpp"
#include "studio_xform.hpp"

namespace studio::gl {

class Clips {
public:
    bool init() {
        const char* fs =
            "#version 300 es\nprecision highp float;\n"
            "uniform sampler2D ty, tc; uniform float flipH, opacity, px; uniform vec4 inv, box, turn; uniform vec2 off, turnO, soft; uniform vec3 k1, k2;\n"
            "out vec4 c;\n"
            "void main(){\n"
            "  vec2 f = gl_FragCoord.xy; if (flipH > 0.0) f.y = flipH - f.y;\n"
            "  vec2 s = mat2(inv) * f + off, d = min(s - box.xy, box.xy + box.zw - s) * px;\n"
            "  float in_ = clamp(d.x + 0.5, 0.0, 1.0) * clamp(d.y + 0.5, 0.0, 1.0) * opacity;\n"
            "  if (in_ <= 0.0) discard;\n"
            "  vec2 q = mat2(turn) * ((s - box.xy) / box.zw) + turnO;\n"
            "  float l = 0.25 * (texture(ty, q + soft).r + texture(ty, q - soft).r + texture(ty, q + vec2(soft.x, -soft.y)).r + texture(ty, q + vec2(-soft.x, soft.y)).r);\n"
            "  vec2 v = texture(tc, q).rg - 128.0/255.0;\n"
            "  l = (l - k1.x) * k1.y;\n"
            "  c = vec4(clamp(vec3(l + k1.z * v.y, l - k2.x * v.x - k2.y * v.y, l + k2.z * v.x), 0.0, 1.0) * in_, in_); }";
        program_ = link(kBlockVs, fs);
        if (!program_) return false;
        const auto u = [&](const char* n) { return glGetUniformLocation(program_, n); };
        flip_ = u("flipH"); opacity_ = u("opacity"); px_ = u("px"); inv_ = u("inv"); box_ = u("box"); turn_ = u("turn"); off_ = u("off"); turnO_ = u("turnO"); soft_ = u("soft"); k1_ = u("k1"); k2_ = u("k2");
        glUseProgram(program_);
        glUniform1i(u("ty"), 0); glUniform1i(u("tc"), 1);
        at_.find(program_);
        return true;
    }
    /** [frame]: do quadro do filme ([fw] x [fh]) para o alvo. */
    void draw(int64_t piece, const std::shared_ptr<const clip::Shot>& s, const Xform& frame, float fw, float fh, int w, int h, float opacity, float flipH, GLuint emptyVao) {
        const Held& t = send(piece, s);
        const clip::Spot b = clip::spotIn(w, h, fw, fh);
        float o[2], x[2], y[2];
        frame.invert(0, 0, &o[0], &o[1]); frame.invert(1, 0, &x[0], &x[1]); frame.invert(0, 1, &y[0], &y[1]);
        const clip::Turned r = clip::turned(s->turn);
        const yuv::Weights k = yuv::weights(s->bt, s->full);
        const auto f = [](double v) { return static_cast<float>(v); };
        const float wide = static_cast<float>(s->side() ? s->h : s->w) / std::max(1.f, b.w * frame.scale);  // píxeis do vídeo por píxel do alvo
        const float reach = wide > 1.f ? wide * 0.25f : 0.f;
        glUseProgram(program_);
        glUniform1f(flip_, flipH); glUniform1f(opacity_, opacity); glUniform1f(px_, frame.scale);
        glUniform4f(inv_, x[0] - o[0], x[1] - o[1], y[0] - o[0], y[1] - o[1]);
        glUniform2f(off_, o[0], o[1]);
        glUniform4f(box_, b.x, b.y, b.w, b.h);
        glUniform4f(turn_, r.m[0], r.m[1], r.m[2], r.m[3]);
        glUniform2f(turnO_, r.o[0], r.o[1]);
        glUniform2f(soft_, reach / static_cast<float>(s->w), reach / static_cast<float>(s->h));
        glUniform3f(k1_, static_cast<float>(k.black) / 255.f, f(k.y), f(k.rv));
        glUniform3f(k2_, f(k.gu), f(k.gv), f(k.bu));
        glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, t.c);
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, t.y);
        at_.whole(emptyVao);
    }
    /** Deita fora as texturas dos vídeos que esta imagem do filme não usou. */
    void trim() {
        for (auto it = held_.begin(); it != held_.end();) if (it->second.used) { it->second.used = false; ++it; } else { drop(it->second); it = held_.erase(it); }
    }
    void release() {
        for (auto& h : held_) drop(h.second);
        held_.clear();
        if (program_) glDeleteProgram(program_);
        program_ = 0;
    }

private:
    struct Held { GLuint y = 0, c = 0; int w = 0, h = 0; bool used = false; std::shared_ptr<const clip::Shot> shot; };
    static void drop(Held& h) { glDeleteTextures(1, &h.y); glDeleteTextures(1, &h.c); }
    const Held& send(int64_t piece, const std::shared_ptr<const clip::Shot>& s) {
        Held& h = held_[piece];
        h.used = true;
        if (h.shot == s) return h;
        if (h.w != s->w || h.h != s->h) {
            if (h.y) drop(h);
            h.w = s->w; h.h = s->h;
            h.y = make(GL_R8, s->w, s->h);
            h.c = make(GL_RG8, s->cw(), s->ch());
        }
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, h.y);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, s->w, s->h, GL_RED, GL_UNSIGNED_BYTE, s->y.data());
        glBindTexture(GL_TEXTURE_2D, h.c);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, s->cw(), s->ch(), GL_RG, GL_UNSIGNED_BYTE, s->c.data());
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        h.shot = s;
        return h;
    }
    static GLuint make(GLenum kind, int w, int h) {
        GLuint t = 0;
        glGenTextures(1, &t);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, t);
        glTexStorage2D(GL_TEXTURE_2D, 1, kind, w, h);
        for (const GLenum p : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, p, GL_LINEAR);
        for (const GLenum p : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, p, GL_CLAMP_TO_EDGE);
        return t;
    }
    GLuint program_ = 0;
    GLint flip_ = -1, opacity_ = -1, px_ = -1, inv_ = -1, box_ = -1, turn_ = -1, off_ = -1, turnO_ = -1, soft_ = -1, k1_ = -1, k2_ = -1;
    BlockProgram at_;
    std::map<int64_t, Held> held_;
};

}  // namespace studio::gl
