// O editor de vídeo, de ponta a ponta: + Novo vídeo abre a galeria, o projeto nasce com o formato do primeiro vídeo, e lá dentro mudam-se o formato, o
// fundo e a velocidade, sobrepõe-se, escreve-se e exporta-se. [letra] [pasta das imagens]
#include <chrono>
#include <cstdio>
#include <fstream>
#include <string>
#include <thread>
#include "fake_clip.hpp"
#include "pro_on.hpp"
#include "studio_desk.hpp"
using namespace studio;
using home::Btn;
using Act = ui::suite::Act;
#define OK(x) do { if (!(x)) { std::printf("falhou na linha %d: %s\n", __LINE__, #x); return 1; } } while (0)
namespace {
int W = 1640, H = 720;
int64_t t = 1000;
std::string shots;
ui::Ui U;
struct Opened : media::Reel { bool load(size_t, media::Loaded*) override { return false; } };
struct Phone : media::Source {
    std::vector<media::Entry> chosen;
    bool nothing = false;
    int opened = 0;
    std::pair<int, int> size{1080, 1920};
    bool allowed() override { return true; }
    void ask() override {}
    void browse() override {}
    bool pick(bool) override { ++opened; return true; }
    Choice picked(std::vector<media::Entry>* out) override { if (!nothing) *out = chosen; return Choice::Made; }
    void refresh() override {}
    media::List list() override { return nullptr; }
    std::shared_ptr<const media::Thumb> thumb(int64_t) override { return nullptr; }
    bool news() override { return false; }
    bool read(int64_t, std::vector<uint8_t>*) override { return false; }
    std::shared_ptr<media::Reel> video(const media::Entry& e) override {
        if (e.id == 99) return nullptr;  // um que não se consegue abrir
        auto r = std::make_shared<Opened>();
        r->name = e.name; r->w = size.first; r->h = size.second;
        for (int i = 0; i < 90; ++i) r->times.push_back(i * int64_t{1000000} / 30);
        return r;
    }
    bool fetch(const media::Entry& e, const std::string& path, int64_t, std::atomic<int>* part, const std::atomic<bool>&) override {
        if (e.id == 99) return false;
        std::ofstream(path) << "video " << e.id;
        *part = 1000;
        return true;
    }
};
struct Book : out::Sink {
    int *w, *h, *fps, *frames; bool* heard;
    bool start(int a, int b, int f) override { *w = a; *h = b; *fps = f; return true; }
    void sound(std::shared_ptr<const sound::Mix> m, int64_t) override { *heard = m != nullptr; }
    bool frame(const std::vector<uint8_t>&, int hold) override { *frames += hold; return true; }
    bool finish() override { return true; }
};
struct Out : out::Device {
    int w = 0, h = 0, fps = 0, frames = 0;
    bool heard = false;
    bool ready() override { return true; }
    std::unique_ptr<out::Sink> film(const std::string&) override { frames = 0; auto b = std::make_unique<Book>(); b->w = &w; b->h = &h; b->fps = &fps; b->frames = &frames; b->heard = &heard; return b; }
    bool project(const std::string&, const std::string&) override { return false; }
    std::string room() override { return "/tmp"; }
    bool keep(const std::string&, const std::string&) override { return true; }
};
bool tap(home::Home& h, Btn b, int i = -1) {
    const ui::Box z = h.boxOf(b, i);
    if (z.w <= 0) return false;
    h.tick(t += 300);
    h.touch(app::Down, 1, z.x + z.w * 0.5f, z.y + z.h * 0.4f, t);
    h.touch(app::Up, 1, z.x + z.w * 0.5f, z.y + z.h * 0.4f, t + 30);
    return true;
}
bool at(app::Session& S, const ui::Box& b, float k = 0.5f) {
    if (b.w <= 0) return false;
    const float x = b.x + b.w * k, y = b.y + b.h * 0.5f;
    U.touch(S, app::Down, 0, x, y, t += 400); U.touch(S, app::Up, 0, x, y, t += 40);
    return true;
}
void picture(app::Session& S, const char* name) {
    std::vector<uint8_t> px(static_cast<size_t>(W) * H * 4);
    for (int i = 0; i < 30; ++i) { std::fill(px.begin(), px.end(), 0); U.draw(px.data(), W * 4, S); std::this_thread::sleep_for(std::chrono::milliseconds(2)); }
    if (shots.empty()) return;
    std::ofstream f(shots + "/" + name + ".ppm", std::ios::binary);
    f << "P6\n" << W << " " << H << "\n255\n";
    for (size_t i = 0; i < px.size(); i += 4) f.write(reinterpret_cast<const char*>(&px[i]), 3);
}
}  // namespace

