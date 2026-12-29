// Os ossos (studio_bones.hpp): a conta de um frame, mexer neles, e guardá-los no projeto.
#include <cstdio>
#include <tuple>

#include "studio_bones.hpp"
#include "studio_flex.hpp"
#include "studio_pdoc.hpp"

using namespace studio;
using namespace studio::bones;

static int fails = 0;
#define CHECK(x) do { if (!(x)) { ++fails; std::printf("FALHA linha %d: %s\n", __LINE__, #x); } } while (0)
static bool near(float a, float b, float e = 0.02f) { return std::fabs(a - b) <= e; }

int main() {
    Rig r;
    CHECK(skinAt(r, 0.f) == nullptr && length(r) == 0);
    const int a = add(r, -1, 100.f, 100.f, 200.f, 100.f), b = add(r, a, 200.f, 100.f, 300.f, 100.f), c = add(r, b, 300.f, 100.f, 340.f, 100.f);
    CHECK(a == 0 && b == 1 && c == 2 && add(r, -1, 0.f, 0.f, 1.f, 1.f) == -1);
    CHECK(skinAt(r, 0.f) == nullptr);

    // rodar o do meio leva a mão atrás e deixa o ombro onde estava
    std::vector<motion::Pose> p = posesAt(r, 0.f);
    put(r, 0, p);
    CHECK(skinAt(r, 0.f) == nullptr);  // marcado, mas em repouso
    p[1].angle = 1.5707963f;
    put(r, 10, p);
    CHECK(length(r) == 11 && timeline(r).keys.size() == 2);
    std::vector<Place> at = placesAt(r, 10.f);
    CHECK(near(at[0].x1, 200.f) && near(at[1].x1, 200.f) && near(at[1].y1, 200.f) && near(at[2].x1, 200.f) && near(at[2].y1, 240.f));
    CHECK(near(placesAt(r, 5.f)[1].turn, 0.7854f, 0.001f));  // o mesmo ritmo das camadas

    // o desenho: longe da junta cada lado é rígido; na junta não encolhe
    const Ref s = skinAt(r, 10.f);
    CHECK(s != nullptr);
    float x, y;
    CHECK(s->apply(130.f, 104.f, &x, &y) == 0 && near(x, 130.f, 0.3f) && near(y, 104.f, 0.3f));
    CHECK(s->apply(260.f, 95.f, &x, &y) == 1 && near(x, 205.f, 0.3f) && near(y, 160.f, 0.3f));
    for (const float k : {-20.f, -8.f, 8.f, 20.f}) {
        s->apply(200.f, 100.f + k, &x, &y);
        CHECK(near(std::hypot(x - 200.f, y - 100.f), std::fabs(k), 0.05f));
    }
    s->apply(200.f, 100.f, &x, &y);
    CHECK(near(x, 200.f) && near(y, 100.f));
    CHECK(same(s, skinAt(r, 10.f)) && s->mark() == skinAt(r, 10.f)->mark() && !same(s, skinAt(r, 9.f)) && s->mark() != skinAt(r, 9.f)->mark() && !same(s, nullptr));

    // esticar: a ponta anda e o que está preso a ela também
    std::vector<motion::Pose> q(3);
    q[0].scale = 1.5f;
    at = places(r, q);
    CHECK(near(at[0].x1, 250.f) && near(at[1].x0, 250.f) && near(at[1].x1, 350.f));
    Skin(r, q).apply(150.f, 100.f, &x, &y);
    CHECK(near(x, 175.f, 0.3f) && near(y, 100.f, 0.3f));

    // o caminho de um osso sozinho é o de quem está longe da junta, rodado e esticado
    q.assign(3, {});
    q[0].scale = 1.4f; q[0].angle = 0.6f; q[1].angle = -1.1f; q[1].dx = 12.f;
    {
        const Skin k(r, q);
        for (const auto& [i, px, py] : {std::tuple<size_t, float, float>{0, 108.f, 101.f}, {1, 250.f, 99.f}}) {
            float u, v;
            k.alone(i).apply(px, py, &u, &v);
            k.apply(px, py, &x, &y);
            CHECK(near(u, x, 0.05f) && near(v, y, 0.05f));
        }
        // a malha: cada bocado dentro da sua caixa, as caixas não se tocam, e cada triângulo mostra o que devia
        for (const float zoom : {0.5f, 1.f, 9.f}) {
            Xform view;
            view.scale = zoom; view.ox = zoom > 2.f ? -1700.f : 20.f; view.oy = zoom > 2.f ? -900.f : 10.f;
            const float box[4] = {80.f, 60.f, 360.f, 140.f};
            const std::vector<flex::Page> pages = flex::pages(k, view, box, 640, 360);
            CHECK(!pages.empty() && pages.size() <= 3);
            for (const flex::Page& g : pages) {
                CHECK(!g.tri.empty() && g.tri.size() % 24 == 0);
                for (size_t i = 0; i < g.looks.size(); ++i) {
                    const flex::Look& l = g.looks[i];
                    CHECK(l.x0 >= 0 && l.y0 >= 0 && l.x1 <= 640 && l.y1 <= 360 && l.x1 > l.x0 && l.y1 > l.y0);
                    for (size_t j = 0; j < i; ++j) CHECK(l.x0 >= g.looks[j].x1 || g.looks[j].x0 >= l.x1 || l.y0 >= g.looks[j].y1 || g.looks[j].y0 >= l.y1);
                }
                int lost = 0;
                for (size_t i = 0; i < g.tri.size(); i += 4) {
                    if (g.tri[i] < 0.f || g.tri[i + 1] < 0.f || g.tri[i] > 640.f || g.tri[i + 1] > 360.f) continue;
                    bool good = false;
                    for (const flex::Look& l : g.looks) {
                        if (g.tri[i + 2] < static_cast<float>(l.x0) - 0.6f || g.tri[i + 2] > static_cast<float>(l.x1) + 0.6f || g.tri[i + 3] < static_cast<float>(l.y0) - 0.6f || g.tri[i + 3] > static_cast<float>(l.y1) + 0.6f) continue;
                        float px, py, sx, sy;
                        l.view.invert(g.tri[i + 2], g.tri[i + 3], &px, &py);
                        k.apply(px, py, &sx, &sy);
                        view.apply(sx, sy, &sx, &sy);
                        good = good || (near(sx, g.tri[i], 0.2f) && near(sy, g.tri[i + 1], 0.2f));
                    }
                    lost += !good;
                }
                CHECK(lost == 0);
            }
        }
    }

    // apontar, alcançar (com o de trás), levar
    q.assign(3, {});
    aim(r, q, 0, 100.f, 500.f);
    CHECK(near(places(r, q)[0].y1, 200.f) && near(places(r, q)[2].y1, 340.f));
    q.assign(3, {});
    q[1].angle = 0.3f;
    for (const auto& to : {std::pair<float, float>{180.f, 190.f}, {60.f, 20.f}, {230.f, 60.f}}) {
        reach(r, q, 1, to.first, to.second);
        at = places(r, q);
        CHECK(near(at[1].x1, to.first, 0.1f) && near(at[1].y1, to.second, 0.1f) && near(at[0].x0, 100.f) && near(at[1].x0, at[0].x1, 0.1f));
    }
    reach(r, q, 1, 900.f, 100.f);  // longe de mais: estica-se todo para lá
    at = places(r, q);
    CHECK(near(at[1].x1, 300.f, 1.f) && near(at[1].y1, 100.f, 1.f));
    for (const size_t i : {size_t{0}, size_t{1}}) {
        q[0].angle = 0.7f; q[0].scale = 1.3f;
        carry(r, q, i, 333.f, 222.f);
        CHECK(near(places(r, q)[i].x0, 333.f, 0.1f) && near(places(r, q)[i].y0, 222.f, 0.1f));
    }

    // um osso novo não muda o que já estava marcado; tirar um entrega os filhos ao de trás
    const std::vector<Place> before = placesAt(r, 10.f);
    const int d = add(r, a, 150.f, 100.f, 150.f, 60.f);
    CHECK(d == 3 && r[3].move.keys.size() == 2 && near(placesAt(r, 10.f)[2].y1, before[2].y1));
    CHECK(remove(r, b) && !remove(r, b) && r.size() == 3 && r[1].id == c && r[1].parent == a);

    // no projeto: grava-se, lê-se e conta para a duração; sem ossos o registo é o de sempre
    pdoc::Layer l, n;
    l.id = 7; l.frames = {-1};
    const std::vector<uint8_t> plain = pdoc::encodeLayer(l);
    l.bones = r;
    CHECK(pdoc::encodeLayer(l).size() > plain.size() && pdoc::decodeLayer(pdoc::encodeLayer(l), &n) && n.bones == r);
    CHECK(pdoc::decodeLayer(plain, &n) && n.bones.empty());
    std::vector<uint8_t> cut = pdoc::encodeLayer(l);
    cut.resize(cut.size() - 5);
    CHECK(!pdoc::decodeLayer(cut, &n));
    pdoc::Doc doc;
    doc.layers.push_back(l);
    CHECK(doc.length() == 11);

    // estragado: em roda, repetido, com números que não o são, com keyframes desencontrados
    Rig bad(5);
    bad[0].id = 1; bad[0].parent = 2; bad[0].x1 = 50.f;
    bad[1].id = 2; bad[1].parent = 1; bad[1].x1 = 50.f;
    bad[2].id = 2;
    bad[3].id = 4; bad[3].x1 = NAN;
    bad[4].id = 5; bad[4].parent = 77; bad[4].x1 = 9.f;
    motion::put(bad[1].move, 4, {});
    motion::put(bad[4].move, 8, {});
    tidy(bad);
    CHECK(bad.size() == 3 && bad[0].parent == -1);
    for (size_t i = 0; i < bad.size(); ++i) CHECK(bad[i].move.keys.size() == 2 && (bad[i].parent < 0 || (find(bad, bad[i].parent) >= 0 && find(bad, bad[i].parent) < static_cast<int>(i))));
    if (!fails) std::printf("studio_bones_test OK\n");
    return fails ? 1 : 0;
}
