// Pinta na GPU as linhas de studio_wire.hpp: cada uma é um retângulo com a largura certa em píxeis, seja qual for a distância. Usa a profundidade que as
// peças acabaram de deixar, para o que está atrás ficar tapado.
#pragma once
#include <GLES3/gl3.h>

#include <cstddef>
#include <vector>

#include "studio_glstroke.hpp"
#include "studio_wire.hpp"

namespace studio::gl {

class Wires {
public:
    bool init() {
        lines_ = link("#version 300 es\nprecision highp float;\n"
                      "layout(location=0) in vec3 a; layout(location=1) in vec3 b; layout(location=2) in vec4 tint; layout(location=3) in float wide;\n"
                      "uniform mat4 look; uniform vec2 size; uniform float lift; out vec4 c; out vec2 q; out vec3 at; flat out float ball;\n"
                      "void main(){\n"
                      "  vec4 A = look * vec4(a, 1.0), B = look * vec4(b, 1.0); ball = a == b ? 1.0 : 0.0; float e = 1e-4;\n"
                      "  if (A.w < e && B.w < e) { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); return; }\n"
                      "  vec3 wa = a, wb = b;\n"
                      "  if (A.w < e) { float t = (e - A.w) / (B.w - A.w); A = mix(A, B, t); wa = mix(a, b, t); } else if (B.w < e) { float t = (e - B.w) / (A.w - B.w); B = mix(B, A, t); wb = mix(b, a, t); }\n"  // o que passa para trás de quem olha
                      "  vec2 k = vec2(gl_VertexID & 1, gl_VertexID >> 1), pa = A.xy / A.w * size, pb = B.xy / B.w * size, d = pb - pa; float n = length(d);\n"
                      "  d = n > 1e-4 ? d / n : vec2(1.0, 0.0); vec2 s = vec2(-d.y, d.x); vec4 P = k.x < 0.5 ? A : B; at = k.x < 0.5 ? wa : wb;\n"
                      "  vec2 off = (s * (k.y * 2.0 - 1.0) + d * (k.x * 2.0 - 1.0) * (ball > 0.5 ? 1.0 : 0.35)) * wide;\n"
                      "  q = k * 2.0 - 1.0; c = tint; gl_Position = vec4(P.xy + off / size * P.w, P.z - lift * P.w, P.w); }",
                      "#version 300 es\nprecision highp float;\nin vec4 c; in vec2 q; flat in float ball; in vec3 at; uniform float part, reach; uniform vec3 hub; out vec4 o;\n"
                      "void main(){ float a = c.a * part; if (reach > 0.0) { float f = max(0.0, 1.0 - distance(at, hub) / reach); a *= f * f; } if (ball > 0.5) { float r = length(q), w = fwidth(r); a *= clamp((1.0 - r) / w + 0.5, 0.0, 1.0); if (a <= 0.0) discard; } o = vec4(c.rgb * a, a); }");
        fills_ = link("#version 300 es\nprecision highp float;\nlayout(location=0) in vec3 a; layout(location=2) in vec4 tint; uniform mat4 look; uniform float lift; out vec4 c;\n"
                      "void main(){ c = tint; vec4 p = look * vec4(a, 1.0); p.z -= lift * p.w; gl_Position = p; }",
                      "#version 300 es\nprecision highp float;\nin vec4 c; uniform float part; out vec4 o; void main(){ o = vec4(c.rgb, 1.0) * (c.a * part); }");
        if (!lines_ || !fills_) return false;
        for (Sent& s : sent_) {
            glGenVertexArrays(2, s.vao);
            glGenBuffers(2, s.buffer);
            glBindVertexArray(s.vao[0]);
            glBindBuffer(GL_ARRAY_BUFFER, s.buffer[0]);
            const auto at = [](size_t o) { return reinterpret_cast<const void*>(o); };
            const GLsizei one = sizeof(wire::Line);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, one, at(offsetof(wire::Line, a)));
            glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, one, at(offsetof(wire::Line, b)));
            glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, one, at(offsetof(wire::Line, color)));
            glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, one, at(offsetof(wire::Line, wide)));
            for (GLuint i = 0; i < 4; ++i) { glEnableVertexAttribArray(i); glVertexAttribDivisor(i, 1); }
            glBindVertexArray(s.vao[1]);
            glBindBuffer(GL_ARRAY_BUFFER, s.buffer[1]);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Corner), at(0));
            glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Corner), at(12));
            glEnableVertexAttribArray(0); glEnableVertexAttribArray(2);
        }
        glBindVertexArray(0);
        return true;
    }
    void release() {
        for (Sent& s : sent_) { if (s.vao[0]) { glDeleteVertexArrays(2, s.vao); glDeleteBuffers(2, s.buffer); } s = {}; }
        if (lines_) glDeleteProgram(lines_);
        if (fills_) glDeleteProgram(fills_);
        lines_ = fills_ = 0;
    }
    /** Por cima do que se acabou de pintar, no mesmo alvo. [look]: do cenário para ele. */
    void draw(const wire::Sight& s, const world::Mat& look, int w, int h) {
        glDisable(GL_CULL_FACE);
        glEnable(GL_BLEND);
        glBlendEquation(GL_FUNC_ADD);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
        paint(sent_[0], s.ground, look, w, h, 0.f, 1.f, s.reach, s.hub);
        if (s.veil > 0.f) { glDepthFunc(GL_GREATER); paint(sent_[1], s.body, look, w, h, kLift, s.veil); glDepthFunc(GL_LEQUAL); }
        paint(sent_[1], s.body, look, w, h, kLift, 1.f);
        glDisable(GL_DEPTH_TEST);
        paint(sent_[2], s.tool, look, w, h, 0.f, 1.f);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
    }

