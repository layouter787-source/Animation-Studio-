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
    // arrastar os escolhidos leva uma cópia; largar no meio insere
    const auto pick = [&](int from, int last) { S.setFrame(0); look(); if (chosen()) { U.touch(S, app::Down, 1, 5, 600, t += 500); U.touch(S, app::Up, 1, 5, 600, t += 20); } CHECK(!chosen()); a = mid(Btn::Frame, me, from); b = mid(Btn::Frame, me, last); down(a); idle(480); to(a, b); up(b); CHECK(chosen()); };
    a = mid(Btn::Frames, part(Part::Body)); b = {U.boxOf(S, Btn::Frame, me, 2).x + 4, a.second};
    down(a); to(a, b); look("d_na_mao"); CHECK(mine() == was); up(b);
    CHECK(mine().size() == 10 && mine()[1] == was[1] && mine()[7] == was[2] && mine()[2] != was[0] && S.frame() == 2 && chosen());
    look("e_caiu");
    CHECK(S.undo() && mine() == was);
    // um toque fora larga a escolha, sem desenhar; a cópia largada depois do 5 dá 10
    pick(0, 4);
    U.touch(S, app::Down, 1, 5, 600, t += 500); U.touch(S, app::Up, 1, 5, 600, t += 20);
    CHECK(!chosen() && !S.strokeActive() && mine() == was);
    pick(0, 4);
    a = mid(Btn::Frames, part(Part::Body)); b = mid(Btn::Frame, me, 4); b.first += cell * 0.4f;
    down(a); to(a, b); up(b);
    CHECK(mine().size() == 10 && Ids(mine().begin(), mine().begin() + 5) == was && S.frame() == 5 && S.undo() && mine() == was);
    // segurar nos escolhidos e arrastar leva-os a eles
    pick(0, 1);
    a = mid(Btn::Frames, part(Part::Body)); b = mid(Btn::Frame, me, 4); b.first += cell * 0.4f;
    down(a); idle(480); to(a, b); look("f_mover"); up(b);
    CHECK(mine() == (Ids{was[2], was[3], was[4], was[0], was[1]}) && S.undo() && mine() == was);
    // cancelar a meio não muda nada; tocar noutro frame larga
    pick(0, 1);
    a = mid(Btn::Frames, part(Part::Body)); b = mid(Btn::Frame, me, 4);
    down(a); to(a, b); U.touch(S, app::Cancel, 1, 0, 0, t); look();
    CHECK(mine() == was && chosen());
    tap(Btn::Frame, me, 4);
    CHECK(!chosen() && U.popup() == ui::Popup::None);

    // o painel do frame: tocar no que já é o atual
    using namespace ui::frames;
    S.setFrame(2); look();
    const auto open = [&] { look(); tap(Btn::Frame, me, S.frame()); CHECK(U.popup() == ui::Popup::FrameMenu); };
    const auto act = [&](int i) { tap(Btn::Item, -1, i); };
    const auto strokes = [&](size_t f) { return S.document().drawings.at(mine()[f]).strokes.size(); };
    open();
    look("c_painel");
    {  // ao meio do ecrã, como no Kotlin
        const ui::Box l = U.boxOf(S, Btn::Item, -1, PasteLeft), r = U.boxOf(S, Btn::Item, -1, PasteRight);
        CHECK(std::fabs((l.x + r.x + r.w) / 2 - 820) < 2 && l.y > 300 && l.y + l.h < 440);
    }
    act(PasteLeft);
    CHECK(U.popup() == ui::Popup::FrameMenu && mine() == was);  // ainda não há nada para colar
    act(NewLeft);
    CHECK(U.popup() == ui::Popup::None && mine().size() == 6 && mine()[1] == was[1] && mine()[3] == was[2] && strokes(2) == 0 && S.frame() == 2 && S.undo());
    S.setFrame(2); open(); act(NewRight);
    CHECK(mine().size() == 6 && mine()[2] == was[2] && mine()[4] == was[3] && S.frame() == 3 && S.undo());
    S.setFrame(2); open(); act(Copy);
    CHECK(mine() == was && S.hasFrames());
    S.setFrame(0); open(); act(PasteLeft);
    CHECK(mine().size() == 6 && strokes(0) == 3 && mine()[1] == was[0] && S.frame() == 0 && S.undo());
    S.setFrame(0); open(); act(PasteRight);
    CHECK(mine().size() == 6 && strokes(1) == 3 && mine()[0] == was[0] && mine()[1] != was[2] && S.frame() == 1 && S.undo());
    S.setFrame(3); open(); act(Twice);
    CHECK(mine().size() == 6 && strokes(4) == 4 && S.frame() == 4 && S.undo());
    S.setFrame(3); open(); act(Erase);
    CHECK(mine().size() == 4 && mine()[3] == was[4] && S.undo() && mine() == was);
    // "Vários": arrasta-se logo, sem segurar; e tocar nos escolhidos abre o painel para todos
    S.setFrame(1); open(); act(Many);
    CHECK(chosen());
    a = mid(Btn::Frame, me, 3); b = mid(Btn::Frame, me, 2);
    down(a); to(a, b); up(b);
    CHECK(std::fabs(U.boxOf(S, Btn::Frames, part(Part::Body)).w - 2 * cell) < 3 && mine() == was);
    tap(Btn::Frames, part(Part::Body));
    CHECK(U.popup() == ui::Popup::FrameMenu && chosen());
    look("l_varios");
    act(Copy);
    CHECK(U.popup() == ui::Popup::None && chosen() && mine() == was);
    tap(Btn::Frame, me, 4);
    S.setFrame(4); open(); act(PasteRight);
    CHECK(mine().size() == 7 && strokes(5) == 3 && strokes(6) == 4 && S.undo() && mine() == was);
    pick(1, 3); tap(Btn::Frames, part(Part::Body)); act(Twice);
    CHECK(mine().size() == 8 && chosen() && strokes(4) == 2 && strokes(6) == 4 && mine()[7] == was[4]);
    tap(Btn::Frames, part(Part::Body)); act(Erase);
    CHECK(mine() == was && !chosen() && S.undo() && mine().size() == 8 && S.undo() && mine() == was);
    // copiado aqui, cola-se noutra camada, e só ela muda
    S.setLayer(0); S.setFrame(0); look();
    tap(Btn::Frame, 0, 0); act(PasteRight);
    CHECK(S.document().layers[0].frames.size() == other.size() + 2 && mine() == was && S.undo());
    S.setLayer(me);
    CHECK(S.document().layers[0].frames == other && mine() == was);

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
    tap(Btn::Frames, part(Part::Body)); act(Erase);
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
    // um só interruptor: as camadas já são independentes, e nenhuma muda por causa do loop de outra
    const auto topAt = [&] { std::vector<int64_t> o; for (int f = 0; f < 12; ++f) o.push_back(S.document().drawingAt(S.document().layers[static_cast<size_t>(top)], f)); return o; };
    const std::vector<int64_t> alone = topAt();
    const auto mineTime = [&]() -> const pdoc::Layer& { return S.document().layers[static_cast<size_t>(me)]; };
    CHECK(U.boxOf(S, Btn::Time, -1, 1).w <= 0);  // desligado, o resto não se carrega
    tap(Btn::Time, -1, 0);
    CHECK(mineTime().timing == pdoc::TimeLoop && mineTime().repeats == 0 && S.length() == 5 && U.popup() == ui::Popup::LayerProps);
    tap(Btn::Time, -1, 3);
    CHECK(mineTime().repeats == 2 && S.length() == 10 && topAt() == alone);
    look("h_loop");
    {   // as repetições não aparecem como frames: depois dos 5 dele a linha é um fundo seguido, e acende-se o frame do ciclo que se vê
        const int was = S.frame();
        const auto row = [&](int f) {
            S.setFrame(f);
            std::vector<uint8_t> px(static_cast<size_t>(1640) * 720 * 4, 0);
            U.draw(px.data(), 1640 * 4, S);
            const auto at = [&](float x, float y) { return static_cast<int>(px[(static_cast<size_t>(y) * 1640 + static_cast<size_t>(x)) * 4]); };
            const ui::Box p = U.boxOf(S, Btn::Frame, me, 8), q = U.boxOf(S, Btn::Frame, me, 9), one = U.boxOf(S, Btn::Frame, me, 1);
            const float y = p.y + p.h / 2;
            CHECK(at(p.x + 8, y) == at((p.x + p.w + q.x) / 2, y) && at(p.x + 8, y) == at(q.x + 8, y));
            return at(one.x + 1.5f, one.y + one.h / 2);
        };
        CHECK(row(1) == row(6) && row(6) != row(5) && S.length() == 10);
        S.setFrame(was);
    }
    tap(Btn::Time, -1, 2);
    CHECK(mineTime().repeats == 3 && S.length() == 15 && topAt() == alone);
    tap(Btn::Time, -1, 1); tap(Btn::Time, -1, 0);
    CHECK(mineTime().timing == pdoc::TimeNormal && S.length() == 5);
    tap(Btn::Time, -1, 0);
    CHECK(mineTime().timing == pdoc::TimeLoop && mineTime().repeats == 2 && S.length() == 10);
    U.touch(S, app::Down, 1, 1500, 600, t += 500); U.touch(S, app::Up, 1, 1500, 600, t += 20);
    look("j_fita");
    // na repetição não se escolhe; nas originais sim
    CHECK(S.length() == 10 && U.popup() == ui::Popup::None);
    a = mid(Btn::Frame, me, 6); down(a); idle(480); up(a);
    CHECK(!chosen());
    a = mid(Btn::Frame, me, 3); b = mid(Btn::Frame, me, 7);
    down(a); idle(480); to(a, b); up(b);
    CHECK(std::fabs(U.boxOf(S, Btn::Frames, part(Part::Body)).w - 2 * cell) < 3);  // pára no último original
    tap(Btn::Frames, part(Part::Body)); act(Twice);
    CHECK(mine().size() == 7 && S.length() == 14 && S.undo());
    // a camada nova tem um só frame, vazio; o resto da linha dela é um fundo seguido, sem divisões, mas desenha-se lá na mesma
    look();
    U.touch(S, app::Down, 1, 1500, 600, t += 500); U.touch(S, app::Up, 1, 1500, 600, t += 20);
    CHECK(S.document().layers[static_cast<size_t>(top)].frames.size() == 1 && S.document().drawings.at(S.document().layers[static_cast<size_t>(top)].frames[0]).strokes.empty());
    S.setLayer(top); S.setFrame(8); look();
    {
        std::vector<uint8_t> px(static_cast<size_t>(1640) * 720 * 4, 0);
        U.draw(px.data(), 1640 * 4, S);
        const ui::Box q = U.boxOf(S, Btn::Frame, top, 3), n = U.boxOf(S, Btn::Frame, top, 4);
        const auto at = [&](float x) { return px[(static_cast<size_t>(q.y + q.h / 2) * 1640 + static_cast<size_t>(x)) * 4]; };
        CHECK(at(q.x + q.w / 2) == at((q.x + q.w + n.x) / 2) && at(q.x + q.w / 2) == at(n.x + n.w / 2));
    }
    const uint64_t r = S.revision();
    line(400);
    U.tick(S, t += 16);
    look("k_nova");
    CHECK(S.revision() != r && S.undo());
    a = mid(Btn::Frame, top, 0); down(a); idle(480); up(a);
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
