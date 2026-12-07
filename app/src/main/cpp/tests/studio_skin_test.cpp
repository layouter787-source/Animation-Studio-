#include <cassert>
#include <cmath>
#include <cstdio>
#include "studio_skin.hpp"
using namespace studio;

static const rig::World& findWorld(const std::vector<rig::World>& pose, int id) {
    for (const auto& w : pose) if (w.id == id) return w;
    assert(false && "bone not found in pose");
    return pose.front();
}

int main() {
    rig::LayerRig l;
    l.setFrameCount(10);
    const int a = l.addBoneWorld(-1, "a", "", 100, 100, 200, 100);
    assert(a > 0);
    // sem pose: malha igual ao repouso
    std::vector<mesh::P> rest{{100, 100}, {150, 100}, {200, 100}, {150, 110}}, out;
    assert(skin::pose(rest, l.pose(0, false), l.pose(0), out));
    for (size_t i = 0; i < rest.size(); ++i)
        assert(std::fabs(out[i].x - rest[i].x) < 1e-3f && std::fabs(out[i].y - rest[i].y) < 1e-3f);
    // rodar o osso 90 graus para baixo: a ponta da malha segue; a origem fica
    assert(l.poseDrag(a, 4, 100, 200));
    assert(skin::pose(rest, l.pose(4, false), l.pose(4), out));
    assert(std::fabs(out[0].x - 100) < 1e-2f && std::fabs(out[0].y - 100) < 1e-2f);
    assert(std::fabs(out[2].x - 100) < 1e-2f && std::fabs(out[2].y - 200) < 1e-2f);
    assert(std::fabs(out[1].x - 100) < 1e-2f && std::fabs(out[1].y - 150) < 1e-2f);

    // dois ossos: o ponto junto do filho segue sobretudo o filho
    rig::LayerRig l2;
    l2.setFrameCount(10);
    const int a2 = l2.addBoneWorld(-1, "a", "", 100, 100, 200, 100);
    const int c = l2.addBoneWorld(a2, "c", "", 0, 0, 200, 0);
    assert(c > 0);
    std::vector<mesh::P> rest2{{100, 100}, {200, 100}, {200, 60}};
    assert(l2.poseDrag(c, 6, 300, 100));
    assert(skin::pose(rest2, l2.pose(6, false), l2.pose(6), out));
    assert(out[2].x > 220.f);
    assert(std::fabs(out[0].x - 100) < 15.f);

    // Continuidade da deformação numa vizinhança da articulação pai/filho.
    {
        const auto rp = l2.pose(0, false);
        const auto cp = l2.pose(6);
        const auto& joint = findWorld(rp, c);
        std::vector<mesh::P> seam;
        for (int step = -12; step <= 12; ++step)
            seam.push_back({joint.x0 + static_cast<float>(step) * 2.f, joint.y0 + 4.f});
        assert(skin::pose(seam, rp, cp, l2.bones(), l2.weightStamps(), out));
        for (size_t i = 1; i < out.size(); ++i) {
            assert(std::isfinite(out[i].x) && std::isfinite(out[i].y));
            const float distance = std::hypot(out[i].x - out[i - 1].x, out[i].y - out[i - 1].y);
            assert(distance < 8.f);
        }
    }

    // B-Bone: cada ponto da linha central deve mapear para o mesmo ponto da curva em pose.
    // As subdivisões servem para correspondência, não são influências independentes.
    {
        rig::LayerRig bent;
        bent.setFrameCount(4);
        const int spine = bent.addBoneWorld(-1, "espinha", "", 0, 0, 100, 0);
        const int neck = bent.addBoneWorld(spine, "pescoço", "", 0, 0, 100, 70);
        assert(spine > 0 && neck > 0 && bent.setBendy(spine, true, 8));
        const auto rp = bent.pose(0, false);
        const auto restPath = rig::curvePointsForBone(bent.bones()[0], rp, bent.bones());
        assert(restPath.size() == 9 && std::fabs(restPath[4].second) > 1.f);
        assert(bent.poseDrag(neck, 2, 200, 0));
        const auto cp = bent.pose(2);
        // Isola a correspondência do B-Bone: a articulação pai/filho é testada acima.
        assert(bent.setInfluenceRadius(neck, 1.f));
        const auto currentPath = rig::curvePointsForBone(bent.bones()[0], cp, bent.bones());
        assert(currentPath.size() == restPath.size());
        std::vector<mesh::P> centerline;
        for (const auto& point : restPath) centerline.push_back({point.first, point.second});
        assert(skin::pose(centerline, rp, cp, bent.bones(), bent.weightStamps(), out));
        for (size_t i = 0; i < out.size(); ++i) {
            assert(std::isfinite(out[i].x) && std::isfinite(out[i].y));
            assert(std::hypot(out[i].x - currentPath[i].first, out[i].y - currentPath[i].second) < 0.15f);
        }
        rig::LayerRig loaded;
        assert(loaded.fromText(bent.toText()) && loaded.isBendy(spine));
    }

    // A influência automática deforma perto do osso e preserva pontos afastados.
    {
        rig::LayerRig local;
        local.setFrameCount(6);
        const int bone = local.addBoneWorld(-1, "braço", "", 0, 0, 100, 0);
        assert(bone > 0 && local.poseDrag(bone, 2, 0, 100));
        std::vector<mesh::P> sample{{50, 0}, {50, 40}, {50, 220}};
        assert(skin::pose(sample, local.pose(2, false), local.pose(2), local.bones(), local.weightStamps(), out));
        assert(std::hypot(out[0].x, out[0].y - 50.f) < 0.1f);
        const float partialMove = std::hypot(out[1].x - sample[1].x, out[1].y - sample[1].y);
        assert(partialMove > 1.f && partialMove < 90.f);
        assert(std::hypot(out[2].x - sample[2].x, out[2].y - sample[2].y) < 1e-3f);
        assert(local.setInfluenceRadius(bone, 30.f));
        assert(skin::pose(sample, local.pose(2, false), local.pose(2), local.bones(), local.weightStamps(), out));
        assert(std::hypot(out[1].x - sample[1].x, out[1].y - sample[1].y) < 1e-3f);
    }

    // sem ossos: recusa
    rig::LayerRig empty;
    assert(!skin::pose(rest, empty.pose(0, false), empty.pose(0), out));

    // Weight painting mantém influência positiva e negativa.
    {
        rig::LayerRig weighted;
        weighted.setFrameCount(8);
        const int base = weighted.addBoneWorld(-1, "base", "", 100, 100, 180, 100);
        const int fore = weighted.addBoneWorld(base, "fore", "", 0, 0, 240, 100);
        assert(base > 0 && fore > 0);
        assert(weighted.setInfluenceRadius(fore, 90.f));
        assert(std::fabs(weighted.influenceRadius(fore) - 90.f) < 1e-4f);
        assert(std::fabs(weighted.influenceRadius(base)) < 1e-4f);
        weighted.clearWeights(fore);
        assert(weighted.setInfluenceRadius(fore, 20.f));
        assert(weighted.poseDrag(fore, 5, 205, 180));
        assert(weighted.paintWeight(fore, 205, 135, 60, 0.5f));
        std::vector<mesh::P> paintedAway{{205, 135}};
        assert(skin::pose(paintedAway, weighted.pose(5, false), weighted.pose(5), weighted.bones(), weighted.weightStamps(), out));
        assert(std::hypot(out[0].x - paintedAway[0].x, out[0].y - paintedAway[0].y) > 1.f);
        assert(weighted.paintWeight(fore, 205, 100, 65, 1.f));
        assert(weighted.poseDrag(fore, 5, 205, 180));
        std::vector<mesh::P> sample{{205, 100}};
        assert(skin::pose(sample, weighted.pose(5, false), weighted.pose(5), weighted.bones(), weighted.weightStamps(), out));
        assert(out.size() == 1 && std::isfinite(out[0].x) && std::isfinite(out[0].y));
        assert(std::hypot(out[0].x - 205, out[0].y - 100) > 2.f);
        const mesh::P positive = out[0];
        weighted.clearWeights(fore);
        assert(weighted.paintWeight(fore, 205, 100, 65, -1.f));
        assert(skin::pose(sample, weighted.pose(5, false), weighted.pose(5), weighted.bones(), weighted.weightStamps(), out));
        assert(out.size() == 1 && std::isfinite(out[0].x) && std::isfinite(out[0].y));
        assert(std::hypot(out[0].x - positive.x, out[0].y - positive.y) > 1.f);
    }
    std::puts("skin ok");
}
