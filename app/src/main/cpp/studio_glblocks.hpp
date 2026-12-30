// Quadradinhos na GPU (studio_blocks.hpp): o programa que os põe no ecrã e a memória onde ficam. Quem usa isto escolhe a conta
// de cada píxel; aqui decide-se só onde ela se faz. Sem quadradinhos, pinta-se o alvo todo.
#pragma once
#include <GLES3/gl3.h>

#include <vector>

#include "studio_glgrow.hpp"
#include "studio_glstroke.hpp"
#include "studio_xform.hpp"

namespace studio::gl {

/**
 * Início de um programa: cada quadradinho é b + (0..1), vezes [bSide], mais [bFrom], e depois a vista. Os cantos comuns a dois
 * quadradinhos saem das mesmas contas, mesmo em programas diferentes (invariant): não há frestas nem amostras pintadas duas vezes.
 */
inline constexpr const char* kBlockVs =
    "#version 300 es\nprecision highp float;\n"
    "layout(location=0) in vec2 b; uniform vec4 bM; uniform vec2 bO, bSize, bFrom; uniform float bSide; uniform mat3 bend;\n"
    "invariant gl_Position;\n"
    "void main(){ vec2 k = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1));\n"
    "  if (bSide <= 0.0) { gl_Position = vec4(k*2.0 - 1.0, 0.0, 1.0); return; }\n"
    "  vec2 p = (b + k)*bSide + bFrom, q = vec2(bM.x*p.x + bM.z*p.y, bM.y*p.x + bM.w*p.y) + bO;\n"
    "  vec3 h = bend * vec3(q, 1.0); gl_Position = vec4(h.xy / bSize * 2.0 - vec2(h.z), 0.0, h.z); }";

/** Quadradinhos na memória da GPU: pares (coluna, linha). */
struct BlockBuffer {
    GLuint vao = 0;
    Growing data;
    int count = 0;
    /** Troca tudo por estes. */
    void upload(const std::vector<float>& at) { data.restart(); count = 0; add(at); }
    /** Junta estes ao fim. */
    void add(const std::vector<float>& at) {
        if (at.empty()) return;
        if (!vao) glGenVertexArrays(1, &vao);
        data.add(at.data(), at.size() * sizeof(float));
        count += static_cast<int>(at.size() / 2);
    }
    void copy(const BlockBuffer& o) { data.copy(o.data); count = o.count; if (data.used && !vao) glGenVertexArrays(1, &vao); }
    void release() {
        if (vao) glDeleteVertexArrays(1, &vao);
        vao = 0;
        count = 0;
        data.release();
    }
};

/** Os lugares dos números de [kBlockVs] num programa (que tem de estar em uso ao chamar o resto). */
struct BlockProgram {
    GLint m = -1, o = -1, size = -1, from = -1, side = -1;
    BendAt bend;
    void find(GLuint p) {
        bend.find(p);
        m = glGetUniformLocation(p, "bM"); o = glGetUniformLocation(p, "bO"); size = glGetUniformLocation(p, "bSize");
        from = glGetUniformLocation(p, "bFrom"); side = glGetUniformLocation(p, "bSide");
    }
    /** Pinta o alvo todo (ou o que o recorte deixar). */
    void whole(GLuint emptyVao) const {
        glUniform1f(side, 0.f);
        glBindVertexArray(emptyVao);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        glBindVertexArray(0);
    }
    /** Pinta [n] quadradinhos a partir do [first], de lado [s] e origem (fx, fy) na folha, num alvo [w] x [h]. */
    void some(const BlockBuffer& b, int first, int n, float s, float fx, float fy, const float lin[4], const Xform& X, int w, int h) const {
        if (n <= 0 || !b.vao) return;
        glUniform4f(m, lin[0], lin[1], lin[2], lin[3]);
        glUniform2f(o, X.ox, X.oy);
        bend.set(X);
        glUniform2f(size, static_cast<float>(w), static_cast<float>(h));
        glUniform2f(from, fx, fy);
        glUniform1f(side, s);
        glBindVertexArray(b.vao);
        glBindBuffer(GL_ARRAY_BUFFER, b.data.id);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, reinterpret_cast<const void*>(static_cast<size_t>(first) * 2 * sizeof(float)));
        glEnableVertexAttribArray(0);
        glVertexAttribDivisor(0, 1);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, n);
        glBindVertexArray(0);
    }
};

}  // namespace studio::gl
