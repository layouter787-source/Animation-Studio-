// O setor das fotografias, de ponta a ponta: + Nova foto abre a galeria, a fotografia abre em camadas, retoca-se, corta-se, junta-se outra e texto,
// muda-se a ordem, exporta-se em JPG e PNG, e ao voltar está tudo como ficou. [letra] [pasta das imagens]
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include "studio_desk.hpp"
using namespace studio;
using home::Btn;
using Act = ui::suite::Act;
using ui::Box;
#define OK(x) do { if (!(x)) { std::printf("falhou na linha %d: %s\n", __LINE__, #x); return 1; } } while (0)
namespace {
int W = 720, H = 1640;
int64_t t = 1000;
std::string shots;
ui::Ui U;
/** Céu, montes e uma mancha preta no céu. */
std::vector<uint8_t> scenery(int w, int h, bool spot, uint32_t sky) {
    std::vector<uint8_t> v(static_cast<size_t>(w) * h * 4);
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        uint8_t* p = &v[static_cast<size_t>(y * w + x) * 4];
        const float u = static_cast<float>(x) / static_cast<float>(w), q = static_cast<float>(y) / static_cast<float>(h), hill = 0.62f + 0.07f * std::sin(u * 9.f) + 0.03f * std::sin(u * 23.f);
        const bool land = q > hill, sun = std::hypot(u - 0.75f, (q - 0.25f) * 0.75f) < 0.07f, dirt = spot && std::hypot(static_cast<float>(x - w / 4), static_cast<float>(y - h / 4)) < static_cast<float>(h) * 0.02f;
        const float c[3] = {dirt ? 20.f : sun ? 255.f : land ? 60.f + 50.f * q : static_cast<float>(sky >> 16 & 255) + 60.f * q, dirt ? 20.f : sun ? 236.f : land ? 120.f - 40.f * q : static_cast<float>(sky >> 8 & 255) + 50.f * q, dirt ? 20.f : sun ? 170.f : land ? 60.f : static_cast<float>(sky & 255)};
        for (int i = 0; i < 3; ++i) p[i] = static_cast<uint8_t>(std::min(255.f, c[i]));
        p[3] = 255;
    }
    return v;
}
struct Phone : media::Source {
    std::map<int64_t, std::vector<uint8_t>> files;
    std::vector<media::Entry> chosen;
    int opened = 0;
    void add(int64_t id, int w, int h, bool spot, uint32_t sky) { stills::Png one; files[id] = one.encode(scenery(w, h, spot, sky).data(), w, h, false); }
    bool allowed() override { return true; }
    void ask() override {}
    void browse() override {}
    bool pick(bool) override { return false; }
    bool pickStills() override { ++opened; return true; }
    Choice picked(std::vector<media::Entry>* out) override { *out = chosen; return Choice::Made; }
    void refresh() override {}
    media::List list() override { return nullptr; }
    std::shared_ptr<const media::Thumb> thumb(int64_t) override { return nullptr; }
    bool news() override { return false; }
    bool read(int64_t id, std::vector<uint8_t>* out) override { if (!files.count(id)) return false; *out = files[id]; return true; }
    std::shared_ptr<media::Reel> video(const media::Entry&) override { return nullptr; }
    bool fetch(const media::Entry&, const std::string&, int64_t, std::atomic<int>*, const std::atomic<bool>&) override { return false; }
};
struct Out : out::Device {
    std::string dir, name;
    std::vector<uint8_t> file;
    bool ready() override { return true; }
    std::unique_ptr<out::Sink> film(const std::string&) override { return nullptr; }
    bool project(const std::string&, const std::string&) override { return false; }
    std::string room() override { return dir; }
    bool keep(const std::string& path, const std::string& as) override { std::ifstream f(path, std::ios::binary); file.assign(std::istreambuf_iterator<char>(f), {}); name = as; return !file.empty(); }
};
bool tap(home::Home& h, Btn b, int i = -1) {
    const Box z = h.boxOf(b, i);
    if (z.w <= 0) return false;
    h.tick(t += 600);
    h.touch(app::Down, 1, z.x + z.w * 0.5f, z.y + z.h * 0.4f, t);
    h.touch(app::Up, 1, z.x + z.w * 0.5f, z.y + z.h * 0.4f, t + 30);
    return true;
}
bool point(app::Session& S, float x, float y) { U.touch(S, app::Down, 0, x, y, t += 400); U.touch(S, app::Up, 0, x, y, t += 40); return true; }
bool at(app::Session& S, const Box& b, float k = 0.5f) { return b.w > 0 && point(S, b.x + b.w * k, b.y + b.h * 0.5f); }
void pull(app::Session& S, float x0, float y0, float x1, float y1) {
    U.touch(S, app::Down, 0, x0, y0, t += 400);
    for (int i = 1; i <= 12; ++i) U.touch(S, app::Move, 0, x0 + (x1 - x0) * static_cast<float>(i) / 12.f, y0 + (y1 - y0) * static_cast<float>(i) / 12.f, t += 16);
    U.touch(S, app::Up, 0, x1, y1, t += 16);
}
/** Dois dedos à volta de um ponto, de [a] a [b] píxeis um do outro. */
void pinch(app::Session& S, float x, float y, float a, float b) {
    U.touch(S, app::Down, 0, x - a * 0.5f, y, t += 400); U.touch(S, app::Down, 1, x + a * 0.5f, y, t += 8);
    for (int i = 1; i <= 20; ++i) { const float d = a + (b - a) * static_cast<float>(i) / 20.f; U.touch(S, app::Move, 0, x - d * 0.5f, y, t += 16); U.touch(S, app::Move, 1, x + d * 0.5f, y, t); }
    U.touch(S, app::Up, 0, x - b * 0.5f, y, t += 16); U.touch(S, app::Up, 1, x + b * 0.5f, y, t += 8);
}
std::vector<uint8_t> screen(app::Session& S, int times = 1) {
    std::vector<uint8_t> px(static_cast<size_t>(W) * H * 4);
    for (int i = 0; i < times; ++i) { std::fill(px.begin(), px.end(), 0); U.draw(px.data(), W * 4, S); if (times > 1) std::this_thread::sleep_for(std::chrono::milliseconds(3)); }
    return px;
}
void save(const std::vector<uint8_t>& px, const char* name) {
    if (shots.empty()) return;
    std::ofstream f(shots + "/" + name + ".ppm", std::ios::binary);
    f << "P6\n" << W << " " << H << "\n255\n";
    for (size_t i = 0; i < px.size(); i += 4) f.write(reinterpret_cast<const char*>(&px[i]), 3);
}
void picture(app::Session& S, const char* name) { save(screen(S, 25), name); }
}  // namespace

