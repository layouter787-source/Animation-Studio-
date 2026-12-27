// A timeline com o dedo: escolher vários frames, copiar, levar, apagar; e o tipo de cada camada no menu dela.
// argv[1]: letras (TrueType); argv[2]: princípio do nome das imagens a guardar.
#include <cmath>
#include <cstdio>
#include <string>
#include <unistd.h>
#include <vector>
#include "../studio_ui.hpp"
using namespace studio;
using ui::Btn;
using ui::frames::Part;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)
using Ids = std::vector<int64_t>;
static constexpr int W = 1640, H = 720;

int main(int argc, char** argv) {
    const std::string path = "/tmp/studio_frames_" + std::to_string(::getpid()) + ".anp";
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
        for (int i = 0; i < 60; ++i) { usleep(3000); px = S.screen(); U.draw(px.data(), W * 4, S); }
        std::FILE* f = std::fopen((std::string(argv[2]) + name + ".ppm").c_str(), "wb");
        std::fprintf(f, "P6 %d %d 255\n", W, H);
        for (size_t i = 0; i < px.size(); i += 4) std::fwrite(&px[i], 1, 3, f);
        std::fclose(f);
    };
    const auto idle = [&](int ms) { for (int i = 0; i < ms; i += 16) U.tick(S, t += 16); };
    const auto mid = [&](Btn b, int l = -1, int f = -1) { const ui::Box z = U.boxOf(S, b, l, f); CHECK(z.w > 0 && z.h > 0); return std::pair<float, float>{z.x + z.w / 2, z.y + z.h / 2}; };
    const auto tap = [&](Btn b, int l = -1, int f = -1) { const auto p = mid(b, l, f); t += 500; U.touch(S, app::Down, 1, p.first, p.second, t); U.touch(S, app::Up, 1, p.first, p.second, t += 30); look(); };
    const auto down = [&](std::pair<float, float> p) { t += 500; U.touch(S, app::Down, 1, p.first, p.second, t); };
    const auto to = [&](std::pair<float, float> a, std::pair<float, float> b) { for (int i = 1; i <= 10; ++i) U.touch(S, app::Move, 1, a.first + (b.first - a.first) * i / 10, a.second + (b.second - a.second) * i / 10, t += 16); };
    const auto up = [&](std::pair<float, float> p) { U.touch(S, app::Up, 1, p.first, p.second, t += 16); look(); };
    const auto part = [&](Part p) { return static_cast<int>(p); };
    const auto act = [&](int a) { tap(Btn::Frames, static_cast<int>(Part::Menu), a); };
    const auto chosen = [&] { return U.boxOf(S, Btn::Frames, part(Part::Body)).w > 0; };
    const int me = S.layer();
    const auto mine = [&]() -> const Ids& { return S.document().layers[static_cast<size_t>(me)].frames; };
    const auto line = [&](float y) {
        S.pointer(app::Down, 1, 700, y, 0.7f, t += 500);
        for (int i = 1; i <= 10; ++i) S.pointer(app::Move, 1, 700 + 25.f * i, y + 6.f * (i % 3), 0.7f, t += 8);
        S.pointer(app::Up, 1, 950, y, 0.7f, t += 8);
    };
    S.width = 14.f;
    for (int i = 0; i < 4; ++i) CHECK(S.addFrame());
    for (int f = 0; f < 5; ++f) { S.setFrame(f); for (int n = 0; n <= f; ++n) line(260.f + 60.f * n); }
    S.setFrame(0);
    look();
    const Ids was = mine();
    const Ids other = S.document().layers[0].frames;

    // deslizar sem segurar não escolhe nada
    auto a = mid(Btn::Frame, me, 1), b = mid(Btn::Frame, me, 4);
    down(a); to(a, b); up(b);
    CHECK(!chosen() && mine() == was);
    a = mid(Btn::Frame, me, 0);
    // segurar no 1 e arrastar até ao 5; puxar uma ponta encolhe, a outra volta a esticar
    down(a); idle(480);
    CHECK(chosen());
    to(a, b); look("a_escolher"); up(b);
    look("b_escolhidos");
    const float cell = U.boxOf(S, Btn::Frame, me, 1).x - U.boxOf(S, Btn::Frame, me, 0).x;
    CHECK(U.boxOf(S, Btn::Frames, part(Part::Body)).w > 4.9f * cell);
    a = mid(Btn::Frames, part(Part::Right)); b = mid(Btn::Frame, me, 2);
    down(a); to(a, b); up(b);
    CHECK(std::fabs(U.boxOf(S, Btn::Frames, part(Part::Body)).w - 3 * cell) < 3);
    a = mid(Btn::Frames, part(Part::Left)); b = mid(Btn::Frame, me, 1);
    down(a); to(a, b); up(b);
    CHECK(std::fabs(U.boxOf(S, Btn::Frames, part(Part::Body)).w - 2 * cell) < 3 && mine() == was);
    a = mid(Btn::Frames, part(Part::Left)); b = mid(Btn::Frame, me, 0);
    down(a); to(a, b); up(b);
    a = mid(Btn::Frames, part(Part::Right)); b = mid(Btn::Frame, me, 4);
    down(a); to(a, b); up(b);
    // o menu está dentro da barra: não tapa a folha
    const ui::Box m = U.boxOf(S, Btn::Frames, part(Part::Menu));
    CHECK(m.y >= 0 && m.y + m.h <= U.topReserve() && m.x > 0);
    // copiar: o cartão espera a seguir ao último e arrasta-se; largar no meio insere
    act(ui::frames::Copy);
    look("c_copia");
    CHECK(mine() == was);
    a = mid(Btn::Frames, part(Part::Card)); b = {U.boxOf(S, Btn::Frame, me, 2).x + 4, a.second};
    down(a); to(a, b); look("d_na_mao"); up(b);
    CHECK(mine().size() == 10 && mine()[1] == was[1] && mine()[7] == was[2] && mine()[2] != was[0] && S.frame() == 2 && chosen());
    look("e_caiu");
    CHECK(S.undo() && mine() == was);
    // um toque na cópia larga-a ali mesmo: 5 e mais 5
    look();
    a = mid(Btn::Frame, me, 0); b = mid(Btn::Frame, me, 4);
    U.touch(S, app::Down, 1, 5, 600, t += 500); U.touch(S, app::Up, 1, 5, 600, t += 20);  // um toque fora larga a escolha, sem desenhar
    CHECK(!chosen() && !S.strokeActive() && mine() == was);
    down(a); idle(480); to(a, b); up(b);
    act(ui::frames::Copy);
    tap(Btn::Frames, part(Part::Card));
    CHECK(mine().size() == 10 && Ids(mine().begin(), mine().begin() + 5) == was && S.frame() == 5 && S.undo() && mine() == was);
    // duplicar e apagar: um passo cada
    look();
    if (!chosen()) { down(a); idle(480); to(a, b); up(b); }
    act(ui::frames::Twice);
    CHECK(mine().size() == 10 && chosen());
    act(ui::frames::Erase);
    CHECK(mine() == was && !chosen() && S.undo() && mine().size() == 10 && S.undo() && mine() == was);
    look();
    // mover: arrastar a própria escolha
    S.setFrame(0); look();
    a = mid(Btn::Frame, me, 0); b = mid(Btn::Frame, me, 1);
    down(a); idle(480); to(a, b); up(b);
    a = mid(Btn::Frames, part(Part::Body)); b = mid(Btn::Frame, me, 4); b.first += cell * 0.4f;
    down(a); to(a, b); look("f_mover"); up(b);
    CHECK(mine() == (Ids{was[2], was[3], was[4], was[0], was[1]}) && S.undo() && mine() == was);
    look();
    // cancelar a meio não muda nada; Cancelar larga a escolha
    if (!chosen()) { a = mid(Btn::Frame, me, 0); down(a); idle(480); up(a); }
    a = mid(Btn::Frames, part(Part::Body)); b = mid(Btn::Frame, me, 4);
    down(a); to(a, b); U.touch(S, app::Cancel, 1, 0, 0, t); look();
    CHECK(mine() == was && chosen());
    act(ui::frames::Leave);
    CHECK(!chosen() && mine() == was);
    // tocar noutro frame também larga
    a = mid(Btn::Frame, me, 1); down(a); idle(480); up(a);
    CHECK(chosen());
    tap(Btn::Frame, me, 4);
    CHECK(!chosen() && U.popup() == ui::Popup::None);
    CHECK(S.document().layers[0].frames == other);

    // perto da beira a fita anda sozinha
    for (int i = 0; i < 40; ++i) { S.setFrame(S.length() - 1); CHECK(S.addFrame()); }
    S.setFrame(0); look();
    a = mid(Btn::Frame, me, 0);
    ui::Box last;
    for (int f = 0; f < S.length(); ++f) { const ui::Box z = U.boxOf(S, Btn::Frame, me, f); if (z.w > 0) last = z; }
    b = {last.x + last.w - 2, a.second};
    down(a); idle(480); to(a, b);
    idle(8000);
    CHECK(U.boxOf(S, Btn::Frame, me, 0).w <= 0 && U.boxOf(S, Btn::Frame, me, 44).w > 0);
    up(b);
    act(ui::frames::Erase);
    CHECK(mine().size() == 1 && S.undo() && mine().size() == 45);
    while (mine().size() > 5) CHECK(S.undo());
    S.setFrame(0); look();

    // o tipo da camada, no menu dela
    CHECK(S.addLayer());
    const int top = S.layer();
    look();
    CHECK(S.length() == 5);
    tap(Btn::Layer, me); tap(Btn::Layer, me);
    CHECK(U.popup() == ui::Popup::LayerProps);
    look("g_normal");
    tap(Btn::Time, -1, 1);
    CHECK(S.document().layers[static_cast<size_t>(me)].timing == pdoc::TimeLoop && S.length() == 6 && U.popup() == ui::Popup::LayerProps);
    tap(Btn::Time, -1, 4);
    CHECK(S.document().delay() == 10 && S.length() == 11);
    look("h_loop");
    tap(Btn::Time, -1, 3); tap(Btn::Time, -1, 3);
    CHECK(S.document().delay() == 5);
    tap(Btn::Time, -1, 5);
    CHECK(S.document().delay() == 0 && S.length() == 5);
    tap(Btn::Time, -1, 5); tap(Btn::Time, -1, 4);
    CHECK(S.document().delay() == 10);
    S.setFrame(6);
    tap(Btn::Time, -1, 2);
    tap(Btn::Time, -1, 5);
    CHECK(S.document().layers[static_cast<size_t>(me)].start == S.frame());
    look("i_livre");
    CHECK(S.undo());
    tap(Btn::Time, -1, 1);
    U.touch(S, app::Down, 1, 1500, 600, t += 500); U.touch(S, app::Up, 1, 1500, 600, t += 20);
    look("j_fita");
    // na repetição não se escolhe; nas originais sim
    CHECK(S.length() == 11 && U.popup() == ui::Popup::None);
    a = mid(Btn::Frame, me, 6); down(a); idle(480); up(a);
    CHECK(!chosen());
    a = mid(Btn::Frame, me, 3); b = mid(Btn::Frame, me, 7);
    down(a); idle(480); to(a, b); up(b);
    CHECK(std::fabs(U.boxOf(S, Btn::Frames, part(Part::Body)).w - 2 * cell) < 3);  // pára no último original
    act(ui::frames::Twice);
    CHECK(mine().size() == 7 && S.document().delay() == 14 && S.undo());
    // antes de a camada começar não se desenha: diz-se quando começa
    look();
    U.touch(S, app::Down, 1, 1500, 600, t += 500); U.touch(S, app::Up, 1, 1500, 600, t += 20);
    S.setLayer(top); S.setFrame(1); look();
    const uint64_t r = S.revision();
    line(400);
    U.tick(S, t += 16);
    look("k_espera");
    CHECK(S.revision() == r && U.boxOf(S, Btn::Hold).w <= 0);
    a = mid(Btn::Frame, top, 10); down(a); idle(480); up(a);
    CHECK(chosen());
    S.play(true, t); look(); CHECK(!chosen()); S.play(false, t);
    // o cenário não tem estas opções
    tap(Btn::Layer, top);
    S.setLayer(0);
    S.close();
    ::unlink(path.c_str());
    if (fails) { std::printf("%d falhas\n", fails); return 1; }
    std::printf("studio_frames_test OK\n");
    return 0;
}
