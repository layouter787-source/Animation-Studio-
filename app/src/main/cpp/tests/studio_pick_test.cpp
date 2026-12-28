// O laço de ponta a ponta na sessão (CPU): a caixa e as pegas, os gestos, os botões, o balde e as borrachas, guardar e reabrir.
#include <cmath>
#include <cstdio>
#include <string>
#include <unistd.h>

#include "studio_app.hpp"
using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

static bool near(float a, float b, float e = 0.01f) { return std::fabs(a - b) < e; }

static void geometry() {
    pick::Frame f{100, 50, 300, 150, {}};
    Xform view; view.scale = 2.f; view.ox = 10.f; view.oy = 20.f; view.angle = 0.3f;
    const pick::OnScreen o = pick::onScreen(f, view, 2.f);
    for (int i = 0; i < 4; ++i) CHECK(pick::hit(f, view, 2.f, o.p[2 * i], o.p[2 * i + 1]) == i);
    CHECK(pick::hit(f, view, 2.f, o.p[8], o.p[9]) == pick::Turn);
    float mx, my;
    view.apply(200, 100, &mx, &my);
    CHECK(o.hinge && pick::hit(f, view, 2.f, mx, my) == pick::Hinge);
    view.apply(230, 100, &mx, &my);
    CHECK(pick::hit(f, view, 2.f, mx, my) == pick::Body);
    CHECK(pick::hit(f, view, 2.f, mx + 2000, my) == pick::None);
    // puxar um canto: o do outro lado não sai do sítio, e o puxado acompanha o dedo na diagonal
    for (const bool flip : {false, true}) {
        f.pose = Xform::around(200, 100, 1.5f, 0.7f, flip);
        const float c[4][2] = {{100, 50}, {300, 50}, {300, 150}, {100, 150}};
        for (int g = 0; g < 4; ++g) {
            float ax, ay, bx, by, x, y;
            f.pose.apply(c[g][0], c[g][1], &ax, &ay);
            f.pose.apply(c[(g + 2) % 4][0], c[(g + 2) % 4][1], &bx, &by);
            const Xform m = pick::moveFor(f, static_cast<pick::Grab>(g), ax, ay, bx + (ax - bx) * 1.8f, by + (ay - by) * 1.8f);
            m.apply(bx, by, &x, &y);
            CHECK(near(x, bx) && near(y, by) && near(m.scale, 1.8f, 1e-3f) && !m.flip);
            CHECK(pick::moveFor(f, static_cast<pick::Grab>(g), ax, ay, bx - (ax - bx), by - (ay - by)).scale > 0.f);  // passar para o outro lado não vira a caixa
        }
        // rodar: à volta do centro, e encaixa ao pé dos ângulos retos
        const Xform t = pick::moveFor(f, pick::Turn, 200, 0, 200 + 100 * std::sin(0.5f), 100 - 100 * std::cos(0.5f));
        float x, y;
        t.apply(200, 100, &x, &y);
        CHECK(near(x, 200) && near(y, 100) && near(t.angle, 0.5f, 1e-3f) && near(t.scale, 1.f, 1e-6f));
        const float back = -0.7f + 0.03f;
        const Xform s = pick::moveFor(f, pick::Turn, 200, 0, 200 + 100 * std::sin(back), 100 - 100 * std::cos(back));
        CHECK(near(s.after(f.pose).angle, 0.f, 1e-4f));
    }
    // um ponto continua a poder agarrar-se
    const pick::Frame dot{10, 10, 12, 12, {}};
    const pick::OnScreen d = pick::onScreen(dot, Xform{}, 2.f);
    CHECK(d.p[2] - d.p[0] >= 2 * pick::kLeast * 2.f - 0.01f);
    // o tracejado cobre metade do caminho, seja qual for o tamanho dos pedaços
    for (const int n : {2, 7, 300}) {
        std::vector<float> xy;
        for (int i = 0; i < n; ++i) { xy.push_back(400.f * i / (n - 1)); xy.push_back(5.f); }
        std::vector<marks::Mark> m;
        marks::line(m, xy, 1.f, 1.f, 10.f);
        float on = 0.f;
        for (const marks::Mark& k : m) if (k.argb == 0xFF6E96FFu) on += k.x1 - k.x0;
        CHECK(near(on, 200.f, 1.5f));
    }
}

