// Traços lisos na GPU: a mesma linha central e os mesmos raios da CPU, em triângulos nas unidades da folha (studio_glmesh.hpp).
// A GPU aplica a vista (zoom, rotação) e pinta cada amostra uma só vez, numa passagem, com várias amostras por píxel para a
// borda. No zoom os vértices não mudam: só a matriz. Precisa de um alvo com stencil.
#pragma once
#include <GLES3/gl3.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

#include "studio_canvas.hpp"
#include "studio_glgrow.hpp"
#include "studio_glmesh.hpp"
#include "studio_xform.hpp"

namespace studio::gl {

/** As mesmas quatro misturas da CPU (canvas::Layer::Op), em cor premultiplicada. */
inline void blendFor(canvas::Layer::Op op) {
    glEnable(GL_BLEND);
    switch (op) {
        case canvas::Layer::ERASE: glBlendFunc(GL_ZERO, GL_ONE_MINUS_SRC_ALPHA); break;
        case canvas::Layer::ATOP: glBlendFuncSeparate(GL_DST_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE); break;
        case canvas::Layer::UNDER: glBlendFunc(GL_ONE_MINUS_DST_ALPHA, GL_ONE); break;
        default: glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    }
}

inline GLuint compile(GLenum type, const char* src) {
    const GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (ok) return s;
    glDeleteShader(s);
    return 0;
}

inline GLuint link(const char* vs, const char* fs) {
    const GLuint v = compile(GL_VERTEX_SHADER, vs), f = compile(GL_FRAGMENT_SHADER, fs);
    if (!v || !f) return 0;
    GLuint p = glCreateProgram();
    glAttachShader(p, v);
    glAttachShader(p, f);
    glLinkProgram(p);
    glDeleteShader(v);
    glDeleteShader(f);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (ok) return p;
    glDeleteProgram(p);
    return 0;
}

/** Uma malha na memória da GPU. */
struct Buffers {
    GLuint vao = 0;
    Growing verts, tones, idx;
    /** Quantos vértices e quantos índices já lá estão. */
    size_t points() const { return verts.used / (2 * sizeof(float)); }
    size_t marks() const { return idx.used / sizeof(uint32_t); }
    size_t bytes() const { return verts.room + tones.room + idx.room; }
    /** Junta [m] ao fim do que já lá está; [m] conta os seus vértices do zero, e fica vazia. */
    void add(Mesh& m) {
        if (m.idx.empty()) return;
        const uint32_t base = static_cast<uint32_t>(points());
        if (base) for (uint32_t& i : m.idx) i += base;
        const GLuint had[3] = {verts.id, tones.id, idx.id};
        verts.add(m.verts.data(), m.verts.size() * sizeof(float));
        tones.add(m.tones.data(), m.tones.size() * sizeof(float));
        idx.add(m.idx.data(), m.idx.size() * sizeof(uint32_t));
        if (!vao || had[0] != verts.id || had[1] != tones.id || had[2] != idx.id) hook();
        m = {};
    }
    void copy(const Buffers& o) {
        verts.copy(o.verts); tones.copy(o.tones); idx.copy(o.idx);
        if (verts.used) hook();
    }
    void restart() { verts.restart(); tones.restart(); idx.restart(); }
    void release() {
        if (vao) glDeleteVertexArrays(1, &vao);
        vao = 0;
        verts.release(); tones.release(); idx.release();
    }

private:
    void hook() {
        if (!vao) glGenVertexArrays(1, &vao);
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, verts.id);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
        glEnableVertexAttribArray(0);
        if (tones.used) {
            glBindBuffer(GL_ARRAY_BUFFER, tones.id);
            glVertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, 0, nullptr);
            glEnableVertexAttribArray(1);
        }
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, idx.id);
        glBindVertexArray(0);
    }
};

