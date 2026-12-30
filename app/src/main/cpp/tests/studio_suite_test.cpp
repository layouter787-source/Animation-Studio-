// O modo Studio com o dedo: entrar, juntar animações, imagens e sons, cortar, aparar, levar, mexer no filme, desfazer, reproduzir, e voltar a
// abrir o projeto. argv[1]: letras (TrueType); argv[2]: princípio do nome das imagens a guardar.
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <unistd.h>
#include <vector>
#include "../studio_ui.hpp"
#include "world_case.hpp"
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
    studio::pro::flag() = true;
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

    // 9b. o movimento de um pedaço: entrar, andar com a agulha, mexer; o primeiro keyframe marca-se sozinho
    tap(Btn::Studio);
    {
        const int64_t id = [&] { for (const auto& p : main()) if (p.source == 0) return p.id; return int64_t{0}; }();
        const auto me = [&] { return *R.piece(id); };
        R.chosen = id;
        R.seek(me().start);
        press(Act::Move);
        CHECK(Z.marking() && me().move.empty());
        for (const Act a : {Act::Draw, Act::Cut, Act::Left, Act::Right}) CHECK(Z.boxOf(S, a).w <= 0);
        R.seek(me().start + 2 * K);
        drag(820, 200, 920, 240);
        CHECK(me().move.keys.size() == 2 && me().move.keys[0].at == 0 && me().move.keys[0].pose.still() && me().move.keys[1].at == 120);
        const float s = Z.view(S).scale, dx = me().move.keys[1].pose.dx * s;
        CHECK(dx > 78 && dx <= 100 && me().base.still());
        const film::Film moved = R.film();
        look("j_movimento");
        // a meio está a meio do caminho; e o que se vê é isso
        CHECK(std::fabs(film::poseAt(me(), me().start + K).dx * s - dx * 0.5f) < 2);
        // dois dedos noutro sítio: outro keyframe, com tamanho e rotação
        R.seek(me().start + K);
        t += 500; touch(app::Down, 1, 780, 250); t += 200; touch(app::Down, 2, 860, 250);
        for (int i = 1; i <= 40; ++i) { t += 8; touch(app::Move, 1, 780.f, 250.f + i); touch(app::Move, 2, 860.f, 250.f - i); }
        t += 8; touch(app::Up, 1, 780, 290); t += 8; touch(app::Up, 2, 860, 210);
        CHECK(me().move.keys.size() == 3 && me().move.keys[1].at == 60 && std::fabs(me().move.keys[1].pose.angle + 0.785f) < 0.12f);
        // transparência só neste keyframe
        press(Act::Fade);
        { const ui::Box b = Z.boxOf(S, Act::Slider); tapAt(b.x + 32 + (b.w - 160) * 0.5f, b.y + b.h / 2); }
        CHECK(std::fabs(me().move.keys[1].pose.alpha - 0.5f) < 0.011f && me().opacity == 100 && me().move.keys[2].pose.alpha == 1.f);
        press(Act::Fade);
        // saltar entre keyframes, mudar o ritmo do troço
        press(Act::Prev);
        CHECK(R.needle() == me().start);
        press(Act::Ease);
        look("k_ritmo");
        press(Act::Rhythm, motion::Linear);
        CHECK(!Z.menuOpen() && me().move.keys[0].ease == motion::Linear && me().move.keys[1].ease == motion::Smooth);
        press(Act::Next); press(Act::Next);
        CHECK(R.needle() == me().start + 2 * K);
        // levar um keyframe pela fita: não passa pelo vizinho
        { const ui::Box b = Z.boxOf(S, Act::Key, 1); CHECK(b.w > 0); const float x = b.x + b.w / 2, y = b.y + b.h / 2, one = Z.xOf(R.needle() + K) - Z.xOf(R.needle()); drag(x, y, x + one * 0.5f, y); CHECK(std::abs(me().move.keys[1].at - 90) <= 5); drag(x + one * 0.5f, y, x + one * 3, y); CHECK(me().move.keys[1].at == 119); CHECK(R.undo(S) && R.undo(S) && me().move.keys[1].at == 60); }
        // o botão tira o keyframe onde se está, e volta a pô-lo
        press(Act::Mark);
        CHECK(me().move.keys.size() == 2);
        press(Act::Mark);
        CHECK(me().move.keys.size() == 3);
        CHECK(U.back(S) && Z.on() && !Z.marking() && R.chosen == id);
        // fora do movimento, o dedo leva o pedaço inteiro: em todos os instantes anda o mesmo
        const auto at = [&](int64_t u) { float x, y; film::placeAt(me(), me().start + u, 640, 360).apply(500, 300, &x, &y); return std::pair<float, float>{x, y}; };
        const std::pair<float, float> before[3] = {at(0), at(K / 2), at(2 * K - 1)};
        R.seek(me().start + K / 2);
        drag(820, 200, 700, 260);
        const auto d0 = at(0);
        for (int i = 0; i < 3; ++i) { const auto n = at(i == 0 ? 0 : i == 1 ? K / 2 : 2 * K - 1); CHECK(std::fabs((n.first - before[i].first) - (d0.first - before[0].first)) < 0.5f && std::fabs((n.second - before[i].second) - (d0.second - before[0].second)) < 0.5f); }
        CHECK(std::fabs(d0.first - before[0].first) > 100);
        press(Act::Reset);
        { const auto n = at(K / 2); CHECK(me().base.still() && std::fabs(n.first - before[1].first) < 0.5f && std::fabs(n.second - before[1].second) < 0.5f); }
        // cortar não muda o que se vê
        const film::Scene whole = Z.scene(S);
        press(Act::Cut);
        CHECK(Z.scene(S).parts == whole.parts);
        CHECK(R.undo(S));
        look("l_fita");
        R.chosen = id;
        press(Act::Move);
        press(Act::Clear);
        CHECK(me().move.empty());
        CHECK(R.undo(S));
        press(Act::Done);
        CHECK(!Z.marking());
        // gravar o gesto: o filme corre enquanto o dedo mexe, e cada gesto é um passo de desfazer
        {
            const film::Film was = R.film();
            const float k = Z.view(S).scale;
            const auto frame = [&] { t += 16; U.tick(S, t); };
            press(Act::Move);
            press(Act::Clear);
            R.seek(me().start + K / 2);
            press(Act::Record);
            CHECK(!Z.recording() && !R.playing());
            const int64_t from = R.needle();
            // um círculo durante um segundo, a partir do meio
            t += 500; U.tick(S, t); touch(app::Down, 1, 820, 200);
            for (int i = 0; i < 3; ++i) { t += 16; touch(app::Move, 1, 820.f + 8 * i, 200); U.tick(S, t); }
            const auto finger = [&](int i) { touch(app::Move, 1, 836.f + 90 * std::sin(i * 0.1f), 200.f + 60 * (1 - std::cos(i * 0.1f))); };
            for (int i = 0; i <= 62; ++i) {
                finger(i); frame();
                if (i == 30) { CHECK(Z.recording() && R.playing()); look("o_gravar"); CHECK(Z.boxOf(S, Act::Record).w > 0); }
            }
            const int64_t to = R.needle();
            CHECK(to - from > K * 9 / 10 && to - from < K * 12 / 10);
            // parado conta como parado; e o que se vê a gravar é o que o dedo fez
            for (int i = 0; i < 12; ++i) frame();
            const float dx = (90 * std::sin(6.2f) - 9) / k;  // conta a partir de onde o dedo começou mesmo a arrastar
            CHECK(std::fabs(film::poseAt(me(), R.needle()).dx - dx) < 4 / k);
            touch(app::Up, 1, 836, 200);
            CHECK(!Z.recording() && !R.playing() && R.needle() > to);
            const size_t n = me().move.keys.size();
            std::printf("gesto de 1 s: %zu keyframes\n", n);
            CHECK(n >= 4 && n <= 24 && me().move.keys.front().at >= 28 && me().move.keys.front().pose.still());
            // a meio do gesto está onde o dedo estava
            float most = 0, deep = 0;
            for (int64_t u = from; u < to; u += K / 60) { const auto q = film::poseAt(me(), u); most = std::max(most, q.dx * k); deep = std::max(deep, q.dy * k); }
            CHECK(std::fabs(most - 81) < 4 && std::fabs(deep - 120) < 4);
            look("p_gravado");
            // alisar ainda é o mesmo passo de desfazer
            { const ui::Box b = Z.boxOf(S, Act::Slider); CHECK(b.w > 0); drag(b.x + b.w * 0.5f, b.y + b.h / 2, b.x + b.w * 0.7f, b.y + b.h / 2); }
            CHECK(me().move.keys.size() <= n && !me().move.empty());
            look("q_suavizar");
            { const ui::Box b = Z.boxOf(S, Act::Slider); drag(b.x + b.w * 0.6f, b.y + b.h / 2, b.x + 2, b.y + b.h / 2); }
            CHECK(me().move.keys.size() == n);
            // Reproduzir mostra logo o que se gravou, desde o princípio do gesto
            press(Act::Play);
            CHECK(R.playing() && std::llabs(R.needle() - from) < K / 10);
            press(Act::Play);
            // dois dedos: tamanho e rotação; o que estava antes do gesto não muda
            R.seek(from + K / 2);
            const film::Piece one = me();
            t += 500; U.tick(S, t); touch(app::Down, 1, 780, 250); t += 250; touch(app::Down, 2, 860, 250);
            for (int i = 1; i <= 40; ++i) { touch(app::Move, 1, 780.f - i, 250.f); touch(app::Move, 2, 860.f + i, 250.f + i); frame(); }
            CHECK(Z.recording());
            touch(app::Up, 1, 740, 250);
            CHECK(Z.recording());  // com o outro dedo continua, e o tamanho fica
            for (int i = 1; i <= 10; ++i) { touch(app::Move, 2, 900.f + i, 290); frame(); }
            touch(app::Up, 2, 910, 290);
            CHECK(!Z.recording() && film::poseAt(me(), R.needle()).scale > 1.5f && film::poseAt(me(), R.needle()).angle > 0.2f);
            for (int64_t u = from; u < from + K / 3; u += K / 30) CHECK(std::fabs(film::poseAt(me(), u).dx - film::poseAt(one, u).dx) * k < 12);
            CHECK(R.undo(S) && me().move == one.move);
            // a transparência também se grava, por cima do movimento que já há
            R.seek(from);
            press(Act::Fade);
            {
                const ui::Box b = Z.boxOf(S, Act::Slider);
                const float full = b.x + b.w - 128;
                t += 500; U.tick(S, t); touch(app::Down, 1, full, b.y + 20);
                for (int i = 1; i <= 30; ++i) { touch(app::Move, 1, full - 10 * i, b.y + 20); frame(); }
                CHECK(Z.recording());
                look("r_transparencia");
                touch(app::Up, 1, full - 300, b.y + 20);
            }
            CHECK(film::poseAt(me(), R.needle()).alpha < 0.35f && film::poseAt(me(), from).alpha == 1.f);
            CHECK(std::fabs(film::poseAt(me(), from + K / 4).dx - film::poseAt(one, from + K / 4).dx) * k < 6);
            CHECK(R.undo(S) && me().move == one.move);
            // no fim do pedaço pára sozinho
            R.seek(me().end() - K / 4);
            t += 500; U.tick(S, t); touch(app::Down, 1, 820, 200);
            for (int i = 1; i <= 40; ++i) { touch(app::Move, 1, 820.f + 3 * i, 200); frame(); }
            CHECK(!Z.recording() && !R.playing() && R.needle() <= me().end() && me().move.keys.back().at > one.move.keys.back().at);
            touch(app::Up, 1, 940, 200);
            CHECK(Z.marking() && R.undo(S) && me().move == one.move);
            // voltar a meio deita fora o que se gravava
            R.seek(from);
            t += 500; U.tick(S, t); touch(app::Down, 1, 820, 200);
            for (int i = 1; i <= 20; ++i) { touch(app::Move, 1, 820.f + 3 * i, 200); frame(); }
            CHECK(Z.recording() && U.back(S) && !Z.recording() && me().move == one.move && !R.playing());
            touch(app::Up, 1, 880, 200);
            // sem o botão aceso, arrastar volta a marcar só um keyframe
            U.back(S);
            CHECK(Z.marking());
            drag(820, 200, 700, 240);
            CHECK(!R.playing() && me().move.keys.size() <= one.move.keys.size() + 1);
            U.back(S);
            CHECK(!Z.marking());
            for (int i = 0; i < 40 && film::encode(R.film()) != film::encode(was); ++i) R.undo(S);
            CHECK(film::encode(R.film()) == film::encode(was));
            R.chosen = id;
        }
        // reproduz-se com pelo menos 24 imagens por segundo
        CHECK(film::smooth(12) == 24 && film::smooth(10) == 30 && film::smooth(30) == 30 && film::smooth(1) == 24);
        press(Act::Export);
        CHECK(U.takeExport() == ui::Ui::Out::None);
        look("m_exportar");
        tap(Btn::ExportGo);
        CHECK(U.takeExport() == ui::Ui::Out::Film);
        U.exporting(3, 10);
        look("n_a_exportar");
        U.exported("Vídeo guardado na galeria", t);
        CHECK(Z.on());
        const auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < 20; ++i) { std::fill(px.begin(), px.end(), 0); S.setGpu(true); U.draw(px.data(), W * 4, S); }
        const auto t1 = std::chrono::steady_clock::now();
        for (int i = 0; i < 20; ++i) std::fill(px.begin(), px.end(), 0);
        std::printf("limpar %.1f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count() / 20);
        S.setGpu(false);
        std::printf("a interface do Studio pinta-se em %.1f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 20);
    }
    U.back(S); U.back(S);
    CHECK(!Z.on());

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

    // 13. ao baixo outra vez: escrever, dar aspeto, agrupar, mexer em vários e passagens
    W = 1640; H = 720;
    S.setViewport(W, H); U.layout(W, H);
    R.chosen = 0;
    look();
    {
        while (main().size() < 2) { R.seek(R.length()); CHECK(R.add(S, second)); }
        R.chosen = 0;
        R.seek(K);
        // escrever: vê-se logo, e tudo é um passo de desfazer
        const std::vector<uint8_t> was = film::encode(R.film());
        press(Act::Add); press(Act::Words);
        CHECK(U.typing() && U.typing()->text.empty());
        U.typed(S, "Olá", 4, false);
        const int64_t word = R.chosen;
        CHECK(R.piece(word) && R.piece(word)->kind == film::Text && R.piece(word)->name == "Olá" && R.piece(word)->start == K);
        U.covered(380);
        look("s_escrever");
        U.typed(S, "Olá, mundo!", 12, false);
        U.endTyping(S);
        CHECK(!U.typing() && R.piece(word)->name == "Olá, mundo!");
        CHECK(R.undo(S) && film::encode(R.film()) == was && R.redo(S) && R.piece(word));
        // sem escrever nada não fica nada
        const size_t lanes = R.film().lanes.size();
        R.chosen = 0;
        press(Act::Add); press(Act::Words);
        U.endTyping(S);
        CHECK(R.chosen == 0 && R.film().lanes.size() == lanes);
        // tocar fora também acaba de escrever
        R.chosen = word;
        press(Act::Write);
        CHECK(U.typing() && U.typing()->text == "Olá, mundo!");
        U.typed(S, "Era uma vez", 11, false);
        tapAt(W * 0.5f, 250);
        CHECK(!U.typing() && R.piece(word)->name == "Era uma vez");
        // aspeto
        press(Act::Style);
        CHECK(Z.menuOpen());
        press(Act::Ink, 4);
        CHECK(R.piece(word)->look.rgb == 0xE5383Bu);
        press(Act::Face, 1); press(Act::Face, text::Faces::kCount);
        CHECK(R.piece(word)->look.face == 1 && R.piece(word)->look.line);
        look("t_aspeto");
        if (argc > 1) {  // sem letra não há texto para ver
            const Xform v = Z.view(S); float x, y; v.apply(640, 360, &x, &y); const Spot s = red(px, W, H, {x - 250, y - 40, 500, 80}); CHECK(s.n > 800); }
        press(Act::Face, text::Faces::kCount + 1);
        CHECK(R.piece(word)->look.typed && R.playing());
        idle(3500);
        CHECK(!R.playing() && R.needle() == K);
        CHECK(R.undo(S));
        press(Act::Done);
        CHECK(!Z.menuOpen());
        // tocar nas letras escolhe-as; ao lado delas escolhe o que está por baixo
        R.chosen = 0;
        if (argc > 1) { const Xform v = Z.view(S); float x, y; v.apply(640, 360, &x, &y); tapAt(x, y); CHECK(R.chosen == word); R.chosen = 0; v.apply(640, 80, &x, &y); tapAt(x, y); CHECK(R.chosen && R.chosen != word); }

        // escolher vários e agrupar
        R.chosen = word;
        press(Act::Many);
        const int64_t under = [&] { for (const auto& p : main()) if (p.start <= K && p.end() > K) return p.id; return int64_t{0}; }();
        { const ui::Box b = visible(under); tapAt(b.x + b.w * 0.5f, b.y + b.h / 2); }
        CHECK(R.picks() == (std::set<int64_t>{word, under}));
        for (const Act a : {Act::Draw, Act::Cut, Act::Move, Act::Left, Act::Right}) CHECK(Z.boxOf(S, a).w <= 0);
        look("u_varios");
        press(Act::Group);
        CHECK(R.grouped());
        R.chosen = 0; R.more.clear();
        { const ui::Box b = visible(under); tapAt(b.x + b.w * 0.5f, b.y + b.h / 2); }
        CHECK(R.picks().size() == 2);
        // no filme mexem-se os dois
        { const float a = R.piece(word)->base.dx, b = R.piece(under)->base.dx; drag(820, 200, 920, 200); CHECK(R.piece(word)->base.dx - a > 50 && std::fabs((R.piece(word)->base.dx - a) - (R.piece(under)->base.dx - b)) < 0.5f); }
        // na fita também
        const int64_t gap = R.piece(word)->start - R.piece(under)->start;
        {
            const ui::Box b = visible(word);
            const float cx = b.x + b.w / 2, cy = b.y + b.h / 2;
            t += 500; touch(app::Down, 1, cx, cy); idle(500);
            for (int i = 1; i <= 40; ++i) { t += 8; touch(app::Move, 1, cx + 300.f * i / 40, cy); }
            look("v_levar_grupo");
            t += 20; touch(app::Up, 1, cx + 300, cy); U.tick(S, t);
        }
        CHECK(R.piece(word)->start - R.piece(under)->start == gap);
        const size_t n = main().size();
        press(Act::Twice);
        CHECK(main().size() == n + 1 && R.picks().size() == 2 && !R.picks().count(word) && R.grouped());
        press(Act::Trash);
        CHECK(main().size() == n && R.chosen == 0);
        R.chosen = word;
        press(Act::Group);
        CHECK(!R.grouped() && !R.piece(word)->group && !R.piece(under)->group);
        U.back(S);

        // passagens
        R.chosen = 0; R.more.clear();
        const int64_t next = main()[1].id;
        R.seek(main()[1].start);
        press(Act::Joint, next);
        look("w_passagens");
        press(Act::Pick, 1);
        CHECK(R.piece(next)->joint == film::Melt && R.piece(next)->blend == film::kUsualJoint && R.playing());
        idle(200);
        look("x_a_dissolver");
        idle(2500);
        CHECK(!R.playing() && R.needle() == main()[1].start);
        { const ui::Box b = Z.boxOf(S, Act::Slider); CHECK(b.w > 0); tapAt(b.x + b.w * 0.7f, b.y + b.h / 2); CHECK(R.piece(next)->blend > film::kUsualJoint); }
        idle(6000);
        CHECK(Z.scene(S).parts.size() >= 2);
        look("y_passagem");
        press(Act::Pick, 0);
        CHECK(R.piece(next)->joint == film::Straight && Z.boxOf(S, Act::Slider).w <= 0);
        press(Act::Tab, film::Going);
        press(Act::Pick, 0);
        CHECK(R.piece(next)->joint == film::Push);
        tapAt(W * 0.5f, 100);
        CHECK(!Z.menuOpen());
        look("z_marca");

        // a câmara do filme, com um pedaço ao longe
        for (int i = 0; i < 3; ++i) U.back(S);
        if (!Z.on()) tap(Btn::Studio);
        R.chosen = 0; R.more.clear();
        R.seek(0);
        const film::Film before = R.film();
        const auto cam = [&]() -> const film::Piece& { return R.film().camera; };
        const float k0 = Z.view(S).scale;
        press(Act::Add);
        look("za_menu");
        press(Act::Camera);
        CHECK(Z.marking() && R.chosen == film::kCamera && Z.boxOf(S, Act::Fade).w <= 0 && Z.boxOf(S, Act::Trash).w <= 0);
        const float k = Z.view(S).scale;
        CHECK(k <= k0);
        R.seek(K);
        drag(820, 200, 920, 200);
        CHECK(cam().move.keys.size() == 2 && cam().move.keys[0].pose.still() && cam().move.keys[1].pose.dx * k > 75 && cam().move.keys[1].pose.dx * k < 101);  // o começo do arrasto é folga
        look("zb_camara");
        CHECK(R.undo(S) && cam().move.empty() && Z.marking());
        // gravar por passagens: primeiro o caminho, depois só o tamanho por cima, com um dedo
        const auto frame = [&] { t += 16; U.tick(S, t); };
        R.seek(0);
        press(Act::Record);
        CHECK(Z.armed() && Z.boxOf(S, Act::Carry).w > 0 && Z.boxOf(S, Act::Grow).w > 0 && Z.boxOf(S, Act::Ease).w <= 0);
        t += 500; U.tick(S, t); touch(app::Down, 1, 720, 200);
        for (int i = 1; i <= 60; ++i) { touch(app::Move, 1, 720.f + 2 * i, 200); frame(); }
        CHECK(Z.recording());
        look("zc_gravar");
        touch(app::Up, 1, 840, 200);
        const film::Piece one = cam();
        CHECK(one.move.keys.size() >= 2 && film::poseAt(one, K * 9 / 10).dx * k > 80 && std::fabs(film::poseAt(one, K * 9 / 10).scale - 1) < 1e-3f);
        press(Act::Grow);
        R.seek(0);
        { float cx, cy; Z.view(S).apply(640, 360, &cx, &cy);
          t += 500; U.tick(S, t); touch(app::Down, 1, cx + 60, cy);
          for (int i = 1; i <= 60; ++i) { touch(app::Move, 1, cx + 60 + 2 * i, cy); frame(); }
          touch(app::Up, 1, cx + 180, cy); }
        CHECK(film::poseAt(cam(), K * 9 / 10).scale > 1.6f && std::fabs(film::poseAt(cam(), K * 9 / 10).angle) < 1e-3f);
        for (int64_t u = 0; u < K; u += K / 20) CHECK(std::fabs(film::poseAt(cam(), u).dx - film::poseAt(one, u).dx) * k < 6);  // o caminho de antes ficou
        press(Act::Grow);  // sem nenhum aceso, volta tudo
        press(Act::Turn); press(Act::Turn);
        CHECK(R.undo(S) && cam().move == one.move);
        press(Act::Done);
        CHECK(!Z.marking() && R.chosen == 0 && Z.boxOf(S, Act::Piece, film::kCamera).w > 0);
        // ao longe anda menos; tudo isto num passo de desfazer
        const int64_t far = main()[0].id;
        R.seek(0);
        R.chosen = far;
        pro::flag() = false;
        press(Act::Depth);
        CHECK(!Z.deep() && U.takeLocked() == pro::Camera && U.takeLocked() == -1);
        pro::flag() = true;
        press(Act::Depth);
        CHECK(Z.deep());
        look("zd_distancia");
        { const ui::Box b = Z.boxOf(S, Act::Slider); CHECK(b.w > 0); drag(b.x + b.w * 0.5f, b.y + b.h / 2, b.x + b.w * 0.68f, b.y + b.h / 2); }
        CHECK(R.piece(far)->depth > 30 && R.piece(far)->depth < 80);
        press(Act::Done);
        CHECK(!Z.deep() && R.chosen == far);
        CHECK(R.undo(S) && R.piece(far)->depth == 0 && R.redo(S) && R.piece(far)->depth > 30);
        // mexer num pedaço com a câmara andada: ele vai com o dedo
        R.edit(S, [&](film::Film& f) { motion::put(f.camera.move, 0, {30, 10, 1.6f, 0.5f, 1}); return true; });
        {
            const auto spot = [&](float* x, float* y) { const film::Piece& p = *R.piece(far); Z.view(S).after(film::lensAt(R.film(), p.depth, 0, 640, 360)).after(film::placeAt(p, 0, 640, 360)).apply(640, 360, x, y); };
            float ax, ay, bx, by;
            R.edit(S, [&](film::Film& f) { film::pieceOf(f, far)->base = {150, 60, 1, 0, 1}; return true; });
            spot(&ax, &ay); drag(820, 200, 760, 260); spot(&bx, &by);
            CHECK(ax - bx > 40 && ax - bx < 61 && std::fabs(ax - bx - (by - ay)) < 1);
        }
        look("ze_longe");
        // tocar na linha da câmara volta a ela, e num pedaço sai-se dela
        press(Act::Piece, film::kCamera);
        CHECK(Z.marking() && R.chosen == film::kCamera);
        { const ui::Box b = visible(far); if (b.w > 4) { tapAt(b.x + b.w / 2, b.y + b.h / 2); CHECK(!Z.marking() && R.chosen == far); } }
        // a de várias camadas: cada uma à sua distância; a CPU pinta-as onde devem estar
        for (int i = 0; i < 40 && film::encode(R.film()) != film::encode(before); ++i) R.undo(S);
        CHECK(film::encode(R.film()) == film::encode(before));
        CHECK(S.save());
    }

    {   // 14. um cenário 3D: o + pede o ficheiro, o que chega entra por trás dos desenhos, e um dedo anda à volta dele
        look();
        R.chosen = 0;
        press(Act::Add);
        look("z3_menu");
        pro::flag() = false;
        press(Act::World);
        CHECK(U.takeLocked() == pro::Solid && U.popup() == ui::Popup::None);
        pro::flag() = true;
        press(Act::Add);
        press(Act::World);
        CHECK(U.popup() == ui::Popup::Zip);
        look("z3_ajuda");
        tapAt(20, 300);
        std::vector<uint8_t> glb;
        gltf::base64(world_case::kGlb, std::strlen(world_case::kGlb), &glb);
        const std::vector<uint8_t> was = film::encode(R.film());
        const size_t drawings = main().size();
        const int64_t whole = R.length();
        const auto send = [&](scenery::Opened o) { auto r = std::make_shared<media::Space>(); r->name = "Quarto"; r->file = glb; r->opened = std::move(o); U.reading(S); U.offer(S, r, t); };
        send({nullptr, world::Trouble::Huge});
        CHECK(!Z.on());
        send(scenery::open(glb));
        CHECK(Z.on() && main()[0].kind == film::World && R.chosen == main()[0].id && R.film().lanes[1].pieces.size() == drawings && main()[0].length >= whole);
        const int64_t id = R.chosen;
        const auto me = [&] { return *R.piece(id); };
        R.edit(S, [&](film::Film& f) { f.camera = film::Film{}.camera; return true; });
        look("z3_cenario");
        R.seek(K / 2);
        {   // andar por dentro: um dedo olha, dois andam; marca-se, grava-se, e desfaz-se
            const auto two = [&](float s0, float s1, float dx, float dy, int n) {
                t += 500; touch(app::Down, 1, 720 - s0, 200); touch(app::Down, 7, 720 + s0, 200);
                for (int i = 1; i <= n; ++i) { const float u = static_cast<float>(i) / static_cast<float>(n), s = s0 + (s1 - s0) * u; t += 16; touch(app::Move, 1, 720 - s + dx * u, 200 + dy * u); touch(app::Move, 7, 720 + s + dx * u, 200 + dy * u); U.tick(S, t); S.tick(t); }
                touch(app::Up, 1, 720 - s1 + dx, 200 + dy); touch(app::Up, 7, 720 + s1 + dx, 200 + dy);
            };
            const std::vector<uint8_t> still = film::encode(R.film());
            two(60, 140, 0, 0, 20);
            const motion::Walk one = me().walk;
            std::printf("andar: %.3f %.3f %.3f\n", one.x, one.y, one.z);
            CHECK(std::hypot(one.x, one.z) > 0.1f && std::hypot(one.x, one.z) < 1.2f && std::fabs(one.y) < 1e-4f && one.yaw == 0.f && me().turn == 0.f);
            two(140, 60, 0, 0, 20);  // e volta atrás
            CHECK(std::hypot(me().walk.x, me().walk.z) < std::hypot(one.x, one.z) * 0.6f);
            two(100, 100, 0, 90, 20);
            CHECK(me().walk.y > 0.02f);
            const motion::Walk high = me().walk;
            drag(720, 200, 820, 180);
            CHECK(me().walk.yaw < -0.05f && me().walk.pitch > 0.01f && std::fabs(me().walk.x - high.x) < 1e-5f);
            look("z3_andar");
            { film::Film g; CHECK(film::decode(film::encode(R.film()), &g) && film::pieceOf(g, id)->walk == me().walk); }
            for (int i = 0; i < 12 && !me().walk.still(); ++i) R.undo(S);
            CHECK(me().walk.still() && film::encode(R.film()) == still);
            R.seek(0);
            press(Act::Move); press(Act::Mark);
            CHECK(me().move.keys.size() == 1 && Z.marking());
            R.seek(K);
            two(60, 130, 0, 0, 20);
            CHECK(me().move.keys.size() == 2 && me().walk.still() && !me().move.keys[1].pose.walk.still() && me().move.keys[0].pose.walk.still());
            look("z3_andar_marcado");
            R.seek(K / 4);
            press(Act::Record);
            CHECK(Z.armed());
            two(60, 160, 0, 0, 50);
            std::printf("passeio: %zu keyframes\n", me().move.keys.size());
            CHECK(me().move.keys.size() >= 3 && me().move.keys.size() < 25);
            { film::Film g; CHECK(film::decode(film::encode(R.film()), &g) && film::pieceOf(g, id)->move == me().move); }
            press(Act::Done);
            for (int i = 0; i < 12 && !me().move.empty(); ++i) R.undo(S);
            CHECK(me().move.empty() && film::encode(R.film()) == still);
            R.seek(K / 2);
            press(Act::Walk);
        }
        drag(820, 250, 920, 210);
        CHECK(me().turn < -0.1f && me().tilt > 0.05f && me().base.still());
        look("z3_de_lado");
        CHECK(R.undo(S) && me().turn == 0.f && R.redo(S) && me().turn < 0.f);
        {   // dois dedos aproximam, sem o rodar
            const float turn = me().turn;
            t += 500; touch(app::Down, 1, 720, 200); t += 10; touch(app::Down, 2, 920, 200);
            for (int i = 1; i <= 10; ++i) { t += 16; touch(app::Move, 1, 720.f - 5 * i, 200); touch(app::Move, 2, 920.f + 5 * i, 200); }
            t += 16; touch(app::Up, 1, 670, 200); touch(app::Up, 2, 970, 200);
            CHECK(me().base.scale > 1.2f && std::fabs(me().turn - turn) < 0.01f);
        }
        look("z3_perto");
        CHECK(Z.boxOf(S, Act::Draw).w <= 0 && Z.boxOf(S, Act::Volume).w <= 0 && Z.boxOf(S, Act::Trash).w > 0);
        press(Act::Reset);
        CHECK(me().turn == 0.f && me().tilt == 0.f && me().base.still());
        {   // andar à volta, marcado: o primeiro keyframe põe-se sozinho, e o tamanho de dois dedos não apaga o lado de onde se vê
            const auto seen = [&](int64_t at) { return R.scene(S, at, Z.view(S)).parts[0]; };
            R.seek(0);
            press(Act::Move);
            R.seek(K);
            drag(720, 200, 920, 200);
            CHECK(me().move.keys.size() == 2 && me().turn == 0.f && me().move.keys[0].pose.turn == 0.f && me().move.keys[1].pose.turn < -0.3f);
            const float end = seen(K).turn;
            CHECK(std::fabs(seen(K / 2).turn - end * 0.5f) < 0.02f && seen(0).turn == 0.f && seen(K).place.identity());
            t += 500; touch(app::Down, 1, 720, 200); t += 10; touch(app::Down, 2, 920, 200);
            for (int i = 1; i <= 10; ++i) { t += 16; touch(app::Move, 1, 720.f - 5 * i, 200); touch(app::Move, 2, 920.f + 5 * i, 200); }
            t += 16; touch(app::Up, 1, 670, 200); touch(app::Up, 2, 970, 200);
            CHECK(me().move.keys.size() == 2 && me().move.keys[1].pose.scale > 1.2f && std::fabs(me().move.keys[1].pose.turn - end) < 1e-4f);
            look("z3_marcado");
            press(Act::Done);
            CHECK(film::encode(R.film())[0] == 6);
            for (int i = 0; i < 6 && !me().move.empty(); ++i) R.undo(S);
            CHECK(me().move.empty());
        }
        {   // gravar o gesto: o dedo anda à volta enquanto o filme corre
            R.seek(0);
            press(Act::Move);
            press(Act::Record);
            t += 500; touch(app::Down, 1, 700, 200);
            for (int i = 1; i <= 70; ++i) { t += 16; touch(app::Move, 1, 700.f + 3 * i, 200.f + 20 * std::sin(i * 0.1f)); U.tick(S, t); S.tick(t); }
            t += 16; touch(app::Up, 1, 910, 200);
            const auto& M = me().move;
            std::printf("à volta: %zu keyframes, %.2f\n", M.keys.size(), M.empty() ? 0. : static_cast<double>(M.keys.back().pose.turn));
            CHECK(M.keys.size() >= 2 && M.keys.size() < 25 && M.keys.back().pose.turn < -0.4f && M.keys.back().pose.dx == 0.f && M.keys.back().pose.scale == 1.f);
            press(Act::Done);
            for (int i = 0; i < 6 && !me().move.empty(); ++i) R.undo(S);
            CHECK(me().move.empty() && me().kind == film::World);
        }
        {   // pôr o desenho dentro do cenário, levá-lo para o fundo, mexer-lhe e escolhê-lo, visto de lado
            int64_t d = 0;
            for (const film::Piece& p : R.film().lanes[1].pieces) if (!d && p.kind == film::Animation) d = p.id;
            CHECK(d);
            const std::vector<uint8_t> before = film::encode(R.film());
            R.chosen = d;
            R.seek(R.piece(d)->start + K / 4);
            press(Act::Depth);
            look("z3_dentro_painel");
            CHECK(Z.boxOf(S, Act::Seat).w > 0);
            press(Act::Seat);
            CHECK(Z.deep() && R.piece(d)->seat.on && R.piece(d)->seat.world == id);
            { const ui::Box b = Z.boxOf(S, Act::Slider); drag(b.x + b.w * 0.5f, b.y + b.h / 2, b.x + b.w * 0.6f, b.y + b.h / 2); }
            CHECK(R.piece(d)->depth > 10);
            press(Act::Done);
            CHECK(film::encode(R.film())[0] == 7);
            R.edit(S, [&](film::Film& f) { film::pieceOf(f, id)->turn = 0.5f; return true; });
            look("z3_dentro");
            const auto spot = [&](float* x, float* y) { const film::Piece& p = *R.piece(d); Bend b; CHECK(seat::seenAt(R.film(), p, R.needle(), 1280, 720, &b)); film::placeAt(p, R.needle(), 640, 360).apply(640, 360, x, y); b.apply(*x, *y, x, y); Z.view(S).apply(*x, *y, x, y); };
            float ax, ay, bx, by;
            spot(&ax, &ay); drag(820, 200, 850, 230); spot(&bx, &by);
            CHECK(bx - ax > 15 && bx - ax < 45 && by - ay > 15 && by - ay < 45);
            R.chosen = 0;
            tapAt(bx, by);
            CHECK(R.chosen == d);
            press(Act::Depth); press(Act::Seat);
            CHECK(!R.piece(d)->seat.on);
            press(Act::Done);
            for (int i = 0; i < 12 && film::encode(R.film()) != before; ++i) R.undo(S);
            CHECK(film::encode(R.film()) == before);
            R.chosen = id;
        }
        CHECK(S.save());
        {   // gravar e abrir: o ficheiro foi com o projeto
            app::Session O;
            CHECK(O.open(path));
            std::vector<uint8_t> back;
            CHECK(O.project()->openFile(me().source, &back) && back == glb);
            O.close();
        }
        for (int i = 0; i < 40 && film::encode(R.film()) != was; ++i) R.undo(S);
        CHECK(film::encode(R.film()) == was);
    }

    S.close();
    std::remove(path.c_str());
    std::remove((path + ".bak").c_str());
    if (!fails) std::printf("studio_suite_test OK\n");
    return fails ? 1 : 0;
}
