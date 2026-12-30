// O que é do Pro, para quem não o tem: cada entrada leva à montra dessa ferramenta e volta-se ao sítio onde se estava; o que já existe continua a
// abrir, a tocar e a exportar em vídeo; o resto da app não muda. Com o Pro, tudo abre. [letra] [pasta das imagens]
#include <cstdio>
#include <filesystem>
#include <fstream>
#include "pro_on.hpp"
#include "studio_desk.hpp"
using namespace studio;
using home::Btn;
#define OK(x) do { if (!(x)) { std::printf("falhou na linha %d: %s\n", __LINE__, #x); return 1; } } while (0)
namespace {
constexpr int W = 1640, H = 720;
int64_t t = 1000;
std::string shots;
app::Session S;
ui::Ui U;
std::unique_ptr<desk::Desk> D;
void run(int n = 8) { for (int i = 0; i < n; ++i) { t += 16; S.tick(t); if (S.isOpen()) U.tick(S, t); D->tick(t); } }
void ppm(const std::vector<uint8_t>& px, const char* name) {
    if (shots.empty()) return;
    std::ofstream f(shots + "/" + name + ".ppm", std::ios::binary);
    f << "P6\n" << W << " " << H << "\n255\n";
    for (size_t i = 0; i < px.size(); i += 4) f.write(reinterpret_cast<const char*>(&px[i]), 3);
}
void shot(const char* name) {
    std::vector<uint8_t> px(static_cast<size_t>(W) * H * 4, 128);
    if (D->atHome()) { D->home().tick(t += 900); D->home().draw(px.data(), W * 4); } else do U.draw(px.data(), W * 4, S); while (U.pending());
    ppm(px, name);
}
bool tap(Btn b, int i = -1) {
    home::Home& h = D->home();
    const ui::Box z = h.boxOf(b, i);
    if (z.w <= 0) return false;
    h.tick(t += 300);
    h.touch(app::Down, 1, z.x + z.w * 0.5f, z.y + z.h * 0.5f, t);
    h.touch(app::Up, 1, z.x + z.w * 0.5f, z.y + z.h * 0.5f, t + 30);
    return true;
}
bool press(ui::Btn b, int frame = -1) {
    const ui::Box z = U.boxOf(S, b, -1, frame);
    if (z.w <= 0) return false;
    U.touch(S, app::Down, 1, z.x + z.w * 0.5f, z.y + z.h * 0.5f, t += 500);
    U.touch(S, app::Up, 1, z.x + z.w * 0.5f, z.y + z.h * 0.5f, t += 30);
    return true;
}
/** Está-se na montra, a ver a ferramenta [f]? */
bool shown(int f) { run(); return D->atHome() && D->home().page() == home::Page::Pro && D->home().pro().showing() == f; }
}  // namespace

