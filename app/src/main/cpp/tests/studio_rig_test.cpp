#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdio>
#include "../studio_rig.hpp"
using namespace studio::rig;

static int bone(LayerRig& l, const char* name = "b", const char* region = "") { return l.addBone(-1, name, region, 0, 0, 0, 10); }

int main() {
    // 3.3 / 3.4: sem bones = Traditional
    {
        LayerRig l; l.setFrameCount(24);
        assert(l.detect().mode == Mode::Traditional && !l.detect().hasBones);
    }
    // bones sem nenhum keyframe = Traditional (3.4)
    {
        LayerRig l; l.setFrameCount(24); bone(l);
        const auto& d = l.detect();
        assert(d.hasBones && d.mode == Mode::Traditional && d.usageRatio == 0.f);
    }
    // uso >= 85% = Rigged; keyframes só nas pontas valem pelo intervalo interpolado
    {
        LayerRig l; l.setFrameCount(20);
        int b = bone(l);
        l.setKey(b, 0, {}); l.setKey(b, 17, {});  // 18/20 = 0.90
        const auto& d = l.detect();
        assert(d.mode == Mode::Rigged && d.framesWithBones == 18 && d.usageRatio > 0.89f);
    }
    // limite exato 0.85 (17 de 20) = Rigged; 16 de 20 (0.80) = Hybrid
    {
        LayerRig l; l.setFrameCount(20);
        int b = bone(l);
        l.setKey(b, 0, {}); l.setKey(b, 16, {});
        assert(l.detect().mode == Mode::Rigged);
        l.removeKey(b, 16); l.setKey(b, 15, {});
        assert(l.detect().mode == Mode::Hybrid);
    }
    // 0.01..0.84 = Hybrid (também um só keyframe num layer longo)
    {
        LayerRig l; l.setFrameCount(200);
        int b = bone(l); l.setKey(b, 5, {});
        const auto& d = l.detect();
        assert(d.mode == Mode::Hybrid && d.framesWithBones == 1);
    }
    // bones só numa região (cobertura baixa) = Hybrid, mesmo com uso total
    {
        LayerRig l; l.setFrameCount(10);
        int b = bone(l, "arm", "arm_l");
        l.setKey(b, 0, {}); l.setKey(b, 9, {});
        const auto& d = l.detect();
        assert(d.partial && d.mode == Mode::Hybrid);
        assert(d.regions.size() == 1 && d.regions[0] == "arm_l");
        l.setCoverage(1.f);                       // o chamador diz que cobre o desenho todo
        assert(l.detect().mode == Mode::Rigged);
        l.setCoverage(0.3f);
        assert(l.detect().mode == Mode::Hybrid);
    }
    // frame desenhado à mão depois dos bones = Hybrid (forçado)
    {
        LayerRig l; l.setFrameCount(10);
        int b = bone(l);
        l.setKey(b, 0, {}); l.setKey(b, 8, {});   // frames 0..8 com pose, 9 sem
        assert(l.detect().mode == Mode::Rigged);
        l.markDrawn(9, true);
        const auto& d = l.detect();
        assert(d.drawnAfterBones && d.mode == Mode::Hybrid);
    }
    // marcar desenho sem bones não conta
    {
        LayerRig l; l.setFrameCount(5);
        assert(l.markDrawn(2, true));
        int b = bone(l); l.setKey(b, 0, {}); l.setKey(b, 4, {});
        assert(!l.detect().drawnAfterBones && l.detect().mode == Mode::Rigged);
    }
    // apagar todos os bones = Traditional; e as marcas de desenho saem
    {
        LayerRig l; l.setFrameCount(10);
        int a = bone(l), c = l.addBone(a, "child", "", 0, 0, 0, 5);
        assert(c > 0);
        l.setKey(c, 0, {}); l.setKey(c, 9, {});
        assert(l.detect().mode == Mode::Rigged);
        l.removeBone(a);                          // apaga o filho também
        const auto& d = l.detect();
        assert(!d.hasBones && d.mode == Mode::Traditional && l.keyCount() == 0);
        assert(d.changed && d.previous == Mode::Rigged);
    }
    // malha conta como pose
    {
        LayerRig l; l.setFrameCount(4);
        bone(l);
        for (int f = 0; f < 4; ++f) l.setMesh(f, true);
        assert(l.detect().mode == Mode::Rigged);
    }
    // override manual (3.8) e volta ao automático
    {
        LayerRig l; l.setFrameCount(10);
        int b = bone(l); l.setKey(b, 0, {}); l.setKey(b, 9, {});
        l.setOverride(0);
        auto d = l.detect();
        assert(d.manual && d.mode == Mode::Traditional && d.autoMode == Mode::Rigged);
        l.setOverride(2);
        assert(l.detect().mode == Mode::Hybrid);
        l.setOverride(-1);
        d = l.detect();
        assert(!d.manual && d.mode == Mode::Rigged);
    }
    // transições e feedback (3.7)
    {
        LayerRig l; l.setFrameCount(100);
        int b = bone(l);
        l.detect();
        l.setKey(b, 0, {}); l.setKey(b, 10, {});
        const auto d = l.detect();
        assert(d.changed && d.previous == Mode::Traditional && d.mode == Mode::Hybrid);
        assert(wantsMicroAnimation(d.previous, d.mode) && !wantsMicroAnimation(Mode::Hybrid, Mode::Rigged));
        assert(badgeColor(Mode::Traditional) == 0xFF4CAF50u && badgeColor(Mode::Hybrid) == 0xFF2196F3u && badgeColor(Mode::Rigged) == 0xFF9C27B0u);
        assert(!l.detect().changed);              // sem alterações: cache, sem "mudança"
    }
    // cache: sem alterações não recalcula (o tempo de cálculo fica igual)
    {
        LayerRig l; l.setFrameCount(50);
        int b = bone(l); l.setKey(b, 0, {}); l.setKey(b, 10, {});
        const int64_t t = l.detect(1000).calculatedAtMs;
        assert(t == 1000 && l.detect(2000).calculatedAtMs == 1000);
        l.onEvent(Event::FrameChanged);           // só se for preciso: já está calculado
        assert(l.detect(3000).calculatedAtMs == 1000);
        l.onEvent(Event::Paste);
        assert(l.detect(4000).calculatedAtMs == 4000);
    }
    // reduzir frames apaga keyframes que saem
    {
        LayerRig l; l.setFrameCount(10);
        int b = bone(l); l.setKey(b, 2, {}); l.setKey(b, 8, {});
        l.setFrameCount(5);
        assert(l.keyCount() == 1 && l.detect().totalFrames == 5);
    }
    // limites e validações
    {
        LayerRig l; l.setFrameCount(3);
        assert(l.addBone(99, "x", "", 0, 0, 0, 1) == -1);
        int b = bone(l);
        assert(!l.setKey(b, 3, {}) && !l.setKey(77, 0, {}) && !l.setMesh(-1, true) && !l.removeBone(123));
        LayerRig z; assert(z.detect().usageRatio == 0.f && z.detect().mode == Mode::Traditional);  // 0 frames
    }
    // persistência: ida e volta, com nomes difíceis; texto inválido é recusado
    {
        LayerRig l; l.setFrameCount(30);
        int a = l.addBone(-1, "braço esquerdo|1", "arm_l", 1.5f, 2.5f, 0.25f, 12);
        int c = l.addBone(a, "mão", "", 0, 0, 0, 3);
        l.setKey(a, 0, {0.5f, 1, 2}); l.setKey(a, 20, {1.5f, 3, 4}); l.setKey(c, 5, {});
        l.setMesh(7, true); l.markDrawn(25, true); l.setOverride(2); l.setCoverage(0.5f);
        assert(l.setTargetStrokeIds({9002, 9001}));
        const std::string t = l.toText();
        LayerRig r;
        assert(r.fromText(t));
        assert(r.toText() == t);
        assert(r.bones().size() == 2 && r.bones()[0].name == "braço esquerdo|1" && r.bones()[0].region == "arm_l");
        assert((r.targetStrokeIds() == std::vector<int64_t>{9001, 9002}));
        assert(r.detect().mode == l.detect().mode && r.detect().framesWithBones == l.detect().framesWithBones);
        LayerRig bad;
        assert(!bad.fromText("lixo") && !bad.fromText("RIG1\nF 5\nK 9 0 0 0 0\n") && !bad.hasBones());
    }
    // vários layers: só o ativo e os visíveis (3.6)
    {
        Rig rig;
        for (int64_t id = 1; id <= 5; ++id) { auto* l = rig.layer(id); l->setFrameCount(10); }
        auto r = rig.detectVisible(2, {1, 3});
        assert(r.size() == 3);
        auto none = rig.detectVisible(99, {});
        assert(none.empty());
    }
    // pose no ecrã: bone raiz horizontal, filho na ponta; rodar a raiz leva o filho atrás
    {
        LayerRig l; l.setFrameCount(10);
        const int a = l.addBoneWorld(-1, "a", "", 100, 100, 200, 100);       // comprimento 100, ângulo 0
        assert(a > 0);
        const int c = l.addBoneWorld(a, "c", "", 0, 0, 200, 150);            // nasce em (200,100), vai até (200,150): 50 para baixo
        assert(c > 0 && l.addBoneWorld(a, "x", "", 0, 0, 200, 100) == -1 && l.addBoneWorld(99, "y", "", 0, 0, 5, 5) == -1);
        auto w = l.pose(0, false);
        assert(w.size() == 2 && std::fabs(w[1].x0 - 200) < 1e-3f && std::fabs(w[1].y0 - 100) < 1e-3f && std::fabs(w[1].y1 - 150) < 1e-3f);
        // arrastar a ponta da raiz para cima (100,0) no frame 3: rotação de -90 graus; o filho segue
        assert(l.poseDrag(a, 3, 100, 0) && l.hasKey(a, 3) && !l.hasKey(a, 4));
        w = l.pose(3);
        assert(std::fabs(w[0].x1 - 100) < 1e-2f && std::fabs(w[0].y1 - 0) < 1e-2f);
        assert(std::fabs(w[1].x0 - 100) < 1e-2f && std::fabs(w[1].y0 - 0) < 1e-2f);
        // o frame 0 não tem keyframe antes do 3, mas mantém a pose do primeiro (antes do primeiro = o mais próximo)
        assert(std::fabs(l.pose(0)[0].y1 - 0) < 1e-2f);
        // com dois keyframes interpola
        l.poseDrag(a, 7, 200, 100);
        const auto mid = l.pose(5)[0];
        assert(mid.y1 < 100.f - 1.f && mid.y1 > 0.f + 1.f);
        // seleção: ponta tem prioridade; corpo; longe = nada
        auto h = l.hit(7, 200, 100, 8);   assert(h.first == a && h.second == 1);  // ponta do pai controla a articulação partilhada
        // Ossos retos têm apenas dois pontos na geometria; testa o corpo no
        // ponto médio geométrico, sem assumir uma subdivisão própria de B-Bone.
        const auto rootPose = l.pose(7);
        const World& rootWorld = rootPose[0];
        const float bodyX = (rootWorld.x0 + rootWorld.x1) * 0.5f;
        const float bodyY = (rootWorld.y0 + rootWorld.y1) * 0.5f;
        h = l.hit(7, bodyX, bodyY, 8);
        assert(h.first == a && h.second == 0);
        h = l.hit(7, 500, 500, 8);        assert(h.first == -1);
        assert(!l.poseDrag(99, 0, 0, 0) && !l.poseDrag(a, 99, 0, 0));
        // base do osso raiz: parte 2; mover a base desloca o osso e o filho vai atrás
        h = l.hit(7, 100, 100, 8);        assert(h.first == a && h.second == 2);
        const auto before = l.pose(7);
        assert(l.poseShift(a, 7, 30, -10));
        const auto after = l.pose(7);
        assert(std::fabs(after[0].x0 - before[0].x0 - 30) < 1e-2f && std::fabs(after[1].x0 - before[1].x0 - 30) < 1e-2f);
        assert(!l.poseShift(99, 0, 1, 1) && !l.poseShift(a, 99, 1, 1));
    }
    // Interpolação angular: +179° -> -179° deve atravessar 180° pelo caminho curto.
    {
        LayerRig l; l.setFrameCount(11);
        const int b = l.addBoneWorld(-1, "rotor", "", 0, 0, 20, 0);
        constexpr float pi = 3.14159265358979323846f;
        assert(b > 0);
        assert(l.setKey(b, 0, {179.f*pi/180.f, 0, 0}));
        assert(l.setKey(b, 10, {-179.f*pi/180.f, 0, 0}));
        const auto w = l.pose(5);
        const float angle = std::atan2(w[0].y1-w[0].y0, w[0].x1-w[0].x0);
        assert(std::fabs(std::fabs(angle)-pi) < 0.02f);
    }
    // IK: o osso terminal usa o suplemento do ângulo interno do cotovelo.
    // Os dois sinais alcançam o mesmo alvo e dobram em lados opostos.
    {
        LayerRig l; l.setFrameCount(8);
        const int upper = l.addBoneWorld(-1, "upper", "", 0, 0, 60, 0);
        const int lower = l.addBoneWorld(upper, "lower", "", 60, 0, 60, 45);
        assert(upper > 0 && lower > 0);
        assert(l.solveTwoBoneIK(lower, 2, 80, 30, 1));
        auto p = l.pose(2);
        const World* u = nullptr; const World* e = nullptr;
        for (const auto& w : p) { if (w.id == upper) u=&w; if (w.id == lower) e=&w; }
        assert(u && e);
        assert(std::hypot(e->x1-80.f,e->y1-30.f) < 0.05f);
        const float crossA=(80.f-u->x0)*(u->y1-u->y0)-(30.f-u->y0)*(u->x1-u->x0);
        assert(crossA < 0.f);

        assert(l.solveTwoBoneIK(lower, 3, 80, 30, -1));
        p = l.pose(3); u = nullptr; e = nullptr;
        for (const auto& w : p) { if (w.id == upper) u=&w; if (w.id == lower) e=&w; }
        assert(u && e);
        assert(std::hypot(e->x1-80.f,e->y1-30.f) < 0.05f);
        const float crossB=(80.f-u->x0)*(u->y1-u->y0)-(30.f-u->y0)*(u->x1-u->x0);
        assert(crossB > 0.f);
    }
    // Pole Target controla o lado da dobra independentemente do bendSign.
    {
        LayerRig l;l.setFrameCount(5);
        const int upper=l.addBoneWorld(-1,"superior","",0,0,60,0);
        const int lower=l.addBoneWorld(upper,"inferior","",60,0,60,45);
        assert(upper>0&&lower>0&&l.setPoleTarget(lower,40.f,100.f));
        assert(l.solveTwoBoneIK(lower,2,80.f,30.f,1));
        const auto p=l.pose(2);const World *root=nullptr,*end=nullptr;
        for(const auto& w:p){if(w.id==upper)root=&w;if(w.id==lower)end=&w;}
        assert(root&&end&&std::hypot(end->x1-80.f,end->y1-30.f)<0.05f);
        const float cross=(80.f-root->x0)*(root->y1-root->y0)-(30.f-root->y0)*(root->x1-root->x0);
        assert(cross>0.f);
        LayerRig restored;assert(restored.fromText(l.toText())&&restored.hasPoleTarget(lower));
        float x=0.f,y=0.f;assert(restored.poleTarget(lower,x,y));
        assert(std::fabs(x-40.f)<1e-4f&&std::fabs(y-100.f)<1e-4f);
    }
    // IK multi-segmento: toda a cadeia ligada participa e mantém os comprimentos.
    {
        LayerRig l; l.setFrameCount(8);
        const int upper=l.addBoneWorld(-1,"superior","",0,0,50,0);
        const int middle=l.addBoneWorld(upper,"medio","",50,0,100,0);
        const int lower=l.addBoneWorld(middle,"inferior","",100,0,150,0);
        assert(upper>0 && middle>0 && lower>0);
        assert(l.solveTwoBoneIK(lower,2,110,35,1));
        const auto p=l.pose(2);
        const World *a=nullptr,*b=nullptr,*c=nullptr;
        for(const auto& w:p){if(w.id==upper)a=&w;if(w.id==middle)b=&w;if(w.id==lower)c=&w;}
        assert(a&&b&&c);
        assert(std::hypot(c->x1-110.f,c->y1-35.f)<0.15f);
        assert(std::hypot(a->x1-b->x0,a->y1-b->y0)<1e-3f);
        assert(std::hypot(b->x1-c->x0,b->y1-c->y0)<1e-3f);
        assert(std::fabs(std::hypot(a->x1-a->x0,a->y1-a->y0)-50.f)<1e-3f);
        assert(std::fabs(std::hypot(b->x1-b->x0,b->y1-b->y0)-50.f)<1e-3f);
        assert(std::fabs(std::hypot(c->x1-c->x0,c->y1-c->y0)-50.f)<1e-3f);
    }
    // Cadeias longas: oito segmentos mantêm comprimentos, ligações e alcançam o alvo.
    {
        LayerRig l; l.setFrameCount(8);
        int parent=-1;
        std::vector<int> ids;
        for(int i=0;i<8;++i){
            const float endX=40.f+30.f*static_cast<float>(i);
            const int id=i==0
                ? l.addBoneWorld(-1,"segmento_0","",10.f,30.f,40.f,30.f)
                : l.addBoneWorld(parent,"segmento_"+std::to_string(i),"",0.f,0.f,endX,30.f);
            assert(id>0);
            ids.push_back(id); parent=id;
        }
        assert(l.setPoleTarget(ids.back(),65.f,125.f));
        assert(l.solveIK(ids.back(),4,160.f,90.f,1,0,192,1.f));
        const auto posed=l.pose(4);
        const World *first=nullptr,*last=nullptr;
        for(const auto& w:posed){if(w.id==ids.front())first=&w;if(w.id==ids.back())last=&w;}
        assert(first&&last);
        assert(std::hypot(last->x1-160.f,last->y1-90.f)<0.5f);
        for(size_t i=0;i<ids.size();++i){
            const World* current=nullptr;
            for(const auto& w:posed)if(w.id==ids[i])current=&w;
            assert(current);
            assert(std::fabs(std::hypot(current->x1-current->x0,current->y1-current->y0)-30.f)<1e-3f);
            if(i>0){
                const World* previous=nullptr;
                for(const auto& w:posed)if(w.id==ids[i-1])previous=&w;
                assert(previous);
                assert(std::hypot(previous->x1-current->x0,previous->y1-current->y0)<1e-3f);
            }
        }
    }
    // Comprimento configurável: apenas os últimos três ossos participam; os pais ficam em FK.
    {
        LayerRig l; l.setFrameCount(6);
        const int root=l.addBoneWorld(-1,"root","",0.f,0.f,30.f,0.f);
        const int a=l.addBoneWorld(root,"a","",0.f,0.f,60.f,0.f);
        const int b=l.addBoneWorld(a,"b","",0.f,0.f,90.f,0.f);
        const int c=l.addBoneWorld(b,"c","",0.f,0.f,120.f,0.f);
        const int end=l.addBoneWorld(c,"end","",0.f,0.f,150.f,0.f);
        assert(root>0&&a>0&&b>0&&c>0&&end>0);
        const auto before=l.pose(3);
        assert(l.solveIK(end,3,120.f,45.f,1,3,160,1.f));
        const auto after=l.pose(3);
        const World *beforeA=nullptr,*afterA=nullptr,*afterEnd=nullptr;
        for(const auto& w:before)if(w.id==a)beforeA=&w;
        for(const auto& w:after){if(w.id==a)afterA=&w;if(w.id==end)afterEnd=&w;}
        assert(beforeA&&afterA&&afterEnd);
        assert(std::fabs(beforeA->rot-afterA->rot)<1e-5f);
        assert(!l.hasKey(root,3)&&!l.hasKey(a,3));
        assert(l.hasKey(b,3)&&l.hasKey(c,3)&&l.hasKey(end,3));
        assert(std::hypot(afterEnd->x1-120.f,afterEnd->y1-45.f)<0.5f);
    }
    // Influência zero preserva FK; influência parcial mistura a pose sem saltos.
    {
        LayerRig l; l.setFrameCount(6);
        const int a=l.addBoneWorld(-1,"a","",0.f,0.f,50.f,0.f);
        const int b=l.addBoneWorld(a,"b","",0.f,0.f,100.f,0.f);
        const int c=l.addBoneWorld(b,"c","",0.f,0.f,150.f,0.f);
        assert(a>0&&b>0&&c>0);
        const auto before=l.pose(2);
        assert(!l.solveIK(c,2,90.f,80.f,1,0,96,0.f));
        const auto unchanged=l.pose(2);
        for(size_t i=0;i<before.size();++i)assert(std::fabs(before[i].rot-unchanged[i].rot)<1e-6f);
        assert(l.solveIK(c,2,90.f,80.f,1,0,160,0.5f));
        const auto blended=l.pose(2);
        bool moved=false;
        for(size_t i=0;i<before.size();++i)if(std::fabs(blended[i].rot-before[i].rot)>1e-4f)moved=true;
        assert(moved);
        for(const auto& w:blended)assert(std::isfinite(w.x0)&&std::isfinite(w.y0)&&std::isfinite(w.x1)&&std::isfinite(w.y1));
    }
    // Cadeia inicialmente reta: o IK deve sair da singularidade para ambos os lados.
    {
        auto solveSide=[](int sign) {
            LayerRig l; l.setFrameCount(4);
            const int upper=l.addBoneWorld(-1,"upper","",0,0,60,0);
            const int lower=l.addBoneWorld(upper,"lower","",60,0,120,0);
            assert(upper>0 && lower>0);
            assert(l.solveTwoBoneIK(lower,1,80,0,sign));
            const auto p=l.pose(1);
            const World* u=nullptr;
            for(const auto& w:p) if(w.id==upper) u=&w;
            assert(u);
            return 80.f*u->y1;
        };
        const float positiveSide=solveSide(1);
        const float negativeSide=solveSide(-1);
        assert(positiveSide < -1.f);
        assert(negativeSide > 1.f);
    }
    // IK de um só osso e alvo inalcançável: não gera NaN nem altera o comprimento.
    {
        LayerRig l; l.setFrameCount(4);
        const int single=l.addBoneWorld(-1,"single","",0,0,100,0);
        assert(single>0);
        assert(l.solveTwoBoneIK(single,1,0,100,1));
        auto p=l.pose(1);
        assert(std::hypot(p[0].x1,p[0].y1-100.f)<0.1f);

        LayerRig far; far.setFrameCount(4);
        const int a=far.addBoneWorld(-1,"a","",0,0,60,0);
        const int b=far.addBoneWorld(a,"b","",60,0,110,0);
        assert(a>0 && b>0);
        assert(far.solveTwoBoneIK(b,1,1000,50,1));
        p=far.pose(1);
        const World *farRoot=nullptr,*farEnd=nullptr;
        for(const auto& w:p){if(w.id==a)farRoot=&w;if(w.id==b)farEnd=&w;}
        assert(farRoot && farEnd);
        assert(std::isfinite(farEnd->x1) && std::isfinite(farEnd->y1));
        const float reach=std::hypot(farEnd->x1-farRoot->x0,farEnd->y1-farRoot->y0);
        assert(std::fabs(reach-110.f)<0.2f);
    }
    // Os limites angulares continuam a ser respeitados durante o IK.
    {
        LayerRig l; l.setFrameCount(4);
        const int b=l.addBoneWorld(-1,"limitado","",0,0,100,0);
        assert(b>0);
        assert(l.setLimits(b,-0.2f,0.2f));
        assert(l.solveTwoBoneIK(b,1,0,100,1));
        const auto p=l.pose(1);
        const float angle=std::atan2(p[0].y1-p[0].y0,p[0].x1-p[0].x0);
        assert(angle>=-0.201f && angle<=0.201f);
        assert(std::hypot(p[0].x1,p[0].y1-100.f)>50.f);
    }
    // Articulação partilhada: a base do filho é um pivô que pode ser ajustado.
    {
        LayerRig l; l.setFrameCount(4);
        const int upper=l.addBoneWorld(-1,"upper","",0,0,100,0);
        const int lower=l.addBoneWorld(upper,"lower","",100,0,100,60);
        assert(upper>0 && lower>0);
        const auto h=l.hit(0,100,0,8);
        assert(h.first==upper && h.second==1);  // a junta é controlada pela ponta do pai
        const auto before=l.pose(0);
        assert(l.poseDrag(upper,1,0,100));
        const auto after=l.pose(1);
        assert(std::fabs(after[0].x1-after[1].x0)<1e-3f);
        assert(std::fabs(after[0].y1-after[1].y0)<1e-3f);
        assert(std::fabs(after[1].x0-before[1].x0)>1.f || std::fabs(after[1].y0-before[1].y0)>1.f);
    }
    // B-Bone: a tangente final acompanha o filho e a geometria é persistida.
    {
        LayerRig l;l.setFrameCount(6);
        const int spine=l.addBoneWorld(-1,"espinha","",0,0,100,0);
        const int neck=l.addBoneWorld(spine,"pescoço","",100,0,100,70);
        assert(spine>0&&neck>0&&l.setBendy(spine,true,8)&&l.setBendy(neck,true,16));
        assert(l.isBendy(spine)&&l.isBendy(neck));
        const auto rp=l.pose(0,false);
        const auto path=curvePointsForBone(l.bones()[0],rp,l.bones());
        assert(path.size()==9&&std::fabs(path[4].second)>1.f);
        assert(std::hypot(path.front().first,path.front().second)<1e-3f);
        assert(std::hypot(path.back().first-100.f,path.back().second)<1e-3f);
        assert(l.poseDrag(neck,2,200,0));
        const auto moved=curvePointsForBone(l.bones()[0],l.pose(2),l.bones());
        assert(std::fabs(moved[4].second-path[4].second)>1.f);
        assert(!l.setBendy(neck,true,1));
        assert(l.setBendyHandleFromPoint(spine,1,2,40.f,55.f));
        assert(l.hasManualBendyHandles(spine));
        assert(l.hitBendyHandle(spine,2,40.f,55.f,2.f)==1);
        const auto manualHandles=l.bendyHandles(2);
        assert(manualHandles.size()==18);
        assert(manualHandles[0]==static_cast<float>(spine));
        assert(manualHandles[9]==static_cast<float>(neck));
        assert(manualHandles[4]>1.f);
        assert(l.resetBendyHandles(spine,1));
        assert(!l.hasManualBendyHandles(spine));
        assert(l.setBendyHandleFromPoint(spine,2,2,85.f,40.f));
        assert(l.hasManualBendyHandles(spine));
        assert(l.setPoleTarget(neck,40.f,120.f));
        assert(l.hasPoleTarget(neck));
        float poleX=0.f,poleY=0.f;assert(l.poleTarget(neck,poleX,poleY));
        assert(std::fabs(poleX-40.f)<1e-4f && std::fabs(poleY-120.f)<1e-4f);
        const auto saved=l.toText();assert(saved.rfind("RIG6\n",0)==0);
        LayerRig loaded;assert(loaded.fromText(saved)&&loaded.isBendy(spine));
        assert(loaded.bones()[0].bendSegments==8&&loaded.toText()==saved);
        assert(loaded.hasManualBendyHandles(spine)&&loaded.hasPoleTarget(neck));
        assert(loaded.clearPoleTarget(neck)&&!loaded.hasPoleTarget(neck));
        assert(l.setBendy(spine,false,8));
        assert(!l.hasManualBendyHandles(spine));
        assert(l.setBendy(spine,true,8));
        assert(!l.hasManualBendyHandles(spine));
        LayerRig legacy;assert(legacy.fromText("RIG5\nF 2\nC -1\nO -1\nB 1 -1 0 0 0 10 root ~ -3.14159 3.14159 0 1 0 8\n"));
        assert(legacy.hasBones()&&!legacy.isBendy(1));
    }
    // Novos bones são retos por padrão; B-Bones opcionais mantêm tangentes contínuas.
    {
        LayerRig l;l.setFrameCount(4);
        const int root=l.addBoneWorld(-1,"root","",0.f,0.f,60.f,0.f);
        const int mid=l.addBoneWorld(root,"mid","",60.f,0.f,100.f,40.f);
        const int end=l.addBoneWorld(mid,"end","",0.f,0.f,120.f,100.f);
        assert(root>0&&mid>0&&end>0);
        assert(!l.isBendy(root)&&!l.isBendy(mid)&&!l.isBendy(end));
        assert(l.setBendy(root,true,16)&&l.setBendy(mid,true,16)&&l.setBendy(end,true,16));
        assert(l.bones()[0].bendSegments==16);
        const auto pose=l.pose(0,false);
        BendyGeometry geometry;
        assert(bendyGeometryForBone(l.bones()[0],pose,l.bones(),geometry));
        const float chord=std::hypot(geometry.p3.first-geometry.p0.first,
                                     geometry.p3.second-geometry.p0.second);
        const float dynamicHandle=std::hypot(geometry.p3.first-geometry.p2.first,
                                             geometry.p3.second-geometry.p2.second);
        assert(std::fabs(dynamicHandle/chord-1.f/3.f)<1e-3f);
        const auto a=curvePointsForBone(l.bones()[0],pose,l.bones());
        const auto b=curvePointsForBone(l.bones()[1],pose,l.bones());
        assert(a.size()==17&&b.size()==17);
        // A divisão da Bézier por comprimento de arco mantém os 16 segmentos
        // próximos de um espaçamento uniforme, mesmo quando a curva dobra.
        float minStep=1e9f,maxStep=0.f;
        for(size_t i=1;i<a.size();++i){
            const float step=std::hypot(a[i].first-a[i-1].first,a[i].second-a[i-1].second);
            minStep=std::min(minStep,step);maxStep=std::max(maxStep,step);
        }
        assert(minStep>0.f&&maxStep/minStep<1.20f);
        assert(l.poseDrag(end,1,130.f,80.f));
        const auto posedRoot=curvePointsForBone(l.bones()[0],l.pose(1),l.bones());
        assert(posedRoot.size()==a.size()); // a curva conserva correspondência rest/pose
        // As duas curvas partilham o mesmo vetor tangente no nó root -> mid.
        const float ax=a.back().first-a[a.size()-2].first;
        const float ay=a.back().second-a[a.size()-2].second;
        const float bx=b[1].first-b[0].first;
        const float by=b[1].second-b[0].second;
        const float cross=ax*by-ay*bx;
        const float dot=ax*bx+ay*by;
        assert(dot>0.f && std::fabs(cross)<0.2f*std::hypot(ax,ay)*std::hypot(bx,by));
    }
    // IK numa cadeia de três segmentos mantém o lado de dobra quando o alvo se move ligeiramente.
    {
        LayerRig l;l.setFrameCount(5);
        const int a=l.addBoneWorld(-1,"a","",0.f,0.f,50.f,0.f);
        const int b=l.addBoneWorld(a,"b","",50.f,0.f,100.f,0.f);
        const int c=l.addBoneWorld(b,"c","",100.f,0.f,150.f,0.f);
        assert(a>0&&b>0&&c>0);
        assert(l.solveIK(c,2,110.f,35.f,1,0,160,1.f));
        auto pose=l.pose(2);
        auto sideOf=[&](const std::vector<World>& ws,float tx,float ty){
            const World *root=nullptr,*joint1=nullptr,*joint2=nullptr;
            for(const auto& w:ws){if(w.id==a)root=&w;if(w.id==b)joint1=&w;if(w.id==c)joint2=&w;}
            assert(root&&joint1&&joint2);
            const float dx=tx-root->x0,dy=ty-root->y0;
            const float s1=dx*(joint1->y0-root->y0)-dy*(joint1->x0-root->x0);
            const float s2=dx*(joint2->y0-root->y0)-dy*(joint2->x0-root->x0);
            return s1+s2;
        };
        const float before=sideOf(pose,110.f,35.f);
        assert(std::fabs(before)>1.f);
        assert(l.solveIK(c,2,108.f,38.f,1,0,160,1.f));
        pose=l.pose(2);
        const float after=sideOf(pose,108.f,38.f);
        assert(before*after>0.f);
    }
    // desempenho (3.6 / 3.10): projeto grande, detecção completa < 8 ms; cache é quase instantânea
    {
        LayerRig l; l.setFrameCount(2000);
        for (int i = 0; i < 40; ++i) {
            int b = bone(l);
            for (int f = i; f < 2000; f += 37) l.setKey(b, f, {});
        }
        using clk = std::chrono::steady_clock;
        double worst = 0;
        for (int rep = 0; rep < 50; ++rep) {
            l.setKey(1, rep, {});                 // alteração -> recalcula
            const auto t0 = clk::now();
            l.detect();
            worst = std::max(worst, std::chrono::duration<double, std::milli>(clk::now() - t0).count());
        }
        std::printf("pior detecção (2000 frames, 40 bones, %d keyframes): %.3f ms\n", l.keyCount(), worst);
        assert(worst < 8.0);
        const auto t0 = clk::now();
        for (int i = 0; i < 100000; ++i) l.detect();
        const double per = std::chrono::duration<double, std::micro>(clk::now() - t0).count() / 100000;
        std::printf("com cache: %.4f us por chamada\n", per);
        assert(per < 20.0);
    }
    // Ramificações reais: vários filhos podem ligar à ponta ou à base do mesmo osso.
    {
        LayerRig l; l.setFrameCount(8);
        const int torso=l.addBoneWorld(-1,"tronco","",100,100,100,20);
        const int armL=l.addBoneWorld(torso,"braço esquerdo","",0,0,55,20,true);
        const int armR=l.addBoneWorld(torso,"braço direito","",0,0,145,20,true);
        const int legL=l.addBoneWorld(torso,"perna esquerda","",0,0,75,170,false);
        const int legR=l.addBoneWorld(torso,"perna direita","",0,0,125,170,false);
        assert(torso>0 && armL>0 && armR>0 && legL>0 && legR>0);
        auto p=l.pose(0,false);
        auto world=[&](int id)->const World& { for(const auto& w:p) if(w.id==id) return w; std::abort(); };
        assert(std::hypot(world(armL).x0-world(torso).x1,world(armL).y0-world(torso).y1)<1e-3f);
        assert(std::hypot(world(armR).x0-world(torso).x1,world(armR).y0-world(torso).y1)<1e-3f);
        assert(std::hypot(world(legL).x0-world(torso).x0,world(legL).y0-world(torso).y0)<1e-3f);
        assert(std::hypot(world(legR).x0-world(torso).x0,world(legR).y0-world(torso).y0)<1e-3f);
        assert(l.setParent(legR,torso,false));
        assert(!l.setParent(torso,legR,true));
        assert(l.poseDrag(torso,2,100,180));
        p=l.pose(2);
        const World *t=nullptr,*ll=nullptr,*rr=nullptr;
        for(const auto& w:p){if(w.id==torso)t=&w;if(w.id==legL)ll=&w;if(w.id==legR)rr=&w;}
        assert(t&&ll&&rr);
        assert(std::hypot(ll->x0-t->x0,ll->y0-t->y0)<1e-3f);
        assert(std::hypot(rr->x0-t->x0,rr->y0-t->y0)<1e-3f);
        const std::string saved=l.toText();
        LayerRig restored; assert(restored.fromText(saved));
        assert(restored.toText()==saved);
        const auto restoredPose=restored.pose(2);
        const World* restoredTorso=nullptr; const World* restoredLeg=nullptr;
        for(const auto& w:restoredPose){if(w.id==torso)restoredTorso=&w;if(w.id==legL)restoredLeg=&w;}
        assert(restoredTorso&&restoredLeg);
        assert(std::hypot(restoredLeg->x0-restoredTorso->x0,restoredLeg->y0-restoredTorso->y0)<1e-3f);
    }
    // Esqueleto partilhado: hierarquia/keyframes comuns, pesos e alvos de traços independentes por camada.
    {
        LayerRig source, partA, partB;
        source.setFrameCount(12);
        partA.setFrameCount(12);
        partB.setFrameCount(12);
        const int root = source.addBone(-1, "raiz", "", 20, 30, 0, 40);
        const int child = source.addBone(root, "filho", "", 0, 0, 0, 25);
        assert(root > 0 && child > 0);
        assert(source.setKey(root, 4, {0.5f, 3.f, 2.f}));
        assert(source.setKey(child, 4, {-0.2f, 0.f, 0.f}));
        assert(partA.setTargetStrokeIds({101, 102}));
        assert(partB.setTargetStrokeIds({201}));
        partA.addBone(-1, "old1", "", 0, 0, 0, 10);
        partA.addBone(-1, "old2", "", 0, 0, 0, 10);
        partA.addBone(-1, "old3", "", 0, 0, 0, 10);
        assert(partA.paintWeight(1, 20, 30, 32, 0.55f));
        assert(partA.paintWeight(3, 50, 50, 32, 0.8f));
        partA.copySharedStructureFrom(source);
        partB.copySharedStructureFrom(source);
        assert(partA.bones().size() == 2 && partB.bones().size() == 2);
        assert(partA.keyCount() == 2 && partB.keyCount() == 2);
        assert(partA.targetStrokeIds() == std::vector<int64_t>({101, 102}));
        assert(partB.targetStrokeIds() == std::vector<int64_t>({201}));
        assert(partA.weightStamps().size() == 1); // peso local do osso global 1 é preservado
        assert(partA.weightStamps()[0].bone == 1);
        assert(std::fabs(partA.weightStamps()[0].value - 0.55f) < 1e-6f);
        assert(partB.weightStamps().empty());
        const auto poseA = partA.pose(4);
        const auto poseB = partB.pose(4);
        assert(poseA.size() == poseB.size());
        assert(std::fabs(poseA[0].x1 - poseB[0].x1) < 1e-5f);
        assert(std::fabs(poseA[1].y1 - poseB[1].y1) < 1e-5f);

        Rig manager;
        assert(manager.layer(1)->fromText(source.toText()));
        assert(manager.layer(2)->setTargetStrokeIds({302}));
        assert(manager.layer(3)->setTargetStrokeIds({303}));
        assert(manager.syncStructure(1, {1, 2, 3}));
        assert(manager.layer(2, false)->bones().size() == 2);
        assert(manager.layer(3, false)->bones().size() == 2);
        assert(manager.layer(2, false)->targetStrokeIds() == std::vector<int64_t>({302}));
        assert(manager.layer(3, false)->targetStrokeIds() == std::vector<int64_t>({303}));
        // Sincronização incremental: atualiza a pose deste frame, preservando as chaves dos outros frames.
        assert(manager.layer(1, false)->setKey(root, 5, {0.7f, 2.f, 3.f}));
        assert(manager.layer(2, false)->setKey(root, 5, {-0.3f, -2.f, -3.f}));
        assert(manager.syncPoseAtFrame(1, {1, 2, 3}, 5));
        assert(manager.layer(2, false)->hasKey(root, 5));
        assert(manager.layer(3, false)->hasKey(root, 5));
        const auto masterPose = manager.layer(1, false)->pose(5);
        const auto partPose = manager.layer(2, false)->pose(5);
        assert(masterPose.size() == partPose.size());
        assert(std::fabs(masterPose[0].x1 - partPose[0].x1) < 1e-5f);
        assert(std::fabs(masterPose[0].y1 - partPose[0].y1) < 1e-5f);
        // Chaves noutros frames são mantidas pela cópia incremental.
        assert(manager.layer(2, false)->setKey(root, 8, {0.2f, 1.f, 1.f}));
        assert(manager.syncPoseAtFrame(1, {1, 2, 3}, 5));
        assert(manager.layer(2, false)->hasKey(root, 8));
    }

    // Rig avançado: limites, hierarquia, reordenação e IK de dois segmentos.
    {
        LayerRig l; l.setFrameCount(12);
        const int root=l.addBoneWorld(-1,"braço","",100,100,160,100);
        const int elbow=l.addBoneWorld(root,"antebraço","",0,0,210,100);
        const int hand=l.addBoneWorld(elbow,"mão","",0,0,250,100);
        assert(root>0 && elbow>0 && hand>0);
        assert(!l.setParent(root,hand));             // ciclo recusado
        assert(l.setParent(hand,root));              // reparenting válido
        assert(l.setParent(hand,elbow));
        assert(l.setLimits(elbow,-0.7f,0.7f));
        assert(!l.setLimits(elbow,1.f,-1.f));
        assert(l.poseDrag(elbow,3,210,200));
        assert(std::fabs(l.pose(3)[1].rot-l.pose(3)[0].rot) <= 0.701f);
        assert(l.solveTwoBoneIK(hand,4,220,170,1));
        assert(l.hasKey(elbow,4) && l.hasKey(hand,4));
        assert(l.moveBone(root,1)==false);            // não troca níveis diferentes
        assert(l.paintWeight(elbow,190,100,35,0.8f));
        assert(!l.paintWeight(999,0,0,20,1));
        const std::string saved=l.toText();
        LayerRig loaded; assert(loaded.fromText(saved));
        assert(loaded.weightStamps().size()==1 && loaded.bones().size()==3);
        assert(loaded.toText()==saved);
        LayerRig legacy; assert(legacy.fromText("RIG1\nF 2\nB 1 -1 0 0 0 10 root ~\n"));
        assert(legacy.hasBones());                    // compatibilidade com projetos RIG1 antigos
        LayerRig legacy2;
        assert(legacy2.fromText("RIG2\nF 2\nC -1\nO -1\nB 1 -1 0 0 0 10 root ~ -3.14159 3.14159 0\n"));
        assert(legacy2.hasBones() && legacy2.bones()[0].parentAtTip); // RIG2 mantém a ligação padrão à ponta
        l.removeBone(elbow);
        assert(l.weightStamps().empty());              // pesos órfãos são removidos
    }
    std::puts("rig ok");
}