/**
 * O que está esticado ou em perspetiva (Xform::bend). O desenho faz-se direito, em píxeis; no fim cada vértice vai para o seu sítio, e a GPU leva
 * tudo o resto atrás com a perspetiva certa. Quem faz contas a partir do píxel desfaz-lhe primeiro a dobra (flatAt).
 */
inline constexpr const char* kBendVs =
    "uniform mat3 bend; vec4 bentAt(vec2 q, vec2 size){ vec3 h = bend * vec3(q, 1.0); return vec4(h.xy / size * 2.0 - vec2(h.z), 0.0, h.z); }\n";
inline constexpr const char* kBendFs =
    "uniform mat3 unbend; uniform int bent; vec2 flatAt(vec2 p){ if (bent == 0) return p; vec3 h = unbend * vec3(p, 1.0); return h.xy / h.z; }\n";
struct BendAt {
    GLint bend = -1, unbend = -1, bent = -1;
    void find(GLuint p) { bend = glGetUniformLocation(p, "bend"); unbend = glGetUniformLocation(p, "unbend"); bent = glGetUniformLocation(p, "bent"); }
    /** Com o programa já em uso, antes de cada desenho. */
    void set(const Xform& X) const {
        if (bend >= 0) glUniformMatrix3fv(bend, 1, GL_TRUE, X.bend.m);
        if (bent >= 0) glUniform1i(bent, X.bent ? 1 : 0);
        if (unbend >= 0 && X.bent) glUniformMatrix3fv(unbend, 1, GL_TRUE, X.bend.inverse().m);
    }
};

/** O papel de um traço com grão: textura (0 = traço liso), força e amostras por píxel (n x n). */
struct Paper {
    GLuint tex = 0;
    float grain = 0.f;
    int samples = 1;
    float fine[2] = {0.f, 0.f};  // fibras finas que aparecem ao aproximar
};

