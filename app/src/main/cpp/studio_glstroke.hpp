// Traços na GPU: o contorno de cada traço (o mesmo da CPU) vai como vértices em unidades da folha; a GPU aplica a vista (zoom,
// rotação) e preenche com a regra "não-zero" no stencil (triângulos do contorno, depois a caixa a pintar), com várias amostras por
// píxel para a borda. No zoom os vértices não mudam: só a matriz. Precisa de um alvo com stencil (8 bits).
#pragma once
#include <GLES3/gl3.h>

#include <algorithm>
#include <cstdint>
#include <cmath>
#include <cstdio>
#include <vector>

#include "studio_glmesh.hpp"
#include "studio_xform.hpp"

namespace studio::gl {

class Strokes {
public:
    bool init() {
        const char* vs =
            "#version 300 es\nlayout(location=0) in vec2 p; uniform vec4 m; uniform vec2 o, size;\n"
            "void main(){ vec2 q = vec2(m.x*p.x + m.z*p.y, m.y*p.x + m.w*p.y) + o;\n"
            "  gl_Position = vec4(q.x/size.x*2.0-1.0, q.y/size.y*2.0-1.0, 0.0, 1.0); }";
        const char* fs = "#version 300 es\nprecision mediump float; uniform vec4 color; out vec4 c; void main(){ c = color; }";
        const GLuint v = compile(GL_VERTEX_SHADER, vs), f = compile(GL_FRAGMENT_SHADER, fs);
        if (!v || !f) return false;
        prog_ = glCreateProgram();
        glAttachShader(prog_, v);
        glAttachShader(prog_, f);
        glLinkProgram(prog_);
        glDeleteShader(v);
        glDeleteShader(f);
        GLint ok = 0;
        glGetProgramiv(prog_, GL_LINK_STATUS, &ok);
        if (!ok) return false;
        m_ = glGetUniformLocation(prog_, "m");
        o_ = glGetUniformLocation(prog_, "o");
        size_ = glGetUniformLocation(prog_, "size");
        color_ = glGetUniformLocation(prog_, "color");
        glGenBuffers(1, &buf_);
        glGenBuffers(1, &ibuf_);
        glGenVertexArrays(1, &vao_);
        return true;
    }
    void upload(const Mesh& m) {
        glBindVertexArray(vao_);
        glBindBuffer(GL_ARRAY_BUFFER, buf_);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(m.verts.size() * sizeof(float)), m.verts.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibuf_);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(m.idx.size() * sizeof(uint32_t)), m.idx.data(), GL_STATIC_DRAW);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
        glEnableVertexAttribArray(0);
    }
    /** Pinta os traços, pela ordem, no alvo atual (já com viewport [w] x [h]); a primeira linha do alvo é a de cima do ecrã. */
    void draw(const std::vector<Stroke>& list, const Xform& X, int w, int h) {
        const float c = std::cos(X.angle) * X.scale, s = std::sin(X.angle) * X.scale;
        glUseProgram(prog_);
        glBindVertexArray(vao_);
        glUniform4f(m_, c, s, -s, c);
        glUniform2f(o_, X.ox, X.oy);
        glUniform2f(size_, static_cast<float>(w), static_cast<float>(h));
        glDisable(GL_CULL_FACE);
        glDisable(GL_DEPTH_TEST);
        glEnable(GL_STENCIL_TEST);
        glEnable(GL_BLEND);
        for (const Stroke& k : list) {
            if (k.count <= 0 || offScreen(k, X, w, h)) continue;
            // 1: contar voltas no stencil (frente soma, trás subtrai), sem escrever cor
            glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
            glStencilFunc(GL_ALWAYS, 0, 0xFF);
            glStencilOpSeparate(GL_FRONT, GL_KEEP, GL_KEEP, GL_INCR_WRAP);
            glStencilOpSeparate(GL_BACK, GL_KEEP, GL_KEEP, GL_DECR_WRAP);
            glDrawElements(GL_TRIANGLES, k.count, GL_UNSIGNED_INT, reinterpret_cast<const void*>(k.first * sizeof(uint32_t)));
            // 2: pintar a caixa onde a contagem não é zero, e limpar o stencil ao passar
            glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
            glStencilFunc(GL_NOTEQUAL, 0, 0xFF);
            glStencilOp(GL_KEEP, GL_KEEP, GL_ZERO);
            glBlendFunc(k.erase ? GL_ZERO : GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
            const float a = k.rgba[3];
            glUniform4f(color_, k.rgba[0] * a, k.rgba[1] * a, k.rgba[2] * a, a);
            glDrawArrays(GL_TRIANGLES, k.cover, 6);
        }
        glDisable(GL_STENCIL_TEST);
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
    static GLuint compile(GLenum type, const char* src) {
        const GLuint s = glCreateShader(type);
        glShaderSource(s, 1, &src, nullptr);
        glCompileShader(s);
        GLint ok = 0;
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (ok) return s;
        glDeleteShader(s);
        return 0;
    }
    GLuint prog_ = 0, buf_ = 0, ibuf_ = 0, vao_ = 0;
    GLint m_ = -1, o_ = -1, size_ = -1, color_ = -1;
};

}  // namespace studio::gl
