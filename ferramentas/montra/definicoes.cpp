// As Definições novas a funcionar, no computador: os grupos, a língua, a Conta (entrar pelo email, quem entrou, a pergunta antes de apagar).
// De app/src/main/cpp:  g++ -std=c++17 -O2 -pthread -I. -Itests ../../../../ferramentas/montra/definicoes.cpp -o /tmp/definicoes
//                       MONTRA=$(realpath ../assets/montra) /tmp/definicoes <pasta> Roboto-Regular.ttf
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <unistd.h>

#include "ffmpeg_clip.hpp"
#include "seal_cases.hpp"
#include "studio_home.hpp"
using namespace studio;

static constexpr int W = 1640, H = 720;

int main(int argc, char** argv) {
    if (argc < 3) { std::printf("definicoes <pasta> <letras.ttf>\n"); return 1; }
    const std::string out = argv[1];
    ffclip::fromEnvironment();
    lang::state().chosen = 0;
    font::Font font;
    if (!font.load(argv[2])) return 2;
    char dir[] = "/tmp/definicoes-XXXXXX";
    if (!::mkdtemp(dir)) return 3;
    pro::Account k;
    k.send = [](const std::string& url, const std::string* body, const pro::Heads&) -> pro::Reply {
        std::this_thread::sleep_for(std::chrono::milliseconds(600));
        if (url.find("grant_type=password") != std::string::npos) {
            if (!body || body->find("uma senha boa") == std::string::npos) return {400, "{\"error_code\":\"invalid_credentials\"}", ""};
            return {200, "{\"access_token\":\"A\",\"refresh_token\":\"R\",\"expires_in\":3600,\"user\":{\"id\":\"" + std::string(cases::kUser) + "\",\"email\":\"ana@exemplo.com\"}}", ""};
        }
        if (url.find("/functions/v1/conta") != std::string::npos) return {200, "{\"pro\":false}", ""};
        return {404, "{}", ""};
    };
    k.device = cases::kPhone;
    k.key = cases::kTestKey;
    k.base = "https://contas.teste";
    k.open(std::string(dir) + "/conta.txt");
    shelf::Shelf shelf(std::string(dir) + "/projetos");
    home::Home h(shelf, font);
    h.density = 2.f;
    h.pro().account = &k;
    h.pro().outside = [](const std::string&) {};
    h.layout(W, H);
    std::vector<uint8_t> px(static_cast<size_t>(W) * H * 4);
    const auto t0 = std::chrono::steady_clock::now();
    const auto now = [&] { return 1000 + std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count(); };
    float fx = -99, fy = -99, press = 0;
    FILE* pipe = popen(("ffmpeg -loglevel error -y -f rawvideo -pix_fmt rgba -s 1640x720 -r 30 -i - -c:v libx264 -preset slow -crf 20 -pix_fmt yuv420p -movflags +faststart " + out + "/definicoes.mp4").c_str(), "w");
    ui::MaskCache masks;
    const auto paint = [&] {
        h.draw(px.data(), W * 4);
        if (fx > -50) {
            ui::Painter g(px.data(), W * 4, W, H, &masks);
            g.circle(fx, fy, 26 - 5 * press, 0x505B86FF);
            g.circle(fx, fy, 15 - 2 * press, press > 0 ? 0xE05B86FF : 0x905B86FF);
            g.border(ui::Box{fx - 16, fy - 16, 32, 32}, 16, 2.5f, 0xFFFFFFFF);
        }
    };
    auto next = t0;
    const auto frames = [&](int n) {
        for (int i = 0; i < n; ++i) {
            next += std::chrono::milliseconds(33);
            const int64_t t = now();
            k.tick();
            if (const pro::News e = k.take(); e != pro::News::None) h.told(e, t);
            h.tick(t);
            paint();
            std::fwrite(px.data(), 1, px.size(), pipe);
            std::this_thread::sleep_until(next);
        }
    };
    const auto keep = [&](const std::string& name) {
        paint();
        if (FILE* f = std::fopen((out + "/" + name + ".ppm").c_str(), "wb")) { std::fprintf(f, "P6 %d %d 255\n", W, H); for (size_t i = 0; i < px.size(); i += 4) std::fwrite(&px[i], 1, 3, f); std::fclose(f); }
    };
    const auto tapAt = [&](const ui::Box& z, int holdMs = 0) {
        if (z.w <= 0) { std::printf("sem botão\n"); return; }
        const float x = z.x + z.w * 0.5f, y = z.y + z.h * 0.5f, x0 = fx < -50 ? x + 80 : fx, y0 = fy < -50 ? y + 160 : fy;
        for (int j = 1; j <= 12; ++j) { const float u = j / 12.f, e = u * u * (3 - 2 * u); fx = x0 + (x - x0) * e; fy = y0 + (y - y0) * e; frames(1); }
        press = 1; h.touch(app::Down, 1, x, y, now()); frames(4 + holdMs / 33); h.touch(app::Up, 1, x, y, now()); press = 0; frames(2);
    };
    using B = settings::Btn;
    const auto part = [&](settings::Part p) { return h.options().boxOf(B::Part, static_cast<int>(p)); };
    const auto write = [&](const std::string& s) { for (size_t i = 1; i <= s.size(); ++i) { h.typing()->receive(s.substr(0, i), i, false); frames(2); } };
    frames(20);
    tapAt(h.boxOf(home::Btn::Settings)); frames(30);
    keep("definicoes-interface");
    tapAt(part(settings::Part::Tongue)); frames(25);
    keep("definicoes-lingua");
    tapAt(part(settings::Part::Cloud)); frames(25);
    keep("definicoes-nuvem");
    tapAt(part(settings::Part::Account)); frames(25);
    keep("definicoes-conta");
    tapAt(h.options().boxOf(B::Mail)); fx = fy = -99; frames(25);
    tapAt(h.pro().boxOf(counter::Act::Email)); write("ana@exemplo.com"); h.endTyping(); frames(10);
    tapAt(h.pro().boxOf(counter::Act::Password)); write("uma senha boa"); h.endTyping(); fx = fy = -99;
    for (int i = 0; i < 120 && h.page() != home::Page::Settings; ++i) frames(1);
    frames(30);
    keep("definicoes-conta-dentro");
    tapAt(h.options().boxOf(B::Erase)); frames(25);
    keep("definicoes-apagar");
    tapAt(h.options().boxOf(B::Sure), 900); frames(10);
    tapAt(h.options().boxOf(B::Keep)); fx = fy = -99; frames(40);
    pclose(pipe);
}