class Strokes {
public:
    bool init() {
        const std::string vs = std::string("#version 300 es\nprecision highp float;\n") + kBendVs +
            "layout(location=0) in vec2 p; uniform vec4 m; uniform vec2 o, size;\n"
            "void main(){ vec2 q = vec2(m.x*p.x + m.z*p.y, m.y*p.x + m.w*p.y) + o;\n"
            "  gl_Position = bentAt(q, size); }";
        const char* fs = "#version 300 es\nprecision mediump float; uniform vec4 color; out vec4 c; void main(){ c = color; }";
        prog_ = link(vs.c_str(), fs);
        if (!prog_) return false;
        m_ = glGetUniformLocation(prog_, "m");
        o_ = glGetUniformLocation(prog_, "o");
        size_ = glGetUniformLocation(prog_, "size");
        color_ = glGetUniformLocation(prog_, "color");
        // o mesmo traço com o grão do papel, preso à folha (a cobertura vezes 1 - g * papel, como na CPU)
        const std::string gvs = std::string("#version 300 es\nprecision highp float;\n") + kBendVs +
            "layout(location=0) in vec2 p; uniform vec4 m; uniform vec2 o, size; out vec2 at;\n"
            "void main(){ at = p; vec2 q = vec2(m.x*p.x + m.z*p.y, m.y*p.x + m.w*p.y) + o;\n"
            "  gl_Position = bentAt(q, size); }";
        const char* gfs =
            "#version 300 es\nprecision highp float; precision highp int;\n"
            "in vec2 at; uniform sampler2D paper; uniform vec4 color, inv; uniform vec2 fine; uniform float grain; uniform int n; out vec4 c;\n"
            "void main(){ float sum = 0.0;\n"
            "  for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) {\n"
            "    vec2 d = (vec2(i, j) + 0.5) / float(n) - 0.5;\n"
            "    vec2 s = (at + vec2(inv.x*d.x + inv.z*d.y, inv.y*d.x + inv.w*d.y)) / 256.0;\n"
            "    float t = texture(paper, s).r;\n"
            "    if (fine.x > 0.0) t += fine.x * (texture(paper, s*4.37 + 0.31).r - 0.5);\n"
            "    if (fine.y > 0.0) t += fine.y * (texture(paper, s*17.3 + 0.67).r - 0.5);\n"
            "    sum += clamp(t, 0.0, 1.0);\n"
            "  }\n"
            "  c = color * (1.0 - grain * sum / float(n * n)); }";
        grainProg_ = link(gvs.c_str(), gfs);
        if (!grainProg_) return false;
        // com sombra: um tom por vértice; as peças vêm da frente para trás e a marca do stencil deixa ficar a primeira
        const std::string tvs = std::string("#version 300 es\nprecision highp float;\n") + kBendVs + tone::kGlsl +
            "layout(location=0) in vec2 p; layout(location=1) in float t; uniform vec4 m, color; uniform vec2 o, size; out vec3 q;\n"
            "void main(){ q = volume(color.rgb, t) * color.a; vec2 s = vec2(m.x*p.x + m.z*p.y, m.y*p.x + m.w*p.y) + o;\n"
            "  gl_Position = bentAt(s, size); }";
        toneProg_ = link(tvs.c_str(), "#version 300 es\nprecision highp float; in vec3 q; uniform vec4 color; out vec4 c; void main(){ c = vec4(q, color.a); }");
        if (!toneProg_) return false;
        bendAt_[0].find(prog_); bendAt_[1].find(grainProg_); bendAt_[2].find(toneProg_);
        tm_ = glGetUniformLocation(toneProg_, "m");
        to_ = glGetUniformLocation(toneProg_, "o");
        tSize_ = glGetUniformLocation(toneProg_, "size");
        tColor_ = glGetUniformLocation(toneProg_, "color");
        gm_ = glGetUniformLocation(grainProg_, "m");
        go_ = glGetUniformLocation(grainProg_, "o");
        gSize_ = glGetUniformLocation(grainProg_, "size");
        gColor_ = glGetUniformLocation(grainProg_, "color");
        gInv_ = glGetUniformLocation(grainProg_, "inv");
        gGrain_ = glGetUniformLocation(grainProg_, "grain");
        gN_ = glGetUniformLocation(grainProg_, "n");
        gFine_ = glGetUniformLocation(grainProg_, "fine");
        return true;
    }
    /** O stencil do alvo acabou de ser posto a zero. */
    void newTarget() { mark_ = 0; }
    /** A marca que leva o primeiro traço pintado depois de [newTarget]. */
    static constexpr int kFirstMark = 1;
    /** No stencil: aqui o recorte (studio_glcut.hpp) esconde o que se pinta. */
    static constexpr int kHidden = 0x80;
    void release() {
        if (prog_) glDeleteProgram(prog_);
        if (grainProg_) glDeleteProgram(grainProg_);
        if (toneProg_) glDeleteProgram(toneProg_);
        prog_ = grainProg_ = toneProg_ = 0;
    }
    /**
     * Pinta um traço no alvo atual (com viewport [w] x [h]); a primeira linha do alvo é a de cima do ecrã.
     * [rgb] 0..255 e [alpha] 0..1, como na CPU. [paper]: textura do grão, se o traço o tem. [again]: outra peça do mesmo traço
     * (não pinta por cima do que as anteriores já pintaram).
     */
    void draw(const Buffers& b, const Stroke& k, const Xform& X, int w, int h, const uint8_t rgb[3], float alpha, canvas::Layer::Op op,
              const Paper& paper = Paper{}, bool again = false, bool toned = false) {
        if (k.count <= 0 || alpha <= 0.f || offScreen(k, X, w, h)) return;
        float m[4];
        X.linear(m);
        const bool rough = paper.tex != 0 && !toned;
        glUseProgram(toned ? toneProg_ : rough ? grainProg_ : prog_);
        bendAt_[toned ? 2 : rough ? 1 : 0].set(X);
        glBindVertexArray(b.vao);
        glUniform4f(toned ? tm_ : rough ? gm_ : m_, m[0], m[1], m[2], m[3]);
        glUniform2f(toned ? to_ : rough ? go_ : o_, X.ox, X.oy);
        glUniform2f(toned ? tSize_ : rough ? gSize_ : size_, static_cast<float>(w), static_cast<float>(h));
        if (rough) {
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, paper.tex);
            X.inverseLinear(m);
            glUniform4f(gInv_, m[0], m[1], m[2], m[3]);
            glUniform1f(gGrain_, paper.grain);
            glUniform1i(gN_, paper.samples);
            glUniform2f(gFine_, paper.fine[0], paper.fine[1]);
        }
        glDisable(GL_CULL_FACE);
        glDisable(GL_DEPTH_TEST);
        glEnable(GL_STENCIL_TEST);
        glStencilMask(0xFF);
        if (!again || mark_ == 0) {
            if (mark_ == kHidden - 1) {
                glStencilMask(kHidden - 1);  // o recorte, se há, fica
                glClearStencil(0);
                const GLboolean cut = glIsEnabled(GL_SCISSOR_TEST);  // a marca é do alvo todo
                glDisable(GL_SCISSOR_TEST);
                glClear(GL_STENCIL_BUFFER_BIT);
                if (cut) glEnable(GL_SCISSOR_TEST);
                glStencilMask(0xFF);
                mark_ = 0;
            }
            ++mark_;
        }
        // cada traço tem a sua marca, sempre a subir: onde já a pôs não volta a pintar (as peças sobrepõem-se sem escurecer), nem onde
        // está escondido por um recorte ([kHidden], maior do que todas)
        glStencilFunc(GL_GREATER, mark_, 0xFF);
        glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
        blendFor(op);
        const float a = alpha / 255.f;
        if (toned) glUniform4f(tColor_, rgb[0] / 255.f, rgb[1] / 255.f, rgb[2] / 255.f, alpha);
        else glUniform4f(rough ? gColor_ : color_, rgb[0] * a, rgb[1] * a, rgb[2] * a, alpha);
        glDrawElements(GL_TRIANGLES, k.count, GL_UNSIGNED_INT, reinterpret_cast<const void*>(static_cast<size_t>(k.first) * sizeof(uint32_t)));
        glDisable(GL_STENCIL_TEST);
        glBindVertexArray(0);
    }

    /** Não toca na caixa [x0, x1) x [y0, y1). */
    static bool misses(const Stroke& k, const Xform& X, float x0, float y0, float x1, float y1) {
        float lx = 1e30f, ly = 1e30f, hx = -1e30f, hy = -1e30f;
        for (int i = 0; i < 4; ++i) {
            float x, y;
            X.apply(i & 1 ? k.x1 : k.x0, i & 2 ? k.y1 : k.y0, &x, &y);
            lx = std::min(lx, x); hx = std::max(hx, x);
            ly = std::min(ly, y); hy = std::max(hy, y);
        }
        return hx < x0 || hy < y0 || lx > x1 || ly > y1;
    }

private:
    static bool offScreen(const Stroke& k, const Xform& X, int w, int h) { return misses(k, X, 0.f, 0.f, static_cast<float>(w), static_cast<float>(h)); }
    GLuint prog_ = 0, grainProg_ = 0, toneProg_ = 0;
    BendAt bendAt_[3];
    GLint tm_ = -1, to_ = -1, tSize_ = -1, tColor_ = -1;
    int mark_ = 0;  // a marca do último traço pintado no alvo atual
    GLint m_ = -1, o_ = -1, size_ = -1, color_ = -1;
    GLint gm_ = -1, go_ = -1, gSize_ = -1, gColor_ = -1, gInv_ = -1, gGrain_ = -1, gN_ = -1, gFine_ = -1;
};

}  // namespace studio::gl
