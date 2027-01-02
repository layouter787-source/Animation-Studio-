// O ecrã de quem tem o Pro, no computador: a chegada (a festa quando o Pro acabou de ficar ativo), o ecrã em repouso e "Gerir plano" aberto.
// De app/src/main/cpp:  g++ -std=c++17 -O2 -pthread -I. -Itests ../../../../ferramentas/montra/tenho.cpp -o /tmp/tenho
//                       MONTRA=$(realpath ../assets/montra) /tmp/tenho <pasta> Roboto-Regular.ttf <mensal|anual|vitalicio> [pt|en|es] [video]
// A autorização de cada plano assina-se com a chave de testes (tests/seal_cases.py); a app a sério só aceita a do servidor.
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <thread>

#include "ffmpeg_clip.hpp"
#include "pro_on.hpp"
#include "studio_counter.hpp"
using namespace studio;

static constexpr int W = 1640, H = 720;

struct Glass : counter::Browser {
    View v;
    void open(const std::string& url, const ui::Box&, uint32_t, bool) override { v.on = true; v.url = url; }
    void place(const ui::Box&) override {}
    void shut() override { v = {}; }
    void back() override {}
    void reload() override {}
    View look() override { return v; }
};

int main(int argc, char** argv) {
    if (argc < 4) { std::printf("tenho <pasta> <letras.ttf> <plano> [língua] [video]\n"); return 1; }
    const std::string out = argv[1], kind = argv[3], tongue = argc > 4 ? argv[4] : "pt";
    const bool video = argc > 5 && std::strcmp(argv[5], "video") == 0;
    ffclip::fromEnvironment();
    lang::state().chosen = tongue == "en" ? 1 : tongue == "es" ? 2 : 0;
    // a conta: a autorização do plano pedido, feita com a chave de testes
    const std::string root = "/tmp/tenho-" + kind;
    std::filesystem::create_directories(root);
    std::string pass;
    {
        const std::string cmd = "python3 -c \"import sys; sys.path.insert(0, 'tests'); import seal_cases as s; print(s.make(s.test, {'v': 1, 'u': s.U, 'd': s.D, 'k': '" + kind + "', 't': 1700000000, 'e': 4102444800}))\"";
        if (FILE* p = popen(cmd.c_str(), "r")) { char b[2048] = {}; if (std::fgets(b, sizeof b, p)) pass = b; pclose(p); }
        while (!pass.empty() && (pass.back() == '\n' || pass.back() == '\r')) pass.pop_back();
    }
    if (pass.empty()) { std::printf("sem autorização\n"); return 3; }
    pro::Account::defaults().key = cases::kTestKey;
    pro::Account::defaults().device = cases::kPhone;
    if (std::FILE* f = std::fopen((root + "/conta.txt").c_str(), "wb")) {
        std::fprintf(f, "user %s\nemail pessoa@exemplo.com\naccess A\nrefresh R\npass %s\n", cases::kUser, pass.c_str());
        std::fclose(f);
    }
    pro::Account account;
    account.open(root + "/conta.txt");
    std::printf("plano %s, Pro %d\n", account.kind().c_str(), pro::on() ? 1 : 0);

    float density = 2.f;
    font::Font font;
    if (!font.load(argv[2])) return 2;
    Glass glass;
    counter::Counter c(density, font);
    c.browser = &glass;
    c.account = &account;
    c.outside = [](const std::string&) {};
    c.layout(W, H);
    std::vector<uint8_t> px(static_cast<size_t>(W) * H * 4);
    ui::MaskCache masks;
    const auto t0 = std::chrono::steady_clock::now();
    const auto now = [&] { return 1000 + std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count(); };
    float fx = -99, fy = -99, press = 0;
    FILE* pipe = video ? popen(("ffmpeg -loglevel error -y -f rawvideo -pix_fmt rgba -s 1640x720 -r 30 -i - -c:v libx264 -preset slow -crf 20 -pix_fmt yuv420p -movflags +faststart " + out + "/tens-o-pro-" + kind + ".mp4").c_str(), "w") : nullptr;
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
    const auto frames = [&](int n) {
        for (int i = 0; i < n; ++i) {
            const auto due = t0 + std::chrono::milliseconds(static_cast<int64_t>(now() - 1000) + 33);
            c.tick(now());
            paint();
            if (pipe) std::fwrite(px.data(), 1, px.size(), pipe);
            std::this_thread::sleep_until(due);
        }
    };
    const auto keep = [&](const std::string& name) {
        paint();
        const std::string file = out + "/" + name + "-" + kind + (tongue == "pt" ? "" : "-" + tongue) + ".ppm";
        if (FILE* f = std::fopen(file.c_str(), "wb")) { std::fprintf(f, "P6 %d %d 255\n", W, H); for (size_t i = 0; i < px.size(); i += 4) std::fwrite(&px[i], 1, 3, f); std::fclose(f); }
    };
    const auto tap = [&](counter::Act a, int i = 0) {
        const ui::Box z = c.boxOf(a, i);
        if (z.w <= 0) { std::printf("sem botão %d\n", static_cast<int>(a)); return; }
        const float x = z.x + z.w * 0.5f, y = z.y + z.h * 0.5f, x0 = fx < -50 ? x + 80 : fx, y0 = fy < -50 ? y + 160 : fy;
        for (int k = 1; k <= 12; ++k) { const float u = k / 12.f, e = u * u * (3 - 2 * u); fx = x0 + (x - x0) * e; fy = y0 + (y - y0) * e; frames(1); }
        press = 1; c.touch(0, 1, x, y); frames(4); c.touch(2, 1, x, y); press = 0; frames(2);
    };
    // a chegada: o Pro acabou de ficar ativo
    c.open(2);
    for (int i = 0; i < 40; ++i) { c.tick(now()); std::this_thread::sleep_for(std::chrono::milliseconds(50)); }
    c.told(pro::News::On);
    frames(30 * 1);
    keep("tens-festa");
    frames(30 * 5);  // em repouso: o visto respira, a luz passa no botão, as gravações andam
    keep("tens-o-pro");
    tap(counter::Act::Handle);
    frames(30 * 3);
    fx = fy = -99;
    frames(10);
    keep("gerir-plano");
    tap(counter::Act::Close);
    fx = fy = -99;
    frames(30 * 3);
    if (pipe) pclose(pipe);
}
