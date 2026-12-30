#include <chrono>
#include <thread>
// Os tutoriais: um aprendiz faz todas as lições a seguir só o que o ecrã lhe mostra (o botão marcado e o dedo animado). Se um botão mudar
// de sítio ou um passo deixar de se poder cumprir, falha aqui. Com <letras.ttf> <pasta> guarda imagens.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <unistd.h>

#include "pro_on.hpp"
#include "studio_desk.hpp"
using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)
constexpr int W = 1640, H = 720;
static int64_t t = 1000;

int main(int argc, char** argv) {
    if (argc > 3) lang::state().chosen = std::atoi(argv[3]);
    const std::string root = "/tmp/studio_learn_" + std::to_string(::getpid());
    std::filesystem::create_directories(root);
    app::Session S;
    ui::Ui U;
    if (argc > 1) U.loadFont(argv[1]);
    U.density = 2.f;
    S.dp = 2.f;
    S.setViewport(W, H);
    U.layout(W, H);
    proOn(root);
    desk::Desk d(root, S, U);
    d.home().layout(W, H);
    std::vector<uint8_t> px(static_cast<size_t>(W) * H * 4, 90);
    const auto keep = [&](const std::string& name) {
        if (argc < 3) return;
        std::ofstream f(std::string(argv[2]) + "/" + name + ".ppm", std::ios::binary);
        f << "P6 " << W << " " << H << " 255\n";
        for (size_t i = 0; i < px.size(); i += 4) f.write(reinterpret_cast<const char*>(&px[i]), 3);
    };
    const auto paint = [&] {
        if (!S.isOpen()) { d.home().draw(px.data(), W * 4); return; }
        S.render();
        std::copy(S.screen().begin(), S.screen().end(), px.begin());
        U.draw(px.data(), W * 4, S);
    };
    struct Mic : sound::Microphone {  // quem fala é o relógio do teste
        std::function<void(const float*, int, double)> in;
        void start(std::function<void(const float*, int, double)> to) override { in = std::move(to); }
        void stop() override { in = nullptr; }
        void speak(int64_t now) { if (!in) return; std::vector<float> s(sound::kRate / 25); for (size_t i = 0; i < s.size(); ++i) s[i] = 0.2f * std::sin(static_cast<float>(i) * 0.05f); in(s.data(), static_cast<int>(s.size()), static_cast<double>(now - 40)); }
    };
    auto made = std::make_unique<Mic>();
    Mic* const mic = made.get();
    U.voice().microphone(std::move(made));
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    const auto run = [&](int ms) { for (int i = 0; i < ms; i += 40) { t += 40; mic->speak(t); S.tick(t); if (S.isOpen()) U.tick(S, t); d.tick(t); } };
    const auto feed = [&](int action, int id, float x, float y) {
        if (d.atHome()) { d.home().touch(action, id, x, y, t); return; }
        if ((!S.strokeActive() || U.holding()) && U.touch(S, action, id, x, y, t)) return;
        if (!U.holding()) S.pointer(action, id, x, y, 1.f, t);
    };
    const auto tap = [&](float x, float y) { feed(app::Down, 1, x, y); t += 40; feed(app::Up, 1, x, y); t += 40; };
    const auto tapBox = [&](const ui::Box& b) { CHECK(b.w > 0); tap(b.x + b.w * 0.5f, b.y + b.h * 0.5f); };
    const auto drag = [&](float x0, float y0, float x1, float y1) {
        feed(app::Down, 1, x0, y0);
        for (int i = 1; i <= 12; ++i) { t += 16; feed(app::Move, 1, x0 + (x1 - x0) * static_cast<float>(i) / 12.f, y0 + (y1 - y0) * static_cast<float>(i) / 12.f); }
        t += 16;
        feed(app::Up, 1, x1, y1);
    };
    const auto at = [&](float u, float v, float* x, float* y) { if (U.studio().on()) U.studio().view(S).apply(u * static_cast<float>(S.field().fw), v * static_cast<float>(S.field().fh), x, y); else S.view().apply(u * static_cast<float>(S.sheetW()), v * static_cast<float>(S.sheetH()), x, y); };
    const auto away = [&] { tap(W * 0.5f, H - 12.f); };  // fora de qualquer painel
    using learn::Show;
    const auto& all = learn::lessons();
    CHECK(d.home().boxOf(home::Btn::Learn).w > 0);
    tapBox(d.home().boxOf(home::Btn::Learn));
    CHECK(d.home().page() == home::Page::Learn);
    paint(); keep("aprender0");
    // aqui não há galeria: o que se pede ao telemóvel fica só pelo toque
    const auto rare = [&] { return std::to_string(U.penLists.mine.size()) + " " + std::to_string(U.penLists.tunes.size()) + " " + std::to_string(U.inks.mine.size()) + " " + std::to_string(S.drawMode) + " " + std::to_string(S.dropMs) + " " + std::to_string(S.onionBefore) + " " + std::to_string(S.onionAfter) + " " + std::to_string(S.wandLoose) + " " + std::to_string(S.smoothing) + " " + std::to_string(S.stabilizer) + " " + std::to_string(S.opacity) + " " + std::to_string(U.frameWidth) + " " + std::to_string(U.timelineBottom) + std::to_string(U.toolsRight) + std::to_string(S.onion) + std::to_string(U.exportClear) + std::to_string(static_cast<int>(U.exportKind)); };
    const std::string own = rare();
    const std::string only = std::getenv("SO") ? std::getenv("SO") : "";
    const auto brush = S.brush; const auto color = S.color; const auto width = S.width;
    for (int l = 0; l < static_cast<int>(all.size()); ++l) {
        const learn::Lesson& lesson = all[static_cast<size_t>(l)];
        const std::string id = lesson.id;
        if (!only.empty() && id != only) continue;
        if (learn::solid(lesson.paper)) continue;  // fazem-se no studio_sector_test
        CHECK(!d.home().knows(id));
        if (const home::Sector to = lesson.paper == learn::Paper::Photo ? home::Sector::Photo : home::Sector::Motion; d.home().sector() != to) {  // cada setor tem as suas
            d.home().back(); run(1000);
            tapBox(d.home().boxOf(home::Btn::Sector, static_cast<int>(to))); run(1000);
            tapBox(d.home().boxOf(home::Btn::Learn)); run(1000);
            CHECK(d.home().sector() == to && d.home().page() == home::Page::Learn);
        }
        d.home().tick(t);
        ui::Box card = d.home().boxOf(home::Btn::Lesson, l);
        for (int k = 0; k < 60 && (card.w <= 0 || card.y + card.h > H); ++k) {  // devagar, para a lista não fugir
            drag(W * 0.5f, H * 0.7f, W * 0.5f, H * 0.55f);
            run(1000);
            card = d.home().boxOf(home::Btn::Lesson, l);
        }
        tapBox(card);
        run(200);
        CHECK(!d.atHome() && U.coach().on() && d.shelf().list().empty());
        for (int s = 0; s < static_cast<int>(lesson.steps.size()); ++s) {
            CHECK(U.coach().step() == s);
            if (U.coach().step() != s) break;
            run(120);
            const learn::Step& step = lesson.steps[static_cast<size_t>(s)];
            paint();
            if (s < 14) keep(id + std::to_string(s));
            const ui::Box b = U.spotBox(S, step.spot), c = U.coach().card();
            if (step.spot != learn::Spot::None && b.w <= 0) std::printf("%s, passo %d: o botão não se vê\n", id.c_str(), s);
            CHECK(step.spot == learn::Spot::None || b.w > 0);
            if (step.spot != learn::Spot::None && b.w <= 0) break;
            // o cartão está no ecrã e não tapa o que se tem de tocar
            CHECK(c.x >= 0 && c.y >= 0 && c.x + c.w <= W && c.y + c.h <= H);
            if (b.w > 0) CHECK(c.x >= b.x + b.w || b.x >= c.x + c.w || c.y >= b.y + b.h || b.y >= c.y + c.h);
            const float bx = b.x + b.w * 0.5f, by = b.y + b.h * 0.5f;
            const auto fill = [&] {
                if (id == "pinceis" && s == 1) { ui::Box z{}; for (int i = 1; i < 400 && z.w <= 0; ++i) z = U.boxOf(S, ui::Btn::BrushItem, -1, i); tapBox(z); }
                else if (id == "pinceis" && s == 4) { const ui::Box z = U.boxOf(S, ui::Btn::Slider); drag(z.x + z.w * 0.3f, z.y + z.h * 0.5f, z.x + z.w * 0.8f, z.y + z.h * 0.5f); }
                else if (id == "cores" && s == 1) { const ui::Box z = U.boxOf(S, ui::Btn::Wheel); drag(z.x + z.w * 0.5f, z.y + z.h * 0.45f, z.x + z.w * 0.6f, z.y + z.h * 0.35f); }
                else if (id == "som" && s == 1) tapBox(U.coach().keyBox(1));
                else if (step.spot == learn::Spot::MoveKey) drag(b.x + 16.f, by, b.x + 180.f, by);
                else if (id == "efeitos") { const ui::Box z = U.boxOf(S, ui::Btn::Wheel); drag(z.x + z.w * 0.5f, z.y + z.h * 0.45f, z.x + z.w * 0.6f, z.y + z.h * 0.35f); tap(30, H - 12.f); }
                else if (id == "texto" || id == "letreiro") { U.typed(S, "Olá", 4, false); tap(W * 0.5f, H * 0.6f); }
                else if (id == "exportar" || id == "foto-exportar" || id == "importar" || id == "cenario3d") away();
                else { std::printf("%s, passo %d: o aprendiz não sabe\n", id.c_str(), s); ++fails; }
            };
            switch (step.show) {
                case Show::Press:
                    if (id == "som" && s == 1) { fill(); break; }
                    if (b.w > 0) tap(bx, by); else { float x, y; at(step.way[0], step.way[1], &x, &y); tap(x, y); }
                    if (step.spot == learn::Spot::FilmList) { run(80); tapBox(U.spotBox(S, step.spot)); }  // primeiro "animações", depois uma delas
                    for (int k = 0; k < 3 && U.studio().on() && U.studio().edits() && b.w > 0; ++k) {  // está dentro de uma família: abre-se, e o dedo passa a mostrar a ferramenta
                        run(900);
                        const ui::Box z = U.spotBox(S, step.spot);
                        if (U.coach().step() != s || U.coach().finished() || z.w <= 0) break;
                        tapBox(z);
                    }
                    break;
                case Show::Twice: tap(bx, by); tap(bx, by); break;
                case Show::Still: { float x, y; at(step.way[0], step.way[1], &x, &y); const int had = S.drops(); feed(app::Down, 1, x, y); run(2400); feed(app::Up, 1, x, y); for (int k = 0; k < 100 && S.drops() == had; ++k) { std::this_thread::sleep_for(std::chrono::milliseconds(20)); run(20); } run(200); break; }
                case Show::Pull: drag(bx, by, bx + (step.spot == learn::Spot::Cell ? 130.f : 220.f), by); break;
                case Show::Back: drag(bx, by, bx - (step.spot == learn::Spot::FilmEnd ? 40.f : 140.f), by); break;
                case Show::Down: drag(bx, by, bx, by + 80.f); break;
                case Show::Carry: feed(app::Down, 1, bx, by); run(600); for (int i = 1; i <= 12; ++i) { t += 16; feed(app::Move, 1, bx + 15.f * static_cast<float>(i), by); } run(80); feed(app::Up, 1, bx + 180.f, by); break;
                case Show::Fill: { float x, y; at(step.way[0], step.way[1], &x, &y); drag(bx, by, x, y); break; }
                case Show::Two: case Show::Three: {
                    float x, y;
                    at(step.way[0], step.way[1], &x, &y);
                    const int n = step.show == Show::Two ? 2 : 3;
                    for (int i = 0; i < n; ++i) feed(app::Down, i + 1, x + 60.f * static_cast<float>(i), y);
                    t += 60;
                    for (int i = 0; i < n; ++i) feed(app::Up, i + 1, x + 60.f * static_cast<float>(i), y);
                    break;
                }
                case Show::Spread: {
                    float x = bx, y = by;
                    if (!step.way.empty()) at(step.way[0], step.way[1], &x, &y);
                    feed(app::Down, 1, x - 50, y); feed(app::Down, 2, x + 50, y);
                    for (int i = 1; i <= 10; ++i) { t += 16; feed(app::Move, 1, x - 50 - 12.f * static_cast<float>(i), y); feed(app::Move, 2, x + 50 + 12.f * static_cast<float>(i), y); }
                    feed(app::Up, 1, x - 170, y); feed(app::Up, 2, x + 170, y);
                    break;
                }
                case Show::Draw: {
                    if (U.popup() != ui::Popup::None) away();
                    t += 400;
                    float x = 0, y = 0;
                    for (size_t i = 0; i + 1 < step.way.size(); i += 2) {
                        const size_t was = i ? i - 2 : 0;
                        for (int k = 1; k <= 4; ++k) {
                            const float u = static_cast<float>(k) / 4.f;
                            at(step.way[was] + (step.way[i] - step.way[was]) * u, step.way[was + 1] + (step.way[i + 1] - step.way[was + 1]) * u, &x, &y);
                            feed(i == 0 && k == 1 ? app::Down : app::Move, 1, x, y);
                            if (id == "camara" || id == "andar" || (id == "camara2d" && s == 7)) run(80); else t += 8;  // a gravar, o tempo conta
                        }
                    }
                    feed(app::Up, 1, x, y);
                    break;
                }
                case Show::None: fill(); break;
            }
            for (int k = 0; k < 400 && U.studio().dark().waiting(); ++k) { std::this_thread::sleep_for(std::chrono::milliseconds(10)); run(40); }  // abrir a fotografia e tirar manchas é noutro fio
            for (int k = 0; k < 900 && U.studio().desk().waiting(); ++k) { std::this_thread::sleep_for(std::chrono::milliseconds(10)); run(40); }  // tratar a voz também
            run(900);
            for (int k = 0; k < 100 && ((id == "voz" && s == 3) || (id == "narrar" && s == 2) || (id == "boca" && s == 2)) && U.coach().step() == s; ++k) { std::this_thread::sleep_for(std::chrono::milliseconds(20)); run(40); }  // a voz abre-se noutro fio
            if (U.coach().step() == s) { std::printf("%s, passo %d: não se cumpriu\n", id.c_str(), s); break; }
        }
        CHECK(U.coach().finished());
        if (!U.coach().finished()) {  // para as outras se verem na mesma
            for (int k = 0; k < 9 && !d.atHome(); ++k) d.back(t);
            d.home().show();
            d.home().teach();
            continue;
        }
        paint();
        if (l == 0) keep("fim");
        CHECK(U.coach().learned());
        tapBox(U.coach().keyBox(0));
        run(200);
        CHECK(d.atHome() && d.home().page() == home::Page::Learn && d.home().knows(id) && d.shelf().list().empty());
        if (l == 0 || l + 1 == static_cast<int>(all.size())) {  // a folha de treino e a cópia de segurança dela desaparecem mesmo
            for (const auto& e : std::filesystem::directory_iterator(root + "/treinos")) safety::keeper().settle(e.path().string());
            CHECK(std::filesystem::is_empty(root + "/treinos"));
        }
        if (rare() != own) std::printf("%s: %s em vez de %s\n", id.c_str(), rare().c_str(), own.c_str());
        CHECK(rare() == own);
        CHECK(S.brush == brush && S.color == color && S.width == width && S.tool == app::Tool::Pen);  // o que a pessoa tinha não muda
    }
    if (!only.empty()) { std::error_code no; std::filesystem::remove_all(root, no); return fails ? 1 : 0; }  // SO=<lição> no ambiente: só essa
    paint(); keep("aprender1");
    // saltar logo o primeiro passo não conta; "próxima lição" abre a seguinte; o que se aprendeu fica guardado
    {
        run(100);
        if (d.home().sector() != home::Sector::Motion) {  // a última lição pode ser de outro setor
            d.home().back(); run(1000);
            tapBox(d.home().boxOf(home::Btn::Sector, static_cast<int>(home::Sector::Motion))); run(1000);
            tapBox(d.home().boxOf(home::Btn::Learn)); run(1000);
        }
        for (int i = 0; i < 60 && (i < 3 || d.home().boxOf(home::Btn::Lesson, 0).w <= 0); ++i) { drag(W * 0.5f, H * 0.2f, W * 0.5f, H * 0.9f); run(1500); paint(); }  // até ao cimo da lista, seja do tamanho que for
        tapBox(d.home().boxOf(home::Btn::Lesson, 0));
        run(200);
        paint();
        while (U.coach().on() && !U.coach().finished()) { tapBox(U.coach().keyBox(1)); run(80); paint(); }
        CHECK(!U.coach().learned());
        tapBox(U.coach().keyBox(1));
        run(300);
        CHECK(!d.atHome() && U.coach().index() == 1 && U.coach().step() == 0);
        d.back(t);
        CHECK(d.atHome() && !U.coach().on());
        // uma folha que ficou de uma vez em que a app se fechou a meio apaga-se ao abrir
        std::filesystem::create_directories(root + "/treinos/velho/dentro");
        std::ofstream(root + "/treinos/velho/dentro/x") << "x";
        app::Session S2;
        proOn(root);
        desk::Desk again(root, S2, U);
        CHECK(again.home().knows("passos") && again.home().knows("exportar"));
        safety::keeper().settle(root + "/treinos/velho");
        CHECK(!std::filesystem::exists(root + "/treinos/velho"));
    }
    {   // a primeira vez que se abre a app: a primeira lição vem sozinha; daí segue-se para a outra, e quem sai cai nos projetos. Só uma vez
        const std::string fresh = root + "/nova";
        std::filesystem::create_directories(fresh);
        for (const int way : {0, 1}) {
            app::Session S3;
            S3.dp = 2.f;
            S3.setViewport(W, H);
            proOn(fresh);
            desk::Desk first(fresh, S3, U);
            first.home().layout(W, H);
            CHECK(first.welcome(t) == (way == 0));
            CHECK(!first.welcome(t));
            if (way) { CHECK(first.atHome()); break; }
            CHECK(!first.atHome() && U.coach().index() == 0 && first.shelf().list().empty());
            const auto go = [&] { for (int i = 0; i < 4; ++i) { t += 40; U.tick(S3, t); first.tick(t); } S3.render(); std::copy(S3.screen().begin(), S3.screen().end(), px.begin()); U.draw(px.data(), W * 4, S3); };
            go();
            const auto press = [&](int k) { const ui::Box b = U.coach().keyBox(k); U.touch(S3, app::Down, 1, b.x + b.w / 2, b.y + b.h / 2, t); U.touch(S3, app::Up, 1, b.x + b.w / 2, b.y + b.h / 2, t += 30); };
            while (!U.coach().finished()) { press(1); go(); }
            press(1); go();
            CHECK(U.coach().index() == 1);
            press(0);
            t += 40; first.tick(t);
            CHECK(first.atHome() && first.home().page() == home::Page::Projects);
        }
    }
    // sobra pode haver a de uma lição deixada a meio, que ainda se está a apagar
    std::error_code gone;
    std::filesystem::remove_all(root, gone);
    std::printf(fails ? "%d falhas\n" : "studio_learn_test OK\n", fails);
    return fails ? 1 : 0;
}
