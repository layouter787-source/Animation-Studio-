// Pinta um cenário 3D (studio_scenery.hpp) na GPU, numa textura só dele, transparente onde não há nada: quem monta o filme põe-na no seu lugar entre as
// folhas. As peças enviam-se uma vez; de imagem para imagem só vão os lugares e os ossos, e dobrar pelos ossos faz-se na placa.
#pragma once
#include <GLES3/gl3.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <vector>

#include "studio_glport.hpp"
#include "studio_glcinema.hpp"
#include "studio_glstroke.hpp"
#include "studio_light.hpp"
#include "studio_scenery.hpp"
#include "studio_world.hpp"

namespace studio::gl {

class Worlds {
public:
    bool init() {
        const char* vs =
            "#version 300 es\nprecision highp float; precision highp int; precision highp sampler2D;\n"
            "layout(location=0) in vec3 at; layout(location=1) in vec3 normal; layout(location=2) in vec2 uv; layout(location=3) in vec4 tint;\n"
            "layout(location=4) in uvec4 bone; layout(location=5) in vec4 weight;\n"
            "uniform mat4 place, look; uniform int masked; uniform mat3 faces; uniform sampler2D bones; uniform int bent; uniform vec3 grow;\n"
            "out vec3 n, p, q3, w3; out vec2 t; out vec4 c;\n"
            "mat4 one(uint i){ int r = int(i); return mat4(texelFetch(bones, ivec2(0,r), 0), texelFetch(bones, ivec2(1,r), 0), texelFetch(bones, ivec2(2,r), 0), texelFetch(bones, ivec2(3,r), 0)); }\n"
            "void main(){\n"
            "  vec4 q; if (bent == 1) { mat4 m = one(bone.x)*weight.x + one(bone.y)*weight.y + one(bone.z)*weight.z + one(bone.w)*weight.w; q = m * vec4(at, 1.0); n = mat3(m) * normal; }\n"
            "  else { q = place * vec4(at, 1.0); n = faces * normal; }\n"
            "  q3 = at * grow; w3 = normal / grow; p = q.xyz; t = uv; c = tint; if (masked == 1) { c.rgb *= uv.x * uv.x; t = vec2(0); } gl_Position = look * vec4(q.xyz, 1.0); }";
        // a cor conta-se em luz (studio_light.hpp) e só no fim passa a cor de ecrã
        const std::string fragment = std::string("#version 300 es\nprecision highp float;\n") + light::kGlsl +
            "in vec3 n, p, q3, w3; in vec2 t; in vec4 c; uniform mat3 faces; uniform vec3 grow; uniform int wrapped; uniform vec4 haze; uniform sampler2D image, finish, bump, corner, lamp; uniform highp sampler2DShadow dark; uniform mat4 sun; uniform float reach; uniform vec4 color, how; uniform vec3 glow, eye; uniform float cut; uniform int flat_, glass, raise, smoke; out vec4 o;\n"
            "vec3 shown(vec3 v){ v = clamp(v, 0.0, 1.0); return mix(v * 12.92, 1.055 * pow(max(v, vec3(1e-6)), vec3(1.0/2.4)) - 0.055, step(0.0031308, v)); }\n"
            "void main(){\n"
            "  vec4 paper; vec3 f, w = vec3(0.0), m = vec3(0.0, 0.0, 1.0);\n"
            // embrulhada: vem dos três lados, e onde se encontram misturam-se. O que quase não se vê nem se lê
            "  if (wrapped == 1) { vec3 s = normalize(w3), a = abs(s); w = a*a*a; w *= w; w /= w.x + w.y + w.z; w = max(w - 0.03, 0.0); w /= w.x + w.y + w.z; paper = vec4(0.0); f = m = vec3(0.0);\n"
            "    vec3 dx = dFdx(q3), dy = dFdy(q3); vec2 F = vec2(1.0, -1.0);\n"
            "    if (w.x > 0.0) { vec2 u = q3.zy*F, x = dx.zy*F, y = dy.zy*F; paper += w.x*textureGrad(image, u, x, y); f += w.x*textureGrad(finish, u, x, y).rgb; vec3 b = textureGrad(bump, u, x, y).rgb*2.0 - 1.0; b.xy *= how.z; m += w.x*vec3(s.x*b.z, s.y + b.y, s.z + b.x); }\n"
            "    if (w.y > 0.0) { vec2 u = q3.xz, x = dx.xz, y = dy.xz; paper += w.y*textureGrad(image, u, x, y); f += w.y*textureGrad(finish, u, x, y).rgb; vec3 b = textureGrad(bump, u, x, y).rgb*2.0 - 1.0; b.xy *= how.z; m += w.y*vec3(s.x + b.x, s.y*b.z, s.z - b.y); }\n"
            "    if (w.z > 0.0) { vec2 u = q3.xy*F, x = dx.xy*F, y = dy.xy*F; paper += w.z*textureGrad(image, u, x, y); f += w.z*textureGrad(finish, u, x, y).rgb; vec3 b = textureGrad(bump, u, x, y).rgb*2.0 - 1.0; b.xy *= how.z; m += w.z*vec3(s.x + b.x, s.y + b.y, s.z*b.z); } m = normalize(faces*(m*grow)); }\n"
            "  else { paper = texture(image, t); f = texture(finish, t).rgb; }\n"
            "  float veiled = paper.r; if (smoke == 1) paper = vec4(1.0);\n"
            "  vec4 k = color * c * paper; if (k.a < cut) discard; if (glass == 0) k.a = 1.0;\n"
            "  vec3 shine = glow * texture(lamp, t).rgb;\n"
            "  if (flat_ == 0) { vec3 g = normalize(n); if (smoke == 1) { float d = dot(g, normalize(eye - p)); k.a *= d*d*(0.25 + 0.75*veiled); } float sunny = lit(dark, sun, p, gl_FrontFacing ? g : -g, reach); if (wrapped == 0) m = g; if (raise == 1) m = raised(m, p, t, (texture(bump, t).rgb * 2.0 - 1.0) * vec3(how.zz, 1.0)); if (!gl_FrontFacing) m = -m;\n"
            "    vec3 e = normalize(eye - p), more = many > 0 ? lamps(k.rgb, how.x * f.b, how.y * f.g, p, m, e) : vec3(0.0);\n"
            "    k.rgb = shade(k.rgb, how.x * f.b, how.y * f.g, 1.0 + (texture(corner, t).r - 1.0) * how.w, sunny, m, e) + more + shine;\n"
            "    if (haze.a > 0.0) k.rgb = mix(haze.rgb, k.rgb, exp(-haze.a * distance(eye, p))); k.rgb = develop(k.rgb); }\n"
            "  else k.rgb += shine;\n"
            "  if (k.a <= 0.0) discard; o = vec4(shown(k.rgb) * k.a, k.a); }";
        const char* const fs = fragment.c_str();
        prog_ = link(vs, fs);
        night_ = link(vs, "#version 300 es\nprecision highp float;\nin vec2 t; in vec4 c; uniform sampler2D image; uniform float cut, alpha; void main(){ if (cut > 0.0 && texture(image, t).a * c.a * alpha < cut) discard; }");
        card_ = link("#version 300 es\nprecision highp float;\nuniform vec4 spot[4]; out vec2 t; void main(){ t = vec2(gl_VertexID & 1, gl_VertexID >> 1); gl_Position = spot[gl_VertexID]; }",
                     "#version 300 es\nprecision highp float;\nin vec2 t; uniform sampler2D image; uniform float alpha; uniform int dark; out vec4 o; void main(){ o = texture(image, t) * alpha; if (o.a <= 0.0 || (dark == 1 && o.a < 0.5)) discard; }");
        const std::string heaven = std::string("#version 300 es\nprecision highp float;\n") + light::kGlsl + light::kSky;
        air_ = link("#version 300 es\nprecision highp float;\nuniform mat3 turn; uniform vec2 open; out vec3 d; void main(){ vec2 q = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1))*4.0 - 1.0; d = turn * vec3(q*open, -1.0); gl_Position = vec4(q, 1.0, 1.0); }", heaven.c_str());
        if (!prog_ || !night_ || !card_ || !air_ || !cinema_.init()) return false;
        turn_ = glGetUniformLocation(air_, "turn"); open_ = glGetUniformLocation(air_, "open"); airMood_ = glGetUniformLocation(air_, "mood[0]"); airInk_ = glGetUniformLocation(air_, "heaven"); airLook_ = glGetUniformLocation(air_, "seen");
        glUseProgram(card_);
        glUniform1i(glGetUniformLocation(card_, "image"), 0);
        spot_ = glGetUniformLocation(card_, "spot"); cardAlpha_ = glGetUniformLocation(card_, "alpha"); cardDark_ = glGetUniformLocation(card_, "dark");
        glGenVertexArrays(1, &none_);
        const auto find = [](GLuint p) { const auto at = [&](const char* n) { return glGetUniformLocation(p, n); }; return Stand{at("place"), at("look"), at("faces"), at("bent")}; };
        day_ = find(prog_); shadow_ = find(night_);
        glUseProgram(night_);
        glUniform1i(glGetUniformLocation(night_, "image"), 0);
        glUniform1i(glGetUniformLocation(night_, "bones"), 1);
        darkCut_ = glGetUniformLocation(night_, "cut"); darkAlpha_ = glGetUniformLocation(night_, "alpha");
        const auto u = [&](const char* n) { return glGetUniformLocation(prog_, n); };
        color_ = u("color"); glow_ = u("glow"); eye_ = u("eye"); cut_ = u("cut"); flat_ = u("flat_"); glass_ = u("glass"); smoke_ = u("smoke");
        glUseProgram(prog_);
        glUniform1i(u("image"), 0);
        glUniform1i(u("bones"), 1);
        glUniform1i(u("dark"), 6);
        sun_ = u("sun"); reach_ = u("reach"); how_ = u("how"); masked_ = u("masked"); raise_ = u("raise"); grow_ = u("grow"); wrapped_ = u("wrapped"); haze_ = u("haze"); mood_ = u("mood[0]"); many_ = u("many"); lampAt_ = u("lampAt[0]"); lampInk_ = u("lampInk[0]");
        for (GLint i = 0; i < 4; ++i) glUniform1i(u(std::array<const char*, 4>{"finish", "bump", "corner", "lamp"}[static_cast<size_t>(i)]), 2 + i);
        glGenTextures(1, &white_);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, white_);
        const uint8_t w[4] = {255, 255, 255, 255};
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, w);
        for (const GLenum q : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, q, GL_NEAREST);
        glGenTextures(1, &bones_);
        glBindTexture(GL_TEXTURE_2D, bones_);
        for (const GLenum q : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, q, GL_NEAREST);
        for (const GLenum q : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, q, GL_CLAMP_TO_EDGE);
        glGetIntegerv(GL_MAX_TEXTURE_SIZE, &most_);
        return true;
    }
    void release() {
        for (auto& h : held_) drop(h.second);
        held_.clear();
        unsize();
        if (prog_) glDeleteProgram(prog_);
        if (night_) glDeleteProgram(night_);
        if (dark_) glDeleteTextures(1, &dark_);
        if (darkFbo_) glDeleteFramebuffers(1, &darkFbo_);
        if (card_) glDeleteProgram(card_);
        if (air_) glDeleteProgram(air_);
        air_ = 0;
        cinema_.release();
        if (none_) glDeleteVertexArrays(1, &none_);
        night_ = dark_ = darkFbo_ = card_ = none_ = 0;
        if (white_) glDeleteTextures(1, &white_);
        if (bones_) glDeleteTextures(1, &bones_);
        prog_ = white_ = bones_ = 0;
        if (clayVao_) { glDeleteVertexArrays(1, &clayVao_); const GLuint b[2] = {clayDots_, clayIndex_}; glDeleteBuffers(2, b); clayVao_ = 0; }
    }
    /**
     * Pinta [r] (que se conhece por [id]) em [out], uma textura RGBA8 de [width] x [height] com a primeira linha em cima.
     * Muda o alvo, a janela e os estados da profundidade: ao sair ficam desligados, mas o alvo é de quem chama voltar a pôr.
     */
    bool draw(int64_t id, const std::shared_ptr<const scenery::Ready>& r, const scenery::Shot& s, GLuint out, int width, int height, const std::vector<scenery::Pin>& pins = {}) {
        if (!r) return false;
        const float slow = Cinema::kShutter / 24.f;
        if (!film || !r->world.cinema || !cinema_.drags() || r->length <= 0.f || s.time + slow > r->length) return draw(id, r, s, scenery::view(*r, s), 1e30f, 0.f, out, width, height, pins);
        // no filme, o que se mexe depressa arrasta-se: soma-se o que se passa enquanto a câmara está aberta
        const int steps = steps_of(*r, s, slow, width, height);
        if (steps < 2) return draw(id, r, s, scenery::view(*r, s), 1e30f, 0.f, out, width, height, pins);
        for (int k = 0; k < steps; ++k) {
            scenery::Shot q = s;
            q.time += slow * static_cast<float>(k) / static_cast<float>(steps);
            shine_ = false;
            const bool ok = draw(id, r, q, scenery::view(*r, q), 1e30f, 0.f, out, width, height, pins);
            shine_ = true;
            if (!ok) return false;
            cinema_.add(out, k, steps);
        }
        cinema_.sum(out);
        cinema_.bloom(out);
        return true;
    }
    bool film = false;  // é para um ficheiro, e não para o ecrã: pode demorar
    /** Com a vista já feita ([v]); [closest], [farthest]: o que tem de caber, além das peças; [over]: o que se pinta ainda com a profundidade delas. */
    bool draw(int64_t id, const std::shared_ptr<const scenery::Ready>& r, const scenery::Shot& s, const scenery::View& v, float closest, float farthest, GLuint out, int width, int height, const std::vector<scenery::Pin>& pins,
              const std::function<void(const world::Mat&)>& over = {}, const scenery::Live* live = nullptr, int seat = -1) {
        if (!r || width < 1 || height < 1 || !size(width, height)) return false;
        const world::World* const w = &r->world;
        Held& h = send(id, r);
        clay_ = nullptr;
        if (live && seat >= 0 && !live->dots.empty()) { clay_ = live; claySeat_ = static_cast<size_t>(seat); knead(*live); }
        const std::vector<world::Mat>& pose = v.pose;
        const world::Mat& back = v.back;
        mirrored_ = v.mirrored;
        // o mais perto e o mais longe que há: a profundidade gasta-se só entre os dois
        float near = closest, far = farthest;
        for (const Piece& p : h.pieces) {
            const world::Node& o = w->nodes[p.node];
            const world::Mat m = o.bones < 0 ? pose[p.node] : pose[static_cast<size_t>(w->bones[static_cast<size_t>(o.bones)].nodes.empty() ? static_cast<int>(p.node) : w->bones[static_cast<size_t>(o.bones)].nodes[0])];
            const float big = std::sqrt(std::max({world::dot(col(m, 0), col(m, 0)), world::dot(col(m, 1), col(m, 1)), world::dot(col(m, 2), col(m, 2))}));
            const float r = p.reach * big * (o.bones < 0 ? 1.f : 2.f), d = -back.point(m.point(o.bones < 0 ? p.middle : world::Vec{})).z;
            near = std::min(near, d - r);
            far = std::max(far, d + r);
        }
        for (const scenery::Pin& p : pins) if (p.tex && p.opacity > 0.f) for (const world::Vec& e : p.at) { const float d = -back.point(e).z; near = std::min(near, std::max(d, far / 4000.f)); far = std::max(far, d); }
        far = std::max(far * 1.01f, 1e-3f);
        near = std::max(near * 0.99f, far / 4000.f);
        const world::Mat lens = scenery::lens(v, s, width, height, near, far), look = lens * back;

        const light::Mood& mood = light::mood(w->mood);
        // no filme, as sombras gastam-se no que a câmara vê: numa cena grande, as de perto ficavam em degraus
        const float wide = std::min(h.is->reach, std::max(h.is->reach * 0.05f, v.plane * 1.3f));
        const bool close = film && wide < h.is->reach * 0.7f;
        const world::Vec ahead{-back.m[2], -back.m[6], -back.m[10]};
        const world::Mat sun = shade(*w, h, pose, h.is->length > 0.f ? s.time : 0.f, pins, v.eye + ahead * v.plane, close ? wide : 0.f);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
        gl::port(0, 0, width, height);
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_BLEND);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
        glDepthMask(GL_TRUE);
        glClearColor(0, 0, 0, 0);
        glClearDepthf(1.f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glUseProgram(prog_);
        glUniformMatrix4fv(day_.look, 1, GL_FALSE, look.m.data());
        glUniformMatrix4fv(sun_, 1, GL_FALSE, sun.m.data());
        glUniform1f(reach_, close ? wide : h.is->reach);
        glActiveTexture(GL_TEXTURE6);
        glBindTexture(GL_TEXTURE_2D, dark_);
        glUniform3f(eye_, v.eye.x, v.eye.y, v.eye.z);
        glUniform3fv(mood_, 8, mood.sun);
        glUniform4f(haze_, mood.edge[0], mood.edge[1], mood.edge[2], w->sky ? mood.mist / (h.is->reach * 20.f) : 0.f);
        {
            light::Lamp all[light::kLamps];
            const int n = scenery::lit(*h.is, pose, all);
            float at[light::kLamps * 4], ink[light::kLamps * 3];
            for (int i = 0; i < n; ++i) { at[i * 4] = all[i].at.x; at[i * 4 + 1] = all[i].at.y; at[i * 4 + 2] = all[i].at.z; at[i * 4 + 3] = all[i].wide; std::copy(all[i].ink, all[i].ink + 3, ink + i * 3); }
            glUniform1i(many_, n);
            if (n) { glUniform4fv(lampAt_, n, at); glUniform3fv(lampInk_, n, ink); }
        }
        // primeiro o que tapa, do mais perto para o mais longe (o que fica tapado já nem se ilumina); depois o que se vê através, do mais longe para o mais perto
        struct Thin { const Piece* piece; const scenery::Pin* pin; };
        std::vector<std::pair<float, Thin>> clear;
        if (clay_) paintClay(*w, pose);
        std::vector<std::pair<float, const Piece*>> solid;
        for (const Piece& p : h.pieces) {
            const world::Mat& m = pose[p.node];
            const float z = back.point(m.point(p.middle)).z;
            if (glassy(*w, p)) { clear.push_back({z, {&p, nullptr}}); continue; }
            const float big = std::sqrt(std::max({world::dot(col(m, 0), col(m, 0)), world::dot(col(m, 1), col(m, 1)), world::dot(col(m, 2), col(m, 2))}));
            solid.push_back({z + p.reach * big, &p});  // onde começa: o chão, que é enorme, começa atrás de nós
        }
        // o que é grande de mais para caber à frente (chão, serras) fica para o fim
        for (auto& p : solid) if (p.first > 0.f) p.first = -1e30f + p.first;
        std::stable_sort(solid.begin(), solid.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        for (const auto& p : solid) paint(*w, h, *p.second, pose);
        if (w->sky) { air(mood, v, look, width, height, s.time); glUseProgram(prog_); }
        for (const scenery::Pin& p : pins) if (p.tex && p.opacity > 0.f) clear.push_back({-p.deep * v.plane, {nullptr, &p}});
        std::stable_sort(clear.begin(), clear.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        if (!clear.empty()) {
            glEnable(GL_BLEND);
            glBlendEquation(GL_FUNC_ADD);
            glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
            glDepthMask(GL_FALSE);
            for (const auto& p : clear) {
                if (p.second.pin) { card(*p.second.pin, look, false); glUseProgram(prog_); }
                else paint(*w, h, *p.second.piece, pose);
            }
            glDepthMask(GL_TRUE);
        }
        if (over) over(look);
        glActiveTexture(GL_TEXTURE6);
        glBindTexture(GL_TEXTURE_2D, 0);  // na próxima imagem volta a ser onde se pinta
        glActiveTexture(GL_TEXTURE0);
        glBindVertexArray(0);
        glDisable(GL_CULL_FACE);
        glDisable(GL_DEPTH_TEST);
        glFrontFace(GL_CCW);
        if (w->cinema) { cinema_.keep(fbo_, width, height); glBindFramebuffer(GL_FRAMEBUFFER, fbo_); }
        const GLenum depth = GL_DEPTH_ATTACHMENT;
        glInvalidateFramebuffer(GL_FRAMEBUFFER, 1, &depth);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, plain_);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, out, 0);
        glBlitFramebuffer(0, 0, width, height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        const GLenum color = GL_COLOR_ATTACHMENT0;
        glInvalidateFramebuffer(GL_READ_FRAMEBUFFER, 1, &color);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        if (w->cinema) { cinema_.corners(out, lens, wide * 0.05f); if (shine_) cinema_.bloom(out); }
        return true;
    }
    /** Deita fora os cenários que não se pintaram desde a última vez. */
    void trim() { for (auto it = held_.begin(); it != held_.end();) if (it->second.used) { it->second.used = false; ++it; } else { drop(it->second); it = held_.erase(it); } if (held_.empty()) unsize(); }

private:
    /** Quantas imagens fazem o arrasto de um frame: as que o que anda mais depressa pede. Parado, uma; e nunca se veem os degraus. */
    static int steps_of(const scenery::Ready& r, const scenery::Shot& s, float slow, int width, int height) {
        scenery::Shot late = s;
        late.time += slow;
        const scenery::View a = scenery::view(r, s), b = scenery::view(r, late);
        const world::Mat from = scenery::lens(a, s, width, height, 0.01f, 1e4f) * a.back, to = scenery::lens(b, late, width, height, 0.01f, 1e4f) * b.back;
        const auto spot = [&](const world::Mat& m, world::Vec p, float o[2]) {
            const float w = m.m[3] * p.x + m.m[7] * p.y + m.m[11] * p.z + m.m[15];
            if (w < 0.02f) return false;
            o[0] = (m.m[0] * p.x + m.m[4] * p.y + m.m[8] * p.z + m.m[12]) / w; o[1] = (m.m[1] * p.x + m.m[5] * p.y + m.m[9] * p.z + m.m[13]) / w;
            return std::fabs(o[0]) < 1.1f && std::fabs(o[1]) < 1.1f;
        };
        float most = 0.f;
        for (size_t i = 0; i < r.world.nodes.size(); ++i) if (r.world.nodes[i].mesh >= 0) for (const world::Part& p : r.world.meshes[static_cast<size_t>(r.world.nodes[i].mesh)]->parts) {
            const size_t each = std::max<size_t>(1, p.at.size() / 6);
            for (size_t k = 0; k < p.at.size(); k += each) {
                float x[2], y[2];
                const bool in = spot(from, a.pose[i].point(p.at[k]), x);
                if (!spot(to, b.pose[i].point(p.at[k]), y) || !in) continue;
                most = std::max(most, std::hypot((x[0] - y[0]) * static_cast<float>(width), (x[1] - y[1]) * static_cast<float>(height)) * 0.5f);
            }
        }
        const float each = std::max(2.f, static_cast<float>(height) / 180.f);
        return most < each * 0.25f ? 1 : std::max(4, std::min(Cinema::kSteps, static_cast<int>(std::ceil(most / each)) + 1));
    }
    struct Piece { size_t node = 0; const world::Part* part = nullptr; GLuint vao = 0, buffers[2] = {0, 0}; int count = 0; world::Vec middle; float reach = 0; };
    using Skin = std::tuple<std::shared_ptr<const png::Image>, bool, bool, bool, bool>;
    struct Held {
        std::shared_ptr<const scenery::Ready> is;
        std::vector<Piece> pieces;
        std::map<std::shared_ptr<const world::Mesh>, std::vector<Piece>> sent;  // cada peça envia-se uma vez, mesmo em vários sítios
        std::vector<GLuint> pictures;     // a par das imagens do cenário
        std::map<Skin, GLuint> skins;     // as que são mesmo diferentes
        bool used = false;
    };
    static world::Vec col(const world::Mat& m, size_t c) { return {m.m[c * 4], m.m[c * 4 + 1], m.m[c * 4 + 2]}; }
    static bool glassy(const world::World& w, const Piece& p) { return p.part->material >= 0 && w.materials[static_cast<size_t>(p.part->material)].glass; }
    static void drop(const Piece& p) { glDeleteVertexArrays(1, &p.vao); glDeleteBuffers(2, p.buffers); }
    static void drop(Held& h) {
        for (const auto& o : h.sent) for (const Piece& p : o.second) drop(p);
        for (const auto& t : h.skins) glDeleteTextures(1, &t.second);
    }
    /** Uma folha dentro do cenário; [dark]: a sombra dela. */
    void card(const scenery::Pin& p, const world::Mat& to, bool dark) {
        glUseProgram(card_);
        float at[16];
        for (size_t i = 0; i < 4; ++i) for (size_t k = 0; k < 4; ++k) at[i * 4 + k] = to.m[k] * p.at[i].x + to.m[4 + k] * p.at[i].y + to.m[8 + k] * p.at[i].z + to.m[12 + k];
        glUniform4fv(spot_, 4, at);
        glUniform1f(cardAlpha_, p.opacity);
        glUniform1i(cardDark_, dark);
        glDisable(GL_CULL_FACE);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, p.tex);
        for (const GLenum q : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, q, GL_LINEAR);
        for (const GLenum q : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, q, GL_CLAMP_TO_EDGE);
        glBindVertexArray(none_);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        for (const GLenum q : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, q, GL_NEAREST);
    }
    /** O céu, onde ainda não há nada. */
    void air(const light::Mood& m, const scenery::View& v, const world::Mat& look, int width, int height, float time) {
        (void)look;
        const world::Mat out = world::inverse(v.back);
        const float turn[9] = {out.m[0], out.m[1], out.m[2], out.m[4], out.m[5], out.m[6], out.m[8], out.m[9], out.m[10]}, up = std::tan(v.yfov * 0.5f);
        glUseProgram(air_);
        glUniformMatrix3fv(turn_, 1, GL_FALSE, turn);
        glUniform2f(open_, up * static_cast<float>(width) / static_cast<float>(height), -up);  // pinta-se de cabeça para baixo
        glUniform3fv(airMood_, 8, m.sun);
        glUniform3fv(airInk_, 3, m.top);
        glUniform4f(airLook_, m.disc, m.stars, m.clouds, time);
        glDisable(GL_CULL_FACE);
        glDepthMask(GL_FALSE);
        glBindVertexArray(none_);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glDepthMask(GL_TRUE);
    }
    struct Stand { GLint place = -1, look = -1, faces = -1, bent = -1; };
    /** Põe a peça no seu lugar, ou manda os ossos que a dobram. */
    bool stand(const world::World& w, const Piece& p, const std::vector<world::Mat>& pose, const Stand& to) {
        const world::Node& o = w.nodes[p.node];
        const world::Mat& m = pose[p.node];
        const bool bent = o.bones >= 0 && !p.part->bone.empty();
        if (!bent) { standAt(m, to); return true; }
        {
            const std::vector<world::Mat> by = w.bend(w.bones[static_cast<size_t>(o.bones)], pose);
            if (by.empty() || static_cast<int>(by.size()) > most_) return false;
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, bones_);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, 4, static_cast<GLsizei>(by.size()), 0, GL_RGBA, GL_FLOAT, by[0].m.data());
        }
        glUniform1i(to.bent, 1);
        return true;
    }
    static void standAt(const world::Mat& m, const Stand& to) {
        {
            const world::Vec x = col(m, 0), y = col(m, 1), z = col(m, 2), r0 = world::cross(y, z), r1 = world::cross(z, x), r2 = world::cross(x, y);
            const float s = world::dot(world::cross(x, y), z) < 0 ? -1.f : 1.f;
            const float n[9] = {r0.x * s, r0.y * s, r0.z * s, r1.x * s, r1.y * s, r1.z * s, r2.x * s, r2.y * s, r2.z * s};
            glUniformMatrix3fv(to.faces, 1, GL_FALSE, n);
            glUniformMatrix4fv(to.place, 1, GL_FALSE, m.m.data());
        }
        glUniform1i(to.bent, 0);
    }
    // ---------- o barro ----------
    /** Manda o que se está a esculpir. Os pontos vão todos para um sítio novo de cada vez: esperar que a GPU largasse os velhos custava mais. */
    void knead(const scenery::Live& c) {
        if (!clayVao_) { glGenVertexArrays(1, &clayVao_); GLuint b[2]; glGenBuffers(2, b); clayDots_ = b[0]; clayIndex_ = b[1]; clayForm_ = clayStir_ = 0; }
        glBindVertexArray(clayVao_);
        glBindBuffer(GL_ARRAY_BUFFER, clayDots_);
        using Dot = scenery::Live::Dot;
        if (clayForm_ != c.form) {
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, clayIndex_);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(c.index.size() * 4), c.index.data(), GL_STATIC_DRAW);
            const auto from = [](size_t o) { return reinterpret_cast<const void*>(o); };
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Dot), from(offsetof(Dot, at)));
            glVertexAttribPointer(1, 4, GL_INT_2_10_10_10_REV, GL_TRUE, sizeof(Dot), from(offsetof(Dot, normal)));
            glEnableVertexAttribArray(0); glEnableVertexAttribArray(1);
            glVertexAttribPointer(2, 1, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Dot), from(offsetof(Dot, tint)));
            glEnableVertexAttribArray(2);
            clayForm_ = c.form; clayStir_ = 0;
        }
        if (clayStir_ != c.stir) { glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(c.dots.size() * sizeof(Dot)), c.dots.data(), GL_STREAM_DRAW); clayStir_ = c.stir; }
        glBindVertexArray(0);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }
    void paintClay(const world::World& w, const std::vector<world::Mat>& pose) {
        static const world::Material plain;
        standAt(pose[claySeat_], day_);
        for (GLuint i = 0; i < 5; ++i) { glActiveTexture(i < 4 ? GL_TEXTURE2 + i : GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, white_); }
        glUniform1i(raise_, 0);
        glUniform1i(wrapped_, 0);
        glUniform1i(masked_, 1);
        glDisable(GL_CULL_FACE);
        glFrontFace(mirrored_ ? GL_CCW : GL_CW);
        glVertexAttribI4ui(4, 0, 0, 0, 0);
        glVertexAttrib4f(3, 1, 1, 1, 1);
        glBindVertexArray(clayVao_);
        for (const scenery::Live::Run& r : clay_->runs) {
            const world::Material& k = r.material >= 0 ? w.materials[static_cast<size_t>(r.material)] : plain;
            glUniform4f(color_, k.color[0] * k.body[0], k.color[1] * k.body[1], k.color[2] * k.body[2], 1.f);  // a esculpir vê-se sempre inteira, mesmo que seja de vidro
            glUniform3fv(glow_, 1, k.glow.data());
            glUniform1f(cut_, k.cut);
            glUniform1i(flat_, k.flat);
            glUniform1i(glass_, 0);
            glUniform1i(smoke_, 0);
            glUniform4f(how_, k.metal, k.rough, k.bumpy, k.corners);
            glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(r.count), GL_UNSIGNED_INT, reinterpret_cast<const void*>(r.first * 4));
        }
        glUniform1i(masked_, 0);
    }
    /** O cenário visto do sol, para as sombras; devolve por onde ele o vê. Vidros não fazem sombra. */
    world::Mat shade(const world::World& w, const Held& h, const std::vector<world::Mat>& pose, float time, const std::vector<scenery::Pin>& pins, world::Vec at, float close) {
        const light::Mood& mood = light::mood(w.mood);
        world::Mat sun = light::fromSun(mood, h.is->middle, h.is->reach);
        if (close > 0.f) {
            sun = light::fromSun(mood, at, close, h.is->reach + std::sqrt(world::dot(at - h.is->middle, at - h.is->middle)));
            for (const int k : {12, 13}) sun.m[static_cast<size_t>(k)] = std::round(sun.m[static_cast<size_t>(k)] * light::kDark * 0.5f) / (light::kDark * 0.5f);  // de ponto em ponto, para a beira não tremer
        }
        const uint64_t stir = clay_ ? clay_->stir : 0;
        if (dark_ && darkOf_.lock() == h.is && darkAt_ == time && darkStir_ == stir && darkSun_ == sun.m) return sun;  // andar à volta não mexe nas sombras
        if (pins.empty()) darkOf_ = h.is; else darkOf_.reset();  // um desenho muda de imagem para imagem, e a sombra dele também
        darkAt_ = time; darkStir_ = stir; darkSun_ = sun.m;
        if (!dark_) {
            glGenTextures(1, &dark_);
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, dark_);
            glTexStorage2D(GL_TEXTURE_2D, 1, GL_DEPTH_COMPONENT24, light::kDark, light::kDark);
            for (const GLenum q : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, q, GL_LINEAR);
            for (const GLenum q : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, q, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
            glGenFramebuffers(1, &darkFbo_);
            glBindFramebuffer(GL_FRAMEBUFFER, darkFbo_);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, dark_, 0);
            const GLenum none = GL_NONE;
            glDrawBuffers(1, &none);
            glReadBuffer(GL_NONE);
        }
        glActiveTexture(GL_TEXTURE6);
        glBindTexture(GL_TEXTURE_2D, 0);
        glBindFramebuffer(GL_FRAMEBUFFER, darkFbo_);
        gl::port(0, 0, light::kDark, light::kDark);
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_BLEND);
        glDisable(GL_CULL_FACE);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
        glDepthMask(GL_TRUE);
        glClearDepthf(1.f);
        glClear(GL_DEPTH_BUFFER_BIT);
        glUseProgram(night_);
        glUniformMatrix4fv(shadow_.look, 1, GL_FALSE, sun.m.data());
        for (const Piece& p : h.pieces) {
            static const world::Material plain;
            const world::Material& k = p.part->material >= 0 ? w.materials[static_cast<size_t>(p.part->material)] : plain;
            if (k.glass || !stand(w, p, pose, shadow_)) continue;
            glUniform1f(darkCut_, k.cut);
            glUniform1f(darkAlpha_, k.color[3]);
            glActiveTexture(GL_TEXTURE0);
            const GLuint t = k.cut > 0 && k.picture >= 0 && !p.part->uv.empty() ? h.pictures[static_cast<size_t>(k.picture)] : 0;
            glBindTexture(GL_TEXTURE_2D, t ? t : white_);
            glBindVertexArray(p.vao);
            glDrawElements(GL_TRIANGLES, p.count, GL_UNSIGNED_INT, nullptr);
        }
        if (clay_) {
            glUniform1f(darkCut_, 0);
            glBindVertexArray(clayVao_);
            standAt(pose[claySeat_], shadow_);
            for (const scenery::Live::Run& r : clay_->runs) if (r.material < 0 || !w.materials[static_cast<size_t>(r.material)].glass) glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(r.count), GL_UNSIGNED_INT, reinterpret_cast<const void*>(r.first * 4));
        }
        for (const scenery::Pin& p : pins) if (p.tex && p.opacity > 0.f) card(p, sun, true);
        return sun;
    }
    void paint(const world::World& w, const Held& h, const Piece& p, const std::vector<world::Mat>& pose) {
        if (!stand(w, p, pose, day_)) return;
        const world::Mat& m = pose[p.node];
        const bool bent = w.nodes[p.node].bones >= 0 && !p.part->bone.empty();
        static const world::Material plain;
        const world::Material& k = p.part->material >= 0 ? w.materials[static_cast<size_t>(p.part->material)] : plain;
        glUniform4fv(color_, 1, k.color.data());
        glUniform3fv(glow_, 1, k.glow.data());
        glUniform1f(cut_, k.cut);
        glUniform1i(flat_, k.flat);
        glUniform1i(glass_, k.glass);
        glUniform1i(smoke_, k.smoke);
        const bool wrapped = k.wrap > 0.f && !bent && k.picture >= 0 && k.finish >= 0 && k.bump >= 0;
        const world::Vec size = w.nodes[p.node].place.size * (wrapped ? 1.f / k.wrap : 1.f);  // a textura não estica com a peça
        glUniform3f(grow_, size.x, size.y, size.z);
        glUniform1i(wrapped_, wrapped);
        const auto image = [&](int i) { return i >= 0 && (wrapped || !p.part->uv.empty()) ? h.pictures[static_cast<size_t>(i)] : 0; };
        glUniform4f(how_, k.metal, k.rough, k.bumpy, k.corners);
        glUniform1i(raise_, !wrapped && image(k.bump) != 0);
        const int all[5] = {k.finish, k.bump, k.shade, k.lamp, k.picture};
        for (GLuint i = 0; i < 5; ++i) {  // a da cor fica para o fim, e com ela a primeira unidade ativa
            glActiveTexture(i < 4 ? GL_TEXTURE2 + i : GL_TEXTURE0);
            const GLuint t = image(all[i]);
            glBindTexture(GL_TEXTURE_2D, t ? t : white_);
        }
        const bool mirrored = (!bent && world::dot(world::cross(col(m, 0), col(m, 1)), col(m, 2)) < 0) != mirrored_;
        glFrontFace(mirrored ? GL_CCW : GL_CW);  // ao contrário do costume, porque se pinta de cabeça para baixo
        if (k.bothSides) glDisable(GL_CULL_FACE); else { glEnable(GL_CULL_FACE); glCullFace(GL_BACK); }
        glBindVertexArray(p.vao);
        glDrawElements(GL_TRIANGLES, p.count, GL_UNSIGNED_INT, nullptr);
    }
    struct Vertex { float at[3], normal[3], uv[2]; uint8_t tint[4]; uint16_t bone[4]; float weight[4]; };
    Held& send(int64_t id, const std::shared_ptr<const scenery::Ready>& r) {
        Held& h = held_[id];
        h.used = true;
        if (h.is == r) return h;
        // o que já lá está e continua a ser preciso fica: mudar um objeto de lugar não volta a enviar a cena
        std::map<std::shared_ptr<const world::Mesh>, std::vector<Piece>> had = std::move(h.sent);
        if (!h.pictures.empty()) h.pictures.clear();
        std::map<Skin, GLuint> worn = std::move(h.skins);  // e as imagens também
        h.sent.clear(); h.pieces.clear();
        h.is = r;
        const world::World* const w = &r->world;
        glBindVertexArray(0);
        for (size_t n = 0; n < w->nodes.size(); ++n) {
            if (w->nodes[n].mesh < 0) continue;
            const std::shared_ptr<const world::Mesh>& mesh = w->meshes[static_cast<size_t>(w->nodes[n].mesh)];
            auto it = h.sent.find(mesh);
            if (it == h.sent.end()) {
                std::vector<Piece> all;
                if (const auto old = had.find(mesh); old != had.end()) { all = std::move(old->second); had.erase(old); }
                else for (const world::Part& p : mesh->parts) if (!p.at.empty()) all.push_back(put(p));
                it = h.sent.emplace(mesh, std::move(all)).first;
            }
            for (Piece q : it->second) { q.node = n; h.pieces.push_back(q); }
        }
        for (const auto& o : had) for (const Piece& p : o.second) drop(p);
        h.skins.clear();
        for (size_t i = 0; i < r->images.size(); ++i) {
            if (!r->images[i] || r->images[i]->w < 1) { h.pictures.push_back(0); continue; }
            const world::Picture& p = w->pictures[i];
            const Skin key{r->images[i], p.plain, p.smooth, p.repeatX, p.repeatY};
            auto it = h.skins.find(key);
            if (it == h.skins.end()) {
                const auto old = worn.find(key);
                it = h.skins.emplace(key, old != worn.end() ? old->second : texture(*r->images[i], p)).first;
                if (old != worn.end()) worn.erase(old);
            }
            h.pictures.push_back(it->second);
        }
        for (const auto& t : worn) glDeleteTextures(1, &t.second);
        return h;
    }
    static Piece put(const world::Part& p) {
        Piece q;
        q.part = &p;
        q.count = static_cast<int>(p.index.size());
        std::vector<Vertex> v(p.at.size());
        world::Vec low = p.at[0], high = low;
        for (size_t i = 0; i < v.size(); ++i) {
            Vertex o{{p.at[i].x, p.at[i].y, p.at[i].z}, {p.normal[i].x, p.normal[i].y, p.normal[i].z}, {0, 0}, {255, 255, 255, 255}, {0, 0, 0, 0}, {0, 0, 0, 0}};
            if (!p.uv.empty()) std::memcpy(o.uv, p.uv[i].data(), sizeof o.uv);
            if (!p.tint.empty()) for (size_t k = 0; k < 4; ++k) o.tint[k] = static_cast<uint8_t>(std::max(0.f, std::min(1.f, p.tint[i][k])) * 255.f + 0.5f);
            if (!p.bone.empty()) { std::memcpy(o.bone, p.bone[i].data(), sizeof o.bone); std::memcpy(o.weight, p.weight[i].data(), sizeof o.weight); }
            v[i] = o;
            low = {std::min(low.x, p.at[i].x), std::min(low.y, p.at[i].y), std::min(low.z, p.at[i].z)};
            high = {std::max(high.x, p.at[i].x), std::max(high.y, p.at[i].y), std::max(high.z, p.at[i].z)};
        }
        q.middle = (low + high) * 0.5f;
        q.reach = std::sqrt(world::dot(high - q.middle, high - q.middle));
        glGenVertexArrays(1, &q.vao);
        glGenBuffers(2, q.buffers);
        const GLuint* const b = q.buffers;
        glBindVertexArray(q.vao);
        glBindBuffer(GL_ARRAY_BUFFER, b[0]);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(v.size() * sizeof(Vertex)), v.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, b[1]);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(p.index.size() * 4), p.index.data(), GL_STATIC_DRAW);
        const auto from = [](size_t o) { return reinterpret_cast<const void*>(o); };
        const GLsizei each = sizeof(Vertex);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, each, from(offsetof(Vertex, at)));
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, each, from(offsetof(Vertex, normal)));
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, each, from(offsetof(Vertex, uv)));
        glVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, GL_TRUE, each, from(offsetof(Vertex, tint)));
        glVertexAttribIPointer(4, 4, GL_UNSIGNED_SHORT, each, from(offsetof(Vertex, bone)));
        glVertexAttribPointer(5, 4, GL_FLOAT, GL_FALSE, each, from(offsetof(Vertex, weight)));
        for (GLuint i = 0; i < 6; ++i) glEnableVertexAttribArray(i);
        glBindVertexArray(0);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        return q;
    }
    static GLuint texture(const png::Image& img, const world::Picture& p) {
        GLuint t = 0;
        int levels = 1;
        while ((std::max(img.w, img.h) >> levels) > 0) ++levels;
        glGenTextures(1, &t);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, t);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexStorage2D(GL_TEXTURE_2D, levels, p.plain ? GL_RGBA8 : GL_SRGB8_ALPHA8, img.w, img.h);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, img.w, img.h, GL_RGBA, GL_UNSIGNED_BYTE, img.rgba.data());
        glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, p.smooth ? GL_LINEAR : GL_NEAREST);
        if (has("GL_EXT_texture_filter_anisotropic")) glTexParameterf(GL_TEXTURE_2D, 0x84FE, 4.f);  // o chão visto de lado não fica um borrão
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, p.repeatX ? GL_REPEAT : GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, p.repeatY ? GL_REPEAT : GL_CLAMP_TO_EDGE);
        return t;
    }
    bool size(int w, int h) {
        if (fbo_ && w == w_ && h == h_) return true;
        unsize();
        w_ = w; h_ = h;
        GLint many = 0;
        glGetIntegerv(GL_MAX_SAMPLES, &many);
        many = std::min(many, 4);
        GLuint b[2], r[2];
        glGenFramebuffers(2, b);
        glGenRenderbuffers(2, r);
        fbo_ = b[0]; plain_ = b[1]; ink_ = r[0]; deep_ = r[1];
        glBindRenderbuffer(GL_RENDERBUFFER, ink_);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, many, GL_RGBA8, w, h);
        glBindRenderbuffer(GL_RENDERBUFFER, deep_);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, many, GL_DEPTH_COMPONENT24, w, h);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, ink_);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, deep_);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) return true;
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        unsize();
        return false;
    }
    void unsize() {
        const GLuint b[2] = {fbo_, plain_}, r[2] = {ink_, deep_};
        glDeleteFramebuffers(2, b);
        glDeleteRenderbuffers(2, r);
        fbo_ = plain_ = ink_ = deep_ = 0;
        w_ = h_ = 0;
        cinema_.unsize();
    }
    GLuint air_ = 0;
    GLint turn_ = -1, open_ = -1, airMood_ = -1, airInk_ = -1, airLook_ = -1, grow_ = -1, wrapped_ = -1, haze_ = -1, mood_ = -1, many_ = -1, lampAt_ = -1, lampInk_ = -1;
    Cinema cinema_;
    bool shine_ = true;
    GLuint prog_ = 0, white_ = 0, bones_ = 0, fbo_ = 0, plain_ = 0, ink_ = 0, deep_ = 0;
    GLuint night_ = 0, dark_ = 0, darkFbo_ = 0, card_ = 0, none_ = 0;
    GLint spot_ = -1, cardAlpha_ = -1, cardDark_ = -1;
    Stand day_, shadow_;
    std::weak_ptr<const scenery::Ready> darkOf_;  // de quem são as sombras que lá estão, e de que instante
    float darkAt_ = 0.f;
    uint64_t darkStir_ = 0;
    decltype(world::Mat::m) darkSun_{};
    const scenery::Live* clay_ = nullptr;  // só durante uma pintura
    size_t claySeat_ = 0;
    GLuint clayVao_ = 0, clayDots_ = 0, clayIndex_ = 0;
    uint64_t clayForm_ = 0, clayStir_ = 0;
    GLint darkCut_ = -1, darkAlpha_ = -1, sun_ = -1, reach_ = -1, color_ = -1, glow_ = -1, eye_ = -1, cut_ = -1, flat_ = -1, glass_ = -1, smoke_ = -1, how_ = -1, raise_ = -1, masked_ = -1, most_ = 0;
    int w_ = 0, h_ = 0;
    bool mirrored_ = false;
    std::map<int64_t, Held> held_;
};

}  // namespace studio::gl