static void path(app::Session& s, const std::vector<std::pair<float, float>>& p, int64_t& t) {
    s.pointer(app::Down, 1, p[0].first, p[0].second, 0.7f, t += 400);
    for (size_t i = 1; i < p.size(); ++i)
        for (int k = 1; k <= 12; ++k)
            s.pointer(app::Move, 1, p[i - 1].first + (p[i].first - p[i - 1].first) * k / 12, p[i - 1].second + (p[i].second - p[i - 1].second) * k / 12, 0.7f, t += 8);
    s.pointer(app::Up, 1, p.back().first, p.back().second, 0.7f, t += 8);
}

int main() {
    geometry();
    const std::string file = "/tmp/studio_pick_" + std::to_string(::getpid()) + ".anp";
    constexpr int W = 400, H = 300;
    std::vector<uint8_t> kept;
    {
        app::Session s;
        CHECK(s.create(file, W, H, 12));
        s.setViewport(W, H);
        s.setView(Xform{});
        s.onion = false;
        s.dp = 1.f;
        s.stabilizer = 0.f;
        s.snapShapes = false;
        int64_t t = 1000;
        auto shown = [&]() { const app::Tool was = s.tool; s.tool = app::Tool::Pen; s.setView(s.view()); s.render(); s.tool = was; return s.screen(); };
        const Xform home = s.view();
        // uma caixa desenhada e pintada com o balde, e uma borracha por cima dela
        s.width = 5.f;
        path(s, {{60, 60}, {160, 60}, {160, 140}, {60, 140}, {60, 60}}, t);
        s.color = 0xFF20A040u;
        CHECK(s.bucketAt(110, 100));
        s.tool = app::Tool::Eraser;
        s.eraserWidth = 12.f;
        path(s, {{50, 100}, {110, 100}}, t);
        const std::vector<uint8_t> before = shown();
        // no vazio não apanha nada e avisa
        s.tool = app::Tool::Lasso;
        path(s, {{250, 200}, {300, 200}, {300, 250}, {250, 205}}, t);
        CHECK(s.takeMissed() && !s.takeMissed() && !s.picked());
        CHECK(shown() == before);
        // um toque apanha a linha; no vazio larga
        path(s, {{110, 60}}, t);
        CHECK(s.pickedCount() == 1);
        path(s, {{300, 250}}, t);
        CHECK(!s.picked());
        // à volta: a linha e a tinta (a borracha vai com elas)
        auto around = [&]() { path(s, {{40, 40}, {180, 40}, {180, 160}, {40, 160}, {40, 42}}, t); };
        around();
        CHECK(s.pickedCount() == 2);
        CHECK(shown() == before);
        CHECK(!s.marks().empty());
        // mudar de ferramenta ou de frame esconde a caixa; o laço não cria frames
        s.tool = app::Tool::Pen;
        CHECK(!s.picked() && s.marks().empty());
        s.tool = app::Tool::Lasso;
        CHECK(s.picked());
        // arrastar 100 píxeis inteiros: a mesma imagem, 100 píxeis ao lado (buraco da borracha incluído)
        const size_t steps = s.project()->doc.drawings.size();
        s.pointer(app::Down, 1, 120, 80, 1.f, t += 400);
        s.pointer(app::Move, 1, 125, 80, 1.f, t += 8);
        for (int k = 1; k <= 10; ++k) { s.pointer(app::Move, 1, 125.f + 10 * k, 80.f + 5 * k, 1.f, t += 8); s.render(); }
        CHECK(s.lifted() != nullptr);
        const std::vector<uint8_t> live = shown();
        s.pointer(app::Up, 1, 225, 130, 1.f, t += 8);
        const std::vector<uint8_t> slid = shown();
        CHECK(live == slid);
        CHECK(steps == s.project()->doc.drawings.size());
        int worst = 0;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const uint8_t* a = &slid[(static_cast<size_t>(y) * W + x) * 4];
                const uint8_t none[3] = {255, 255, 255};
                const uint8_t* b = x >= 100 && y >= 50 ? &before[(static_cast<size_t>(y - 50) * W + x - 100) * 4] : none;
                for (int k = 0; k < 3; ++k) worst = std::max(worst, std::abs(a[k] - b[k]));
            }
        std::printf("arrastado: pior %d\n", worst);
        CHECK(worst <= 3);
        // um só passo de desfazer; a caixa volta com ele
        CHECK(s.undo() && shown() == before && s.pickedCount() == 2);
        CHECK(s.redo() && shown() == slid && s.pickedCount() == 2);
        // aumentar por um canto e rodar pela pega, e desfazer
        const std::vector<marks::Mark> m = s.marks();
        const marks::Mark corner = m[m.size() - 5], knob = m[m.size() - 1];  // o canto de baixo à direita e a pega
        path(s, {{corner.x0, corner.y0}, {corner.x0 + 40, corner.y0 + 32}}, t);
        CHECK(shown() != slid);
        CHECK(s.undo() && shown() == slid);
        path(s, {{knob.x0, knob.y0}, {knob.x0 + 90, knob.y0 + 60}}, t);
        CHECK(shown() != slid);
        CHECK(s.undo() && shown() == slid);
        // um dedo a mais a meio (zoom) cancela; trocar de ferramenta a meio não estraga nada
        s.pointer(app::Down, 1, 220, 130, 1.f, t += 400);
        s.pointer(app::Move, 1, 260, 150, 1.f, t += 8);
        s.tool = app::Tool::Pen;
        s.pointer(app::Move, 1, 280, 160, 1.f, t += 8);
        s.pointer(app::Cancel, 1, 0, 0, 1.f, t += 8);
        CHECK(!s.lifted() && shown() == slid);
        s.tool = app::Tool::Lasso;
        // apagar e desfazer: volta tudo, tinta incluída
        CHECK(s.erasePicked());
        CHECK(!s.picked());
        CHECK(s.undo() && shown() == slid && s.pickedCount() == 2);
        // copiar, novo frame, colar: igual e no mesmo sítio
        CHECK(s.copyPicked());
        CHECK(s.addFrame() && !s.picked() && s.paste() && s.pickedCount() == 2);
        CHECK(shown() == slid);
        s.setFrame(0);
        CHECK(s.paste());  // no mesmo desenho: ao lado, e escolhida a cópia
        CHECK(shown() != slid && s.pickedCount() == 2);
        for (const bool upright : {false, true}) {  // virar: muda, e virar outra vez dá o mesmo desenho
            const auto was = shown();
            CHECK(s.mirrorPicked(upright) && s.pickedCount() == 2 && shown() != was);
            CHECK(s.mirrorPicked(upright));
            const auto back = shown();
            size_t off = 0;
            for (size_t i = 0; i < was.size(); ++i) off += std::abs(static_cast<int>(was[i]) - static_cast<int>(back[i])) > 6;
            CHECK(off < 20 && s.undo() && s.undo() && shown() == was);
        }
        CHECK(s.mirrorPicked());
        s.setView(home);
        kept = shown();
        CHECK(s.save());
        s.close();
    }
    {   // reabre-se e está igual
        app::Session s;
        CHECK(s.open(file));
        s.setViewport(W, H);
        s.setView(Xform{});
        s.onion = false;
        s.setFrame(0);
        s.render();
        CHECK(s.screen() == kept);
        s.tool = app::Tool::Lasso;
        CHECK(!s.picked() && !s.canPaste());
    }
    {   // cortar com o dedo: metade da linha sai, a outra fica; somar, tirar e desfazer
        app::Session s;
        ::unlink(file.c_str());
        CHECK(s.create(file, W, H, 12));
        s.setViewport(W, H);
        s.setView(Xform{});
        s.onion = false;
        s.snapShapes = false;
        int64_t t = 1000;
        auto shown = [&]() { const app::Tool was = s.tool; s.tool = app::Tool::Pen; s.setView(s.view()); s.render(); s.tool = was; return s.screen(); };
        const auto ink = [&](const std::vector<uint8_t>& p, int x, int y) { return p[(static_cast<size_t>(y) * W + x) * 4] < 60; };
        s.width = 10.f; s.color = 0xFF000000u;
        path(s, {{40, 100}, {260, 100}}, t);
        const std::vector<uint8_t> before = shown();
        s.tool = app::Tool::Lasso;
        const auto left = [&]() { path(s, {{20, 60}, {120, 60}, {120, 140}, {20, 140}, {20, 62}}, t); };
        left();
        CHECK(s.pickedCount() == 1 && shown() == before);
        s.pointer(app::Down, 1, 80, 100, 1.f, t += 400);
        for (int k = 1; k <= 10; ++k) { s.pointer(app::Move, 1, 80, 100 + 6.f * k, 1.f, t += 8); s.render(); }
        const std::vector<uint8_t> live = shown();  // anda 48: os primeiros 12 são o dedo a pousar
        s.pointer(app::Up, 1, 80, 160, 1.f, t += 8);
        const std::vector<uint8_t> cut = shown();
        CHECK(live == cut);
        CHECK(!ink(cut, 100, 100) && ink(cut, 100, 148) && ink(cut, 140, 100) && !ink(cut, 140, 148));
        CHECK(s.undo() && shown() == before && s.pickedCount() == 1);
        CHECK(s.redo() && shown() == cut && s.undo());
        // somar outra ponta e tirar um bocado do meio
        s.lassoJoin = dlasso::Join::Add;
        path(s, {{200, 60}, {290, 60}, {290, 140}, {200, 140}, {200, 62}}, t);
        s.lassoJoin = dlasso::Join::Take;
        path(s, {{70, 60}, {90, 60}, {90, 140}, {70, 140}, {70, 62}}, t);
        CHECK(s.pickedCount() == 1 && s.lassoJoin == dlasso::Join::Take);
        s.lassoJoin = dlasso::Join::New;
        CHECK(s.erasePicked());
        const std::vector<uint8_t> rest = shown();
        CHECK(!ink(rest, 55, 100) && ink(rest, 80, 100) && !ink(rest, 105, 100) && ink(rest, 160, 100) && !ink(rest, 230, 100));
        CHECK(s.undo() && shown() == before);
        // só se corta onde se riscou: o risco abre à direita e a linha sai por aí sem o tocar, por isso vem o resto todo dela
        s.unpick();
        path(s, {{120, 60}, {80, 60}, {80, 140}, {120, 140}}, t);
        CHECK(s.pickedCount() == 1 && s.erasePicked());
        const std::vector<uint8_t> open = shown();
        CHECK(ink(open, 60, 100) && !ink(open, 100, 100) && !ink(open, 160, 100) && !ink(open, 240, 100));
        CHECK(s.undo() && shown() == before);
        // o risco nem lhe toca: leva-a inteira ou deixa-a, mas não a parte
        s.unpick();
        path(s, {{45, 60}, {30, 60}, {30, 140}, {45, 140}}, t);
        CHECK(s.erasePicked() == !ink(shown(), 150, 100));
        const std::vector<uint8_t> uncut = shown();
        CHECK(ink(uncut, 60, 100) == ink(uncut, 240, 100));
        if (uncut != before) CHECK(s.undo());
        // o risco acaba dentro da tinta sem a atravessar: nem corta nem deixa ranhura; quase a atravessar, corta
        for (const float to : {98.f, 104.f}) {
            s.unpick();
            path(s, {{160, 60}, {80, 60}, {80, 140}, {160, 140}, {160, to}}, t);  // vem de baixo; a linha vai de 95 a 105
            CHECK(s.erasePicked());
            const std::vector<uint8_t> left = shown();
            CHECK(ink(left, 60, 100) && !ink(left, 120, 100) && ink(left, 240, 100) == (to < 100.f));
            int stray = 0;
            for (int x = 165; x < 270 && to > 100.f; ++x) for (int y = 90; y < 110; ++y) stray += ink(left, x, y);
            CHECK(stray == 0 && s.undo() && shown() == before);
        }
        // passar do ponto de partida: as pontas que sobram não cortam nada
        s.unpick();
        path(s, {{100, 60}, {60, 60}, {60, 140}, {110, 140}, {110, 50}, {200, 50}, {200, 65}}, t);
        CHECK(s.pickedCount() == 0 || s.erasePicked());
        CHECK(!ink(shown(), 80, 100) && ink(shown(), 125, 100) && ink(shown(), 200, 100));
        CHECK(s.undo() && shown() == before);
        // esticar pelo lado direito: o esquerdo fica, a altura também; comprimir de volta dá o mesmo desenho
        s.unpick();
        CHECK(s.pickAll());
        const auto pull = [&](int knob, float dx, float dy) {
            const pick::OnScreen o = pick::onScreen(s.pickedFrame(), s.view(), s.dp);
            s.pointer(app::Down, 1, o.p[2 * knob], o.p[2 * knob + 1], 1.f, t += 400);
            for (int k = 1; k <= 10; ++k) { s.pointer(app::Move, 1, o.p[2 * knob] + dx * k / 10, o.p[2 * knob + 1] + dy * k / 10, 1.f, t += 8); s.render(); }
            const std::vector<uint8_t> live = shown();
            s.pointer(app::Up, 1, o.p[2 * knob] + dx, o.p[2 * knob + 1] + dy, 1.f, t += 8);
            return live;
        };
        const std::vector<uint8_t> squeezing = pull(6, -120.f, 0.f), squeezed = shown();
        CHECK(squeezing == squeezed);
        CHECK(ink(squeezed, 50, 100) && ink(squeezed, 100, 100) && !ink(squeezed, 200, 100));
        CHECK(ink(squeezed, 90, 97) && !ink(squeezed, 90, 108) && !ink(squeezed, 90, 92));  // não ficou mais fina
        CHECK(s.save(true));
        CHECK(s.undo() && shown() == before);
        pull(7, 0.f, 40.f);  // para baixo: engrossa e não alarga
        const std::vector<uint8_t> tall = shown();
        CHECK(ink(tall, 150, 118) && !ink(before, 150, 118) && ink(tall, 150, 97) && !ink(tall, 150, 92) && !ink(tall, 275, 100));
        CHECK(s.undo() && shown() == before);
        // perspetiva: um canto anda, os outros três ficam
        s.lassoLean = true;
        pull(2, 0.f, 60.f);
        const std::vector<uint8_t> lean = shown();
        // a altura da linha nos mesmos dois pontos dela, antes (x = 90 e 210) e depois (72 e 187)
        const auto high = [&](const std::vector<uint8_t>& px, int x0) { int n = 0; for (int y = 0; y < H; ++y) for (int x = x0 - 3; x <= x0 + 3; ++x) n += ink(px, x, y); return static_cast<double>(n); };
        const double grewLeft = high(lean, 72) / high(before, 90), grewRight = high(lean, 187) / high(before, 210);
        if (grewRight <= grewLeft + 0.1) std::printf("perspetiva: %.2f %.2f\n", grewLeft, grewRight);
        CHECK(grewLeft > 0.95 && grewLeft < 1.3 && grewRight > grewLeft + 0.1 && grewRight < 1.7);
        CHECK(s.undo() && shown() == before);
        // o ponto de rodar: anda sem mexer no desenho, e depois roda-se à volta dele; perto do meio volta ao meio
        s.lassoLean = false;
        const auto hinge = [&](float x, float y) {
            const pick::OnScreen o = pick::onScreen(s.pickedFrame(), s.view(), s.dp);
            CHECK(o.hinge && pick::hit(s.pickedFrame(), s.view(), s.dp, o.p[18], o.p[19]) == pick::Hinge);
            s.pointer(app::Down, 1, o.p[18], o.p[19], 1.f, t += 400);
            for (int k = 1; k <= 10; ++k) s.pointer(app::Move, 1, o.p[18] + (x - o.p[18]) * k / 10, o.p[19] + (y - o.p[19]) * k / 10, 1.f, t += 8);
            s.pointer(app::Up, 1, x, y, 1.f, t += 8);
        };
        const float dp0 = s.dp;
        s.dp = 0.5f;  // uma caixa grande para o dedo
        hinge(60.f, 100.f);
        CHECK(s.pickedFrame().hinged && shown() == before);
        {
            const pick::OnScreen o = pick::onScreen(s.pickedFrame(), s.view(), s.dp);
            const float dx = o.p[8] - 60.f, dy = o.p[9] - 100.f;  // um quarto de volta
            s.pointer(app::Down, 1, o.p[8], o.p[9], 1.f, t += 400);
            for (int k = 1; k <= 20; ++k) { const float a = 1.5707963f * k / 20; s.pointer(app::Move, 1, 60.f + dx * std::cos(a) - dy * std::sin(a), 100.f + dx * std::sin(a) + dy * std::cos(a), 1.f, t += 8); }
            s.pointer(app::Up, 1, 60.f - dy, 100.f + dx, 1.f, t += 8);
            const std::vector<uint8_t> turned = shown();
            CHECK(ink(turned, 61, 101) && ink(turned, 64, 160) && !ink(turned, 120, 100));
        }
        CHECK(s.undo() && shown() == before && s.pickedFrame().hinged);
        hinge(151.f, 101.f);
        CHECK(!s.pickedFrame().hinged);
        s.dp = dp0;
        s.lassoLean = true;
        pull(2, -900.f, -900.f);  // para lá do que é possível: para antes de se dobrar
        CHECK(s.picked() && s.undo() && shown() == before);
        s.unpick();
        CHECK(!s.lassoLean);
        {   // balde num quadrado de linha fina, esticado e inclinado: enche até à linha e não vaza
            app::Session f;
            std::remove("/tmp/studio_pick_bend.studio");
            CHECK(f.create("/tmp/studio_pick_bend.studio", W, H, 12));
            f.setViewport(W, H);
            f.brush = ""; f.width = 0.3f; f.color = 0xFF000000u; f.snapShapes = false;
            int64_t u = 1000;
            const float c[10] = {100, 60, 200, 60, 200, 120, 100, 120, 100, 60};
            f.setView(Xform{});
            f.pointer(app::Down, 1, c[0], c[1], 1.f, u += 400);
            for (int i = 0; i < 4; ++i) for (int k = 1; k <= 20; ++k) f.pointer(app::Move, 1, c[2 * i] + (c[2 * i + 2] - c[2 * i]) * k / 20, c[2 * i + 1] + (c[2 * i + 3] - c[2 * i + 1]) * k / 20, 1.f, u += 8);
            f.pointer(app::Up, 1, c[8], c[9], 1.f, u += 8);
            const int64_t id = f.project()->doc.layers[static_cast<size_t>(f.layer())].drawingAt(0);
            const float all[8] = {-999, -999, 999, -999, 999, 999, -999, 999};
            dlasso::Picked p = dlasso::select(*f.project(), id, all, 4);
            const float from[8] = {100, 60, 200, 60, 200, 120, 100, 120}, to[8] = {70, 50, 230, 70, 220, 110, 70, 150};
            CHECK(dlasso::transform(*f.editor(), *f.project(), id, &p, Xform::corners(from, to)));
            f.tool = app::Tool::Bucket; f.color = 0xFF20A040u;
            f.pointer(app::Down, 1, 150, 90, 1.f, u += 400); f.pointer(app::Up, 1, 150, 90, 1.f, u += 20);
            f.render();
            const std::vector<uint8_t> px = f.screen();
            const auto green = [&](int x, int y) { const uint8_t* q = &px[(static_cast<size_t>(y) * W + x) * 4]; return q[1] > q[0] + 40; };
            CHECK(green(150, 90) && green(76, 60) && green(76, 105) && green(214, 80) && !green(60, 100) && !green(240, 90) && !green(150, 40) && !green(150, 145));
        }
        // nunca o risco e a caixa ao mesmo tempo: a desenhar só o fio, ao largar só a caixa (4 lados, haste e 9 pegas; pequena, não tem ponto de rodar; cada um com contorno)
        s.unpick();
        s.lassoRect = true;
        s.pointer(app::Down, 1, 120, 140, 1.f, t += 400);
        for (int k = 1; k <= 10; ++k) s.pointer(app::Move, 1, 120 - 10.f * k, 140 - 8.f * k, 1.f, t += 8);
        CHECK(s.marks().size() > 20);  // o retângulo, tracejado
        s.pointer(app::Up, 1, 20, 60, 1.f, t += 8);
        CHECK(s.pickedCount() == 1 && s.marks().size() == 28);
        CHECK(s.erasePicked());
        const std::vector<uint8_t> square = shown();
        CHECK(!ink(square, 100, 100) && ink(square, 140, 100));
        CHECK(s.undo() && shown() == before);
        s.lassoRect = false;
        s.unpick();
        s.tool = app::Tool::Pen;
        CHECK(s.pickAll() && s.pickedCount() == 1 && s.tool == app::Tool::Lasso);
        // a varinha: toca-se na cor e fica a área; outro toque tira-a; o vazio também se marca; fora da folha larga; arrastar muda a semelhança
        s.unpick();
        s.lassoWand = true;
        const float dpWas = s.dp;
        s.dp = 1.f;
        const auto touch = [&](float x, float y, float dx) {
            s.pointer(app::Down, 1, x, y, 1.f, t += 400);
            for (int k = 1; k <= 5 && dx != 0.f; ++k) s.pointer(app::Move, 1, x + dx * static_cast<float>(k) / 5.f, y, 1.f, t += 8);
            const size_t lines = s.marks().size();
            s.pointer(app::Up, 1, x + dx, y, 1.f, t += 8);
            return lines;
        };
        CHECK(shown() == before && ink(before, 100, 100));
        touch(100, 100, 0);
        CHECK(s.pickedCount() == 1 && s.area() && shown() == before);
        touch(100, 100, 0);
        CHECK(!s.picked() && !s.area());
        const float loose = s.wandLoose;
        CHECK(touch(100, 100, 60) > 10 && s.pickedCount() == 1 && s.wandLoose > loose);
        s.unpick();
        touch(20, 190, 0);
        CHECK(!s.picked() && s.area() && s.area()->has(20, 190) && !s.area()->has(100, 100) && !s.takeMissed());
        // inverter: passa a ser o que lá está desenhado
        CHECK(s.invertArea() && s.area() && !s.area()->has(20, 190) && s.area()->has(100, 100) && s.pickedCount() == 1);
        CHECK(s.eraseHere() && !ink(shown(), 100, 100));
        CHECK(s.undo() && shown() == before);
        // com a área marcada, encher e pintar é só lá dentro, e o risco ao vivo é o que fica
        s.unpick();
        touch(20, 190, 0);
        {
            const uint32_t ink_ = s.color;
            s.color = 0xFF20A040u;
            const size_t had = s.document().drawings.at(s.drawingShown()).strokes.size();
            CHECK(s.fillArea() && s.document().drawings.at(s.drawingShown()).strokes.size() == had + 1 && s.area());
            CHECK(ink(shown(), 20, 190) && s.undo() && shown() == before && s.area());
            s.invertArea();
            s.tool = app::Tool::Pen;
            s.pointer(app::Down, 1, 100, 60, 1.f, t += 400);
            for (int k = 1; k <= 20; ++k) s.pointer(app::Move, 1, 100, 60 + 4.f * static_cast<float>(k), 1.f, t += 8);
            s.setView(s.view()); s.render();
            const auto live = s.screen();
            s.pointer(app::Up, 1, 100, 140, 1.f, t += 8);
            const auto done = shown();
            CHECK(!ink(live, 100, 70) && !ink(done, 100, 70) && ink(done, 100, 100) && done != before);
            size_t off = 0;
            for (size_t i = 0; i < live.size(); ++i) off += std::abs(static_cast<int>(live[i]) - static_cast<int>(done[i])) > 8;
            CHECK(off < 12);
            // e larga-se sem deixar nada para trás
            s.pointer(app::Down, 1, 100, 60, 1.f, t += 400);
            for (int k = 1; k <= 20; ++k) s.pointer(app::Move, 1, 100, 60 + 4.f * static_cast<float>(k), 1.f, t += 8);
            s.render();
            s.pointer(app::Cancel, 1, 100, 140, 1.f, t += 8);
            CHECK(shown() == done && s.undo() && shown() == before && s.area());
            s.color = ink_;
            s.tool = app::Tool::Lasso;
        }
        touch(-50, 190, 0);
        CHECK(!s.picked() && !s.area() && !s.takeMissed());
        touch(-50, 190, 0);
        CHECK(!s.picked() && s.takeMissed());
        s.lassoWand = false;
        s.dp = dpWas;
        // traços inteiros: meia linha não chega
        s.lassoWhole = true;
        s.unpick();
        left();
        CHECK(!s.picked() && s.takeMissed());
        s.close();
    }
    ::unlink(file.c_str());
    if (!fails) std::printf("studio_pick_test OK\n");
    return fails ? 1 : 0;
}
