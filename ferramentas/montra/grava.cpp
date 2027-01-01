// A montra do Pro: grava a app verdadeira a usar cada ferramenta do Pro, com um dedo desenhado por cima, como nos vídeos do canal.
// Cada gravação é um vídeo curto, recortado à volta do que importa e do tamanho em que a montra o mostra. Vão para app/src/main/assets/montra.
// De app/src/main/cpp:  g++ -std=c++17 -O2 -pthread -I. -Itests ../../../../ferramentas/montra/grava.cpp -o /tmp/grava
//                       /tmp/grava <pasta> Roboto-Regular.ttf [só uma: ossos, malha, camara, 3d, video, voz, gif] [cheio]
// "cheio" grava o ecrã inteiro, sem recorte, para escolher onde cortar. Precisa do ffmpeg.
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <thread>
#include <unistd.h>

#include "pro_on.hpp"
#include "studio_desk.hpp"
using namespace studio;

static constexpr int W = 1640, H = 720;  // o telemóvel de teste
static constexpr int kOutW = 800, kOutH = 400;  // o quadro da montra: 2 por 1, do tamanho em que o telemóvel de teste o mostra
static int64_t t = 1000;
constexpr float PI = 3.14159265f;
using Way = std::vector<std::array<float, 2>>;
static float mix(float a, float b, float u) { return a + (b - a) * u; }
static float ease(float u) { return u * u * (3 - 2 * u); }

struct Recorder {
    std::string out, only, root;
    bool full = false;
    app::Session S;
    ui::Ui U;
    std::unique_ptr<desk::Desk> desk;
    std::vector<uint8_t> px = std::vector<uint8_t>(static_cast<size_t>(W) * H * 4);
    ui::MaskCache masks;
    FILE* pipe = nullptr;
    float fx = -99, fy = -99, press = 0;
    int shots = 0;

    bool begin(const std::string& name, ui::Box crop) {
        if (!only.empty() && only != name) return false;
        std::string filter = full ? "" : "-vf crop=" + std::to_string((int)crop.w) + ":" + std::to_string((int)crop.h) + ":" + std::to_string((int)crop.x) + ":" + std::to_string((int)crop.y) +
                                                ",scale=" + std::to_string(kOutW) + ":" + std::to_string(kOutH) + ":flags=lanczos:out_color_matrix=bt709:out_range=tv,format=yuv420p ";
        // pequeno no APK: sem som, uma imagem-chave por segundo e meio, e qualidade que não se nota a perder
        const std::string cmd = "ffmpeg -loglevel error -y -f rawvideo -pix_fmt rgba -s " + std::to_string(W) + "x" + std::to_string(H) + " -r 30 -i - " + filter +
                                "-c:v libx264 -profile:v main -preset veryslow -crf 26 -g 45 -pix_fmt yuv420p -colorspace bt709 -color_primaries bt709 -color_trc bt709 -color_range tv -movflags +faststart -an " + out + "/" + name + (full ? "-cheio" : "") + ".mp4";
        pipe = popen(cmd.c_str(), "w");
        shots = 0;
        return pipe != nullptr;
    }
    bool skip(const std::string& name) const { return !only.empty() && only != name; }
    void end() { if (pipe) pclose(pipe); pipe = nullptr; off(); }
    void off() { fx = fy = -99; }
    void shot() {
        if (!pipe) return;
        S.render();
        std::copy(S.screen().begin(), S.screen().end(), px.begin());
        U.draw(px.data(), W * 4, S);
        if (fx > -50) {  // o dedo
            ui::Painter g(px.data(), W * 4, W, H, &masks);
            g.circle(fx, fy, 26 - 5 * press, 0x505B86FF);
            g.circle(fx, fy, 15 - 2 * press, press > 0 ? 0xE05B86FF : 0x905B86FF);
            g.border(ui::Box{fx - 16, fy - 16, 32, 32}, 16, 2.5f, 0xFFFFFFFF);
        }
        std::fwrite(px.data(), 1, px.size(), pipe);
        ++shots;
    }
    void tick(int ms) { t += ms; S.tick(t); U.tick(S, t); }
    void wait(int frames) { for (int i = 0; i < frames; ++i) { tick(33); shot(); } }
    void feed(int a, float x, float y) {
        if ((!S.strokeActive() || U.holding()) && U.touch(S, a, 1, x, y, t)) return;
        if (!U.holding()) S.pointer(a, 1, x, y, 1.f, t);
    }
    void glide(float x, float y, int frames) {
        const float a = fx < -50 ? x + 60 : fx, b = fy < -50 ? y + 160 : fy;
        for (int i = 1; i <= frames; ++i) { const float e = ease(i / float(frames)); fx = mix(a, x, e); fy = mix(b, y, e); wait(1); }
    }
    void tapAt(float x, float y, int go = 9) { glide(x, y, go); press = 1; feed(app::Down, x, y); wait(2); t += 40; feed(app::Up, x, y); press = 0; wait(1); }
    void tapBox(const ui::Box& z, int go = 9) { if (z.w <= 0) { std::printf("sem botão\n"); return; } tapAt(z.x + z.w / 2, z.y + z.h / 2, go); }
    void spot(learn::Spot p, int go = 9) { const ui::Box z = U.spotBox(S, p); if (z.w <= 0) { std::printf("sem spot %d\n", (int)p); return; } tapBox(z, go); }
    /** Uma ferramenta arrumada numa família: toca-se na família e depois nela. */
    void reach(learn::Spot p, int go = 9) {
        for (int k = 0; k < 3; ++k) {
            const ui::Box z = U.spotBox(S, p);
            if (z.w <= 0) { std::printf("sem spot %d\n", (int)p); return; }
            tapBox(z, go); wait(3);
            const ui::Box y = U.spotBox(S, p);
            if (y.w <= 0 || (std::fabs(y.x - z.x) < 1 && std::fabs(y.y - z.y) < 1)) return;
        }
    }
    ui::Box box(learn::Spot p) { const ui::Box z = U.spotBox(S, p); if (z.w <= 0) std::printf("sem spot %d\n", (int)p); return z; }
    /** Arrasta pelo ecrã, por um caminho, em [n] imagens. */
    void path(const Way& w, int n, int hold = 4) {
        glide(w[0][0], w[0][1], 10);
        press = 1; feed(app::Down, fx, fy); wait(2);
        for (int i = 1; i <= n; ++i) {
            const float u = ease(i / float(n)) * static_cast<float>(w.size() - 1);
            const size_t k = std::min(w.size() - 2, static_cast<size_t>(u));
            const float f = u - static_cast<float>(k);
            fx = mix(w[k][0], w[k + 1][0], f); fy = mix(w[k][1], w[k + 1][1], f);
            t += 16; feed(app::Move, fx, fy); wait(1);
        }
        wait(hold); t += 16; feed(app::Up, fx, fy); press = 0; wait(1);
    }
    void drag(float x0, float y0, float x1, float y1, int n, int hold = 4) { path({{x0, y0}, {x1, y1}}, n, hold); }
    std::array<float, 2> scr(float x, float y) const { float a, b; S.view().apply(x, y, &a, &b); return {a, b}; }
    void sheet(float x0, float y0, float x1, float y1, int n, int hold = 4) { auto a = scr(x0, y0), b = scr(x1, y1); drag(a[0], a[1], b[0], b[1], n, hold); }
    /** Um risco na folha, feito de uma vez e sem se ver. */
    void ink(const Way& w, uint32_t c, float width, const char* brush = "") {
        S.tool = app::Tool::Pen; S.color = c; S.width = width; S.brush = brush;
        t += 400;
        for (size_t i = 0; i < w.size(); ++i) { auto q = scr(w[i][0], w[i][1]); t += 8; S.pointer(i == 0 ? app::Down : app::Move, 1, q[0], q[1], 1.f, t); }
        auto z = scr(w.back()[0], w.back()[1]); t += 8; S.pointer(app::Up, 1, z[0], z[1], 1.f, t);
    }
    void pour(float x, float y, uint32_t c) { S.color = c; auto q = scr(x, y); S.bucketAt(q[0], q[1]); }
    void fresh(int w, int h, int fps, bool puppet = false, const std::map<std::string, std::string>& extra = {}) {
        if (S.isOpen()) S.close();
        static int n = 0;
        const std::string dir = root + "/p" + std::to_string(++n);
        std::filesystem::create_directories(dir);
        S.create(dir + "/projeto.studio", w, h, fps, extra, puppet);
        S.snapShapes = false; S.smoothing = 0.3f; S.taper = 0.f; S.stabilizer = 0.f; S.onion = false;
        U.fit(S); tick(33); U.fit(S); tick(400);
    }
    /** A cor do papel: o cenário cheio dela. Fica-se na camada de cima. */
    void paper(uint32_t c) { S.setLayer(0); pour(S.sheetW() * 0.5f, S.sheetH() * 0.5f, c); S.setLayer(1); tick(33); }
};

