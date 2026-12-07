#include <chrono>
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
    // Weight painting: a zona pintada aumenta a influência do osso escolhido e persiste no modelo.
    {
        rig::LayerRig weighted; weighted.setFrameCount(8);
        const int base=weighted.addBoneWorld(-1,"base","",100,100,180,100);
        const int fore=weighted.addBoneWorld(base,"fore","",0,0,240,100);
        assert(base>0 && fore>0);
        assert(weighted.setInfluenceRadius(fore,90.f));
        assert(weighted.paintWeight(fore,205,100,65,1.f));
        assert(weighted.poseDrag(fore,5,205,180));
        std::vector<mesh::P> sample{{205,100}};
        assert(skin::pose(sample,weighted.pose(5,false),weighted.pose(5),weighted.bones(),weighted.weightStamps(),out));
        assert(out.size()==1 && std::isfinite(out[0].x) && std::isfinite(out[0].y));
        assert(std::hypot(out[0].x-205,out[0].y-100)>2.f);
        const mesh::P positive=out[0];
        // Negative paint must reduce this bone's contribution instead of being ignored.
        weighted.clearWeights(fore);
        assert(weighted.paintWeight(fore,205,100,65,-1.f));
        assert(skin::pose(sample,weighted.pose(5,false),weighted.pose(5),weighted.bones(),weighted.weightStamps(),out));
        assert(out.size()==1 && std::isfinite(out[0].x) && std::isfinite(out[0].y));
        assert(std::hypot(out[0].x-positive.x,out[0].y-positive.y)>1.f);
    }
    {
        // desempenho e propriedades da grelha de deformação usada pelo render (80x80 vértices, 8 ossos, 2000 marcas de peso)
        rig::LayerRig l; l.setFrameCount(10);
        int prev = -1;
        for (int i = 0; i < 8; ++i) prev = prev < 0 ? l.addBoneWorld(-1, "b", "", 400, 300, 450, 300) : l.addBoneWorld(prev, "b", "", 0, 0, 450.f + 50.f * i, 300);
        for (int i = 0; i < 2000; ++i) l.paintWeight(prev, 400.f + (i % 40) * 10.f, 250.f + (i / 40) * 2.f, 20.f, 0.5f);
        std::vector<mesh::P> grid;
        for (int j = 0; j <= 80; ++j) for (int i = 0; i <= 80; ++i) grid.push_back({i * 24.f, j * 14.f});
        std::vector<mesh::P> out;
        // sem pose: a grelha não se mexe
        assert(skin::pose(grid, l.pose(3, false), l.pose(3), l.bones(), l.weightStamps(), out));
        for (size_t i = 0; i < grid.size(); ++i) assert(std::fabs(out[i].x - grid[i].x) < 1e-3f && std::fabs(out[i].y - grid[i].y) < 1e-3f);
        // translação da raiz: todos os pontos andam o mesmo
        assert(l.poseShift(l.bones()[0].id, 3, 25.f, -10.f));
        const auto t0 = std::chrono::steady_clock::now();
        assert(skin::pose(grid, l.pose(3, false), l.pose(3), l.bones(), l.weightStamps(), out));
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        std::printf("skin 6561 vértices, 8 ossos, 2000 marcas: %.1f ms\n", ms);
        for (size_t i = 0; i < grid.size(); i += 97) assert(std::fabs(out[i].x - grid[i].x - 25.f) < 1e-2f && std::fabs(out[i].y - grid[i].y + 10.f) < 1e-2f);
        assert(ms < 400.0);
    }
    std::puts("skin ok");
}
