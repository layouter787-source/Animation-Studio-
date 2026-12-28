// A timeline com o dedo: escolher vários frames, copiar, levar, apagar; e o tipo de cada camada no menu dela.
// argv[1]: letras (TrueType); argv[2]: princípio do nome das imagens a guardar.
#include <cmath>
#include <cstdio>
#include <random>
#include <set>
#include <string>
#include <unistd.h>
#include <vector>
#include "../studio_ui.hpp"
using namespace studio;
using ui::Btn;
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
    const auto chosen = [&] { return U.boxOf(S, Btn::Frames).w > 0; };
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
    const float cell = U.boxOf(S, Btn::Frame, me, 1).x - U.boxOf(S, Btn::Frame, me, 0).x;
    // segurar num frame levanta-o: cai no lugar onde se larga, para a frente e para trás, e os outros chegam-se
    const auto carry = [&](int from, int last, const char* name = nullptr) { S.setFrame(0); look(); a = mid(Btn::Frame, me, from); b = mid(Btn::Frame, me, last); down(a); idle(480); to(a, b); look(name); CHECK(mine().size() == 5); up(b); };
    carry(0, 3, "a_levantado");
    CHECK(mine() == (Ids{was[1], was[2], was[3], was[0], was[4]}) && S.frame() == 3 && !chosen() && S.undo() && mine() == was);
    carry(4, 1);
    CHECK(mine() == (Ids{was[0], was[4], was[1], was[2], was[3]}) && S.frame() == 1 && S.undo() && mine() == was);
    // no mesmo sítio, ou sem arrastar, nada muda; e o fim da fita é o último lugar
    const uint64_t still = S.revision();
    carry(2, 2);
    a = mid(Btn::Frame, me, 1); down(a); idle(480); up(a);
    CHECK(mine() == was && S.revision() == still && !chosen());
    a = mid(Btn::Frame, me, 0); b = {a.first + 7.f * cell, a.second}; down(a); idle(480); to(a, b); up(b);
    CHECK(mine() == (Ids{was[1], was[2], was[3], was[4], was[0]}) && S.undo() && mine() == was);

    // "Vários": arrastar por cima dos frames escolhe-os; arrastar outra vez, fora deles, escolhe de novo
    using namespace ui::frames;
    const auto pick = [&](int from, int last) {
        U.touch(S, app::Down, 1, 5, 600, t += 500); U.touch(S, app::Up, 1, 5, 600, t += 20);
        S.setFrame(from); look(); CHECK(!chosen());
        tap(Btn::Frame, me, from); tap(Btn::Item, -1, Many);
        a = mid(Btn::Frame, me, from); b = mid(Btn::Frame, me, last);
        down(a); to(a, b); look("b_escolher"); up(b);
        CHECK(std::fabs(U.boxOf(S, Btn::Frames).w - static_cast<float>(std::abs(last - from) + 1) * cell) < 3 && mine() == was);
    };
    pick(3, 4);
    a = mid(Btn::Frame, me, 0); b = mid(Btn::Frame, me, 1); down(a); to(a, b); up(b);
    CHECK(chosen() && std::fabs(U.boxOf(S, Btn::Frames).w - 2 * cell) < 3 && U.boxOf(S, Btn::Frames).x < a.first);
    look("c_escolhidos");
    const auto ink = [&](int l, size_t f) { const Ids& x = S.document().layers[static_cast<size_t>(l)].frames; return S.document().drawings.at(x.at(f)).strokes.size(); };
    // arrastar os escolhidos deixa uma cópia nos lugares onde cai, no sítio do que lá estava
    a = mid(Btn::Frames); b = {a.first + 2 * cell, a.second};
    down(a); to(a, b); look("d_na_mao"); CHECK(mine() == was); up(b);
    CHECK(mine().size() == 5 && mine()[0] == was[0] && mine()[1] == was[1] && mine()[4] == was[4] && mine()[2] != was[2] && ink(me, 2) == 1 && ink(me, 3) == 2 && S.frame() == 2 && !chosen());
    CHECK(S.undo() && mine() == was && ink(me, 2) == 3 && S.redo() && ink(me, 2) == 1 && S.undo());
    // a cópia largada depois do 5 dá 10; tocar fora larga a escolha, sem desenhar
    pick(0, 4);
    U.touch(S, app::Down, 1, 5, 600, t += 500); U.touch(S, app::Up, 1, 5, 600, t += 20);
    CHECK(!chosen() && !S.strokeActive() && mine() == was);
    pick(0, 4);
    a = mid(Btn::Frame, me, 0); b = {a.first + 5 * cell, a.second};
    down(a); to(a, b); up(b);
    CHECK(mine().size() == 10 && Ids(mine().begin(), mine().begin() + 5) == was && ink(me, 9) == 5 && S.frame() == 5 && S.undo() && mine() == was);
    // segurar nos escolhidos e arrastar leva-os a eles
    pick(0, 1);
    a = mid(Btn::Frames); b = {a.first + 3 * cell, a.second};
    down(a); idle(480); to(a, b); look("f_mover"); up(b);
    CHECK(mine() == (Ids{was[2], was[3], was[4], was[0], was[1]}) && S.undo() && mine() == was);
    // cancelar a meio não muda nada; tocar noutro frame larga
    pick(0, 1);
    a = mid(Btn::Frames); b = mid(Btn::Frame, me, 4);
    down(a); to(a, b); U.touch(S, app::Cancel, 1, 0, 0, t); look();
    CHECK(mine() == was && chosen());
    tap(Btn::Frame, me, 4);
    CHECK(!chosen() && U.popup() == ui::Popup::None);

    // para outra camada
    {
        CHECK(S.addLayer());
        const int over = S.layer();
        const auto there = [&]() -> const Ids& { return S.document().layers[static_cast<size_t>(over)].frames; };
        const Ids clean = there();
        S.setLayer(me); S.setFrame(0); look();
        const auto send = [&](int from, int last, int on, bool hold = true, const char* name = nullptr) {
            a = hold && !chosen() ? mid(Btn::Frame, me, from) : mid(Btn::Frames);
            down(a); if (hold) idle(480);
            to(a, {a.first, a.second - 60}); idle(32);
            const ui::Box z = U.boxOf(S, Btn::Frame, on, 0);
            CHECK(z.h > 0);
            const float dx = static_cast<float>(last - from) * cell;
            to({a.first, a.second - 60}, {a.first + dx, z.y + z.h / 2}); idle(32); look(name);
            up({a.first + dx, z.y + z.h / 2});
        };
        // barra em baixo e muitas camadas: a lista abre-se debaixo do dedo, e cai na linha onde ele está
        for (int k = 0; k < 5; ++k) CHECK(S.addLayer());
        const int top = S.layer();
        const auto many = [&] { std::vector<Ids> o; for (const auto& l : S.document().layers) o.push_back(l.frames); return o; };
        const std::vector<Ids> base_ = many();
        for (const bool bottom : {true, false}) {
            U.timelineBottom = bottom; look();
            for (const int src : {top, me}) for (int dst = std::max(0, src - 3); dst <= std::min(top, src + 3); ++dst) {
                if (dst == src) continue;
                S.setLayer(src); S.setFrame(0); look(); idle(400); look();
                a = mid(Btn::Frame, src, 0); down(a); idle(480);
                to(a, {a.first + 5, a.second}); idle(32);
                CHECK(many() == base_);
                const float way = dst > src ? -1.f : 1.f;
                ui::Box z{};
                std::pair<float, float> p{a.first, a.second + (bottom ? -60.f : 60.f)};  // sai da linha onde pegou
                to(a, p); idle(16);
                for (int k = 0; k < 400; ++k) {  // anda-se até a linha estar por baixo do dedo
                    z = U.boxOf(S, Btn::Frame, dst, 0);
                    if (z.h > 40 && p.second > z.y + 4 && p.second < z.y + z.h - 4) break;
                    const float goal = z.h > 0 ? z.y + z.h / 2 : p.second + way * 8;
                    const float step = std::max(-8.f, std::min(8.f, goal - p.second));
                    const std::pair<float, float> q{p.first, std::max(2.f, std::min(static_cast<float>(H) - 2, p.second + step))};
                    U.touch(S, app::Move, 1, q.first, q.second, t += 16); idle(16);
                    p = q;
                }
                up(p);
                const auto now = many();
                CHECK(S.layer() == dst && now[static_cast<size_t>(dst)] != base_[static_cast<size_t>(dst)] && S.undo() && many() == base_);
            }
        }
        for (int k = 0; k < 5; ++k) CHECK(S.undo());
        S.setLayer(me); S.setFrame(0); look(); idle(400); look();
        // vai o próprio desenho, no mesmo instante; donde saiu fica um lugar em branco e o resto não muda de tempo
        send(2, 2, over, true, "g_outra_camada");
        CHECK(there().size() == 4 && there()[2] == was[2] && ink(over, 0) == 0 && ink(over, 1) == 0 && ink(over, 3) == 0 && S.layer() == over && S.frame() == 2);
        CHECK(mine().size() == 5 && mine()[1] == was[1] && mine()[3] == was[3] && ink(me, 2) == 0 && S.length() == 5);
        CHECK(S.undo() && mine() == was && there() == clean && S.redo() && there()[2] == was[2]);
        // num lugar ocupado, o que lá está chega-se para o lado: não se perde nada
        S.setLayer(me); S.setFrame(0); look();
        send(1, 2, over);
        CHECK(there().size() == 5 && there()[2] == was[1] && there()[3] == was[2] && S.undo() && S.undo() && mine() == was && there() == clean);
        // uma faixa: uma cópia, sem mexer donde saiu
        S.setLayer(me); pick(1, 3);
        send(2, 2, over, false);
        CHECK(mine() == was && there().size() == 5 && ink(over, 0) == 0 && ink(over, 1) == 2 && ink(over, 3) == 4 && ink(over, 4) == 0 && S.layer() == over && S.undo() && there() == clean);
        // e segurando nela vai ela; o último, que dura até ao fim, lá dura também
        S.setLayer(me); pick(3, 4);
        send(3, 3, over);
        CHECK(there().size() == 5 && there()[3] == was[3] && there()[4] == was[4] && ink(me, 3) == 0 && ink(me, 4) == 0 && S.undo() && mine() == was);
        // um desenho que dura vários frames vai inteiro, e continua a ser um só
        S.setLayer(me); S.setFrame(1); CHECK(S.holdStep(1));
        S.setFrame(0); look();
        CHECK(mine().size() == 6 && mine()[1] == mine()[2]);
        send(1, 1, over);
        CHECK(there().size() == 4 && there()[1] == was[1] && there()[2] == was[1] && ink(me, 1) == 0 && ink(me, 2) == 0 && mine()[3] == was[2]);
        CHECK(S.save(false));
        CHECK(S.undo());
        // depois de um desenho que dura, ele dura até onde o outro cai
        CHECK(S.undo() && mine() == was);
        S.setLayer(over); S.setFrame(0); line(300);
        S.setLayer(me); S.setFrame(0); look();
        send(3, 3, over);
        CHECK(there().size() == 5 && there()[0] == there()[2] && there()[3] == was[3] && ink(over, 0) == 1);
        // ao acaso, muitas vezes: cada desenho é de uma só camada, existe, e desfazer volta sempre ao princípio
        const auto sound = [&] {
            std::set<int64_t> seen;
            for (const auto& l : S.document().layers) {
                const std::set<int64_t> ids(l.drawingIds.begin(), l.drawingIds.end()), used(l.frames.begin(), l.frames.end());
                if (ids.size() != l.drawingIds.size() || l.frames.empty()) return false;
                for (const int64_t f : used) if (f >= 0 && !ids.count(f)) return false;
                for (const int64_t f : ids) if (!seen.insert(f).second || !S.document().drawings.count(f)) return false;
            }
            return true;
        };
        const auto all = [&] { std::vector<Ids> o; for (const auto& l : S.document().layers) o.push_back(l.frames); return o; };
        std::mt19937 rnd(7);
        const auto start = all();
        std::vector<std::vector<Ids>> path_;
        for (int k = 0; k < 400; ++k) {
            const auto now = all();
            S.setLayer(static_cast<int>(rnd() % static_cast<unsigned>(S.layerCount())));
            const int n = static_cast<int>(S.document().layers[static_cast<size_t>(S.layer())].frames.size()), from = static_cast<int>(rnd() % static_cast<unsigned>(n));
            const int last = std::min(n - 1, from + static_cast<int>(rnd() % 3));
            if (S.dropFrames(from, last, static_cast<int>(rnd() % static_cast<unsigned>(S.layerCount())), static_cast<int>(rnd() % 14), rnd() % 2)) path_.push_back(now);
            CHECK(sound());
        }
        CHECK(path_.size() > 200);
        size_t back = 0;
        while (!path_.empty() && S.undo()) { back += all() == path_.back() && sound(); path_.pop_back(); }
        CHECK(back > 40);  // o que o histórico guarda
        while (S.undo() && mine() != was) {}
        for (int k = 0; k < 3 && S.document().layers.size() > static_cast<size_t>(over); ++k) if (!S.undo()) break;
    }
    S.setLayer(me);
    CHECK(mine() == was);

    // o painel do frame: tocar no que já é o atual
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
    CHECK(std::fabs(U.boxOf(S, Btn::Frames).w - 2 * cell) < 3 && mine() == was);
    tap(Btn::Frames);
    CHECK(U.popup() == ui::Popup::FrameMenu && chosen());
    look("l_varios");
    act(Copy);
    CHECK(U.popup() == ui::Popup::None && chosen() && mine() == was);
    tap(Btn::Frame, me, 4);
    S.setFrame(4); open(); act(PasteRight);
    CHECK(mine().size() == 7 && strokes(5) == 3 && strokes(6) == 4 && S.undo() && mine() == was);
    pick(1, 3); tap(Btn::Frames); act(Twice);
    CHECK(mine().size() == 8 && chosen() && strokes(4) == 2 && strokes(6) == 4 && mine()[7] == was[4]);
    tap(Btn::Frames); act(Erase);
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
    tap(Btn::Frame, me, 0); tap(Btn::Item, -1, Many);
    down(a); to(a, b);
    idle(8000);
    CHECK(U.boxOf(S, Btn::Frame, me, 0).w <= 0 && U.boxOf(S, Btn::Frame, me, 44).w > 0);
    up(b);
    tap(Btn::Frames); act(Erase);
    CHECK(mine().size() == 1 && S.undo() && mine().size() == 45);
    // levantado, também: do primeiro lugar ao último, sem largar
    {
        const Ids long_ = mine();
        S.setFrame(0); look();
        a = mid(Btn::Frame, me, 0);
        down(a); idle(480); to(a, b); idle(9000); up(b);
        CHECK(mine().size() == 45 && mine()[44] == long_[0] && mine()[0] == long_[1] && S.undo() && mine() == long_);
    }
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
    {   // "Manter": por baixo do loop, sem o mudar; no cenário está sozinho
        const Ids own = mine();
        const int len = S.length();
        tap(Btn::Time, -1, 4);
        look("k_manter");
        CHECK(S.keeps(me) && S.length() == len && mine() == own && mineTime().timing == pdoc::TimeLoop && U.popup() == ui::Popup::LayerProps);
        tap(Btn::Time, -1, 4);
        CHECK(!S.keeps(me) && mine() == own);
        S.setLayer(0); look();
        U.touch(S, app::Down, 1, 1500, 600, t += 500); U.touch(S, app::Up, 1, 1500, 600, t += 20);
        tap(Btn::Layer, 0);
        look("k_cenario");
        CHECK(U.popup() == ui::Popup::LayerProps && U.boxOf(S, Btn::Time, -1, 0).w <= 0);
        tap(Btn::Time, -1, 4);
        CHECK(S.keeps(0) && S.undo() && !S.keeps(0));
        S.setLayer(me); look();
    }
    U.touch(S, app::Down, 1, 1500, 600, t += 500); U.touch(S, app::Up, 1, 1500, 600, t += 20);
    look("j_fita");
    // na repetição não se escolhe; nas originais sim
    CHECK(S.length() == 10 && U.popup() == ui::Popup::None);
    a = mid(Btn::Frame, me, 6); down(a); idle(480); up(a);
    CHECK(!chosen());
    S.setFrame(3); look(); tap(Btn::Frame, me, 3); tap(Btn::Item, -1, Many);
    a = mid(Btn::Frame, me, 3); b = mid(Btn::Frame, me, 7);
    down(a); to(a, b); up(b);
    CHECK(std::fabs(U.boxOf(S, Btn::Frames).w - 2 * cell) < 3);  // pára no último original
    tap(Btn::Frames); act(Twice);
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
    S.setFrame(0); look(); tap(Btn::Frame, top, 0); tap(Btn::Item, -1, Many);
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
