// O ecrã da Conta (Definições) como fica para cada caso: com e sem Pro, com e sem foto, um nome comprido, e nas três línguas.
// De app/src/main/cpp:  g++ -std=c++17 -O2 -pthread -I. -Itests ../../../../ferramentas/montra/conta.cpp -o /tmp/conta
//                       /tmp/conta <pasta> Roboto-Regular.ttf <plano|sem> <pt|en|es> <nome|-> <foto.jpg|->
// A autorização do plano assina-se com a chave de testes (tests/seal_cases.py); a foto abre-a o ffmpeg (no telemóvel é o Android).
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "seal_cases.hpp"
#include "studio_home.hpp"
using namespace studio;

static constexpr int W = 1640, H = 720;
static std::string gRoot;

static bool ffopen(const uint8_t* data, size_t n, png::Image* img) {
    const std::string f = gRoot + "/aberta.jpg";
    if (FILE* o = std::fopen(f.c_str(), "wb")) { std::fwrite(data, 1, n, o); std::fclose(o); } else return false;
    int w = 0, h = 0;
    FILE* p = popen(("ffprobe -v error -select_streams v:0 -show_entries stream=width,height -of csv=p=0 " + f).c_str(), "r");
    if (!p || std::fscanf(p, "%d,%d", &w, &h) != 2) { if (p) pclose(p); return false; }
    pclose(p);
    p = popen(("ffmpeg -loglevel error -i " + f + " -frames:v 1 -f rawvideo -pix_fmt rgba -").c_str(), "r");
    if (!p) return false;
    img->w = w; img->h = h; img->rgba.assign(static_cast<size_t>(w) * h * 4, 0);
    const size_t got = std::fread(img->rgba.data(), 1, img->rgba.size(), p);
    pclose(p);
    return got == img->rgba.size();
}

int main(int argc, char** argv) {
    if (argc == 4 && std::string(argv[3]) == "icone") {  // o ícone do plano, grande e em tamanhos reais
        const int w = 960, hh = 380;
        std::vector<uint8_t> px(static_cast<size_t>(w) * hh * 4);
        ui::MaskCache masks;
        ui::Painter g(px.data(), w * 4, w, hh, &masks);
        g.rrect(ui::Box{0, 0, float(w), float(hh)}, 0, ui::theme::kBar);
        g.rrect(ui::Box{24, 24, 332, 332}, 24, ui::theme::kCell);
        g.icon(settings::Settings::kCrown, ui::Box{40, 40, 300, 300}, 300, ui::theme::kInk);
        float x = 420;
        for (const float size : {21.f * 2, 32.f * 2, 48.f * 2, 96.f * 2}) {  // a 2 dp por píxel, como no telemóvel de teste
            g.icon(settings::Settings::kCrown, ui::Box{x, 190 - size * 0.5f, size, size}, size, ui::theme::kInk);
            x += size + 36;
        }
        const std::string file = std::string(argv[1]) + "/icone.ppm";
        if (FILE* f = std::fopen(file.c_str(), "wb")) { std::fprintf(f, "P6 %d %d 255\n", w, hh); for (size_t i = 0; i < px.size(); i += 4) std::fwrite(&px[i], 1, 3, f); std::fclose(f); }
        return 0;
    }
    if (argc < 7) { std::printf("conta <pasta> <letras.ttf> <plano|sem> <pt|en|es> <nome|-> <foto.jpg|->\n"); return 1; }
    const std::string out = argv[1], kind = argv[3], tongue = argv[4], name = argv[5], face = argv[6];
    lang::state().chosen = tongue == "en" ? 1 : tongue == "es" ? 2 : 0;
    gRoot = "/tmp/conta-ecra-" + kind + "-" + tongue + (face == "-" ? "" : "-foto");
    std::filesystem::remove_all(gRoot);
    std::filesystem::create_directories(gRoot);
    photo::others() = ffopen;
    std::string pass;
    if (kind != "sem") {
        const std::string cmd = "python3 -c \"import sys; sys.path.insert(0, 'tests'); import seal_cases as s; print(s.make(s.test, {'v': 1, 'u': s.U, 'd': s.D, 'k': '" + kind + "', 't': 1700000000, 'e': 4102444800}))\"";
        if (FILE* p = popen(cmd.c_str(), "r")) { char b[2048] = {}; if (std::fgets(b, sizeof b, p)) pass = b; pclose(p); }
        while (!pass.empty() && (pass.back() == '\n' || pass.back() == '\r')) pass.pop_back();
        if (pass.empty()) { std::printf("sem autorização\n"); return 3; }
    }
    pro::Account::defaults().key = cases::kTestKey;
    pro::Account::defaults().device = cases::kPhone;
    if (std::FILE* f = std::fopen((gRoot + "/conta.txt").c_str(), "wb")) {
        std::fprintf(f, "user %s\nemail %s\naccess A\nrefresh R\n", cases::kUser, name.size() > 20 ? "maria.fernanda.oliveira@exemplo.com" : "ana@exemplo.com");
        if (!pass.empty()) std::fprintf(f, "pass %s\n", pass.c_str());
        if (name != "-") std::fprintf(f, "nome %s\n", pro::hexName(name).c_str());
        if (face != "-") std::fprintf(f, "foto v1\nretrato v1\n");
        std::fclose(f);
    }
    if (face != "-") std::filesystem::copy_file(face, gRoot + "/conta.txt.foto");
    pro::Account k;
    k.open(gRoot + "/conta.txt");
    font::Font font;
    if (!font.load(argv[2])) return 2;
    shelf::Shelf shelf(gRoot + "/projetos");
    home::Home h(shelf, font);
    h.density = 2.f;
    h.pro().account = &k;
    h.pro().outside = [](const std::string&) {};
    h.layout(W, H);
    std::vector<uint8_t> px(static_cast<size_t>(W) * H * 4);
    int64_t t = 1000;
    const auto tap = [&](const ui::Box& b) { h.touch(app::Down, 1, b.x + b.w * 0.5f, b.y + b.h * 0.5f, t); h.touch(app::Up, 1, b.x + b.w * 0.5f, b.y + b.h * 0.5f, t += 40); };
    const auto run = [&](int ms) { for (int i = 0; i < ms / 33; ++i) { h.tick(t += 33); h.draw(px.data(), W * 4); } };
    run(300);
    tap(h.boxOf(home::Btn::Settings)); run(600);
    {   // as definições abrem com a língua guardada: aqui manda a pedida, como se estivesse guardada
        settings::Choice c = h.options().choice();
        c.tongue = tongue == "en" ? 1 : tongue == "es" ? 2 : 0;
        h.options().open(c);
    }
    tap(h.options().boxOf(settings::Btn::Part, static_cast<int>(settings::Part::Account))); run(2200);
    h.draw(px.data(), W * 4);
    const std::string file = out + "/conta-" + kind + "-" + tongue + (face == "-" ? "" : "-foto") + (name.size() > 20 ? "-longo" : "") + ".ppm";
    if (FILE* f = std::fopen(file.c_str(), "wb")) { std::fprintf(f, "P6 %d %d 255\n", W, H); for (size_t i = 0; i < px.size(); i += 4) std::fwrite(&px[i], 1, 3, f); std::fclose(f); }
    std::printf("%s (plano %s)\n", file.c_str(), k.kind().c_str());
}
