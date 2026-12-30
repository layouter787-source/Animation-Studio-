// Pinta a passagem entre dois ecrãs: o que se deixa fica fotografado numa textura, o novo pinta-se noutra, e juntam-se aqui. Cada ecrã só custa uma passagem.
#pragma once
#include <GLES3/gl3.h>

#include "studio_glstroke.hpp"
#include "studio_passage.hpp"

namespace studio::gl {

class Passages {
public:
    struct Look {
        passage::Rect seat, from, to;  // o cartão; e a marca do setor de antes e do de agora
        bool plain = false;  // foi num botão que se tocou: a cor dele estica, as letras não
        float rail = 0, way = 1, corner = 12, dp = 1;
        uint32_t tintFrom = 0, tintTo = 0, paper = 0, ink = 0;
    };
    ~Passages() { release(); }
    void release() {
        if (page_[0]) glDeleteTextures(2, page_);
        if (fbo_[0]) glDeleteFramebuffers(2, fbo_);
        if (program_) glDeleteProgram(program_);
        if (vao_) glDeleteVertexArrays(1, &vao_);
        page_[0] = page_[1] = fbo_[0] = fbo_[1] = program_ = vao_ = 0; w_ = h_ = 0; bad_ = false;
    }
    /** Onde se pinta o ecrã que se deixa (0) ou o novo (1), com a primeira linha em baixo. 0 = não há. */
    GLuint page(int which, int w, int h) { return ready(w, h) ? fbo_[which] : 0; }

    void draw(const passage::Passage& p, const Look& k, int w, int h, GLuint out, bool flip) {
        if (!ready(w, h)) return;
        const float W = static_cast<float>(w), H = static_cast<float>(h);
        glBindFramebuffer(GL_FRAMEBUFFER, out);
        glViewport(0, 0, w, h);
        glDisable(GL_SCISSOR_TEST); glDisable(GL_STENCIL_TEST); glDisable(GL_BLEND); glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glUseProgram(program_);
        for (int i = 0; i < 2; ++i) { glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(i)); glBindTexture(GL_TEXTURE_2D, page_[i]); }
        glActiveTexture(GL_TEXTURE0);
        const auto at = [this](const char* n) { return glGetUniformLocation(program_, n); };
        const auto rect = [&](const char* n, const passage::Rect& r) { glUniform4f(at(n), r.x, r.y, r.w, r.h); };
        const auto tint = [&](const char* n, uint32_t c) { glUniform3f(at(n), static_cast<float>(c >> 16 & 255) / 255.f, static_cast<float>(c >> 8 & 255) / 255.f, static_cast<float>(c & 255) / 255.f); };
        glUniform1i(at("was"), 0); glUniform1i(at("now"), 1);
        glUniform2f(at("size"), W, H);
        glUniform1f(at("flip"), flip ? 1.f : 0.f);
        glUniform1i(at("kind"), static_cast<int>(p.kind()));
        const float t = p.part();
        glUniform1f(at("plain"), k.plain ? 1.f : 0.f);
        glUniform1f(at("t"), t);
        glUniform1f(at("k"), passage::land(t));
        glUniform1f(at("rail"), k.rail); glUniform1f(at("way"), k.way); glUniform1f(at("dp"), k.dp); glUniform1f(at("corner"), k.corner);
        rect("box", p.frame(k.seat, W, H)); rect("seat", k.seat);
        // a marca do setor estica-se para onde vai e só depois a parte de trás a apanha
        const float ahead = passage::land(t * 1.25f), behind = passage::glide(t * 1.1f), down = k.to.y >= k.from.y ? 1.f : 0.f;
        const auto mix = [](float a, float b, float q) { return a + (b - a) * q; };
        const float top = mix(k.from.y, k.to.y, down > 0.f ? behind : ahead), bottom = mix(k.from.y + k.from.h, k.to.y + k.to.h, down > 0.f ? ahead : behind);
        rect("mark", {k.from.x, top, k.from.w, bottom - top}); rect("old", k.from);
        tint("tintA", k.tintFrom); tint("tintB", k.tintTo); tint("paper", k.paper); tint("ink", k.ink);
        glBindVertexArray(vao_);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glBindVertexArray(0);
        glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE0);
    }

