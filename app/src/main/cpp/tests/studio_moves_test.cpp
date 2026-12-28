// Marcar keyframes com o dedo: a camada e a câmara, na folha e na barra do movimento; o que se vê, o que se desenha e o que se exporta.
// argv[1]: letras (TrueType); argv[2]: princípio do nome das imagens a guardar.
#include <cmath>
#include <cstdio>
#include <string>
#include <unistd.h>
#include <vector>
#include "../studio_cover.hpp"
#include "../studio_export.hpp"
#include "../studio_ui.hpp"
using namespace studio;
using ui::Btn;
using ui::moves::Act;
using Moving = app::Session::Moving;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)
static constexpr int W = 1640, H = 720;
static bool near(float a, float b, float e) { return std::fabs(a - b) <= e; }

struct Spot { float x = 0, y = 0, w = 0, h = 0; int n = 0; };
/** Onde está a tinta vermelha, em píxeis de [px]. */
static Spot red(const std::vector<uint8_t>& px, int w, int h) {
    int x0 = w, y0 = h, x1 = -1, y1 = -1, n = 0;
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        const uint8_t* p = &px[(static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4];
        if (p[0] > 180 && p[1] < 60 && p[2] < 60) { x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); ++n; }
    }
    if (!n) return {};
    return {(x0 + x1) * 0.5f, (y0 + y1) * 0.5f, static_cast<float>(x1 - x0 + 1), static_cast<float>(y1 - y0 + 1), n};
}

