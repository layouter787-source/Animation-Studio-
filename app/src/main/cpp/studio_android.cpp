// Ligação ao Android, toda em C++: NativeActivity + native_app_glue. Não há Java nem Kotlin na aplicação.
// Recebe os toques, entrega-os à interface (studio_ui) ou à sessão (studio_app) e mostra a imagem na janela: desenhada pela GPU
// (studio_gpu) ou, em telemóveis cuja GPU não serve, pela CPU.
#include <map>
#include <android/configuration.h>
#include <android/input.h>
#include <android/keycodes.h>
#include <android/log.h>
#include <android/window.h>
#include <android/looper.h>
#include <android/native_window.h>
#include <android_native_app_glue.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <memory>
#include <string>
#include <sys/stat.h>
#include <thread>
#include <vector>

#include "studio_app.hpp"
#include "studio_desk.hpp"
#include "studio_glpassage.hpp"
#include "studio_gallery.hpp"
#include "studio_speaker.hpp"
#include "studio_phonemic.hpp"
#include "studio_keyboard.hpp"
#include "studio_immersive.hpp"
#include "studio_egl.hpp"
#include "studio_gpu.hpp"
#include "studio_meter.hpp"
#include "studio_cloudlink.hpp"
#include "studio_courier.hpp"
#include "studio_door.hpp"
#include "studio_googlesheet.hpp"
#include "studio_outbox.hpp"
#include "studio_shopfront.hpp"
#include "studio_ui.hpp"
#include "studio_montra.hpp"
#include <android/asset_manager.h>

#ifndef STUDIO_CLOUD
#define STUDIO_CLOUD 0  // a nuvem ainda não está ligada no servidor verdadeiro (-Pnuvem=sim)
#endif
#ifndef STUDIO_BUILD
#define STUDIO_BUILD "local"
#endif

