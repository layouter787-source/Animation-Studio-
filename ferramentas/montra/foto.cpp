// O nome e a foto do perfil a funcionar, no computador: mudar o nome, escolher uma foto (aqui a galeria dá uma imagem de uma gravação da
// app), recortá-la em círculo com um e dois dedos, guardá-la, e tirá-la. O servidor é a fingir, com as mesmas regras do balde "perfis".
// De app/src/main/cpp:  g++ -std=c++17 -O2 -pthread -I. -Itests ../../../../ferramentas/montra/foto.cpp -o /tmp/foto
//                       MONTRA=$(realpath ../assets/montra) /tmp/foto <pasta> Roboto-Regular.ttf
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
static std::string gFolder;  // onde se escreve o JPEG para o ffmpeg o abrir

/** Uma imagem pelo ffmpeg (no telemóvel é o Android que abre os JPEG). */
static bool ffopen(const std::string& file, png::Image* img, int w = 0, int h = 0) {
    std::string size;
    if (w > 0) size = " -vf scale=" + std::to_string(w) + ":" + std::to_string(h);
    if (w <= 0) {  // a medida primeiro
        FILE* p = popen(("ffprobe -v error -select_streams v:0 -show_entries stream=width,height -of csv=p=0 " + file).c_str(), "r");
        if (!p || std::fscanf(p, "%d,%d", &w, &h) != 2) { if (p) pclose(p); return false; }
        pclose(p);
    }
    FILE* p = popen(("ffmpeg -loglevel error -i " + file + " -frames:v 1" + size + " -f rawvideo -pix_fmt rgba -").c_str(), "r");
    if (!p) return false;
    img->w = w; img->h = h; img->rgba.assign(static_cast<size_t>(w) * h * 4, 0);
    const size_t n = std::fread(img->rgba.data(), 1, img->rgba.size(), p);
    pclose(p);
    return n == img->rgba.size();
}