int main(int argc, char** argv) {
    const std::string path = "/tmp/studio_moves_" + std::to_string(::getpid()) + ".anp";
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
        U.draw(px.data(), W * 4, S);
        if (!name || argc <= 2) return;
        std::FILE* f = std::fopen((std::string(argv[2]) + name + ".ppm").c_str(), "wb");
        std::fprintf(f, "P6 %d %d 255\n", W, H);
        for (size_t i = 0; i < px.size(); i += 4) std::fwrite(&px[i], 1, 3, f);
        std::fclose(f);
    };
    const auto idle = [&](int ms) { for (int i = 0; i < ms; i += 16) { U.tick(S, t += 16); S.tick(t); } };
    const auto touch = [&](int act, int id, float x, float y) { if (!U.touch(S, act, id, x, y, t)) S.pointer(act, id, x, y, 0.7f, t); };
    const auto drag = [&](float ax, float ay, float bx, float by) {
        t += 500; touch(app::Down, 1, ax, ay);
        for (int i = 1; i <= 80; ++i) { t += 8; touch(app::Move, 1, ax + (bx - ax) * i / 80, ay + (by - ay) * i / 80); }
        t += 16; touch(app::Up, 1, bx, by);
        U.tick(S, t);
        look();
    };
    const auto tapAt = [&](float x, float y) { t += 500; touch(app::Down, 1, x, y); t += 40; touch(app::Up, 1, x, y); U.tick(S, t); look(); };
    const auto press = [&](Act a, int i = 0) { const ui::Box b = U.moves().boxOf(a, i); CHECK(b.w > 0); tapAt(b.x + b.w / 2, b.y + b.h / 2); };
    const auto tap = [&](Btn b, int l = -1, int f = -1) { const ui::Box z = U.boxOf(S, b, l, f); CHECK(z.w > 0); tapAt(z.x + z.w / 2, z.y + z.h / 2); };
    const auto seen = [&] { S.render(); return red(S.screen(), W, H); };
    const auto layer = [&]() -> const pdoc::Layer& { return S.document().layers[static_cast<size_t>(S.layer())]; };
    const auto onScreen = [&](float x, float y) { float a, b; S.view().apply(x, y, &a, &b); return std::pair<float, float>{a, b}; };

    // um desenho num só frame, vermelho, ao meio da folha
    S.brush = "caneta-b"; S.color = 0xFFFF0000u; S.width = 30.f;
    const auto c = onScreen(640, 360);
    drag(c.first - 60, c.second - 20, c.first + 60, c.second + 20);
    const Spot first = seen();
    CHECK(first.n > 500 && S.length() == 1);
    const float k = S.view().scale;

    // no menu da camada: Movimento
    tap(Btn::Layer, S.layer());
    if (U.boxOf(S, Btn::Item, -1, 5).w <= 0) tap(Btn::Layer, S.layer());
    look("a_menu");
    tap(Btn::Item, -1, 5);
    CHECK(S.moving() == Moving::Layer && U.boxOf(S, Btn::Item, -1, 5).w <= 0 && layer().move.empty());
    look("b_movimento");
    // basta ir ao frame 13 pela régua (para lá do fim) e arrastar: o princípio marca-se sozinho
    tapAt(U.moves().middle(12), U.moves().boxOf(Act::Ruler).y + 6);
    CHECK(S.frame() == 12 && S.length() == 1 && layer().move.empty());
    drag(c.first, c.second, c.first + 200, c.second - 100);
    CHECK(layer().move.keys.size() == 2 && S.length() == 13 && layer().move.keys[1].at == 12);
    {
        const Spot now = seen();
        CHECK(near(now.x - first.x, 200, 9) && near(now.y - first.y, -100, 9) && near(now.w, first.w, 3));
        S.setFrame(6);
        const Spot half = seen();
        CHECK(near(half.x - first.x, 100, 6) && near(half.y - first.y, -50, 6));
        S.setFrame(0);
        CHECK(near(seen().x, first.x, 1));
    }
    look("c_dois");
    // desfazer e refazer: um passo por gesto
    press(Act::Undo);
    CHECK(layer().move.empty() && S.length() == 1);
    press(Act::Redo);
    CHECK(layer().move.keys.size() == 2);
    // marcar e tirar à mão, a meio: nada muda de sítio ao marcar
    S.setFrame(4);
    {
        const Spot was = seen();
        press(Act::Key);
        CHECK(layer().move.keys.size() == 3 && S.keyHere() && near(seen().x, was.x, 1.5f));
        press(Act::Key);
        CHECK(layer().move.keys.size() == 2 && !S.keyHere());
    }
    // tamanho por um canto e rotação em cima
    S.setFrame(12);
    look();
    {
        const Spot b = seen();
        const float x = b.x + b.w / 2 + 16, y = b.y + b.h / 2 + 16;
        drag(x, y, x + 90, y + 50);
        const Spot big = seen();
        CHECK(big.w > b.w * 1.3f && layer().move.keys[1].pose.scale > 1.3f);
        press(Act::Undo);
        const Spot again = seen();
        CHECK(near(again.w, b.w, 1) && near(again.x, b.x, 1));
    }
    // ritmo e transparência
    press(Act::Curve);
    CHECK(U.moves().open() == ui::moves::Bar::Open::Curve);
    look("d_ritmo");
    press(Act::Ease, motion::Cut);
    CHECK(layer().move.keys[0].ease == motion::Cut && U.moves().open() == ui::moves::Bar::Open::None);
    S.setFrame(11);
    CHECK(near(seen().x, first.x, 1));
    press(Act::Undo);
    CHECK(layer().move.keys[0].ease == motion::Smooth);
    S.setFrame(12);
    press(Act::Fade);
    look("e_transparencia");
    {
        const ui::Box z = U.moves().boxOf(Act::Slider);
        drag(z.x + z.w * 0.7f, z.y + z.h / 2, z.x, z.y + z.h / 2);
        CHECK(layer().move.keys[1].pose.alpha == 0.f && seen().n == 0);
        press(Act::Undo);
        CHECK(layer().move.keys[1].pose.alpha == 1.f && seen().n > 0);
        CHECK(U.moves().open() == ui::moves::Bar::Open::None && S.moving() == Moving::Layer);
    }
    // arrastar um keyframe no tempo; saltar entre eles
    {
        const float y = U.moves().boxOf(Act::Keys).y + 14;
        drag(U.moves().middle(12), y, U.moves().middle(20), y);
        CHECK(layer().move.keys[1].at == 20 && S.length() == 21 && S.frame() == 20);
        press(Act::Prev);
        CHECK(S.frame() == 0);
        press(Act::Next);
        CHECK(S.frame() == 20);
        press(Act::Undo);
        CHECK(layer().move.keys[1].at == 12);
    }
    // dois dedos continuam a mexer na vista, e não no movimento
    {
        const motion::Motion was = layer().move;
        const float z0 = S.view().scale;
        t += 500; touch(app::Down, 1, 700, 300); t += 10; touch(app::Down, 2, 900, 300);
        for (int i = 1; i <= 10; ++i) { t += 16; touch(app::Move, 1, 700 - 10.f * i, 300); touch(app::Move, 2, 900 + 10.f * i, 300); }
        t += 16; touch(app::Up, 1, 600, 300); touch(app::Up, 2, 1000, 300);
        look();
        CHECK(layer().move == was && S.view().scale > z0 * 1.3f);
        U.fit(S);
        CHECK(near(S.view().scale, k, 1e-4f));
    }
    // o ponto de rodar: arrastar por cima dele move; parar em cima e arrastar leva-o, sem nada sair do sítio
    {
        const motion::Motion was = layer().move;
        const Spot b = seen();
        const float px0 = was.px;
        t += 500; touch(app::Down, 1, b.x, b.y);
        idle(400);
        for (int i = 1; i <= 60; ++i) { t += 16; touch(app::Move, 1, b.x + 1.f * i, b.y + 0.6f * i); }
        look("i_ponto");
        t += 16; touch(app::Up, 1, b.x + 60, b.y + 36);
        const Spot now = seen();
        CHECK(near(layer().move.px - px0, 60 / k, 4) && near(now.x, b.x, 1) && near(now.y, b.y, 1) && layer().move.keys.size() == 2);
        press(Act::Undo);
        CHECK(layer().move == was);
    }
    // pronto: volta tudo, e a timeline mostra os keyframes
    press(Act::Done);
    CHECK(S.moving() == Moving::Off && S.frame() < S.length());
    look("f_timeline");

    // desenhar numa camada que anda: o traço fica onde o dedo o pôs, da mesma grossura
    S.setFrame(12);
    {
        const Spot b = seen();
        CHECK(near(b.x - first.x, 200, 9));
        S.color = 0xFF00A000u;
        drag(500, 600, 620, 600);
        S.render();
        const std::vector<uint8_t>& scr = S.screen();
        const auto green = [&](int x, int y) { const uint8_t* p = &scr[(static_cast<size_t>(y) * W + static_cast<size_t>(x)) * 4]; return p[1] > 120 && p[0] < 80; };
        CHECK(green(560, 600));
        int thick = 0;
        for (int y = 550; y < 650; ++y) thick += green(560, y);
        CHECK(near(static_cast<float>(thick), 30.f * k, 30.f * k * 0.45f));
        CHECK(S.undo() && S.undo());  // o traço, e o frame novo em que ele ficou
        S.setFrame(12);
        CHECK(near(seen().x, b.x, 1));
        S.color = 0xFFFF0000u;
    }

    // a câmara: aproxima, e isso vê-se a reproduzir e no vídeo, não a desenhar
    S.setFrame(0);
    tap(Btn::Camera);
    CHECK(S.moving() == Moving::Camera);
    look("g_camara");
    const Xform wide = S.view();
    CHECK(wide.scale < k);  // afasta-se para caber tudo
    tapAt(U.moves().middle(12), U.moves().boxOf(Act::Ruler).y + 6);
    {
        const auto corner = onScreen(1280, 720), to = onScreen(960, 540);
        drag(corner.first, corner.second, to.first, to.second);
        CHECK(S.document().camera.keys.size() == 2 && near(S.document().camera.keys[1].pose.scale, 0.5f, 0.05f));
        look("h_camara2");
    }
    press(Act::Done);
    CHECK(near(S.view().scale, k, 1e-4f));
    S.setFrame(12);
    const Spot flat = seen();
    const auto film = [&](int f) { const cover::Picture p = cover::paint(cover::sceneAt(S, f, S.through(Xform{}, f), 1280, 720)); return red(p.rgba, 1280, 720); };
    const Spot a = film(0), b = film(6);  // a meio: a câmara está em 1/√2
    CHECK(near(a.w, first.w / k, 3) && near(b.w, 1.414f * a.w, a.w * 0.1f));
    CHECK(near(flat.w, first.w, 3));
    S.setFrame(6);
    CHECK(S.marks().empty());
    S.showGuides(true);
    const size_t rules = S.marks().size();
    S.play(true, t);
    CHECK(S.playing());
    CHECK(rules > 8 && S.marks().size() == rules);  // as guias ficam à vista a reproduzir
    S.showGuides(false);
    look();
    CHECK(S.frame() == 6 && near(seen().w, 1.414f * first.w, first.w * 0.1f));
    S.play(false, t);
    // cada frame é uma imagem diferente no vídeo
    CHECK(out::takesOf(S.document()).size() == 13);

    // guardar e voltar a abrir
    const motion::Motion moved = layer().move, cam = S.document().camera;
    const int me = S.layer();
    CHECK(S.save());
    {
        app::Session R;
        CHECK(R.open(path));
        CHECK(R.document().camera == cam && R.document().layers[static_cast<size_t>(me)].move == moved && R.length() == 13);
    }
    // tirar tudo
    tap(Btn::Camera);
    press(Act::Reset);
    CHECK(S.document().camera.empty());
    // a câmara em tempo real: vê-se por ela, o tempo anda enquanto o dedo a leva, e fica gravado
    {
        using Shoot = app::Session::Shoot;
        const Xform still = S.view();
        S.setFrame(0);
        press(Act::Fade);
        CHECK(S.shoot() == Shoot::Ready && !S.playing() && S.seen() == still);
        idle(300);
        CHECK(S.frame() == 0);  // só começa com o dedo
        const float x = W * 0.5f, y = H * 0.6f;
        const auto go = [&](int id, float ax, float ay, float bx, float by, int ms) { for (int i = 16; i <= ms; i += 16) { U.tick(S, t += 16); S.tick(t); const float u = static_cast<float>(i) / static_cast<float>(ms); touch(app::Move, id, ax + (bx - ax) * u, ay + (by - ay) * u); } };
        touch(app::Down, 1, x, y);
        CHECK(S.shoot() == Shoot::Rolling && S.playing());
        go(1, x, y, x + 160, y, 512);
        CHECK(near(S.seen().ox, still.ox + 160, 1) && near(S.seen().scale, still.scale, 1e-3f) && S.frame() == 6 && S.view() == still);
        look("j_ao_vivo");
        touch(app::Up, 1, x + 160, y);
        idle(200);
        CHECK(S.shoot() == Shoot::Rolling);  // tempo de trocar de dedos
        idle(400);
        CHECK(S.shoot() == Shoot::Off && !S.playing() && S.frame() == 0);
        const motion::Motion got = S.document().camera;
        CHECK(got.keys.size() >= 2 && got.keys.size() <= 5 && got.keys.front().at == 0 && got.keys.back().at == 6 && S.length() == 13);
        CHECK(near(S.through(still, 6).ox, still.ox + 160, 3) && near(S.through(still, 3).ox, still.ox + 80, 20));
        look("k_gravado");
        // continua do que já havia, com dois dedos, até ao fim da animação: aí pára sozinha
        S.setFrame(6);
        press(Act::Fade);
        touch(app::Down, 1, x - 50, y); touch(app::Down, 2, x + 50, y);
        for (int i = 1; i <= 25; ++i) { U.tick(S, t += 16); S.tick(t); touch(app::Move, 1, x - 50 - 2.f * i, y); touch(app::Move, 2, x + 50 + 2.f * i, y); }
        CHECK(near(S.seen().scale, still.scale * 2, 0.02f) && near(S.seen().angle, 0, 1e-3f));
        idle(400);
        CHECK(S.shoot() == Shoot::Off && S.frame() == 6 && S.length() == 13 && S.document().camera.keys.back().at == 12);
        CHECK(near(S.through(still, 12).scale, still.scale * 2, 0.05f) && near(S.through(still, 0).ox, still.ox, 1));
        touch(app::Move, 1, x, y); touch(app::Up, 1, x, y); touch(app::Up, 2, x, y);  // os dedos ainda lá estavam: já não fazem nada
        CHECK(S.document().camera.keys.back().at == 12);
        press(Act::Undo);
        CHECK(S.document().camera == got);
        press(Act::Undo);
        CHECK(S.document().camera.empty());
        // tocar sem mexer não grava nada; e pode-se parar no botão, ou sair a meio
        S.setFrame(0);
        press(Act::Fade); touch(app::Down, 1, x, y); idle(200); touch(app::Up, 1, x, y); idle(600);
        CHECK(S.shoot() == Shoot::Off && S.document().camera.empty());
        press(Act::Fade); touch(app::Down, 1, x, y); go(1, x, y, x, y + 90, 304);
        touch(app::Up, 1, x, y + 90);
        press(Act::Fade);
        CHECK(S.shoot() == Shoot::Off && !S.document().camera.empty());
        press(Act::Undo);
        press(Act::Fade);
        CHECK(S.shoot() == Shoot::Ready);
    }
    U.back(S);
    CHECK(S.moving() == Moving::Off && S.shoot() == app::Session::Shoot::Off);
    idle(100);
    std::remove(path.c_str());
    if (!fails) std::printf("studio_moves_test OK\n");
    return fails ? 1 : 0;
}
