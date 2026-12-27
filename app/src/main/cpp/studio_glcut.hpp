// O corte do laço (pdoc::Cut) na GPU. Conta-se no stencil quantas voltas o risco dá à volta de cada amostra (um leque de triângulos, que
// soma numa direção e tira na outra) e marca-se com Strokes::kHidden onde o traço não se vê; depois o traço pinta-se como sempre. As
// duas metades de um corte são o contrário uma da outra, amostra a amostra: juntas dão a imagem inteira.
#pragma once
#include <GLES3/gl3.h>

#include <vector>

#include "studio_cut.hpp"
#include "studio_glstroke.hpp"

namespace studio::gl {

class Cutter {
public:
    bool init() {
        prog_ = link((std::string("#version 300 es\nprecision highp float;\n") + kBendVs + "layout(location=0) in vec2 p; uniform vec4 m; uniform vec2 o, size;\n"
                     "void main(){ vec2 q = vec2(m.x*p.x + m.z*p.y, m.y*p.x + m.w*p.y) + o; gl_Position = bentAt(q, size); }").c_str(),
                     "#version 300 es\nprecision mediump float; out vec4 c; void main(){ c = vec4(0.0); }");
        if (!prog_) return false;
        m_ = glGetUniformLocation(prog_, "m");
        bend_.find(prog_);
        o_ = glGetUniformLocation(prog_, "o");
        size_ = glGetUniformLocation(prog_, "size");
        glGenVertexArrays(1, &vao_);
        glGenBuffers(1, &buf_);
        glBindVertexArray(vao_);
        glBindBuffer(GL_ARRAY_BUFFER, buf_);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
        glBindVertexArray(0);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        return true;
    }
    void release() {
        if (prog_) glDeleteProgram(prog_);
        if (vao_) glDeleteVertexArrays(1, &vao_);
        if (buf_) glDeleteBuffers(1, &buf_);
        prog_ = vao_ = buf_ = 0;
    }
    /** Nada escondido. */
    void clear() {
        glStencilMask(0xFF);
        glClearStencil(0);
        glClear(GL_STENCIL_BUFFER_BIT);
    }
    /** O que se pintar a seguir sem olhar ao stencil (toques, balde, imagens) respeita o recorte. */
    void guard() {
        glEnable(GL_STENCIL_TEST);
        glStencilFunc(GL_NOTEQUAL, kHidden, kHidden);
        glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
    }
    /** Marca tudo o que os recortes [cuts] escondem, vistos por [X]. O resto do stencil fica a zero. */
    void hide(const cut::Cuts& cuts, const Xform& X, int w, int h) {
        const float W = static_cast<float>(w), H = static_cast<float>(h);
        std::vector<float> v = {0.f, 0.f, W, 0.f, 0.f, H, W, H};
        for (const auto& c : cuts) for (const pdoc::Loop& l : c->area.loops) v.insert(v.end(), l.xy.begin(), l.xy.end());
        glUseProgram(prog_);
        glBindVertexArray(vao_);
        glBindBuffer(GL_ARRAY_BUFFER, buf_);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(v.size() * sizeof(float)), v.data(), GL_STREAM_DRAW);
        glUniform2f(size_, W, H);
        glDisable(GL_CULL_FACE);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_SCISSOR_TEST);
        glEnable(GL_STENCIL_TEST);
        clear();
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        GLint at = 4;
        if (cuts.size() == 1 && !cuts[0]->area.all && cuts[0]->area.loops.size() == 1 && !cuts[0]->area.loops[0].off) {  // o caso normal: um só risco
            turns(X, at, static_cast<GLsizei>(cuts[0]->area.loops[0].xy.size() / 2), 0xFF);
            glStencilOp(GL_ZERO, GL_REPLACE, GL_REPLACE);
            screen(cuts[0]->keep ? GL_EQUAL : GL_NOTEQUAL, kHidden, kHidden - 1, 0xFF);
        } else {
            constexpr GLuint kIn = 0x40, kTurns = 0x3F;  // na zona; voltas do risco que se está a contar
            for (const auto& c : cuts) {
                glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
                screen(GL_ALWAYS, c->area.all ? kIn : 0, 0xFF, kIn);
                for (const pdoc::Loop& l : c->area.loops) {
                    const GLsizei n = static_cast<GLsizei>(l.xy.size() / 2);
                    turns(X, at, n, kTurns);
                    at += n;
                    glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
                    screen(GL_NOTEQUAL, l.off ? 0 : kIn, kTurns, kIn);
                    screen(GL_ALWAYS, 0, 0xFF, kTurns);
                }
                screen(c->keep ? GL_NOTEQUAL : GL_EQUAL, kHidden | kIn, kIn, kHidden);
            }
            screen(GL_ALWAYS, 0, 0xFF, kIn);
        }
        glStencilMask(0xFF);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glDisable(GL_STENCIL_TEST);
        glBindVertexArray(0);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

private:
    static constexpr GLuint kHidden = Strokes::kHidden;
    void turns(const Xform& X, GLint first, GLsizei count, GLuint bits) {
        float m[4];
        X.linear(m);
        bend_.set(X);
        glUniform4f(m_, m[0], m[1], m[2], m[3]);
        glUniform2f(o_, X.ox, X.oy);
        glStencilMask(bits);
        glStencilFunc(GL_ALWAYS, 0, 0xFF);
        glStencilOpSeparate(GL_FRONT, GL_KEEP, GL_KEEP, GL_INCR_WRAP);
        glStencilOpSeparate(GL_BACK, GL_KEEP, GL_KEEP, GL_DECR_WRAP);
        if (count >= 3) glDrawArrays(GL_TRIANGLE_FAN, first, count);
    }
    void screen(GLenum func, GLuint ref, GLuint mask, GLuint bits) {
        glUniform4f(m_, 1.f, 0.f, 0.f, 1.f);
        bend_.set(Xform{});
        glUniform2f(o_, 0.f, 0.f);
        glStencilMask(bits);
        glStencilFunc(func, static_cast<GLint>(ref), mask);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
    GLuint prog_ = 0, vao_ = 0, buf_ = 0;
    BendAt bend_;
    GLint m_ = -1, o_ = -1, size_ = -1;
};

}  // namespace studio::gl
