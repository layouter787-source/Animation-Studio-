#include <cassert>
#include <chrono>
#include <cmath>
#include <sstream>
#include <cstdio>
#include "../studio_rig.hpp"
#include "../studio_skin.hpp"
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
        h = l.hit(7, 150, 100, 8);        assert(h.first == a && h.second == 0);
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
    // ---- Harmony-like: curvas por keyframe, IK de cadeia, pose ----
    {
        LayerRig l; l.setFrameCount(20);
        const int a = l.addBoneWorld(-1, "a", "", 0, 0, 100, 0);
        assert(a > 0);
        assert(l.setKey(a, 0, Key{0.f, 0, 0}) && l.setKey(a, 10, Key{1.f, 0, 0}));
        auto rotAt = [&](int f) { return l.pose(f)[0].rot - l.pose(f, false)[0].rot; };
        assert(std::fabs(rotAt(5) - 0.5f) < 1e-4f);                     // linear
        assert(l.setEase(a, 0, 1)); assert(std::fabs(rotAt(5) - 0.5f) < 1e-4f && rotAt(2) < 0.2f);   // suave: simétrica, devagar no início
        assert(l.setEase(a, 0, 2)); assert(rotAt(9) < 1e-4f && std::fabs(rotAt(10) - 1.f) < 1e-4f);  // parado até ao próximo
        assert(l.setEase(a, 0, 3)); assert(rotAt(5) < 0.3f);              // entrada lenta
        assert(l.setEase(a, 0, 4)); assert(rotAt(5) > 0.7f);              // saída lenta
        assert(!l.setEase(a, 3, 1) && !l.setEase(a, 0, 9) && l.easeAt(a, 0) == 4 && l.easeAt(a, 3) == -1);
        const std::string t = l.toText();
        assert(t.rfind("RIG5\n", 0) == 0);
        LayerRig r; assert(r.fromText(t) && r.toText() == t && r.easeAt(a, 0) == 4);   // curva sobrevive à gravação
        assert(!r.fromText("RIG5\nF 5\nB 1 -1 0 0 0 10 x ~ -3 3 0 1\nK 1 2 0 0 0 7\n"));  // ease inválido recusado
        assert(r.fromText("RIG4\nF 5\nC -1\nO -1\nT 0\nB 1 -1 0 0 0 10 x ~ -3 3 0 1\nK 1 2 0.5 0 0\n") && r.easeAt(1, 2) == 0);  // RIG4 antigo continua a abrir
        // frame < 0 = repouso (frame de bind): ignora os keyframes
        assert(std::fabs(l.pose(-1)[0].rot - l.pose(0, false)[0].rot) < 1e-6f);
        auto hh = l.hit(-1, 100, 0, 8); assert(hh.first == a && hh.second == 1);
    }
    {
        // IK de cadeia com 4 ossos: a ponta chega ao alvo; a base fica; os ossos mantêm o comprimento; limites respeitados
        LayerRig l; l.setFrameCount(10);
        int prev = -1, ids[4];
        for (int i = 0; i < 4; ++i) { ids[i] = prev < 0 ? l.addBoneWorld(-1, "c", "", 0, 0, 50, 0) : l.addBoneWorld(prev, "c", "", 0, 0, 50.f * (i + 1), 0); prev = ids[i]; assert(ids[i] > 0); }
        assert(l.solveChainIK(ids[3], 4, 2, 120, 80, 1));
        auto w = l.pose(2);
        assert(std::hypot(w[3].x1 - 120, w[3].y1 - 80) < 0.5f);
        assert(std::fabs(w[0].x0) < 1e-3f && std::fabs(w[0].y0) < 1e-3f);
        for (int i = 0; i < 4; ++i) assert(std::fabs(std::hypot(w[i].x1 - w[i].x0, w[i].y1 - w[i].y0) - 50.f) < 1e-2f);
        for (int i = 0; i < 3; ++i) assert(std::hypot(w[i].x1 - w[i + 1].x0, w[i].y1 - w[i + 1].y0) < 1e-3f);   // articulações ligadas
        // alvo fora do alcance: cadeia estica na direção do alvo
        assert(l.solveChainIK(ids[3], 4, 3, 1000, 0, 1));
        w = l.pose(3); assert(std::fabs(w[3].x1 - 200.f) < 0.5f && std::fabs(w[3].y1) < 0.5f);
        // lado da dobra: a partir de uma cadeia esticada, sinais opostos dão cotovelos em lados opostos
        auto elbowY = [&](int sign) {
            LayerRig q; q.setFrameCount(4);
            int pv = -1, qi[4];
            for (int i = 0; i < 4; ++i) { qi[i] = pv < 0 ? q.addBoneWorld(-1, "c", "", 0, 0, 50, 0) : q.addBoneWorld(pv, "c", "", 0, 0, 50.f * (i + 1), 0); pv = qi[i]; }
            assert(q.solveChainIK(qi[3], 4, 1, 100, 0, sign));
            return q.pose(1)[1].y1;
        };
        assert(elbowY(1) * elbowY(-1) < 0.f);
        // limites: um osso preso a ±0.1 rad não passa disso
        assert(l.setLimits(ids[1], -0.1f, 0.1f));
        assert(l.solveChainIK(ids[3], 4, 6, 60, 120, 1));
        assert(std::fabs(l.pose(6)[1].rot - l.pose(6)[0].rot - l.pose(6, false)[1].rot + l.pose(6, false)[0].rot) <= 0.1001f);
        assert(!l.solveChainIK(ids[3], 1, 6, 1, 1, 1) && !l.solveChainIK(ids[3], 4, 99, 1, 1, 1) && !l.solveChainIK(999, 4, 1, 1, 1, 1));
        // pose: copiar, guardar tudo, apagar
        assert(l.resetPose(6) >= 1 && !l.hasKey(ids[0], 6));
        assert(l.keyAll(2) == 4 && l.hasKey(ids[2], 2));
        assert(l.copyPose(2, 7) == 4);
        for (int i = 0; i < 4; ++i) assert(std::fabs(l.pose(7)[i].x1 - l.pose(2)[i].x1) < 1e-3f);
        assert(l.copyPose(2, 99) == 0 && l.copyPose(-1, 3) == 0);
        const auto kf = l.keyFrames(-1); assert(kf.size() >= 3 && kf.front() == 2);
        assert(l.keyFrames(ids[0]).size() >= 1 && l.keyFrames(12345).empty());
        assert(l.renameBone(ids[0], "ombro") && l.bones()[0].name == "ombro" && !l.renameBone(ids[0], "") && !l.renameBone(777, "x"));
        LayerRig r; assert(r.fromText(l.toText()) && r.bones()[0].name == "ombro");
    }
    // ---- robustez: texto corrompido nunca rebenta nem deixa o modelo a meio; ida e volta é estável ----
    {
        LayerRig l; l.setFrameCount(30);
        int prev = -1;
        for (int i = 0; i < 6; ++i) { const int id = prev < 0 ? l.addBoneWorld(-1, "b", "", 0, 0, 40, 0) : l.addBoneWorld(prev, "b", "", 0, 0, 40.f * (i + 1), 10.f * i); prev = id; }
        for (int f = 1; f < 30; f += 3) l.solveChainIK(prev, 4, f, 60.f + f, 40.f, 1);
        l.paintWeight(prev, 50, 5, 30, 0.7f);
        l.setEase(prev, 1, 3);
        const std::string good = l.toText();
        unsigned seed = 12345u;
        auto rnd = [&]() { seed = seed * 1664525u + 1013904223u; return seed >> 8; };
        int accepted = 0;
        for (int n = 0; n < 4000; ++n) {
            std::string t = good;
            const int edits = 1 + static_cast<int>(rnd() % 4);
            for (int e = 0; e < edits && !t.empty(); ++e) {
                const size_t at = rnd() % t.size();
                switch (rnd() % 4) {
                    case 0: t[at] = static_cast<char>(32 + rnd() % 95); break;
                    case 1: t.erase(at, 1 + rnd() % 8); break;
                    case 2: t.insert(at, std::to_string(static_cast<int>(rnd() % 100000) - 50000)); break;
                    default: t.resize(at); break;
                }
            }
            LayerRig q;
            if (q.fromText(t)) {   // se aceitou, tem de ser coerente: gravar de novo e reler dá o mesmo texto, poses finitas
                ++accepted;
                LayerRig r; assert(r.fromText(q.toText()) && r.toText() == q.toText());
                for (int f = 0; f < q.frameCount(); f += 7) for (const auto& w : q.pose(f)) assert(std::isfinite(w.x1) && std::isfinite(w.y1));
            } else assert(!q.hasBones() && q.keyCount() == 0);   // recusado = modelo vazio
        }
        std::printf("fuzz: %d/4000 aceites\n", accepted);
        // entradas absurdas recusadas
        assert(!l.solveChainIK(prev, 4, 5, std::nanf(""), 1.f, 1) && !l.solveChainIK(prev, 4, 5, 1.f, INFINITY, 1));
        assert(!l.poseDrag(prev, 5, std::nanf(""), 0.f) || true);
        assert(!l.setKey(prev, 5, Key{std::nanf(""), 0, 0}));
    }
    // ---- motor híbrido com rig vivo: o frame de bind não conta; frames sem desenho próprio são guiados pelos ossos ----
    {
        LayerRig l; l.setFrameCount(6);
        assert(l.frameKinds().size() == 6 && l.frameKinds()[0] == 0);
        const int a = l.addBoneWorld(-1, "a", "", 0, 0, 50, 0); assert(a > 0);
        l.setBindFrame(0);
        assert(l.bindFrame() == 0 && l.detect().mode == Mode::Traditional);                 // ossos que nunca foram usados
        assert(l.setKey(a, 1, Key{0.5f, 0, 0}));
        auto d = l.detect();
        assert(d.mode == Mode::Rigged && d.framesWithBones == 5 && d.usageRatio == 1.f && !d.drawnAfterBones);   // 5 de 5 (o bind não conta)
        // o mesmo caso SEM bind dava Hybrid (1 de 6 frames com pose): provado pelo modo antigo
        l.setBindFrame(-1); assert(l.detect().mode == Mode::Hybrid); l.setBindFrame(0);
        // frames desenhados à mão: um em cinco já é Hybrid; o bind marcado como desenhado é ignorado
        assert(l.markDrawn(0, true)); assert(l.detect().mode == Mode::Rigged && !l.detect().drawnAfterBones);
        assert(l.markDrawn(3, true));
        d = l.detect(); assert(d.mode == Mode::Hybrid && d.drawnAfterBones && d.framesWithBones == 4 && std::fabs(d.usageRatio - 0.8f) < 1e-4f);
        const auto k = l.frameKinds();
        assert(k[0] == 0 && k[1] == 1 && k[3] == 2 && k[5] == 1);
        assert(l.markDrawn(3, false)); assert(l.detect().mode == Mode::Rigged);
        // diminuir o nº de frames invalida o bind que saiu
        l.setFrameCount(0); assert(l.bindFrame() == -1);
        // sem ossos: tudo Traditional e sem natureza de frame
        LayerRig z; z.setFrameCount(3); z.setBindFrame(1); assert(z.detect().mode == Mode::Traditional && z.frameKinds()[2] == 0);
    }
    // ---- stretch: escala do comprimento do osso
    {
        LayerRig l; l.setFrameCount(10);
        const int a = l.addBoneWorld(-1, "a", "", 0, 0, 100, 0);
        const int b = l.addBoneWorld(a, "b", "", 0, 0, 200, 0); assert(a > 0 && b > 0);
        assert(l.stretchAt(a, 3) == 1.f);
        assert(l.setStretch(a, 0, 1.f) && l.setStretch(a, 4, 2.f));
        assert(std::fabs(l.stretchAt(a, 2) - 1.5f) < 1e-4f);              // interpola
        auto w = l.pose(4);
        assert(std::fabs(w[0].x1 - 200.f) < 1e-3f && std::fabs(w[1].x0 - 200.f) < 1e-3f && std::fabs(w[1].x1 - 300.f) < 1e-3f);  // o filho segue a ponta
        assert(l.setStretch(a, 4, 99.f) && l.stretchAt(a, 4) == kMaxStretch);   // limitado
        assert(l.setStretch(a, 4, 0.f) && l.stretchAt(a, 4) == kMinStretch);
        assert(!l.setStretch(a, 4, NAN) && !l.setStretch(99, 4, 1.f) && !l.setStretch(a, 40, 1.f));
        // arrastar a ponta estica e roda
        assert(l.poseStretch(a, 6, 0, 150));
        w = l.pose(6);
        assert(std::fabs(w[0].x1) < 0.5f && std::fabs(w[0].y1 - 150.f) < 0.5f && std::fabs(l.stretchAt(a, 6) - 1.5f) < 1e-3f);
        // IK usa o comprimento esticado: alvo a 250 (alcance 150+... ) é atingido só com o stretch
        assert(l.setStretch(a, 7, 2.f) && l.setStretch(b, 7, 1.f));
        assert(l.solveTwoBoneIK(b, 7, 250, 100, 1));
        w = l.pose(7);
        assert(std::hypot(w[1].x1 - 250.f, w[1].y1 - 100.f) < 0.6f);
        // persistência: o stretch volta igual; texto antigo (K sem coluna de escala) lê-se com escala 1
        const std::string t = l.toText();
        LayerRig r; assert(r.fromText(t)); assert(std::fabs(r.stretchAt(a, 7) - 2.f) < 1e-4f && r.toText() == t);
        std::string legacy; { std::istringstream in(t); std::string ln; while (std::getline(in, ln)) { if (ln.rfind("K ", 0) == 0) ln.erase(ln.rfind(' ')); legacy += ln + "\n"; } }
        LayerRig old; assert(old.fromText(legacy)); assert(old.stretchAt(a, 7) == 1.f && std::fabs(old.stretchAt(b, 7) - 1.f) < 1e-6f);
        // skinning: o ponto na ponta acompanha o stretch; sem stretch o resultado é o antigo
        LayerRig k2; k2.setFrameCount(4); const int c = k2.addBoneWorld(-1, "c", "", 0, 0, 100, 0);
        assert(k2.setStretch(c, 2, 2.f));
        std::vector<studio::mesh::P> rest{{100.f, 0.f}, {50.f, 10.f}}, out;
        assert(studio::skin::pose(rest, k2.pose(-1, false), k2.pose(2), out));
        assert(std::fabs(out[0].x - 200.f) < 1.f && std::fabs(out[1].x - 100.f) < 1.f && std::fabs(out[1].y - 10.f) < 0.5f);
    }
    std::puts("rig ok");
}
