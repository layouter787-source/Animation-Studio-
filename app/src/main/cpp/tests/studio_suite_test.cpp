// O modo Studio com o dedo: entrar, juntar animações, imagens e sons, cortar, aparar, levar, mexer no filme, desfazer, reproduzir, e voltar a
// abrir o projeto. argv[1]: letras (TrueType); argv[2]: princípio do nome das imagens a guardar.
#include <cmath>
#include <cstdio>
#include <string>
#include <unistd.h>
#include <vector>
#include "../studio_ui.hpp"
using namespace studio;
using ui::Btn;
using ui::suite::Act;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)
static constexpr int64_t K = film::kRate;

struct Spot { float x = 0, y = 0, w = 0, h = 0; int n = 0; };
static Spot red(const std::vector<uint8_t>& px, int w, int h, const ui::Box& in) {
    int x0 = w, y0 = h, x1 = -1, y1 = -1, n = 0;
    for (int y = std::max(0, static_cast<int>(in.y)); y < std::min<int>(h, static_cast<int>(in.y + in.h)); ++y) for (int x = std::max(0, static_cast<int>(in.x)); x < std::min<int>(w, static_cast<int>(in.x + in.w)); ++x) {
        const uint8_t* p = &px[(static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4];
        if (p[0] > 180 && p[1] < 90 && p[2] < 90) { x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); ++n; }
    }
    if (!n) return {};
    return {(x0 + x1) * 0.5f, (y0 + y1) * 0.5f, static_cast<float>(x1 - x0 + 1), static_cast<float>(y1 - y0 + 1), n};
}

