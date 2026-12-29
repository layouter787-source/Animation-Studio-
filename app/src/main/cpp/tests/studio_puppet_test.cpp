// O que faz dos ossos um boneco a sério: IK de qualquer comprimento, limites, elástico, pontas presas à folha com mistura IK/FK, virar a
// dobra, molas, trocar e espelhar poses, e tudo guardado.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>

#include <string>
#include <unistd.h>

#include "studio_app.hpp"
#include "studio_bones.hpp"
#include "studio_lessons.hpp"
#include "studio_pdoc.hpp"
using namespace studio;
using namespace studio::bones;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)
static bool near(float a, float b, float e = 0.5f) { return std::fabs(a - b) <= e; }

/** Um boneco: tronco (0), cabeça (1), braços (2-3, 4-5), pernas com pé (6-7-8, 9-10-11). A bacia é a raiz. */
static Rig man() {
    Rig r;
    const int body = add(r, -1, 300, 300, 300, 180);
    add(r, body, 300, 180, 300, 120);
    const int l1 = add(r, body, 300, 190, 250, 230), r1 = [&] { add(r, l1, 250, 230, 220, 280); return add(r, body, 300, 190, 350, 230); }();
    add(r, r1, 350, 230, 380, 280);
    const int hip = add(r, -1, 300, 300, 300, 310);   // só para as pernas saírem de um sítio
    r.back().parent = body; r.back().grip = 0;
    for (const float x : {-15.f, 15.f}) { const int a = add(r, hip, 300 + x, 310, 295 + x, 380), b = add(r, a, 295 + x, 380, 300 + x, 450); add(r, b, 300 + x, 450, 325 + x, 455); }
    return r;
}

