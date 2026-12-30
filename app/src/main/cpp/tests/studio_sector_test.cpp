// O setor 3D da app, de ponta a ponta: a lista, uma cena nova, modelar, gravar sozinha, voltar, mudar o nome, duplicar, exportar em GLB, abrir uma
// cena que ficou estragada, e levá-la para dentro de uma animação. [letra] [pasta das imagens]
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include "pro_on.hpp"
#include "studio_desk.hpp"
using namespace studio;
using home::Btn;
using ui::workshop::Act;
#define OK(x) do { if (!(x)) { std::printf("falhou na linha %d: %s\n", __LINE__, #x); return 1; } } while (0)
namespace {
constexpr int W = 1640, H = 720;
int64_t t = 1000;
std::string shots;
ui::Ui U;
void ppm(const std::vector<uint8_t>& px, const char* name) {
    if (shots.empty()) return;
    std::ofstream f(shots + "/" + name + ".ppm", std::ios::binary);
    f << "P6\n" << W << " " << H << "\n255\n";
    for (size_t i = 0; i < px.size(); i += 4) f.write(reinterpret_cast<const char*>(&px[i]), 3);
}
void shot(home::Home& h, const char* name) { std::vector<uint8_t> px(static_cast<size_t>(W) * H * 4); h.draw(px.data(), W * 4); ppm(px, name); }
bool tap(home::Home& h, Btn b, int i = -1) {
    const ui::Box z = h.boxOf(b, i);
    if (z.w <= 0) return false;
    h.tick(t += 300);
    h.touch(app::Down, 1, z.x + z.w * 0.5f, z.y + z.h * 0.4f, t);
    h.touch(app::Up, 1, z.x + z.w * 0.5f, z.y + z.h * 0.4f, t + 30);
    return true;
}
bool key(ui::workshop::Workshop& w, Act a, int i = 0) {
    for (const auto& z : w.zones()) if (z.act == a && z.i == i) {
        const float x = z.box.x + z.box.w * 0.5f, y = z.box.y + z.box.h * 0.5f;
        w.touch(app::Down, 0, x, y, t += 400); w.touch(app::Up, 0, x, y, t += 30);
        return true;
    }
    return false;
}
void run(desk::Desk& d, app::Session& S, int n = 6, int64_t step = 16) { for (int i = 0; i < n; ++i) { t += step; S.tick(t); if (S.isOpen()) U.tick(S, t); d.tick(t); } }
struct Out : out::Device {
    std::string where, name;
    bool ready() override { return true; }
    std::unique_ptr<out::Sink> film(const std::string&) override { return nullptr; }
    bool project(const std::string&, const std::string&) override { return false; }
    std::string room() override { return where; }
    bool keep(const std::string& p, const std::string& n) override { name = n; return std::rename(p.c_str(), (where + "/saiu.glb").c_str()) == 0; }
};
std::string slurp(const std::string& p) { std::ifstream f(p, std::ios::binary); return std::string(std::istreambuf_iterator<char>(f), {}); }
}  // namespace

