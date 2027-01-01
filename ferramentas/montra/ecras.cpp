// Os ecrãs do Pro com as gravações a tocar, no computador: imagens e um vídeo curto do ecrã, para ver antes de instalar.
// De app/src/main/cpp:  g++ -std=c++17 -O2 -pthread -I. -Itests ../../../../ferramentas/montra/ecras.cpp -o /tmp/ecras
//                       MONTRA=$(realpath ../assets/montra) /tmp/ecras <pasta> Roboto-Regular.ttf
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <string>
#include <thread>
#include <unistd.h>

#include "ffmpeg_clip.hpp"
#include "pro_on.hpp"
#include "studio_counter.hpp"
using namespace studio;

static constexpr int W = 1640, H = 720;

struct Glass : counter::Browser {  // o navegador: aqui não abre nada
    View v;
    void open(const std::string& url, const ui::Box&, uint32_t, bool) override { v.on = true; v.url = url; }
    void place(const ui::Box&) override {}
    void shut() override { v = {}; }
    void back() override {}
    void reload() override {}
    View look() override { return v; }
};

int main(int argc, char** argv) {
    if (argc < 3) { std::printf("ecras <pasta> <letras.ttf>\n"); return 1; }
    const std::string out = argv[1];
    ffclip::fromEnvironment();
    lang::state().chosen = 0;
    float density = 2.f;
    font::Font font;
    if (!font.load(argv[2])) return 2;
    Glass glass;
    counter::Counter c(density, font);
    c.browser = &glass;
    c.outside = [](const std::string&) {};
    c.layout(W, H);
    std::vector<uint8_t> px(static_cast<size_t>(W) * H * 4);
    ui::MaskCache masks;
    const auto t0 = std::chrono::steady_clock::now();
    const auto now = [&] { return 1000 + std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count(); };
    float fx = -99, fy = -99, press = 0;
    FILE* pipe = popen(("ffmpeg -loglevel error -y -f rawvideo -pix_fmt rgba -s 1640x720 -r 30 -i - -c:v libx264 -preset slow -crf 20 -pix_fmt yuv420p -movflags +faststart " + out + "/ecra-pro.mp4").c_str(), "w");
    const auto paint = [&] {
        ui::Painter g(px.data(), W * 4, W, H, &masks);
        g.rect(ui::Box{0, 0, static_cast<float>(W), static_cast<float>(H)}, ui::theme::kBack);
        c.draw(g);
        if (fx > -50) {
            g.circle(fx, fy, 26 - 5 * press, 0x505B86FF);
            g.circle(fx, fy, 15 - 2 * press, press > 0 ? 0xE05B86FF : 0x905B86FF);
            g.border(ui::Box{fx - 16, fy - 16, 32, 32}, 16, 2.5f, 0xFFFFFFFF);
        }
    };
    // o vídeo anda ao relógio de verdade: as gravações leem-se noutro fio, como no telemóvel
    const auto frames = [&](int n) {
        for (int i = 0; i < n; ++i) {
            const auto due = t0 + std::chrono::milliseconds(static_cast<int64_t>(now() - 1000) + 33);
            c.tick(now());
            paint();
            std::fwrite(px.data(), 1, px.size(), pipe);
            std::this_thread::sleep_until(due);
        }
    };
    const auto keep = [&](const std::string& name) {
        paint();
        if (FILE* f = std::fopen((out + "/" + name + ".ppm").c_str(), "wb")) { std::fprintf(f, "P6 %d %d 255\n", W, H); for (size_t i = 0; i < px.size(); i += 4) std::fwrite(&px[i], 1, 3, f); std::fclose(f); }
    };
    const auto tap = [&](counter::Act a, int i = 0) {
        const ui::Box z = c.boxOf(a, i);
        if (z.w <= 0) { std::printf("sem botão %d\n", static_cast<int>(a)); return; }
        const float x = z.x + z.w * 0.5f, y = z.y + z.h * 0.5f, x0 = fx < -50 ? x + 80 : fx, y0 = fy < -50 ? y + 160 : fy;
        for (int k = 1; k <= 12; ++k) { const float u = k / 12.f, e = u * u * (3 - 2 * u); fx = x0 + (x - x0) * e; fy = y0 + (y - y0) * e; frames(1); }
        press = 1; c.touch(0, 1, x, y); frames(4); c.touch(2, 1, x, y); press = 0; frames(2);
    };
    c.open(0);
    frames(5);
    // espera que a primeira gravação e as paradas estejam prontas, para a imagem
    for (int i = 0; i < 60; ++i) { c.tick(now()); paint(); std::this_thread::sleep_for(std::chrono::milliseconds(50)); }
    keep("pro-planos");
    frames(30 * 16);  // as gravações a passar sozinhas
    tap(counter::Act::Show, 3); frames(30 * 4);
    keep("pro-planos-3d");
    tap(counter::Act::Show, 4); frames(30 * 3);
    tap(counter::Act::Plan, 1); frames(30 * 2);  // a moldura salta para o mensal e o total rola
    keep("pro-mensal");
    tap(counter::Act::Plan, 0); frames(30 * 2);
    tap(counter::Act::Login); frames(30 * 3);
    fx = fy = -99;
    frames(30 * 2);
    keep("pro-entrar");
    tap(counter::Act::Mail); frames(30 * 3);
    fx = fy = -99; frames(10);
    keep("pro-email");
    tap(counter::Act::Join); fx = fy = -99; frames(30 * 3);
    keep("pro-criar");
    pclose(pipe);
    // tens o Pro
    proOn("/tmp");
    c.open(1);
    for (int i = 0; i < 80; ++i) { c.tick(now()); paint(); std::this_thread::sleep_for(std::chrono::milliseconds(50)); }
    keep("pro-tens");
}
