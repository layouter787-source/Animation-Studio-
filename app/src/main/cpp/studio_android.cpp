// Ligação ao Android, toda em C++: NativeActivity + native_app_glue. Não há Java nem Kotlin na aplicação.
// Recebe os toques, entrega-os à interface (studio_ui) ou à sessão (studio_app) e copia a imagem para a janela.
#include <android/configuration.h>
#include <android/input.h>
#include <android/log.h>
#include <android/looper.h>
#include <android/native_window.h>
#include <android_native_app_glue.h>
#include <sys/stat.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>

#include "studio_app.hpp"
#include "studio_gpuinfo.hpp"
#include "studio_ui.hpp"

#ifndef STUDIO_BUILD
#define STUDIO_BUILD "local"
#endif

namespace {

using namespace studio;

constexpr int kSheetW = 1920, kSheetH = 1080, kFps = 12;

int64_t nowMs() {
    timespec t{};
    clock_gettime(CLOCK_MONOTONIC, &t);  // o mesmo relógio dos eventos de toque
    return static_cast<int64_t>(t.tv_sec) * 1000 + t.tv_nsec / 1000000;
}

struct State {
    app::Session session;
    ui::Ui ui;
    bool redraw = true;
    int fingers = 0;
    int shownFrame = -1;
    bool shownPlaying = false;
    int width = 0, height = 0;
};

// De que lado o utilizador deixou a barra e o painel.
std::string prefsPath(android_app* a) { return std::string(a->activity->internalDataPath) + "/interface.txt"; }

void loadPrefs(android_app* a, State& s) {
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
    if (n == 6) s.ui.frameWidth = std::max(ui::Ui::kCellMin, std::min(ui::Ui::kCellMax, static_cast<float>(frameWidth)));
    std::fclose(f);
}

void savePrefs(android_app* a, const State& s) {
    std::FILE* f = std::fopen(prefsPath(a).c_str(), "w");
    if (!f) return;
    std::fprintf(f, "%d %d %d %d %d %d\n", s.ui.timelineBottom ? 1 : 0, s.ui.toolsRight ? 1 : 0,
                 s.session.onion ? 1 : 0, s.session.onionBefore, s.session.onionAfter,
                 static_cast<int>(s.ui.frameWidth + 0.5f));
    std::fclose(f);
}

void openProject(android_app* a, State& s) {
    const std::string path = std::string(a->activity->internalDataPath) + "/projeto.studio";
    struct stat st{};
    if (stat(path.c_str(), &st) == 0) {
        if (s.session.open(path)) return;
        // nunca apagar o trabalho: o ficheiro que não abre é guardado ao lado
        __android_log_print(ANDROID_LOG_ERROR, "studio", "não abriu o projeto: %s", s.session.error().c_str());
        std::rename(path.c_str(), (path + ".danificado-" + std::to_string(static_cast<long long>(std::time(nullptr)))).c_str());
    }
    if (!s.session.create(path, kSheetW, kSheetH, kFps))
        __android_log_print(ANDROID_LOG_ERROR, "studio", "não criou o projeto: %s", s.session.error().c_str());
}

void present(android_app* a, State& s) {
    if (!a->window || !s.session.isOpen()) return;
    const int w = ANativeWindow_getWidth(a->window), h = ANativeWindow_getHeight(a->window);
    if (w < 1 || h < 1) return;
    if (w != s.width || h != s.height) {
        s.width = w;
        s.height = h;
        s.session.setViewport(w, h);
        s.ui.layout(w, h);
        s.ui.fit(s.session);
        s.redraw = true;
    }
    const canvas::Rect changed = s.session.render();
    const bool state = s.session.frame() != s.shownFrame || s.session.playing() != s.shownPlaying;
    if (!s.redraw && !state && changed.empty()) return;
    ANativeWindow_Buffer buf{};
    if (ANativeWindow_lock(a->window, &buf, nullptr) != 0) return;
    if (buf.width == w && buf.height == h) {
        uint8_t* dst = static_cast<uint8_t*>(buf.bits);
        const uint8_t* src = s.session.screen().data();
        for (int y = 0; y < h; ++y)
            std::memcpy(dst + static_cast<size_t>(y) * buf.stride * 4, src + static_cast<size_t>(y) * w * 4, static_cast<size_t>(w) * 4);
        s.ui.draw(dst, buf.stride * 4, s.session);
        s.redraw = false;
        s.shownFrame = s.session.frame();
        s.shownPlaying = s.session.playing();
    }
    ANativeWindow_unlockAndPost(a->window);
}

void feed(State& s, int action, int id, float x, float y, float p, int64_t t) {
    if ((!s.session.strokeActive() || s.ui.holding()) && s.ui.touch(s.session, action, id, x, y, t)) {
        s.redraw = true;
        return;
    }
    if (s.ui.holding()) return;  // um dedo num botão: os outros não desenham
    const bool popover = s.ui.popoverOpen();
    s.session.pointer(action, id, x, y, p, t);
    if (popover != s.ui.popoverOpen() || action != app::Move) s.redraw = true;
}

int32_t onInput(android_app* a, AInputEvent* e) {
    State& s = *static_cast<State*>(a->userData);
    if (AInputEvent_getType(e) != AINPUT_EVENT_TYPE_MOTION) return 0;  // "voltar" fica com o sistema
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
            for (size_t h = 0; h < history; ++h) {
                const int64_t th = AMotionEvent_getHistoricalEventTime(e, h) / 1000000;
                for (size_t i = 0; i < count; ++i)
                    feed(s, app::Move, AMotionEvent_getPointerId(e, i), AMotionEvent_getHistoricalX(e, i, h),
                         AMotionEvent_getHistoricalY(e, i, h), AMotionEvent_getHistoricalPressure(e, i, h), th);
            }
            for (size_t i = 0; i < count; ++i) one(app::Move, i);
            break;
        }
        case AMOTION_EVENT_ACTION_UP:
        case AMOTION_EVENT_ACTION_POINTER_UP:
            s.fingers = std::max(0, s.fingers - 1);
            one(app::Up, index);
            break;
        case AMOTION_EVENT_ACTION_CANCEL:
            s.fingers = 0;
            for (size_t i = 0; i < count; ++i) s.ui.touch(s.session, app::Cancel, AMotionEvent_getPointerId(e, i), 0, 0, t);
            s.session.pointer(app::Cancel, 0, 0, 0, 0, t);
            s.redraw = true;
            break;
        default:
            return 0;
    }
    return 1;
}

