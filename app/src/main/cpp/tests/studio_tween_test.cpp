// Os desenhos do meio: que linha vai para onde, os braços que rodam em vez de encolher, os baldes certos até às linhas, o tempo, e desfazer.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>
#include <vector>
#include <unistd.h>

#include "studio_ui.hpp"
using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

using P = std::vector<std::pair<float, float>>;
static pdoc::Stroke line(const P& p, uint32_t color = 0xFF202020u, float width = 8) {
    pdoc::Stroke s;
    s.color = color; s.width = width; s.taper = 0; s.uid = pdoc::freshUid();
    for (size_t i = 0; i + 1 < p.size(); ++i) for (int k = 0; k < 12; ++k) {
        const float u = static_cast<float>(k) / 12.f;
        s.pts.push_back({p[i].first + (p[i + 1].first - p[i].first) * u, p[i].second + (p[i + 1].second - p[i].second) * u, 1, static_cast<float>(s.pts.size()) * 8});
    }
    s.pts.push_back({p.back().first, p.back().second, 1, 0});
    return s;
}
static P oval(float x, float y, float a, float b, int from = 0, bool back = false) {
    P p;
    for (int i = 0; i <= 40; ++i) { const float t = static_cast<float>((back ? -i : i) + from) * 6.2831853f / 40.f; p.push_back({x + a * std::cos(t), y + b * std::sin(t)}); }
    return p;
}
static float reach(const pdoc::Stroke& s) { return std::hypot(s.pts.back().x - s.pts.front().x, s.pts.back().y - s.pts.front().y); }
static uint32_t pixel(app::Session& S, int x, int y) { S.render(); const uint8_t* p = &S.screen()[(static_cast<size_t>(y) * 800 + static_cast<size_t>(x)) * 4]; return static_cast<uint32_t>(p[0]) << 16 | static_cast<uint32_t>(p[1]) << 8 | p[2]; }

