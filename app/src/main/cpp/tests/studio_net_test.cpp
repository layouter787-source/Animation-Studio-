// A malha: a superfície, os keyframes, os pincéis, com ossos, no ficheiro, e o dedo a mexer-lhe.
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <unistd.h>
#include <vector>

#include "../studio_app.hpp"
#include "../studio_flex.hpp"
#include "../studio_net.hpp"
using namespace studio;
using namespace studio::net;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)
static bool near(float a, float b, float e = 0.01f) { return std::fabs(a - b) <= e; }
static Seen plain(size_t, float x, float y) { return {x, y, {1.f, 0.f, 0.f, 1.f}}; }

int main() {
    float x, y;
    Net n = make(100.f, 100.f, 300.f, 200.f, 8);
    CHECK(n.cols == 8 && n.rows >= 4 && n.rows <= 5 && n.x0 < 100.f && n.y1 > 200.f);
    std::vector<float> d(n.size() * 2, 0.f);
    const auto at = [&](int c, int r) { return static_cast<size_t>(r * (n.cols + 1) + c); };

    // a superfície: em repouso não mexe nada; passa por cada ponto; uma malha toda levada leva tudo, também fora dela; é contínua
    Bent(n, d).apply(137.f, 151.f, &x, &y);
    CHECK(x == 137.f && y == 151.f);
    d[at(3, 2) * 2] = 14.f; d[at(3, 2) * 2 + 1] = -9.f;
    n.rest(at(3, 2), &x, &y);
    { const float rx = x, ry = y; Bent(n, d).apply(rx, ry, &x, &y); CHECK(near(x, rx + 14.f) && near(y, ry - 9.f)); }
    Bent(n, d).apply(n.x1, n.y1, &x, &y);
    CHECK(near(x, n.x1) && near(y, n.y1));
    { std::vector<float> all(d.size()); for (size_t i = 0; i < all.size(); i += 2) { all[i] = 5.f; all[i + 1] = 7.f; } for (const float px : {-50.f, 100.f, 170.f, 900.f}) { Bent(n, all).apply(px, 130.f, &x, &y); CHECK(near(x, px + 5.f) && near(y, 137.f)); } }
    { const Bent b(n, d); float lx = 0.f, ly = 0.f; for (int i = 0; i <= 4000; ++i) { b.apply(90.f + 0.06f * static_cast<float>(i), 150.f, &x, &y); if (i) CHECK(std::hypot(x - lx, y - ly) < 0.25f); lx = x; ly = y; } }

    // keyframes: marcar, a meio, ritmos, tirar, mudar de frame; a linha do tempo leva e traz
    put(n, 0, std::vector<float>(d.size(), 0.f));
    put(n, 10, d);
    CHECK(n.keys.size() == 2 && near(formAt(n, 5.f)[at(3, 2) * 2], 7.f) && formAt(n, 10.f) == d && formAt(n, 99.f) == d);
    CHECK(length(n) == 11 && !bentAt(n, 0.f) && bentAt(n, 5.f));
    { Net m = n; m.keys[0].ease = motion::Cut; CHECK(formAt(m, 9.f)[at(3, 2) * 2] == 0.f); m.keys[0].ease = motion::Linear; CHECK(near(formAt(m, 2.5f)[at(3, 2) * 2], 3.5f)); }
    {   // um só ponto anda como um keyframe de sempre
        Net m = n;
        std::vector<float> e = d;
        e[at(3, 2) * 2] = 40.f;
        put(m, 25, e);
        motion::Motion one;
        for (const auto& [f, v] : {std::pair<int, float>{0, 0.f}, {10, 14.f}, {25, 40.f}}) { motion::Pose p; p.dx = v; motion::put(one, f, p); }
        for (int f = 0; f <= 25; ++f) CHECK(near(formAt(m, static_cast<float>(f))[at(3, 2) * 2], motion::at(one, static_cast<float>(f)).dx, 0.001f));
        motion::Motion line = timeline(m);
        CHECK(line.keys.size() == 3);
        const motion::Pose mid = motion::at(line, 5.f);
        motion::put(line, 5, mid);                                  // marcar a meio
        timed(m, line);
        CHECK(m.keys.size() == 4 && near(m.keys[1].d[at(3, 2) * 2], motion::at(one, 5.f).dx, 0.001f) && m.keys[2].d == d && m.keys[3].d == e);
        line = timeline(m);
        motion::remove(line, 5); motion::slide(line, 1, 14);
        timed(m, line);
        CHECK(m.keys.size() == 3 && m.keys[1].at == 14 && m.keys[1].d == d);
        shift(m, 3);
        CHECK(m.keys[0].at == 3 && m.keys[2].at == 28);
    }

    // mais e menos pontos: a forma fica, e os presos também
    {
        Net m = n;
        m.held.assign(m.size(), 0); m.held[at(0, 0)] = 1;
        const Net fine = dense(m, 24);
        CHECK(fine.cols == 24 && fine.keys.size() == 2 && fine.stuck(0) && !fine.stuck(fine.size() - 1));
        const Ref a = bentAt(m, 10.f), b = bentAt(fine, 10.f);
        float worst = 0.f;
        for (float px = 90.f; px < 310.f; px += 7.f) for (float py = 95.f; py < 205.f; py += 7.f) { float qx, qy; a->apply(px, py, &x, &y); b->apply(px, py, &qx, &qy); worst = std::max(worst, std::hypot(x - qx, y - qy)); }
        CHECK(worst < 0.8f);
        CHECK(dense(m, 8) == m);
    }

    // os pincéis
    {
        const Net m = make(0.f, 0.f, 400.f, 400.f, 16);
        const std::vector<float> flat(m.size() * 2, 0.f);
        const auto put1 = [&](Brush b, Dab a, std::vector<float> f) { paint(m, f, b, a, plain); return f; };
        const auto shape = [&](const std::vector<float>& f, float px, float py) { Bent(m, f).apply(px, py, &x, &y); };
        std::vector<float> f = put1(Brush::Smudge, {200.f, 200.f, 90.f, 10.f, 0.f, 1.f}, flat);
        shape(f, 200.f, 200.f); CHECK(near(x, 210.f, 0.5f) && near(y, 200.f));
        shape(f, 330.f, 200.f); CHECK(near(x, 330.f));                 // longe não chega
        f = put1(Brush::Bloat, {200.f, 200.f, 90.f, 0.f, 0.f, 0.3f}, flat);
        shape(f, 230.f, 200.f); CHECK(x > 234.f);
        f = put1(Brush::Pinch, {200.f, 200.f, 90.f, 0.f, 0.f, 0.3f}, flat);
        shape(f, 230.f, 200.f); CHECK(x < 226.f);
        f = put1(Brush::Twirl, {200.f, 200.f, 90.f, 0.f, 0.f, 0.3f}, flat);
        shape(f, 230.f, 200.f); CHECK(y > 204.f && std::hypot(x - 200.f, y - 200.f) < 31.f);
        // com força a mais nunca se vira do avesso
        f = flat;
        for (int i = 0; i < 400; ++i) paint(m, f, i % 3 == 0 ? Brush::Smudge : i % 3 == 1 ? Brush::Pinch : Brush::Bloat, {100.f + static_cast<float>(i % 200), 200.f + 60.f * std::sin(static_cast<float>(i)), 80.f, 25.f, 9.f * std::cos(static_cast<float>(i)), 0.9f}, plain);
        size_t turned = 0;
        for (size_t i = 0; i < m.size(); ++i) turned += !detail::fair(m, f, i);
        CHECK(turned == 0);
        const auto rough = [&](const std::vector<float>& v) { double s = 0.; for (float w : v) s += std::fabs(w); return s; };
        std::vector<float> g = f;
        for (int i = 0; i < 60; ++i) paint(m, g, Brush::Relax, {200.f, 200.f, 500.f, 0.f, 0.f, 0.5f}, plain);
        CHECK(rough(g) < rough(f));
        for (int i = 0; i < 60; ++i) paint(m, g, Brush::Restore, {200.f, 200.f, 900.f, 0.f, 0.f, 1.f}, plain);
        CHECK(rough(g) < 0.01 * rough(f));
        // um ponto preso não mexe
        Net h = m;
        h.held.assign(h.size(), 0);
        const int mid = nearest(m, flat, plain, 200.f, 200.f, 50.f);
        CHECK(mid >= 0);
        h.held[static_cast<size_t>(mid)] = 1;
        f = flat;
        paint(h, f, Brush::Smudge, {200.f, 200.f, 90.f, 10.f, 0.f, 1.f}, plain);
        CHECK(f[static_cast<size_t>(mid) * 2] == 0.f && f[static_cast<size_t>(mid) * 2 + 2] > 0.f);
        const auto t0 = std::chrono::steady_clock::now();
        const Net big = make(0.f, 0.f, 400.f, 400.f, kMost);
        f.assign(big.size() * 2, 0.f);
        for (int i = 0; i < 100; ++i) paint(big, f, Brush::Smudge, {200.f, 200.f, 200.f, 1.f, 0.f, 0.5f}, plain);
        std::printf("pincel na malha mais fina: %.2f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 100.);
    }

    // o que se pinta: onde estica, o bocado vem já maior (nunca se aumenta uma imagem); parado não muda nada
    {
        Net m = make(100.f, 60.f, 500.f, 300.f, 8);
        std::vector<float> f(m.size() * 2, 0.f);
        for (size_t i = 0; i < m.size(); ++i) { m.rest(i, &x, &y); if (x > 300.f) f[i * 2] = (x - 300.f) * 1.5f; }
        put(m, 0, f);
        const bones::Skin k(bentAt(m, 0.f));
        const float box[4] = {100.f, 60.f, 500.f, 300.f};
        const auto t0 = std::chrono::steady_clock::now();
        std::vector<flex::Page> pages;
        for (int i = 0; i < 20; ++i) pages = flex::pages(k, Xform{}, box, 1640, 720);
        std::printf("preparar uma imagem com malha: %.2f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 20.);
        CHECK(!pages.empty() && pages.size() <= 2);
        bool grown = false, same = false;
        int lost = 0;
        for (const flex::Page& g : pages) {
            for (const flex::Look& l : g.looks) { grown = grown || l.view.scale >= 2.5f; same = same || l.view.scale == 1.f; }
            for (size_t i = 0; i + 11 < g.tri.size(); i += 12) {
                const float* q = &g.tri[i];
                for (int e = 0; e < 3; ++e) { const float *a = q + e * 4, *b = q + ((e + 1) % 3) * 4; if (std::hypot(a[0] - b[0], a[1] - b[1]) > std::hypot(a[2] - b[2], a[3] - b[3]) * 1.08f) ++lost; }
            }
        }
        CHECK(grown && same && lost == 0);
    }

    // com ossos: a malha dobra primeiro e o osso leva o resultado
    {
        bones::Rig r;
        const int a = bones::add(r, -1, 100.f, 100.f, 200.f, 100.f);
        CHECK(a >= 0);
        std::vector<motion::Pose> q(1);
        q[0].angle = 1.5707963f;
        bones::put(r, 0, q);
        Net m = make(100.f, 60.f, 200.f, 140.f, 4);
        std::vector<float> f(m.size() * 2, 0.f);
        for (size_t i = 0; i < f.size(); i += 2) f[i] = 10.f;
        put(m, 0, f);
        const bones::Ref both = bones::skinAt(r, 0.f, false, {}, bentAt(m, 0.f)), bone = bones::skinAt(r, 0.f);
        CHECK(both && bone && !bones::same(both, bone) && both->mark() != bone->mark());
        float bx, by;
        both->apply(150.f, 100.f, &x, &y); bone->apply(150.f, 100.f, &bx, &by);
        CHECK(near(x, bx, 0.05f) && near(y, by + 10.f, 0.05f));        // dez para a direita, rodado, é dez para baixo
    }

    // a sério, com o dedo
    {
        const std::string path = "/tmp/studio_net_" + std::to_string(::getpid()) + ".anp";
        app::Session S;
        CHECK(S.create(path, 1280, 720, 12));
        S.setViewport(1280, 720);
        S.setView({});
        int64_t t = 1000;
        const auto drag = [&](float ax, float ay, float bx, float by) { t += 600; S.pointer(app::Down, 1, ax, ay, 1.f, t); for (int i = 1; i <= 30; ++i) S.pointer(app::Move, 1, ax + (bx - ax) * i / 30, ay + (by - ay) * i / 30, 1.f, t += 16); S.pointer(app::Up, 1, bx, by, 1.f, t += 16); };
        const auto hold = [&](float ax, float ay, int ms) { t += 600; S.pointer(app::Down, 1, ax, ay, 1.f, t); for (int i = 0; i < ms; i += 16) S.tick(t += 16); S.pointer(app::Up, 1, ax, ay, 1.f, t += 16); };
        S.width = 30.f;
        drag(400, 360, 800, 360);
        const std::vector<uint8_t> flat = (S.render(), S.screen());
        const std::vector<uint8_t> clean = pdoc::canonical(S.document());
        using M = app::Session::Moving;
        CHECK(S.beginMoving(M::Net) && !S.meshed() && S.motionNow().empty() && S.mesh().cols == 8);
        S.endMoving();
        CHECK(pdoc::canonical(S.document()) == clean);                 // só entrar não deixa nada no projeto
        CHECK(S.beginMoving(M::Net) && S.knitting());
        S.knit(false);
        S.setFrame(6);
        S.kneader = Brush::Smudge;
        drag(600, 360, 600, 260);
        CHECK(S.meshed() && S.motionNow().keys.size() == 2 && S.length() == 7);  // o frame de onde se veio também fica
        const bones::Ref skin = S.document().skinOf(S.document().layers[1].net.empty() ? S.document().layers[0] : S.document().layers[1], 6);
        CHECK(skin != nullptr);
        if (skin) { skin->apply(600.f, 360.f, &x, &y); CHECK(y < 340.f && near(x, 600.f, 3.f)); }
        CHECK(S.undo() && !S.meshed() && S.redo() && S.meshed());
        for (const Brush b : {Brush::Bloat, Brush::Twirl, Brush::Relax, Brush::Restore}) {
            S.kneader = b;
            const Net was = S.mesh();
            hold(560, 340, 400);
            CHECK(S.mesh() != was);
        }
        S.kneader = Brush::Hold;
        hold(500, 360, 100);
        CHECK(!S.mesh().held.empty());
        hold(500, 360, 100);
        CHECK(S.mesh().held.empty());                                  // começar num preso solta
        const bones::Ref shape = bones::skinAt({}, 0.f, false, {}, bentAt(S.mesh(), 6.f));
        S.previewMesh(20); S.previewMesh(14); S.endMotion(true);
        CHECK(S.meshAcross() == 14 && S.mesh().keys.size() == 2);
        // puxar um ponto leva-o exatamente ao dedo, com a vista de qualquer maneira
        { Xform v; v.scale = 1.7f; v.angle = 0.5f; v.ox = 120.f; v.oy = -500.f; S.setView(v); }
        S.kneader = Brush::Pull;
        float px, py;
        { const Net m = S.mesh(); const std::vector<float> f = formAt(m, 6.f); const size_t i = m.size() / 2; m.rest(i, &x, &y); S.view().apply(x + f[i * 2], y + f[i * 2 + 1], &px, &py); }
        drag(px, py, px + 60.f, py - 40.f);
        { const Net m = S.mesh(); const std::vector<float> f = formAt(m, 6.f); const size_t i = m.size() / 2; m.rest(i, &x, &y); S.view().apply(x + f[i * 2], y + f[i * 2 + 1], &x, &y); CHECK(std::hypot(x - px - 60.f, y - py + 40.f) < 11.f); }  // menos a folga do dedo antes de começar a arrastar
        S.setView({});
        // guardar e abrir: igual; tirar os keyframes todos: o desenho volta ao que era
        S.endMoving();
        CHECK(S.save());
        const std::vector<uint8_t> was = pdoc::canonical(S.document());  // depois de guardar: o frame em que se está também vai
        S.close();
        CHECK(S.open(path) && pdoc::canonical(S.document()) == was);
        S.setViewport(1280, 720);
        S.setView({});
        CHECK(S.beginMoving(M::Net) && S.meshed());
        S.toggleKey();
        const size_t had = S.motionNow().keys.size();
        S.toggleKey();
        CHECK(S.motionNow().keys.size() != had);
        CHECK(S.resetMotion() && S.motionNow().empty());
        S.setFrame(0);
        S.endMoving();
        S.render();
        CHECK(S.screen() == flat);
        S.close();
        ::unlink(path.c_str());
    }
    // malhas de triângulos: a superfície passa pelos pontos, é contínua, e fora dela segue a beira
    {
        std::vector<float> p;
        for (int j = 0; j < 7; ++j) for (int i = 0; i < 9; ++i) { p.push_back(100.f + 25.f * static_cast<float>(i) + (j % 2 ? 11.f : 0.f)); p.push_back(100.f + 21.f * static_cast<float>(j)); }
        Net w = loose(Auto, p, 9);
        CHECK(w.web && w.size() == 63 && w.web->tris.size() > 80 && !w.empty());
        std::vector<float> f(w.size() * 2, 0.f);
        Bent(w, f).apply(171.f, 163.f, &x, &y);
        CHECK(near(x, 171.f) && near(y, 163.f));
        f[31 * 2] = 9.f; f[31 * 2 + 1] = -6.f; f[12 * 2] = -4.f;
        const Bent b(w, f);
        for (size_t i = 0; i < w.size(); ++i) { b.apply(w.web->x(static_cast<int>(i)), w.web->y(static_cast<int>(i)), &x, &y); CHECK(near(x, w.web->x(static_cast<int>(i)) + f[i * 2], 0.05f) && near(y, w.web->y(static_cast<int>(i)) + f[i * 2 + 1], 0.05f)); }
        float lx = 0.f, ly = 0.f, vx = 0.f, vy = 0.f, jump = 0.f, bend = 0.f;
        for (int i = 0; i <= 6000; ++i) {
            const float px = 60.f + 0.05f * static_cast<float>(i);
            b.apply(px, 158.3f, &x, &y);
            if (i) { jump = std::max(jump, std::hypot(x - lx, y - ly)); if (i > 1 && px > 115.f && px < 290.f) bend = std::max(bend, std::hypot(x - lx - vx, y - ly - vy)); vx = x - lx; vy = y - ly; }
            lx = x; ly = y;
        }
        CHECK(jump < 0.2f);                                             // sem saltos, nem ao sair da malha
        CHECK(bend < 0.012f);                                           // sem bicos nas ligações
        // toda levada, leva tudo, também fora dela
        std::vector<float> all(f.size());
        for (size_t i = 0; i < all.size(); i += 2) { all[i] = 5.f; all[i + 1] = 7.f; }
        for (const float px : {-50.f, 170.f, 900.f}) { Bent(w, all).apply(px, 150.f, &x, &y); CHECK(near(x, px + 5.f, 0.05f) && near(y, 157.f, 0.05f)); }
        // pôr, mudar e tirar um ponto não muda o que já se animou
        put(w, 0, std::vector<float>(f.size(), 0.f)); put(w, 8, f);
        float wx, wy;
        bentAt(w, 8.f)->apply(200.f, 150.f, &wx, &wy);
        const Net more = added(w, {205.f, 171.f});
        CHECK(more.size() == 64 && more.keys.size() == 2 && more.kind == Own);
        bentAt(more, 8.f)->apply(200.f, 150.f, &x, &y);
        CHECK(near(x, wx, 0.6f) && near(y, wy, 0.6f));
        CHECK(without(more, 63).keys == w.keys && without(more, 63).web->pts == w.web->pts);
        const Net moved = placed(w, 31, w.web->x(31) + 3.f, w.web->y(31));
        bentAt(moved, 8.f)->apply(200.f, 150.f, &x, &y);
        CHECK(moved.size() == w.size() && near(x, wx, 1.5f) && near(y, wy, 1.5f));
        // mudar de tipo leva a animação
        const Net grid = carried(w, make(95.f, 95.f, 320.f, 235.f, 12));
        CHECK(!grid.web && grid.keys.size() == 2);
        bentAt(grid, 8.f)->apply(200.f, 150.f, &x, &y);
        CHECK(near(x, wx, 1.5f) && near(y, wy, 1.5f));
        // cortar: dos dois lados do corte ficam duas partes, e um pincel numa não mexe na outra
        Net c = w;
        CHECK(snip(c, 206.f, 50.f, 206.f, 300.f) && !snip(c, 206.f, 50.f, 206.f, 300.f));
        const std::vector<uint8_t> left = island(c, 0);
        size_t in = 0;
        for (size_t i = 0; i < c.size(); ++i) { in += left[i]; CHECK((left[i] != 0) == (c.web->x(static_cast<int>(i)) < 206.f)); }
        CHECK(in > 20 && in < 45);
        tidy(c);
        CHECK(!c.cuts.empty());
        Net bad = c; bad.cuts.push_back({5, 9999}); bad.cuts.push_back({-1, 3}); bad.cuts.push_back({7, 7}); tidy(bad);
        CHECK(bad == c);
    }
    {   // poucos pontos, em linha, repetidos: nada rebenta, e um ponto só leva tudo
        for (const std::vector<float>& p : {std::vector<float>{50.f, 50.f}, {50.f, 50.f, 90.f, 50.f}, {10.f, 10.f, 20.f, 20.f, 30.f, 30.f, 40.f, 40.f}, {5.f, 5.f, 5.f, 5.f, 5.f, 5.f}}) {
            Net w = loose(Own, p, 8);
            std::vector<float> f(w.size() * 2, 0.f);
            for (size_t i = 0; i < f.size(); i += 2) { f[i] = 12.f; f[i + 1] = 3.f; }
            Bent(w, f).apply(33.f, 71.f, &x, &y);
            CHECK(near(x, 45.f, 0.05f) && near(y, 74.f, 0.05f));
        }
        std::vector<float> p;
        unsigned r = 7;
        for (size_t i = 0; i < kMostPoints * 2; ++i) { r = r * 1664525u + 1013904223u; p.push_back(static_cast<float>(r >> 16) * 0.02f); }
        const auto t0 = std::chrono::steady_clock::now();
        const Net w = loose(Own, p, 30);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        CHECK(w.size() == kMostPoints && ms < 120.0);
        std::printf("malha de %zu pontos em %.1f ms\n", w.size(), ms);
    }
    // a sério: automática, à mão, cortar, desfazer, guardar
    {
        const std::string path = "/tmp/studio_net2_" + std::to_string(::getpid()) + ".anp";
        app::Session S;
        CHECK(S.create(path, 1280, 720, 12));
        S.setViewport(1280, 720);
        S.setView({});
        int64_t t = 1000;
        const auto trail = [&](const std::vector<float>& w) { t += 600; S.pointer(app::Down, 1, w[0], w[1], 1.f, t); for (size_t i = 2; i + 1 < w.size(); i += 2) for (int k = 1; k <= 8; ++k) S.pointer(app::Move, 1, w[i - 2] + (w[i] - w[i - 2]) * static_cast<float>(k) / 8.f, w[i - 1] + (w[i + 1] - w[i - 1]) * static_cast<float>(k) / 8.f, 1.f, t += 16); S.pointer(app::Up, 1, w[w.size() - 2], w[w.size() - 1], 1.f, t += 16); };
        using M = app::Session::Moving;
        using K = app::Session::Knit;
        S.width = 40.f;
        trail({300, 200, 300, 560}); trail({700, 200, 700, 560});       // duas folhas lado a lado
        CHECK(S.beginMoving(M::Net) && S.knitting() && !S.meshed());
        S.generate(Auto);
        CHECK(S.meshed() && S.meshKind() == Auto && S.mesh().web);
        const std::vector<uint8_t> one = island(S.mesh(), nearest(S.mesh(), std::vector<float>(S.mesh().size() * 2, 0.f), plain, 300.f, 380.f, 1e30f));
        for (size_t i = 0; i < one.size(); ++i) CHECK((one[i] != 0) == (S.mesh().web->x(static_cast<int>(i)) < 500.f));  // cada folha é uma parte
        const size_t few = S.mesh().size();
        S.previewMesh(20); S.endMotion(true);
        CHECK(S.mesh().size() > few && S.meshAcross() == 20);
        CHECK(S.undo() && S.mesh().size() == few && S.undo() && !S.meshed());
        // contornar só a de cima da esquerda: o resto da folha fica quieto
        S.knitter = K::Loop;
        trail({240, 160, 360, 160, 360, 330, 240, 330, 240, 162});
        CHECK(S.meshed() && S.meshKind() == Own && !S.mesh().held.empty());
        const size_t had = S.mesh().size();
        S.knitter = K::Point;
        trail({300, 420, 300, 420});
        CHECK(S.mesh().size() == had + 1);
        trail({300, 420, 330, 450});                                    // levar um que já lá está
        CHECK(S.mesh().size() == had + 1);
        S.knitter = K::Drop;
        trail({S.mesh().web->x(static_cast<int>(had)), S.mesh().web->y(static_cast<int>(had)), S.mesh().web->x(static_cast<int>(had)) + 1.f, S.mesh().web->y(static_cast<int>(had))});
        CHECK(S.mesh().size() == had);
        S.knitter = K::Cut;
        trail({300, 100, 300, 360});
        const size_t cuts = S.mesh().cuts.size();
        CHECK(cuts > 0 && S.undo() && S.mesh().cuts.size() < cuts && S.redo() && S.mesh().cuts.size() == cuts);
        CHECK(S.undo());
        S.knit(false);
        S.setFrame(6);
        S.kneader = Brush::Smudge;
        trail({300, 240, 330, 240});
        CHECK(S.motionNow().keys.size() == 2);
        const Ref b = bentAt(S.mesh(), 6.f);
        CHECK(b != nullptr);
        if (b) { b->apply(300.f, 240.f, &x, &y); CHECK(x > 308.f); b->apply(300.f, 520.f, &x, &y); CHECK(near(x, 300.f, 1.f) && near(y, 520.f, 1.f)); b->apply(700.f, 300.f, &x, &y); CHECK(near(x, 700.f, 1.f)); }
        S.endMoving();
        CHECK(S.save());
        const std::vector<uint8_t> was = pdoc::canonical(S.document());
        S.close();
        CHECK(S.open(path) && pdoc::canonical(S.document()) == was);
        CHECK(S.beginMoving(M::Net) && !S.knitting() && S.meshKind() == Own);
        S.knit(true);
        S.dropMesh();
        CHECK(!S.meshed() && S.undo() && S.meshed());
        S.close();
        ::unlink(path.c_str());
    }
    // um ficheiro estragado não entra
    { Net m = n; m.cols = 5000; tidy(m); CHECK(m.empty()); m = n; m.keys[0].d.pop_back(); m.keys[1].d[0] = NAN; tidy(m); CHECK(m.keys.size() == 1 && m.keys[0].d[0] == 0.f); }
    if (!fails) std::printf("studio_net_test OK\n");
    return fails ? 1 : 0;
}