int main(int argc, char** argv) {
    int W = 1640, H = 720;
    const std::string path = "/tmp/studio_suite_" + std::to_string(::getpid()) + ".anp";
    app::Session S;
    CHECK(S.create(path, 1280, 720, 12));
    S.setViewport(W, H);
    ui::Ui U;
    if (argc > 1) CHECK(U.loadFont(argv[1]));
    U.layout(W, H);
    U.fit(S);
    int64_t t = 1000;
    std::vector<uint8_t> px;
    const auto look = [&](const char* name = nullptr) {
        S.render();
        px = S.screen();
        for (int k = 0; k < 6; ++k) { U.draw(px.data(), W * 4, S); if (!name) break; ::usleep(60000); }
        if (!name || argc <= 2) return;
        std::FILE* f = std::fopen((std::string(argv[2]) + name + ".ppm").c_str(), "wb");
        std::fprintf(f, "P6 %d %d 255\n", W, H);
        for (size_t i = 0; i < px.size(); i += 4) std::fwrite(&px[i], 1, 3, f);
        std::fclose(f);
    };
    const auto idle = [&](int ms) { for (int i = 0; i < ms; i += 16) { U.tick(S, t += 16); S.tick(t); } };
    const auto touch = [&](int act, int id, float x, float y) { if (!U.touch(S, act, id, x, y, t)) S.pointer(act, id, x, y, 0.7f, t); };
    const auto drag = [&](float ax, float ay, float bx, float by, int hold = 0) {
        t += 500; U.tick(S, t); touch(app::Down, 1, ax, ay);
        idle(hold);
        for (int i = 1; i <= 40; ++i) { t += 8; touch(app::Move, 1, ax + (bx - ax) * i / 40, ay + (by - ay) * i / 40); }
        t += 200; touch(app::Up, 1, bx, by);
        U.tick(S, t);
    };
    const auto tapAt = [&](float x, float y) { t += 500; touch(app::Down, 1, x, y); t += 40; touch(app::Up, 1, x, y); U.tick(S, t); };
    const auto tap = [&](Btn b) { const ui::Box z = U.boxOf(S, b); CHECK(z.w > 0); tapAt(z.x + z.w / 2, z.y + z.h / 2); };
    ui::suite::Suite& Z = U.studio();
    film::Reel& R = Z.reel();
    const auto press = [&](Act a, int64_t i = 0) { const ui::Box b = Z.boxOf(S, a, i); if (b.w <= 0) { std::printf("sem botão %d\n", static_cast<int>(a)); ++fails; return; } tapAt(b.x + b.w / 2, b.y + b.h / 2); };
    const auto visible = [&](int64_t id) { ui::Box b = Z.boxOf(S, Act::Piece, id); const float l = std::max(b.x, 20.f), r = std::min(b.x + b.w, W - 20.f); b.x = l; b.w = r - l; return b; };
    const auto main = [&]() -> const std::vector<film::Piece>& { return R.film().lanes[0].pieces; };
    const auto stroke = [&](float cx, float cy) { float a, b; S.view().apply(cx, cy, &a, &b); drag(a - 50, b - 20, a + 50, b + 20); };

    // 1. um desenho; no Studio há um só pedaço, parado 3 segundos
    S.brush = "caneta-b"; S.color = 0xFFFF0000u; S.width = 30.f;
    stroke(640, 360);
    tap(Btn::Studio);
    CHECK(Z.on() && main().size() == 1 && main()[0].kind == film::Picture && R.length() == 3 * K);
    CHECK(R.film().lanes.size() == 3 && !R.canUndo());
    look("a_um");
    const Xform v = Z.view(S);
    { float x, y; v.apply(640, 360, &x, &y); const Spot s = red(px, W, H, {0, 0, static_cast<float>(W), static_cast<float>(H) - 270}); CHECK(s.n > 100 && std::fabs(s.x - x) < 4 && std::fabs(s.y - y) < 4); }

    // 2. uma animação nova abre-se logo para desenhar; quatro frames, e ao voltar dura quatro frames
    press(Act::Add);
    CHECK(Z.menuOpen());
    look("b_mais");
    press(Act::New);
    CHECK(!Z.on() && S.document().parked.size() == 1 && S.document().number != 0 && S.length() == 1);
    const int64_t second = S.document().number;
    stroke(300, 200);
    for (int i = 1; i < 24; ++i) { CHECK(S.addFrame()); if (i < 4) stroke(300 + 60.f * i, 200); }
    CHECK(S.length() == 24);
    const size_t undos = S.editor()->undoCount();
    tap(Btn::Studio);
    CHECK(main().size() == 2 && R.length() == 5 * K);
    const film::Piece* mine = R.picked();
    CHECK(mine && mine->kind == film::Animation && mine->source == second && mine->length == 2 * K);
    look("c_duas");

    // 3. a primeira continua lá, com o seu histórico
    { const auto& a = main()[0].source == 0 ? main()[0] : main()[1]; R.chosen = a.id; R.seek(a.start + 10); }
    press(Act::Draw);
    CHECK(!Z.on() && S.document().number == 0 && S.length() == 1 && S.canUndo());
    CHECK(S.undo() && S.redo());
    CHECK(S.openAnimation(second) && S.editor()->undoCount() == undos && S.length() == 24);
    tap(Btn::Studio);

    // 4. cortar na agulha, aparar com a pega, desfazer com dois dedos
    const int64_t anim = [&] { for (const auto& p : main()) if (p.source == second) return p.id; return int64_t{0}; }();
    const auto here = [&](int64_t id) { return *R.piece(id); };
    R.chosen = anim;
    R.seek(here(anim).start + K);
    press(Act::Cut);
    CHECK(main().size() == 3 && R.length() == 5 * K && here(anim).length == K && R.chosen != anim);
    const int64_t tail = R.chosen;
    CHECK(here(tail).from == K && here(tail).start == here(anim).start + K);
    {   // a ponta esquerda vai com o dedo, e o princípio do pedaço não sai do sítio
        const ui::Box b = Z.boxOf(S, Act::Left);
        const int64_t start = here(tail).start;
        const float x = b.x + 6, y = b.y + b.h / 2;
        t += 500; touch(app::Down, 1, x, y);
        for (int i = 1; i <= 32; ++i) { t += 16; touch(app::Move, 1, x + 2.f * i, y); }
        CHECK(std::fabs(Z.xOf(here(tail).start) - (Z.boxOf(S, Act::Left).x + Z.boxOf(S, Act::Left).w - std::min(16.f, 0.25f * Z.boxOf(S, Act::Piece, tail).w))) < 3);
        CHECK(here(tail).start == start && std::llabs(here(tail).from - (K + K / 2)) < K / 12);
        t += 16; touch(app::Up, 1, x + 64, y);
        CHECK(here(tail).length < K && R.length() < 5 * K && main()[0].start == 0);
    }
    look("d_aparar");
    {   // dois dedos no filme: desfaz; três: refaz
        const auto many = [&](int n) { t += 500; for (int i = 0; i < n; ++i) { t += 10; touch(app::Down, i, 700.f + 90 * i, 200); } for (int i = 0; i < n; ++i) { t += 10; touch(app::Up, i, 700.f + 90 * i, 200); } U.tick(S, t); };
        many(2);
        CHECK(here(tail).length == K && R.length() == 5 * K);
        many(3);
        CHECK(here(tail).length < K);
        many(2);
        CHECK(here(tail).length == K);
    }
    {   // a ponta direita estica até onde a animação existe, e nunca mais
        R.chosen = anim;
        const ui::Box b = Z.boxOf(S, Act::Right);
        drag(b.x + b.w - 6, b.y + b.h / 2, b.x + b.w + 700, b.y + b.h / 2);
        CHECK(here(anim).length == 2 * K);
        CHECK(R.undo(S) && here(anim).length == K);
    }

    // 5. segurar e levar para a faixa de cima; mexer-lhe no filme
    R.chosen = 0;
    {
        R.seek(here(tail).start);
        const ui::Box b = visible(tail);
        const float cx = b.x + b.w / 2, cy = b.y + b.h / 2;
        const ui::Box film = Z.boxOf(S, Act::Stage);
        t += 500; touch(app::Down, 1, cx, cy); idle(500);
        for (int i = 1; i <= 40; ++i) { t += 8; touch(app::Move, 1, cx - 128.f * i / 40, cy - 66.f * i / 40); }
        look("e1_levar");
        { const ui::Box g = Z.boxOf(S, Act::Piece, tail), now = Z.boxOf(S, Act::Stage); CHECK(std::fabs(g.y - (b.y - 66)) < 1 && now.h == film.h); }  // a faixa fica debaixo do dedo e nada salta
        t += 200; touch(app::Up, 1, cx - 128, cy - 66);
        U.tick(S, t);
        film::Where w;
        CHECK(film::find(R.film(), tail, &w) && w.lane == 1 && main().size() == 2 && R.film().lanes.size() == 4);
        CHECK(R.chosen == tail);
    }
    look("e_cima");
    R.seek(here(tail).start + K / 4);
    drag(820, 200, 920, 260);
    { const float dx = here(tail).base.dx * Z.view(S).scale, dy = here(tail).base.dy * Z.view(S).scale; CHECK(dx > 78 && dx <= 100 && std::fabs(dy - dx * 0.6f) < 2); }  // sem a folga do toque
    {   // dois dedos: cresce para o dobro e o ponto entre eles não foge
        t += 500; touch(app::Down, 1, 780, 250); t += 200; touch(app::Down, 2, 860, 250);
        for (int i = 1; i <= 40; ++i) { t += 8; touch(app::Move, 1, 780.f - i, 250); touch(app::Move, 2, 860.f + i, 250); }
        t += 8; touch(app::Up, 1, 740, 250); t += 8; touch(app::Up, 2, 900, 250);
        CHECK(std::fabs(here(tail).base.scale - 2.f) < 0.3f && here(tail).base.angle == 0.f);
    }
    press(Act::Fade);
    look("f_transparencia");
    { const ui::Box b = Z.boxOf(S, Act::Slider); tapAt(b.x + 32 + (b.w - 160) * 0.5f, b.y + b.h / 2); }
    CHECK(here(tail).opacity == 50);
    tapAt(300, 300);
    CHECK(!Z.menuOpen());
    R.chosen = tail;
    press(Act::Reset);
    CHECK(here(tail).base.still() && here(tail).opacity == 50);
    press(Act::Lift);
    CHECK(main().size() == 3 && R.film().lanes.size() == 3);

    // 6. um som, com os que vêm dentro das animações
    {
        sound::Heard h;
        h.name = "Batida";
        h.file = {1, 2, 3, 4};
        std::vector<int16_t> wave(static_cast<size_t>(K) * 2 * 4);
        for (size_t i = 0; i < wave.size(); ++i) wave[i] = static_cast<int16_t>(12000 * std::sin(static_cast<double>(i / 2) * 0.05) * (1 - static_cast<double>((i / 2) % 24000) / 24000));
        CHECK(h.pcm->begin("/tmp") && h.pcm->add(wave.data(), K * 4));
        h.pcm->end(true);
        R.seek(K);
        CHECK(U.studio().sound(S, h));
        const film::Piece* s = R.picked();
        CHECK(s && s->kind == film::Sound && s->start == K && s->length == 4 * K);
        const sound::Tracks all = film::tracksOf(R.film(), S.document());
        CHECK(all.size() == 1 && all[0].clips[0].start == K && all[0].clips[0].blob == s->source);
        CHECK(S.sound().mix() != nullptr);
    }
    look("g_som");

    // 7. reproduzir anda, pára no fim e fica lá; tocar outra vez recomeça
    R.seek(R.length() - K / 2);
    press(Act::Play);
    CHECK(R.playing());
    idle(200);
    CHECK(R.needle() > R.length() - K / 2);
    idle(1500);
    CHECK(!R.playing() && R.needle() == R.length());
    press(Act::Play);
    idle(100);
    CHECK(R.playing() && R.needle() < K);
    press(Act::Play);
    CHECK(!R.playing());

    // 8. deslizar a fita e esticar o tempo
    R.seek(2 * K);
    { const ui::Box b = Z.tape(); drag(900, b.y - 16, 900 - 128, b.y - 16); }
    CHECK(std::llabs(R.needle() - 3 * K) < K / 6);
    { const float was = Z.xOf(R.needle() + K) - Z.xOf(R.needle()); const float y = Z.tape().y - 16; t += 500; touch(app::Down, 1, 700, y); t += 150; touch(app::Down, 2, 900, y); t += 16; touch(app::Move, 1, 600, y); touch(app::Move, 2, 1000, y); touch(app::Up, 1, 600, y); touch(app::Up, 2, 1000, y); CHECK(std::fabs((Z.xOf(R.needle() + K) - Z.xOf(R.needle())) / was - 2.f) < 0.05f); }

    // 9. a lista das animações e o botão de voltar
    press(Act::Add);
    press(Act::List);
    look("h_lista");
    const size_t before = main().size();
    press(Act::Row, 1);
    CHECK(main().size() == before + 1 && R.picked()->source == second);
    CHECK(U.back(S) && Z.on() && R.chosen == 0);
    CHECK(U.back(S) && !Z.on());

    // 10. gravar e abrir: tudo igual
    const std::vector<uint8_t> film = S.document().film, whole = pdoc::canonical(S.document());
    CHECK(!film.empty() && S.document().filmBlobs.size() == 1 && S.save());
    S.close();
    CHECK(S.open(path));
    CHECK(S.document().film == film && pdoc::canonical(S.document()) == whole && S.document().number == second && S.length() == 24);
    U.enter(S);
    tap(Btn::Studio);
    CHECK(film::encode(R.film()) == film && !R.canUndo());

    // 11. apagar tudo não estraga nada
    while (!main().empty()) { R.chosen = main()[0].id; CHECK(R.erase(S)); }
    look();
    press(Act::Play);
    U.back(S);
    CHECK(!Z.on());
    tap(Btn::Studio);

    // 12. ao alto
    CHECK(R.undo(S) == true);
    while (R.undo(S)) {}
    W = 720; H = 1640;
    S.setViewport(W, H); U.layout(W, H);
    R.chosen = main()[0].id;
    look("i_alto");
    for (int a = 0; a < static_cast<int>(Act::kKeys); ++a) { const ui::Box b = Z.boxOf(S, static_cast<Act>(a)); CHECK(b.w <= 0 || (b.x >= 0 && b.x + b.w <= W && b.y >= 0 && b.y + b.h <= H)); }

    S.close();
    std::remove(path.c_str());
    std::remove((path + ".bak").c_str());
    if (!fails) std::printf("studio_suite_test OK\n");
    return fails ? 1 : 0;
}
