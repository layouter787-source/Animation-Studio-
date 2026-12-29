// Leva os bocados de uma página aos seus sítios: a malha de studio_flex.hpp na GPU.
#pragma once
#include <GLES3/gl3.h>

#include <vector>

#include "studio_glstroke.hpp"

namespace studio::gl {

class Flexer {
public:
    bool init() {
        prog_ = link("#version 300 es\nprecision highp float; layout(location=0) in vec4 p; uniform vec2 size; out vec2 uv;\n"
                     "void main(){ uv = p.zw / size; gl_Position = vec4(p.xy / size * 2.0 - 1.0, 0.0, 1.0); }",
                     "#version 300 es\nprecision highp float; uniform sampler2D t; in vec2 uv; out vec4 c; void main(){ c = texture(t, uv); }");
        if (!prog_) return false;
        size_ = glGetUniformLocation(prog_, "size");
        glUseProgram(prog_);
        glUniform1i(glGetUniformLocation(prog_, "t"), 0);
        glGenSamplers(1, &soft_);
        for (const GLenum k : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glSamplerParameteri(soft_, k, GL_LINEAR);
        for (const GLenum k : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glSamplerParameteri(soft_, k, GL_CLAMP_TO_EDGE);
        glGenVertexArrays(1, &vao_);
        glGenBuffers(1, &buf_);
        glBindVertexArray(vao_);
        glBindBuffer(GL_ARRAY_BUFFER, buf_);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 0, nullptr);
        glBindVertexArray(0);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        return true;
    }
    void release() {
        if (prog_) glDeleteProgram(prog_);
        if (soft_) glDeleteSamplers(1, &soft_);
        if (vao_) glDeleteVertexArrays(1, &vao_);
        if (buf_) glDeleteBuffers(1, &buf_);
        prog_ = soft_ = vao_ = buf_ = 0;
    }
    /** Por cima do alvo ligado, que tem [w] x [h] como a página [tex]. */
    void draw(GLuint tex, const std::vector<float>& tri, int w, int h) {
        glUseProgram(prog_);
        glUniform2f(size_, static_cast<float>(w), static_cast<float>(h));
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, tex);
        glBindSampler(0, soft_);
        glDisable(GL_CULL_FACE);
        glBindVertexArray(vao_);
        glBindBuffer(GL_ARRAY_BUFFER, buf_);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(tri.size() * sizeof(float)), tri.data(), GL_STREAM_DRAW);
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(tri.size() / 4));
        glBindVertexArray(0);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glBindSampler(0, 0);
    }

private:
    GLuint prog_ = 0, soft_ = 0, vao_ = 0, buf_ = 0;
    GLint size_ = -1;
};

}  // namespace studio::gl