void onCommand(android_app* a, int32_t cmd) {
    State& s = *static_cast<State*>(a->userData);
    switch (cmd) {
        case APP_CMD_INIT_WINDOW:
            ANativeWindow_setBuffersGeometry(a->window, 0, 0, WINDOW_FORMAT_RGBA_8888);
            s.redraw = true;
            break;
        case APP_CMD_WINDOW_RESIZED:
        case APP_CMD_WINDOW_REDRAW_NEEDED:
        case APP_CMD_CONFIG_CHANGED:
        case APP_CMD_GAINED_FOCUS:
            s.redraw = true;
            break;
        case APP_CMD_PAUSE:
        case APP_CMD_SAVE_STATE:
            savePrefs(a, s);
            s.session.pointer(app::Cancel, 0, 0, 0, 0, nowMs());
            s.fingers = 0;
            if (s.session.playing()) s.session.play(false, nowMs());
            if (s.session.isOpen()) s.session.save();
            break;
        default:
            break;
    }
}

}  // namespace

void android_main(android_app* a) {
    State s;
    a->userData = &s;
    a->onAppCmd = onCommand;
    a->onInputEvent = onInput;
    const int dpi = AConfiguration_getDensity(a->config);
    s.ui.density = dpi > 0 && dpi < 1000 ? dpi / 160.f : 2.5f;
    // as letras do próprio telemóvel
    if (!s.ui.loadFont("/system/fonts/Roboto-Regular.ttf") && !s.ui.loadFont("/system/fonts/DroidSans.ttf"))
        __android_log_print(ANDROID_LOG_ERROR, "studio", "sem ficheiro de letras");
    loadPrefs(a, s);
    openProject(a, s);
    const std::string gpu = gpu::describe(gpu::query());
    __android_log_print(ANDROID_LOG_INFO, "animstudio", "GPU: %s", gpu.c_str());
    s.ui.announce("Versão C++ " STUDIO_BUILD " · " + gpu, nowMs(), 15000);

    while (!a->destroyRequested) {
        // acordado só quando há algo a acontecer (poupa bateria)
        const bool busy = s.fingers > 0 || s.session.playing();
        int timeout = s.redraw ? 0 : (busy ? 8 : s.ui.busy() ? 100 : 500);
        int events = 0;
        android_poll_source* source = nullptr;
        while (ALooper_pollOnce(timeout, nullptr, &events, reinterpret_cast<void**>(&source)) >= 0) {
            if (source) source->process(a, source);
            if (a->destroyRequested) break;
            timeout = 0;
        }
        if (a->destroyRequested) break;
        s.session.tick(nowMs());
        if (s.ui.tick(s.session, nowMs())) s.redraw = true;
        if (a->window) present(a, s);
        else s.redraw = false;
    }
    s.session.close();
}