private:
    static constexpr float kLift = 6e-4f;  // as linhas ficam um nada à frente das faces a que pertencem
    struct Corner { world::Vec at; uint32_t color; };
    struct Sent { std::shared_ptr<const wire::Marks> is; GLuint vao[2] = {0, 0}, buffer[2] = {0, 0}; GLsizei lines = 0, corners = 0; };
    static uint32_t bytes(uint32_t c) { return (c & 0xFF00FF00u) | (c >> 16 & 255u) | (c & 255u) << 16; }
    static void send(Sent& s, const std::shared_ptr<const wire::Marks>& m) {
        s.is = m;
        std::vector<wire::Line> l = m->lines;
        for (wire::Line& i : l) i.color = bytes(i.color);
        std::vector<Corner> t;
        for (const wire::Tri& i : m->fills) for (const world::Vec& v : i.at) t.push_back({v, bytes(i.color)});
        glBindBuffer(GL_ARRAY_BUFFER, s.buffer[0]);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(l.size() * sizeof(wire::Line)), l.data(), GL_DYNAMIC_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER, s.buffer[1]);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(t.size() * sizeof(Corner)), t.data(), GL_DYNAMIC_DRAW);
        s.lines = static_cast<GLsizei>(l.size()); s.corners = static_cast<GLsizei>(t.size());
    }
    void paint(Sent& s, const std::shared_ptr<const wire::Marks>& m, const world::Mat& look, int w, int h, float lift, float part, float reach = 0.f, world::Vec hub = {}) {
        if (!m) return;
        if (s.is != m) send(s, m);
        for (const bool line : {false, true}) {
            if (!(line ? s.lines : s.corners)) continue;
            const GLuint p = line ? lines_ : fills_;
            glUseProgram(p);
            glUniformMatrix4fv(glGetUniformLocation(p, "look"), 1, GL_FALSE, look.m.data());
            glUniform1f(glGetUniformLocation(p, "lift"), line ? lift * 1.5f : lift);
            glUniform1f(glGetUniformLocation(p, "part"), part);
            if (line) { glUniform2f(glGetUniformLocation(p, "size"), static_cast<float>(w), static_cast<float>(h)); glUniform1f(glGetUniformLocation(p, "reach"), reach); glUniform3f(glGetUniformLocation(p, "hub"), hub.x, hub.y, hub.z); }
            glBindVertexArray(s.vao[line ? 0 : 1]);
            if (line) glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, s.lines); else glDrawArrays(GL_TRIANGLES, 0, s.corners);
        }
        glBindVertexArray(0);
    }

    GLuint lines_ = 0, fills_ = 0;
    Sent sent_[3];
};

}  // namespace studio::gl
