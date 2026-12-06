#include <cassert>
#include <cmath>
#include <cstdio>
#include "../studio_skin.hpp"
using namespace studio;

int main() {
    rig::LayerRig l;
    l.setFrameCount(10);
    const int a = l.addBoneWorld(-1, "a", "", 100, 100, 200, 100);
    assert(a > 0);
    // sem pose: malha igual ao repouso
    std::vector<mesh::P> rest{{100, 100}, {150, 100}, {200, 100}, {150, 110}}, out;
    assert(skin::pose(rest, l.pose(0, false), l.pose(0), out));
    for (size_t i = 0; i < rest.size(); ++i) assert(std::fabs(out[i].x - rest[i].x) < 1e-3f && std::fabs(out[i].y - rest[i].y) < 1e-3f);
    // rodar o osso 90 graus para baixo (ponta em (100,200)): a ponta da malha segue; a origem fica
    assert(l.poseDrag(a, 4, 100, 200));
    assert(skin::pose(rest, l.pose(4, false), l.pose(4), out));
    assert(std::fabs(out[0].x - 100) < 1e-2f && std::fabs(out[0].y - 100) < 1e-2f);
    assert(std::fabs(out[2].x - 100) < 1e-2f && std::fabs(out[2].y - 200) < 1e-2f);
    assert(std::fabs(out[1].x - 100) < 1e-2f && std::fabs(out[1].y - 150) < 1e-2f);
    // dois ossos: o ponto junto do filho segue sobretudo o filho (pesos suaves, sem saltos)
    rig::LayerRig l2;
    l2.setFrameCount(10);
    const int a2 = l2.addBoneWorld(-1, "a", "", 100, 100, 200, 100);
    const int c = l2.addBoneWorld(a2, "c", "", 0, 0, 200, 0);  // nasce em (200,100), vai para cima
    assert(c > 0);
    std::vector<mesh::P> rest2{{100, 100}, {200, 100}, {200, 60}};
    assert(l2.poseDrag(c, 6, 300, 100));                       // roda o filho para a direita
    assert(skin::pose(rest2, l2.pose(6, false), l2.pose(6), out));
    assert(out[2].x > 220.f);                                  // o ponto do filho foi para a direita
    assert(std::fabs(out[0].x - 100) < 15.f);                  // o ponto da raiz quase não se mexe
    // sem ossos: recusa
    rig::LayerRig e;
    assert(!skin::pose(rest, e.pose(0, false), e.pose(0), out));
    std::puts("skin ok");
}