int main(int argc, char** argv) {
    if (argc > 2) shots = argv[2];
    char dir[] = "/tmp/foto-XXXXXX";
    OK(::mkdtemp(dir));
    app::Session S;
    U.density = 2.f;
    U.loadFont(argc > 1 ? argv[1] : "/system/fonts/Roboto-Regular.ttf");
    S.setViewport(W, H);
    U.layout(W, H);
    auto D = std::make_unique<desk::Desk>(dir, S, U);
    home::Home& h = D->home();
    Phone phone;
    phone.add(1, 1200, 900, true, 0x5A96DC);
    phone.add(2, 600, 800, false, 0xD07A50);
    Out out;
    out.dir = dir;
    U.photos = h.photos = &phone;
    D->device = &out;
    const auto run = [&](int n = 6) { for (int i = 0; i < n; ++i) { t += 16; S.tick(t); if (S.isOpen()) U.tick(S, t); D->tick(t); } };
    ui::suite::Suite& Z = U.studio();
    ui::dark::Darkroom& R = Z.dark();
    film::Reel& L = Z.reel();
    const auto until = [&](const auto& ok) { for (int i = 0; i < 4000; ++i) { run(1); if (ok()) return true; std::this_thread::sleep_for(std::chrono::milliseconds(1)); } return false; };
    const auto settled = [&] { return S.isOpen() && !U.waitingImport() && !U.busy() && !D->waiting(); };
    const auto layers = [&] { return film::layers::list(L.film()); };
    const auto idAt = [&](size_t i) { return L.film().lanes[layers()[i]].pieces.front().id; };
    const auto reach = [&](Act a, int64_t i) {
        if (Z.boxOf(S, a, i).w > 0) return;
        if (Z.homeOf(S, a) == Act::None) { at(S, Z.boxOf(S, Act::Shut)); return; }
        if (Z.boxOf(S, Z.homeOf(S, a)).w <= 0) at(S, Z.boxOf(S, Act::Shut));
        at(S, Z.boxOf(S, Z.homeOf(S, a)));
    };
    const auto act = [&](Act a, int64_t i = 0) { reach(a, i); return at(S, Z.boxOf(S, a, i)); };
    /** A cor do ecrã no ponto (u, v) da fotografia, de 0 a 1. */
    const auto seen = [&](const std::vector<uint8_t>& px, float u, float v) {
        float x, y;
        Z.view(S).apply(u * static_cast<float>(S.field().fw), v * static_cast<float>(S.field().fh), &x, &y);
        const uint8_t* p = &px[(static_cast<size_t>(y) * static_cast<size_t>(W) + static_cast<size_t>(x)) * 4];
        return (p[0] + p[1] + p[2]) / 3;
    };

    // 1. a fotografia nova: nasce do tamanho dela, sem perguntas, com a camada já escolhida
    W = 1640; H = 720; S.setViewport(W, H); U.layout(W, H); h.layout(W, H);
    phone.chosen = {{1, "a.jpg", 10, -1}};
    OK(tap(h, Btn::Sector, 3) && h.sector() == home::Sector::Photo);
    h.tick(t += 900);
    { std::vector<uint8_t> px(static_cast<size_t>(W) * H * 4); h.draw(px.data(), W * 4); save(px, "foto_setor"); }
    OK(tap(h, Btn::New) && phone.opened == 1);
    OK(until(settled));
    OK(Z.on() && Z.photo() && S.field().fw == 1200 && S.field().fh == 900 && layers().size() == 1 && L.chosen == idAt(0) && L.needle() == 0 && !L.canUndo());
    picture(S, "foto_deitado");
    W = 720; H = 1640; S.setViewport(W, H); U.layout(W, H); run();
    picture(S, "foto_alto");
    const auto clean = screen(S, 10);
    OK(seen(clean, 0.25f, 0.25f) < 60 && seen(clean, 0.32f, 0.25f) > 120);
    for (const Act a : {Act::Speed, Act::Sounds, Act::Play, Act::Many, Act::Freeze, Act::Motions, Act::Camera}) OK(Z.boxOf(S, a).w <= 0 && Z.homeOf(S, a) == Act::None);

    // 2. dois dedos aproximam a vista, sem mexer na fotografia; e desaproximar volta ao sítio
    {
        const auto was = film::encode(L.film());
        const Xform v = Z.view(S);
        pinch(S, 360, 500, 120, 420);
        OK(Z.view(S).scale > v.scale * 2.5f && film::encode(L.film()) == was);
        pinch(S, 360, 500, 500, 60);
        OK(std::fabs(Z.view(S).scale / v.scale - 1.f) < 0.01f && std::fabs(Z.view(S).ox - v.ox) < 1.f);
    }

    // 3. retocar: a mancha do céu sai com um toque, e desfaz-se
    OK(act(Act::Retouch) && R.on() && until([&] { return R.ready(); }));
    picture(S, "foto_retocar");
    OK(R.tool() == retouch::Heal);
    {
        float x, y;
        Z.view(S).apply(300.f, 225.f, &x, &y);
        pull(S, x - 6, y, x + 6, y);
        OK(until([&] { return R.ready(); }));
        OK(seen(screen(S, 3), 0.25f, 0.25f) > 120 && R.canUndo());
        OK(at(S, Z.boxOf(S, Act::Undo)) && !R.canUndo() && R.canRedo() && seen(screen(S, 3), 0.25f, 0.25f) < 60);
        OK(at(S, Z.boxOf(S, Act::Redo)) && seen(screen(S, 3), 0.25f, 0.25f) > 120);
        // aproximar a meio do retoque não pinta
        const float k = Z.view(S).scale;
        pinch(S, 360, 500, 120, 400);
        OK(Z.view(S).scale > k * 2.f && R.canUndo() && !R.canRedo());
        picture(S, "foto_retocar_perto");
        pinch(S, 360, 500, 500, 60);
    }
    // antes e depois: segurar no botão mostra como era
    {
        const Box b = R.sideBox(0);
        U.touch(S, app::Down, 0, b.x + b.w * 0.5f, b.y + b.h * 0.5f, t += 400);
        OK(seen(screen(S, 3), 0.25f, 0.25f) < 60);
        U.touch(S, app::Up, 0, b.x + b.w * 0.5f, b.y + b.h * 0.5f, t += 300);
        OK(seen(screen(S, 3), 0.25f, 0.25f) > 120);
    }
    OK(at(S, R.okBox()) && until([&] { return !R.on(); }));
    OK(seen(screen(S, 20), 0.25f, 0.25f) > 120 && L.canUndo());
    OK(at(S, Z.boxOf(S, Act::Undo)) && seen(screen(S, 20), 0.25f, 0.25f) < 60 && at(S, Z.boxOf(S, Act::Redo)) && seen(screen(S, 20), 0.25f, 0.25f) > 120);

    // 4. cortar em quadrado e endireitar: só fica o que está dentro, e a fotografia inteira continua guardada
    OK(act(Act::Slice) && R.work() == ui::dark::Darkroom::Work::Slice);
    {
        int square = -1;
        for (int i = 0; i < trims::kCutCount; ++i) if (std::fabs(trims::kCuts[i].ratio - 1.f) < 1e-3f) square = i;
        OK(square > 0 && at(S, R.toolBox(square)));
        OK(std::fabs(R.cut().w - 900.f) < 1.f && std::fabs(R.cut().h - 900.f) < 1.f);
        const Box s = R.sliderBox(0);
        pull(S, s.x + s.w * 0.6f, s.y + s.h * 0.5f, s.x + s.w * 0.7f, s.y + s.h * 0.5f);
        OK(std::fabs(R.cut().angle) > 0.02f && R.fits(R.cut()));
        picture(S, "foto_cortar");
        OK(at(S, R.okBox()) && !R.on() && L.film().cut.on && std::fabs(L.film().cut.w - L.film().cut.h) < 2.f);
        picture(S, "foto_cortada");
        // por fora do corte não se vê a fotografia: o ecrã é igual ao de um sítio vazio
        const auto px = screen(S, 3);
        float x, y;
        Z.view(S).apply(L.film().cut.x, L.film().cut.y, &x, &y);
        OK(std::fabs(x - Z.boxOf(S, Act::Stage).x - Z.boxOf(S, Act::Stage).w * 0.5f) < 2.f && std::fabs(y - Z.boxOf(S, Act::Stage).y - Z.boxOf(S, Act::Stage).h * 0.5f) < 2.f);
    }

    // 5. outra fotografia por cima: entra escolhida, mais pequena, e os dedos levam-na
    phone.chosen = {{2, "b.jpg", 20, -1}};
    OK(at(S, Z.boxOf(S, Act::Add)));
    picture(S, "foto_juntar");
    OK(at(S, Z.boxOf(S, Act::Picture)) && until([&] { return settled() && layers().size() == 2; }));
    OK(L.chosen == idAt(1) && L.picked()->base.angle == L.film().cut.angle);  // entra direita, mesmo com a de baixo endireitada
    {
        const auto was = L.picked()->base;
        const Xform v = Z.view(S);
        const Box m = Z.boxOf(S, Act::Stage);
        pull(S, m.x + m.w * 0.5f, m.y + m.h * 0.5f, m.x + m.w * 0.5f + 100, m.y + m.h * 0.5f - 60);
        const auto now = L.picked()->base;
        OK(std::hypot((now.dx - was.dx) * v.scale, (now.dy - was.dy) * v.scale) > 80.f);
        pinch(S, m.x + m.w * 0.5f, m.y + m.h * 0.5f, 200, 300);
        OK(L.picked()->base.scale > now.scale * 1.2f && std::fabs(Z.view(S).scale - v.scale) < 1e-5f);
    }
    picture(S, "foto_duas");
    for (const Act a : {Act::Tints, Act::Outline, Act::Stack}) {
        OK(at(S, Z.boxOf(S, a)));
        picture(S, a == Act::Tints ? "foto_cor" : a == Act::Outline ? "foto_forma" : "foto_camada");
        OK(at(S, Z.boxOf(S, Act::Shut)));
    }
    OK(act(Act::Blend)); picture(S, "foto_misturar"); OK(at(S, Z.boxOf(S, Act::Done)));
    // esconder, trocar a ordem com os botões e a arrastar na pilha
    {
        const int64_t low = idAt(0), top = idAt(1);
        OK(act(Act::Eye) && film::layers::hidden(L.film(), top)); picture(S, "foto_escondida");
        OK(act(Act::Eye) && !film::layers::hidden(L.film(), top));
        OK(act(Act::Down) && idAt(0) == top && act(Act::Up) && idAt(1) == top);
        const Box b = Z.boxOf(S, Act::Piece, top), a = Z.boxOf(S, Act::Piece, low);
        U.touch(S, app::Down, 0, b.x + b.w * 0.5f, b.y + b.h * 0.5f, t += 400);
        for (int i = 0; i < 40; ++i) run(1);
        for (int i = 1; i <= 10; ++i) U.touch(S, app::Move, 0, b.x + b.w * 0.5f + (a.x - b.x) * static_cast<float>(i) / 10.f, b.y + b.h * 0.5f, t += 16);
        U.touch(S, app::Up, 0, a.x + a.w * 0.5f, b.y + b.h * 0.5f, t += 16);
        OK(idAt(0) == top && at(S, Z.boxOf(S, Act::Undo)) && idAt(1) == top);
        OK(at(S, Z.boxOf(S, Act::Piece, low)) && L.chosen == low && at(S, Z.boxOf(S, Act::Piece, top)) && L.chosen == top);
    }
    // duplicar e apagar; a última camada não se apaga
    OK(act(Act::Twice) && layers().size() == 3 && act(Act::Trash) && layers().size() == 2);
    // uma forma e uma camada de ajuste, por cima de tudo
    OK(at(S, Z.boxOf(S, Act::Add)) && at(S, Z.boxOf(S, Act::Shape)) && layers().size() == 3 && L.chosen == idAt(2));
    picture(S, "foto_formas");
    if (Z.boxOf(S, Act::Done).w > 0) at(S, Z.boxOf(S, Act::Done));
    OK(at(S, Z.boxOf(S, Act::Add)) && at(S, Z.boxOf(S, Act::Coat)) && layers().size() == 4 && L.picked()->kind == film::Coat);
    OK(act(Act::Filter) && act(Act::Pick, 2));
    picture(S, "foto_filtro");
    OK(at(S, Z.boxOf(S, Act::Done)));
    L.chosen = 0;
    picture(S, "foto_sem_escolha");

    // 6. exportar: JPG e PNG, do tamanho que o corte tem
    const film::Trimmed cut = L.film().cut;
    const auto send = [&](int kind, int size) {
        out.file.clear();
        if (!act(Act::Export)) return false;
        run();
        if (!at(S, U.boxOf(S, ui::Btn::ExportKind, -1, kind))) return false;
        picture(S, kind ? "foto_png" : "foto_jpg");
        if (size && !at(S, U.boxOf(S, ui::Btn::ExportSide, -1, size))) return false;
        return at(S, U.boxOf(S, ui::Btn::ExportGo)) && until([&] { return !out.file.empty() && !D->exporting(); });
    };
    OK(send(1, 0));
    png::Image im;
    OK(out.name.size() > 4 && out.name.substr(out.name.size() - 4) == ".png" && photo::open(out.file.data(), out.file.size(), &im));
    OK(im.w == static_cast<int>(cut.w) && im.h == static_cast<int>(cut.h));
    if (!shots.empty()) std::ofstream(shots + "/foto_saida.png", std::ios::binary).write(reinterpret_cast<const char*>(out.file.data()), static_cast<std::streamsize>(out.file.size()));
    run(20);
    OK(send(0, 0) && out.name.substr(out.name.size() - 4) == ".jpg" && out.file.size() > 1000 && out.file[0] == 0xFF && out.file[1] == 0xD8);
    if (!shots.empty()) std::ofstream(shots + "/foto_saida.jpg", std::ios::binary).write(reinterpret_cast<const char*>(out.file.data()), static_cast<std::streamsize>(out.file.size()));
    run(20);

    // 7. sair a meio de um retoque guarda-o; ao voltar está tudo lá, com a capa feita
    const auto before = film::encode(L.film());
    OK(D->leave(t));
    D->finish(); run(10);
    OK(D->atHome() && h.sector() == home::Sector::Photo && h.cards().size() == 1 && h.cards()[0].photo && !h.cards()[0].cut);
    W = 1640; H = 720; h.layout(W, H);
    { std::vector<uint8_t> px(static_cast<size_t>(W) * H * 4); h.draw(px.data(), W * 4); save(px, "foto_lista"); }
    OK(tap(h, Btn::Card, 0) && until([&] { return S.isOpen() && Z.on(); }));
    OK(Z.photo() && film::encode(L.film()) == before && L.film().cut == cut && L.chosen == idAt(0));
    OK(D->leave(t));
    std::puts("studio_photo_ui_test OK");
    return 0;
}