int main(int argc, char** argv) {
    if (argc > 2) shots = argv[2];
    char dir[] = "/tmp/editor-XXXXXX";
    OK(::mkdtemp(dir));
    clip::opener() = [](const std::string&) { return std::make_shared<FakeClip>(90, 36, 64); };
    app::Session S;
    U.density = 2.f;
    U.loadFont(argc > 1 ? argv[1] : "/system/fonts/Roboto-Regular.ttf");
    S.setViewport(W, H);
    U.layout(W, H);
    proOn(dir);
    auto D = std::make_unique<desk::Desk>(dir, S, U);
    home::Home& h = D->home();
    h.layout(W, H);
    Phone phone;
    Out out;
    U.photos = h.photos = &phone;
    D->device = &out;
    const auto run = [&](int n = 6) { for (int i = 0; i < n; ++i) { t += 16; S.tick(t); if (S.isOpen()) U.tick(S, t); D->tick(t); } };
    const auto settle = [&] { for (int i = 0; i < 2000; ++i) { run(1); if (S.isOpen() && !U.waitingImport() && !U.busy() && !D->waiting()) return true; std::this_thread::sleep_for(std::chrono::milliseconds(1)); } return false; };
    ui::suite::Suite& Z = U.studio();
    film::Reel& R = Z.reel();
    const auto main_ = [&]() -> const std::vector<film::Piece>& { return R.film().lanes[0].pieces; };
    /** Toca numa ferramenta; se está dentro de uma família, abre-a primeiro, como quem usa a app. */
    const auto reach = [&](Act a, int64_t i = 0) {
        if (Z.boxOf(S, a, i).w > 0) return;
        if (Z.homeOf(S, a) == Act::None) { at(S, Z.boxOf(S, Act::Shut)); return; }
        if (Z.boxOf(S, Z.homeOf(S, a)).w <= 0) at(S, Z.boxOf(S, Act::Shut));
        at(S, Z.boxOf(S, Z.homeOf(S, a)));
    };
    const auto act = [&](Act a, int64_t i = 0) { reach(a, i); return at(S, Z.boxOf(S, a, i)); };

    // 1. desistir na galeria não deixa nenhum projeto vazio; e nunca se pergunta o formato nem os FPS
    OK(tap(h, Btn::Sector, 2) && h.sector() == home::Sector::Cut);
    phone.nothing = true;
    OK(tap(h, Btn::New) && phone.opened == 1 && h.page() == home::Page::Projects);
    run(10);
    OK(D->atHome() && h.cards().empty());
    // só um ficheiro estragado: diz-se, e também não fica nada
    phone.nothing = false;
    phone.chosen = {{99, "mau.mp4", 5, 3000}};
    OK(tap(h, Btn::New));
    for (int i = 0; i < 200; ++i) { run(1); std::this_thread::sleep_for(std::chrono::milliseconds(1)); }
    OK(D->atHome() && h.cards().empty());

    // 2. três de uma vez: o primeiro não abre, a medida é a do seguinte, e a linha do tempo começa do princípio
    phone.chosen = {{99, "mau.mp4", 5, 3000}, {4, "a.mp4", 10, 3000}, {5, "b.mp4", 20, 3000}};
    OK(tap(h, Btn::New));
    OK(settle());
    OK(S.isOpen() && Z.on() && Z.edits() && S.field().fw == 1080 && S.field().fh == 1920 && S.fps() == 30);
    OK(main_().size() == 2 && main_()[0].name == "a" && main_()[1].name == "b" && R.needle() == 0 && R.chosen == 0);
    picture(S, "editor_novo");
    OK(film::ratioOf(R.film()) == 0 && R.film().back == 0);
    // o fundo está por trás de tudo
    OK(R.scene(S, 0, {}).parts.size() == 2 && R.scene(S, 0, {}).parts[0].plain && R.scene(S, 0, {}).parts[0].rgb == 0);

    // 3. o formato, lá dentro: o vídeo continua inteiro e com o mesmo tamanho, e desfaz-se
    OK(act(Act::Format));
    picture(S, "editor_formato");
    OK(act(Act::Ratio, 2) && film::ratioOf(R.film()) == 2 && Z.screen(S).fh == 1920 && std::abs(Z.screen(S).fw - 3413) < 3);
    OK(act(Act::Ratio, 3) && Z.screen(S).fw == 1920 && Z.screen(S).fh == 1920);
    OK(act(Act::Ratio, 2) && act(Act::Undo) && Z.screen(S).fw == 1920 && act(Act::Redo) && film::ratioOf(R.film()) == 2);
    OK(act(Act::Done));
    // 4. o fundo
    OK(act(Act::Ground));
    picture(S, "editor_fundo");
    OK(act(Act::Shade, 9) && R.film().back == 0x2F6FEB && R.scene(S, 0, {}).parts[0].rgb == 0x2F6FEBu);
    OK(act(Act::Ground) && Z.boxOf(S, Act::Shade, 0).w == 0);  // o mesmo botão fecha
    picture(S, "editor_16x9");

    // 5. a velocidade: o dobro dura metade, e o som vai atrás
    const int64_t id = main_()[0].id, whole = main_()[0].length;
    OK(act(Act::Piece, id) && R.chosen == id && act(Act::Speed));
    picture(S, "editor_velocidade");
    {
        font::Font seen;
        seen.load(argc > 1 ? argv[1] : "/system/fonts/Roboto-Regular.ttf");  // sem letra, as larguras são as mesmas do ecrã
        const ui::Box s = Z.boxOf(S, Act::Slider);
        const float y = s.y + s.h * 0.5f, left = s.x + 60 + seen.width("Velocidade", 2 * ui::theme::kText), wide = s.w - (left - s.x) - 128;
        const auto to = [&](float k) { U.touch(S, app::Down, 0, left + wide * 0.5f, y, t += 400); U.touch(S, app::Move, 0, left + wide * k, y, t += 30); U.touch(S, app::Up, 0, left + wide * k, y, t += 30); };
        to(0.65f);
        OK(main_()[0].speed == 2000 && std::llabs(main_()[0].length - whole / 2) < 10 && main_()[1].start == main_()[0].end());
        const sound::Tracks all = film::tracksOf(R.film(), S.document());
        OK(!all.empty() && !all[0].clips.empty() && all[0].clips[0].speed == 2000 && all[0].clips[0].start + all[0].clips[0].length <= main_()[0].end() + 10);
        to(0.35f);
        OK(main_()[0].speed == 500 && std::llabs(main_()[0].length - whole * 2) < 10);
        to(0.51f);
        OK(main_()[0].speed == 1000);
        // a curva: dura o mesmo, muda por dentro, e o som vai aos bocadinhos atrás dela
        OK(act(Act::Pick, 1) && main_()[0].ramp.kind == 1 && std::llabs(main_()[0].length - whole) < 10);
        picture(S, "editor_curva");
        { const sound::Tracks bits = film::tracksOf(R.film(), S.document()); OK(!bits.empty() && bits[0].clips.size() > 20); }
        OK(act(Act::Swap) && !main_()[0].ramp.kind && main_()[0].speed == 1000);
        to(0.65f);
    }
    OK(Z.tinting() == 13 && act(Act::Speed));
    OK(Z.tinting() == 0);
    OK(act(Act::Tape) && !main_()[0].ramp.kind);

    // 5b. a cor: um filtro com a sua força, os ajustes, ver como era enquanto se segura, e o filme todo igual
    {
        const auto pull = [&](float k) {
            const ui::Box s = Z.boxOf(S, Act::Slider);
            const float y = s.y + s.h * 0.5f, x = s.x + 32 + (s.w - 32 - 128) * k;
            U.touch(S, app::Down, 0, x - 20, y, t += 400); U.touch(S, app::Move, 0, x, y, t += 30); U.touch(S, app::Up, 0, x, y, t += 30);
        };
        R.chosen = id;
        const auto mine = [&]() -> const grade::Grade& { return R.piece(id)->grade; };
        OK(mine().still() && act(Act::Filter) && Z.tinting() == 1 && Z.boxOf(S, Act::Slider).w == 0);  // sem filtro não há força
        OK(act(Act::Pick, 5) && mine().look == 5 && mine().strength == 100 && Z.boxOf(S, Act::Slider).w > 0);
        picture(S, "editor_filtros");
        pull(0.5f);
        OK(std::abs(mine().strength - 50) < 3 && Z.tinting() == 1);
        OK(act(Act::Undo) && mine().strength == 100 && Z.tinting() == 1 && act(Act::Redo));
        const ui::Box strip = Z.boxOf(S, Act::Pick, 2);  // a fila anda com o dedo e não escolhe nada
        U.touch(S, app::Down, 0, strip.x + 40, strip.y + 40, t += 400); U.touch(S, app::Move, 0, strip.x - 60, strip.y + 40, t += 30); U.touch(S, app::Move, 0, strip.x - 2600, strip.y + 40, t += 30); U.touch(S, app::Up, 0, strip.x - 2600, strip.y + 40, t += 30);
        OK(mine().look == 5 && Z.boxOf(S, Act::Pick, 0).w == 0 && Z.boxOf(S, Act::Pick, grade::kLookCount - 1).w > 0);
        OK(act(Act::Pick, grade::kLookCount - 1) && mine().look == grade::kLookCount - 1);
        OK(act(Act::Swap) && Z.tinting() == 2);
        pull(0.9f);
        OK(mine().v[grade::Light] > 70);
        OK(act(Act::Pick, grade::Warm)); pull(0.1f);
        OK(mine().v[grade::Warm] < -70 && mine().v[grade::Light] > 70);
        picture(S, "editor_ajustes");
        pull(0.505f); OK(mine().v[grade::Warm] == 0);
        const auto shown = [&] { for (const film::Part& p : Z.scene(S).parts) if (p.piece == id) return p.grade; return grade::Grade{}; };
        OK(shown() == mine());
        const ui::Box film = Z.boxOf(S, Act::Stage);
        U.touch(S, app::Down, 0, film.x + film.w * 0.5f, film.y + film.h * 0.5f, t += 400); U.tick(S, t += 500);
        OK(shown().still() && !mine().still());
        U.touch(S, app::Up, 0, film.x + film.w * 0.5f, film.y + film.h * 0.5f, t += 30);
        OK(shown() == mine() && R.chosen == id && Z.tinting() == 2);
        OK(act(Act::All) && main_()[1].grade == mine() && act(Act::Undo) && main_()[1].grade.still());
        OK(act(Act::Done) && Z.tinting() == 0 && R.chosen == id);
        OK(act(Act::Adjust) && Z.tinting() == 2);
        const ui::Box last = Z.boxOf(S, Act::Pick, 4);
        U.touch(S, app::Down, 0, last.x + 40, last.y + 40, t += 400); U.touch(S, app::Move, 0, last.x - 60, last.y + 40, t += 30); U.touch(S, app::Move, 0, last.x - 2600, last.y + 40, t += 30); U.touch(S, app::Up, 0, last.x - 2600, last.y + 40, t += 30);
        OK(act(Act::Pick, grade::kKnobs) && mine().v == grade::Grade{}.v && mine().look == grade::kLookCount - 1);
        OK(act(Act::Adjust) && Z.tinting() == 0);
    }

    // 5b. efeitos: por famílias, com dois cursores, keyframes e a fila toda
    {
        const int64_t id = main_()[0].id;
        const int64_t needle = R.needle();
        R.chosen = id;
        const auto worn = [&] { return main_()[0].effects; };
        const auto pull = [&](Act a, float k) { const ui::Box b = Z.boxOf(S, a); const float y = b.y + b.h * 0.5f; U.touch(S, app::Down, 0, b.x + b.w * 0.5f, y, t += 400); U.touch(S, app::Move, 0, b.x + b.w * 0.55f, y, t += 16); U.touch(S, app::Move, 0, b.x + b.w * k, y, t += 16); U.touch(S, app::Up, 0, b.x + b.w * k, y, t += 16); };
        const auto still = [&] { if (R.playing()) { R.play(S, false, t); } };
        OK(act(Act::Effects) && Z.tinting() == 3 && worn().empty() && Z.boxOf(S, Act::Slider).w == 0 && Z.boxOf(S, Act::Stamp).w == 0);
        picture(S, "editor_efeitos");
        OK(act(Act::Tab, 1 + fx::Glitches) && act(Act::Pick, 0) && worn().size() == 1 && worn()[0].kind == fx::inGroup(fx::Glitches)[0]);
        still();
        OK(act(Act::Pick, 0) && worn().size() == 1);  // tocar outra vez é só voltar a ele
        still();
        const int before = worn()[0].force;
        pull(Act::Slider, 0.8f);
        OK(worn()[0].force != before && worn()[0].knots.empty());
        pull(Act::Run, 0.1f);
        OK(act(Act::Stamp) && worn()[0].knots.size() == 1);
        pull(Act::Run, 0.7f); pull(Act::Slider, 0.45f);
        OK(worn()[0].knots.size() == 2 && worn()[0].knots[0].force != worn()[0].knots[1].force && worn()[0].knots[0].at < worn()[0].knots[1].at);
        picture(S, "editor_efeitos_keyframes");
        OK(act(Act::Stamp) && worn()[0].knots.size() == 1);
        for (int i = 1; i < 8; ++i) { act(Act::Pick, i); still(); }
        OK(worn().size() == fx::kMost);
        const auto shown = [&] { for (const film::Part& p : Z.scene(S).parts) if (p.piece == id) return p.effects.size(); return size_t{99}; };
        OK(shown() > 0);
        const ui::Box film = Z.boxOf(S, Act::Stage);
        U.touch(S, app::Down, 0, film.x + film.w * 0.5f, film.y + film.h * 0.5f, t += 400); U.tick(S, t += 500);
        OK(shown() == 0);
        U.touch(S, app::Up, 0, film.x + film.w * 0.5f, film.y + film.h * 0.5f, t += 30);
        OK(act(Act::Tab, 0) && Z.boxOf(S, Act::Pick, 5).w >= 0);
        OK(act(Act::All) && main_()[1].effects == worn() && act(Act::Undo) && main_()[1].effects.empty());
        { film::Film g; OK(film::decode(film::encode(R.film()), &g) && g.lanes[0].pieces[0].effects == worn() && film::encode(g) == film::encode(R.film())); }
        for (int i = 0; i < 6; ++i) OK(act(Act::Swap));
        OK(worn().empty() && film::encode(R.film())[4] != 10);
        OK(act(Act::Done) && Z.tinting() == 0 && R.chosen == id);
        R.seek(needle);
    }

    // 5c. entrar, sair e mexer sem parar
    {
        const int64_t id = main_()[0].id, needle = R.needle();
        R.chosen = id;
        const auto now = [&]() -> const film::Lively& { return R.piece(id)->lively; };
        const auto still = [&] { if (R.playing()) R.play(S, false, t); };
        OK(act(Act::Enliven) && Z.tinting() == 4 && now().still() && Z.boxOf(S, Act::Slider).w == 0);
        OK(act(Act::Pick, film::Pop) && now().come == film::Pop && Z.boxOf(S, Act::Slider).w > 0 && Z.boxOf(S, Act::Dial).w == 0 && R.playing());
        still();
        picture(S, "editor_animar");
        OK(act(Act::Tab, 1) && act(Act::Pick, 1) && now().go == film::Fade);
        still();
        const ui::Box s = Z.boxOf(S, Act::Slider);
        const int64_t was = now().goFor;
        U.touch(S, app::Down, 0, s.x + s.w * 0.5f, s.y + s.h * 0.5f, t += 400); U.touch(S, app::Move, 0, s.x + s.w * 0.75f, s.y + s.h * 0.5f, t += 30); U.touch(S, app::Up, 0, s.x + s.w * 0.75f, s.y + s.h * 0.5f, t += 30);
        still();
        OK(now().goFor > was && now().comeFor == film::kUsualCome);
        OK(act(Act::Tab, 2) && act(Act::Pick, 1) && now().loop == film::Float && act(Act::Dial));
        still();
        OK(act(Act::All) && main_()[1].lively == now() && act(Act::Undo) && main_()[1].lively.still());
        OK(act(Act::Swap) && !now().loop && now().come && now().go);
        OK(act(Act::Tab, 0) && act(Act::Swap) && act(Act::Tab, 1) && act(Act::Swap) && now().still());
        OK(act(Act::Done) && Z.tinting() == 0 && R.chosen == id);
        R.seek(needle);
    }

    // 5d. recortar, máscara, espelhar, curvas, misturar, congelar e a camada de ajuste, tudo com o dedo
    {
        const int64_t id = main_()[0].id, needle = R.needle();
        const auto before = film::encode(R.film());
        R.chosen = id;
        R.seek(main_()[0].start + film::kRate);
        const auto now = [&]() -> const film::Piece& { return *R.piece(id); };
        const auto pull = [&](const ui::Box& b, float dx, float dy) {
            const float x = b.x + b.w * 0.5f, y = b.y + b.h * 0.5f;
            U.touch(S, app::Down, 0, x, y, t += 600);
            for (int i = 1; i <= 8; ++i) U.touch(S, app::Move, 0, x + dx * static_cast<float>(i) / 8.f, y + dy * static_cast<float>(i) / 8.f, t += 16);
            U.touch(S, app::Up, 0, x + dx, y + dy, t += 16);
        };
        const auto drawn = [&]() -> film::Part { for (const film::Part& p : Z.scene(S).parts) if (p.piece == id) return p; return {}; };
        OK(act(Act::Crop) && Z.tinting() == 5 && now().crop.none());
        pull(Z.corner(S), 40.f, 0.f);
        OK(now().crop.l > 0 && now().crop.r == 0 && now().crop.t == 0 && now().crop.b == 0);
        picture(S, "editor_recortar");
        OK(act(Act::Undo) && now().crop.none() && act(Act::Redo) && !now().crop.none());  // o gesto todo é um passo
        OK(act(Act::Pick, 1) && !now().crop.none() && act(Act::Swap) && now().crop.none());
        OK(act(Act::Mask) && Z.tinting() == 6 && Z.boxOf(S, Act::Slider).w == 0 && act(Act::Pick, 3) && now().mask.shape == 3 && Z.boxOf(S, Act::Slider).w > 0);
        const film::Mask was = now().mask;
        pull(Z.middle(S), 30.f, 20.f);
        OK(now().mask.x > was.x && now().mask.y > was.y && now().mask.w == was.w);
        pull(Z.boxOf(S, Act::Slider), 60.f, 0.f);
        OK(now().mask.soft > 0 && !drawn().effects.empty());
        picture(S, "editor_mascara");
        OK(act(Act::Flip));
        OK(act(Act::Curves) && Z.tinting() == 7 && Z.channel() == 0 && now().grade.curves[0].empty());
        const ui::Box graph = Z.boxOf(S, Act::Graph);
        pull(graph, 0.f, -graph.h * 0.2f);
        OK(!now().grade.curves[0].empty() && act(Act::Channel, 3) && Z.channel() == 3);
        pull(graph, 0.f, graph.h * 0.2f);
        OK(!now().grade.curves[3].empty() && now().grade.curves[1].empty());
        picture(S, "editor_curvas");
        OK(act(Act::Blend) && Z.tinting() == 8 && act(Act::Pick, 1) && now().mode > 0 && drawn().mode == now().mode);
        picture(S, "editor_misturar");
        OK(act(Act::Done) && Z.tinting() == 0 && R.chosen == id);
        const size_t pieces = main_().size();
        const int64_t long_ = R.length(), eye = R.needle();
        OK(act(Act::Freeze) && main_().size() == pieces + 2 && R.length() == long_ + film::kRate * 3 && R.picked()->still >= 0 && R.picked()->start == eye);
        OK(R.picked()->mask == now().mask);  // e parada continua como estava
        R.chosen = 0;
        OK(act(Act::Coat) && R.picked() && R.picked()->kind == film::Coat && !R.onMain() && R.picked()->end() == R.length());
        OK(act(Act::Filter) && act(Act::Pick, 1) && R.picked()->grade.look > 0);
        picture(S, "editor_ajuste");
        { film::Film g; OK(film::decode(film::encode(R.film()), &g) && film::encode(g) == film::encode(R.film())); }
        for (int i = 0; i < 40 && film::encode(R.film()) != before; ++i) act(Act::Undo);
        OK(film::encode(R.film()) == before);  // desfaz-se tudo
        R.seek(needle);
    }

    // 6. sobrepor: fica noutra faixa, mais pequeno, sem empurrar ninguém
    phone.chosen = {{6, "c.mp4", 30, 3000}};
    const size_t had = main_().size();
    R.chosen = 0;
    OK(act(Act::Over) && settle() && main_().size() == had && R.picked() && !R.onMain() && R.picked()->base.scale == 0.5f);
    picture(S, "editor_sobreposto");
    R.chosen = 0;
    OK(act(Act::Add) && settle() && main_().size() == had + 1 && R.onMain() && R.picked()->base.scale == 1.f);
    R.chosen = 0;

    // 7. escrever: branco, para se ler
    OK(act(Act::Words) && Z.writing());
    *Z.typing() = typing::Field{};
    Z.typing()->set("Olá");
    Z.typed();
    Z.endWriting(S);
    OK(R.picked() && R.picked()->kind == film::Text && R.picked()->look.rgb == 0xFFFFFFu);
    picture(S, "editor_texto");
    // vestir o texto: estilos, letra, cores, contorno, sombra, brilho, placa e arranjo
    {
        const auto now = [&]() -> const text::Look& { return R.picked()->look; };
        const auto pull = [&](float k) { const ui::Box b = Z.boxOf(S, Act::Slider); const float y = b.y + b.h * 0.5f; U.touch(S, app::Down, 0, b.x + b.w * 0.5f, y, t += 400); U.touch(S, app::Move, 0, b.x + b.w * k, y, t += 30); U.touch(S, app::Up, 0, b.x + b.w * k, y, t += 30); };
        const auto before = film::encode(R.film());
        OK(act(Act::Style) && Z.boxOf(S, Act::Pick, 1).w > 0 && Z.boxOf(S, Act::Slider).w == 0);
        picture(S, "editor_estilos");
        OK(act(Act::Pick, 6) && now().dressed() && now() == text::styled(now(), 6));
        picture(S, "editor_estilo_posto");
        OK(act(Act::Tab, 1) && act(Act::Pick, 1) && now().face == 1); pull(0.7f);
        OK(now().apart > 0 && !now().leading && act(Act::Dial)); pull(0.7f);
        OK(now().leading > 0);
        OK(act(Act::Tab, 3) && act(Act::Pick, 4) && now().second >= 0 && act(Act::Swap) && now().second == -1);
        OK(act(Act::Tab, 4) && act(Act::Pick, 0) && !now().line && Z.boxOf(S, Act::Slider).w == 0 && act(Act::Pick, 3) && now().line && now().edge >= 0); pull(0.8f);
        OK(now().thick > 60);
        OK(act(Act::Tab, 6) && act(Act::Pick, 5) && now().halo >= 0);
        OK(act(Act::Tab, 7) && act(Act::Pick, 2) && now().board >= 0);
        picture(S, "editor_placa");
        OK(act(Act::Tab, 8) && act(Act::Pick, 0) && now().side == 1); pull(0.6f);
        OK(now().arch > 0);
        picture(S, "editor_arco");
        { film::Film g; OK(film::decode(film::encode(R.film()), &g) && film::pieceOf(g, R.chosen)->look == now()); }
        OK(act(Act::Done) && Z.boxOf(S, Act::Pick, 1).w == 0);
        for (int i = 0; i < 40 && film::encode(R.film()) != before; ++i) act(Act::Undo);
        OK(film::encode(R.film()) == before);
    }
    // dobrar: uma forma feita, um ponto levado com o dedo, e outro instante com keyframe
    {
        const auto before = film::encode(R.film());
        const int64_t was = R.chosen, needle = R.needle();
        for (const film::Lane& l : R.film().lanes) for (const film::Piece& p : l.pieces) if (p.kind == film::Animation || p.kind == film::Video) R.chosen = p.id;
        R.seek(R.picked()->start + film::kRate / 10);
        const auto net = [&] { return warp::netAt(R.picked()->warp, static_cast<float>(film::tickAt(*R.picked(), R.shown()))); };
        OK(act(Act::Others) && act(Act::Fold) && act(Act::Pick, 1) && net() == warp::ready(1));
        picture(S, "editor_dobrar");
        OK(act(Act::Stamp) && R.picked()->warp.knots.size() == 1);
        const ui::Box run = Z.boxOf(S, Act::Run);
        OK(at(S, run, 0.6f));
        OK(R.needle() > R.picked()->start + film::kRate / 5);
        const ui::Box d = Z.foldDot(S, 5);
        U.touch(S, app::Down, 0, d.x + d.w * 0.5f, d.y + d.h * 0.5f, t += 400); U.touch(S, app::Move, 0, d.x + d.w * 0.5f + 24.f, d.y + d.h * 0.5f, t += 30); U.touch(S, app::Move, 0, d.x + d.w * 0.5f + 54.f, d.y + d.h * 0.5f + 20.f, t += 30);
        picture(S, "editor_dobrar_dedo");
        U.touch(S, app::Up, 0, d.x + d.w * 0.5f + 54.f, d.y + d.h * 0.5f + 20.f, t += 30);
        OK(R.picked()->warp.knots.size() == 2 && net()[10] > warp::ready(1)[10] + 0.02f && net()[0] == warp::ready(1)[0]);
        OK(act(Act::Swap) && R.picked()->warp.none() && act(Act::Done));
        for (int i = 0; i < 40 && film::encode(R.film()) != before; ++i) act(Act::Undo);
        OK(film::encode(R.film()) == before);
        R.chosen = was; R.seek(needle);
    }
    // uma forma: junta-se, escolhe-se qual, estica-se, e veste-se como um texto
    {
        const auto before = film::encode(R.film());
        const int64_t was = R.chosen;
        R.chosen = 0;
        OK(act(Act::Canvas) && act(Act::Shape) && R.picked() && R.picked()->look.figure == figure::Star);
        picture(S, "editor_formas");
        OK(act(Act::Pick, figure::Heart) && R.picked()->look.figure == figure::Heart && Z.boxOf(S, Act::Dial).w == 0);
        const ui::Box b = Z.boxOf(S, Act::Slider);
        U.touch(S, app::Down, 0, b.x + b.w * 0.5f, b.y + b.h * 0.5f, t += 400); U.touch(S, app::Move, 0, b.x + b.w * 0.8f, b.y + b.h * 0.5f, t += 30); U.touch(S, app::Up, 0, b.x + b.w * 0.8f, b.y + b.h * 0.5f, t += 30);
        OK(R.picked()->look.stretch > 20 && act(Act::Tab, 0) && act(Act::Pick, 8) && R.picked()->look.halo >= 0 && R.picked()->look.figure == figure::Heart);
        OK(act(Act::Tab, 6));
        picture(S, "editor_forma_vestida");
        OK(act(Act::Done));
        for (int i = 0; i < 40 && film::encode(R.film()) != before; ++i) act(Act::Undo);
        OK(film::encode(R.film()) == before);
        R.chosen = was;
    }
    // o que se marcou com keyframes fica onde estava, a contar do meio, quando o formato muda
    {
        film::Film f = R.film();
        film::Piece* p = film::pieceOf(f, R.chosen);
        p->move.px = static_cast<float>(f.w) * 0.5f + 100.f; p->move.py = static_cast<float>(f.h) * 0.5f;
        motion::Pose big; big.scale = 2.f;
        motion::put(p->move, 0, big);
        const auto off = [&] { float x, y; film::placeAt(*film::pieceOf(f, R.chosen), p->start, static_cast<float>(f.w) * 0.5f, static_cast<float>(f.h) * 0.5f).apply(static_cast<float>(f.w) * 0.5f, static_cast<float>(f.h) * 0.5f, &x, &y); return x - static_cast<float>(f.w) * 0.5f; };
        const float was = off();
        film::reshape(f, 1080, 1920, film::kRatios[3]);
        OK(std::fabs(off() - was) < 0.01f && std::fabs(was + 100.f) < 0.01f);
        f.back = 0x123456;
        film::Film g;
        OK(film::decode(film::encode(f), &g) && g.back == 0x123456 && g.w == f.w && g.h == f.h && film::encode(g) == film::encode(f));
    }

    // 8. exportar: a resolução e as imagens por segundo escolhem-se aqui, e o vídeo sai no formato do filme
    R.chosen = 0;
    OK(act(Act::Export));
    U.tick(S, t += 16);
    picture(S, "editor_exportar");
    const auto press = [&](ui::Btn b, int i = -1) { return at(S, U.boxOf(S, b, -1, i)); };
    OK(press(ui::Btn::ExportSide, 0) && U.exportHeight() == 480 && press(ui::Btn::ExportRate, 0) && U.exportRate == 24 && press(ui::Btn::ExportGo));
    for (int i = 0; i < 60000 && (i < 5 || D->exporting()); ++i) { run(1); std::this_thread::sleep_for(std::chrono::milliseconds(1)); }
    OK(!D->exporting());
    OK(out.fps == 24 && out.h == 480 && out.w == 854 && out.heard);
    std::printf("%d de %lld\n", out.frames, static_cast<long long>(R.length() * 24 / film::kRate));
    OK(std::abs(out.frames - static_cast<int>(R.length() * 24 / film::kRate)) <= 1);

    // 9. sair é voltar à lista; e volta-se a encontrar tudo
    const auto film_ = film::encode(R.film());
    OK(D->leave(t) && D->atHome());
    D->finish();
    run();
    OK(h.sector() == home::Sector::Cut && h.cards().size() == 1 && h.cards()[0].cut);
    { std::vector<uint8_t> px(static_cast<size_t>(W) * H * 4); h.draw(px.data(), W * 4); }
    OK(tap(h, Btn::Card, 0));
    run();
    OK(Z.on() && Z.edits() && film::encode(R.film()) == film_);

    // 10. com o ecrã ao alto as ferramentas ficam em baixo, todas à vista e sem taparem nada
    W = 720; H = 1640;
    U.layout(W, H);
    for (const int64_t who : {int64_t{0}, main_()[0].id}) {
        R.chosen = who;
        picture(S, who ? "editor_alto_escolhido" : "editor_alto");
        const ui::Box tape = Z.band();
        for (const Act a : who ? std::vector<Act>{Act::Cut, Act::Speed, Act::Sounds, Act::Tints, Act::Effects, Act::Motions, Act::Others, Act::Trash} : std::vector<Act>{Act::Words, Act::Audio, Act::Over, Act::Canvas, Act::Kinds}) OK(Z.boxOf(S, a).w > 80);
        for (const Act a : who ? std::vector<Act>{Act::Cut, Act::Speed, Act::Filter, Act::Adjust, Act::Volume, Act::Vocal, Act::Voice, Act::Move, Act::Draw, Act::Trash} : std::vector<Act>{Act::Words, Act::Sound, Act::Mic, Act::Foley, Act::Over, Act::Format, Act::Ground, Act::New, Act::World, Act::Camera}) {
            reach(a);
            const ui::Box b = Z.boxOf(S, a);
            OK(b.w > 80 && b.y >= tape.y + tape.h && b.x >= 0 && b.x + b.w <= static_cast<float>(W) && b.y + b.h <= static_cast<float>(H));
        }
    }
    // uma família fecha com a seta, com o botão de voltar e quando se escolhe outra coisa
    OK(act(Act::Sounds) && act(Act::Shut) && Z.boxOf(S, Act::Shut).w == 0 && act(Act::Others) && Z.boxOf(S, Act::Twice).w > 0);
    picture(S, "editor_alto_mais");
    Z.back(S);
    OK(R.chosen && Z.boxOf(S, Act::Twice).w == 0 && act(Act::Others));
    { const int64_t was = R.chosen; R.chosen = 0; OK(Z.boxOf(S, Act::Shut).w == 0 && Z.boxOf(S, Act::Words).w > 0); R.chosen = was; at(S, Z.boxOf(S, Act::Shut)); }
    OK(act(Act::Filter) && act(Act::Pick, 1));
    picture(S, "editor_alto_filtros");
    OK(act(Act::Swap));
    picture(S, "editor_alto_ajustes");
    OK(act(Act::Export));
    run();
    picture(S, "editor_alto_exportar");
    D->back(t); run();
    OK(Z.on() && act(Act::Adjust));
    // virar o telemóvel a meio: fica tudo como estava, e as ferramentas passam para o lado
    {
        const auto was = R.film();
        const int64_t who = R.chosen, needle = R.needle();
        for (const bool flat : {true, false, true}) {
            W = flat ? 1640 : 720; H = flat ? 720 : 1640;
            S.setViewport(W, H); U.layout(W, H);
            run();
            OK(film::encode(R.film()) == film::encode(was) && R.chosen == who && R.needle() == needle && Z.tinting() == 2);
            for (const Act a : {Act::Pick, Act::Swap, Act::Slider, Act::Done, Act::Shut, Act::Filter}) {
                ui::Box b = Z.boxOf(S, a);
                if (a == Act::Pick) for (int i = 0; b.w == 0 && i < grade::kKnobs; ++i) b = Z.boxOf(S, a, i);
                OK(b.w > 0 && b.x >= 0 && b.y >= 0 && b.x + b.w <= static_cast<float>(W) && b.y + b.h <= static_cast<float>(H));
            }
            if (flat) picture(S, "editor_virado");
        }
    }
    // as batidas: uma música de duas por segundo, os pontos na fita, e um pedaço que se leva agarra-se a elas
    {
        sound::Heard h;
        h.name = "som";
        std::vector<int16_t> px(static_cast<size_t>(sound::kRate) * 24);
        for (size_t i = 0; i < px.size() / 2; ++i) { const float k = static_cast<float>(i % (sound::kRate / 2)) / sound::kRate; px[i * 2] = px[i * 2 + 1] = static_cast<int16_t>(18000.f * std::exp(-k * 18.f) * std::sin(400.f * k)); }
        OK(h.pcm->begin("/tmp") && h.pcm->add(px.data(), sound::kRate * 12));
        h.pcm->end(true);
        h.file.assign(4096, 1);
        const size_t songs = S.document().tracks.size();
        OK(S.addSound(h, 0) >= 0 && S.document().tracks.size() == songs + 1);
        const pdoc::Clip c = S.document().tracks.back().clips[0];
        int64_t song = 0;
        R.edit(S, [&](film::Film& f) {
            film::Piece p;
            p.id = song = 9001; p.kind = film::Sound; p.source = c.blob; p.start = 0; p.length = p.total = c.length;
            film::Lane l; l.sound = true; l.pieces.push_back(p); f.lanes.resize(1); f.lanes.push_back(l);
            return true;
        });
        run();
        R.chosen = song;
        OK(R.piece(song) && act(Act::Beats) && R.piece(song)->beats);
        for (int i = 0; i < 400 && Z.listening(); ++i) { run(1); std::this_thread::sleep_for(std::chrono::milliseconds(5)); }
        const std::vector<int64_t> at_ = Z.beatsOf(S, *R.piece(song));
        OK(!Z.listening() && at_.size() > 20);
        for (const int64_t b : at_) OK(std::llabs((b + sound::kRate / 4) % (sound::kRate / 2) - sound::kRate / 4) < sound::kRate / 40);
        OK(film::snap(R.film(), at_[5] + 700, 1000, 0, {}, at_) == at_[5]);
        picture(S, "editor_batidas");
        OK(act(Act::Beats) && !R.piece(song)->beats && Z.beatsOf(S, *R.piece(song)).empty());
    }
    OK(D->leave(t));
    std::puts("studio_editor_test OK");
    return 0;
}
