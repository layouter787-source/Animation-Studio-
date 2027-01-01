// O entrar a funcionar, no computador: a escolha, o email, a senha errada (treme e diz porquê) e a certa (a roda e o visto). Um servidor a fingir.
// De app/src/main/cpp:  g++ -std=c++17 -O2 -pthread -I. -Itests ../../../../ferramentas/montra/entrar.cpp -o /tmp/entrar
//                       MONTRA=$(realpath ../assets/montra) /tmp/entrar <pasta> Roboto-Regular.ttf
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <unistd.h>

#include "ffmpeg_clip.hpp"
#include "seal_cases.hpp"
#include "studio_counter.hpp"
using namespace studio;
using counter::Act;

static constexpr int W = 1640, H = 720;

int main(int argc, char** argv) {
    if (argc < 3) { std::printf("entrar <pasta> <letras.ttf>\n"); return 1; }
    const std::string out = argv[1];
    ffclip::fromEnvironment();
    lang::state().chosen = 0;
    float density = 2.f;
    font::Font font;
    if (!font.load(argv[2])) return 2;
    char dir[] = "/tmp/entrar-XXXXXX";
    if (!::mkdtemp(dir)) return 3;
    pro::Account k;
    k.send = [](const std::string& url, const std::string* body, const pro::Heads&) -> pro::Reply {
        std::this_thread::sleep_for(std::chrono::milliseconds(700));  // a internet de um telemóvel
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
    struct Glass : counter::Browser {  // o navegador: aqui não abre nada
        View v;
        void open(const std::string& url, const ui::Box&, uint32_t, bool) override { v.on = true; v.url = url; }
        void place(const ui::Box&) override {}
        void shut() override { v = {}; }
        void back() override {}
        void reload() override {}
        View look() override { return v; }
    } glass;
    counter::Counter c(density, font);
    c.browser = &glass;
    c.account = &k;
    c.outside = [](const std::string&) {};
    c.layout(W, H);
    std::vector<uint8_t> px(static_cast<size_t>(W) * H * 4);
    ui::MaskCache masks;
    const auto t0 = std::chrono::steady_clock::now();
    const auto now = [&] { return 1000 + std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count(); };
    float fx = -99, fy = -99, press = 0;
    FILE* pipe = popen(("ffmpeg -loglevel error -y -f rawvideo -pix_fmt rgba -s 1640x720 -r 30 -i - -c:v libx264 -preset slow -crf 20 -pix_fmt yuv420p -movflags +faststart " + out + "/entrar.mp4").c_str(), "w");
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
    auto next = t0;
    const auto frames = [&](int n) {
        for (int i = 0; i < n; ++i) {
            next += std::chrono::milliseconds(33);
            c.tick(now());
            k.tick();
            if (const pro::News n = k.take(); n != pro::News::None) c.told(n);
            paint();
            std::fwrite(px.data(), 1, px.size(), pipe);
            std::this_thread::sleep_until(next);
        }
    };
    const auto keep = [&](const std::string& name) {
        paint();
        if (FILE* f = std::fopen((out + "/" + name + ".ppm").c_str(), "wb")) { std::fprintf(f, "P6 %d %d 255\n", W, H); for (size_t i = 0; i < px.size(); i += 4) std::fwrite(&px[i], 1, 3, f); std::fclose(f); }
    };
    const auto tap = [&](Act a, int i = 0) {
        const ui::Box z = c.boxOf(a, i);
        if (z.w <= 0) { std::printf("sem botão %d\n", static_cast<int>(a)); return; }
        const float x = z.x + z.w * 0.5f, y = z.y + z.h * 0.5f, x0 = fx < -50 ? x + 80 : fx, y0 = fy < -50 ? y + 160 : fy;
        for (int j = 1; j <= 12; ++j) { const float u = j / 12.f, e = u * u * (3 - 2 * u); fx = x0 + (x - x0) * e; fy = y0 + (y - y0) * e; frames(1); }
        press = 1; c.touch(0, 1, x, y); frames(4); c.touch(2, 1, x, y); press = 0; frames(2);
    };
    const auto write = [&](const std::string& s) {  // letra a letra, como o teclado do telemóvel
        for (size_t i = 1; i <= s.size(); ++i) { if ((s[i - 1] & 0xC0) == 0x80) continue; c.typing()->receive(s.substr(0, i), i, false); frames(3); }
    };
    c.open(0);
    frames(20);
    tap(Act::Login); fx = fy = -99; frames(40);
    keep("entrar-escolha");
    tap(Act::Mail); fx = fy = -99; frames(30);
    keep("entrar-email");
    tap(Act::Email); frames(8);
    write("ana@exemplo.com"); frames(10);
    keep("entrar-a-escrever");
    c.endTyping(); frames(12);
    tap(Act::Password); frames(8);
    write("senha errada"); frames(6);
    c.endTyping(); fx = fy = -99; frames(12);  // "Concluído" no teclado: segue sem tocar no botão
    keep("entrar-a-esperar");
    frames(40);
    keep("entrar-erro");
    frames(20);
    tap(Act::Password); frames(6);
    c.typing()->clear(); frames(2);
    write("uma senha boa"); frames(6);
    c.endTyping(); fx = fy = -99;
    for (int i = 0; i < 150 && k.working(); ++i) frames(1);
    frames(7);  // o visto a crescer
    keep("entrar-certo");
    frames(70);
    pclose(pipe);
}
