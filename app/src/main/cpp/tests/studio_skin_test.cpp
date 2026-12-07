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
    // B-Bone: a malha segue a curva subdividida em vez da corda reta do osso.
    {
        rig::LayerRig l;l.setFrameCount(4);
        const int spine=l.addBoneWorld(-1,"espinha","",0,0,100,0);
        const int neck=l.addBoneWorld(spine,"pescoço","",0,0,100,70);
        assert(spine>0&&neck>0&&l.setBendy(spine,true,8));
        const auto rp=l.pose(0,false);
        const auto path=rig::curvePointsForBone(l.bones()[0],rp,l.bones());
        assert(path.size()==9&&std::fabs(path[4].second)>1.f);
        assert(l.poseDrag(neck,2,200,0));
        const auto cp=l.pose(2);
        const auto moved=rig::curvePointsForBone(l.bones()[0],cp,l.bones());
        assert(std::fabs(moved[4].second-path[4].second)>1.f);
        std::vector<mesh::P> point{{path[4].first,path[4].second}};
        assert(skin::pose(point,rp,cp,l.bones(),l.weightStamps(),out));
        assert(out.size()==1&&std::isfinite(out[0].x)&&std::isfinite(out[0].y));
        assert(std::hypot(out[0].x-point[0].x,out[0].y-point[0].y)>1.f);
        rig::LayerRig loaded;assert(loaded.fromText(l.toText())&&loaded.isBendy(spine));
    }
    // A influência automática deve deformar o que está perto do osso e preservar
    // completamente os pontos afastados, sem os forçar a seguir o único osso disponível.
    {
        rig::LayerRig local; local.setFrameCount(6);
        const int bone=local.addBoneWorld(-1,"braço","",0,0,100,0);
        assert(bone>0 && local.poseDrag(bone,2,0,100));
        std::vector<mesh::P> sample{{50,0},{50,40},{50,220}};
        assert(skin::pose(sample,local.pose(2,false),local.pose(2),local.bones(),local.weightStamps(),out));
        assert(std::hypot(out[0].x, out[0].y-50.f)<0.1f); // ponto no osso acompanha a rotação
        const float partialMove=std::hypot(out[1].x-sample[1].x,out[1].y-sample[1].y);
        assert(partialMove>1.f && partialMove<90.f);     // queda suave, sem corte brusco
        assert(std::hypot(out[2].x-sample[2].x,out[2].y-sample[2].y)<1e-3f); // longe = imóvel
        assert(local.setInfluenceRadius(bone,30.f));
        assert(skin::pose(sample,local.pose(2,false),local.pose(2),local.bones(),local.weightStamps(),out));
        assert(std::hypot(out[1].x-sample[1].x,out[1].y-sample[1].y)<1e-3f); // raio manual respeitado
    }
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
        assert(std::fabs(weighted.influenceRadius(fore)-90.f)<1e-4f);
        assert(std::fabs(weighted.influenceRadius(base))<1e-4f);
        // A positive painted weight can extend beyond the automatic radius and remains a partial blend.
        weighted.clearWeights(fore);
        assert(weighted.setInfluenceRadius(fore,20.f));
        assert(weighted.poseDrag(fore,5,205,180));
        assert(weighted.paintWeight(fore,205,135,60,0.5f));
        std::vector<mesh::P> paintedAway{{205,135}};
        assert(skin::pose(paintedAway,weighted.pose(5,false),weighted.pose(5),weighted.bones(),weighted.weightStamps(),out));
        assert(std::hypot(out[0].x-paintedAway[0].x,out[0].y-paintedAway[0].y)>1.f);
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
    std::puts("skin ok");
}