static Way ring(float cx, float cy, float rx, float ry, int n = 64, float a0 = -PI / 2, float a1 = 1.5f * PI) {
    Way w;
    for (int i = 0; i <= n; ++i) { const float a = mix(a0, a1, i / float(n)); w.push_back({cx + rx * std::cos(a), cy + ry * std::sin(a)}); }
    return w;
}
static Way line(std::initializer_list<std::array<float, 2>> p, int each = 10) {
    const std::vector<std::array<float, 2>> q(p);
    Way w;
    for (size_t k = 0; k + 1 < q.size(); ++k) for (int i = 0; i < each; ++i) { const float u = i / float(each); w.push_back({mix(q[k][0], q[k + 1][0], u), mix(q[k][1], q[k + 1][1], u)}); }
    w.push_back(q.back());
    return w;
}

#include "grava_ossos.inc"
#include "grava_malha.inc"
#include "grava_camara.inc"
#include "grava_video.inc"
#include "grava_voz.inc"
#include "grava_gif.inc"

int main(int argc, char** argv) {
    if (argc < 3) { std::printf("grava <pasta> <letras.ttf> [só uma] [cheio]\n"); return 1; }
    lang::state().chosen = 0;
    const std::string root = "/tmp/montra_" + std::to_string(::getpid());
    std::filesystem::create_directories(root);
    proOn(root);
    {
        Recorder R;
        R.out = argv[1]; R.root = root;
        if (argc > 3) R.only = argv[3];
        R.full = argc > 4 && std::string(argv[4]) == "cheio";
        R.U.loadFont(argv[2]);
        R.U.density = 2.f; R.S.dp = 2.f;
        R.S.setViewport(W, H); R.U.layout(W, H);
        R.desk = std::make_unique<desk::Desk>(root, R.S, R.U);
        ossos(R);
        malha(R);
        camara(R);
        video(R);
        voz(R);
        transparent(R);
        if (R.S.isOpen()) R.S.close();
    }
    std::filesystem::remove_all(root);
}
