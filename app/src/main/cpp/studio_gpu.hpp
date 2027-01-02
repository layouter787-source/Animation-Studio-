// Desenho do ecrã na GPU (OpenGL ES 3). Cada desenho do documento é pintado numa textura do tamanho do ecrã, com várias amostras
// por píxel, e fica guardado até a vista ou o desenho mudarem; o ecrã junta essas texturas pela ordem das camadas (com opacidade
// e onion skin), recorta à folha e põe a interface por cima.
//  - Traços lisos: só vértices e matriz (o zoom não recalcula nada); cada amostra pinta-se uma só vez.
//  - Baldes: a grelha do preenchimento vai uma vez para a GPU e cada píxel faz lá a mesma conta da CPU.
//  - Pincéis com textura (lápis, óleo, aerógrafo, carvão): os toques e o papel pintam-se na GPU (studio_gldabs.hpp).
//  - Pincéis de geometria (aparos, folhas, relva): polígonos em leque, como os traços lisos.
//  - Carimbos antigos, borracha de cerdas e imagens: calculam-se como na CPU e vão para a GPU numa textura.
//  - Traço em curso: a textura do desenho mais o traço, exatamente como ao levantar o dedo.
// Não depende do Android nem do EGL: recebe um contexto já ativo (testa-se no computador).
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <list>
#include <map>
#include <memory>
#include <vector>

#include "studio_glport.hpp"
#include "studio_cover.hpp"
#include "studio_app.hpp"
#include "studio_scene.hpp"
#include "studio_blocks.hpp"
#include "studio_glblocks.hpp"
#include "studio_glclip.hpp"
#include "studio_gleffects.hpp"
#include "studio_glgrade.hpp"
#include "studio_glwire.hpp"
#include "studio_glworld.hpp"
#include "studio_glstyle.hpp"
#include "studio_gldabs.hpp"
#include "studio_glcut.hpp"
#include "studio_glimage.hpp"
#include "studio_glmarks.hpp"
#include "studio_glstroke.hpp"
#include "studio_glflex.hpp"
#include "studio_flex.hpp"
#include "studio_pool.hpp"

namespace studio::gpu {

/** As duas funções de GL_EXT_multisampled_render_to_texture (o MSAA resolve-se na própria GPU). Nulas = alvo MSAA à parte. */
struct Msaa {
    void (*texture2D)(GLenum target, GLenum attachment, GLenum textarget, GLuint texture, GLint level, GLsizei samples) = nullptr;
    void (*renderbufferStorage)(GLenum target, GLsizei samples, GLenum format, GLsizei w, GLsizei h) = nullptr;
};

/** O que se pintou na última imagem (para o medidor). */
struct Stats {
    int flat = 0, textured = 0, fills = 0, images = 0, cpu = 0;  // traços lisos, pincéis com textura, baldes, itens calculados na CPU
    int rounds = 0;                                  // vezes que se abriu o alvo com várias amostras
    int dabs = 0;    // toques pintados do traço em curso
    int built = 0;   // itens cuja geometria se calculou
};

class Renderer {
public:
    Renderer() = default;
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    /** Com o contexto ativo. false = esta GPU não serve (usa-se a CPU). */
    bool init(const Msaa& ext) {
        ext_ = ext;
        GLint count = 0, first = 0;
        glGetInternalformativ(GL_RENDERBUFFER, GL_RGBA8, GL_NUM_SAMPLE_COUNTS, 1, &count);
        if (count > 0) glGetInternalformativ(GL_RENDERBUFFER, GL_RGBA8, GL_SAMPLES, 1, &first);
        samples_ = std::min(16, static_cast<int>(first));
        if (samples_ < 4) return false;
        const char* fs =
            "#version 300 es\nprecision highp float; precision highp int;\n"
            "uniform sampler2D tex; uniform int mode; uniform ivec2 origin; uniform float flipH, opacity; uniform vec4 color;\n"
            "uniform vec4 view; uniform vec2 sheet, rot;\n"
            "out vec4 c;\n"
            "float inside(vec2 f){\n"  // quanto deste píxel está dentro do retângulo [sheet] visto por [view]
            "  vec2 d = (f - view.xy) / view.z;\n"
            "  vec2 s = vec2(rot.x*d.x + rot.y*d.y, -rot.y*d.x + rot.x*d.y);\n"
            "  return clamp(min(s.x, sheet.x - s.x)*view.z + 0.5, 0.0, 1.0) * clamp(min(s.y, sheet.y - s.y)*view.z + 0.5, 0.0, 1.0); }\n"
            "void main(){\n"
            "  vec2 f = gl_FragCoord.xy; if (flipH > 0.0) f.y = flipH - f.y;\n"
            "  if (mode == 2) { c = vec4(color.rgb, color.a * (1.0 - inside(f))); return; }\n"  // fora da folha
            "  vec4 t = texelFetch(tex, ivec2(f) - origin, 0);\n"
            "  if (mode == 4) c = t * (opacity * inside(f));\n"  // um pedaço do filme, só dentro do quadro dele
            "  else if (mode == 3) { if (f.x < color.x || f.y < color.y || f.x > color.z || f.y > color.w) discard; c = t * opacity; }\n"  // só na caixa
            "  else if (mode == 1) c = color * t.r;\n"                                  // máscara de cobertura com cor uniforme
            "  else if (color.a > 0.0) { float a = t.a * opacity; c = vec4(color.rgb * a, a); }\n"  // onion: uma só cor
            "  else c = t * opacity; }";
        quad_ = gl::link(gl::kBlockVs, fs);
        // a mesma conta de render::fillViewCover, um píxel de cada vez
        const std::string fill = std::string("#version 300 es\nprecision highp float; precision highp int; precision highp sampler2D;\n") + gl::kBendFs +
            "uniform sampler2D grid, map; uniform int mapped; uniform float group; uniform vec4 inv, color; uniform vec3 cell; uniform vec2 o; uniform int n;\n"
            "out vec4 c;\n"
            "float at(ivec2 p, ivec2 sz){ return (p.x < 0 || p.y < 0 || p.x >= sz.x || p.y >= sz.y) ? 0.0 : texelFetch(grid, p, 0).r; }\n"
            "void main(){\n"
            "  ivec2 sz = textureSize(grid, 0); vec2 px = floor(gl_FragCoord.xy); float sum = 0.0;\n"
            "  if (mapped == 1) {\n"  // no meio do cheio ou do vazio a conta já se sabe
            "    vec2 d = flatAt(px + 0.5) - o; ivec2 u = ivec2(floor((vec2(inv.x*d.x + inv.z*d.y, inv.y*d.x + inv.w*d.y) - cell.xy) / group)) + 1;\n"
            "    float k = (u.x < 0 || u.y < 0 || u.x >= textureSize(map, 0).x || u.y >= textureSize(map, 0).y) ? 0.0 : texelFetch(map, u, 0).r;\n"
            "    if (k == 0.0) discard;\n"
            "    if (k == 1.0) { c = color; return; }\n"
            "  }\n"
            "  for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) {\n"
            "    vec2 d = flatAt(px + (vec2(i, j) + 0.5) / float(n)) - o;\n"
            "    vec2 g = vec2(inv.x*d.x + inv.z*d.y, inv.y*d.x + inv.w*d.y) - cell.xy - 0.5;\n"
            "    if (g.x <= -1.0 || g.y <= -1.0 || g.x >= float(sz.x) || g.y >= float(sz.y)) continue;\n"
            "    ivec2 b = ivec2(floor(g)); vec2 t = g - vec2(b);\n"
            "    float v = mix(mix(at(b, sz), at(b + ivec2(1, 0), sz), t.x), mix(at(b + ivec2(0, 1), sz), at(b + ivec2(1, 1), sz), t.x), t.y);\n"
            "    sum += clamp((v - 0.5) * cell.z + 0.5, 0.0, 1.0);\n"
            "  }\n"
            "  c = color * (floor(sum * 255.0 / float(n * n) + 0.5) / 255.0); }";
        fill_ = gl::link(gl::kBlockVs, fill.c_str());
        flat_ = gl::link(gl::kBlockVs, "#version 300 es\nprecision highp float; uniform vec4 color; out vec4 c; void main(){ c = color; }");
        if (!quad_ || !fill_ || !flat_ || !strokes_.init() || !dabs_.init() || !marks_.init() || !cutter_.init() || !images_.init() || !clips_.init() || !grades_.init() || !worlds_.init() || !wires_.init() || !styles_.init() || !flexer_.init()) return false;
        quadAt_.find(quad_); fillAt_.find(fill_); flatAt_.find(flat_); fillBend_.find(fill_);
        flatColor_ = glGetUniformLocation(flat_, "color");
        fInv_ = glGetUniformLocation(fill_, "inv");
        fO_ = glGetUniformLocation(fill_, "o");
        fCell_ = glGetUniformLocation(fill_, "cell");
        fColor_ = glGetUniformLocation(fill_, "color");
        fN_ = glGetUniformLocation(fill_, "n");
        fMapped_ = glGetUniformLocation(fill_, "mapped");
        fGroup_ = glGetUniformLocation(fill_, "group");
        glUseProgram(fill_);
        glUniform1i(glGetUniformLocation(fill_, "grid"), 0);
        glUniform1i(glGetUniformLocation(fill_, "map"), 1);
        glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTexture_);
        uMode_ = glGetUniformLocation(quad_, "mode");
        uOrigin_ = glGetUniformLocation(quad_, "origin");
        uFlip_ = glGetUniformLocation(quad_, "flipH");
        uOpacity_ = glGetUniformLocation(quad_, "opacity");
        uColor_ = glGetUniformLocation(quad_, "color");
        uView_ = glGetUniformLocation(quad_, "view");
        uSheet_ = glGetUniformLocation(quad_, "sheet");
        uRot_ = glGetUniformLocation(quad_, "rot");
        glGenVertexArrays(1, &empty_);
        glGenFramebuffers(1, &msFbo_);
        glGenFramebuffers(1, &plainFbo_);
        glDisable(GL_DITHER);
        return selfTest();
    }

    int samples() const { return samples_; }

    /** Há algum erro do OpenGL pendente? (quem chama desiste da GPU). */
    static bool failed() {
        bool bad = false;
        for (int i = 0; i < 8 && glGetError() != GL_NO_ERROR; ++i) bad = true;
        return bad;
    }

    /** A interface: imagem RGBA premultiplicada do tamanho do ecrã; só se envia quando muda. */
    void setUi(const uint8_t* rgba, int w, int h) {
        if (!ui_ || uiW_ != w || uiH_ != h) {
            if (ui_) glDeleteTextures(1, &ui_);
            ui_ = makeTexture(w, h);
            uiW_ = w; uiH_ = h;
        }
        glBindTexture(GL_TEXTURE_2D, ui_);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
        uiAt_.upload(blocks::painted(rgba, w, h));  // a interface ocupa pouco: o resto do ecrã não se mistura com nada
    }

    /** Só a interface, no ecrã todo (o ecrã dos projetos: não há folha). */
    void drawUi(int w, int h, GLuint out, bool flip) {
        glBindFramebuffer(GL_FRAMEBUFFER, out);
        gl::port(0, 0, w, h);
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_STENCIL_TEST);
        glDisable(GL_BLEND);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glClearColor(0.f, 0.f, 0.f, 1.f);
        glClear(GL_COLOR_BUFFER_BIT);
        if (!ui_ || uiW_ != w || uiH_ != h) return;
        const float none[4] = {0, 0, 0, 0};
        quad(ui_, 0, 0, 0, flip ? static_cast<float>(h) : 0.f, 1.f, none);
    }

    /** O ecrã de modelar: a cena, com as linhas e as pegas, e a interface por cima. Se só mudou a interface, a cena não se volta a pintar. */
    void drawBench(const wire::Sight& s, int w, int h, uint32_t back, GLuint out, bool flip) {
        if (!bench_ || benchW_ != w || benchH_ != h) {
            if (bench_) glDeleteTextures(1, &bench_);
            bench_ = makeTexture(w, h);
            benchW_ = w; benchH_ = h; benchOf_ = 0;
        }
        if (benchOf_ != s.serial) {
            if (worlds_.draw(-7, s.is, s.shot, s.view, s.near, s.far, bench_, w, h, {}, [&](const world::Mat& look) { wires_.draw(s, look, w, h); }, s.clay, s.seat)) benchOf_ = s.serial;
            worlds_.trim();
        }
        glBindFramebuffer(GL_FRAMEBUFFER, out);
        gl::port(0, 0, w, h);
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_STENCIL_TEST);
        glDisable(GL_BLEND);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glClearColor(static_cast<float>(back >> 16 & 255) / 255.f, static_cast<float>(back >> 8 & 255) / 255.f, static_cast<float>(back & 255) / 255.f, 1.f);
        glClear(GL_COLOR_BUFFER_BIT);
        glEnable(GL_BLEND);
        glBlendEquation(GL_FUNC_ADD);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        const float none[4] = {0, 0, 0, 0};
        quad(bench_, 0, 0, 0, flip ? static_cast<float>(h) : 0.f, 1.f, none);
        if (ui_ && uiW_ == w && uiH_ == h) quad(ui_, 0, 0, 0, flip ? static_cast<float>(h) : 0.f, 1.f, none);
        glDisable(GL_BLEND);
    }

    /** Desenha o ecrã no framebuffer [out]. [flip]: a primeira linha do alvo é a de baixo (janela). */
    void draw(app::Session& S, GLuint out, bool flip) {
        if (!S.isOpen() || S.viewportW() < 1 || S.viewportH() < 1) return;
        at_ = Look{S.frame(), S.seen(), S.viewportW(), S.viewportH(), false, S.paper(), false, true};
        compose(S, out, flip);
    }
    /** O mesmo no modo Studio: o filme, tal como está em [now]. [soon]: o que vem a seguir, para se ir preparando. */
    void draw(app::Session& S, const film::Scene& now, const std::vector<film::Scene>& soon, GLuint out, bool flip) {
        if (!S.isOpen() || S.viewportW() < 1 || S.viewportH() < 1) return;
        at_ = Look{0, now.view, S.viewportW(), S.viewportH(), false, {now.window().view, now.window().w, now.window().h}};
        compose(S, now, soon, out, flip);
    }
    /**
     * Para exportar: o frame [frame] visto por [view] numa imagem de [w] x [h], só com o que é desenho (nem fantasmas, nem interface).
     * [clear]: sem o papel, com as cores multiplicadas pela transparência. Usa-se noutro Renderer, para o do ecrã não perder o que tem guardado. false = não conseguiu.
     */
    bool film(app::Session& S, int64_t frame, const Xform& view, int w, int h, std::vector<uint8_t>* rgba, bool clear = false) {
        return photograph(S, Look{frame, view, w, h, true, {}, clear}, [&] { compose(S, filmFbo_, false); }, rgba);
    }
    /** O que está no ecrã, só o desenho, para o conta-gotas. Junta o que já está pintado: não se pinta nada de novo, nem se espera por imagens. */
    bool screen(app::Session& S, std::vector<uint8_t>* rgba) {
        return photograph(S, Look{S.frame(), S.seen(), S.viewportW(), S.viewportH(), true, S.paper(), false, true}, [&] { compose(S, filmFbo_, false); missing_ = false; }, rgba);
    }
    /** O mesmo para o filme do modo Studio, tal como está em [now]. */
    bool film(app::Session& S, const film::Scene& now, int w, int h, std::vector<uint8_t>* rgba, bool clear = false) {
        return photograph(S, Look{0, now.view, w, h, true, {now.window().view, now.window().w, now.window().h}, clear}, [&] { at_.view = now.view; compose(S, now, {}, filmFbo_, false); }, rgba);
    }

    /** Liberta tudo (com o contexto ainda ativo). */
    void release() {
        if (film_) glDeleteTextures(1, &film_);
        if (filmFbo_) glDeleteFramebuffers(1, &filmFbo_);
        film_ = filmFbo_ = 0;
        releaseCels();
        strokes_.release();
        marks_.release();
        cutter_.release();
        images_.release();
        clips_.release();
        dropUnder();
        grades_.release();
        effects_.release();
        worlds_.release();
        wires_.release();
        if (bench_) glDeleteTextures(1, &bench_);
        bench_ = 0; benchOf_ = 0;
        for (auto& t : words_) glDeleteTextures(1, &t.second.tex);
        words_.clear();
        styles_.release();
        flexer_.release();
        dabs_.papers.release();
        dabs_.release();
        if (quad_) glDeleteProgram(quad_);
        if (fill_) glDeleteProgram(fill_);
        if (flat_) glDeleteProgram(flat_);
        uiAt_.release();
        if (empty_) glDeleteVertexArrays(1, &empty_);
        if (msFbo_) glDeleteFramebuffers(1, &msFbo_);
        if (plainFbo_) glDeleteFramebuffers(1, &plainFbo_);
        releaseTargets();
        if (ui_) glDeleteTextures(1, &ui_);
        quad_ = fill_ = flat_ = empty_ = msFbo_ = plainFbo_ = ui_ = 0;
    }

    /** Vale a pena voltar a desenhar, mesmo sem nada ter mudado: abriu-se uma imagem que faltava, ou há mais para preparar. */
    bool wants() const { return more_ || (waiting_ && photo::opener().arrivals() != arrivals_) || (late_ && clip::booth().news() != news_) || (unmade_ && scenery::cabinet().news() != made_); }

    /** O que os traços guardados ocupavam na GPU na última imagem. */
    size_t inkBytes() const { return inkBytes_; }
    /** Quantos desenhos se pintaram do princípio e quantos só com traços novos (para os testes). */
    /** Só para os testes: false pinta tudo pelo caminho comprido (sem quadradinhos, em dois grupos). A imagem tem de ser a mesma. */
    bool shortcuts = true;
    int fullPaints = 0, appendPaints = 0, liftPaints = 0, posedPaints = 0, glows = 0, inherited = 0, inkPaints = 0;
    Stats stats;

