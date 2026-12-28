// O motor dos keyframes: as contas entre dois frames, e o que se faz aos keyframes.
#include <cstdio>
#include "../studio_motion.hpp"
#include "../studio_pdoc.hpp"
using namespace studio;
using namespace studio::motion;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)
static bool near(float a, float b, float e = 1e-3f) { return std::fabs(a - b) <= e; }

int main() {
    Motion m;
    CHECK(at(m, 5.f) == Pose{} && xformAt(m, 5).identity() && length(m) == 0);
    put(m, 4, {10.f, 0.f, 1.f, 0.f, 1.f});
    CHECK(near(at(m, 0.f).dx, 10.f) && near(at(m, 99.f).dx, 10.f) && length(m) == 5);  // um só: fica assim sempre
    put(m, 14, {110.f, 50.f, 4.f, 7.f, 0.f});
    // suave: metade a meio, devagar nas pontas, e a escala por razões
    Pose p = at(m, 9.f);
    CHECK(near(p.dx, 60.f, 0.01f) && near(p.dy, 25.f, 0.01f) && near(p.scale, 2.f) && near(p.angle, 3.5f) && near(p.alpha, 0.5f));
    CHECK(at(m, 5.f).dx - 10.f < 5.f && 110.f - at(m, 13.f).dx < 5.f);
    CHECK(at(m, 4.f) == m.keys[0].pose && at(m, 14.f) == m.keys[1].pose);
    // cada curva
    const auto half = [&](int e) { m.keys[0].ease = e; return at(m, 9.f).dx; };
    CHECK(near(half(Linear), 60.f, 0.01f) && half(SpeedUp) < 50.f && half(SlowDown) > 70.f && half(Cut) == 10.f);
    CHECK(half(Overshoot) > 110.f && at(m, 14.f).dx == 110.f);
    m.keys[0].ease = Smooth;
    // no meio de três não pára, mas nunca vai além do que se marcou
    Motion r;
    put(r, 0, {0.f, 0.f, 1.f, 0.f, 1.f}); put(r, 10, {100.f, 100.f, 1.f, 0.f, 1.f}); put(r, 20, {200.f, 0.f, 1.f, 0.f, 1.f});
    CHECK(at(r, 11.f).dx - at(r, 9.f).dx > 12.f);        // em x segue caminho
    CHECK(at(r, 10.f).dy - at(r, 9.f).dy < 5.f);         // em y volta para trás: trava lá em cima
    float last = -1.f;
    for (int f = 0; f <= 200; ++f) { const Pose q = at(r, f * 0.1f); CHECK(q.dx >= last && q.dy <= 100.001f && q.dy >= -0.001f); last = q.dx; }
    // um troço seco não empurra o vizinho
    r.keys[1].ease = Cut;
    CHECK(at(r, 19.9f).dx == 100.f && at(r, 20.f).dx == 200.f && 100.f - at(r, 9.f).dx < 5.f);
    // pôr, tirar, levar
    put(r, 5, {1.f, 2.f, 1.f, 0.f, 1.f});
    CHECK(r.keys.size() == 4 && r.keys[1].at == 5 && r.find(5) == 1 && r.find(6) == -1);
    put(r, 5, {3.f, 2.f, 1.f, 0.f, 1.f});
    CHECK(r.keys.size() == 4 && r.keys[1].pose.dx == 3.f);
    CHECK(slide(r, 1, 50) == 9 && slide(r, 1, -4) == 1 && slide(r, 3, 40) == 40 && slide(r, 0, -1) == 0);
    CHECK(r.segment(0) == 0 && r.segment(1) == 1 && r.segment(39) == 2 && r.segment(40) == 2 && r.segment(500) == 2);
    CHECK(remove(r, 1) && !remove(r, 1) && r.keys.size() == 3);
    put(r, 25, {});
    CHECK(r.keys[2].ease == Cut);  // entra num troço seco: continua seco
    shift(r, 3);
    CHECK(r.keys[0].at == 3 && r.keys.back().at == 43);
    // a pose e a transformação dizem o mesmo, e o ponto de rodar muda sem nada saltar
    m.px = 30.f; m.py = 40.f;
    const Xform before = xform(m.keys[1].pose, m.px, m.py);
    const Pose back = poseOf(before, m.px, m.py, m.keys[1].pose.angle, 0.f);
    CHECK(near(back.dx, 110.f, 0.01f) && near(back.dy, 50.f, 0.01f) && near(back.scale, 4.f));
    repivot(m, -200.f, 90.f);
    const Xform after = xform(m.keys[1].pose, m.px, m.py);
    for (const float x : {0.f, 700.f}) for (const float y : {0.f, 300.f}) {
        float ax, ay, bx, by;
        before.apply(x, y, &ax, &ay); after.apply(x, y, &bx, &by);
        CHECK(near(ax, bx, 0.02f) && near(ay, by, 0.02f));
    }
    CHECK(m.keys[1].pose.angle == 7.f);  // com as voltas todas
    // valores estragados
    Motion bad;
    bad.keys = {{9, {NAN, 0.f, 0.f, 0.f, 4.f}, 77}, {2, {}, 1}, {9, {}, 0}};
    tidy(bad);
    CHECK(bad.keys.size() == 2 && bad.keys[0].at == 2 && bad.keys[1].pose.dx == 0.f && bad.keys[1].pose.scale == kLeastScale && bad.keys[1].pose.alpha == 1.f && bad.keys[1].ease == Smooth);

    // no projeto: grava-se, lê-se, e conta para a duração
    pdoc::Layer l, n;
    l.id = 7; l.frames = {-1};
    const std::vector<uint8_t> plain = pdoc::encodeLayer(l);
    l.move = m;
    CHECK(pdoc::encodeLayer(l).size() > plain.size() && pdoc::decodeLayer(pdoc::encodeLayer(l), &n) && n.move == m && n.timing == pdoc::TimeNormal);
    l.timing = pdoc::TimeFree; l.start = 6;
    CHECK(pdoc::decodeLayer(pdoc::encodeLayer(l), &n) && n.move == m && n.timing == pdoc::TimeFree && n.start == 6);
    CHECK(pdoc::decodeLayer(plain, &n) && n.move.empty());  // um projeto antigo
    std::vector<uint8_t> cut = pdoc::encodeLayer(l);
    cut.resize(cut.size() - 5);
    CHECK(!pdoc::decodeLayer(cut, &n));
    pdoc::Doc d, e;
    d.layers.push_back(l);
    CHECK(d.length() == 15);
    put(d.camera, 30, {});
    CHECK(d.length() == 31);
    CHECK(pdoc::decodeCamera(pdoc::encodeCamera(d), &e) && e.camera == d.camera);
    l.opacity = 50;
    CHECK(pdoc::Doc::opacityAt(l, 0) == 50 && pdoc::Doc::opacityAt(l, 9) == 25 && pdoc::Doc::opacityAt(l, 20) == 0);
    l.visible = false;
    CHECK(pdoc::Doc::opacityAt(l, 0) == 0);
    if (!fails) std::printf("studio_motion_test OK\n");
    return fails ? 1 : 0;
}