int main() {
    // uma cauda de seis ossos chega a qualquer sítio ao alcance, sem partir, sem um osso fazer tudo, e sem saltos quando o alvo anda pouco
    {
        Rig t;
        int up = -1;
        for (int i = 0; i < 6; ++i) up = add(t, up, 100.f + 40.f * i, 100, 140.f + 40.f * i, 100);
        CHECK(chain(t, 5).size() == 6);
        std::vector<motion::Pose> p(6);
        for (int k = 0; k <= 60; ++k) {
            const float a = 0.05f * k, d = 230.f - 2.8f * k, x = 100 + d * std::cos(a), y = 100 + d * std::sin(a);
            const std::vector<motion::Pose> was = p;
            pull(t, p, chain(t, 5), x, y);
            const auto at = places(t, p);
            CHECK(near(at[5].x1, x, 0.2f) && near(at[5].y1, y, 0.2f) && near(at[0].x0, 100.f, 0.01f));
            for (size_t i = 0; i + 1 < 6; ++i) CHECK(near(at[i].x1, at[i + 1].x0, 0.05f));
            float most = 0;
            for (size_t i = 0; i < 6; ++i) most = std::max(most, std::fabs(p[i].angle - was[i].angle));
            CHECK(most < (k ? 0.25f : 1.2f));
        }
        int bent = 0;
        for (size_t i = 1; i < 6; ++i) bent += std::fabs(p[i].angle) > 0.1f;
        CHECK(bent >= 4);
        pull(t, p, chain(t, 5), 900, 100);                       // longe de mais: fica esticada para lá
        CHECK(near(places(t, p)[5].x1, 340.f, 2.f));
        t[5].elastic = true;
        pull(t, p, chain(t, 5), 460, 100);                       // elástica: chega, por igual
        CHECK(near(places(t, p)[5].x1, 460.f, 0.5f) && near(p[0].scale, p[4].scale, 0.01f) && p[0].scale > 1.4f);
        pull(t, p, chain(t, 5), 300, 160);                       // e volta ao tamanho
        CHECK(near(p[2].scale, 1.f, 0.01f) && near(places(t, p)[5].y1, 160.f, 0.3f));
        for (Bone& b : t) { b.elastic = false; b.limited = true; b.low = -0.4f; b.high = 0.4f; }
        p.assign(6, {});
        pull(t, p, chain(t, 5), 260, 210);
        CHECK(near(places(t, p)[5].x1, 260.f, 2.f) && near(places(t, p)[5].y1, 210.f, 2.f));
        pull(t, p, chain(t, 5), 100, 60);                        // não chega lá sem partir: pára nos limites
        for (const motion::Pose& q : p) CHECK(q.angle >= -0.4001f && q.angle <= 0.4001f);
    }

    Rig r = man();
    CHECK(r.size() == 13);
    // ossos: 0 tronco 1 cabeça 2,3 4,5 braços 6 bacia 7,8,9 e 10,11,12 pernas
    CHECK((chain(r, 3) == std::vector<size_t>{2, 3}) && (chain(r, 8) == std::vector<size_t>{7, 8}) && (chain(r, 9) == std::vector<size_t>{7, 8, 9}));

    // os dois pés presos: o corpo baixa e anda, e eles ficam, também entre os keyframes
    put(r, 0, stanceAt(r, 0));
    pin(r, 8, 0, true);
    pin(r, 11, 0, true);
    CHECK(r[8].goal.keys.size() == 1 && near(placesAt(r, 0)[8].y1, 450.f) && skinAt(r, 0) == nullptr);
    {
        const Stance was = stanceAt(r, 20);
        Stance now = was;
        carry(r, now.poses, 0, 330, 340);
        hold(r, was, now);
        put(r, 20, now);
        for (int f = 0; f <= 20; ++f) {
            const auto at = placesAt(r, static_cast<float>(f));
            CHECK(near(at[8].x1, 285.f, 0.3f) && near(at[8].y1, 450.f, 0.3f) && near(at[11].x1, 315.f, 0.3f) && near(at[11].y1, 450.f, 0.3f));
            CHECK(near(at[9].turn, 0.f, 0.01f));                 // o pé continua assente
        }
        CHECK(near(placesAt(r, 20)[0].x0, 330.f) && near(placesAt(r, 20)[0].y0, 340.f) && std::fabs(placesAt(r, 20)[8].turn) > 0.2f);
    }
    // virar o joelho não tira o pé do sítio
    {
        const Stance was = stanceAt(r, 20);
        Stance now = was;
        const float knee = places(r, was.poses)[8].x0;
        flip(r, now.poses, chain(r, 8));
        hold(r, was, now);
        const auto at = places(r, now.poses);
        CHECK(near(at[8].x1, 285.f, 0.3f) && near(at[8].y1, 450.f, 0.3f) && std::fabs(at[8].x0 - knee) > 15.f);
    }
    // soltar daqui em diante: o que se via neste frame não muda, e passa-se de preso a solto aos poucos
    {
        const auto before = placesAt(r, 20);
        pin(r, 8, 20, false);
        const auto after = placesAt(r, 20);
        for (size_t i = 0; i < r.size(); ++i) CHECK(near(before[i].x1, after[i].x1, 0.05f) && near(before[i].y1, after[i].y1, 0.05f));
        CHECK(motion::at(r[8].goal, 0).alpha == 1.f && motion::at(r[8].goal, 20).alpha == 0.f);
        Stance s = stanceAt(r, 40);
        s.poses[7].angle += 0.8f;
        put(r, 40, s);
        std::vector<Place> last = placesAt(r, 0);
        float most = 0;
        for (float f = 0.5f; f <= 40; f += 0.5f) { const auto at = placesAt(r, f); for (size_t i = 0; i < r.size(); ++i) most = std::max(most, std::hypot(at[i].x1 - last[i].x1, at[i].y1 - last[i].y1)); last = at; }
        CHECK(most < 6.f);                                       // nada salta
        CHECK(std::fabs(placesAt(r, 40)[8].x1 - 285.f) > 20.f);
        pin(r, 8, 0, false);
        CHECK(r[8].goal.empty() && !r[11].goal.empty());
    }

    // guardar e abrir
    r[1].spring = 0.5f; r[3].limited = true; r[3].low = -0.2f; r[3].high = 2.f; r[5].elastic = true; r[6].grip = 0.f; r[2].grip = 1.7f;
    {
        pdoc::Layer l, n;
        l.id = 7; l.frames = {-1}; l.bones = r;
        CHECK(pdoc::decodeLayer(pdoc::encodeLayer(l), &n) && n.bones == r);
        l.bones = {}; add(l.bones, -1, 0, 0, 50, 0);
        const size_t plain = pdoc::encodeLayer(l).size();
        l.bones[0].spring = 0.3f;
        CHECK(pdoc::encodeLayer(l).size() > plain);              // sem nada disto o ficheiro é o de sempre
    }

    // um osso com força 0 não puxa o desenho
    {
        Rig k;
        add(k, -1, 0, 0, 100, 0); add(k, -1, 0, 20, 100, 20);
        k[1].grip = 0.f;
        std::vector<motion::Pose> p(2);
        p[1].dy = 80;
        float x, y;
        Skin(k, p).apply(50, 19, &x, &y);
        CHECK(near(y, 19.f, 0.1f));
    }

    // molas: a ponta atrasa-se, passa para lá e acalma no sítio; igual por qualquer ordem; de rastos de uma cauda, onda
    {
        Rig h;
        const int head = add(h, -1, 200, 200, 200, 100);
        int up = head;
        for (int i = 0; i < 3; ++i) { up = add(h, up, 200, 100.f + 30.f * i, 200, 130.f + 30.f * i); h.back().spring = 0.4f; }
        std::vector<motion::Pose> p(4);
        put(h, 0, p);
        put(h, 10, p);
        p[0].dx = 150;
        put(h, 16, p);
        CHECK(skinAt(h, 5) == nullptr);                          // parado não abana
        const auto rigid = placesAt(h, 13, true), soft = placesAt(h, 13);
        CHECK(soft[1].x1 < rigid[1].x1 - 3.f && soft[3].x1 < rigid[3].x1 - 10.f && near(soft[0].x1, rigid[0].x1, 0.01f));
        float over = 0;
        for (int f = 16; f < 40; ++f) over = std::max(over, placesAt(h, static_cast<float>(f))[3].x1 - 350.f);
        CHECK(over > 3.f && over < 80.f);
        CHECK(near(placesAt(h, 110)[3].x1, 350.f, 1.f) && near(placesAt(h, 110)[3].y1, 190.f, 1.f));
        const auto a = placesAt(h, 22);
        placesAt(h, 3); placesAt(h, 50);
        const auto b = placesAt(h, 22);
        CHECK(a[3].x1 == b[3].x1 && a[3].y1 == b[3].y1);
        for (int f = 0; f < 60; ++f) { const auto at = placesAt(h, static_cast<float>(f)); for (const Place& q : at) CHECK(near(std::hypot(q.x1 - q.x0, q.y1 - q.y0), h[static_cast<size_t>(&q - at.data())].length())); }
        const auto t0 = std::chrono::steady_clock::now();
        for (int f = 0; f < 100; ++f) skinAt(h, static_cast<float>(f) + 60.f);
        std::printf("molas: %.3f ms por frame\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 100);
    }

    // trocar os lados: o passo da esquerda passa para a direita; duas vezes, volta ao que era. Ao espelho, o corpo vira-se
    {
        Rig m = man();
        const std::vector<size_t> w = pairs(m);
        CHECK(w[2] == 4 && w[3] == 5 && w[7] == 10 && w[8] == 11 && w[9] == 12 && w[0] == 0 && w[1] == 1);
        std::vector<motion::Pose> p(m.size());
        p[0].angle = 0.2f; p[7].angle = 0.5f; p[8].angle = -0.3f; p[2].angle = 0.7f;
        const auto was = places(m, p), now = places(m, swapped(m, p, false)), back = places(m, swapped(m, swapped(m, p, false), false)), glass = places(m, swapped(m, p, true));
        for (size_t i = 0; i < m.size(); ++i) {
            CHECK(near(std::remainder(direction(now[i]) - direction(was[w[i]]), kTurn), 0.f, 0.001f));
            CHECK(near(back[i].x1, was[i].x1, 0.05f) && near(back[i].y1, was[i].y1, 0.05f));
            CHECK(near(std::remainder(direction(glass[i]) + direction(was[w[i]]) - kTurn * 0.5f, kTurn), 0.f, 0.001f));
        }
    }
    // ---------- o modo Boneco ----------
    {
        const std::string path = "/tmp/studio_puppet_" + std::to_string(::getpid()) + ".anp";
        app::Session S;
        CHECK(S.create(path, 1280, 720, 12, {}, true) && S.puppet());
        S.setViewport(1280, 720);
        S.setView({});
        int64_t t = 1000;
        S.width = 20.f;
        const auto drag = [&](float ax, float ay, float bx, float by) { t += 600; S.pointer(app::Down, 1, ax, ay, 1.f, t); for (int i = 1; i <= 30; ++i) S.pointer(app::Move, 1, ax + (bx - ax) * i / 30, ay + (by - ay) * i / 30, 1.f, t += 16); S.pointer(app::Up, 1, bx, by, 1.f, t += 16); };
        const auto touch = [&](float x, float y) { t += 600; S.pointer(app::Down, 1, x, y, 1.f, t); S.pointer(app::Up, 1, x, y, 1.f, t += 40); };
        // três partes: tronco, braço esquerdo e direito; e uma mancha longe
        S.color = 0xFFFF0000u; drag(640, 260, 640, 460);
        S.addLayer(); S.color = 0xFF00FF00u; drag(600, 280, 560, 420);
        S.addLayer(); S.color = 0xFF0000FFu; drag(680, 280, 720, 420);
        S.addLayer(); drag(1000, 600, 1060, 600);
        const int arm = 2;
        const std::vector<uint8_t> drawn = (S.render(), S.screen());
        CHECK(S.beginMoving(app::Session::Moving::Bones) && S.building());
        Rig r;
        const int body = add(r, -1, 640, 460, 640, 260), l = add(r, body, 600, 280, 580, 350), l2 = add(r, l, 580, 350, 560, 420), q = add(r, body, 680, 280, 700, 350);
        const int q2 = add(r, q, 700, 350, 720, 420);
        S.adopt(r);
        S.build(false);                                          // da primeira vez liga-se tudo sozinho
        const auto& L = S.document().layers;
        const auto kind0 = [&](int n) -> const pdoc::Layer& { int k = 0; for (const pdoc::Layer& y : L) if (y.kind == 0 && k++ == n) return y; return L.front(); };
        CHECK((kind0(0).binds == std::vector<int32_t>{body}) && (kind0(1).binds == std::vector<int32_t>{l, l2}) && (kind0(arm).binds == std::vector<int32_t>{q, q2}) && kind0(3).binds.size() == 1);
        // puxar a mão direita: só o braço direito mexe; os outros ficam, ponto por ponto
        drag(720, 420, 800, 300);
        CHECK(!S.building() && S.motionNow().keys.size() == 1);
        const bones::Ref right = S.document().skinOf(kind0(arm), 0), left = S.document().skinOf(kind0(1), 0);
        float x, y, a, b;
        CHECK(right && right->size() == 2 && left);
        right->apply(720, 420, &x, &y); left->apply(560, 420, &a, &b);
        CHECK(near(x, 800, 3) && near(y, 300, 3) && near(a, 560, 0.01f) && near(b, 420, 0.01f));
        CHECK(!S.document().skinOf(L.front(), 0));               // o cenário não segue ossos
        // no Desenho vê-se tudo em repouso, e desenha-se logo; a reproduzir vê-se a pose
        S.endMoving();
        S.render();
        CHECK(S.screen() == drawn && !S.posed());
        // o que se liga à mão, e a camada solta
        CHECK(S.beginMoving(app::Session::Moving::Bones) && !S.building());
        S.build(true); S.tying = true;
        S.setLayer(static_cast<int>(&kind0(3) - &L.front()));
        S.toggleLoose();
        CHECK(S.loose() && !S.document().skinOf(kind0(3), 0));
        touch(640, 360);
        CHECK(!S.loose() && (kind0(3).binds == std::vector<int32_t>{body}));
        touch(590, 315);
        CHECK(kind0(3).binds.size() == 2);
        touch(640, 360); touch(590, 315);
        CHECK(S.loose());                                        // sem nenhum, fica solta
        CHECK(S.undo() && !S.loose() && S.undo() && S.undo() && S.undo() && S.loose());
        S.endMoving();
        // fechar e abrir: igual
        const std::vector<uint8_t> was = pdoc::canonical(S.document());
        CHECK(S.save());
        S.close();
        CHECK(S.open(path) && S.puppet() && S.rig().size() == 5 && pdoc::canonical(S.document()) == was);
        // com mais uma animação, o filme e o boneco guardam-se cada um no seu lugar
        CHECK(S.newAnimation() >= 0 && S.puppet());
        const std::vector<uint8_t> two = pdoc::canonical(S.document());
        CHECK(S.save());
        S.close();
        CHECK(S.open(path) && S.document().parked.size() == 1 && pdoc::canonical(S.document()) == two);
        // os pares esquerda/direita num corpo inteiro
        S.close();
        CHECK(S.create(path + "2", 1280, 720, 12, {}, true));
        S.setViewport(1280, 720);
        CHECK(S.beginMoving(app::Session::Moving::Bones) && S.rig().empty());  // um Boneco novo não traz ossos: é a pessoa que os põe
        S.adopt(learn::dummy(500.f, 80.f, 780.f, 640.f));
        CHECK(S.rig().size() == 16);
        const std::vector<size_t> w = pairs(S.rig());
        CHECK(w[4] == 7 && w[5] == 8 && w[6] == 9 && w[10] == 13 && w[12] == 15 && w[3] == 3 && w[2] == 2);
        S.close();
        CHECK(S.create(path + "3", 1280, 720, 12) && !S.puppet());
        S.close();
        for (const char* e : {"", "2", "3"}) ::unlink((path + e).c_str());
    }
    if (!fails) std::printf("studio_puppet_test OK\n");
    return fails ? 1 : 0;
}