int main(int argc, char** argv) {
    if (argc < 3) { std::printf("foto <pasta> <letras.ttf>\n"); return 1; }
    const std::string out = argv[1];
    ffclip::fromEnvironment();
    lang::state().chosen = 0;
    font::Font font;
    if (!font.load(argv[2])) return 2;
    char dir[] = "/tmp/foto-XXXXXX";
    if (!::mkdtemp(dir)) return 3;
    gFolder = dir;
    photo::others() = [](const uint8_t* data, size_t n, png::Image* img) {
        const std::string f = gFolder + "/aberta.jpg";
        if (FILE* o = std::fopen(f.c_str(), "wb")) { std::fwrite(data, 1, n, o); std::fclose(o); } else return false;
        return ffopen(f, img);
    };
    // a imagem que a galeria daria: um frame da gravação da malha
    png::Image picked;
    const char* montra = std::getenv("MONTRA");
    if (!montra || !ffopen(std::string(montra) + "/malha.mp4", &picked, 800, 400)) { std::printf("sem imagem\n"); return 4; }
    // quem entrou: a Ana, com o Pro
    std::string face, meta = "{}";
    pro::Account k;
    k.send = [&](const std::string& url, const std::string* body, const pro::Heads& heads) -> pro::Reply {
        std::this_thread::sleep_for(std::chrono::milliseconds(350));
        std::string method = body ? "POST" : "GET";
        for (const auto& [n, v] : heads) if (n == ":method") method = v;
        if (url.find("/storage/v1/object/perfis/") != std::string::npos && method == "POST") { face = *body; return {200, "{}", ""}; }
        if (url.find("/storage/v1/object/authenticated/perfis/") != std::string::npos) return face.empty() ? pro::Reply{400, "{}", ""} : pro::Reply{200, face, ""};
        if (url.find("/storage/v1/object/perfis") != std::string::npos && method == "DELETE") { face.clear(); return {200, "[]", ""}; }
        if (url.find("/auth/v1/user") != std::string::npos) return {200, "{\"id\":\"" + std::string(cases::kUser) + "\"}", ""};
        if (url.find("/functions/v1/conta") != std::string::npos) return {200, "{\"pro\":false}", ""};
        return {404, "{}", ""};
    };
    k.device = cases::kPhone;
    k.key = cases::kTestKey;
    k.base = "https://contas.teste";
    k.clock = [] { return int64_t{1800000000}; };
    if (std::FILE* f = std::fopen((std::string(dir) + "/conta.txt").c_str(), "wb")) {
        std::fprintf(f, "user %s\nemail ana@exemplo.com\naccess A\nrefresh R\nuntil 1900000000\nchecked 1800000000\n", cases::kUser);
        std::fclose(f);
    }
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
    float fx = -99, fy = -99, gx = -99, gy = -99, press = 0;
    FILE* pipe = popen(("ffmpeg -loglevel error -y -f rawvideo -pix_fmt rgba -s 1640x720 -r 30 -i - -c:v libx264 -preset slow -crf 20 -pix_fmt yuv420p -movflags +faststart " + out + "/foto-do-perfil.mp4").c_str(), "w");
    ui::MaskCache masks;
    const auto dot = [&](ui::Painter& g, float x, float y) {
        g.circle(x, y, 26 - 5 * press, 0x505B86FF);
        g.circle(x, y, 15 - 2 * press, press > 0 ? 0xE05B86FF : 0x905B86FF);
        g.border(ui::Box{x - 16, y - 16, 32, 32}, 16, 2.5f, 0xFFFFFFFF);
    };
    const auto paint = [&] {
        h.draw(px.data(), W * 4);
        ui::Painter g(px.data(), W * 4, W, H, &masks);
        if (fx > -50) dot(g, fx, fy);
        if (gx > -50) dot(g, gx, gy);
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
    const auto tapAt = [&](const ui::Box& z, bool real = true) {
        if (z.w <= 0) { std::printf("sem botão\n"); return; }
        const float x = z.x + z.w * 0.5f, y = z.y + z.h * 0.5f, x0 = fx < -50 ? x + 80 : fx, y0 = fy < -50 ? y + 160 : fy;
        for (int j = 1; j <= 12; ++j) { const float u = j / 12.f, e = u * u * (3 - 2 * u); fx = x0 + (x - x0) * e; fy = y0 + (y - y0) * e; frames(1); }
        press = 1; if (real) h.touch(app::Down, 1, x, y, now()); frames(4); if (real) h.touch(app::Up, 1, x, y, now()); press = 0; frames(2);
    };
    using B = settings::Btn;
    const auto write = [&](const std::string& s) { for (size_t i = 1; i <= s.size(); ++i) { h.typing()->receive(s.substr(0, i), i, false); frames(2); } };
    frames(15);
    tapAt(h.boxOf(home::Btn::Settings)); frames(20);
    tapAt(h.options().boxOf(B::Part, static_cast<int>(settings::Part::Account))); frames(25);
    keep("perfil-antes");
    // o nome
    { const ui::Box c = h.options().boxOf(B::Name); tapAt(ui::Box{c.x + c.w * 0.5f, c.y, c.w * 0.3f, c.h}); }
    frames(15); write("Ana Sousa"); frames(10); h.endTyping(); fx = fy = -99; frames(110);
    // a foto: a roda com a máquina; a galeria do telemóvel abre por cima e dá esta imagem
    tapAt(h.options().boxOf(B::Face), false); frames(10);  // aqui não há galeria: entrega-se a imagem como ela entregaria
    h.options().crop(picked);
    fx = fy = -99; frames(30);
    keep("perfil-recortar");
    // dois dedos aproximam à volta da roda; um dedo acerta o lugar
    {
        const ui::Box r = avatar::Cropper::ring(h.options().cropBox(), h.density);
        const float cx = r.x + r.w * 0.5f, cy = r.y + r.h * 0.5f;
        float a = cx - 40, b = cx + 40;
        fx = a; fy = cy; gx = b; gy = cy; press = 1;
        h.touch(app::Down, 1, a, cy, now()); h.touch(app::Down, 2, b, cy, now()); frames(3);
        for (int j = 0; j < 30; ++j) { a -= 2.f; b += 2.f; fx = a; gx = b; h.touch(app::Move, 1, a, cy, now()); h.touch(app::Move, 2, b, cy, now()); frames(1); }
        h.touch(app::Up, 2, b, cy, now()); h.touch(app::Up, 1, a, cy, now()); press = 0; gx = gy = -99; frames(15);
        float x = cx + 60, y = cy + 60;
        fx = x; fy = y; press = 1; h.touch(app::Down, 1, x, y, now()); frames(3);
        for (int j = 0; j < 20; ++j) { y -= 1.5f; fy = y; h.touch(app::Move, 1, x, y, now()); frames(1); }
        h.touch(app::Up, 1, x, y, now()); press = 0; fx = fy = -99; frames(20);
    }
    keep("perfil-recortado");
    tapAt(h.options().boxOf(B::UseFace)); fx = fy = -99;
    for (int i = 0; i < 60 && !k.hasFace(); ++i) frames(1);
    frames(50);
    keep("perfil-com-foto");
    // com foto, a roda abre o menu: tirar a foto volta à inicial
    tapAt(h.options().boxOf(B::Face)); frames(25);
    keep("perfil-menu");
    tapAt(h.options().boxOf(B::Unface)); fx = fy = -99;
    for (int i = 0; i < 60 && k.hasFace(); ++i) frames(1);
    frames(50);
    keep("perfil-sem-foto");
    pclose(pipe);
}
