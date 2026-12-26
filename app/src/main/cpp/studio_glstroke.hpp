// Traços lisos na GPU: o contorno (o mesmo da CPU) vai como triângulos em unidades da folha; a GPU aplica a vista (zoom, rotação) e
// preenche com a regra "não-zero" no stencil (primeiro conta as voltas, depois pinta a caixa onde não dão zero), com várias
// amostras por píxel para a borda. No zoom os vértices não mudam: só a matriz. Precisa de um alvo com stencil.
#pragma once
#include <GLES3/gl3.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "studio_canvas.hpp"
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
    GLuint vao = 0, vbo = 0, ibo = 0;
    void upload(const Mesh& m) {
        if (!vao) { glGenVertexArrays(1, &vao); glGenBuffers(1, &vbo); glGenBuffers(1, &ibo); }
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(m.verts.size() * sizeof(float)), m.verts.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(m.idx.size() * sizeof(uint32_t)), m.idx.data(), GL_STATIC_DRAW);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
        glEnableVertexAttribArray(0);
        glBindVertexArray(0);
    }
    void release() {
        if (!vao) return;
        glDeleteVertexArrays(1, &vao);
        glDeleteBuffers(1, &vbo);
        glDeleteBuffers(1, &ibo);
        vao = vbo = ibo = 0;
    }
};

class Strokes {
public:
    bool init() {
        const char* vs =
            "#version 300 es\nlayout(location=0) in vec2 p; uniform vec4 m; uniform vec2 o, size;\n"
            "void main(){ vec2 q = vec2(m.x*p.x + m.z*p.y, m.y*p.x + m.w*p.y) + o;\n"
            "  gl_Position = vec4(q.x/size.x*2.0-1.0, q.y/size.y*2.0-1.0, 0.0, 1.0); }";
        const char* fs = "#version 300 es\nprecision mediump float; uniform vec4 color; out vec4 c; void main(){ c = color; }";
        prog_ = link(vs, fs);
        if (!prog_) return false;
        m_ = glGetUniformLocation(prog_, "m");
        o_ = glGetUniformLocation(prog_, "o");
        size_ = glGetUniformLocation(prog_, "size");
        color_ = glGetUniformLocation(prog_, "color");
        return true;
    }
    void release() {
        if (prog_) glDeleteProgram(prog_);
        prog_ = 0;
    }
    /**
     * Pinta um traço no alvo atual (com viewport [w] x [h] e stencil a zero); a primeira linha do alvo é a de cima do ecrã.
     * [rgb] 0..255 e [alpha] 0..1, como na CPU.
     */
    void draw(const Buffers& b, const Stroke& k, const Xform& X, int w, int h, const uint8_t rgb[3], float alpha, canvas::Layer::Op op) {
        if (k.count <= 0 || alpha <= 0.f || offScreen(k, X, w, h)) return;
        const float c = std::cos(X.angle) * X.scale, s = std::sin(X.angle) * X.scale;
        glUseProgram(prog_);
        glBindVertexArray(b.vao);
        glUniform4f(m_, c, s, -s, c);
        glUniform2f(o_, X.ox, X.oy);
        glUniform2f(size_, static_cast<float>(w), static_cast<float>(h));
        glDisable(GL_CULL_FACE);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_SCISSOR_TEST);
        glEnable(GL_STENCIL_TEST);
        // 1: contar voltas no stencil (frente soma, trás subtrai), sem escrever cor
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        glStencilFunc(GL_ALWAYS, 0, 0xFF);
        glStencilOpSeparate(GL_FRONT, GL_KEEP, GL_KEEP, GL_INCR_WRAP);
        glStencilOpSeparate(GL_BACK, GL_KEEP, GL_KEEP, GL_DECR_WRAP);
        glDrawElements(GL_TRIANGLES, k.count, GL_UNSIGNED_INT, reinterpret_cast<const void*>(static_cast<size_t>(k.first) * sizeof(uint32_t)));
        // 2: pintar a caixa onde a contagem não é zero, e limpar o stencil ao passar
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glStencilFunc(GL_NOTEQUAL, 0, 0xFF);
        glStencilOp(GL_KEEP, GL_KEEP, GL_ZERO);
        blendFor(op);
        const float a = alpha / 255.f;
        glUniform4f(color_, rgb[0] * a, rgb[1] * a, rgb[2] * a, alpha);
        glDrawArrays(GL_TRIANGLES, k.cover, 6);
        glDisable(GL_STENCIL_TEST);
        glBindVertexArray(0);
    }

private:
    static bool offScreen(const Stroke& k, const Xform& X, int w, int h) {
        float lx = 1e30f, ly = 1e30f, hx = -1e30f, hy = -1e30f;
        for (int i = 0; i < 4; ++i) {
            float x, y;
            X.apply(i & 1 ? k.x1 : k.x0, i & 2 ? k.y1 : k.y0, &x, &y);
            lx = std::min(lx, x); hx = std::max(hx, x);
            ly = std::min(ly, y); hy = std::max(hy, y);
        }
        return hx < 0.f || hy < 0.f || lx > static_cast<float>(w) || ly > static_cast<float>(h);
    }
    GLuint prog_ = 0;
    GLint m_ = -1, o_ = -1, size_ = -1, color_ = -1;
};

}  // namespace studio::gl