namespace {

using namespace studio;

double preciseMs() {
    timespec t{};
    clock_gettime(CLOCK_MONOTONIC, &t);
    return static_cast<double>(t.tv_sec) * 1000.0 + static_cast<double>(t.tv_nsec) / 1e6;
}

int64_t nowMs() {
    timespec t{};
    clock_gettime(CLOCK_MONOTONIC, &t);  // o mesmo relógio dos eventos de toque
    return static_cast<int64_t>(t.tv_sec) * 1000 + t.tv_nsec / 1000000;
}

struct State {
    app::Session session;
    ui::Ui ui;
    std::unique_ptr<desk::Desk> desk;  // os projetos: a lista, abrir, guardar
    shopfront::Window front;      // colar o código do email, e a loja
    std::string comeBack;         // onde fica a volta do Google (studio_door.hpp)
    bool lookBack = true;         // ver se ela chegou
    gallery::Gallery gallery;     // as imagens do telemóvel
    outbox::Outbox outbox;        // guardar o que se exporta
    std::unique_ptr<gpu::Renderer> film;  // pinta o que se exporta, à parte do ecrã
    bool awake = false;           // o ecrã não se apaga (a importar ou a exportar)
    bool turns = false;  // o ecrã pode virar (só no editor de vídeo)
    keyboard::Keyboard keyboard;  // o do telemóvel
    immersive::Bars bars;         // a barra de baixo do Android, escondida
    immersive::Bars::Safe safe;   // o que a câmara tapa: a app fica ao lado, e [width] x [height] é o que lhe sobra
    float keysHeight = 0;
    bool redraw = true;
    int fingers = 0;
    int shownFrame = -1;
    bool shownPlaying = false;
    int width = 0, height = 0;
    // desenho na GPU (nulo = CPU)
    gpu::Egl egl;
    std::unique_ptr<gpu::Renderer> gpu;
    std::vector<uint8_t> overlay;  // a interface, para a GPU juntar por cima
    // a passagem de um ecrã para outro
    gl::Passages passages;
    gl::Passages::Look passing;
    passage::Passage passage;
    passage::Place left;     // de onde se saiu
    std::string leftId;      // e que projeto era
    bool parted = false;     // há uma fotografia à espera de se saber para onde se vai
    uint64_t uiRevision = 0;
    bool uiStale = true;
    int gpuFrames = 0;
    meter::Zoom meter;  // números do último zoom (provisório)
    int meterFrames = 0;
};

// De que lado o utilizador deixou a barra e o painel.
/** As gravações da montra do Pro vêm no APK (assets/montra): copiam-se uma vez para a pasta da app, onde o descodificador as lê.
 *  Só se copia o que falta ou mudou de tamanho; cada uma vai para um nome à parte e só depois fica com o dela. */
void unpackShowcase(ANativeActivity* act) {
    const std::string dir = std::string(act->internalDataPath) + "/../no_backup/montra";
    ::mkdir((std::string(act->internalDataPath) + "/../no_backup").c_str(), 0700);
    ::mkdir(dir.c_str(), 0700);
    bool all = true;
    for (const char* name : montra::kNames) {
        const std::string inside = std::string("montra/") + name + ".mp4", to = dir + "/" + name + ".mp4";
        AAsset* f = AAssetManager_open(act->assetManager, inside.c_str(), AASSET_MODE_STREAMING);
        if (!f) { all = false; continue; }
        struct stat st{};
        const off64_t n = AAsset_getLength64(f);
        if (::stat(to.c_str(), &st) == 0 && st.st_size == n) { AAsset_close(f); continue; }
        const std::string part = to + ".parte";
        bool ok = false;
        if (FILE* o = std::fopen(part.c_str(), "wb")) {
            char buf[65536];
            int got;
            ok = true;
            while ((got = AAsset_read(f, buf, sizeof buf)) > 0) ok = ok && std::fwrite(buf, 1, static_cast<size_t>(got), o) == static_cast<size_t>(got);
            ok = std::fclose(o) == 0 && ok && got == 0;
        }
        AAsset_close(f);
        if (!ok || std::rename(part.c_str(), to.c_str()) != 0) { std::remove(part.c_str()); all = false; }
    }
    if (all) montra::folder() = dir;
}
std::string prefsPath(android_app* a) { return std::string(a->activity->internalDataPath) + "/interface.txt"; }

std::string brushesPath(android_app* a) { return std::string(a->activity->internalDataPath) + "/pinceis.txt"; }

std::string colorsPath(android_app* a) { return std::string(a->activity->internalDataPath) + "/cores.txt"; }

/** A língua do telemóvel, tal como está agora. */
void listen(android_app* a) {
    char code[2] = {0, 0};
    AConfiguration_getLanguage(a->config, code);
    lang::state().device = lang::spoken(std::string_view(code, 2));
}
void loadPrefs(android_app* a, State& s) {
    listen(a);
    colors::load(colorsPath(a), &s.ui.inks, &s.session.color);
    brushlist::load(brushesPath(a), &s.ui.penLists, &s.ui.rubberLists);
    std::FILE* f = std::fopen(prefsPath(a).c_str(), "r");
    if (!f) return;
    int bottom = 0, right = 0, onion = 1, before = 1, after = 1, frameWidth = 0;
    const int n = std::fscanf(f, "%d %d %d %d %d %d", &bottom, &right, &onion, &before, &after, &frameWidth);
    if (n >= 2) {
        s.ui.timelineBottom = bottom != 0;
        s.ui.toolsRight = right != 0;
    }
    if (n >= 5) {
        s.session.onion = onion != 0;
        s.session.onionBefore = std::max(0, std::min(3, before));
        s.session.onionAfter = std::max(0, std::min(3, after));
    }
    char pen[64] = "", rubber[64] = "";
    float w = 0, o = 0, ew = 0, eo = 0;
    if (n == 6 && std::fscanf(f, "%63s %f %f %63s %f %f", pen, &w, &o, rubber, &ew, &eo) == 6) s.ui.restoreBrushes(s.session, pen, w, o, rubber, ew, eo);
    organize::Look look = s.ui.look();
    int order[organize::kSlots];
    bool whole = std::fscanf(f, "%d", &look.opacity) == 1;
    for (int& v : order) whole = whole && std::fscanf(f, "%d", &v) == 1;
    if (whole && look.arrange(order)) s.ui.setLook(look);
    int day = 0;
    tones::Tone tone;
    whole = whole && std::fscanf(f, "%d %d %d %d", &tone.which, &tone.hue, &day, &tone.act) == 4;
    tone.day = day != 0;
    if (whole && tone.sound()) s.ui.setTone(tone);
    float even = 0, rope = 0;
    if (whole && std::fscanf(f, "%f %f", &even, &rope) == 2) {
        s.session.smoothing = std::max(0.f, std::min(1.f, even));
        s.session.stabilizer = std::max(0.f, std::min(1.f, rope));
        int tongue = lang::kAuto;
        if (std::fscanf(f, "%d", &tongue) == 1 && tongue >= lang::kAuto && tongue < lang::kTongues) {
            lang::state().chosen = tongue;
            int drop = 0;
            if (std::fscanf(f, "%d", &drop) == 1) s.session.dropMs = std::max(app::Session::kDropLeast, std::min(app::Session::kDropMost, drop));
            // a largura dos frames escolhida com dois dedos; a da primeira linha era a das versões antigas, estreita, e já não conta
            float wide = 0;
            if (std::fscanf(f, "%f", &wide) == 1 && wide > 0) s.ui.frameWidth = std::max(ui::Ui::kCellMin, std::min(ui::Ui::kCellMax, wide));
        }
    }
    std::fclose(f);
}

void savePrefs(android_app* a, const State& s) {
    colors::save(colorsPath(a), s.ui.inks, s.session.color);
    brushlist::save(brushesPath(a), s.ui.penLists, s.ui.rubberLists);
    std::FILE* f = std::fopen(prefsPath(a).c_str(), "w");
    if (!f) return;
    std::fprintf(f, "%d %d %d %d %d %d\n", s.ui.timelineBottom ? 1 : 0, s.ui.toolsRight ? 1 : 0,
                 s.session.onion ? 1 : 0, s.session.onionBefore, s.session.onionAfter,
                 static_cast<int>(s.ui.frameWidth + 0.5f));
    const app::Session& S = s.session;
    std::fprintf(f, "%s %.1f %.2f %s %.1f %.2f\n", S.brush.empty() ? "-" : S.brush.c_str(), static_cast<double>(S.width), static_cast<double>(S.opacity),
                 S.eraserBrush.empty() ? "-" : S.eraserBrush.c_str(), static_cast<double>(S.eraserWidth), static_cast<double>(S.eraserOpacity));
    std::fprintf(f, "%d", s.ui.panelOpacity);
    for (const int v : s.ui.places) std::fprintf(f, " %d", v);
    std::fprintf(f, "\n%d %d %d %d\n%.2f %.2f\n", s.ui.tone.which, s.ui.tone.hue, s.ui.tone.day ? 1 : 0, s.ui.tone.act, static_cast<double>(s.session.smoothing),
                 static_cast<double>(s.session.stabilizer));
    std::fprintf(f, "%d\n%d\n%.1f\n", lang::state().chosen, s.session.dropMs, static_cast<double>(s.ui.frameWidth));
    std::fclose(f);
}

// ---------- GPU ou CPU ----------
// Guarda-se como correu o arranque da GPU desta versão: se a app caiu a meio, na vez seguinte abre na CPU.
std::string gpuFlagPath(android_app* a) { return std::string(a->activity->internalDataPath) + "/gpu.txt"; }

void writeGpuFlag(android_app* a, const char* state) {
    std::FILE* f = std::fopen(gpuFlagPath(a).c_str(), "w");
    if (!f) return;
    std::fprintf(f, "%s %s\n", STUDIO_BUILD, state);
    std::fclose(f);
}

bool gpuFailedBefore(android_app* a) {
    std::FILE* f = std::fopen(gpuFlagPath(a).c_str(), "r");
    if (!f) return false;
    char build[64] = {}, state[32] = {};
    const int n = std::fscanf(f, "%63s %31s", build, state);
    std::fclose(f);
    return n == 2 && std::strcmp(build, STUDIO_BUILD) == 0 && std::strcmp(state, "ok") != 0;
}

void useCpu(android_app* a, State& s) {
    s.passage.end();
    s.parted = false;
    s.passages.release();
    if (s.desk) s.desk->home().parting = nullptr;  // sem GPU os setores deslizam na própria lista
    if (s.gpu) {
        s.gpu->release();
        s.gpu.reset();
    }
    if (s.film) { s.film->release(); s.film.reset(); }
    s.egl.stop();
    s.session.setGpu(false);
    s.overlay.clear();
    s.overlay.shrink_to_fit();
    if (a->window) ANativeWindow_setBuffersGeometry(a->window, 0, 0, WINDOW_FORMAT_RGBA_8888);
    s.redraw = true;
}

/** Liga a GPU se ela passar o teste; devolve a linha a mostrar ao abrir. */
std::string startGpu(android_app* a, State& s) {
    if (gpuFailedBefore(a)) return "CPU (a GPU falhou antes)";
    writeGpuFlag(a, "arranque");
    std::string line = "CPU (GPU sem OpenGL ES 3)";
    if (s.egl.start()) {
        const std::string name = gpu::Egl::name();
        auto r = std::make_unique<gpu::Renderer>();
        if (r->init(s.egl.msaa())) {
            line = "GPU " + std::to_string(r->samples()) + "x · " + name;
            s.gpu = std::move(r);
            s.session.setGpu(true);
            s.ui.readsScreen([&s](app::Session& S, cover::Picture* p) {
                if (!s.gpu || !s.egl.attached()) return false;
                p->w = S.viewportW(); p->h = S.viewportH();
                return s.gpu->screen(S, &p->rgba);
            });
        } else {
            line = "CPU (" + name + " não passou no teste)";
            r->release();
        }
    }
    if (!s.gpu) {
        s.egl.stop();
        writeGpuFlag(a, "ok");  // não caiu: apenas não serve
    }
    return line;
}

void gpuBroke(android_app* a, State& s) {
    __android_log_print(ANDROID_LOG_ERROR, "studio", "a GPU falhou: passa-se para a CPU");
    if (s.gpuFrames < 3) writeGpuFlag(a, "falhou");  // nem chegou a funcionar: nesta versão não se volta a tentar
    useCpu(a, s);
    s.ui.announce("A GPU falhou: a usar a CPU", nowMs(), 6000);
}

// ---------- a passagem entre ecrãs ----------
passage::Place whereNow(State& s) {
    if (s.desk->making()) return {passage::Place::Bench, 0, 0};
    if (s.desk->atHome()) return {passage::Place::Home, static_cast<int>(s.desk->home().sector()), s.desk->home().shown()};
    return {s.ui.studio().on() ? passage::Place::Film : passage::Place::Sheet, 0, 0};
}
void paintHome(State& s, int w, int h, GLuint out, bool flip) {
    s.overlay.resize(static_cast<size_t>(w) * h * 4);
    s.desk->home().draw(s.overlay.data(), w * 4);
    s.gpu->setUi(s.overlay.data(), w, h);
    s.uiStale = true;
    s.gpu->drawUi(w, h, out, flip);
}
void paintBench(State& s, int w, int h, GLuint out, bool flip) {
    ui::workshop::Workshop& shop = s.desk->workshop();
    s.overlay.assign(static_cast<size_t>(w) * h * 4, 0);
    shop.draw(s.overlay.data(), w * 4);
    s.gpu->setUi(s.overlay.data(), w, h);
    s.uiStale = true;
    s.gpu->drawBench(shop.sight(), w, h, ui::theme::kBack, out, flip);
}
void paintSheet(State& s, GLuint out, bool flip) {
    if (const ui::suite::Suite& studio = s.ui.studio(); studio.on()) s.gpu->draw(s.session, studio.scene(s.session), studio.soon(s.session), out, flip);
    else s.gpu->draw(s.session, out, flip);
}
/** Está-se a sair deste ecrã: fica uma fotografia dele. */
void depart(android_app* a, State& s) {
    if (s.parted || !s.gpu || !a->window || !s.egl.attached() || s.width < 1) return;
    const int w = s.width, h = s.height;
    const GLuint out = s.passages.page(0, w, h);
    if (!out) return;
    s.passage.end();
    s.left = whereNow(s);
    s.leftId = s.desk->current();
    if (s.left.where == passage::Place::Home) paintHome(s, w, h, out, false);
    else if (s.left.where == passage::Place::Bench) paintBench(s, w, h, out, false);
    else {
        s.overlay.assign(static_cast<size_t>(w) * h * 4, 0);
        s.ui.draw(s.overlay.data(), w * 4, s.session);
        s.gpu->setUi(s.overlay.data(), w, h);
        s.uiStale = true;
        paintSheet(s, out, false);
    }
    s.parted = true;
}
/** Já se sabe para onde se foi: começa a passagem certa, ou nenhuma se afinal se ficou no mesmo sítio. */
void arrive(State& s, int w, int h) {
    s.parted = false;
    const passage::Place now = whereNow(s);
    const passage::Kind kind = passage::between(s.left, now);
    if (kind == passage::Kind::None) return;
    home::Home& home = s.desk->home();
    const float dp = s.ui.density;
    gl::Passages::Look k;
    const auto rect = [](const ui::Box& b) { return passage::Rect{b.x, b.y, b.w, b.h}; };
    ui::Box seat = kind == passage::Kind::Grow ? home.touched() : kind == passage::Kind::Shrink ? home.seat(s.leftId) : ui::Box{};
    if (seat.w < 1) seat = {static_cast<float>(w) * 0.3f, static_cast<float>(h) * 0.3f, static_cast<float>(w) * 0.4f, static_cast<float>(h) * 0.4f};
    k.seat = rect(seat);
    k.plain = kind == passage::Kind::Grow && !home.onCard();
    k.dp = dp; k.corner = ui::theme::kPanel * dp; k.rail = home.railWide();
    k.from = rect(home.tab(s.left.sector)); k.to = rect(home.tab(now.sector));
    k.way = now.sector >= s.left.sector ? 1.f : -1.f;
    k.tint = ui::theme::kBlue;
    k.paper = ui::theme::kPaper; k.ink = ui::theme::kInk;
    s.passing = k;
    s.passage.begin(kind);
    s.redraw = true;
}
/** Onde se pinta: na janela, ou à parte enquanto dura a passagem. */
GLuint stage(State& s, int w, int h) { return s.passage.on() ? s.passages.page(1, w, h) : 0; }
void show(State& s, int w, int h) { if (s.passage.on()) s.passages.draw(s.passage, s.passing, w, h, 0, true); }

// ---------- a beira da câmara ----------
/** A cor da beira [x] da interface (ou da linha [y], se x < 0): a que mais se repete entre os píxeis cheios; [other] se quase tudo é transparente. */
uint32_t edgeColor(const std::vector<uint8_t>& px, int w, int h, int x, int y, uint32_t other) {
    if (px.size() < static_cast<size_t>(w) * h * 4) return other;
    std::map<uint32_t, int> seen;
    const int n = x >= 0 ? h : w;
    for (int i = 0; i < n; ++i) {
        const uint8_t* q = &px[(static_cast<size_t>(x >= 0 ? i : y) * w + (x >= 0 ? x : i)) * 4];
        if (q[3] == 255) ++seen[0xFF000000u | static_cast<uint32_t>(q[0]) << 16 | static_cast<uint32_t>(q[1]) << 8 | q[2]];
    }
    auto best = seen.end();
    for (auto it = seen.begin(); it != seen.end(); ++it) if (best == seen.end() || it->second > best->second) best = it;
    return best != seen.end() && best->second * 2 > n ? best->first : other;
}
/** As faixas ao lado da app (onde está a câmara) levam a cor da beira dela, para a app ir até ao fim do ecrã. Com a GPU, na janela. */
void margins(State& s, uint32_t other) {
    const immersive::Bars::Safe& m = s.safe;
    if (!m.left && !m.right && !m.top && !m.bottom) return;
    const int w = s.width, h = s.height, W = w + m.left + m.right, H = h + m.top + m.bottom;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glEnable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    const auto paint = [&](int x, int y, int bw, int bh, uint32_t c) {  // y de baixo para cima, como o GL
        if (bw <= 0 || bh <= 0) return;
        glScissor(x, y, bw, bh);
        glClearColor(static_cast<float>(c >> 16 & 255) / 255.f, static_cast<float>(c >> 8 & 255) / 255.f, static_cast<float>(c & 255) / 255.f, 1.f);
        glClear(GL_COLOR_BUFFER_BIT);
    };
    paint(0, 0, m.left, H, edgeColor(s.overlay, w, h, 0, 0, other));
    paint(W - m.right, 0, m.right, H, edgeColor(s.overlay, w, h, w - 1, 0, other));
    paint(m.left, H - m.top, w, m.top, edgeColor(s.overlay, w, h, -1, 0, other));
    paint(m.left, 0, w, m.bottom, edgeColor(s.overlay, w, h, -1, h - 1, other));
    glDisable(GL_SCISSOR_TEST);
}
/** O mesmo na CPU: [bits] é a janela inteira e a app já está pintada no seu lugar. */
void margins(State& s, uint8_t* bits, int stride, uint32_t other) {
    const immersive::Bars::Safe& m = s.safe;
    if (!m.left && !m.right && !m.top && !m.bottom) return;
    const int w = s.width, h = s.height, W = w + m.left + m.right, H = h + m.top + m.bottom;
    const auto at = [&](int x, int y) { return bits + (static_cast<size_t>(y) * stride + x) * 4; };
    const auto pick = [&](int x, int y) {  // a cor da beira, lida da própria imagem
        std::vector<uint8_t> line;
        const int n = x >= 0 ? h : w;
        for (int i = 0; i < n; ++i) { const uint8_t* q = x >= 0 ? at(m.left + x, m.top + i) : at(m.left + i, m.top + y); line.insert(line.end(), {q[0], q[1], q[2], 255}); }
        return x >= 0 ? edgeColor(line, 1, n, 0, 0, other) : edgeColor(line, n, 1, -1, 0, other);
    };
    const auto paint = [&](int x0, int y0, int bw, int bh, uint32_t c) {
        for (int y = y0; y < y0 + bh; ++y) for (int x = x0; x < x0 + bw; ++x) { uint8_t* q = at(x, y); q[0] = c >> 16 & 255; q[1] = c >> 8 & 255; q[2] = c & 255; q[3] = 255; }
    };
    paint(0, 0, m.left, H, pick(0, 0));
    paint(W - m.right, 0, m.right, H, pick(w - 1, 0));
    paint(m.left, 0, w, m.top, pick(-1, 0));
    paint(m.left, H - m.bottom, w, m.bottom, pick(-1, h - 1));
}
uint32_t aroundSheet(const State& s) { return 0xFF000000u | static_cast<uint32_t>(s.session.outside[0]) << 16 | static_cast<uint32_t>(s.session.outside[1]) << 8 | s.session.outside[2]; }
/** A janela da CPU, já com o lugar da app: onde começa e quanto anda cada linha. */
uint8_t* inside(State& s, const ANativeWindow_Buffer& buf) { return static_cast<uint8_t*>(buf.bits) + (static_cast<size_t>(s.safe.top) * buf.stride + s.safe.left) * 4; }
bool whole(const State& s, const ANativeWindow_Buffer& buf) { return buf.width == s.width + s.safe.left + s.safe.right && buf.height == s.height + s.safe.top + s.safe.bottom; }

/** O ecrã dos projetos: uma imagem só, feita quando muda alguma coisa. */
void presentHome(android_app* a, State& s, int w, int h) {
    if (!s.redraw && !s.passage.on()) return;
    home::Home& home = s.desk->home();
    home.layout(w, h);
    if (s.gpu) {
        if (!s.egl.attached()) return;
        const GLuint out = stage(s, w, h);
        if (s.redraw) paintHome(s, w, h, out, !out);
        show(s, w, h);
        margins(s, ui::theme::kBack);
        if (gpu::Renderer::failed() || !s.egl.swap()) { gpuBroke(a, s); return; }
        if (++s.gpuFrames == 3) writeGpuFlag(a, "ok");
        s.redraw = false;
        return;
    }
    ANativeWindow_Buffer buf{};
    if (ANativeWindow_lock(a->window, &buf, nullptr) != 0) return;
    if (whole(s, buf)) {
        home.draw(inside(s, buf), buf.stride * 4);
        margins(s, static_cast<uint8_t*>(buf.bits), buf.stride, ui::theme::kBack);
        s.redraw = false;
    }
    ANativeWindow_unlockAndPost(a->window);
}

/** O ecrã de modelar em 3D. */
void presentWorkshop(android_app* a, State& s, int w, int h) {
    if (!s.redraw && !s.passage.on()) return;
    ui::workshop::Workshop& shop = s.desk->workshop();
    shop.layout(w, h);
    if (s.gpu) {
        if (!s.egl.attached()) return;
        const GLuint out = stage(s, w, h);
        if (s.redraw) paintBench(s, w, h, out, !out);
        show(s, w, h);
        margins(s, ui::theme::kBack);
        if (gpu::Renderer::failed() || !s.egl.swap()) { gpuBroke(a, s); return; }
        s.redraw = false;
        return;
    }
    ANativeWindow_Buffer buf{};
    if (ANativeWindow_lock(a->window, &buf, nullptr) != 0) return;
    if (whole(s, buf)) {
        shop.drawPlain(inside(s, buf), buf.stride * 4);
        shop.draw(inside(s, buf), buf.stride * 4);
        margins(s, static_cast<uint8_t*>(buf.bits), buf.stride, ui::theme::kBack);
        s.redraw = false;
    }
    ANativeWindow_unlockAndPost(a->window);
}

/** Desenha um ecrã com a GPU; se ela falhar passa-se para a CPU. */
void presentGpu(android_app* a, State& s, int w, int h) {
    if (!s.egl.attached()) return;
    const canvas::Rect changed = s.session.render();
    const bool state = s.session.frame() != s.shownFrame || s.session.playing() != s.shownPlaying;
    const bool fresh = s.redraw || state || !changed.empty() || s.gpu->wants();
    if (!fresh && !s.passage.on()) return;
    const double started = preciseMs();
    const size_t bytes = static_cast<size_t>(w) * h * 4;
    const bool edited = !s.session.strokeActive() && s.session.revision() != s.uiRevision;
    if (s.redraw || state || edited || s.uiStale || s.overlay.size() != bytes) {
        s.overlay.assign(bytes, 0);
        s.ui.draw(s.overlay.data(), w * 4, s.session);
        s.gpu->setUi(s.overlay.data(), w, h);
        s.uiRevision = s.session.revision();
        s.uiStale = false;
    }
    const GLuint out = stage(s, w, h);
    if (fresh) paintSheet(s, out, !out);
    show(s, w, h);
    margins(s, aroundSheet(s));
    // para o medidor: de vez em quando, durante o zoom, espera-se pela GPU para saber quanto ela demora
    const bool zooming = s.session.navigating();
    const double drawn = preciseMs();
    double gpuMs = -1;
    if (zooming && ++s.meterFrames % 8 == 0) {
        glFinish();
        gpuMs = preciseMs() - drawn;
    }
    if (gpu::Renderer::failed() || !s.egl.swap()) {
        gpuBroke(a, s);
        return;
    }
    if (zooming) s.meter.frame(started, preciseMs(), drawn - started, gpuMs);
    if (++s.gpuFrames == 3) writeGpuFlag(a, "ok");
    s.redraw = false;
    s.shownFrame = s.session.frame();
    s.shownPlaying = s.session.playing();
}

/** O editor de vídeo vira com o telemóvel, deitado ou ao alto, como quem o usa quiser; o resto da app é sempre deitado. */
void turnScreen(android_app* a, State& s) {
    const bool free = s.desk && s.session.isOpen() && !s.desk->making() && s.ui.studio().on() && s.ui.studio().edits();
    if (free == s.turns) return;
    s.turns = free;
    java::Java j{java::here()};
    if (!j.e) return;
    constexpr jint kSensor = 4, kSensorLandscape = 6;  // ActivityInfo.SCREEN_ORIENTATION_*
    j.run(a->activity->clazz, "setRequestedOrientation", "(I)V", free ? kSensor : kSensorLandscape);
}

void present(android_app* a, State& s) {
    if (!a->window || !s.desk) return;
    const int W = ANativeWindow_getWidth(a->window), H = ANativeWindow_getHeight(a->window);
    if (W < 1 || H < 1) return;
    immersive::Bars::Safe m = s.bars.safe();  // a câmara: a app fica ao lado dela
    if (m.left + m.right > W / 4) m.left = m.right = 0;
    if (m.top + m.bottom > H / 4) m.top = m.bottom = 0;
    if (!(m == s.safe)) {
        s.safe = m;
        gl::origin() = {m.left, m.bottom};
        s.front.dx = m.left;
        s.front.dy = m.top;
        s.width = 0;  // volta tudo a arrumar-se
    }
    const int w = W - m.left - m.right, h = H - m.top - m.bottom;
    if (w != s.width || h != s.height) {
        s.width = w;
        s.height = h;
        s.session.setViewport(w, h);
        s.ui.layout(w, h);
        if (s.session.isOpen()) s.ui.fit(s.session);
        s.passage.end();  // o telemóvel virou: a fotografia já não serve
        s.parted = false;
        s.redraw = true;
    }
    if (s.parted) { if (s.desk->atHome()) s.desk->home().layout(w, h); arrive(s, w, h); }
    if (s.passage.on()) { s.passage.step(nowMs()); if (!s.passage.on()) s.redraw = true; }
    if (s.desk->making()) {
        presentWorkshop(a, s, w, h);
        return;
    }
    if (s.desk->atHome()) {
        presentHome(a, s, w, h);
        return;
    }
    if (s.gpu) {
        presentGpu(a, s, w, h);
        return;
    }
    const double started = preciseMs();
    const canvas::Rect changed = s.session.render();
    const bool state = s.session.frame() != s.shownFrame || s.session.playing() != s.shownPlaying;
    if (!s.redraw && !state && changed.empty()) return;
    const double drawn = preciseMs();
    ANativeWindow_Buffer buf{};
    if (ANativeWindow_lock(a->window, &buf, nullptr) != 0) return;
    if (whole(s, buf)) {
        uint8_t* dst = inside(s, buf);
        const uint8_t* src = s.session.screen().data();
        for (int y = 0; y < h; ++y)
            std::memcpy(dst + static_cast<size_t>(y) * buf.stride * 4, src + static_cast<size_t>(y) * w * 4, static_cast<size_t>(w) * 4);
        s.ui.draw(dst, buf.stride * 4, s.session);
        margins(s, static_cast<uint8_t*>(buf.bits), buf.stride, aroundSheet(s));
        s.redraw = false;
        s.shownFrame = s.session.frame();
        s.shownPlaying = s.session.playing();
    }
    ANativeWindow_unlockAndPost(a->window);
    if (s.session.navigating()) s.meter.frame(started, preciseMs(), drawn - started, -1);
}

/** Ao levantar os dedos de um zoom, mostra os números dele. */
void reportZoom(State& s) {
    if (s.session.navigating() || !s.meter.active()) return;
    std::string what = "CPU";
    if (s.gpu) {
        const gpu::Stats& n = s.gpu->stats;
        what = "GPU " + std::to_string(s.gpu->samples()) + "x · " + std::to_string(n.flat) + " lisos, " +
               std::to_string(n.textured) + " pincel, " + std::to_string(n.fills) + " balde" +
               (n.cpu ? ", " + std::to_string(n.cpu) + " na CPU" : "");
    }
    const std::string line = s.meter.finish(what);
    s.meterFrames = 0;
    if (!line.empty()) {
        s.ui.announce(line, nowMs(), 15000);
        s.redraw = true;
    }
}

void feed(State& s, int action, int id, float x, float y, float p, int64_t t) {
    x -= static_cast<float>(s.safe.left);  // a app começa ao lado da câmara
    y -= static_cast<float>(s.safe.top);
    if (s.desk->making()) {
        s.desk->workshop().touch(action, id, x, y, t);
        s.redraw = true;
        return;
    }
    if (s.desk->atHome()) {
        if (s.desk->home().touch(action, id, x, y, t)) s.redraw = true;
        return;
    }
    if ((!s.session.strokeActive() || s.ui.holding()) && s.ui.touch(s.session, action, id, x, y, t)) {
        s.redraw = true;
        return;
    }
    if (s.ui.holding()) {  // um dedo num botão: os outros não desenham, mas um segundo logo a seguir é um zoom
        int first = 0;
        float fx = 0, fy = 0;
        if (action == app::Down && s.ui.yieldToCanvas(s.session, x, y, t, &first, &fx, &fy)) {
            s.session.beginNavigation(first, fx, fy, id, x, y, t);
            s.redraw = true;
        }
        return;
    }
    const bool popover = s.ui.popoverOpen();
    s.session.pointer(action, id, x, y, p, t);
    if (popover != s.ui.popoverOpen() || action != app::Move) s.redraw = true;
}

int32_t onInput(android_app* a, AInputEvent* e) {
    State& s = *static_cast<State*>(a->userData);
    if (AInputEvent_getType(e) == AINPUT_EVENT_TYPE_KEY) {
        if (AKeyEvent_getKeyCode(e) != AKEYCODE_BACK) return 0;
        // voltar: fecha o que está aberto, depois o projeto; na lista, sai-se da app
        if (AKeyEvent_getAction(e) == AKEY_EVENT_ACTION_UP && !(AKeyEvent_getFlags(e) & AKEY_EVENT_FLAG_CANCELED)) {
            if (!s.desk->back(nowMs())) ANativeActivity_finish(a->activity);
            s.redraw = true;
        }
        return 1;
    }
    if (AInputEvent_getType(e) != AINPUT_EVENT_TYPE_MOTION) return 0;
    const int32_t action = AMotionEvent_getAction(e);
    const int masked = action & AMOTION_EVENT_ACTION_MASK;
    const size_t index = static_cast<size_t>((action & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT);
    const size_t count = AMotionEvent_getPointerCount(e);
    const int64_t t = AMotionEvent_getEventTime(e) / 1000000;
    auto one = [&](int act, size_t i) {
        feed(s, act, AMotionEvent_getPointerId(e, i), AMotionEvent_getX(e, i), AMotionEvent_getY(e, i), AMotionEvent_getPressure(e, i), t);
    };
    switch (masked) {
        case AMOTION_EVENT_ACTION_DOWN:
        case AMOTION_EVENT_ACTION_POINTER_DOWN:
            ++s.fingers;
            one(app::Down, index);
            break;
        case AMOTION_EVENT_ACTION_MOVE: {
            // as amostras intermédias dão um traço suave mesmo com gestos rápidos
            const size_t history = AMotionEvent_getHistorySize(e);
            for (size_t h = s.desk->making() ? history : 0; h < history; ++h) {  // a modelar conta só onde o dedo está agora
                const int64_t th = AMotionEvent_getHistoricalEventTime(e, h) / 1000000;
                for (size_t i = 0; i < count; ++i)
                    feed(s, app::Move, AMotionEvent_getPointerId(e, i), AMotionEvent_getHistoricalX(e, i, h),
                         AMotionEvent_getHistoricalY(e, i, h), AMotionEvent_getHistoricalPressure(e, i, h), th);
            }
            for (size_t i = 0; i < count; ++i) one(app::Move, i);
            if (s.session.navigating()) s.meter.touch(static_cast<int>(history) + 1, t);
            break;
        }
        case AMOTION_EVENT_ACTION_UP:
        case AMOTION_EVENT_ACTION_POINTER_UP:
            s.fingers = std::max(0, s.fingers - 1);
            one(app::Up, index);
            break;
        case AMOTION_EVENT_ACTION_CANCEL:
            s.fingers = 0;
            if (s.desk->atHome() || s.desk->making()) { one(app::Cancel, 0); break; }
            for (size_t i = 0; i < count; ++i) s.ui.touch(s.session, app::Cancel, AMotionEvent_getPointerId(e, i), 0, 0, t);
            s.session.pointer(app::Cancel, 0, 0, 0, 0, t);
            s.redraw = true;
            break;
        default:
            return 0;
    }
    return 1;
}

/** O que se escreveu no teclado do telemóvel passa para o campo da app. */
void type(State& s) {
    const keyboard::Keyboard::News n = s.keyboard.sync(s.desk->typing(), nowMs());
    if (n.height != s.keysHeight) {
        s.keysHeight = n.height;
        s.ui.covered(n.height);
        s.redraw = true;
    }
    if (n.text) s.desk->typed(n.value, n.caret, n.all);
    if (n.done) s.desk->endTyping();
    if (n.text || n.done) s.redraw = true;
}

void onCommand(android_app* a, int32_t cmd) {
    State& s = *static_cast<State*>(a->userData);
    switch (cmd) {
        case APP_CMD_INIT_WINDOW:
            if (s.gpu && !s.egl.attach(a->window)) useCpu(a, s);
            if (!s.gpu) ANativeWindow_setBuffersGeometry(a->window, 0, 0, WINDOW_FORMAT_RGBA_8888);
            s.redraw = true;
            break;
        case APP_CMD_TERM_WINDOW:
            if (s.gpu) s.egl.detach();
            break;
        case APP_CMD_WINDOW_RESIZED:
        case APP_CMD_WINDOW_REDRAW_NEEDED:
        case APP_CMD_CONFIG_CHANGED: listen(a); s.bars.hide(); s.redraw = true; break;
        case APP_CMD_GAINED_FOCUS:  // depois do teclado, da galeria, da folha do Google ou do navegador as barras voltam: escondem-se outra vez
            s.bars.hide();
            s.redraw = true;
            break;
        case APP_CMD_RESUME:
            s.gallery.uncovered(); s.lookBack = true;
            if (s.desk) { s.desk->home().options().cloud.calm = s.desk->home().options().calm = s.desk->home().pro().calm = door::still(a->activity); s.desk->ferry().nudge(); }  // pode ter mudado nas definições; e vê-se já o que há de novo na nuvem
            break;
        case APP_CMD_PAUSE:
        case APP_CMD_SAVE_STATE:
            if (s.gpu && s.gpuFrames > 0) writeGpuFlag(a, "ok");
            s.ui.owned(s.session, [&] { savePrefs(a, s); });  // a meio de uma lição guardam-se as da pessoa
            if (cmd == APP_CMD_PAUSE) s.gallery.covered();
            s.fingers = 0;
            if (s.desk) s.desk->pause(nowMs());
            break;
        default:
            break;
    }
}

}  // namespace

/** A entrada da app, no fio da interface (ver android.app.func_name no manifesto). */
extern "C" __attribute__((visibility("default"))) void studio_onCreate(ANativeActivity* activity, void* saved, size_t size) {
    keyboard::Keyboard::atStart();
    ANativeActivity_onCreate(activity, saved, size);
}

/**
 * A app só corre numa janela: duas mexeriam no mesmo projeto. O Android pode abrir uma segunda quando a primeira nasceu de um ficheiro
 * partilhado; essa fecha-se logo e aparece a que já lá estava. Uma que já se está a fechar não conta.
 */
class Only {
public:
    explicit Only(ANativeActivity* a) : me_(a) {
        std::lock_guard<std::mutex> g(lock());
        if (now()) {
            java::Frame frame(java::here(), 8);
            if (frame.ok) { java::Java j{frame.e}; second_ = !j.yes(now()->clazz, "isFinishing", "()Z") && j.ok; }
        }
        if (!second_) now() = a;
    }
    ~Only() { std::lock_guard<std::mutex> g(lock()); if (now() == me_) now() = nullptr; }
    bool second() const { return second_; }

private:
    static std::mutex& lock() { static std::mutex m; return m; }
    static ANativeActivity*& now() { static ANativeActivity* a = nullptr; return a; }
    ANativeActivity* me_;
    bool second_ = false;
};

/** Atende o Android até a janela se fechar, sem desenhar nada. */
void idleUntilClosed(android_app* a) {
    while (!a->destroyRequested) {
        android_poll_source* source = nullptr;
        if (ALooper_pollOnce(200, nullptr, nullptr, reinterpret_cast<void**>(&source)) >= 0 && source) source->process(a, source);
    }
}

/** A janela que só recebe um ficheiro de outra app: copia-o, chama a app e fecha-se. */
void receive(android_app* a) {
    std::thread copying([a] { gallery::Receiver::work(a->activity); });
    idleUntilClosed(a);
    copying.join();
}

void android_main(android_app* a) {
    if (const std::string back = door::comeBack(a->activity); !back.empty()) {  // o Google mandou de volta: guarda-se e chama-se a app
        const std::string file = std::string(a->activity->internalDataPath) + "/../no_backup/entrar.txt";
        std::thread giving([a, back, file] { door::deliver(a->activity, back, file); });
        idleUntilClosed(a);
        giving.join();
        return;
    }
    if (gallery::Receiver::is(a->activity)) { receive(a); return; }
    const Only only(a->activity);
    if (only.second()) { ANativeActivity_finish(a->activity); idleUntilClosed(a); return; }
    State s;
    // os papéis dos pincéis fazem-se à parte, enquanto a app abre: o primeiro traço de lápis já não espera por eles
    std::thread papers([] { for (int k = 0; k < grain::kKinds; ++k) grain::texture(k); face::hairs(); face::moon(); });
    a->userData = &s;
    a->onAppCmd = onCommand;
    a->onInputEvent = onInput;
    const int dpi = AConfiguration_getDensity(a->config);
    s.ui.density = dpi > 0 && dpi < 1000 ? dpi / 160.f : 2.5f;
    // as letras do próprio telemóvel
    if (!s.ui.loadFont("/system/fonts/Roboto-Regular.ttf") && !s.ui.loadFont("/system/fonts/DroidSans.ttf"))
        __android_log_print(ANDROID_LOG_ERROR, "studio", "sem ficheiro de letras");
    loadPrefs(a, s);
    s.desk = std::make_unique<desk::Desk>(a->activity->internalDataPath, s.session, s.ui);
    s.desk->askTwice = true;  // o gesto da beira não tira ninguém do projeto sem querer
    s.keyboard.start(a->activity, a->looper);
    s.bars.start(a->activity, s.ui.density);
    sound::others() = &ear::open;
    clip::opener() = &video::Reel::file;
    unpackShowcase(a->activity);
    video::Reel::folder() = s.session.sound().folder() = a->activity->internalDataPath;
    s.session.sound().speaker(std::make_unique<sound::Phone>());
    s.ui.voice().microphone(std::make_unique<sound::PhoneMic>());
    s.front.start(a->activity, a->looper);
    {   // a conta: fora das cópias de segurança, para não ir parar a outro telemóvel
        const std::string keep = std::string(a->activity->internalDataPath) + "/../no_backup";
        ::mkdir(keep.c_str(), 0700);
        pro::Account& account = s.desk->account();
        account.device = door::device(a->activity);
        account.name = door::model();
        account.send = courier::send;
        account.open(keep + "/conta.txt");
        std::remove((keep + "/pro.txt").c_str());  // o das chaves, que já não existem
        s.comeBack = keep + "/entrar.txt";
    }
    if (STUDIO_CLOUD) s.desk->ferry().wire(cloudlink::carry, [act = a->activity] { return cloudlink::net(act); });
    else s.desk->home().options().cloud.ferry = nullptr;  // o painel diz que ainda não está ligada, e não se envia nada
    s.desk->home().pro().paste = [&s] { s.front.paste(); };
    s.desk->home().pro().outside = [act = a->activity](const std::string& url) { door::outside(act, url); };
    s.desk->home().options().cloud.calm = s.desk->home().pro().calm = s.desk->home().options().calm = door::still(a->activity);
    googlesheet::bind(a->activity);
    if (googlesheet::ready()) s.desk->home().pro().googleSheet = [act = a->activity](const std::string& nonce) { return googlesheet::open(act, nonce); };
#if STUDIO_SHOP
    s.desk->home().pro().till.get = courier::get;
    s.desk->home().pro().browser = &s.front;
#endif
    s.gallery.start(a->activity);
    s.ui.photos = &s.gallery;
    s.desk->home().photos = &s.gallery;
    s.desk->workshop().photos = &s.gallery;
    gallery::Receiver::tidy(a->activity->internalDataPath, {});
    s.outbox.start(a->activity, &s.gallery);
    s.desk->device = &s.outbox;
    const auto camera = [&s] {  // outro pintor só para exportar: o do ecrã não perde o que tem guardado
        if (!s.gpu) return false;
        if (s.film) return true;
        s.film = std::make_unique<gpu::Renderer>();
        return s.film->init(s.egl.msaa());
    };
    s.desk->paint = [&s, camera](app::Session& S, int64_t frame, const Xform& view, int w, int h, bool clear, std::vector<uint8_t>* rgba) { return camera() && s.film->film(S, frame, view, w, h, rgba, clear); };
    s.desk->paintFilm = [&s, camera](app::Session& S, const film::Scene& now, int w, int h, bool clear, std::vector<uint8_t>* rgba) { return camera() && s.film->film(S, now, w, h, rgba, clear); };
    s.desk->painted = [&s] { if (s.film) { s.film->release(); s.film.reset(); } };
    const std::string mode = startGpu(a, s);
    if (s.gpu) s.desk->home().parting = s.desk->parting = s.ui.parting = [a, &s] { depart(a, s); };
    __android_log_print(ANDROID_LOG_INFO, "animstudio", "%s", mode.c_str());
    s.ui.announce("Versão C++ " STUDIO_BUILD " · " + mode, nowMs(), 15000);
    s.desk->home().say("Versão C++ " STUDIO_BUILD " · " + mode, nowMs(), 6000);

    while (!a->destroyRequested) {
        // acordado só quando há algo a acontecer (poupa bateria)
        const bool busy = s.fingers > 0 || s.session.playing() || s.ui.studio().moving() || s.desk->workshop().playing();
        const bool drawing = s.session.isOpen();
        const bool opening = drawing && s.gpu && a->window && (s.gpu->wants() || photo::opener().working() || clip::booth().working());
        int timeout = s.redraw || s.passage.on() ? 0 : busy || opening ? 8 : s.desk->pressing() || (drawing && s.ui.pending()) ? 1 : drawing && (s.ui.waiting() || s.session.pouring()) ? 8 :
                      s.desk->typing() || s.desk->workshop().lively() || (a->window && s.desk->atHome() && s.desk->home().lively()) ? 30 : s.desk->waiting() || (drawing && s.ui.busy()) ? 60 : 500;
        int events = 0;
        android_poll_source* source = nullptr;
        while (ALooper_pollOnce(timeout, nullptr, &events, reinterpret_cast<void**>(&source)) >= 0) {
            if (source) source->process(a, source);
            if (a->destroyRequested) break;
            timeout = 0;
        }
        if (a->destroyRequested) break;
        if (gallery::Parcel p; gallery::Inbox::get().take(&p)) { s.desk->receive([p] { return gallery::open(p); }, nowMs()); s.redraw = true; }
        s.session.tick(nowMs());
        if (s.session.isOpen() && s.ui.tick(s.session, nowMs())) s.redraw = true;
        if (a->window && s.ui.ready() && s.desk->welcome(nowMs())) s.redraw = true;
        if (s.desk->tick(nowMs())) s.redraw = true;
        if (const bool awake = s.desk->exporting() || (s.session.isOpen() && (s.ui.waitingImport() || s.ui.studio().moving())); awake != s.awake) {
            s.awake = awake;
            ANativeActivity_setWindowFlags(a->activity, awake ? AWINDOW_FLAG_KEEP_SCREEN_ON : 0, awake ? 0 : AWINDOW_FLAG_KEEP_SCREEN_ON);
        }
        if (std::string text; s.front.take(&text)) { if (s.desk->atHome()) s.desk->home().pro().pasted(text); s.redraw = true; }
        {  // a folha das contas do Google respondeu
            std::string token;
            if (const googlesheet::Said said = googlesheet::take(&token); said != googlesheet::Said::None) {
                s.desk->home().pro().sheetSaid(token, said == googlesheet::Said::Quit);
                s.redraw = true;
            }
        }
        if (std::exchange(s.lookBack, false) && !s.comeBack.empty()) if (const std::string back = door::take(s.comeBack); !back.empty()) { s.desk->account().back(back); s.redraw = true; }
#if STUDIO_SHOP
        s.front.tick(nowMs());
#endif
        type(s);
        turnScreen(a, s);
        reportZoom(s);
        if (a->window) present(a, s);
        else s.redraw = false;
    }
    papers.join();
    s.ui.stopImport(s.session);
    s.desk->stopExport();
    s.ui.photos = nullptr;
    s.desk->home().photos = nullptr;
    s.desk->workshop().photos = nullptr;
    s.gallery.stop();
    s.front.stop();
    s.bars.stop();
    s.keyboard.stop();
    s.desk->pause(nowMs());
    s.session.close();
    s.session.sound().silence();
    s.desk.reset();
    s.passages.release();
    if (s.gpu) {
        s.gpu->release();
        s.gpu.reset();
    }
    s.egl.stop();
}
