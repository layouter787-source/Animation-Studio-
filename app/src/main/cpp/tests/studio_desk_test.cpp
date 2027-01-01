// Os projetos, do princípio ao fim, como quem usa a app: criar, desenhar, voltar, abrir, mudar o nome, duplicar, apagar, recuperar.
// Com argumentos <letras.ttf> <pasta> guarda imagens dos ecrãs em .ppm.
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>
#include <thread>
#include <utime.h>

#include "pro_on.hpp"
#include "studio_desk.hpp"
using namespace studio;
using home::Btn;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

static int64_t t = 1000;
static std::string shots;
constexpr int W = 1640, H = 720;

static void shot(home::Home& h, const char* name) {
    std::vector<uint8_t> px(static_cast<size_t>(W) * H * 4, 0);
    h.layout(W, H);
    const auto at = std::chrono::steady_clock::now();
    h.draw(px.data(), W * 4);
    std::printf("%s: %.1f ms\n", name, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - at).count());
    for (size_t i = 3; i < px.size(); i += 4 * 997) CHECK(px[i] == 255);
    if (shots.empty()) return;
    std::ofstream f(shots + "/" + name + ".ppm", std::ios::binary);
    f << "P6\n" << W << " " << H << "\n255\n";
    for (size_t i = 0; i < px.size(); i += 4) f.write(reinterpret_cast<const char*>(&px[i]), 3);
}
static bool tap(home::Home& h, Btn b, int i = -1) {
    const ui::Box z = h.boxOf(b, i);
    if (z.w <= 0) return false;
    t += 300;
    h.tick(t);
    h.touch(app::Down, 1, z.x + z.w * 0.5f, z.y + z.h * 0.4f, t);
    h.touch(app::Up, 1, z.x + z.w * 0.5f, z.y + z.h * 0.4f, t + 30);
    return true;
}
static void type(home::Home& h, const std::string& text, bool done = true) {
    typing::Field* f = h.typing();
    CHECK(f != nullptr);
    if (!f) return;
    f->receive(text, text.size(), false);
    if (done) h.endTyping();
}
static ui::Ui U;
static void run(desk::Desk& d, app::Session& S, int n = 6) { for (int i = 0; i < n; ++i) { t += 16; S.tick(t); if (S.isOpen()) U.tick(S, t); d.tick(t); } }
static void line(app::Session& S, float x0, float y0, float x1, float y1) {
    t += 500;
    S.pointer(app::Down, 1, x0, y0, 1.f, t);
    for (int i = 1; i <= 30; ++i) S.pointer(app::Move, 1, x0 + (x1 - x0) * i / 30, y0 + (y1 - y0) * i / 30 + 50 * std::sin(i * 0.2f), 1.f, t += 8);
    S.pointer(app::Up, 1, x1, y1, 1.f, t += 8);
}
static std::string slurp(const std::string& p) { std::ifstream f(p, std::ios::binary); return std::string(std::istreambuf_iterator<char>(f), {}); }

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc > 2) shots = argv[2];
    const std::string root = "/tmp/studio_desk_" + std::to_string(::getpid());
    ::mkdir(root.c_str(), 0700);
    app::Session S;
    U.density = 2.f;
    U.loadFont(argc > 1 ? argv[1] : "/system/fonts/Roboto-Regular.ttf");
    S.setViewport(W, H);
    U.layout(W, H);

    // o projeto único das versões anteriores entra na estante, e o que tinha ficado como danificado também
    {
        app::Session old;
        CHECK(old.create(root + "/projeto.studio", 1920, 1080, 12));
        old.setViewport(W, H);
        line(old, 300, 200, 1200, 500);
        old.close();
        safety::keeper().settle(root + "/projeto.studio");
        std::string b = slurp(root + "/projeto.studio");
        for (size_t i = 60; i < 90; ++i) b[i] = 'x';
        std::ofstream(root + "/projeto.studio.danificado-123", std::ios::binary) << b;
    }
    proOn(root);
    auto D = std::make_unique<desk::Desk>(root, S, U);
    home::Home& h = D->home();
    h.layout(W, H);
    CHECK(D->atHome() && h.cards().size() == 2);
    CHECK(::access((root + "/projeto.studio").c_str(), F_OK) != 0);
    auto at = [&](const std::string& name) { for (size_t i = 0; i < h.cards().size(); ++i) if (h.cards()[i].name == name) return static_cast<int>(i); return -1; };
    CHECK(at("Projeto 1") >= 0 && at("Projeto por recuperar") >= 0);
    for (const char* name : {"Projeto 1", "Projeto por recuperar"}) {
        CHECK(tap(h, Btn::Card, at(name)));
        run(*D, S);
        CHECK(!D->atHome());
        size_t strokes = 0;
        if (S.isOpen()) for (const auto& d : S.project()->doc.drawings) strokes += d.second.strokes.size();
        CHECK(strokes == 1 && S.sheetW() == 1920);
        CHECK(S.rescued().ok == (std::string(name) != "Projeto 1"));
        if (std::string(name) == "Projeto 1") {  // no telemóvel sai-se à segunda vez, e só se for logo a seguir
            D->askTwice = true;
            CHECK(D->back(t) && !D->atHome());
            CHECK(D->back(t + 4000) && !D->atHome());
            CHECK(D->back(t + 5000) && D->atHome());
            D->askTwice = false;
        } else CHECK(D->back(t) && D->atHome());
    }

    // criar um TikTok com nome e 24 fps
    CHECK(tap(h, Btn::New) && h.page() == home::Page::New);
    CHECK(tap(h, Btn::Format, 1) && tap(h, Btn::Rate, 4) && tap(h, Btn::Name));
    CHECK(h.sheet() == home::Sheet::Write);
    CHECK(h.typing() && h.typing()->all && !h.typing()->digits);
    type(h, "Dança ", false);
    shot(h, "nome");
    CHECK(tap(h, Btn::Yes) && !h.typing());
    // à medida: só números, dentro dos limites
    CHECK(tap(h, Btn::Format, 4) && tap(h, Btn::Width) && h.typing()->digits);
    type(h, "9a999");
    CHECK(tap(h, Btn::Height));
    type(h, "3");
    // a velocidade que se quiser, de 1 a 60
    CHECK(tap(h, Btn::OwnRate) && h.typing()->digits);
    type(h, "999");
    CHECK(tap(h, Btn::OwnRate));
    shot(h, "velocidade");
    type(h, "18");
    CHECK(tap(h, Btn::Paper, 1) && tap(h, Btn::Mode, 1) && tap(h, Btn::Create));
    {
        const home::Want w = h.take();
        CHECK(w.puppet && w.fps == 18 && w.w == 4096 && w.h == 64 && w.name == "Dança" && w.paper == field::Guided);
    }
    CHECK(tap(h, Btn::Height));
    type(h, "");  // vazio não muda nada
    CHECK(tap(h, Btn::Format, 1));
    CHECK(tap(h, Btn::Format, 0) && tap(h, Btn::Paper, 2));
    shot(h, "novo-animacao");
    CHECK(tap(h, Btn::Format, 1) && tap(h, Btn::Paper, 0) && tap(h, Btn::Mode, 0));
    shot(h, "novo");
    CHECK(tap(h, Btn::Rate, 4));
    CHECK(tap(h, Btn::Create));
    run(*D, S, 1);
    CHECK(D->atHome() && !h.busyText().empty());  // primeiro o aviso, depois o trabalho
    shot(h, "a-criar");
    run(*D, S);
    CHECK(!D->atHome() && S.sheetW() == 1080 && S.sheetH() == 1920 && S.fps() == 24);
    const std::string id = D->current();
    CHECK(S.project()->doc.meta["name"] == "Dança" && S.project()->doc.meta["id"] == id);
    S.color = 0xFFD03050u;
    S.width = 40;
    line(S, 700, 150, 900, 600);
    line(S, 920, 200, 720, 550);
    S.addFrame();
    line(S, 700, 350, 940, 380);
    CHECK(S.dirty());
    // grava-se sozinho pouco depois de a mão parar, e não a meio de um traço
    for (int i = 0; i < 60; ++i) { t += 16; S.tick(t); }
    t += 5000;
    S.tick(t);
    CHECK(!S.dirty() && !S.unsaved());
    const std::vector<uint8_t> doc = pdoc::canonical(S.project()->doc);

    // a app morre aqui: abre-se de novo e está tudo
    const std::string file = D->shelf().file(id);
    safety::keeper().settle(file);
    const std::string bytes = slurp(file);
    CHECK(bytes == slurp(safety::copyOf(file)));
    {
        std::ofstream(root + "/x.studio", std::ios::binary) << bytes;
        app::Session again;
        CHECK(again.open(root + "/x.studio") && pdoc::canonical(again.project()->doc) == doc);
        again.close();
        safety::keeper().settle(root + "/x.studio");
        for (const char* k : {"", ".copia", ".info"}) std::remove((root + "/x.studio" + k).c_str());
    }

    // pelo menu volta-se à lista
    {
        const ui::Box m = U.boxOf(S, ui::Btn::Menu);
        U.touch(S, app::Down, 1, m.x + 9, m.y + 9, t += 500);
        U.touch(S, app::Up, 1, m.x + 9, m.y + 9, t += 30);
        const ui::Box b = U.boxOf(S, ui::Btn::Item, -1, 4);
        U.touch(S, app::Down, 1, b.x + 9, b.y + 9, t += 500);
        U.touch(S, app::Up, 1, b.x + 9, b.y + 9, t += 30);
        run(*D, S, 1);
        CHECK(D->atHome());
    }
    {   // as definições: a arrumação e a cor da interface, só na lista dos projetos
        using K = settings::Btn;
        settings::Settings& o = h.options();
        const auto mid = [](const ui::Box& q) { return std::pair<float, float>(q.x + q.w / 2, q.y + q.h / 2); };
        const auto put = [&](int a, float x, float y) { h.touch(a, 1, x, y, t += a == app::Down ? 500 : 16); };
        const auto hit = [&](K b, int i = 0) { const auto m = mid(o.boxOf(b, i)); put(app::Down, m.first, m.second); put(app::Up, m.first, m.second); };
        const auto pull = [&](std::pair<float, float> a, std::pair<float, float> b, bool drop = true) { put(app::Down, a.first, a.second); put(app::Move, (a.first + b.first) / 2, (a.second + b.second) / 2); put(app::Move, b.first, b.second); if (drop) put(app::Up, b.first, b.second); };
        const auto slot = [&](int i) { return mid(o.board().homes()[static_cast<size_t>(i)]); };
        const auto places = [&] { return o.choice().look.places; };
        const organize::Look before = U.look();
        const uint32_t bar = ui::theme::kBar;
        CHECK(tap(h, Btn::Settings) && h.page() == home::Page::Settings);
        shot(h, "definicoes");
        {   // segurar diz o nome e não carrega
            const auto m = mid(o.boxOf(K::Side, 3));
            put(app::Down, m.first, m.second);
            h.tick(t); CHECK(h.waiting()); h.tick(t += 500);
            shot(h, "definicoes-nome");
            put(app::Up, m.first, m.second);
            CHECK(!o.choice().look.right);
        }
        {   // a borracha por cima do pincel: antes de largar já se vê a troca; largar fora desfaz
            const auto a = slot(7), b = slot(6);
            pull(a, b, false);
            run(*D, S, 60);
            shot(h, "definicoes-troca");
            CHECK(std::fabs(mid(o.board().shown(6)).first - a.first) < 1 && o.choice().look == before);
            const auto c = mid(o.board().screen());
            put(app::Move, c.first, c.second); put(app::Up, c.first, c.second);
            run(*D, S, 60);
            CHECK(o.choice().look == before && std::fabs(mid(o.board().shown(6)).first - b.first) < 1);
            pull(slot(7), slot(6)); CHECK(places()[6] == 7 && places()[7] == 6);
            pull(slot(7), slot(6)); CHECK(o.choice().look == before);
            pull(slot(15), slot(3)); CHECK(places()[3] == 15 && places()[15] == 3);  // a cor também muda de sítio
            pull(slot(15), slot(3));
        }
        pull(slot(6), slot(4));   // o pincel vai para a timeline, no lugar do modo Studio
        pull(slot(12), slot(0));  // e o menu para o botão largo
        const ui::Box sc = o.board().screen(), mb = o.board().bar();
        pull(mid(mb), {mb.x + mb.w / 2, sc.y + sc.h - 10});
        run(*D, S, 60);
        const ui::Box mp = o.board().panel();
        pull({mp.x + 8, mp.y + 8}, {sc.x + sc.w - 30, mp.y + 8});
        run(*D, S, 60);
        CHECK(o.choice().look.bottom && o.choice().look.right && !h.moving());
        const ui::Box op = o.boxOf(K::Opacity);
        pull({op.x + 30, op.y + 20}, {op.x + op.w + 50, op.y + 20});
        CHECK(o.choice().look.opacity == organize::kLeast);
        hit(K::Tone, 8);
        CHECK(o.choice().tone.which == 8 && ui::theme::kBar != bar);
        hit(K::Accent, 4);
        CHECK(o.choice().tone.act == tones::kAccents[3].hue && o.choice().tone.which == 8 && ui::theme::kBlue == tones::actOf(25));  // o destaque não mexe na interface
        shot(h, "definicoes-vinho");
        hit(K::Accent, 0);
        CHECK(o.choice().tone.act == -1 && ui::theme::kBlue == tones::colors(tones::Tone{8, 0}).act);
        hit(K::Tone, 2);
        { const ui::Box q = o.boxOf(K::Hue), a = o.boxOf(K::AccentHue); pull({q.x + 20, q.y + 9}, {q.x + q.w * 0.6f, q.y + 9}); pull({a.x + 20, a.y + 9}, {a.x + a.w * 0.9f, a.y + 9}); }
        CHECK(o.choice().tone.which == tones::kOwn && o.choice().tone.day && o.choice().tone.act > 300);  // de um tema claro, a cor própria é clara
        shot(h, "definicoes-propria");
        CHECK(U.look() == before && U.tone == tones::Tone{});  // sem confirmar nada muda
        CHECK(h.back() && h.page() == home::Page::Projects && ui::theme::kBar == bar && U.look() == before);
        // confirmar: o ecrã a sério fica igual à pré-visualização
        CHECK(tap(h, Btn::Settings));
        h.draw(std::vector<uint8_t>(static_cast<size_t>(W) * H * 4).data(), W * 4);
        pull(slot(6), slot(4));
        hit(K::Side, 1); hit(K::Side, 3);
        run(*D, S, 60);
        const ui::Box hue = o.boxOf(K::Hue);
        pull({hue.x + 20, hue.y + 20}, {hue.x + hue.w * 0.45f, hue.y + 20});
        const auto brush = slot(4), rubber = slot(7), corner = std::pair<float, float>(o.board().screen().x, o.board().screen().y);
        const float k = o.board().k();
        hit(K::Done);
        CHECK(h.page() == home::Page::Projects && U.timelineBottom && U.toolsRight && U.tone.which == tones::kOwn && ui::theme::kBar != bar);
        shot(h, "lista-cor");
        CHECK(tap(h, Btn::Card, 0));
        run(*D, S);
        const auto real = mid(U.boxOf(S, ui::Btn::Eraser));
        CHECK(S.isOpen() && std::fabs((rubber.first - corner.first) / k - real.first) < 4 && std::fabs((rubber.second - corner.second) / k - real.second) < 4 &&
              std::fabs((brush.second - corner.second) / k - mid(U.boxOf(S, ui::Btn::Brush)).second) < 4);
        if (!shots.empty()) {
            std::vector<uint8_t> px(static_cast<size_t>(W) * H * 4, 90);
            S.render();
            std::copy(S.screen().begin(), S.screen().end(), px.begin());
            U.draw(px.data(), W * 4, S);
            std::ofstream f(shots + "/desenho-cor.ppm", std::ios::binary);
            f << "P6\n" << W << " " << H << "\n255\n";
            for (size_t i = 0; i < px.size(); i += 4) f.write(reinterpret_cast<const char*>(&px[i]), 3);
        }
        CHECK(D->leave(t));
        // repor volta tudo ao que veio
        CHECK(tap(h, Btn::Settings));
        hit(K::Reset); hit(K::Done);
        CHECK(U.look() == organize::Look{} && U.tone == tones::Tone{} && ui::theme::kBar == bar);
        // em todas as cores a letra lê-se, nos painéis e em cima da cor de ação
        for (int i = 0; i < tones::kOwn + 72; ++i) for (int act = -1; act < 360; act += 12) {
            const tones::Colors c = tones::colors(i < tones::kOwn ? tones::Tone{i, 0, false, act} : tones::Tone{tones::kOwn, (i - tones::kOwn) % 36 * 10, i >= tones::kOwn + 36, act});
            const auto on = [](uint32_t a, uint32_t b) { return tones::contrast(a, b); };
            CHECK(on(c.bar, c.ink) > 7 && on(c.cell, c.strong) > 5 && on(c.back, c.strong) > 7 && on(c.paper, c.ink) > 5 && on(c.dark, c.strong) > 7 && on(c.bar, c.soft) > 4 &&
                  on(c.back, c.soft) > 4.5f && on(c.bar, c.danger) > 4 && on(c.act, ui::theme::kWhite) > 3.8f && on(c.accent, c.dark) > 7 && on(c.accent, c.bar) > 4.5f);
        }
        // o tema claro, por dentro e por fora
        for (const int day : {2, 3}) {
            U.setTone(tones::Tone{day, 0, false, day == 2 ? 150 : -1});
            const std::string n = day == 2 ? "claro" : "papel";
            h.recover();
            shot(h, (n + "-lista").c_str());
            CHECK(tap(h, Btn::Settings));
            shot(h, (n + "-definicoes").c_str());
            CHECK(h.back() && tap(h, Btn::New));
            shot(h, (n + "-novo").c_str());
            CHECK(h.back() && tap(h, Btn::Card, 0));
            run(*D, S);
            const auto inside = [&](const char* what) {
                if (shots.empty()) return;
                std::vector<uint8_t> px(static_cast<size_t>(W) * H * 4, 90);
                S.render();
                std::copy(S.screen().begin(), S.screen().end(), px.begin());
                do U.draw(px.data(), W * 4, S); while (U.pending());
                std::ofstream f(shots + "/" + n + "-" + what + ".ppm", std::ios::binary);
                f << "P6\n" << W << " " << H << "\n255\n";
                for (size_t i = 0; i < px.size(); i += 4) f.write(reinterpret_cast<const char*>(&px[i]), 3);
            };
            const auto go = [&](ui::Btn b, int l = -1, int fr = -1, int64_t wait = 500) { const auto m = mid(U.boxOf(S, b, l, fr)); U.touch(S, app::Down, 1, m.first, m.second, t += wait); U.touch(S, app::Up, 1, m.first, m.second, t += 30); };
            S.render();
            CHECK(S.screen()[(static_cast<size_t>(H) - 3) * W * 4 + 4] > 150);  // à volta da folha também é claro
            inside("desenho");
            go(ui::Btn::Brush); inside("pinceis"); go(ui::Btn::Brush, -1, -1, 100); inside("tamanho"); go(ui::Btn::Advanced); go(ui::Btn::TuneTab, -1, 1); inside("afinar"); for (const int k : {0, 2, 4, 5}) { go(ui::Btn::TuneTab, -1, k); inside(("afinar" + std::to_string(k)).c_str()); } U.back(S);
            int soft = 0;
            while (library::kBrushes[soft].category != library::PENCIL) ++soft;
            U.restoreBrushes(S, library::kBrushes[soft].preset.id, 30.f, 1.f, "-", 24.f, 1.f);
            go(ui::Btn::Brush); go(ui::Btn::Brush, -1, -1, 100); go(ui::Btn::Advanced); for (const int k : {1, 2, 3, 4, 5}) { go(ui::Btn::TuneTab, -1, k); inside(("toques" + std::to_string(k)).c_str()); } U.back(S);
            go(ui::Btn::Swatch); inside("cores"); U.back(S);
            go(ui::Btn::Menu); inside("menu"); U.back(S);
            go(ui::Btn::Layer, S.layer()); inside("camada"); U.back(S);
            U.askExport(S); inside("exportar"); U.back(S);
            CHECK(D->leave(t));
        }
        U.setTone(tones::Tone{});
        h.recover();
    }
    D->finish();
    run(*D, S);
    CHECK(h.cards().size() == 3 && h.cards()[0].id == id && h.cards()[0].frames == 2 && h.cards()[0].fps == 24);
    cover::Picture pic;
    CHECK(cover::load(D->shelf().cover(id), &pic) && pic.w == 270 && pic.h == 480);
    size_t red = 0;
    for (size_t i = 0; i < pic.rgba.size(); i += 4) red += pic.rgba[i] > 180 && pic.rgba[i + 1] < 100;
    CHECK(red > 50);

    // mudar o nome, duplicar
    CHECK(tap(h, Btn::More, 0) && h.sheet() == home::Sheet::Menu);
    shot(h, "menu");
    CHECK(tap(h, Btn::Item, 1));
    type(h, "Salsa");
    CHECK(at("Salsa") >= 0);
    CHECK(tap(h, Btn::More, at("Salsa")) && tap(h, Btn::Item, 2));
    CHECK(h.busyText() == "A duplicar…");
    for (int i = 0; i < 500 && !h.busyText().empty(); ++i) { ::usleep(2000); run(*D, S, 1); }
    CHECK(at("Salsa (cópia)") >= 0 && h.cards().size() == 4);
    CHECK(tap(h, Btn::Card, at("Salsa (cópia)")));
    run(*D, S);
    CHECK(S.isOpen() && !S.rescued().ok && S.length() == 2 && S.project()->doc.meta["name"] == "Salsa (cópia)" && S.project()->doc.meta["id"] == D->current() && D->current() != id);
    line(S, 700, 300, 900, 300);  // mexer na cópia não mexe no original
    CHECK(D->leave(t));
    {
        app::Session o;
        CHECK(o.open(file) && !o.rescued().ok);
        size_t n = 0;
        for (const auto& d : o.project()->doc.drawings) n += d.second.strokes.size();
        CHECK(n == 3);
        CHECK(o.project()->doc.meta["name"] == "Salsa");
    }

    // apagar, recuperar, apagar para sempre
    CHECK(tap(h, Btn::More, at("Salsa")) && tap(h, Btn::Item, 5) && h.sheet() == home::Sheet::Discard);
    shot(h, "apagar");
    CHECK(tap(h, Btn::No, 0) || h.boxOf(Btn::No).w > 0);
    h.back();
    CHECK(h.sheet() == home::Sheet::None && at("Salsa") >= 0);
    CHECK(tap(h, Btn::More, at("Salsa")) && tap(h, Btn::Item, 5) && tap(h, Btn::Yes));
    CHECK(at("Salsa") < 0 && h.cards().size() == 3);
    CHECK(tap(h, Btn::Bin) && h.page() == home::Page::Bin && at("Salsa") == 0);
    shot(h, "apagados");
    CHECK(tap(h, Btn::Card, 0) && tap(h, Btn::Item, 0));
    CHECK(h.page() == home::Page::Projects && at("Salsa") >= 0);
    CHECK(tap(h, Btn::Card, at("Salsa")));
    run(*D, S);
    CHECK(S.isOpen() && !S.rescued().ok && S.length() == 2);
    CHECK(D->back(t));
    CHECK(tap(h, Btn::More, at("Salsa (cópia)")) && tap(h, Btn::Item, 5) && tap(h, Btn::Yes) && tap(h, Btn::Bin));
    shot(h, "apagados");
    CHECK(tap(h, Btn::Empty) && h.sheet() == home::Sheet::Empty);
    shot(h, "esvaziar");
    h.touch(app::Down, 1, W - 20, H - 20, t += 300);
    h.touch(app::Up, 1, W - 20, H - 20, t += 30);  // fora fecha, e nada se apaga
    CHECK(h.sheet() == home::Sheet::None && h.cards().size() == 1);
    CHECK(tap(h, Btn::Card, 0) && tap(h, Btn::Item, 1) && h.sheet() == home::Sheet::Destroy && tap(h, Btn::Yes));
    CHECK(h.cards().empty());
    CHECK(h.back() && !h.back());

    // o que foi apagado há 31 dias sai sozinho; o de há 29 fica
    {
        shelf::Shelf& shelf = D->shelf();
        const std::string other = h.cards()[static_cast<size_t>(at("Projeto por recuperar"))].id;
        CHECK(shelf.discard(other));
        const int64_t now = static_cast<int64_t>(std::time(nullptr));
        shelf.purge(now + 29 * 86400);
        CHECK(shelf.trash().size() == 1);
        shelf.purge(now + 31 * 86400);
        CHECK(shelf.trash().empty());
        h.refresh();
    }

    // o ficheiro estraga-se enquanto a app está fechada: ao abrir volta inteiro e avisa
    {
        safety::keeper().settle(file);
        std::string b = slurp(file);
        for (size_t i = b.size() / 3; i < b.size() / 3 + 400; ++i) b[i] = 'z';
        std::ofstream(file, std::ios::binary | std::ios::trunc) << b;
        CHECK(tap(h, Btn::Card, at("Salsa")));
        run(*D, S);
        CHECK(S.isOpen() && S.rescued().ok && S.rescued().whole && S.length() == 2);
        CHECK(D->leave(t));
        std::remove((D->shelf().file(id) + ".info").c_str());  // sem ficha continua na lista
        h.refresh();
        CHECK(h.cards().size() == 2);
    }

    // muitos projetos: a lista desliza, com embalo, e não se abre nada sem querer
    for (int i = 0; i < 30; ++i) {
        const std::string n = D->shelf().reserve();
        app::Session s;
        CHECK(s.create(D->shelf().file(n), i % 3 == 1 ? 1080 : 1920, i % 3 == 0 ? 1080 : i % 3 == 1 ? 1920 : 1080, 12, shelf::Shelf::birth(n, "Projeto " + std::to_string(i + 2))));
    }
    h.refresh();
    h.layout(W, H);
    run(*D, S);
    shot(h, "lista");
    shot(h, "lista-outra-vez");
    const float y0 = h.boxOf(Btn::Card, 0).y;
    h.touch(app::Down, 1, 400, 600, t += 100);
    for (int i = 1; i <= 10; ++i) h.touch(app::Move, 1, 400, 600.f - 30 * i, t += 8);
    h.touch(app::Up, 1, 400, 300, t += 8);
    CHECK(h.moving());
    double slowest = 0;
    std::vector<uint8_t> px(static_cast<size_t>(W) * H * 4);
    for (int i = 0; i < 200 && h.moving(); ++i) {
        t += 16;
        D->tick(t);
        const auto a = std::chrono::steady_clock::now();
        h.draw(px.data(), W * 4);
        if (i > 2) slowest = std::max(slowest, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count());
    }
    std::printf("a deslizar: a imagem mais lenta demorou %.1f ms\n", slowest);
    CHECK(!h.moving() && (h.boxOf(Btn::Card, 0).w <= 0 || h.boxOf(Btn::Card, 0).y < y0 - 250));
    CHECK(D->atHome() && h.take().kind == home::Want::None);

    // um vídeo que chega de outra app, na lista: faz um projeto com a folha, a velocidade e o tempo dele
    struct Clip : media::Reel {
        Clip() { name = "Praia"; w = 1080; h = 1920; for (int i = 0; i < 60; ++i) times.push_back(i * 100000 / 3); }
        bool load(size_t i, media::Loaded* o) override { o->file = {'V', static_cast<uint8_t>(i)}; o->img.w = 2; o->img.h = 2; o->img.rgba.assign(16, 200); o->w = 1080; o->h = 1920; return true; }
    };
    const auto settle = [&](const std::function<bool()>& done) { for (int i = 0; i < 2000 && !done(); ++i) { run(*D, S, 1); std::this_thread::sleep_for(std::chrono::milliseconds(1)); } CHECK(done()); };
    D->receive([] { return std::make_shared<Clip>(); }, t);
    CHECK(D->waiting());
    settle([&] { return !D->atHome() && !U.waitingImport(); });
    CHECK(S.sheetW() == 1080 && S.sheetH() == 1920 && S.fps() == 30 && S.project()->doc.length() == 60);
    bool film = false;
    for (const pdoc::Layer& l : S.project()->doc.layers) film = film || (l.name == "Praia" && l.frames.size() == 60);
    CHECK(film);
    // dentro de um projeto pergunta-se; "Projeto novo" grava e fecha este, e faz outro
    D->receive([] { return std::make_shared<Clip>(); }, t);
    settle([&] { return U.popup() == ui::Popup::Film && U.boxOf(S, ui::Btn::FilmProject).w > 0; });
    const ui::Box b = U.boxOf(S, ui::Btn::FilmProject);
    U.touch(S, app::Down, 1, b.x + b.w * 0.5f, b.y + b.h * 0.5f, t += 300);
    U.touch(S, app::Up, 1, b.x + b.w * 0.5f, b.y + b.h * 0.5f, t += 30);
    const std::string before = S.project()->path();
    run(*D, S, 1);
    settle([&] { return !D->atHome() && !U.waitingImport(); });
    CHECK(S.project()->path() != before && S.project()->doc.length() == 60);
    D->receive([] { return std::shared_ptr<media::Reel>(); }, t);  // um que não presta
    settle([&] { return !D->waiting(); });
    CHECK(U.popup() == ui::Popup::None && !D->atHome());

    // importar na lista: um vídeo, imagens (uma por frame) ou a ajuda para um ZIP; tudo vai para um projeto novo
    {
        struct Roll : media::Source {
            bool ok = false, asked = false, browsed = false;
            std::shared_ptr<std::vector<media::Entry>> all = std::make_shared<std::vector<media::Entry>>();
            std::shared_ptr<media::Thumb> look = std::make_shared<media::Thumb>();
            Roll() {
                all->push_back({7, "praia.mp4", 0, 2000});
                for (int i = 0; i < 40; ++i) all->push_back({100 + i, "gato " + std::to_string(i) + ".jpg", 0, -1});
                look->w = look->h = 8; look->rgba.assign(256, 170);
            }
            bool allowed() override { return ok; }
            void ask() override { asked = true; }
            void refresh() override {}
            void browse() override { browsed = true; }
            std::shared_ptr<media::Reel> video(const media::Entry&) override { return std::make_shared<Clip>(); }
            media::List list() override { return ok ? all : nullptr; }
            std::shared_ptr<const media::Thumb> thumb(int64_t) override { return look; }
            bool news() override { return false; }
            bool read(int64_t id, std::vector<uint8_t>* f) override { *f = {'C', 'R', static_cast<uint8_t>(id)}; return id != 105; }
        } roll;
        photo::others() = [](const uint8_t* d, size_t n, png::Image* img) {
            if (n < 3 || d[0] != 'C') return false;
            img->w = 640; img->h = 480; img->rgba.assign(640 * 480 * 4, 200);
            return true;
        };
        CHECK(D->leave(t));
        run(*D, S, 2);
        const size_t n0 = D->shelf().list().size(), bin0 = D->shelf().trash().size();
        h.photos = nullptr;
        CHECK(tap(h, Btn::Import) && h.sheet() == home::Sheet::None);
        h.photos = &roll;
        const auto part = [&](album::Part p) { return static_cast<int>(p); };
        CHECK(tap(h, Btn::Import) && h.sheet() == home::Sheet::From && tap(h, Btn::From, 0) && h.sheet() == home::Sheet::Album && roll.asked && h.boxOf(Btn::Photo, 0).w == 0);
        shot(h, "importar-autorizar");
        roll.ok = true;
        run(*D, S, 1);
        shot(h, "importar");
        CHECK(h.boxOf(Btn::Photo, 0).w > 0 && h.boxOf(Btn::Album, part(album::Part::Done)).w == 0);
        CHECK(h.back() && tap(h, Btn::Import));
        shot(h, "importar-de");
        CHECK(tap(h, Btn::From, 1) && h.sheet() == home::Sheet::Zip && tap(h, Btn::Files) && roll.browsed);
        shot(h, "importar-zip");
        CHECK(D->shelf().list().size() == n0 && D->shelf().trash().size() == bin0);  // não se mexeu em projeto nenhum
        CHECK(h.back() && h.sheet() == home::Sheet::From && tap(h, Btn::From, 0));
        // deslizar a galeria não escolhe nada nem mexe na lista por trás
        const float list0 = h.boxOf(Btn::Card, 0).y;
        const ui::Box z = h.boxOf(Btn::Photo, 7);
        h.touch(app::Down, 1, z.x + 20, z.y + 20, t += 100);
        for (int i = 1; i <= 8; ++i) h.touch(app::Move, 1, z.x + 20, z.y + 20 - 15.f * i, t += 8);
        h.touch(app::Up, 1, z.x + 20, z.y - 100, t += 8);
        CHECK(!h.moving() && h.boxOf(Btn::Card, 0).y == list0 && h.boxOf(Btn::Photo, 0).w == 0 && h.boxOf(Btn::Album, part(album::Part::Done)).w == 0);
        CHECK(h.back() && h.sheet() == home::Sheet::None);
        // um vídeo
        CHECK(tap(h, Btn::Import) && tap(h, Btn::From, 0) && tap(h, Btn::Photo, 0));
        run(*D, S, 1);
        settle([&] { return !D->atHome() && !U.waitingImport(); });
        CHECK(S.length() == 60 && S.fps() == 30 && S.sheetH() == 1920);
        CHECK(D->leave(t));
        run(*D, S, 2);
        // três imagens, pela ordem em que se tocam; a que não se abre não estraga as outras
        CHECK(tap(h, Btn::Import) && tap(h, Btn::From, 0) && tap(h, Btn::Photo, 3) && tap(h, Btn::Photo, 6) && tap(h, Btn::Photo, 1));
        shot(h, "importar-escolhidas");
        CHECK(tap(h, Btn::Album, part(album::Part::Done)));
        run(*D, S, 1);
        settle([&] { return !D->atHome() && !U.waitingImport(); });
        CHECK(S.length() == 3 && S.sheetW() * 3 == S.sheetH() * 4 && S.project()->doc.meta["name"] == "gato 2");
        CHECK(D->leave(t));
        run(*D, S, 2);
        CHECK(D->shelf().list().size() == n0 + 2);
        h.photos = nullptr;
        CHECK(tap(h, Btn::Card, at("Praia")));
        run(*D, S, 4);
        CHECK(!D->atHome() && S.length() == 60);
    }

    // exportar: o vídeo a partir do menu ⋮, o projeto a partir da lista, e o projeto que volta
    struct Box9 : out::Sink {
        int* frames; explicit Box9(int* f) : frames(f) {}
        bool start(int w, int h, int fps) override { return w == 1080 && h == 1920 && fps == 30; }
        bool frame(const std::vector<uint8_t>& p, int hold) override { *frames += hold; return p.size() == size_t{1080} * 1920 * 4; }
        bool finish() override { return true; }
    };
    struct Phone : out::Device {
        std::string zip, name; int frames = 0; bool can = true;
        bool ready() override { return can; }
        std::unique_ptr<out::Sink> film(const std::string& n) override { name = n; frames = 0; return std::make_unique<Box9>(&frames); }
        std::string room() override { return dir; }
        bool keep(const std::string& path, const std::string& n) override { name = n; kept = path + ".copia"; std::ifstream a(path, std::ios::binary); std::ofstream b(kept, std::ios::binary); b << a.rdbuf(); return true; }
        std::string dir, kept;
        bool project(const std::string& file, const std::string& n) override { name = n; return zip::pack(zip, media::ZipReel::kProject, file); }
    } phone;
    phone.zip = root + "/saida.zip";
    phone.dir = root;
    D->device = &phone;
    int painted = 0, ended = 0;
    D->paint = [&](app::Session&, int64_t, const Xform&, int w, int hh, bool, std::vector<uint8_t>* p) { ++painted; p->assign(static_cast<size_t>(w) * hh * 4, 9); return true; };
    D->painted = [&] { ++ended; };
    const auto press = [&](ui::Btn b, int frame = -1) {
        const ui::Box z = U.boxOf(S, b, -1, frame);
        if (z.w <= 0) return false;
        U.touch(S, app::Down, 1, z.x + z.w * 0.5f, z.y + z.h * 0.5f, t += 300);
        U.touch(S, app::Up, 1, z.x + z.w * 0.5f, z.y + z.h * 0.5f, t += 30);
        return true;
    };
    const auto screen = [&](const char* name) {
        if (shots.empty()) return;
        std::vector<uint8_t> px(static_cast<size_t>(W) * H * 4, 90);
        U.draw(px.data(), W * 4, S);
        std::ofstream f(shots + "/" + name + ".ppm", std::ios::binary);
        f << "P6\n" << W << " " << H << "\n255\n";
        for (size_t i = 0; i < px.size(); i += 4) f.write(reinterpret_cast<const char*>(&px[i]), 3);
    };
    CHECK(press(ui::Btn::Menu) && U.popup() == ui::Popup::Main);
    screen("menu-projeto");
    CHECK(press(ui::Btn::Item, 3) && U.popup() == ui::Popup::Export);
    screen("exportar");
    CHECK(press(ui::Btn::ExportSide, 1) && U.exportSide == 720 && press(ui::Btn::ExportSide, 2) && U.exportSide == 1080);
    phone.can = false;
    CHECK(U.exportKind == ui::Ui::Out::Film && !press(ui::Btn::ExportClear) && press(ui::Btn::ExportGo));
    run(*D, S, 1);
    CHECK(U.popup() == ui::Popup::None && !D->exporting());
    phone.can = true;
    U.askExport(S);
    const uint64_t untouched = S.revision();
    const int64_t at0 = S.frame();
    CHECK(press(ui::Btn::ExportGo));
    run(*D, S, 1);
    CHECK(D->exporting() && U.popup() == ui::Popup::Exporting);
    screen("a-exportar");
    CHECK(U.touch(S, app::Down, 1, 800, 700, t) && U.touch(S, app::Up, 1, 800, 700, t + 20));  // a folha não se toca
    settle([&] { return !D->exporting() && U.popup() == ui::Popup::None; });
    CHECK(phone.frames == 60 && painted == 60 && ended == 1 && phone.name == "Praia" && S.revision() == untouched && S.frame() == at0);
    screen("exportado");
    const auto told = [&](int64_t at) {  // a mensagem em baixo, a meio
        U.tick(S, at);
        std::vector<uint8_t> px(static_cast<size_t>(W) * H * 4, 90);
        U.draw(px.data(), W * 4, S);
        return px[(static_cast<size_t>(H - 78) * W + W / 2) * 4] != 90;
    };
    CHECK(told(t + 2900) && !told(t + 3100));  // sai sozinha ao fim de 3 s
    // parar
    U.askExport(S);
    CHECK(press(ui::Btn::ExportGo));
    run(*D, S, 3);
    CHECK(D->exporting() && D->back(t));
    run(*D, S, 1);
    CHECK(!D->exporting() && U.popup() == ui::Popup::None && !D->atHome() && ended == 2);
    // em imagens: um GIF e um ZIP de PNG, sem o papel e com as guias
    U.askExport(S);
    CHECK(press(ui::Btn::ExportKind, 1) && U.exportHeight() == 720 && press(ui::Btn::ExportSide, 0) && U.exportHeight() == 480 && press(ui::Btn::ExportClear) && U.exportClear);
    screen("exportar-gif");
    CHECK(press(ui::Btn::ExportGo));
    settle([&] { return !D->exporting() && U.popup() == ui::Popup::None; });
    CHECK(phone.name == "Praia.gif" && std::filesystem::file_size(phone.kept) > 500 && !std::filesystem::exists(root + "/imagem.gif"));
    U.askExport(S);
    CHECK(press(ui::Btn::ExportKind, 2) && press(ui::Btn::ExportGuides) && U.exportGuides && press(ui::Btn::ExportGo));
    settle([&] { return !D->exporting() && U.popup() == ui::Popup::None; });
    {
        zip::Archive a;
        CHECK(phone.name == "Praia.zip" && a.open(phone.kept) && a.list().size() == 60 && a.list()[59].name == "frame_0060.png");
    }
    U.exportSide = 1080; U.exportGuides = U.exportClear = false;
    // o projeto, a partir da lista
    CHECK(D->leave(t));
    run(*D, S, 2);
    const size_t before9 = D->shelf().list().size();
    CHECK(tap(h, Btn::More, at("Praia")) && tap(h, Btn::Item, 4));
    run(*D, S, 4);
    CHECK(!D->atHome() && U.popup() == ui::Popup::Export && press(ui::Btn::ExportKind, 3) && press(ui::Btn::ExportGo));
    settle([&] { return !D->exporting() && U.popup() == ui::Popup::None; });
    CHECK(D->leave(t));
    D->receive([&] { return media::ZipReel::open(phone.zip, "Praia de volta"); }, t);
    settle([&] { return !D->atHome(); });
    CHECK(S.length() == 60 && S.fps() == 30 && !S.rescued().ok && S.project()->doc.meta["name"] == "Praia de volta" && S.project()->doc.meta["id"] == D->current());
    CHECK(D->leave(t) && D->shelf().list().size() == before9 + 1);
    // um ZIP que diz ser um projeto e não é
    { std::ofstream f(root + "/lixo", std::ios::binary); f << std::string(5000, 'x'); }
    CHECK(zip::pack(phone.zip, media::ZipReel::kProject, root + "/lixo"));
    D->receive([&] { return media::ZipReel::open(phone.zip, "Lixo"); }, t);
    settle([&] { return !D->waiting(); });
    CHECK(D->atHome() && D->shelf().list().size() == before9 + 1);

    // folha de animação: na lista conta o quadro, e a ficha chega para a refazer se o ficheiro se perder
    {
        h.show();
        CHECK(tap(h, Btn::New) && tap(h, Btn::Format, 0) && tap(h, Btn::Paper, 2) && tap(h, Btn::Create));
        run(*D, S, 6);
        const field::Field f = field::make(1920, 1080, field::Animation);
        CHECK(!D->atHome() && S.sheetW() == f.w && S.sheetH() == f.h && S.field().fy == f.fy && S.field().shown);
        CHECK(D->leave(t) && h.cards()[0].w == 1920 && h.cards()[0].h == 1080);
        std::map<std::string, std::string> m;
        CHECK(pstore::Project::readInfo(D->shelf().file(h.cards()[0].id), &m) && field::fromMeta(m, f.w, f.h).fy == f.fy);
        const std::string gone = h.cards()[0].id;
        CHECK(D->shelf().discard(gone) && D->shelf().destroy(gone));
        h.show();
    }
    // pastas: criar, pôr projetos lá dentro (a arrastar e pelo menu), entrar, criar lá, tirar, mudar o nome e apagar sem perder nada
    {
        const auto mid = [&](const ui::Box& b) { return std::make_pair(b.x + b.w * 0.5f, b.y + b.h * 0.4f); };
        const auto carry = [&](int i, std::pair<float, float> to, const char* name = nullptr) {
            const auto from = mid(h.boxOf(Btn::Card, i));
            h.touch(app::Down, 1, from.first, from.second, t += 300);
            h.tick(t += 500);
            CHECK(h.sheet() == home::Sheet::None);  // na mão, sem menu a tapar as pastas
            if (name) shot(h, "pasta-na-mao");
            for (int k = 1; k <= 5; ++k) h.touch(app::Move, 1, from.first + (to.first - from.first) * k / 5, from.second + (to.second - from.second) * k / 5, t += 16);
            CHECK(h.sheet() == home::Sheet::None);
            if (name) shot(h, name);
            h.touch(app::Up, 1, to.first, to.second, t += 16);
        };
        h.show();
        {  // segurar e largar no mesmo sítio: o menu
            const auto at = mid(h.boxOf(Btn::Card, 0));
            h.touch(app::Down, 1, at.first, at.second, t += 300);
            h.tick(t += 500);
            h.touch(app::Move, 1, at.first + 3, at.second + 2, t += 16);
            h.touch(app::Up, 1, at.first + 3, at.second + 2, t += 16);
            CHECK(h.sheet() == home::Sheet::Menu && h.back() && h.sheet() == home::Sheet::None);
        }
        const size_t whole = D->shelf().list().size();
        CHECK(h.cards().size() == whole && h.folders().empty() && whole >= 3);
        CHECK(tap(h, Btn::NewFolder) && h.typing());
        shot(h, "pasta-nome");
        type(h, "Vídeos do Zé");
        CHECK(h.folders().size() == 1 && h.folders()[0].is.name == "Vídeos do Zé" && h.folders()[0].count == 0);
        const std::string first = h.cards()[0].id, second = h.cards()[1].id;
        carry(0, mid(h.boxOf(Btn::Folder, 0)), "pasta-arrastar");
        CHECK(h.cards().size() == whole - 1 && h.folders()[0].count == 1 && h.folders()[0].first[0].id == first);
        CHECK(tap(h, Btn::More, 0) && tap(h, Btn::Item, 3) && h.sheet() == home::Sheet::Move);
        shot(h, "pasta-mudar");
        CHECK(tap(h, Btn::Place, 1) && h.cards().size() == whole - 2 && h.folders()[0].count == 2);
        shot(h, "pastas");
        // largar num sítio qualquer não muda nada; largar sem puxar deixa o menu
        carry(0, {W * 0.5f, 20.f});
        CHECK(h.cards().size() == whole - 2 && h.sheet() == home::Sheet::None);
        // lá dentro
        CHECK(tap(h, Btn::Folder, 0) && h.cards().size() == 2 && h.folders().empty());
        shot(h, "pasta-dentro");
        CHECK(tap(h, Btn::Card, 0));
        run(*D, S);
        CHECK(!D->atHome() && D->leave(t) && h.cards().size() == 2);  // ao sair do projeto volta-se à pasta
        CHECK(tap(h, Btn::New) && tap(h, Btn::Create));
        run(*D, S);
        CHECK(!D->atHome() && D->leave(t) && h.cards().size() == 3);
        carry(0, {W * 0.5f, 20.f}, "pasta-tirar");
        CHECK(h.cards().size() == 2);
        CHECK(h.back() && h.folder().empty() && h.cards().size() == whole - 1 && !h.back());
        // duplicar, apagar e recuperar ficam na pasta
        CHECK(tap(h, Btn::Folder, 0));
        const std::string kept = h.cards()[0].id;
        CHECK(tap(h, Btn::More, 0) && tap(h, Btn::Item, 5) && tap(h, Btn::Yes) && h.cards().size() == 1);
        CHECK(D->shelf().restore(kept));
        h.refresh();
        CHECK(h.cards().size() == 2);
        CHECK(h.back());
        // um projeto em cima de outro: pasta com os dois; desistir do nome não faz nada
        const size_t loose = h.cards().size();
        CHECK(loose >= 2);
        carry(0, mid(h.boxOf(Btn::Card, 1)), "pasta-juntar");
        CHECK(h.typing() && tap(h, Btn::No, -1) == true);
        h.back();
        CHECK(h.folders().size() == 1 && h.cards().size() == loose);
        carry(0, mid(h.boxOf(Btn::Card, 1)));
        h.endTyping();
        CHECK(h.folders().size() == 2 && h.cards().size() == loose - 2);
        const int pair = h.folders()[0].is.name == "Pasta 1" ? 0 : 1;
        CHECK(h.folders()[static_cast<size_t>(pair)].count == 2);
        CHECK(tap(h, Btn::FolderMore, pair) && tap(h, Btn::Item, 1));
        type(h, "Curtas");
        CHECK(h.folders()[static_cast<size_t>(pair)].is.name == "Curtas");
        CHECK(tap(h, Btn::FolderMore, pair) && tap(h, Btn::Item, 2) && h.sheet() == home::Sheet::Break);
        shot(h, "pasta-apagar");
        CHECK(tap(h, Btn::Yes) && h.folders().size() == 1 && h.cards().size() == loose && D->shelf().list().size() == whole + 1);
        CHECK(shelf::Shelf(root).folders().size() == 1);
        CHECK(!D->shelf().dropFolder("../projetos") && !D->shelf().put(second, "f0-nada"));
    }

    D.reset();
    S.close();
    const std::string rm = "rm -rf '" + root + "'";
    CHECK(std::system(rm.c_str()) == 0);
    std::printf(fails ? "%d falhas\n" : "studio_desk_test OK\n", fails);
    return fails ? 1 : 0;
}