int main(int argc, char** argv) {
    if (argc > 2) shots = argv[2];
    char dir[] = "/tmp/sector-XXXXXX";
    OK(::mkdtemp(dir));
    const std::string root = dir;
    app::Session S;
    U.density = 2.f;
    U.loadFont(argc > 1 ? argv[1] : "/system/fonts/Roboto-Regular.ttf");
    S.setViewport(W, H);
    U.layout(W, H);
    proOn(root);
    auto D = std::make_unique<desk::Desk>(root, S, U);
    Out out;
    out.where = root;
    D->device = &out;
    home::Home& h = D->home();
    ui::workshop::Workshop& w = D->workshop();
    h.layout(W, H);
    // um projeto de animação, para ver que não se misturam
    OK(tap(h, Btn::New) && tap(h, Btn::Create));
    run(*D, S);
    OK(S.isOpen() && !D->making() && D->back(t) && D->atHome());
    shot(h, "animacao");
    OK(h.cards().size() == 1 && tap(h, Btn::Sector, 1) && h.sector() == home::Sector::Solid && h.cards().empty());
    h.tick(t += 90);
    OK(h.moving());
    shot(h, "desliza");  // a página nova a entrar
    h.tick(t += 400);
    OK(!h.moving());
    shot(h, "3d-vazio");
    OK(!tap(h, Btn::Import) && tap(h, Btn::New));
    run(*D, S);
    OK(D->making() && !D->atHome() && !S.isOpen() && D->typing() == nullptr);
    w.layout(W, H);
    const std::string id = D->current();
    OK(key(w, Act::Add) && key(w, Act::Shape, 2) && key(w, Act::Add) && key(w, Act::Shape, 4));
    // grava-se sozinha, passado um bocadinho
    maker::Scene s;
    maker::Eye e;
    OK(maker::load(D->shelf().scene(id), &s, &e) && s.things.empty());
    run(*D, S, 20, 200);
    for (int i = 0; i < 100 && (D->waiting()); ++i) { ::usleep(2000); run(*D, S, 1); }
    OK(maker::load(D->shelf().scene(id), &s, &e) && s.things.size() == 2);
    // o botão de voltar fecha primeiro o que está aberto
    OK(key(w, Act::Color) && D->back(t) && D->making() && D->back(t) && D->atHome());
    D->finish();
    run(*D, S);
    OK(h.sector() == home::Sector::Solid && h.cards().size() == 1 && h.cards()[0].solid && h.cards()[0].frames == 2 && h.cards()[0].name == "Cena 3D 1");
    cover::Picture p;
    OK(cover::load(D->shelf().cover(id), &p) && p.w == 480);
    // mudar o nome e duplicar
    OK(tap(h, Btn::More, 0) && tap(h, Btn::Item, 1) && h.typing());
    h.typing()->receive("Castelo", 7, false);
    h.endTyping();
    OK(h.cards()[0].name == "Castelo" && tap(h, Btn::More, 0) && tap(h, Btn::Item, 2));
    for (int i = 0; i < 200 && h.cards().size() < 2; ++i) { ::usleep(2000); run(*D, S, 1); }
    OK(h.cards().size() == 2 && h.cards()[0].name == "Castelo (cópia)" && h.cards()[0].frames == 2 && h.cards()[0].solid);
    shot(h, "3d-lista");
    // exportar
    const int castle = h.cards()[0].name == "Castelo" ? 0 : 1;
    OK(tap(h, Btn::More, castle) && tap(h, Btn::Item, 4));
    run(*D, S);
    D->finish();
    run(*D, S);
    OK(D->atHome() && out.name == "Castelo.glb" && scenery::open(maker::readAll(root + "/saiu.glb")).ready);
    // o ficheiro estragou-se: abre o anterior
    { std::fstream f(D->shelf().scene(id), std::ios::in | std::ios::out | std::ios::binary); f.seekp(40); f << "estragado"; }
    OK(tap(h, Btn::Card, castle));
    run(*D, S);
    OK(D->making() && D->current() == id);
    // exportar pelos três pontos: pergunta o formato, e cada ficheiro volta a abrir-se com a mesma forma, no mesmo sítio
    {
        w.layout(W, H);
        const auto size = [](const world::World& q, world::Vec* lo, world::Vec* hi) {
            size_t n = 0;
            *lo = {1e9f, 1e9f, 1e9f}; *hi = {-1e9f, -1e9f, -1e9f};
            const std::vector<world::Mat> at = modelout::places(q);
            for (size_t i = 0; i < q.nodes.size(); ++i) if (q.nodes[i].mesh >= 0) for (const world::Part& p : q.meshes[static_cast<size_t>(q.nodes[i].mesh)]->parts) {
                n += p.index.size() / 3;
                for (const uint32_t k : p.index) { const world::Vec v = at[i].point(p.at[k]); *lo = {std::min(lo->x, v.x), std::min(lo->y, v.y), std::min(lo->z, v.z)}; *hi = {std::max(hi->x, v.x), std::max(hi->y, v.y), std::max(hi->z, v.z)}; }
            }
            return n;
        };
        world::Vec lo, hi;
        size_t many = 0;
        const char* const ends[] = {".glb", ".gltf", ".zip", ".stl"};
        for (int k = 0; k < modelout::kKinds; ++k) {
            OK(key(w, Act::Gear) && key(w, Act::Send));
            if (!k) { std::vector<uint8_t> px(static_cast<size_t>(W) * H * 4), top(px.size()); w.draw(top.data(), W * 4); if (!shots.empty()) { w.drawPlain(px.data(), W * 4); for (size_t i = 0; i < px.size(); ++i) px[i] = static_cast<uint8_t>(top[i] + px[i] * (255 - top[i | 3]) / 255); ppm(px, "exportar3d"); } }
            std::remove((root + "/saiu.glb").c_str());
            OK(key(w, Act::Format, k));
            run(*D, S, 1);
            for (int i = 0; i < 2000 && ::access((root + "/saiu.glb").c_str(), F_OK) != 0; ++i) { ::usleep(2000); run(*D, S, 1); }
            run(*D, S, 3);
            OK(out.name == std::string("Castelo") + ends[k] || out.name.substr(out.name.rfind('.')) == ends[k]);
            const std::string file = slurp(root + "/saiu.glb");
            const scenery::Opened back = scenery::open(std::vector<uint8_t>(file.begin(), file.end()));
            OK(back.ready != nullptr);
            if (!back.ready) { std::printf("não abriu: %s\n", ends[k]); continue; }
            world::Vec a, b;
            const size_t n = size(back.ready->world, &a, &b);
            if (!k) { many = n; lo = a; hi = b; OK(n > 10); continue; }
            OK(n == many);
            for (const float d : {a.x - lo.x, a.y - lo.y, a.z - lo.z, b.x - hi.x, b.y - hi.y, b.z - hi.z}) OK(std::fabs(d) < 1e-3f);
            if (k == 1) OK(back.ready->world.clips.size() > 0 || back.ready->world.nodes.size() > 1);
        }
        OK(D->making());
    }
    D->pause(t);
    OK(D->making() && D->leave(t));
    D->finish();
    // apagar e recuperar
    OK(tap(h, Btn::More, 0) && tap(h, Btn::Item, 5) && tap(h, Btn::Yes) && h.cards().size() == 1 && tap(h, Btn::Bin) && h.cards().size() == 1);
    OK(tap(h, Btn::Card, 0) && tap(h, Btn::Item, 0));
    OK(h.sector() == home::Sector::Solid && h.cards().size() == 2);
    // no Studio de uma animação, em Cenário 3D, estão as cenas feitas aqui
    OK(tap(h, Btn::Sector, 0) && h.cards().size() == 1 && !h.cards()[0].solid);
    OK(U.scenes().size() == 2);
    auto reel = U.scene(id, "Castelo")();
    OK(reel && reel->space() && reel->name == "Castelo" && static_cast<media::Space&>(*reel).opened.ready->world.nodes.size() == 2);
    // o setor de edição: nada de fichas para preencher
    OK(tap(h, Btn::Sector, 2) && h.sector() == home::Sector::Cut && h.cards().empty());
    h.tick(t += 500);
    shot(h, "edicao-vazio");
    OK(tap(h, Btn::New) && h.page() != home::Page::New && !D->making());  // sem galeria não há vídeo novo; o resto está em studio_editor_test
    h.go(home::Sector::Solid, false);
    // as lições do 3D, passo a passo, como quem as segue
    for (int l = 0; l < static_cast<int>(learn::lessons().size()); ++l) {
        const learn::Lesson& lesson = learn::lessons()[static_cast<size_t>(l)];
        if (!learn::solid(lesson.paper)) continue;
        const size_t before = D->shelf().list().size();
        h.teach();
        ui::Box b = h.boxOf(Btn::Lesson, l);
        for (int k = 0; k < 80 && (b.w <= 0 || b.y + b.h > H); ++k) {
            h.touch(app::Down, 1, 800, 600, t += 16);
            for (int i = 1; i < 9; ++i) h.touch(app::Move, 1, 800, 600.f - 12.f * static_cast<float>(i), t += 16);
            h.touch(app::Up, 1, 800, 504, t += 200);
            for (int i = 0; i < 40; ++i) h.tick(t += 50);
            b = h.boxOf(Btn::Lesson, l);
        }
        OK(tap(h, Btn::Lesson, l));
        run(*D, S);
        OK(D->making() && w.coach().on() && w.coach().index() == l);
        w.layout(W, H);
        for (int s = 0; s < static_cast<int>(lesson.steps.size()); ++s) {
            OK(w.coach().step() == s);
            run(*D, S, 6, 40);
            const learn::Step& step = lesson.steps[static_cast<size_t>(s)];
            std::vector<uint8_t> px(static_cast<size_t>(W) * H * 4), top(px.size());
            w.draw(top.data(), W * 4);
            if (!shots.empty()) { w.drawPlain(px.data(), W * 4); for (size_t i = 0; i < px.size(); ++i) px[i] = static_cast<uint8_t>(top[i] + px[i] * (255 - top[i | 3]) / 255); ppm(px, (std::string(lesson.id) + std::to_string(s)).c_str()); }
            const ui::Box a = w.spotBox(step.spot), c = w.coach().card();
            OK(step.spot == learn::Spot::None || a.w > 0);
            OK(c.x >= 0 && c.y >= 0 && c.x + c.w <= W && c.y + c.h <= H);
            if (a.w > 0) OK(c.x >= a.x + a.w || a.x >= c.x + c.w || c.y >= a.y + a.h || a.y >= c.y + c.h);
            const float x = a.x + a.w * 0.5f, y = a.y + a.h * 0.5f;
            const auto go = [&](int id, float x0, float y0, float x1, float y1) { for (int i = 1; i <= 8; ++i) w.touch(app::Move, id, x0 + (x1 - x0) * static_cast<float>(i) / 8, y0 + (y1 - y0) * static_cast<float>(i) / 8, t += 16); };
            const float wx = step.way.empty() ? 0 : step.way[0] * W, wy = step.way.empty() ? 0 : step.way[1] * H;
            t += 400;
            using learn::Show;
            if (step.show == Show::Press) { w.touch(app::Down, 0, x, y, t); w.touch(app::Up, 0, x, y, t += 40); }
            else if (step.show == Show::Pull) { w.touch(app::Down, 0, x, y, t); go(0, x, y, x + 140, y); w.touch(app::Up, 0, x + 140, y, t += 16); }
            else if (step.show == Show::Draw) { w.touch(app::Down, 0, wx, wy, t); go(0, wx, wy, step.way[2] * W, step.way[3] * H); w.touch(app::Up, 0, step.way[2] * W, step.way[3] * H, t += 16); }
            else if (step.show == Show::Two || step.show == Show::Spread) {
                const float far = step.show == Show::Two ? 0.f : 120.f;
                w.touch(app::Down, 0, wx - 50, wy, t); w.touch(app::Down, 1, wx + 50, wy, t += 5);
                if (far > 0) { go(0, wx - 50, wy, wx - 50 - far, wy); go(1, wx + 50, wy, wx + 50 + far, wy); }
                w.touch(app::Up, 0, wx - 50 - far, wy, t += 20); w.touch(app::Up, 1, wx + 50 + far, wy, t += 5);
            } else { const ui::Box k = w.coach().keyBox(1); w.touch(app::Down, 0, k.x + 20, k.y + 20, t); w.touch(app::Up, 0, k.x + 20, k.y + 20, t += 20); }
            for (int i = 0; i < 1000 && w.sculptor().busy(); ++i) { std::this_thread::sleep_for(std::chrono::milliseconds(5)); w.tick(t += 1); }
            run(*D, S, 20, 60);
        }
        OK(w.coach().finished() && w.coach().learned());
        OK(D->leave(t) && D->atHome() && h.knows(lesson.id) && D->shelf().list().size() == before);
    }

    D.reset();
    const std::string rm = "rm -rf '" + root + "'";
    OK(std::system(rm.c_str()) == 0);
    std::printf("studio_sector_test OK\n");
}
