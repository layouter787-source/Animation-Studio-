// As marcas de studio_marks.hpp na GPU: um retângulo por marca, com a borda suave calculada píxel a píxel.
#pragma once
#include <GLES3/gl3.h>
#include <cstddef>
#include <vector>

#include "studio_glstroke.hpp"
#include "studio_marks.hpp"

namespace studio::gl {

class Marks {
public:
    bool init() {
        const char* vs =
            "#version 300 es\nprecision highp float;\n"
            "layout(location=0) in vec4 line; layout(location=1) in float r; layout(location=2) in vec4 argb;\n"
            "uniform vec3 size; flat out vec4 l; flat out float w; flat out vec4 col; out vec2 at;\n"
            "void main(){ vec2 q = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1));\n"
            "  at = mix(min(line.xy, line.zw) - r - 1.0, max(line.xy, line.zw) + r + 1.0, q); l = line; w = r;\n"
            "  col = vec4(argb.zyx, 1.0) * argb.w;\n"  // os bytes de 0xAARRGGBB chegam como B, G, R, A
            "  vec2 p = at / size.xy * 2.0 - 1.0; gl_Position = vec4(p.x, p.y * size.z, 0.0, 1.0); }";
        const char* fs =
            "#version 300 es\nprecision highp float;\n"
            "flat in vec4 l; flat in float w; flat in vec4 col; in vec2 at; out vec4 c;\n"
            "void main(){ vec2 d = l.zw - l.xy; float n = dot(d, d);\n"
            "  float t = n > 0.0 ? clamp(dot(at - l.xy, d) / n, 0.0, 1.0) : 0.0;\n"
            "  c = col * clamp(w + 0.5 - length(at - l.xy - d*t), 0.0, 1.0); }";
        program_ = link(vs, fs);
        if (!program_) return false;
        size_ = glGetUniformLocation(program_, "size");
        glGenVertexArrays(1, &vao_);
        glGenBuffers(1, &buf_);
        glBindVertexArray(vao_);
        glBindBuffer(GL_ARRAY_BUFFER, buf_);
        const GLsizei s = sizeof(marks::Mark);
        glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, s, nullptr);
        glVertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, s, reinterpret_cast<const void*>(offsetof(marks::Mark, r)));
        glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, s, reinterpret_cast<const void*>(offsetof(marks::Mark, argb)));
        for (GLuint i = 0; i < 3; ++i) { glEnableVertexAttribArray(i); glVertexAttribDivisor(i, 1); }
        glBindVertexArray(0);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        return true;
    }
    void release() {
        if (program_) glDeleteProgram(program_);
        if (vao_) glDeleteVertexArrays(1, &vao_);
        if (buf_) glDeleteBuffers(1, &buf_);
        program_ = vao_ = buf_ = 0;
    }
    /** Por cima do que está no alvo atual, de w x h. [flip]: a primeira linha é a de baixo (janela). */
    void draw(const std::vector<marks::Mark>& all, int w, int h, bool flip) {
        if (all.empty()) return;
        blendFor(canvas::Layer::OVER);
        glUseProgram(program_);
        glUniform3f(size_, static_cast<float>(w), static_cast<float>(h), flip ? -1.f : 1.f);
        glBindVertexArray(vao_);
        glBindBuffer(GL_ARRAY_BUFFER, buf_);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(all.size() * sizeof(marks::Mark)), all.data(), GL_STREAM_DRAW);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, static_cast<GLsizei>(all.size()));
        glBindVertexArray(0);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

private:
    GLuint program_ = 0, vao_ = 0, buf_ = 0;
    GLint size_ = -1;
};

}  // namespace studio::gl