int main(int argc, char** argv) {
    if (argc > 2) shots = argv[2];
    char dir[] = "/tmp/lock-XXXXXX";
    OK(::mkdtemp(dir));
    const std::string root = dir;
    U.density = 2.f;
    U.loadFont(argc > 1 ? argv[1] : "/system/fonts/Roboto-Regular.ttf");
    S.setViewport(W, H);
    U.layout(W, H);
    D = std::make_unique<desk::Desk>(root, S, U);
    home::Home& h = D->home();
    h.layout(W, H);
    OK(!pro::on() && !pro::may());

    // na lista: uma cena 3D e um vídeo novos são do Pro, e volta-se ao mesmo setor
    for (const auto& [sector, f] : {std::pair<int, int>{1, pro::Solid}, {2, pro::Video}}) {
        OK(tap(Btn::Sector, sector));
        run(40);
        shot(sector == 1 ? "lock_3d" : "lock_video");
        if (sector == 1) for (int i = 0; learn::find(i); ++i) if (std::string(learn::find(i)->id) == "modelar") {
            OK(tap(Btn::Learn));
            shot("lock_licoes");
            OK(tap(Btn::Lesson, i));
            run();
            OK(D->making() && D->leave(t) && h.page() == home::Page::Learn && D->back(t) && h.page() == home::Page::Projects);
        }
        OK(tap(Btn::New) && shown(f));
        OK(D->back(t) && h.page() == home::Page::Projects && static_cast<int>(h.sector()) == sector && h.cards().empty());
    }
    OK(tap(Btn::Sector, 0));
    run(40);

    // as lições do Pro fazem-se todas sem ele, com a ferramenta a sério; fora da lição ela volta a estar fechada
    int tools = 0;
    OK(tap(Btn::Learn));
    for (int i = 0; learn::find(i); ++i) {
        const learn::Lesson& l = *learn::find(i);
        if (learn::toolOf(l) < 0) continue;
        ++tools;
        if (l.paper != learn::Paper::Puppet && l.paper != learn::Paper::Face) continue;
        home::Want w{home::Want::Learn, {}, {}, 0, 0, 0};
        w.lesson = i;
        h.ask(w);
        run();
        OK(S.isOpen() && pro::may() && !pro::on());
        if (l.paper == learn::Paper::Puppet) OK(S.moving() == app::Session::Moving::Bones);
        OK(D->leave(t) && !pro::may() && h.page() == home::Page::Learn);
    }
    OK(tools == 11 && D->back(t) && h.page() == home::Page::Projects);

    // um projeto novo: o modo Boneco é do Pro, e o que já se escolheu fica
    OK(tap(Btn::New) && tap(Btn::Format, 1));
    shot("lock_novo");
    OK(tap(Btn::Mode, 1) && shown(pro::Bones) && D->back(t) && h.page() == home::Page::New);
    OK(tap(Btn::Create));
    run();
    OK(S.isOpen() && !S.puppet());
    const std::string mine = D->current();

    // dentro do projeto: vai-se à montra, e ao sair volta-se ao mesmo projeto, ao mesmo frame e à mesma camada
    S.addFrame();
    S.addLayer();
    const int frame = S.frame(), layer = S.layer();
    const auto returns = [&] {
        OK(D->back(t) == true);
        run();
        OK(S.isOpen() && D->current() == mine && S.frame() == frame && S.layer() == layer && U.popup() == ui::Popup::None);
        return 0;
    };
    const auto open = [&](ui::Popup p) {
        if (p == ui::Popup::LayerMenu) return press(ui::Btn::More) && U.popup() == p;
        const ui::Box z = U.boxOf(S, ui::Btn::Layer, S.layer());
        U.touch(S, app::Down, 1, z.x + z.w * 0.4f, z.y + z.h * 0.5f, t += 500);
        U.touch(S, app::Up, 1, z.x + z.w * 0.4f, z.y + z.h * 0.5f, t += 30);
        return U.popup() == p;
    };
    for (const auto& [item, f] : {std::pair<int, int>{7, pro::Bones}, {8, pro::Mesh}}) {
        OK(open(ui::Popup::LayerProps));
        shot("lock_camada");
        OK(press(ui::Btn::Item, item) && shown(f) && returns() == 0);
    }
    shot("lock_volta");
    OK(open(ui::Popup::LayerMenu));
    shot("lock_menu");
    OK(press(ui::Btn::Item, 6) && shown(pro::Voice) && returns() == 0);
    // exportar: em vídeo e em imagens com papel é de toda a gente; em GIF e sem o papel, não
    U.askExport(S);
    OK(press(ui::Btn::ExportGo) && U.takeExport() == ui::Ui::Out::Film);
    U.askExport(S);
    OK(press(ui::Btn::ExportKind, 2));
    shot("lock_exportar");
    OK(press(ui::Btn::ExportGo) && U.takeExport() == ui::Ui::Out::Images);
    U.askExport(S);
    OK(press(ui::Btn::ExportClear) && press(ui::Btn::ExportGo) && U.takeExport() == ui::Ui::Out::None && shown(pro::Export) && returns() == 0);
    U.askExport(S);
    OK(press(ui::Btn::ExportKind, 1) && press(ui::Btn::ExportGo) && U.takeExport() == ui::Ui::Out::None && shown(pro::Export) && returns() == 0);
    // o movimento, a câmara e o Modo Studio continuam abertos a todos
    OK(open(ui::Popup::LayerProps));
    OK(press(ui::Btn::Item, 5) && S.moving() == app::Session::Moving::Layer && U.back(S));
    run();
    OK(!D->atHome());

    // quem compra a meio volta ao projeto e já pode
    OK(open(ui::Popup::LayerProps));
    OK(press(ui::Btn::Item, 7) && shown(pro::Bones));
    proOn(root);
    D->account().open(root + "/conta.txt");
    OK(pro::on() && returns() == 0);
    OK(open(ui::Popup::LayerProps));
    shot("lock_aberto");
    OK(press(ui::Btn::Item, 7) && S.moving() == app::Session::Moving::Bones && D->back(t));
    run();
    OK(D->leave(t));

    // um boneco e uma cena 3D feitos com o Pro abrem na mesma quando ele acaba
    OK(tap(Btn::New) && tap(Btn::Mode, 1) && h.page() == home::Page::New && tap(Btn::Create));
    run();
    OK(S.isOpen() && S.puppet() && D->leave(t) && tap(Btn::Sector, 1));
    run(40);
    OK(tap(Btn::New));
    run();
    OK(D->making() && D->leave(t));
    std::remove((root + "/conta.txt").c_str());
    D->account().open(root + "/conta.txt");
    OK(!pro::on() && tap(Btn::Card, 0));
    run();
    OK(D->making() && D->leave(t) && tap(Btn::Sector, 0));
    run(40);
    OK(h.cards().size() == 2);
    for (int i = 0; i < 2; ++i) if (h.cards()[static_cast<size_t>(i)].id != mine) { OK(tap(Btn::Card, i)); break; }
    run();
    OK(S.isOpen() && S.puppet() && S.moving() == app::Session::Moving::Off);
    OK(press(ui::Btn::Rig) && shown(pro::Bones));
    D.reset();
    std::filesystem::remove_all(root);
    std::printf("cadeado: tudo certo\n");
    return 0;
}