private:
    /** O que se está a pintar: o ecrã, ou uma imagem para exportar. */
    struct Look { int64_t frame = 0; Xform view; int w = 0, h = 0; bool film = false; app::Paper paper; bool bare = false, behind = false; bones::Ref skin{}; bool under = false; };  // [under]: é o filme que vai ficar por baixo da folha; [bare]: sem papel; [behind]: com o 3D do filme por trás da folha

    void begin(app::Session& S) {
        resize(at_.w, at_.h);
        stats = Stats{};
        project_ = S.project();
        if (projectSerial_ != S.projectSerial()) {  // outro projeto: nada do que está guardado serve
            releaseCels();
            projectSerial_ = S.projectSerial();
            liveSerial_ = ~uint64_t{0};
        }
        ++tick_;
        arrivals_ = photo::opener().arrivals();
        waiting_ = more_ = false;
        while (spare_.size() > spared_) { glDeleteTextures(1, &spare_.back()); spare_.pop_back(); }  // as que a imagem anterior já não usou
        spared_ = 0;
    }
    /** O alvo pronto a juntar: branco (o papel) ou, para um pedaço à parte, transparente. */
    void clear(GLuint fbo, float paper, bool wipe = true) {
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        gl::port(0, 0, at_.w, at_.h);
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_STENCIL_TEST);
        glDisable(GL_BLEND);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glClearColor(paper, paper, paper, paper);
        if (wipe) glClear(GL_COLOR_BUFFER_BIT);
        gl::blendFor(canvas::Layer::OVER);
    }
    /** O retângulo [w] x [h] visto por [X], para o que se pinta só dentro ou só fora dele. */
    void window(const Xform& X, float w, float h) {
        float ox = X.ox, oy = X.oy;
        if (X.flip) X.apply(w, 0.f, &ox, &oy);  // ao espelho é o mesmo retângulo, a começar no outro canto
        glUseProgram(quad_);
        glUniform4f(uView_, ox, oy, X.scale, 0.f);
        glUniform2f(uSheet_, w, h);
        glUniform2f(uRot_, std::cos(X.angle), std::sin(X.angle));
    }
    void surroundings(app::Session& S, float fh) {
        if (at_.bare || sheetCovers()) return;
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
        window(at_.paper.view, at_.paper.w, at_.paper.h);
        const float outside[4] = {S.outside[0] / 255.f, S.outside[1] / 255.f, S.outside[2] / 255.f, 1.f};
        quad(0, 2, 0, 0, fh, 1.f, outside);
    }
    void overlay(float fh) {
        if (!ui_ || uiW_ != at_.w || uiH_ != at_.h || !uiAt_.count) return;
        gl::blendFor(canvas::Layer::OVER);
        const float none[4] = {0, 0, 0, 0};
        quad(ui_, 0, 0, 0, fh, 1.f, none, &uiAt_);
    }

    /** Pinta com [paint] numa textura à parte e traz a imagem. */
    template <class How> bool photograph(app::Session& S, const Look& look, const How& paint, std::vector<uint8_t>* rgba) {
        const int w = look.w, h = look.h;
        if (!S.isOpen() || w < 1 || h < 1 || w > maxTexture_ || h > maxTexture_) return false;
        at_ = look;
        if (!film_ || filmW_ != w || filmH_ != h) {
            if (film_) glDeleteTextures(1, &film_);
            film_ = makeTexture(w, h);
            filmW_ = w; filmH_ = h;
            if (!filmFbo_) glGenFramebuffers(1, &filmFbo_);
            glBindFramebuffer(GL_FRAMEBUFFER, filmFbo_);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, film_, 0);
            if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) return false;
        }
        // as imagens abrem-se noutro fio: aqui espera-se por todas
        for (int k = 0, still = 0; k < 100; ++k) {
            paint();
            if (!missing_) break;
            if (!photo::opener().working() && ++still > 3) break;
        }
        if (missing_) return false;
        rgba->resize(static_cast<size_t>(w) * h * 4);
        glBindFramebuffer(GL_FRAMEBUFFER, filmFbo_);
        glPixelStorei(GL_PACK_ALIGNMENT, 4);
        glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba->data());
        return !failed();
    }

    /**
     * O filme. Um pedaço com várias camadas que está recortado, transparente ou noutro sítio junta-se primeiro à parte, para a transparência
     * ser do conjunto. Cada desenho tem uma só textura: se dois pedaços mostram o mesmo em sítios diferentes, o segundo também vai à parte.
     */
    void compose(app::Session& S, const film::Scene& given, const std::vector<film::Scene>& soon, GLuint out, bool flip) {
        begin(S);
        retouched(S);
        dropBehind();
        made_ = scenery::cabinet().news();
        unmade_ = false;
        std::vector<std::shared_ptr<const scenery::Ready>> worlds;
        bool seated = false;
        for (const film::Part& p : given.parts) {
            worlds.push_back(p.world < 0 ? nullptr : at_.film ? scenery::cabinet().exact(p.world) : scenery::cabinet().look(p.world, &unmade_));
            seated = seated || p.host >= 0;
        }
        film::Scene moved;
        std::vector<scenery::Pin> pins;  // os que estão dentro de um cenário 3D: pintam-se à parte e é ele que os põe no sítio
        if (seated) { moved = given; pins = seat::settle(moved, [&](size_t i) { return worlds[i]; }, w_, h_); }
        const film::Scene& now = seated ? moved : given;
        const float none[4] = {0, 0, 0, 0};
        const auto painted = [&](const film::Sheet& s) { at_.view = s.view; at_.skin = s.skin; return cel(S, s.drawing).tex; };
        const size_t n = now.parts.size();
        std::vector<GLuint> apart(n, 0);
        std::map<int64_t, const film::Sheet*> at;
        size_t used = 0;
        for (size_t i = 0; i < n; ++i) {
            const film::Part& p = now.parts[i];
            if (p.world >= 0) continue;
            const bool styled = std::any_of(p.sheets.begin(), p.sheets.end(), [](const film::Sheet& s) { return !s.style.plain(); });
            bool alone = styled || ((!p.whole || p.mixed) && p.sheets.size() > 1);
            for (const film::Sheet& s : p.sheets) { const auto had = at.emplace(s.drawing, &s); alone = alone || (!had.second && (had.first->second->view != s.view || !bones::same(had.first->second->skin, s.skin))); }
            if (!alone) continue;
            std::vector<std::pair<GLuint, float>> list;
            if (used == parts_.size()) parts_.push_back(makeTexture(w_, h_));
            const GLuint t = parts_[used++];
            if (styled) {
                std::vector<Leaf> list;
                for (const film::Sheet& s : p.sheets) list.push_back(leaf(S, s.drawing, s.opacity, s.style, s.clip, s.view, s.base, s.skin, nullptr, {p.frame, now.w, now.h}));
                clear(aim(t), 0.f);
                stack(list, t, 0.f, 0.f);
                apart[i] = t;
                continue;
            }
            for (const film::Sheet& s : p.sheets) list.push_back({painted(s), static_cast<float>(s.opacity) / 100.f});
            glBindFramebuffer(GL_FRAMEBUFFER, plainFbo_);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0);
            clear(plainFbo_, 0.f);
            for (const auto& s : list) if (s.first) quad(s.first, 0, 0, 0, 0.f, s.second, none);
            apart[i] = t;
        }
        std::vector<std::vector<GLuint>> direct(n);
        for (size_t i = 0; i < n; ++i) if (!apart[i]) for (const film::Sheet& s : now.parts[i].sheets) direct[i].push_back(painted(s));
        at_.view = now.view;
        at_.skin = nullptr;
        missing_ = waiting_;
        std::vector<int64_t> next;
        for (const film::Scene& c : soon) for (const film::Part& p : c.parts) for (const film::Sheet& s : p.sheets) next.push_back(s.drawing);
        ahead(S, next);

        const float fh = flip ? static_cast<float>(at_.h) : 0.f;
        clip::Booth& videos = clip::booth(at_.film);
        news_ = videos.news();
        late_ = false;
        videos.turn();
        std::vector<bool> inside(n, false);
        const auto plainly = [&](size_t i, float turned) {
            const film::Part& p = now.parts[i];
            if (inside[i]) return;
            if (p.plain) {
                const float all[4] = {static_cast<float>(p.rgb >> 16 & 255) / 255.f, static_cast<float>(p.rgb >> 8 & 255) / 255.f, static_cast<float>(p.rgb & 255) / 255.f, p.opacity};
                glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
                window({}, -8.f, -8.f);  // tudo fica por fora
                quad(0, 2, 0, 0, turned, 1.f, all);
                gl::blendFor(canvas::Layer::OVER);
                return;
            }
            if (p.file >= 0) {
                if (const auto shot = at_.film ? videos.exact(p.piece, p.file, p.us) : videos.look(p.piece, p.file, p.us, &late_)) clips_.draw(p.piece, shot, p.frame, now.w, now.h, p.w, p.h, p.opacity, turned, empty_);
                return;
            }
            if (p.written) { words(p, now, turned); return; }
            if (!p.whole) window(p.frame, now.w, now.h);
            if (apart[i]) { quad(apart[i], p.whole ? 0 : 4, 0, 0, turned, p.opacity, none); return; }
            for (size_t k = 0; k < p.sheets.size(); ++k)
                if (direct[i][k]) quad(direct[i][k], p.whole ? 0 : 4, 0, 0, turned, p.opacity * static_cast<float>(p.sheets[k].opacity) / 100.f, none);
        };
        // [to]: a textura do alvo, ou 0 se for [out]; [add]: soma-se ao que lá está. Um pedaço com cor pinta-se sozinho, e só depois se junta
        const auto put = [&](size_t i, float turned, GLuint to, bool add = false, GLuint below = 0) {  // [below]: o que já está pintado, para uma camada de ajuste
            const film::Part& p = now.parts[i];
            if (p.coat && !below) return;
            if (!p.dyed() || inside[i]) { if (add) glBlendFunc(GL_ONE, GL_ONE); plainly(i, turned); return; }
            if (used == parts_.size()) parts_.push_back(makeTexture(w_, h_));
            GLuint alone = parts_[used];
            clear(aim(alone), 0.f);
            if (below) { glDisable(GL_BLEND); quad(below, 0, 0, 0, 0.f, 1.f, none); gl::blendFor(canvas::Layer::OVER); } else plainly(i, 0.f);
            // a cor e os efeitos, uns a seguir aos outros; só o último vai para o alvo
            const size_t steps = p.effects.size() + (p.grade.still() ? 0 : 1);
            if (steps > 1 && used + 1 == parts_.size()) parts_.push_back(makeTexture(w_, h_));
            GLuint other = steps > 1 ? parts_[used + 1] : 0;
            const fx::Where where = cover::fxOf(p, now);
            const auto step = [&](size_t k, float over) {
                if (!p.grade.still()) { if (k == 0) { grades_.draw(alone, p.grade, where.in, w_, h_, over, empty_); return; } --k; }
                effects_.draw(alone, p.effects[k], where, w_, h_, over, grades_, empty_);
            };
            for (size_t k = 0; k + 1 < steps; ++k) { clear(aim(other), 0.f); gl::blendFor(canvas::Layer::OVER); step(k, 0.f); std::swap(alone, other); }
            if (to) aim(to); else glBindFramebuffer(GL_FRAMEBUFFER, out);
            gl::blendFor(canvas::Layer::OVER);
            if (add) glBlendFunc(GL_ONE, GL_ONE);
            step(steps - 1, turned);
            gl::blendFor(canvas::Layer::OVER);
        };
        for (scenery::Pin& p : pins) {
            if (p.opacity <= 0.f) continue;
            if (used == parts_.size()) parts_.push_back(makeTexture(w_, h_));
            p.tex = parts_[used++];
            clear(aim(p.tex), 0.f);
            put(p.part, 0.f, p.tex);
        }
        for (size_t i = 0; i < n; ++i) if (worlds[i]) {
            std::vector<scenery::Pin> mine;
            for (const scenery::Pin& p : pins) if (p.host == i) mine.push_back(p);
            if (used == parts_.size()) parts_.push_back(makeTexture(w_, h_));
            worlds_.film = at_.film;
            if (worlds_.draw(now.parts[i].world, worlds[i], cover::sightOf(now.parts[i], now.w, now.h), parts_[used], w_, h_, mine)) apart[i] = parts_[used++];
            clear(plainFbo_, 0.f, false);
        }
        for (const scenery::Pin& p : pins) inside[p.part] = true;
        // dois que se dissolvem um no outro somam-se à parte: por cima um do outro, a meio via-se o papel por trás dos dois
        std::vector<GLuint> pair(n, 0);
        for (size_t i = 1; i < n; ++i) if (now.parts[i].mixed) {
            if (used == parts_.size()) parts_.push_back(makeTexture(w_, h_));
            pair[i] = parts_[used++];
            clear(aim(pair[i]), 0.f);
            put(i - 1, 0.f, pair[i]);
            put(i, 0.f, pair[i], true);
        }
        // com um modo de mistura ou uma camada de ajuste é preciso ler o que está por baixo: pinta-se à parte, de uma textura para a outra
        const bool reads = std::any_of(now.parts.begin(), now.parts.end(), [](const film::Part& p) { return p.coat || p.mode; });
        if (!reads) {
            clear(out, at_.bare ? 0.f : 1.f);
            for (size_t i = 0; i < n; ++i) {
                if (i + 1 < n && pair[i + 1]) continue;
                if (pair[i]) quad(pair[i], 0, 0, 0, fh, 1.f, none); else put(i, fh, 0);
            }
        } else {
            const auto room = [&] { if (used == parts_.size()) parts_.push_back(makeTexture(w_, h_)); return parts_[used++]; };
            GLuint had = room(), next = room();
            const GLuint lone = room();
            clear(aim(had), at_.bare ? 0.f : 1.f);
            gl::blendFor(canvas::Layer::OVER);
            for (size_t i = 0; i < n; ++i) {
                const film::Part& p = now.parts[i];
                if ((i + 1 < n && pair[i + 1]) || inside[i]) continue;
                if (p.coat) {
                    if (!p.dyed()) continue;
                    clear(aim(lone), 0.f);
                    put(i, 0.f, lone, false, had);
                    aim(had);
                    quad(lone, 0, 0, 0, 0.f, p.opacity, none);
                } else if (p.mode) {
                    if (!pair[i]) { clear(aim(lone), 0.f); put(i, 0.f, lone); }
                    aim(next);
                    styles_.mix(pair[i] ? pair[i] : lone, {}, 1.f, p.mode, had, false, 0.f, empty_);
                    std::swap(had, next);
                } else if (aim(had); pair[i]) quad(pair[i], 0, 0, 0, 0.f, 1.f, none);
                else put(i, 0.f, had);
            }
            glBindFramebuffer(GL_FRAMEBUFFER, out);
            glDisable(GL_BLEND);
            quad(had, 0, 0, 0, fh, 1.f, none);
            gl::blendFor(canvas::Layer::OVER);
        }
        clips_.trim();
        worlds_.trim();
        for (auto it = words_.begin(); it != words_.end();) if (std::exchange(it->second.used, false)) ++it; else { glDeleteTextures(1, &it->second.tex); it = words_.erase(it); }
        if (at_.under) return;
        surroundings(S, fh);
        overlay(fh);
        trim();
    }

    /** Um texto do filme. Só se volta a pintar quando muda o que diz ou o sítio de onde se vê; a imagem é a mesma da CPU. */
    struct Words { GLuint tex = 0; int x = 0, y = 0, w = 0, h = 0, atW = 0, atH = 0; int box[2] = {0, 0}; bool used = false, empty = true; film::Part is; };
    void words(const film::Part& p, const film::Scene& now, float fh) {
        Words& t = words_[p.piece];
        t.used = true;
        if (t.atW != at_.w || t.atH != at_.h || t.is.words != p.words || !(t.is.look == p.look) || t.is.letters != p.letters || t.is.frame != p.frame) {
            const text::Painted q = text::paint(p.words, p.look, p.letters, now.w, now.h, p.frame, at_.w, at_.h);
            t.is = p; t.atW = at_.w; t.atH = at_.h;
            t.empty = q.w < 1;
            t.x = q.x; t.y = q.y;
            if (!t.empty) {
                if (!t.tex || t.w < q.w || t.h < q.h) {  // com folga, para um texto que cresce não pedir uma textura nova a cada imagem
                    if (t.tex) glDeleteTextures(1, &t.tex);
                    t.w = std::min(maxTexture_, std::max(t.w, q.w + q.w / 4)); t.h = std::min(maxTexture_, std::max(t.h, q.h + q.h / 4));
                    t.tex = makeTexture(t.w, t.h);
                }
                glBindTexture(GL_TEXTURE_2D, t.tex);
                glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
                glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, q.w, q.h, GL_RGBA, GL_UNSIGNED_BYTE, q.px.data());
                t.box[0] = q.w; t.box[1] = q.h;
            }
        }
        if (t.empty) return;
        const float none[4] = {0, 0, 0, 0};
        glEnable(GL_SCISSOR_TEST);
        gl::cut(t.x, fh > 0.f ? static_cast<int>(fh) - t.y - t.box[1] : t.y, t.box[0], t.box[1]);
        quad(t.tex, 0, t.x, t.y, fh, p.opacity, none);
        glDisable(GL_SCISSOR_TEST);
    }

    /** Um cenário 3D por trás da folha. Só se volta a pintar quando muda: enquanto se desenha, é sempre a mesma imagem. */
    struct Behind { int64_t id = -1; std::shared_ptr<const scenery::Ready> is; scenery::Shot shot; float opacity = 1.f; GLuint tex = 0; };
    void dropBehind() {
        for (Behind& b : behind_) glDeleteTextures(1, &b.tex);
        behind_.clear();
    }
    /**
     * Por cima de um vídeo, o que está por baixo da folha é o próprio filme: pinta-se à parte, tal como no editor, e a folha assenta nele.
     * Só se volta a pintar quando muda: enquanto se desenha, é sempre a mesma imagem.
     */
    struct Under { film::Scene is; GLuint tex = 0, fbo = 0; int w = 0, h = 0; uint64_t project = 0, arrivals = 0; bool waiting = false; };
    void dropUnder() {
        if (under_.tex) glDeleteTextures(1, &under_.tex);
        if (under_.fbo) glDeleteFramebuffers(1, &under_.fbo);
        under_ = {};
    }
    void setUnder(app::Session& S) {
        low_ = at_.behind ? S.backdrop.at(S.document(), S.field(), S.fps(), at_.frame, at_.view) : film::Scene{};
        if (std::none_of(low_.parts.begin(), low_.parts.end(), [](const film::Part& p) { return p.world < 0; })) {
            dropUnder();
            for (GLuint& t : parts_) glDeleteTextures(1, &t);
            parts_.clear();
            grades_.rest();
            effects_.rest();
            clips_.trim();
            late_ = unmade_ = false;
            return;
        }
        cover::shelve(S);
        clip::booth().folder = clip::folderOf(S.project()->path());
        const bool same = under_.tex && under_.w == at_.w && under_.h == at_.h && under_.project == S.projectSerial() && under_.is.parts == low_.parts && under_.is.view == low_.view &&
                          under_.is.w == low_.w && under_.is.h == low_.h;
        if (same && !(late_ && clip::booth().news() != news_) && !(unmade_ && scenery::cabinet().news() != made_) && !(under_.waiting && photo::opener().arrivals() != under_.arrivals)) return;
        if (under_.w != at_.w || under_.h != at_.h) dropUnder();
        const Look mine = at_;
        at_ = Look{0, low_.view, mine.w, mine.h, false, {low_.view, low_.w, low_.h}, true, false, {}, true};
        if (!under_.tex) {
            begin(S);
            under_.tex = makeTexture(mine.w, mine.h);
            glGenFramebuffers(1, &under_.fbo);
            glBindFramebuffer(GL_FRAMEBUFFER, under_.fbo);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, under_.tex, 0);
        }
        compose(S, low_, {}, under_.fbo, false);
        under_.is = low_; under_.w = mine.w; under_.h = mine.h; under_.project = S.projectSerial(); under_.waiting = waiting_; under_.arrivals = arrivals_;
        at_ = mine;
    }
    void setBehind(app::Session& S) {
        const film::Scene now = under_.tex ? film::Scene{} : std::move(low_);
        if (!at_.behind && !behind_.empty()) dropBehind();
        if (now.parts.empty()) {
            dropBehind();
            if (!under_.tex) worlds_.trim();
            return;
        }
        cover::shelve(S);
        made_ = scenery::cabinet().news();
        std::vector<Behind> next;
        for (const film::Part& p : now.parts)
            if (auto is = scenery::cabinet().look(p.world, &unmade_)) next.push_back({p.world, std::move(is), cover::sightOf(p, now.w, now.h), p.opacity, 0});
        bool same = next.size() == behind_.size();
        for (size_t i = 0; same && i < next.size(); ++i) same = next[i].is == behind_[i].is && next[i].shot == behind_[i].shot;
        for (size_t i = 0; i < next.size(); ++i) {
            if (i < behind_.size()) std::swap(next[i].tex, behind_[i].tex);
            if (same) continue;
            if (!next[i].tex) next[i].tex = makeTexture(w_, h_);
            if (!worlds_.draw(next[i].id, next[i].is, next[i].shot, next[i].tex, w_, h_)) clear(aim(next[i].tex), 0.f);
        }
        dropBehind();
        behind_ = std::move(next);
        if (!same) worlds_.trim();
        clear(plainFbo_, 0.f, false);
    }
    void compose(app::Session& S, GLuint out, bool flip) {
        setUnder(S);
        begin(S);
        waiting_ = under_.tex && under_.waiting;
        const int w = at_.w, h = at_.h;
        // 1. o que se vê, de baixo para cima (como na composição da CPU)
        const pdoc::Doc& doc = project_->doc;
        const int64_t frame = at_.frame;
        const bool ghosting = S.onion && !S.playing() && !at_.film;
        const auto ghosts = dcomp::Compositor::onionGhosts(doc, frame, ghosting ? S.onionBefore : 0, ghosting ? S.onionAfter : 0);
        const Xform seen = at_.view;
        struct Shown { int64_t drawing; int opacity; uint32_t tint; GLuint tex; Xform view; style::Style style; bool clip; bones::Ref skin; };  // [view]: cada camada vê-se de onde ela está neste frame
        std::vector<Shown> list;
        bool placed = false;
        const auto where = [&](int64_t id) {
            const auto l = std::find_if(doc.layers.begin(), doc.layers.end(), [&](const pdoc::Layer& y) { return y.id == id; });
            return l == doc.layers.end() || l->move.empty() ? seen : seen.after(motion::xformAt(l->move, frame));
        };
        const auto bent = [&](int64_t id) {
            const auto l = std::find_if(doc.layers.begin(), doc.layers.end(), [&](const pdoc::Layer& y) { return y.id == id; });
            return l == doc.layers.end() ? nullptr : S.skinOf(*l, frame);
        };
        auto place = [&]() {
            placed = true;
            for (const auto& g : ghosts) list.push_back({g.drawing, g.opacity, g.tint, 0, where(g.layerId), {}, false, bent(g.layerId)});
        };
        const auto shown = [&](const pdoc::Layer& l) { return pdoc::Doc::opacityAt(l, frame) > 0 && doc.drawingAt(l, frame) >= 0; };
        bool styled = false;
        style::visible(doc.layers, shown, [&](const pdoc::Layer& l, bool clip) {
            if (!placed && l.kind == 0) place();
            list.push_back({doc.drawingAt(l, frame), pdoc::Doc::opacityAt(l, frame), 0, 0, where(l.id), l.style, clip, at_.film ? doc.skinOf(l, static_cast<float>(frame)) : S.skinOf(l, frame)});
            styled = styled || !l.style.plain();
        });
        if (!placed) place();

        // 2. pintar (ou reaproveitar) a textura de cada desenho
        const dpaint::Item* live = at_.film ? nullptr : S.liveItem();
        std::vector<Leaf> leaves;
        for (Shown& s : list) {
            if (styled && !s.tint) {
                leaves.push_back(leaf(S, s.drawing, s.opacity, s.style, s.clip, s.view, seen, s.skin, live && s.drawing == S.liveDrawing() ? live : nullptr,
                                      at_.paper.w > 0.f ? at_.paper : app::Paper{{}, static_cast<float>(w), static_cast<float>(h)}));
                continue;
            }
            at_.view = s.view;
            at_.skin = s.skin;
            Cel& c = cel(S, s.drawing);
            s.tex = c.tex;
            if (live && !s.tint && s.drawing == S.liveDrawing()) s.tex = liveTexture(S, c, *live);
            if (styled) { leaves.emplace_back(); Leaf& f = leaves.back(); f.tex = s.tex; f.opacity = static_cast<float>(s.opacity) / 100.f; f.tint = s.tint; }
        }

        at_.view = seen;
        at_.skin = nullptr;
        setBehind(S);
        if (styled) for (size_t i = behind_.size(); i-- > 0;) { Leaf f; f.tex = behind_[i].tex; f.opacity = behind_[i].opacity; leaves.insert(leaves.begin(), f); }
        if (styled && under_.tex) { Leaf f; f.tex = under_.tex; f.opacity = 1.f; leaves.insert(leaves.begin(), f); }
        if (!S.lifted() && hold_.drawing >= 0) dropHold();
        missing_ = waiting_;
        if (!live && !S.lifted() && !S.navigating()) ahead(S);

        // 3. juntar no ecrã
        clear(out, at_.bare ? 0.f : 1.f);
        const float fh = flip ? static_cast<float>(h) : 0.f;
        if (styled) stack(leaves, 0, fh, at_.bare ? 0.f : 1.f, out);
        else {
            if (under_.tex) ghost(under_.tex, 0, fh, 1.f);
            for (const Behind& b : behind_) if (b.tex) ghost(b.tex, 0, fh, b.opacity);
            for (const Shown& s : list) if (s.tex) ghost(s.tex, s.tint, fh, static_cast<float>(s.opacity) / 100.f);
        }
        if (at_.film) { trim(); return; }
        surroundings(S, fh);
        marks_.draw(S.marks(), w, h, flip);
        overlay(fh);
        trim();
    }

    // ---------- camadas com aspeto (studio_style.hpp) ----------
    struct Cel;
    /** Uma camada já pintada, à espera de se juntar às outras. */
    struct Leaf { GLuint tex = 0; float opacity = 1.f; style::Style style; bool clip = false; uint32_t tint = 0; gl::Styles::Glow glow; };

    void ghost(GLuint tex, uint32_t rgb, float fh, float opacity) {
        const float tint[4] = {static_cast<float>((rgb >> 16) & 255) / 255.f, static_cast<float>((rgb >> 8) & 255) / 255.f, static_cast<float>(rgb & 255) / 255.f, rgb ? 1.f : 0.f};
        quad(tex, 0, 0, 0, fh, opacity, tint);
    }
    GLuint spare() {
        if (spared_ == spare_.size()) spare_.push_back(makeTexture(w_, h_));
        return spare_[spared_++];
    }
    /** Põe a textura [t] como alvo. */
    GLuint aim(GLuint t) {
        glBindFramebuffer(GL_FRAMEBUFFER, plainFbo_);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0);
        return plainFbo_;
    }
    /** Pinta a camada, com os quadradinhos e o brilho dela. [paper]: a folha no alvo; o que está fora dela não brilha. */
    Leaf leaf(app::Session& S, int64_t drawing, int opacity, const style::Style& style, bool clip, const Xform& view, const Xform& base, const bones::Ref& skin, const dpaint::Item* live, const app::Paper& paper) {
        Leaf l;
        at_.skin = skin;
        l.opacity = static_cast<float>(opacity) / 100.f;
        l.style = style; l.clip = clip;
        const style::Cells c = style::cellsOf(style, base, w_, h_);
        const bool small = c.on && c.w <= w_ && c.h <= h_;
        const int fine = small ? std::max(1, std::min({4, w_ / c.w, h_ / c.h})) : 1;  // a cor de cada quadradinho é a média de vários píxeis
        Xform larger;
        larger.scale = static_cast<float>(fine);
        at_.view = small ? larger.after(c.paint).after(base.inverse().after(view)) : view;
        Cel& k = cel(S, drawing);
        l.tex = live ? liveTexture(S, k, *live) : k.tex;
        if (!l.tex) return l;
        if (fine > 1) {
            const GLuint t = spare();
            clear(aim(t), 0.f);
            glDisable(GL_BLEND);
            gl::port(0, 0, c.w, c.h);
            styles_.fold(l.tex, fine, empty_);
            gl::port(0, 0, w_, h_);
            l.tex = t;
        }
        if (small) {
            const GLuint t = spare();
            clear(aim(t), 0.f);
            glDisable(GL_BLEND);
            styles_.cells(l.tex, gl::Affine::of([&](float x, float y, float* u, float* v) { c.show.invert(x, y, u, v); }), c.show.scale, empty_);
            l.tex = t;
        }
        if (style.glow && !base.bent) shine(l, k, view, base, paper, live ? S.liveSerial() : 0);
        return l;
    }
    /**
     * O brilho calcula-se numa folha mais pequena: esbatido, o detalhe não faz falta. Cobre o que se vê e a margem de onde ainda chega luz;
     * o que está fora do ecrã pinta-se só para isso, para o brilho ser o mesmo em qualquer zoom. Guarda-se: enquanto o desenho e a vista
     * forem os mesmos não se volta a fazer. [live]: o traço em curso (0 = nenhum).
     */
    void shine(Leaf& l, Cel& k, const Xform& view, const Xform& base, const app::Paper& paper, uint64_t live) {
        const float sd = style::sigma(l.style), reach = sd * 3.f;
        const auto box = [&](const Xform& X, float w, float h, float b[4]) {  // na folha
            b[0] = b[1] = 1e30f; b[2] = b[3] = -1e30f;
            for (int i = 0; i < 4; ++i) {
                float x, y, u, v;
                X.apply(i & 1 ? w : 0.f, i & 2 ? h : 0.f, &x, &y);
                base.invert(x, y, &u, &v);
                b[0] = std::min(b[0], u); b[1] = std::min(b[1], v); b[2] = std::max(b[2], u); b[3] = std::max(b[3], v);
            }
        };
        float eye[4], page[4];
        box({}, static_cast<float>(w_), static_cast<float>(h_), eye);
        box(paper.view, paper.w, paper.h, page);
        const bool all = eye[0] <= page[0] && eye[1] <= page[1] && eye[2] >= page[2] && eye[3] >= page[3];
        const float x0 = std::max(page[0], eye[0] - reach) - reach * 0.02f, y0 = std::max(page[1], eye[1] - reach) - reach * 0.02f;
        const float x1 = std::min(page[2], eye[2] + reach), y1 = std::min(page[3], eye[3] + reach);
        if (x1 <= x0 || y1 <= y0) return;
        // à volta da folha há espaço para a luz que sai dela; se não, a textura acabava onde ainda brilha
        const float left = x0 - reach, top = y0 - reach, wide = x1 - x0 + 2.f * reach, tall = y1 - y0 + 2.f * reach;
        const float g = std::max({sd * 0.25f, wide / static_cast<float>(w_ - 4), tall / static_cast<float>(h_ - 4)});  // píxeis da folha por cada um destes
        Xform to;
        to.scale = 1.f / g; to.ox = 1.f - std::floor(left / g); to.oy = 1.f - std::floor(top / g);
        const auto screenOf = [&](float x, float y, float* u, float* v) { float a, b; to.invert(x, y, &a, &b); base.apply(a, b, u, v); };
        const uint32_t c = l.style.color;
        l.glow = {0, gl::Affine::of([&](float x, float y, float* u, float* v) { float p, q; base.invert(x, y, &p, &q); to.apply(p, q, u, v); }),
                  static_cast<float>((c >> 16) & 255) / 255.f, static_cast<float>((c >> 8) & 255) / 255.f, static_cast<float>(c & 255) / 255.f, static_cast<float>(l.style.alpha) / 100.f, style::gain(l.style)};
        const int tw = std::min(w_, static_cast<int>(std::ceil(wide / g)) + 3), th = std::min(h_, static_cast<int>(std::ceil(tall / g)) + 3);
        Light& light = lightFor(live ? live : k.ink, live ? 2 : 1, {view, base, paper.view}, {paper.w, paper.h, static_cast<float>(l.style.size), static_cast<float>(l.style.pixel)}, tw, th);
        l.glow.tex = light.tex;
        if (light.ready) return;
        light.ready = true;
        ++glows;
        GLuint far = 0;
        float away = 0.f;
        if (!all) {  // a folha toda, sem depender da vista: andar e aumentar não a voltam a pintar
            const Xform on = paper.view.inverse().after(view);
            away = std::min(static_cast<float>(w_) / paper.w, static_cast<float>(h_) / paper.h);
            Light& page_ = lightFor(k.ink, 0, {on, {}, {}}, {paper.w, paper.h, 0.f, 0.f}, w_, h_);
            far = page_.tex;
            if (!page_.ready) {
                page_.ready = true;
                Xform fit;
                fit.scale = away;
                const GLuint t = spare();
                if (k.pose) posed(k, t, fit.after(on), *k.pose); else whole(k, t, fit.after(on));
                clear(aim(far), 0.f); glDisable(GL_BLEND);
                styles_.fold(t, 1, empty_, true);
                --spared_;
            }
        }
        const GLuint a = light.tex, b = spare();
        const int cells = std::max(1, std::min(6, static_cast<int>(std::ceil(g * base.scale * 0.5f))));
        const auto onto = [&](GLuint t) { clear(aim(t), 0.f); glDisable(GL_BLEND); gl::port(0, 0, tw, th); };  // só a parte que se usa
        onto(a);
        styles_.gather(l.tex, far, away, gl::Affine::of(screenOf), gl::Affine::of([&](float x, float y, float* u, float* v) { paper.view.invert(x, y, u, v); }), paper.w, paper.h, cells, empty_);
        onto(b);
        styles_.blur(a, true, sd / g, empty_);
        onto(a);
        styles_.blur(b, false, sd / g, empty_);
        gl::port(0, 0, w_, h_);
        --spared_;  // a do meio já não faz falta
    }
    /** Um brilho guardado (um canal), ou a folha de onde se tira. [ink]: o desenho de que é; [kind]: 0 a folha, 1 o brilho, 2 com o traço em curso. */
    struct Light { uint64_t ink = 0; int kind = 0; std::array<Xform, 3> seen; std::array<float, 4> of{}; GLuint tex = 0; int w = 0, h = 0; uint64_t used = 0; bool ready = false; };
    static constexpr size_t kLights = size_t{32} << 20;
    /** O que já se fez para isto, ou um lugar para o fazer. */
    Light& lightFor(uint64_t ink, int kind, const std::array<Xform, 3>& seen, const std::array<float, 4>& of, int w, int h) {
        size_t bytes = 0;
        for (Light& l : lights_) {
            if (l.ink == ink && l.kind == kind && l.of == of && l.seen == seen) { l.used = tick_; return l; }
            bytes += static_cast<size_t>(l.w) * static_cast<size_t>(l.h);
        }
        const int tw = std::min(w_, (w + 63) / 64 * 64), th = std::min(h_, (h + 63) / 64 * 64);  // às dezenas, para a mesma textura servir a seguir
        const auto old = [&](const Light& l) { return l.used != tick_; };
        // o do traço em curso só serve uma vez: é o primeiro a dar o lugar; depois, o que não se usa há mais tempo
        const auto before = [](const Light& a, const Light& b) { return (a.kind == 2) != (b.kind == 2) ? a.kind == 2 : a.used < b.used; };
        while (bytes + static_cast<size_t>(tw) * static_cast<size_t>(th) > kLights || std::any_of(lights_.begin(), lights_.end(), [&](const Light& l) { return l.kind == 2 && old(l); })) {
            auto out = lights_.end();
            for (auto it = lights_.begin(); it != lights_.end(); ++it) if (old(*it) && (out == lights_.end() || before(*it, *out))) out = it;
            if (out == lights_.end()) break;
            if (out->w == tw && out->h == th) {
                out->ink = ink; out->kind = kind; out->seen = seen; out->of = of; out->used = tick_; out->ready = false;
                return *out;
            }
            bytes -= static_cast<size_t>(out->w) * static_cast<size_t>(out->h);
            glDeleteTextures(1, &out->tex);
            lights_.erase(out);
        }
        lights_.push_back({ink, kind, seen, of, makeTexture(tw, th, GL_R8), tw, th, tick_, false});
        return lights_.back();
    }
    /** Junta-as de baixo para cima ao alvo, a textura [target] ou o framebuffer [out], que já tem o papel. */
    void stack(const std::vector<Leaf>& list, GLuint target, float fh, float paper, GLuint out = 0) {
        bool reads = false;  // algum modo precisa de ler o que está por baixo?
        for (const Leaf& l : list) reads = reads || (!l.clip && l.style.mode != style::Normal);
        // 1. as que estão presas juntam-se primeiro à sua, para contarem como uma só
        std::vector<std::pair<const Leaf*, GLuint>> flat;
        for (size_t i = 0; i < list.size();) {
            const Leaf& base = list[i++];
            GLuint t = base.tex;
            for (bool own = false; i < list.size() && list[i].clip; ++i) {
                const Leaf& l = list[i];
                if (!base.tex || !l.tex) continue;
                if (!own || l.style.mode != style::Normal) {
                    const GLuint n = spare();
                    clear(aim(n), 0.f);
                    if (l.style.mode == style::Normal) { glDisable(GL_BLEND); quad(t, 0, 0, 0, 0.f, 1.f, kNone); styles_.mix(l.tex, l.glow, l.opacity, 0, 0, true, 0.f, empty_); }
                    else styles_.mix(l.tex, l.glow, l.opacity, l.style.mode, t, true, 0.f, empty_);
                    t = n;
                    own = true;
                } else { aim(t); styles_.mix(l.tex, l.glow, l.opacity, 0, 0, true, 0.f, empty_); }
            }
            if (t) flat.push_back({&base, t});
        }
        // 2. e depois todas
        GLuint now = 0, other = 0;
        if (reads) { now = spare(); other = spare(); clear(aim(now), paper); }
        else if (target) aim(target);
        else glBindFramebuffer(GL_FRAMEBUFFER, out);
        const float up = reads ? 0.f : fh;
        for (const auto& [l, t] : flat) {
            if (l->tint) { ghost(t, l->tint, up, l->opacity); continue; }
            if (l->style.mode != style::Normal) { aim(other); styles_.mix(t, l->glow, l->opacity, l->style.mode, now, false, 0.f, empty_); std::swap(now, other); }
            else styles_.mix(t, l->glow, l->opacity, 0, 0, false, up, empty_);
        }
        if (!reads) return;
        if (target) aim(target); else glBindFramebuffer(GL_FRAMEBUFFER, out);
        glDisable(GL_BLEND);
        quad(now, 0, 0, 0, fh, 1.f, kNone);
        gl::blendFor(canvas::Layer::OVER);
    }
    static constexpr float kNone[4] = {0.f, 0.f, 0.f, 0.f};

    static constexpr size_t kBudget = size_t{120} << 20;  // texturas de desenhos guardadas
    static constexpr size_t kInkBudget = size_t{160} << 20;  // e os traços deles

    /** O que um item manda para a GPU: as peças da malha (uma; quatro na borda suave) ou os toques. */
    struct Shape {
        gl::Stroke part[4];
        float strength[4] = {1.f, 1.f, 1.f, 1.f};
        int parts = 0;
        gl::DabStroke dabs;
        bool toned = false;  // a peça está na malha com sombra
        float detail = 1.f;  // quantas vezes mais fina do que a malha normal (o laço aumentou o traço)

        size_t size() const {
            size_t n = static_cast<size_t>(dabs.count);
            for (int i = 0; i < parts; ++i) n += static_cast<size_t>(part[i].count);
            return n;
        }
    };
    /** O mesmo antes de se juntar à malha do desenho (calcula-se em paralelo). */
    struct Raw {
        studio::ink::Spine spine[4];
        float strength[4] = {1.f, 1.f, 1.f, 1.f};
        int parts = 0;
        stroke::DabRecipe dabs;
        blocks::Cover cover;
        std::vector<float> polys, tones;  // geometria (studio_shapes.hpp); [tones]: com sombra
        float detail = 1.f;
    };

    /** Um balde na GPU: a sua grelha e os quadradinhos cheios e de borda (studio_blocks.hpp). Ou uma imagem (studio_glimage.hpp). */
    struct Grid {
        GLuint tex = 0, map = 0;
        int group = 8;
        gl::BlockBuffer full, edge;
        std::shared_ptr<const gl::Picture> picture;
        void release() {
            picture.reset();
            if (tex) glDeleteTextures(1, &tex);
            if (map) glDeleteTextures(1, &map);
            full.release(); edge.release();
            tex = map = 0;
        }
    };

    /** Os itens de um desenho (lidos uma vez) e a sua geometria. */
    struct Cel {
        GLuint tex = 0;
        std::vector<dpaint::Item> items;
        std::vector<Shape> mesh;       // um por item (vazio nos que não vão por geometria)
        std::vector<Grid> grids;       // um por item: a grelha de cada balde (vazia = ainda não enviada)
        size_t gridBytes = 0;
        gl::Buffers buf, shadedBuf;    // lisos; com sombra
        gl::DabBuffer dabBuf;          // os toques de todos os itens
        gl::BlockBuffer cellBuf;       // os quadradinhos que os traços de toques tocam
        gl::Mesh geo, shaded;          // o que ainda vai a caminho da GPU: depois de lá estar, já cá não está
        std::vector<float> dabs, cells;
        size_t inkBytes() const { return buf.bytes() + shadedBuf.bytes() + dabBuf.data.room + cellBuf.data.room; }
        /** A tinta que lá está deixa de contar: a próxima começa do princípio. */
        void restart() { geo = {}; shaded = {}; dabs.clear(); cells.clear(); buf.restart(); shadedBuf.restart(); dabBuf.data.restart(); cellBuf.data.restart(); cellBuf.count = 0; }
        size_t strokes = 0;  // traços do documento já lidos
        uint32_t rewrite = 0;
        uint64_t placed = 0;  // [app::Session::placedSerial] com que os lugares foram lidos
        bool loaded = false, anyFill = false;
        bool waiting = false;  // tem imagens ainda por abrir
        bool plain = true;    // toda a tinta é normal: nem borrachas nem tinta presa à que já lá está
        Xform painted;
        bones::Ref pose;     // e dobrado assim
        float box[4] = {0.f, 0.f, 0.f, 0.f};  // o que há nele, na folha (só se faz com ossos)
        bool boxed = false;
        bool valid = false;  // a textura está certa para [painted]
        uint64_t used = 0, generation = 0;
        uint64_t ink = 0;  // muda com o que está desenhado, e não com a vista
    };

    /** A folha tapa o ecrã inteiro (de perto): fora dela não há nada para pintar. */
    bool sheetCovers() const {
        const Xform& X = at_.paper.view;
        const float edge = 1.f / std::max(0.01f, X.scale);
        for (int i = 0; i < 4; ++i) {
            float x, y;
            X.invert(i & 1 ? static_cast<float>(w_) : 0.f, i & 2 ? static_cast<float>(h_) : 0.f, &x, &y);
            if (x < edge || y < edge || x > at_.paper.w - edge || y > at_.paper.h - edge) return false;
        }
        return true;
    }

    static bool ink(const dpaint::Item& it) { return !it.isImage && it.el.kind == render::Element::INK; }
    /** Tinta de contorno (lisa, com grão ou de borda suave) e geometria: vai pela malha. */
    static bool meshed(const dpaint::Item& it) {
        return ink(it) && (it.el.spec.kind == stroke::SOLID || it.el.spec.kind == stroke::SOFT_STACK || it.el.spec.kind == stroke::SHAPES);
    }
    static bool dabbed(const dpaint::Item& it) { return ink(it) && stroke::isDabs(it.el.spec); }
    /**
     * A malha é uma só para todos os zooms: o zoom muda apenas a matriz e nunca refaz contornos. Amostrada como para 800 %,
     * no zoom máximo (4000 %) a borda afasta-se menos de um píxel da borda exata.
     */
    static constexpr float kMeshScale = 8.f;
    /** O detalhe de que um item precisa: um traço aumentado 3 vezes pelo laço vê-se 3 vezes mais de perto. */
    static float detailOf(const dpaint::Item& it) {
        float d = 1.f;
        while (d < it.place.scale * (it.place.bent ? 1.5f : 1.f) && d < 64.f) d *= 2.f;
        return d;
    }
    static Raw prepare(const dpaint::Item& it) {
        Raw out;
        out.detail = detailOf(it);
        if (dabbed(it)) {
            out.dabs = gl::sheetDabs(it.el.spec, it.el.pts);
            out.cover = blocks::cover(out.dabs.dabs.data(), out.dabs.dabs.size() / dabs::kStride, dabs::kStride, gl::reachOf(out.dabs.tip));
            return out;
        }
        if (!meshed(it) || it.el.pts.empty()) return out;
        const stroke::Spec& S = it.el.spec;
        if (S.kind == stroke::SHAPES) { out.polys = stroke::shapePolys(S, it.el.pts, &out.tones); return out; }
        auto add = [&](float width, float strength) {
            std::vector<studio::ink::Sample> in;
            const studio::ink::Params P = stroke::detail::inkParams(S, it.el.pts, width, kMeshScale * out.detail, in);
            out.spine[out.parts] = studio::ink::spine(in, P);
            out.strength[out.parts++] = strength;
        };
        if (S.kind == stroke::SOLID) { add(S.erase ? S.width + S.eraserBleed : S.width, 1.f); return out; }
        // borda suave: do miolo para fora, cada peça já com a opacidade que as passagens da CPU somam até ela
        const stroke::SoftStack k = stroke::softStack(S);
        float sum[4], a = 0.f;
        for (int i = 0; i < 4; ++i) sum[i] = a += (1.f - a) * k.alpha[i];
        for (int i = 3; i >= 0; --i) add(k.width[i], sum[i]);
        return out;
    }
    static Shape join(const Raw& r, Cel& c) {
        Shape s;
        s.detail = r.detail;
        s.parts = r.parts;
        s.toned = !r.tones.empty();
        const auto put = [](gl::Stroke k, const gl::Buffers& after) { k.first += static_cast<int>(after.marks()); return k; };
        if (!r.polys.empty()) { s.part[0] = s.toned ? put(gl::append(c.shaded, r.polys, &r.tones), c.shadedBuf) : put(gl::append(c.geo, r.polys), c.buf); s.parts = 1; }
        for (int i = 0; i < r.parts; ++i) { s.part[i] = put(gl::append(c.geo, r.spine[i], 0.12f / (kMeshScale * r.detail)), c.buf); s.strength[i] = r.strength[i]; }
        if (!r.dabs.dabs.empty()) {
            s.dabs = gl::append(c.dabs, r.dabs);
            s.dabs.first += static_cast<int>(c.dabBuf.count());
            s.dabs.cells = c.cellBuf.count + static_cast<int>(c.cells.size() / 2);
            s.dabs.cellCount = static_cast<int>(r.cover.at.size() / 2);
            s.dabs.cellSide = r.cover.side;
            c.cells.insert(c.cells.end(), r.cover.at.begin(), r.cover.at.end());
        }
        return s;
    }
    /** Leva para a GPU o que se juntou, para o fim do que ela já tem. */
    static void upload(Cel& c) {
        c.buf.add(c.geo);
        c.shadedBuf.add(c.shaded);
        if (!c.dabs.empty()) c.dabBuf.add(c.dabs.data(), c.dabs.size());
        c.cellBuf.add(c.cells);
        c.dabs = {}; c.cells = {};
    }

    /** Traz as imagens que entretanto se abriram; se alguma se perdeu, o desenho volta a ler-se. */
    void arrive(Cel& c, int ms) {
        if (!c.waiting) return;
        c.waiting = false;
        for (dpaint::Item& it : c.items) {
            if (!it.waiting) continue;
            const photo::Opener::Key key{projectSerial_, it.blob};
            png::Image img;
            const size_t i = static_cast<size_t>(&it - c.items.data());
            if (c.grids.size() < c.items.size()) c.grids.resize(c.items.size());
            const std::shared_ptr<const gl::Picture> had = images_.find(it.blob);
            if (!had && ms > 0) photo::opener().wait(key, ms);
            if (had) {
                dpaint::resizeImage(&it, had->w, had->h);
                c.grids[i].picture = had;
                c.gridBytes += had->bytes();
            } else if (photo::opener().take(key, &img)) {
                dpaint::resizeImage(&it, img.w, img.h);
                it.img = std::move(img);
                if (pictured(it)) picture(c, i);
            } else {
                if (!photo::opener().has(key)) c.loaded = false;
                c.waiting = true;
                continue;
            }
            it.waiting = false;
            c.valid = false;
        }
    }
    /** Prepara os desenhos com imagens dos frames à volta (um de cada vez), para já estarem prontos quando lá se chegar. */
    void ahead(app::Session& S) {
        const pdoc::Doc& doc = project_->doc;
        std::vector<int64_t> next;
        for (const int step : {1, 2, -1}) {
            int64_t f = at_.frame + step;
            if (S.playing() && f >= S.length()) f -= S.length();
            if (f < 0 || f >= S.length()) continue;
            for (const pdoc::Layer& l : doc.layers) if (pdoc::Doc::opacityAt(l, f) > 0) next.push_back(doc.drawingAt(l, f));
        }
        ahead(S, next);
    }
    void ahead(app::Session& S, const std::vector<int64_t>& next) {
        const pdoc::Doc& doc = project_->doc;
        for (const int64_t id : next) {
            const auto d = doc.drawings.find(id);
            if (id < 0 || d == doc.drawings.end() || std::none_of(d->second.strokes.begin(), d->second.strokes.end(), [](const pdoc::Stroke& s) { return s.imageBlob >= 0; })) continue;
            const auto had = cels_.find(id);
            if (had != cels_.end() && had->second->loaded && !had->second->waiting) { had->second->used = tick_; continue; }
            if (had != cels_.end() && had->second->loaded && photo::opener().arrivals() == ahead_) { waiting_ = true; continue; }
            if (bytes_ > kBudget / 2 || inkBytes_ > kInkBudget / 2) return;  // só com espaço: senão tirava o que está à vista
            ahead_ = photo::opener().arrivals();
            Cel& c = cel(S, id, true);
            if (c.waiting) waiting_ = true;
            more_ = true;
            return;
        }
    }

    /** Uma cópia acabada de fazer fica com a geometria e a pintura do desenho donde saiu: nada se calcula outra vez, tenha ele os traços que tiver. */
    void inherit(app::Session& S, int64_t id, Cel& c, const pdoc::Drawing& d) {
        const auto had = cels_.find(S.copiedFrom(id));
        if (had == cels_.end() || had->second.get() == &c) return;
        const Cel& o = *had->second;
        if (!o.loaded || o.waiting || o.strokes > d.strokes.size()) return;
        for (const dpaint::Item& it : o.items) if (!it.uid || it.stroke >= d.strokes.size() || d.strokes[it.stroke].uid != it.uid || d.strokes[it.stroke].set != it.set || !(d.strokes[it.stroke].place == it.place)) return;
        c.items = o.items;
        c.mesh = o.mesh;
        c.buf.copy(o.buf); c.shadedBuf.copy(o.shadedBuf); c.dabBuf.copy(o.dabBuf); c.cellBuf.copy(o.cellBuf);
        c.grids.resize(o.grids.size());  // os baldes enviam-se quando se pintarem
        for (size_t i = 0; i < o.grids.size(); ++i) if ((c.grids[i].picture = o.grids[i].picture)) c.gridBytes += c.grids[i].picture->bytes();
        c.strokes = o.strokes;
        c.rewrite = S.rewriteCount(id);
        c.placed = o.placed;
        c.anyFill = o.anyFill; c.plain = o.plain;
        c.loaded = true;
        if (!o.valid || !o.tex) return;
        c.tex = makeTexture(w_, h_);
        glBindFramebuffer(GL_FRAMEBUFFER, plainFbo_);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, o.tex, 0);
        glBindTexture(GL_TEXTURE_2D, c.tex);
        glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w_, h_);
        c.painted = o.painted;
        c.pose = o.pose;
        c.valid = true;
        c.ink = c.generation = ++generation_;
        ++inherited;
    }
    /** Uma fotografia que se está a retocar: envia-se só o bocado que mudou, e pinta-se outra vez o desenho que a mostra. */
    void retouched(app::Session& S) {
        app::Session::Live& l = S.live;
        if (spoiled_ >= 0 && l.blob != spoiled_) {  // acabou-se: o que se enviou já não é o que está guardado
            images_.forget(spoiled_);
            for (auto it = cels_.begin(); it != cels_.end();) {
                const Cel& c = *it->second;
                if (std::any_of(c.items.begin(), c.items.end(), [&](const dpaint::Item& i) { return i.isImage && i.blob == spoiled_; })) { drop(*it->second); it = cels_.erase(it); } else ++it;
            }
            spoiled_ = -1;
        }
        if (l.blob < 0 || !l.image || l.x1 <= l.x0) return;
        const auto p = images_.find(l.blob);
        if (!p) return;
        gl::Images::patch(*p, *l.image, l.x0, l.y0, l.x1, l.y1);
        spoiled_ = l.blob;
        l.x0 = l.y0 = l.x1 = l.y1 = 0;
        for (auto& c : cels_) for (const Grid& g : c.second->grids) if (g.picture == p) c.second->valid = false;
    }
    Cel& cel(app::Session& S, int64_t id, bool early = false) {
        std::unique_ptr<Cel>& slot = cels_[id];
        if (!slot) slot = std::make_unique<Cel>();
        Cel& c = *slot;
        c.used = tick_;
        pstore::Project& P = *project_;
        const auto d = P.doc.drawings.find(id);
        const size_t n = d == P.doc.drawings.end() ? 0 : d->second.strokes.size();
        if (!c.loaded && d != P.doc.drawings.end()) inherit(S, id, c, d->second);
        arrive(c, early ? 0 : at_.film ? 2000 : S.playing() ? 120 : 25);
        const uint32_t rewrite = S.rewriteCount(id);
        const bool reload = !c.loaded || c.rewrite != rewrite || n < c.strokes;
        size_t fresh = c.items.size();  // primeiro item novo
        // O desenho mudou sem ser no fim (desfazer, laço, apagar um traço): os traços que já se conheciam aproveitam-se com a sua
        // geometria, só se calculam os que são mesmo novos.
        std::map<uint64_t, size_t> known;
        Cel old;
        if (reload) {
            old.items.swap(c.items);
            old.mesh.swap(c.mesh);
            old.grids.swap(c.grids);
            for (size_t i = 0; i < old.items.size(); ++i) if (old.items[i].uid && !old.items[i].waiting) known[old.items[i].uid] = i;
            c.gridBytes = 0;
            c.strokes = 0;
            c.anyFill = false;
            c.plain = shortcuts;
            c.valid = false;
            fresh = 0;
        }
        const bool more = reload || n > c.strokes;
        std::vector<size_t> todo;  // itens sem geometria
        size_t kept = 0;
        for (size_t i = c.strokes; i < n; ++i) {
            pdoc::Stroke& s = d->second.strokes[i];
            if (!s.uid) s.uid = pdoc::freshUid();
            dpaint::Item it;
            Shape shape;
            Grid grid;
            const auto had = known.find(s.uid);
            const bool ready = had != known.end();
            if (ready) {
                const size_t k = had->second;
                known.erase(had);  // uma cópia do mesmo traço no mesmo desenho lê-se outra vez
                it = std::move(old.items[k]);
                shape = old.mesh[k];
                kept += shape.size();
                if (k < old.grids.size()) std::swap(grid, old.grids[k]);
                it.stroke = i;
                it.set = s.set;
                it.place = s.place;
            } else if (!dpaint::itemAt(P, id, i, true, &it, [&](const std::vector<uint8_t>& file, dpaint::Item* one) {
                const photo::Opener::Key key{projectSerial_, one->blob};
                grid.picture = images_.find(one->blob);  // já cá está: nem se abre
                if (grid.picture) { one->img.w = grid.picture->w; one->img.h = grid.picture->h; }
                else if (!photo::opener().take(key, &one->img)) { photo::opener().ask(key, file); one->waiting = c.waiting = true; }
                return true;
            })) continue;
            if (!it.isImage && render::isFill(it.el)) c.anyFill = true;
            else if (dpaint::opOf(it) != canvas::Layer::OVER) c.plain = false;
            if (grid.picture) c.gridBytes += grid.picture->bytes();
            if (grid.tex) c.gridBytes += static_cast<size_t>(it.el.fill.w) * it.el.fill.h;
            if (!ready || detailOf(it) > shape.detail) todo.push_back(c.items.size());
            c.items.push_back(std::move(it));
            c.mesh.push_back(shape);
            c.grids.push_back(grid);
        }
        if (reload) dropGrids(old);
        if (more && !early) arrive(c, at_.film ? 2000 : S.playing() ? 120 : 25);
        if (c.waiting) waiting_ = true;
        c.strokes = n;
        c.rewrite = rewrite;
        c.loaded = true;
        // a malha que já ninguém usa: quando pesa mais do que a que se usa, faz-se de novo
        if (reload && c.buf.marks() + c.shadedBuf.marks() + c.dabBuf.count() > 2 * kept + 60000) {
            c.restart();
            todo.resize(c.items.size());
            for (size_t i = 0; i < todo.size(); ++i) todo[i] = i;
        }
        // o laço mudou o lugar de alguns traços (ou está a mudar, com o dedo)
        const app::Lifted* lift = S.lifted() && S.lifted()->drawing == id ? S.lifted() : nullptr;
        if (more || c.placed != S.placedSerial()) {
            c.placed = S.placedSerial();
            for (size_t i = 0; i < c.items.size(); ++i) {
                dpaint::Item& it = c.items[i];
                Xform to = d->second.strokes[it.stroke].place;
                if (lift && std::binary_search(lift->strokes.begin(), lift->strokes.end(), it.stroke)) to = lift->move.after(to);
                if (to == it.place) continue;
                it.place = to;
                c.valid = false;
                if (detailOf(it) > c.mesh[i].detail && std::find(todo.begin(), todo.end(), i) == todo.end()) todo.push_back(i);
            }
        }
        if (!todo.empty()) {
            // as linhas centrais e os toques calculam-se em paralelo; só a junção é em fila
            std::vector<Raw> raw(todo.size());
            pool::parallelFor(raw.size(), [&](size_t i) { raw[i] = prepare(c.items[todo[i]]); });
            for (size_t i = 0; i < todo.size(); ++i) c.mesh[todo[i]] = join(raw[i], c);
            upload(c);
            stats.built += static_cast<int>(todo.size());
        }

        if (early) { c.valid = false; return c; }  // pinta-se quando se vir
        if (c.items.empty()) {  // desenho vazio: nem gasta uma textura
            if (c.tex || !c.generation) c.ink = c.generation = ++generation_;  // já vazio, nada mudou
            if (c.tex) glDeleteTextures(1, &c.tex);
            c.tex = 0;
            c.valid = false;
            return c;
        }
        if (!c.tex) { c.tex = makeTexture(w_, h_); c.valid = false; }
        const Xform& X = at_.view;
        const bones::Ref& skin = at_.skin;
        const bool sameView = c.valid && c.painted == X && bones::same(c.pose, skin);
        if (!c.valid || fresh < c.items.size()) c.boxed = false;
        if (!c.valid || fresh < c.items.size() || !bones::same(c.pose, skin)) c.ink = generation_ + 1;
        if (sameView && fresh == c.items.size()) return c;
        // Com baldes o desenho tem dois grupos, os baldes por baixo de toda a tinta. Se a tinta é toda normal, é o mesmo que pintar
        // primeiro uns e depois a outra; se não (uma borracha apaga cada grupo à parte), os grupos pintam-se em separado e juntam-se.
        // Tinta acabada de fazer junta-se ao que está pintado, seja ele qual for: normal, só dentro ou por trás, as contas são as mesmas.
        bool onTop = !c.anyFill;
        if (!onTop && shortcuts) onTop = std::none_of(c.items.begin() + static_cast<std::ptrdiff_t>(fresh), c.items.end(), [](const dpaint::Item& it) { return isFill(it) || dpaint::erases(it) || it.set; });
        if (skin) {
            posed(c, c.tex, X, *skin);
        } else if (sameView && onTop) {
            paint(c, c.tex, true, looking(X), fresh, c.items.size(), All);
            ++appendPaints;
        } else if (lift) {
            paintLifted(c, id, X, *lift);
        } else {
            whole(c, c.tex, X);
            ++fullPaints;
        }
        c.painted = X;
        c.pose = skin;
        c.valid = true;
        c.generation = ++generation_;
        return c;
    }

    /** O desenho todo, do princípio, na textura [target]. */
    /** Uma coisa a pintar: um item do desenho, ou uma textura que já o traz pintado. */
    struct Step {
        size_t item = 0;
        GLuint tex = 0;
        size_t look = 0;  // por onde se vê, dos de [Looks]
    };
    /** Por onde se vê o desenho: a vista. Dobrado pelos ossos, os bocados de uma página (studio_flex.hpp), cada um só dentro da sua caixa. */
    struct Looks {
        std::vector<flex::Look> all;
        bool cut = false;
        const Xform& view(const Step& s) const { return all[s.look].view; }
        gl::Box box(const Step& s) const { const flex::Look& l = all[s.look]; return {l.x0, l.y0, l.x1, l.y1}; }
    };
    Looks looking(const Xform& X) const { return {{{X, 0, 0, w_, h_}}, false}; }
    static gl::Box meet(const gl::Box& a, const gl::Box& b) { return {std::max(a.x0, b.x0), std::max(a.y0, b.y0), std::min(a.x1, b.x1), std::min(a.y1, b.y1)}; }
    void whole(Cel& c, GLuint target, const Xform& X) { whole(c, target, looking(X)); }
    void whole(Cel& c, GLuint target, const Looks& X) {
        if (!c.anyFill || (c.plain && X.cut)) { paint(c, target, false, X, 0, c.items.size(), c.anyFill ? Ordered : All); return; }
        inkGroup(c, X);
        paint(c, target, false, X, 0, c.items.size(), Fills, group_);
    }
    /**
     * A tinta do desenho, sem os baldes, na textura [group_]. Um balde novo não mexe nela: numa folha com centenas de traços pinta-se só a cor e
     * põe-se a tinta por cima, em vez de se fazer tudo outra vez.
     */
    struct Held {
        struct One { uint64_t uid; uint32_t set; Xform place; bool operator==(const One& o) const { return uid == o.uid && set == o.set && place == o.place; } };
        std::vector<One> ink;
        Xform view;
        bool on = false;
    };
    void inkGroup(Cel& c, const Looks& X) {
        if (!group_) group_ = makeTexture(w_, h_);
        const std::vector<size_t> pick = pickOf(c, 0, c.items.size(), Ink);
        Held now;
        now.on = !X.cut;
        now.view = X.all[0].view;
        for (const size_t i : pick) {
            const dpaint::Item& it = c.items[i];
            now.on = now.on && !it.isImage && it.uid;
            now.ink.push_back({it.uid, it.set, it.place});
        }
        const size_t had = held_.ink.size();
        const bool same = now.on && held_.on && held_.view == now.view && had <= pick.size() && std::equal(held_.ink.begin(), held_.ink.end(), now.ink.begin()) &&
                          std::none_of(now.ink.begin() + static_cast<std::ptrdiff_t>(had), now.ink.end(), [](const Held::One& o) { return o.set != 0; });
        if (!same) { paint(c, group_, false, X, 0, c.items.size(), Ink); ++inkPaints; }
        else if (had < pick.size()) paint(c, group_, true, X, pick[had], c.items.size(), Ink);
        held_ = std::move(now);
    }
    /** O desenho dobrado pelos ossos, na textura dele. */
    void posed(Cel& c, GLuint target, const Xform& X, const bones::Skin& skin) {
        if (!c.boxed) { c.boxed = true; if (!dpaint::boundsOf(c.items, c.box)) c.box[2] = c.box[0] = 0.f; }
        const std::vector<flex::Page> list = c.box[2] > c.box[0] ? flex::pages(skin, X, c.box, w_, h_) : std::vector<flex::Page>{};
        if (!page_) page_ = makeTexture(w_, h_);
        for (size_t i = 0; i < std::max<size_t>(1, list.size()); ++i) {
            if (i < list.size()) whole(c, page_, Looks{list[i].looks, true});
            aim(target);
            gl::port(0, 0, w_, h_);
            if (i == 0) clear(plainFbo_, 0.f);
            if (i >= list.size()) break;
            gl::blendFor(canvas::Layer::OVER);
            flexer_.draw(page_, list[i].tri, w_, h_);
        }
        ++posedPaints;
    }
    GLuint liveTexture(app::Session& S, const Cel& base, const dpaint::Item& it) {
        if (!live_) live_ = makeTexture(w_, h_);
        if (liveSerial_ == S.liveSerial() && liveBase_ == base.generation) return live_;
        const bool sameBase = liveBase_ == base.generation;
        liveSerial_ = S.liveSerial();
        liveBase_ = base.generation;
        if (dabbed(it)) return liveDabs(S, base, it, sameBase);
        if (it.el.kind == render::Element::INK && it.el.spec.kind == stroke::SHAPES && shapes::scattered(it.el.spec.tip)) return liveShapes(S, base, it, sameBase);
        tip_.stroke = 0;
        clearLive(it);
        liveCel_.mesh.assign(1, join(prepare(it), liveCel_));  // a mesma geometria de quando ficar no desenho
        upload(liveCel_);
        paint(liveCel_, live_, false, looking(at_.view), 0, 1, All, 0, base.tex);
        return live_;
    }

    /**
     * O traço de toques em curso. Os toques que ficaram iguais de uma imagem para a outra já não mudam: acumulam-se uma vez numa
     * página à parte. Em cada imagem só se pintam os da ponta, por cima dela, e só se refaz o pedaço do ecrã onde houve mudança. A
     * ordem e as contas são as do desenho largado, por isso o resultado é o mesmo, píxel a píxel. Se um toque guardado mudar (uma
     * ponta que afina com o comprimento), recomeça-se.
     */
    GLuint liveDabs(app::Session& S, const Cel& base, const dpaint::Item& it, bool sameBase) {
        constexpr int kBatch = 48;  // guardam-se aos lotes: menos passagens
        const Xform& X = at_.view;
        std::vector<float> all;
        gl::DabStroke s = gl::append(all, gl::sheetDabs(it.el.spec, it.el.pts));
        const size_t stride = dabs::kStride;
        const bool same = sameBase && tip_.stroke == S.liveStroke() && tip_.view == X && tip_.seed == it.el.spec.seed && tip_.kind == s.kind && tip_.variant == s.variant && tip_.casts.empty();
        int equal = 0;
        if (same) {
            const int most = std::min(s.count, static_cast<int>(tip_.dabs.size() / stride));
            while (equal < most && std::equal(all.begin() + static_cast<std::ptrdiff_t>(equal * stride), all.begin() + static_cast<std::ptrdiff_t>((equal + 1) * stride), tip_.dabs.begin() + static_cast<std::ptrdiff_t>(equal * stride))) ++equal;
        }
        const bool anew = !same || equal < tip_.kept;
        const int from = anew ? 0 : tip_.kept, keep = equal - from >= kBatch ? equal : from;
        gl::DabStroke part = s;
        part.first = from; part.count = s.count - from;
        gl::fit(all, &part);
        const gl::Box fresh = gl::screenBox(part, X, w_, h_);
        const gl::Box dirty = anew ? gl::Box{0, 0, w_, h_} : gl::join(fresh, tip_.box);
        const bool pair = tone::perPiece(stroke::dyeKind(it.el.spec));
        gl::Slot at{gl::Dabs::kKept, 0, dirty, pair};
        stats.dabs = part.count;
        if (!dirty.empty()) {
            liveCel_.dabBuf.upload(all.data() + static_cast<size_t>(from) * stride, static_cast<size_t>(part.count) * stride);
            gl::DabStroke run = s;
            run.first = 0; run.count = keep - from;
            if (anew || run.count > 0) {
                dabs_.beginPage(gl::Dabs::kKept, anew);
                if (run.count > 0) dabs_.cover(liveCel_.dabBuf, run, at, X, it.el.spec.width);
            }
            at.page = gl::Dabs::kLive;
            if (anew) dabs_.beginPage(gl::Dabs::kLive);
            dabs_.copyPage(gl::Dabs::kKept, gl::Dabs::kLive, dirty);
            run.first = keep - from; run.count = s.count - keep;
            if (run.count > 0) {
                dabs_.beginPage(gl::Dabs::kLive, false);
                dabs_.cover(liveCel_.dabBuf, run, at, X, it.el.spec.width);
            }
            // o pedaço do ecrã: o desenho por baixo e o traço por cima. Com uma área marcada precisa do stencil, e da beira suave que
            // o traço largado também tem
            const bool cut = !it.cuts.empty();
            if (cut) beginTarget(live_, !anew, anew ? base.tex : 0);
            else {
                glBindFramebuffer(GL_FRAMEBUFFER, plainFbo_);
                glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, live_, 0);
                gl::port(0, 0, w_, h_);
            }
            glDisable(GL_STENCIL_TEST);
            glDisable(GL_BLEND);
            glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
            glEnable(GL_SCISSOR_TEST);
            gl::cut(dirty.x0, dirty.y0, dirty.x1 - dirty.x0, dirty.y1 - dirty.y0);
            const float none[4] = {0, 0, 0, 0};
            if (base.tex) quad(base.tex, 0, 0, 0, 0.f, 1.f, none);
            else { glClearColor(0.f, 0.f, 0.f, 0.f); glClear(GL_COLOR_BUFFER_BIT); }
            if (cut) {
                cutter_.hide(it.cuts, X, w_, h_);
                cutter_.guard();
                glEnable(GL_SCISSOR_TEST);
            }
            dabs_.ink(at, it.el.spec, X, dpaint::inkOp(it.el.spec));
            glDisable(GL_SCISSOR_TEST);
            glDisable(GL_STENCIL_TEST);
            if (cut) endTarget(live_);
        }
        ++stats.textured;
        // a caixa da ponta: é o que a próxima imagem tem de limpar
        part.first = keep; part.count = s.count - keep;
        gl::fit(all, &part);
        tip_ = Tip{S.liveStroke(), X, it.el.spec.seed, s.kind, s.variant, keep, gl::screenBox(part, X, w_, h_), std::move(all), {}};
        return live_;
    }

    /**
     * O traço de formas em curso (erva, folhas, árvores). Cada forma é independente: só se refaz o pedaço do ecrã onde apareceu ou
     * mudou alguma, com todas as que lá tocam e pela mesma ordem. O resto do ecrã já está certo.
     */
    GLuint liveShapes(app::Session& S, const Cel& base, const dpaint::Item& it, bool sameBase) {
        const Xform& X = at_.view;
        const stroke::Spec& spec = it.el.spec;
        std::vector<shapes::Cast> all = stroke::shapeCasts(spec, it.el.pts);
        // cortado por uma área, o stencil já está ocupado com o recorte: pinta-se inteiro
        const bool anew = !(it.cuts.empty() && sameBase && tip_.stroke == S.liveStroke() && tip_.view == X && tip_.seed == spec.seed && !tip_.casts.empty());
        auto boxOf = [&](const shapes::Cast& c) {
            gl::DabStroke d;
            const float r = c.reach();
            d.count = 1;
            d.x0 = c.at.x - r; d.x1 = c.at.x + r; d.y0 = c.at.y - r; d.y1 = c.at.y + r;
            return gl::screenBox(d, X, w_, h_);
        };
        gl::Box dirty{0, 0, w_, h_};
        if (!anew) {
            dirty = {};
            const size_t most = std::min(all.size(), tip_.casts.size());
            size_t equal = 0;
            while (equal < most && all[equal] == tip_.casts[equal]) ++equal;
            for (const auto* list : {&all, &tip_.casts})
                for (size_t i = equal; i < list->size(); ++i) dirty = gl::join(dirty, boxOf((*list)[i]));
        }
        if (!dirty.empty()) {
            std::vector<shapes::Cast> near;
            for (const shapes::Cast& c : all)
                if (anew || boxOf(c).touches(dirty)) near.push_back(c);
            Raw raw;
            raw.polys = shapes::pieces(near, stroke::dyeKind(spec) == tone::VOLUME ? &raw.tones : nullptr);
            clearLive(it);
            liveCel_.mesh.assign(1, join(raw, liveCel_));
            upload(liveCel_);
            stats.dabs = static_cast<int>(near.size());
            beginTarget(live_, !anew, anew ? base.tex : 0);
            ++stats.rounds;
            if (!anew) {
                // o stencil fica com a marca do traço em todo o lado, menos no pedaço: só aí se pinta. Recortar as próprias peças
                // com o scissor mudava, em algumas GPU, o arredondamento da borda
                const float in[4] = {static_cast<float>(dirty.x0), static_cast<float>(dirty.y0), static_cast<float>(dirty.x1), static_cast<float>(dirty.y1)};
                glClearStencil(gl::Strokes::kFirstMark);
                glClear(GL_STENCIL_BUFFER_BIT);
                // o scissor só poupa trabalho; quem decide, por píxel inteiro, é o shader (com várias amostras o scissor pode cortar a meio)
                gl::cut(std::max(0, dirty.x0 - 2), std::max(0, dirty.y0 - 2), dirty.x1 - dirty.x0 + 4, dirty.y1 - dirty.y0 + 4);
                glEnable(GL_SCISSOR_TEST);
                glEnable(GL_STENCIL_TEST);
                glStencilFunc(GL_ALWAYS, 0, 0xFF);
                glStencilOp(GL_REPLACE, GL_REPLACE, GL_REPLACE);
                glDisable(GL_BLEND);
                quad(base.tex, 3, 0, 0, 0.f, base.tex ? 1.f : 0.f, in);  // o desenho por baixo, ou nada
                glDisable(GL_STENCIL_TEST);
                glDisable(GL_SCISSOR_TEST);
            }
            if (!near.empty()) items(liveCel_, looking(X), {Step{}}, 0, 1, std::vector<gl::Slot>(1));
            endTarget(live_);
        }
        tip_ = Tip{};
        tip_.stroke = S.liveStroke(); tip_.view = X; tip_.seed = spec.seed;
        tip_.casts = std::move(all);
        return live_;
    }
    void clearLive(const dpaint::Item& it) {
        liveCel_.items.assign(1, it);
        liveCel_.restart();
    }

    enum Group { All, Ink, Fills, Ordered };  // Ordered: os baldes e depois a tinta

    /** O item [i] toca no bocado [k]? Na dúvida, sim. */
    bool reaches(const Cel& c, size_t i, const Looks& V, size_t k) const {
        const dpaint::Item& it = c.items[i];
        const Shape& m = c.mesh[i];
        const flex::Look& l = V.all[k];
        const gl::Box b{l.x0, l.y0, l.x1, l.y1};
        const Xform X = it.seen(&l.view);
        if (dabbed(it)) return !meet(gl::screenBox(m.dabs, X, w_, h_), b).empty();
        if (meshed(it) && m.parts) return !gl::Strokes::misses(m.part[m.parts - 1], X, static_cast<float>(b.x0), static_cast<float>(b.y0), static_cast<float>(b.x1), static_cast<float>(b.y1)) ||
                                          !gl::Strokes::misses(m.part[0], X, static_cast<float>(b.x0), static_cast<float>(b.y0), static_cast<float>(b.x1), static_cast<float>(b.y1));
        if (isFill(it)) { const render::FillView v = render::fillViewBox(it.el, X, w_, h_); return !v.empty() && !meet({v.x0, v.y0, v.x1, v.y1}, b).empty(); }
        return true;
    }
    /** Os itens [from, to) da lista escolhida: um solto, ou um conjunto (pdoc::Stroke::set), que se pinta à parte. */
    struct Unit { size_t from, to; };

    static bool isFill(const dpaint::Item& it) { return !it.isImage && render::isFill(it.el); }
    static bool wanted(const dpaint::Item& it, Group group) {
        return group == All || (group == Fills ? dpaint::below(it) : dpaint::above(it));
    }
    static std::vector<size_t> pickOf(const Cel& c, size_t from, size_t to, Group group) {
        std::vector<size_t> pick;
        for (size_t i = from; i < to; ++i) if (wanted(c.items[i], group)) pick.push_back(i);
        return pick;
    }
    /** Reparte a lista em peças; os conjuntos que neste grupo só têm borrachas não contam. */
    static std::vector<Unit> unitsOf(const Cel& c, const std::vector<size_t>& pick) {
        std::vector<Unit> out;
        for (size_t from = 0, to; from < pick.size(); from = to) {
            const uint32_t set = c.items[pick[from]].set;
            to = from + 1;
            if (!set) { out.push_back({from, to}); continue; }
            bool seen = !dpaint::erases(c.items[pick[from]]);
            for (; to < pick.size() && c.items[pick[to]].set == set; ++to) seen = seen || !dpaint::erases(c.items[pick[to]]);
            if (seen) out.push_back({from, to});
        }
        return out;
    }

    /** Junta a [out] os passos das peças [from, to); cada conjunto pinta-se já numa textura das de [used]. */
    void stepsOf(Cel& c, const Looks& V, const std::vector<size_t>& pick, const std::vector<Unit>& units, size_t from, size_t to, size_t* used, std::vector<Step>* out) {
        for (size_t u = from; u < to; ++u) {
            std::vector<Step> mine;
            for (size_t k = units[u].from; k < units[u].to; ++k) for (size_t n = 0; n < V.all.size(); ++n) if (!V.cut || reaches(c, pick[k], V, n)) mine.push_back({pick[k], 0, n});
            if (!c.items[pick[units[u].from]].set) { out->insert(out->end(), mine.begin(), mine.end()); continue; }
            if (mine.empty()) continue;
            if (sets_.size() <= *used) sets_.push_back(makeTexture(w_, h_));
            const GLuint t = sets_[(*used)++];
            run(c, t, false, V, mine);
            out->push_back({0, t});
        }
    }

    /** Pinta os itens [from, to) do grupo na textura [target] (ver [run]). */
    void paint(Cel& c, GLuint target, bool load, const Looks& V, size_t from, size_t to, Group group, GLuint over = 0, GLuint base = 0) {
        std::vector<Step> steps;
        size_t used = 0;
        for (const Group g : group == Ordered ? std::vector<Group>{Fills, Ink} : std::vector<Group>{group}) {
            const std::vector<size_t> pick = pickOf(c, from, to, g);
            const std::vector<Unit> units = unitsOf(c, pick);
            stepsOf(c, V, pick, units, 0, units.size(), &used, &steps);
        }
        if (over) steps.push_back({0, over});
        run(c, target, load, V, steps, base);
        while (sets_.size() > 2) { glDeleteTextures(1, &sets_.back()); sets_.pop_back(); }
    }

    /**
     * Pinta os passos na textura [target]. [load]: por cima do que lá está; [base]: começa com esta textura. Primeiro acumulam-se
     * os toques nas páginas, depois pinta-se tudo pela ordem; se as páginas não chegam para todos, continua-se noutra volta.
     */
    void run(Cel& c, GLuint target, bool load, const Looks& V, const std::vector<Step>& steps, GLuint base = 0) {
        std::vector<gl::Slot> slots(steps.size());
        size_t at = 0;
        do {
            const size_t end = pages(c, V, steps, at, slots);
            beginTarget(target, load || at > 0, at > 0 ? 0 : base);
            ++stats.rounds;
            items(c, V, steps, at, end, slots);
            endTarget(target);
            at = end;
        } while (at < steps.size());
    }

    /**
     * O desenho com o que o laço tem na mão. O que fica quieto pinta-se uma vez para texturas (tudo o que está por baixo do primeiro
     * que se mexe, e os pedaços seguidos entre os outros); em cada imagem só se pinta o que se mexe, e juntam-se.
     */
    struct Hold {
        struct Part { std::vector<size_t> pick; std::vector<Unit> units; std::vector<std::pair<Unit, GLuint>> runs; };  // runs: peças [from, to), com textura se quietas
        int64_t drawing = -1;
        std::vector<size_t> strokes;
        Xform view;
        uint32_t rewrite = 0;
        size_t count = 0;
        std::vector<Part> parts;  // tinta e, se há balde, preenchimentos
    };
    void dropHold() {
        for (Hold::Part& p : hold_.parts)
            for (auto& r : p.runs) if (r.second) glDeleteTextures(1, &r.second);
        hold_ = Hold{};
    }
    void paintLifted(Cel& c, int64_t id, const Xform& X, const app::Lifted& lift) {
        const Looks V = looking(X);
        if (hold_.drawing != id || hold_.strokes != lift.strokes || hold_.view != X || hold_.rewrite != c.rewrite || hold_.count != c.items.size()) {
            dropHold();
            hold_.drawing = id; hold_.strokes = lift.strokes; hold_.view = X; hold_.rewrite = c.rewrite; hold_.count = c.items.size();
            size_t room = 6;  // texturas do tamanho do ecrã, no máximo
            for (const Group g : c.anyFill ? std::vector<Group>{Ink, Fills} : std::vector<Group>{All}) {
                hold_.parts.emplace_back();
                Hold::Part& p = hold_.parts.back();
                p.pick = pickOf(c, 0, c.items.size(), g);
                p.units = unitsOf(c, p.pick);
                auto moving = [&](size_t u) { return std::binary_search(lift.strokes.begin(), lift.strokes.end(), c.items[p.pick[p.units[u].from]].stroke); };
                auto plain = [&](size_t u) { const dpaint::Item& it = c.items[p.pick[p.units[u].from]]; return it.set || dpaint::opOf(it) == canvas::Layer::OVER; };
                for (size_t from = 0, to; from < p.units.size(); from = to) {
                    // um pedaço quieto junta-se numa textura; por cima do que se mexe, só se for tinta normal (uma borracha tem de atuar no que está por baixo)
                    const bool stays = !moving(from) && (from == 0 || plain(from));
                    for (to = from + 1; to < p.units.size() && stays == (!moving(to) && (from == 0 || plain(to))); ++to) {}
                    GLuint tex = 0;
                    if (stays && room > 0 && (from == 0 || to - from > 1 || dabbed(c.items[p.pick[p.units[from].from]]))) {
                        --room;
                        std::vector<Step> steps;
                        size_t used = 0;
                        stepsOf(c, V, p.pick, p.units, from, to, &used, &steps);
                        tex = makeTexture(w_, h_);
                        run(c, tex, false, V, steps);
                    }
                    p.runs.push_back({{from, to}, tex});
                }
            }
        }
        for (size_t k = 0; k < hold_.parts.size(); ++k) {
            const Hold::Part& p = hold_.parts[k];
            const bool last = k + 1 == hold_.parts.size();
            std::vector<Step> steps;
            size_t used = 0;
            for (const auto& r : p.runs) {
                if (r.second) steps.push_back({0, r.second});
                else stepsOf(c, V, p.pick, p.units, r.first.from, r.first.to, &used, &steps);
            }
            if (!last && !group_) group_ = makeTexture(w_, h_);
            if (!last) held_ = {};
            if (last && hold_.parts.size() > 1) steps.push_back({0, group_});
            run(c, last ? c.tex : group_, false, V, steps);
        }
        ++liftPaints;
    }

    /** Acumula nas páginas os toques dos passos a partir de [at]; devolve até onde couberam. */
    size_t pages(const Cel& c, const Looks& V, const std::vector<Step>& steps, size_t at, std::vector<gl::Slot>& slots) {
        slots_.clear();
        std::vector<size_t> on[gl::Slots::kPages];
        size_t end = at;
        for (; end < steps.size(); ++end) {
            if (steps[end].tex) continue;
            const dpaint::Item& it = c.items[steps[end].item];
            const gl::DabStroke& d = c.mesh[steps[end].item].dabs;
            const gl::Box box = meet(gl::screenBox(d, it.seen(&V.view(steps[end])), w_, h_), V.box(steps[end]));
            if (box.empty()) continue;  // não é de toques, ou está fora do ecrã
            if (!slots_.place(box, &slots[end], tone::perPiece(stroke::dyeKind(it.el.spec)))) break;
            on[slots[end].page].push_back(end);
        }
        for (int p = 0; p < gl::Slots::kPages; ++p) {
            if (on[p].empty() || !dabs_.beginPage(p)) continue;
            for (size_t k : on[p]) {
                const dpaint::Item& it = c.items[steps[k].item];
                if (V.cut) within(slots[k].box);
                dabs_.cover(c.dabBuf, c.mesh[steps[k].item].dabs, slots[k], it.seen(&V.view(steps[k])), it.el.spec.width);
            }
            glDisable(GL_SCISSOR_TEST);
        }
        return end;
    }

    static void within(const gl::Box& b) {
        glEnable(GL_SCISSOR_TEST);
        gl::cut(b.x0, b.y0, std::max(0, b.x1 - b.x0), std::max(0, b.y1 - b.y0));
    }

    void items(Cel& c, const Looks& V, const std::vector<Step>& steps, size_t from, size_t to, const std::vector<gl::Slot>& slots) {
        // carimbos, borracha de cerdas e imagens calculam-se na CPU (em paralelo) e enviam-se como textura, pela ordem
        constexpr size_t kBatch = 32;
        const dpaint::Item* cutOf = nullptr;  // de quem é o recorte que está no stencil
        size_t cutAt = 0;                     // e em que bocado
        const auto same = [](const dpaint::Item* was, const dpaint::Item& it) {
            return was ? was->cuts == it.cuts && (it.cuts.empty() || was->place == it.place) : it.cuts.empty();
        };
        for (size_t at = from; at < to; at += kBatch) {
            const size_t n = std::min(kBatch, to - at);
            std::vector<Pixels> ready(n);
            pool::parallelFor(n, [&](size_t k) {
                if (steps[at + k].tex) return;
                const dpaint::Item& it = c.items[steps[at + k].item];
                if (!meshed(it) && !dabbed(it) && !gridFill(it) && !pictured(it)) ready[k] = rasterize(it, V.view(steps[at + k]));
            });
            for (size_t k = 0; k < n; ++k) {
                glDisable(GL_SCISSOR_TEST);
                if (steps[at + k].tex) {
                    glDisable(GL_STENCIL_TEST);
                    gl::blendFor(canvas::Layer::OVER);
                    const float none[4] = {0, 0, 0, 0};
                    quad(steps[at + k].tex, 0, 0, 0, 0.f, 1.f, none);
                    continue;
                }
                const size_t i = steps[at + k].item;
                const dpaint::Item& it = c.items[i];
                const Xform X = it.seen(&V.view(steps[at + k]));
                const gl::Box box = V.box(steps[at + k]);
                // o recorte fica no stencil; os traços seguidos com o mesmo (os que o laço cortou de uma vez) fazem-no uma só vez
                if (!same(cutOf, it) || (steps[at + k].look != cutAt && !it.cuts.empty())) {
                    if (it.cuts.empty()) cutter_.clear(); else cutter_.hide(it.cuts, X, w_, h_);
                    strokes_.newTarget();
                    cutOf = &it;
                    cutAt = steps[at + k].look;
                }
                if (V.cut) within(box);
                if (!it.cuts.empty() && !meshed(it)) cutter_.guard();
                if (meshed(it)) {
                    const stroke::Spec& S = it.el.spec;
                    gl::Paper paper;
                    paper.grain = gl::grainOf(S);
                    if (paper.grain > 0.f) {
                        paper.tex = dabs_.papers.raw(S.grainKind);
                        paper.samples = gl::grainSamples(X.scale);
                        paper.fine[0] = gl::grainDetail(X.scale, 1.5f, 5.f);
                        paper.fine[1] = gl::grainDetail(X.scale, 6.f, 20.f);
                    }
                    const Shape& m = c.mesh[i];
                    for (int j = 0; j < m.parts; ++j)
                        strokes_.draw(m.toned ? c.shadedBuf : c.buf, m.part[j], X, w_, h_, S.rgb, S.alpha * m.strength[j], dpaint::inkOp(S), paper, j > 0, m.toned);
                    ++(paper.tex || m.parts > 1 ? stats.textured : stats.flat);
                } else if (dabbed(it)) {
                    dabs_.ink(slots[at + k], it.el.spec, X, dpaint::inkOp(it.el.spec), shortcuts ? &c.cellBuf : nullptr, &c.mesh[i].dabs);
                    ++stats.textured;
                } else if (gridFill(it)) {
                    fillItem(c, i, X, box);
                    ++stats.fills;
                } else if (pictured(it)) {
                    imageItem(c, i, X);
                    ++stats.images;
                } else {
                    send(ready[k], box);
                    ++stats.cpu;
                }
                glDisable(GL_STENCIL_TEST);
            }
        }
        glDisable(GL_SCISSOR_TEST);
    }

    /** Um balde cuja grelha cabe numa textura desta GPU (senão vai pela CPU). */
    bool gridFill(const dpaint::Item& it) const {
        return !it.isImage && render::isFill(it.el) && it.el.fill.w <= maxTexture_ && it.el.fill.h <= maxTexture_;
    }

    /** Uma imagem que cabe numa textura desta GPU. */
    bool pictured(const dpaint::Item& it) const { return it.isImage && (it.waiting || (it.img.w <= maxTexture_ && it.img.h <= maxTexture_)); }

    void imageItem(Cel& c, size_t i, const Xform& X) {
        if (c.items[i].waiting) return;
        images_.draw(picture(c, i), c.items[i].m, X, w_, h_, empty_);
    }
    /** A imagem do item [i] na placa; envia-a se ainda lá não está. */
    const gl::Picture& picture(Cel& c, size_t i) {
        dpaint::Item& it = c.items[i];
        if (c.grids.size() < c.items.size()) c.grids.resize(c.items.size());
        std::shared_ptr<const gl::Picture>& p = c.grids[i].picture;
        if (!p) {
            p = images_.find(it.blob);
            if (!p) p = images_.add(it.blob, it.img);
            c.gridBytes += p->bytes();
            std::vector<uint8_t>().swap(it.img.rgba);  // os píxeis já estão na GPU
        }
        return *p;
    }

    void fillItem(Cel& c, size_t i, const Xform& X, const gl::Box& box) {
        const render::Element& e = c.items[i].el;
        const render::FillView v = render::fillViewBox(e, X, w_, h_);
        if (v.empty() || e.alpha <= 0.f) return;
        if (c.grids.size() < c.items.size()) c.grids.resize(c.items.size());
        Grid& G = c.grids[i];
        glActiveTexture(GL_TEXTURE0);
        if (!G.tex) {  // uma vez por balde: o zoom já não volta a tocar na grelha
            const std::vector<uint8_t> grid = render::fillGrid(e.fill, 255);
            const blocks::Fill parts = blocks::split(grid, e.fill.w, e.fill.h, e.fill.unit);
            G.group = parts.group;
            G.full.upload(parts.full);
            G.edge.upload(parts.edge);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            auto send = [](const std::vector<uint8_t>& px, int w, int h) {
                GLuint t = 0;
                glGenTextures(1, &t);
                glBindTexture(GL_TEXTURE_2D, t);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, w, h, 0, GL_RED, GL_UNSIGNED_BYTE, px.data());
                return t;
            };
            G.tex = send(grid, e.fill.w, e.fill.h);
            if (!parts.map.empty()) G.map = send(parts.map, parts.mapW, parts.mapH);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
            c.gridBytes += grid.size();
        }
        const float a = e.alpha / 255.f, side = blocks::kGroups * G.group * e.fill.unit, fx = e.fill.x * e.fill.unit, fy = e.fill.y * e.fill.unit;
        const float color[4] = {e.rgb[0] * a, e.rgb[1] * a, e.rgb[2] * a, e.alpha};
        const canvas::Layer::Op op = render::fillOp(e);
        const bool split = shortcuts && blocks::fits(G.group, e.fill.unit * X.scale);
        float m[4];
        gl::blendFor(op);
        if (split && G.full.count) {  // o meio: cor lisa; opaco, nem se mistura com o que está por baixo
            X.linear(m);
            if (op == canvas::Layer::OVER && e.alpha >= 1.f) glDisable(GL_BLEND);
            glUseProgram(flat_);
            glUniform4f(flatColor_, color[0], color[1], color[2], color[3]);
            flatAt_.some(G.full, 0, G.full.count, side, fx, fy, m, X, w_, h_);
            glEnable(GL_BLEND);
        }
        if (split) {
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, G.map);
            glActiveTexture(GL_TEXTURE0);
        }
        glBindTexture(GL_TEXTURE_2D, G.tex);
        glUseProgram(fill_);
        fillBend_.set(X);
        glUniform1i(fMapped_, split ? 1 : 0);
        glUniform1f(fGroup_, static_cast<float>(G.group));
        X.inverseLinear(m);
        const float u = 1.f / e.fill.unit;
        glUniform4f(fInv_, m[0] * u, m[1] * u, m[2] * u, m[3] * u);
        glUniform2f(fO_, X.ox, X.oy);
        glUniform3f(fCell_, static_cast<float>(e.fill.x), static_cast<float>(e.fill.y), v.sharp);
        glUniform4f(fColor_, color[0], color[1], color[2], color[3]);
        glUniform1i(fN_, v.n);
        if (split) {
            X.linear(m);
            fillAt_.some(G.edge, 0, G.edge.count, side, fx, fy, m, X, w_, h_);
            return;
        }
        within(meet({v.x0, v.y0, v.x1, v.y1}, box));
        fillAt_.whole(empty_);
        glDisable(GL_SCISSOR_TEST);
    }

    static void dropGrids(Cel& c) {
        for (Grid& g : c.grids) g.release();
        c.grids.clear();
        c.gridBytes = 0;
    }

    struct Pixels {
        std::vector<uint8_t> data;
        int x0 = 0, y0 = 0, w = 0, h = 0;
        bool image = false;  // RGBA premultiplicado (imagem) ou cobertura (1 byte) com cor uniforme
        float color[4] = {0, 0, 0, 0};
        canvas::Layer::Op op = canvas::Layer::OVER;
    };

    Pixels rasterize(const dpaint::Item& it, const Xform& X) const {
        Pixels out;
        dpaint::Prepared p = dpaint::prepareItem(it, w_, h_, &X);
        auto mask = [&](raster::Mask m, const uint8_t rgb[3], float alpha, canvas::Layer::Op op) {
            if (m.empty()) return;
            out.x0 = m.x0; out.y0 = m.y0; out.w = m.w; out.h = m.h;
            out.data = std::move(m.cov);
            for (int k = 0; k < 3; ++k) out.color[k] = rgb[k] / 255.f * alpha;
            out.color[3] = alpha;
            out.op = op;
        };
        if (p.kind == dpaint::Prepared::MASK) {
            if (it.el.kind == render::Element::INK) mask(std::move(p.mask), it.el.spec.rgb, it.el.spec.alpha, dpaint::inkOp(it.el.spec));
            else mask(std::move(p.mask), it.el.rgb, it.el.alpha, render::fillOp(it.el));
        } else if (p.kind == dpaint::Prepared::FILL_VIEW) {
            mask(render::fillViewCover(it.el, p.fill, p.view, p.y0, p.y1), it.el.rgb, it.el.alpha, render::fillOp(it.el));
        } else if (p.kind == dpaint::Prepared::IMAGE || p.kind == dpaint::Prepared::PIXELS) {
            const bool ready = p.kind == dpaint::Prepared::PIXELS;
            out.image = true;
            out.x0 = ready ? p.mask.x0 : p.img.x0; out.y0 = p.y0; out.w = ready ? p.mask.w : p.img.x1 - p.img.x0; out.h = p.y1 - p.y0;
            out.data = ready ? std::move(p.rgba) : image::rows(p.img, p.y0, p.y1);
            for (size_t i = 0; i + 3 < out.data.size(); i += 4) {
                const int a = out.data[i + 3];
                for (int k = 0; k < 3; ++k) out.data[i + k] = static_cast<uint8_t>((out.data[i + k] * a + 127) / 255);
            }
        }
        return out;
    }

    void send(const Pixels& p, const gl::Box& box) {
        if (p.w <= 0 || p.h <= 0 || p.data.empty()) return;
        GLuint t = 0;
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, p.image ? GL_RGBA8 : GL_R8, p.w, p.h, 0, p.image ? GL_RGBA : GL_RED, GL_UNSIGNED_BYTE, p.data.data());
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        within(meet({p.x0, p.y0, p.x0 + p.w, p.y0 + p.h}, box));
        gl::blendFor(p.op);
        const float none[4] = {0, 0, 0, 0};
        quad(t, p.image ? 0 : 1, p.x0, p.y0, 0.f, 1.f, p.image ? none : p.color);
        glDisable(GL_SCISSOR_TEST);
        glDeleteTextures(1, &t);
    }

    void quad(GLuint tex, int mode, int ox, int oy, float flipH, float opacity, const float color[4], const gl::BlockBuffer* at = nullptr) {
        glUseProgram(quad_);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, tex);
        glUniform1i(uMode_, mode);
        glUniform2i(uOrigin_, ox, oy);
        glUniform1f(uFlip_, flipH);
        glUniform1f(uOpacity_, opacity);
        glUniform4f(uColor_, color[0], color[1], color[2], color[3]);
        if (!at) { quadAt_.whole(empty_); return; }
        // só nos quadradinhos [at] do ecrã (a primeira linha é a de cima)
        const float m[4] = {1.f, 0.f, 0.f, flipH > 0.f ? -1.f : 1.f};
        quadAt_.some(*at, 0, at->count, static_cast<float>(blocks::kTile), 0.f, 0.f, m, Xform::shift(0.f, flipH), w_, h_);
    }

    static GLuint makeTexture(int w, int h, GLenum kind = GL_RGBA8) {
        GLuint t = 0;
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        glTexStorage2D(GL_TEXTURE_2D, 1, kind, w, h);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        return t;
    }

    /** Prepara o alvo com várias amostras para pintar na textura [tex]; começa vazio, com o que já lá está ([load]) ou com [from]. */
    void beginTarget(GLuint tex, bool load, GLuint from) {
        glBindFramebuffer(GL_FRAMEBUFFER, msFbo_);
        if (ext_.texture2D) ext_.texture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0, samples_);
        gl::port(0, 0, w_, h_);
        glDisable(GL_SCISSOR_TEST);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glStencilMask(0xFF);
        glClearColor(0.f, 0.f, 0.f, 0.f);
        glClearStencil(0);
        glClear(GL_STENCIL_BUFFER_BIT | (load && ext_.texture2D ? 0u : static_cast<GLbitfield>(GL_COLOR_BUFFER_BIT)));
        strokes_.newTarget();
        const GLuint copy = from ? from : (load && !ext_.texture2D ? tex : 0u);
        if (copy) {
            glDisable(GL_BLEND);
            const float none[4] = {0, 0, 0, 0};
            quad(copy, 0, 0, 0, 0.f, 1.f, none);
        }
    }
    void endTarget(GLuint tex) {
        const GLenum drop[2] = {GL_STENCIL_ATTACHMENT, GL_COLOR_ATTACHMENT0};
        if (ext_.texture2D) {
            glInvalidateFramebuffer(GL_FRAMEBUFFER, 1, drop);
            return;
        }
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, plainFbo_);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, msFbo_);
        glBlitFramebuffer(0, 0, w_, h_, 0, 0, w_, h_, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        glInvalidateFramebuffer(GL_READ_FRAMEBUFFER, 2, drop);
    }

    void releaseTargets() {
        dabs_.releasePages();
        dropHold();
        for (GLuint& t : sets_) glDeleteTextures(1, &t);
        sets_.clear();
        for (GLuint& t : parts_) glDeleteTextures(1, &t);
        parts_.clear();
        grades_.rest();
        effects_.rest();
        dropBehind();
        for (GLuint& t : spare_) glDeleteTextures(1, &t);
        spare_.clear();
        tip_.stroke = 0;
        if (stencil_) glDeleteRenderbuffers(1, &stencil_);
        if (color_) glDeleteRenderbuffers(1, &color_);
        if (live_) glDeleteTextures(1, &live_);
        if (group_) glDeleteTextures(1, &group_);
        held_ = {};
        if (page_) glDeleteTextures(1, &page_);
        stencil_ = color_ = live_ = group_ = page_ = 0;
        w_ = h_ = 0;
        liveSerial_ = ~uint64_t{0};
    }

    void resize(int w, int h) {
        if (w == w_ && h == h_) return;
        releaseCels();
        releaseTargets();
        w_ = w; h_ = h;
        dabs_.resize(w, h);
        glBindFramebuffer(GL_FRAMEBUFFER, msFbo_);
        glGenRenderbuffers(1, &stencil_);
        glBindRenderbuffer(GL_RENDERBUFFER, stencil_);
        if (ext_.texture2D) {
            ext_.renderbufferStorage(GL_RENDERBUFFER, samples_, GL_STENCIL_INDEX8, w, h);
        } else {
            glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples_, GL_STENCIL_INDEX8, w, h);
            glGenRenderbuffers(1, &color_);
            glBindRenderbuffer(GL_RENDERBUFFER, color_);
            glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples_, GL_RGBA8, w, h);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, color_);
        }
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_RENDERBUFFER, stencil_);
    }

    void drop(Cel& c) {
        dropGrids(c);
        if (c.tex) glDeleteTextures(1, &c.tex);
        c.buf.release();
        c.shadedBuf.release();
        c.dabBuf.release();
        c.cellBuf.release();
        c.tex = 0;
    }
    void releaseCels() {
        dropHold();
        for (auto& kv : cels_) drop(*kv.second);
        cels_.clear();
        for (Light& l : lights_) glDeleteTextures(1, &l.tex);
        lights_.clear();
        liveCel_.buf.release();
        liveCel_.shadedBuf.release();
        liveCel_.dabBuf.release();
        liveCel_.cellBuf.release();
    }
    /** Acima do orçamento saem os desenhos usados há mais tempo (nunca os do ecrã atual). */
    void trim() {
        bytes_ = 0;
        const size_t each = static_cast<size_t>(w_) * h_ * 4;
        size_t bytes = 0, ink = 0;
        for (const auto& kv : cels_) { bytes += (kv.second->tex ? each : 0) + kv.second->gridBytes; ink += kv.second->inkBytes(); }
        bytes_ = bytes;
        inkBytes_ = ink;
        while (bytes > kBudget || ink > kInkBudget) {
            auto victim = cels_.end();
            for (auto it = cels_.begin(); it != cels_.end(); ++it)
                if (it->second->used != tick_ && (victim == cels_.end() || it->second->used < victim->second->used)) victim = it;
            if (victim == cels_.end()) return;
            bytes -= (victim->second->tex ? each : 0) + victim->second->gridBytes;
            ink -= victim->second->inkBytes();
            drop(*victim->second);
            cels_.erase(victim);
        }
    }

    /** Pinta um traço conhecido e lê os píxeis: se o stencil, o MSAA ou a resolução falharem nesta GPU, não se usa. */
    bool selfTest() {
        resize(64, 64);
        gl::Mesh m;
        // dois quadrados sobrepostos, com bordas a meio píxel
        m.verts = {8.5f, 8.5f, 40.5f, 8.5f, 40.5f, 40.5f, 8.5f, 40.5f, 24.5f, 24.5f, 56.5f, 24.5f, 56.5f, 56.5f, 24.5f, 56.5f};
        m.idx = {0, 1, 2, 0, 2, 3, 4, 5, 6, 4, 6, 7};
        gl::Stroke s;
        s.count = static_cast<int>(m.idx.size());
        s.x0 = s.y0 = 8.5f;
        s.x1 = s.y1 = 56.5f;
        gl::Buffers b;
        b.add(m);
        const GLuint tex = makeTexture(64, 64);
        const uint8_t black[3] = {0, 0, 0};
        Xform X;
        beginTarget(tex, false, 0);
        strokes_.draw(b, s, X, 64, 64, black, 1.f, canvas::Layer::OVER);
        endTarget(tex);
        std::vector<uint8_t> px(64 * 64 * 4, 7);
        glBindFramebuffer(GL_FRAMEBUFFER, plainFbo_);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        glReadPixels(0, 0, 64, 64, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        b.release();
        glDeleteTextures(1, &tex);
        auto a = [&](int x, int y) { return static_cast<int>(px[static_cast<size_t>(y * 64 + x) * 4 + 3]); };
        bool ok = a(32, 32) == 255 && a(16, 16) == 255 && a(48, 48) == 255 && a(2, 2) == 0 && a(48, 16) == 0 &&
                        a(8, 16) > 60 && a(8, 16) < 196;
        ok = ok && dabTest();
        releaseTargets();
        return ok && !failed();
    }

    /** Dois toques de meia força no mesmo sítio: a página tem de os acumular (0,5 + 0,5 * 0,5) e só no canal deles. */
    bool dabTest() {
        stroke::DabRecipe r;
        r.dabs = {32.f, 32.f, 32.f, 0.f, 1.f, 32.f, 32.f, 32.f, 0.f, 1.f};
        r.flow = 0.5f;
        std::vector<float> all;
        const gl::DabStroke s = gl::append(all, r);
        gl::DabBuffer b;
        b.upload(all);
        gl::Slot at;
        at.page = 0; at.channel = 1; at.box = {0, 0, 64, 64};
        uint8_t px[4] = {0, 0, 0, 0};
        const bool ok = dabs_.beginPage(0);
        if (ok) {
            dabs_.cover(b, s, at, Xform{});
            const GLuint tex = makeTexture(64, 64);
            stroke::Spec S;
            S.kind = stroke::DABS_SOFT;
            beginTarget(tex, false, 0);
            dabs_.ink(at, S, Xform{}, canvas::Layer::OVER);
            endTarget(tex);
            glBindFramebuffer(GL_FRAMEBUFFER, plainFbo_);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
            glReadPixels(32, 32, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
            glDeleteTextures(1, &tex);
        }
        b.release();
        return ok && std::abs(px[3] - 191) <= 3;
    }

    Msaa ext_;
    int samples_ = 0, w_ = 0, h_ = 0, uiW_ = 0, uiH_ = 0;
    std::map<int64_t, Words> words_;
    Held held_;  // o que está em [group_]
    GLuint fill_ = 0, flat_ = 0, quad_ = 0, empty_ = 0, msFbo_ = 0, plainFbo_ = 0, stencil_ = 0, color_ = 0, ui_ = 0, live_ = 0, group_ = 0, page_ = 0;
    gl::BlockProgram quadAt_, fillAt_, flatAt_;
    gl::BlockBuffer uiAt_;  // onde a interface tem alguma coisa
    GLint flatColor_ = -1;
    GLint fInv_ = -1, fO_ = -1, fCell_ = -1, fColor_ = -1, fN_ = -1, fMapped_ = -1, fGroup_ = -1, maxTexture_ = 0;
    gl::BendAt fillBend_;
    GLint uMode_ = -1, uOrigin_ = -1, uFlip_ = -1, uOpacity_ = -1, uColor_ = -1, uView_ = -1, uSheet_ = -1, uRot_ = -1;
    gl::Strokes strokes_;
    gl::Dabs dabs_;
    gl::Slots slots_;
    gl::Marks marks_;
    gl::Cutter cutter_;
    gl::Images images_;
    Hold hold_;
    std::vector<GLuint> sets_;  // texturas emprestadas aos conjuntos
    gl::Clips clips_;
    Under under_;
    film::Scene low_;     // o que há por trás da folha nesta imagem
    gl::Grades grades_;
    gl::Effects effects_;
    gl::Worlds worlds_;
    gl::Wires wires_;
    GLuint bench_ = 0;       // a cena 3D que se está a modelar, já pintada
    int benchW_ = 0, benchH_ = 0;
    uint64_t benchOf_ = 0;
    uint64_t made_ = 0;    // quantos cenários 3D estavam abertos quando se pintou, e se faltava algum
    bool unmade_ = false;
    gl::Styles styles_;
    gl::Flexer flexer_;
    std::list<Light> lights_;
    int64_t spoiled_ = -1;  // a imagem que cá está diferente da que está guardada
    std::vector<GLuint> spare_;  // texturas para juntar camadas com aspeto
    size_t spared_ = 0;          // quantas esta imagem já usou
    uint64_t news_ = 0;   // quantas imagens de vídeo tinham chegado quando se pintou
    bool late_ = false;   // e se alguma ainda não era a certa
    std::vector<Behind> behind_;
    std::vector<GLuint> parts_;  // os pedaços do filme que se juntam à parte
    std::map<int64_t, std::unique_ptr<Cel>> cels_;
    Cel liveCel_;
    /** O que ficou da última imagem do traço em curso ([liveDabs], [liveShapes]). */
    struct Tip {
        uint64_t stroke = 0;
        Xform view;
        int64_t seed = 0;
        int kind = 0, variant = 0, kept = 0;
        gl::Box box;
        std::vector<float> dabs;
        std::vector<shapes::Cast> casts;
    };
    Tip tip_;
    pstore::Project* project_ = nullptr;
    size_t bytes_ = 0, inkBytes_ = 0;                       // o que os desenhos guardados ocupavam na última imagem
    uint64_t arrivals_ = 0, ahead_ = ~uint64_t{0};  // [photo::Opener::arrivals] da última vez
    bool waiting_ = false, more_ = false, missing_ = false;
    Look at_;
    GLuint film_ = 0, filmFbo_ = 0;  // a imagem que se exporta
    int filmW_ = 0, filmH_ = 0;
    uint64_t projectSerial_ = 0, tick_ = 0, generation_ = 0, liveSerial_ = ~uint64_t{0}, liveBase_ = 0;
};

}  // namespace studio::gpu