int main() {
    // um braço que dá um quarto de volta não encolhe a meio
    {
        pdoc::Drawing a, b;
        a.strokes = {line({{100, 100}, {300, 100}})};
        b.strokes = {line({{100, 100}, {100, 300}})};
        const tween::Plan p = tween::plan(a, b);
        CHECK(p.pairs.size() == 1);
        for (const double u : {0.25, 0.5, 0.75}) { const auto m = tween::at(a, b, p, u); CHECK(m.size() == 1 && std::fabs(reach(m[0]) - 200.f) < 8.f); }
    }
    // a mesma cara desenhada por outra ordem e com as linhas ao contrário: cada uma encontra a sua
    {
        pdoc::Drawing a, b;
        a.strokes = {line(oval(200, 200, 90, 100)), line({{170, 240}, {200, 255}, {230, 240}}), line({{120, 330}, {60, 420}})};
        b.strokes = {line({{470, 420}, {420, 330}}), line({{530, 242}, {500, 256}, {470, 242}}), line(oval(500, 200, 95, 95, 13, true))};
        const tween::Plan p = tween::plan(a, b);
        CHECK(p.mateA.size() == 3 && p.pairs.size() == 3);
        const auto to = [&](int i) { return p.mateA[static_cast<size_t>(i)] < 0 ? -1 : p.pairs[static_cast<size_t>(p.mateA[static_cast<size_t>(i)])].b.stroke; };
        CHECK(to(0) == 2 && to(1) == 1 && to(2) == 0);
        const auto m = tween::at(a, b, p, 0.5);
        CHECK(m.size() == 3);
        // a cara do meio continua redonda e está a meio caminho
        float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
        for (const pdoc::Stroke& s : m) if (s.pts.size() > 30) for (const auto& q : s.pts) { x0 = std::min(x0, q.x); x1 = std::max(x1, q.x); y0 = std::min(y0, q.y); y1 = std::max(y1, y1 > q.y ? y1 : q.y); }
        CHECK(std::fabs((x0 + x1) * 0.5f - 350.f) < 25.f);
        // ligar à mão manda mais
        const tween::Plan hand = tween::plan(a, b, {{1, 0}});
        CHECK(hand.mateA[1] >= 0 && hand.pairs[static_cast<size_t>(hand.mateA[1])].b.stroke == 0);
        // e desligar também
        const tween::Plan alone = tween::plan(a, b, {{1, -1}});
        CHECK(alone.mateA[1] < 0);
    }

    const std::string path = "/tmp/studio_tween_test.anp";
    ::unlink(path.c_str());
    app::Session S;
    CHECK(S.create(path, 800, 600, 12));
    S.setViewport(800, 600);
    S.onion = false;
    auto v = S.view(); v.scale = 1; v.ox = v.oy = 0; S.setView(v);
    tween::Gap g;
    CHECK(!S.gap(&g) && !S.startBetween(3, true, {}));  // só há um desenho
    S.addFrame();
    auto& doc = const_cast<pdoc::Doc&>(S.document());
    S.setFrame(0);
    doc.drawings[S.drawingShown()].strokes = {line(oval(150, 200, 80, 90)), line(oval(150, 420, 60, 70))};
    S.setFrame(1);
    doc.drawings[S.drawingShown()].strokes = {line(oval(600, 220, 90, 70)), line(oval(600, 420, 70, 60))};
    const uint32_t skin = 0xFFF2C9A0u, blue = 0xFF3B7DE0u;
    for (const int f : {0, 1}) {
        S.setFrame(f);
        const float x = f ? 600.f : 150.f;
        S.color = skin; CHECK(S.bucketAt(x, f ? 220.f : 200.f));
        S.color = blue; CHECK(S.bucketAt(x, 420));
    }
    S.setFrame(0);
    CHECK(S.gap(&g) && g.from == 0 && g.to == 1);
    CHECK(S.startBetween(3, false, {}) && S.betweening());
    CHECK(!S.undo());                        // a meio não se desfaz
    int missed = -1, turns = 0;
    while (!S.tickBetween(&missed) && turns < 50) ++turns;
    CHECK(turns == 2 && missed == 0 && !S.betweening());
    CHECK(S.length() == 5);
    for (int f = 0; f < 5; ++f) {            // em cada um, a cara e o corpo pintados, e nada fora das linhas
        S.setFrame(f);
        const int x = 150 + f * 450 / 4;
        CHECK(pixel(S, x, 205) == (skin & 0xFFFFFFu));
        CHECK(pixel(S, x, 420) == (blue & 0xFFFFFFu));
        CHECK(pixel(S, 20, 20) == 0xFFFFFFu && pixel(S, 780, 580) == 0xFFFFFFu);
    }
    CHECK(S.undo() && S.length() == 2);      // um só passo
    CHECK(S.redo() && S.length() == 5);
    CHECK(S.undo());

    // com espaço de sobra (o desenho dura muitos frames) o tempo da camada não muda
    S.setFrame(0);
    while (S.length() < 9) CHECK(S.copyFrames(0, 0, 0) || S.duplicateFrame());
    {
        pdoc::Layer& l = doc.layers[static_cast<size_t>(S.layer())];
        const int64_t first = l.frames.front(), last = l.frames.back();
        for (size_t i = 0; i + 1 < l.frames.size(); ++i) l.frames[i] = first;
        l.frames.back() = last;
        const int long_ = S.length();
        S.setFrame(3);
        CHECK(S.startBetween(3, true, {}));
        S.endBetween();
        CHECK(S.length() == long_ && l.frames.front() == first && l.frames.back() == last);
        std::vector<int64_t> seen;
        for (const int64_t id : l.frames) if (seen.empty() || seen.back() != id) seen.push_back(id);
        CHECK(seen.size() == 5);
    }
    // uma linha aberta: o balde não se entorna, fica por pintar e diz-se
    S.close();
    ::unlink(path.c_str());
    CHECK(S.create(path, 800, 600, 12));
    S.setViewport(800, 600);
    S.onion = false;
    v = S.view(); v.scale = 1; v.ox = v.oy = 0; S.setView(v);
    S.addFrame();
    auto& d2 = const_cast<pdoc::Doc&>(S.document());
    P open = oval(600, 300, 90, 90);
    open.resize(20);                         // meia volta: nada fecha
    S.setFrame(0); d2.drawings[S.drawingShown()].strokes = {line(oval(150, 300, 90, 90))};
    S.color = blue; CHECK(S.bucketAt(150, 300));
    S.setFrame(1); d2.drawings[S.drawingShown()].strokes = {line(open)};
    S.setFrame(0);
    CHECK(S.startBetween(4, false, {}));
    S.endBetween();
    S.setFrame(4);
    CHECK(pixel(S, 20, 20) == 0xFFFFFFu && pixel(S, 780, 580) == 0xFFFFFFu);
    // com o dedo: arrastar de uma linha para a outra liga-as, largar no vazio separa-as
    {
        app::Session T;
        ::unlink("/tmp/studio_tween_test2.anp");
        CHECK(T.create("/tmp/studio_tween_test2.anp", 1640, 720, 12));
        T.setViewport(1640, 720);
        T.addFrame();
        auto& d3 = const_cast<pdoc::Doc&>(T.document());
        T.setFrame(1); const int64_t two = T.drawingShown();
        T.setFrame(0); const int64_t one = T.drawingShown();
        d3.drawings[one].strokes = {line({{600, 300}, {600, 400}}), line({{700, 300}, {700, 400}})};
        d3.drawings[two].strokes = {line({{900, 300}, {900, 400}}), line({{1000, 300}, {1000, 400}})};
        ui::Ui U;
        U.density = 2.f;
        U.layout(1640, 720);
        U.fit(T);
        int64_t t = 1000;
        const auto tap = [&](ui::Btn b, int layer, int frame) {
            const ui::Box z = U.boxOf(T, b, layer, frame);
            if (z.w <= 0) return false;
            t += 500;
            U.touch(T, app::Down, 1, z.x + z.w * 0.5f, z.y + z.h * 0.5f, t);
            U.touch(T, app::Up, 1, z.x + z.w * 0.5f, z.y + z.h * 0.5f, t + 30);
            return true;
        };
        const auto drag = [&](float x0, float y0, float x1, float y1) {
            T.sheetToScreen(x0, y0, &x0, &y0); T.sheetToScreen(x1, y1, &x1, &y1);
            t += 500;
            CHECK(U.touch(T, app::Down, 1, x0, y0, t));
            CHECK(U.touch(T, app::Move, 1, (x0 + x1) * 0.5f, (y0 + y1) * 0.5f, t + 20));
            CHECK(U.touch(T, app::Up, 1, x1, y1, t + 40));
        };
        const auto make = [&] {              // os traços do primeiro desenho do meio, e desfaz
            CHECK(tap(ui::Btn::Between, -1, 4));
            for (int i = 0; i < 20; ++i) U.tick(T, t += 16);
            CHECK(!T.betweening() && T.length() == 5);
            T.setFrame(2);
            const std::vector<pdoc::Stroke> s = d3.drawings[T.drawingShown()].strokes;
            CHECK(T.undo() && T.length() == 2);
            T.setFrame(0);
            return s;
        };
        const auto open3 = [&] { CHECK(tap(ui::Btn::Frame, T.layer(), 0)); CHECK(tap(ui::Btn::Item, -1, ui::frames::Between)); };
        open3();
        auto s = make();
        CHECK(s.size() == 2 && std::fabs(s[0].pts[0].x - 750.f) < 6.f && std::fabs(s[1].pts[0].x - 850.f) < 6.f);
        open3();
        drag(600, 350, 1000, 350);           // trocadas: a primeira vai para a de fora
        s = make();
        CHECK(s.size() == 2);
        for (const auto& k : s) CHECK(std::fabs(k.pts[0].x - 800.f) < 6.f);
        open3();
        drag(600, 350, 600, 80);             // largada no vazio: fica sozinha
        CHECK(d3.drawings[one].strokes.size() == 2);  // o dedo nunca desenha aqui
        CHECK(tap(ui::Btn::Between, -1, 5));          // fechar não muda nada
        CHECK(T.length() == 2);
        T.close();
        ::unlink("/tmp/studio_tween_test2.anp");
    }
    // guarda-se e abre-se igual
    const int n = S.length();
    S.startBetween(2, false, {});
    S.close();                               // sair a meio acaba primeiro
    CHECK(S.open(path) && S.length() >= n);
    S.close();
    ::unlink(path.c_str());
    if (!fails) std::puts("studio_tween_test OK");
    else std::printf("%d falhas\n", fails);
    return fails != 0;
}