private:
    bool ready(int w, int h) {
        if (bad_ || w < 1 || h < 1) return false;
        if (!program_) {
            program_ = link("#version 300 es\nvoid main(){ vec2 p = vec2(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0); gl_Position = vec4(p, 0.0, 1.0); }",
                "#version 300 es\nprecision highp float;\n"
                "uniform sampler2D was, now; uniform vec2 size; uniform int kind; uniform float plain, flip, t, k, rail, way, dp, corner; uniform vec4 box, seat, mark, old;\n"
                "uniform vec3 tintA, tintB, paper, ink; out vec4 o;\n"
                "vec3 A(vec2 p){ return texture(was, clamp(p, vec2(0.5), size - 0.5) / size).rgb; }\n"
                "vec3 B(vec2 p){ return texture(now, clamp(p, vec2(0.5), size - 0.5) / size).rgb; }\n"
                // distância à beira de um retângulo de cantos redondos: negativa por dentro
                "float rim(vec2 p, vec4 r, float c){ vec2 q = abs(p - r.xy - r.zw * 0.5) - r.zw * 0.5 + c; return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - c; }\n"
                "float ease(float x){ x = clamp(x, 0.0, 1.0); return x * x * (3.0 - 2.0 * x); }\n"
                "float land(float x){ x = 1.0 - clamp(x, 0.0, 1.0); return 1.0 - x * x * x * x; }\n"
                "vec3 rails(vec2 p){\n"
                "  vec4 r = old; bool home = p.x > r.x && p.x < r.x + r.z && p.y > r.y && p.y < r.y + r.w; vec3 bare = home ? B(p) : A(p);\n"  // o que lá está sem a marca
                "  float drawn = clamp(distance(bare, paper) / max(0.05, distance(ink, paper)), 0.0, 1.0);\n"
                "  vec3 lit = mix(mix(tintA, tintB, ease(t * 1.4)), vec3(1.0), drawn);\n"
                "  return mix(bare, lit, clamp(0.5 - rim(p, mark, corner), 0.0, 1.0)); }\n"
                "vec3 sweep(vec2 p){\n"
                "  if (p.x < rail) return rails(p);\n"
                "  float H = size.y, y = way > 0.0 ? p.y : H - p.y, x = (p.x - rail) / (size.x - rail);\n"
                "  float hill = sin(3.14159 * clamp(x * 0.86 + 0.02, 0.0, 1.0)), one = land(t * 1.12), two = land((t - 0.13) / 0.87);\n"
                "  float rise = 0.34 * H;\n"  // a onda vai à frente no meio e endireita-se ao chegar
                "  float a = (H + rise) * (1.0 - one) - rise * hill * (1.0 - one) - 1.0, b = (H + rise) * (1.0 - two) - rise * hill * (1.0 - two) - 1.0;\n"
                "  float back = 0.10 * H * one; vec2 mid = vec2((size.x + rail) * 0.5, H * 0.5); vec2 q = mid + (p + vec2(0.0, way * back) - mid) * (1.0 + 0.05 * one);\n"
                "  vec3 c = q.y < 0.0 || q.y > H || q.x < rail || q.x > size.x ? A(vec2(size.x - 1.0, 1.0)) : A(q);\n"
                "  c *= 1.0 - 0.35 * one - 0.35 * exp(-max(0.0, a - y) / (14.0 * dp)) * step(y, a);\n"
                "  vec3 sheet = mix(tintB, vec3(1.0), 0.10 + 0.10 * sin(x * 3.0 + t * 5.0)); sheet = mix(sheet, tintB * 0.86, clamp((y - a) / (0.5 * H), 0.0, 1.0));\n"
                "  c = mix(c, sheet, clamp(y - a + 0.5, 0.0, 1.0));\n"
                "  float late = land((t - 0.13 - 0.10 * x) / 0.77), drop = 0.16 * H * (1.0 - late);\n"  // a página assenta da esquerda para a direita
                "  vec3 n = B(p - vec2(0.0, way * drop)); vec3 shade = n * (1.0 - 0.45 * exp(-max(0.0, y - b) / (10.0 * dp)) * (1.0 - two));\n"
                "  return mix(c, shade, clamp(y - b + 0.5, 0.0, 1.0)); }\n"
                // o ecrã cheio visto dentro do retângulo [r]
                "vec2 into(vec2 p, vec4 r){ float s = max(r.z / size.x, r.w / size.y); return size * 0.5 + (p - r.xy - r.zw * 0.5) / s; }\n"
                "vec3 card(vec2 p, bool open){\n"
                "  float e = open ? k : 1.0 - k; vec2 c = seat.xy + seat.zw * 0.5; vec2 q = c + (p - c) / (1.0 + 0.10 * e);\n"
                "  vec3 under = (open ? A(q) : B(q)) * (1.0 - 0.55 * e);\n"
                "  float r = corner * (1.0 - e) + 0.001, d = rim(p, box, min(r, min(box.z, box.w) * 0.5));\n"
                "  under *= 1.0 - 0.5 * exp(-max(d, 0.0) / (16.0 * dp)) * smoothstep(0.0, 0.12, e) * (1.0 - e * 0.5);\n"
                "  float g = plain > 0.5 ? 1.0 : max(box.z / seat.z, box.w / seat.w); vec2 inner = c + clamp((p - box.xy - box.zw * 0.5) / g, corner * 0.5 - seat.zw * 0.5, seat.zw * 0.5 - corner * 0.5); vec3 cover = open ? A(inner) : B(inner), full = open ? B(into(p, box)) : A(into(p, box));\n"
                "  float f = open ? smoothstep(0.06, 0.42, t) : 1.0 - smoothstep(0.30, 0.85, t);\n"
                "  return mix(under, mix(cover, full, f), clamp(0.5 - d, 0.0, 1.0)); }\n"
                "vec3 melt(vec2 p){ vec2 m = size * 0.5; float f = ease(t); vec3 a = A(m + (p - m) / (1.0 + 0.05 * k)), b = B(m + (p - m) / (0.965 + 0.035 * k)); return mix(a, b, f); }\n"
                "void main(){ vec2 p = gl_FragCoord.xy; if (flip > 0.5) p.y = size.y - p.y;\n"
                "  o = vec4(kind == 1 ? sweep(p) : kind == 2 ? card(p, true) : kind == 3 ? card(p, false) : melt(p), 1.0); }");
            if (!program_) { bad_ = true; return false; }
            glGenVertexArrays(1, &vao_);
        }
        if (w_ == w && h_ == h) return true;
        if (page_[0]) glDeleteTextures(2, page_);
        if (!fbo_[0]) glGenFramebuffers(2, fbo_);
        glGenTextures(2, page_);
        for (int i = 0; i < 2; ++i) {
            glBindTexture(GL_TEXTURE_2D, page_[i]);
            glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, w, h);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glBindFramebuffer(GL_FRAMEBUFFER, fbo_[i]);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, page_[i], 0);
            if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) { bad_ = true; return false; }
        }
        w_ = w; h_ = h;
        return true;
    }
    GLuint page_[2] = {0, 0}, fbo_[2] = {0, 0}, program_ = 0, vao_ = 0;
    int w_ = 0, h_ = 0;
    bool bad_ = false;
};

}  // namespace studio::gl
