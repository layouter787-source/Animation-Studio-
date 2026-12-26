// Traços na GPU: o contorno de cada traço (o mesmo da CPU) vai como vértices em unidades da folha; a GPU aplica a vista (zoom,
// rotação) e preenche com a regra "não-zero" no stencil (leque por polígono, depois a caixa a pintar), com várias amostras por
// píxel para a borda. No zoom os vértices não mudam: só a matriz. Precisa de um alvo com stencil (8 bits).
#pragma once
#include <GLES3/gl3.h>

#include <algorithm>
#include <cstdint>
#include <cmath>
#include <cstdio>
#include <vector>

#include "studio_xform.hpp"

namespace studio::gl {

/** Um traço pronto na memória da GPU: os seus triângulos e a caixa que ocupa (na folha). */
struct Stroke {
    GLint first = 0, cover = 0;
    GLsizei count = 0;
    float rgba[4] = {0, 0, 0, 1};  // cor direta e opacidade
    bool erase = false;
};

/** Junta os polígonos [n, x0, y0, …] num só buffer de triângulos: os leques e, a seguir, a caixa de cobertura. */
inline Stroke append(std::vector<float>& verts, const std::vector<float>& polys) {
    Stroke s;
    s.first = static_cast<GLint>(verts.size() / 2);
    float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
    for (size_t k = 0; k < polys.size();) {
        const int n = static_cast<int>(polys[k]);
        if (n < 3 || k + 1 + 2 * static_cast<size_t>(n) > polys.size()) break;
        const float* p = polys.data() + k + 1;
        for (int i = 0; i < n; ++i) {
            x0 = std::min(x0, p[2 * i]); x1 = std::max(x1, p[2 * i]);
            y0 = std::min(y0, p[2 * i + 1]); y1 = std::max(y1, p[2 * i + 1]);
        }
        for (int i = 1; i + 1 < n; ++i) verts.insert(verts.end(), {p[0], p[1], p[2 * i], p[2 * i + 1], p[2 * i + 2], p[2 * i + 3]});
        k += 1 + 2 * static_cast<size_t>(n);
    }
    s.count = static_cast<GLsizei>(verts.size() / 2) - s.first;
    s.cover = static_cast<GLint>(verts.size() / 2);
    if (s.count > 0) verts.insert(verts.end(), {x0, y0, x1, y0, x0, y1, x0, y1, x1, y0, x1, y1});
    return s;
}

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
        glGenVertexArrays(1, &vao_);
        return true;
    }
    void upload(const std::vector<float>& verts) {
        glBindVertexArray(vao_);
        glBindBuffer(GL_ARRAY_BUFFER, buf_);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(verts.size() * sizeof(float)), verts.data(), GL_STATIC_DRAW);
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
            if (k.count <= 0) continue;
            // 1: contar voltas no stencil (frente soma, trás subtrai), sem escrever cor
            glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
            glStencilFunc(GL_ALWAYS, 0, 0xFF);
            glStencilOpSeparate(GL_FRONT, GL_KEEP, GL_KEEP, GL_INCR_WRAP);
            glStencilOpSeparate(GL_BACK, GL_KEEP, GL_KEEP, GL_DECR_WRAP);
            glDrawArrays(GL_TRIANGLES, k.first, k.count);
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
    GLuint prog_ = 0, buf_ = 0, vao_ = 0;
    GLint m_ = -1, o_ = -1, size_ = -1, color_ = -1;
};

}  // namespace studio::gl
