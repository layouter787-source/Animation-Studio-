// Hybrid Animation Engine (modo Studio): deteção automática Traditional / Rigged / Hybrid de cada layer.
// Modelo: hierarquia de bones por layer, keyframes de pose por bone (interpolados entre o primeiro e o último), deformação
// de malha por frame, frames desenhados à mão depois de existirem bones e a cobertura dos bones sobre o desenho.
// Regras: ver o PDF "Modo Studio + Hybrid Animation Engine" (secções 3.1 a 3.10); os números ficam em constantes abaixo.
// A deteção é incremental: só se recalcula quando algo relevante muda (eventos 3.5), por isso custa microssegundos
// mesmo com 200+ frames, e nunca corre no fio de desenho (a ponte JNI chama-a de um fio de fundo).
#pragma once
#include <algorithm>
#include <cctype>
#include <cmath>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <map>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <vector>
#include <utility>

namespace studio::rig {

enum class Mode : int { Traditional = 0, Rigged = 1, Hybrid = 2 };

/** Momentos em que a deteção é disparada (3.5). As alterações ao modelo disparam-nos sozinhas; os restantes vêm de fora. */
enum class Event : int { FirstBone = 0, LastBoneDeleted, KeyframeAdded, KeyframeRemoved, NewDrawing, Paste, ProjectOpened, FrameChanged };

constexpr double kRiggedThreshold = 0.85;  // >= 85% dos frames com pose = Rigged (3.1)
constexpr float kFullCoverage = 0.90f;     // cobertura dos bones a partir da qual o desenho conta como "todo rigado"

struct Bone {
    int id = 0;
    int parent = -1;
    bool parentAtTip = true; // true = ponta do pai; false = base/raiz do pai
    std::string name;
    std::string region;  // "" = o desenho todo; senão ex.: "arm_l", "leg_r"
    float rx = 0, ry = 0, rot = 0, len = 0;  // repouso: origem, ângulo, comprimento
    float minRot = -3.14159265f, maxRot = 3.14159265f;
    float influenceRadius = 0.f; // 0 = raio automático
    bool bendy = false;          // ossos retos por padrão; B-Bone é opcional
    int bendSegments = 16;       // 2..24 subdivisões
    bool manualStartHandle = false;
    float startHandleAngle = 0.f, startHandleLength = 1.f/3.f;
    bool manualEndHandle = false;
    float endHandleAngle = 0.f, endHandleLength = 1.f/3.f;
};
struct WeightStamp { int bone = -1; float x = 0, y = 0, radius = 1, value = 1; };
struct PoleTarget { float x=0.f,y=0.f; };

struct Key { float rot = 0, tx = 0, ty = 0; };

/** Posição de um bone no mundo, num frame: origem, ponta e ângulo absoluto (radianos). */
struct World { int id = 0; float x0 = 0, y0 = 0, x1 = 0, y1 = 0, rot = 0; };
using CurvePoint = std::pair<float,float>;
struct BendyGeometry { CurvePoint p0,p1,p2,p3; };

inline bool bendyGeometryForBone(const Bone& bone,const std::vector<World>& pose,const std::vector<Bone>& bones,BendyGeometry& g){
    const World* w=nullptr;for(const auto& p:pose)if(p.id==bone.id){w=&p;break;}
    if(!w||!bone.bendy)return false;
    g.p0={w->x0,w->y0};g.p3={w->x1,w->y1};
    const float chord=std::hypot(g.p3.first-g.p0.first,g.p3.second-g.p0.second);
    if(chord<1e-4f)return false;
    // Handles automáticos usam a bissetriz das tangentes dos ossos ligados.
    // Isto mantém a direção contínua nas articulações em vez de copiar apenas
    // a orientação do pai/filho e produzir quebras visíveis na curva.
    auto averagedTangent=[](float a,float b,float fallback){
        const float x=std::cos(a)+std::cos(b),y=std::sin(a)+std::sin(b);
        return std::hypot(x,y)<1e-4f?fallback:std::atan2(y,x);
    };
    float startAngle=w->rot,endAngle=w->rot;
    if(bone.parent!=-1&&bone.parentAtTip){
        for(const auto& pp:pose)if(pp.id==bone.parent){startAngle=averagedTangent(pp.rot,w->rot,w->rot);break;}
    }
    for(const auto& child:bones){
        if(child.parent!=bone.id||!child.parentAtTip)continue;
        for(const auto& cp:pose)if(cp.id==child.id){endAngle=averagedTangent(w->rot,cp.rot,w->rot);break;}
        break;
    }
    const float sa=bone.manualStartHandle?w->rot+bone.startHandleAngle:startAngle;
    const float ea=bone.manualEndHandle?w->rot+bone.endHandleAngle:endAngle;
    // Alças automáticas usam a proporção cúbica padrão (1/3 da corda).
    // Não aumentamos as alças em curvas fechadas: isso causava overshoot,
    // laços e silhuetas em "C" exageradas em articulações como joelhos.
    constexpr float autoHandleRatio = 1.f / 3.f;
    const float sl=chord*(bone.manualStartHandle?bone.startHandleLength:autoHandleRatio);
    const float el=chord*(bone.manualEndHandle?bone.endHandleLength:autoHandleRatio);
    g.p1={g.p0.first+std::cos(sa)*sl,g.p0.second+std::sin(sa)*sl};
    g.p2={g.p3.first-std::cos(ea)*el,g.p3.second-std::sin(ea)*el};
    return true;
}

inline std::vector<CurvePoint> curvePointsForBone(const Bone& bone,const std::vector<World>& pose,const std::vector<Bone>& bones){
    const World* w=nullptr;for(const auto& p:pose)if(p.id==bone.id){w=&p;break;}
    if(!w)return {};
    if(!bone.bendy)return {{w->x0,w->y0},{w->x1,w->y1}};
    BendyGeometry g;if(!bendyGeometryForBone(bone,pose,bones,g))return {{w->x0,w->y0},{w->x1,w->y1}};

    // O número de segmentos é fixo por osso, para manter a correspondência
    // repouso/pose. Os pontos são distribuídos por comprimento de arco, evitando
    // segmentos comprimidos nas curvas e alongados nas zonas quase retas.
    const int count=std::max(2,std::min(24,bone.bendSegments));
    const int tempCount=std::max(64,count*4);
    auto evaluate=[&](float t)->CurvePoint{
        const float u=1.f-t;
        const float a=u*u*u,b=3.f*u*u*t,c=3.f*u*t*t,d=t*t*t;
        return {
            a*g.p0.first+b*g.p1.first+c*g.p2.first+d*g.p3.first,
            a*g.p0.second+b*g.p1.second+c*g.p2.second+d*g.p3.second
        };
    };

    std::vector<CurvePoint> dense(static_cast<size_t>(tempCount+1));
    std::vector<float> arc(static_cast<size_t>(tempCount+1),0.f);
    for(int i=0;i<=tempCount;++i){
        dense[static_cast<size_t>(i)]=evaluate(static_cast<float>(i)/tempCount);
        if(i>0){
            const auto& prev=dense[static_cast<size_t>(i-1)];
            const auto& cur=dense[static_cast<size_t>(i)];
            arc[static_cast<size_t>(i)]=arc[static_cast<size_t>(i-1)]+
                std::hypot(cur.first-prev.first,cur.second-prev.second);
        }
    }
    const float totalLength=arc.back();
    if(!(totalLength>1e-5f)||!std::isfinite(totalLength)){
        return {{g.p0.first,g.p0.second},{g.p3.first,g.p3.second}};
    }

    std::vector<CurvePoint> out;out.reserve(static_cast<size_t>(count+1));
    size_t segment=0;
    for(int i=0;i<=count;++i){
        const float target=totalLength*static_cast<float>(i)/count;
        while(segment+1<static_cast<size_t>(tempCount)&&arc[segment+1]<target)++segment;
        const float before=arc[segment],after=arc[segment+1];
        const float fraction=after-before>1e-7f?
            std::max(0.f,std::min(1.f,(target-before)/(after-before))):0.f;
        const float t=(static_cast<float>(segment)+fraction)/tempCount;
        out.push_back(evaluate(t));
    }
    return out;
}

/** Resultado da deteção (espelha LayerDetectionData da especificação, 3.9). */
struct Detection {
    Mode mode = Mode::Traditional;      // o modo mostrado (o forçado, se houver)
    Mode autoMode = Mode::Traditional;  // o que a deteção automática diz
    bool manual = false;
    float usageRatio = 0.f;             // 0..1
    bool hasBones = false;
    bool partial = false;               // bones só numa região do desenho
    bool drawnAfterBones = false;       // há frames desenhados à mão depois de existirem bones
    int framesWithBones = 0;
    int totalFrames = 0;
    int64_t calculatedAtMs = 0;
    std::vector<std::string> regions;   // regiões rigadas, ordenadas (ex.: "arm_l", "leg_r")
    bool changed = false;               // o modo mostrado mudou nesta deteção
    Mode previous = Mode::Traditional;  // o modo mostrado antes
};

// ---- Feedback visual (3.7) ----
inline uint32_t badgeColor(Mode m) {
    switch (m) {
        case Mode::Traditional: return 0xFF4CAF50u;  // verde
        case Mode::Hybrid: return 0xFF2196F3u;       // azul
        case Mode::Rigged: return 0xFF9C27B0u;       // roxo
    }
    return 0xFF4CAF50u;
}
/** Traditional -> Hybrid: micro-animação + vibração leve; as outras mudanças só mudam a cor do badge. */
inline bool wantsMicroAnimation(Mode from, Mode to) { return from == Mode::Traditional && to == Mode::Hybrid; }

inline int64_t nowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

class LayerRig {
public:
    // ------------------------------------------------------------------ modelo
    int frameCount() const { return frames_; }
    bool hasBones() const { return !bones_.empty(); }

    /** Copia o esqueleto/keyframes globais, preservando os pesos e alvos locais da camada. */
    void copySharedStructureFrom(const LayerRig& source) {
        if (this == &source) return;
        if (frames_ != source.frames_) setFrameCount(source.frames_);
        bones_ = source.bones_;
        keys_ = source.keys_;
        poleTargets_ = source.poleTargets_;
        nextId_ = source.nextId_;
        weights_.erase(std::remove_if(weights_.begin(), weights_.end(), [&](const WeightStamp& w) {
            return find(w.bone) == nullptr;
        }), weights_.end());
        touch();
    }

    /** Sincroniza apenas as chaves de [frame], preservando os restantes frames e os dados locais. */
    bool copyPoseAtFrameFrom(const LayerRig& source, int frame) {
        if (frame < 0 || frame >= source.frames_) return false;
        if (frames_ != source.frames_) setFrameCount(source.frames_);
        bool changed = false;
        for (auto it = keys_.begin(); it != keys_.end();) {
            const auto sourceTrack = source.keys_.find(it->first);
            const bool hasSourceKey = sourceTrack != source.keys_.end() &&
                                      sourceTrack->second.find(frame) != sourceTrack->second.end();
            if (!hasSourceKey) changed = it->second.erase(frame) > 0 || changed;
            if (it->second.empty()) it = keys_.erase(it);
            else ++it;
        }
        for (const auto& [boneId, sourceTrack] : source.keys_) {
            if (find(boneId) == nullptr) continue;
            const auto sourceKey = sourceTrack.find(frame);
            if (sourceKey == sourceTrack.end()) continue;
            auto& destinationTrack = keys_[boneId];
            const auto destinationKey = destinationTrack.find(frame);
            const Key& value = sourceKey->second;
            if (destinationKey == destinationTrack.end() ||
                destinationKey->second.rot != value.rot ||
                destinationKey->second.tx != value.tx ||
                destinationKey->second.ty != value.ty) {
                destinationTrack[frame] = value;
                changed = true;
            }
        }
        if (changed) touch();
        return changed;
    }

    const std::vector<Bone>& bones() const { return bones_; }
    const std::vector<WeightStamp>& weightStamps() const { return weights_; }

    /** IDs persistentes dos traços pertencentes ao elemento deformado por este rig. Vazio = rig legado, camada inteira. */
    const std::vector<int64_t>& targetStrokeIds() const { return targetStrokeIds_; }
    bool hasExplicitTarget() const { return targetExplicit_; }
    bool setTargetStrokeIds(const std::vector<int64_t>& ids) {
        if (ids.size() > 200000) return false;
        std::vector<int64_t> clean = ids;
        for (int64_t id : clean) if (id <= 0) return false;
        std::sort(clean.begin(), clean.end());
        if (std::adjacent_find(clean.begin(), clean.end()) != clean.end()) return false;
        targetStrokeIds_.swap(clean);
        targetExplicit_ = true;
        return true;
    }

    bool setParent(int id, int parent, bool parentAtTip = true) {
        Bone* b = findMutable(id);
        if (!b || parent == id || (parent != -1 && !find(parent))) return false;
        for (int p = parent; p != -1;) {
            if (p == id) return false;
            const Bone* a = find(p); if (!a) return false; p = a->parent;
        }
        b->parent = parent; b->parentAtTip = parentAtTip; normalizeBoneOrder(); touch(); return true;
    }
    bool moveBone(int id, int direction) {
        if (!direction) return false;
        auto it = std::find_if(bones_.begin(), bones_.end(), [&](const Bone& b){ return b.id == id; });
        if (it == bones_.end()) return false;
        const int i = static_cast<int>(it - bones_.begin()), j = i + (direction < 0 ? -1 : 1);
        if (j < 0 || j >= static_cast<int>(bones_.size()) || bones_[j].parent != it->parent) return false;
        std::swap(bones_[i], bones_[j]); touch(); return true;
    }
    bool setLimits(int id, float lo, float hi) {
        Bone* b = findMutable(id);
        if (!b || !std::isfinite(lo) || !std::isfinite(hi) || lo > hi || lo < -6.2831853f || hi > 6.2831853f) return false;
        b->minRot = lo; b->maxRot = hi;
        auto it = keys_.find(id);
        if (it != keys_.end()) for (auto& kv : it->second) kv.second.rot = clampLocal(*b, kv.second.rot);
        touch(); return true;
    }
    bool setInfluenceRadius(int id, float radius) {
        Bone* b = findMutable(id);
        if (!b || !std::isfinite(radius) || radius < 0.f || radius > 5000.f) return false;
        b->influenceRadius = radius; touch(); return true;
    }
    float influenceRadius(int id) const {
        const Bone* b = find(id);
        return b ? b->influenceRadius : 0.f;
    }
    bool setBendy(int id,bool enabled,int segments=16){
        Bone* b=findMutable(id);if(!b||segments<2||segments>24)return false;
        b->bendy=enabled;b->bendSegments=enabled?segments:1;
        if(!enabled){b->manualStartHandle=false;b->manualEndHandle=false;}
        touch();return true;
    }
    bool isBendy(int id)const{const Bone* b=find(id);return b&&b->bendy;}
    bool hasManualBendyHandles(int id)const{
        const Bone* b=find(id);return b&&b->bendy&&(b->manualStartHandle||b->manualEndHandle);
    }
    bool setBendyHandleFromPoint(int id,int side,int frame,float x,float y){
        Bone* b=findMutable(id);
        if(!b||!b->bendy||(side!=1&&side!=2)||frame<0||frame>=frames_||!std::isfinite(x)||!std::isfinite(y))return false;
        const auto current=pose(frame);const World* w=nullptr;
        for(const auto& item:current)if(item.id==id){w=&item;break;}
        if(!w)return false;
        const float chord=std::hypot(w->x1-w->x0,w->y1-w->y0);if(chord<1e-4f)return false;
        const float dx=side==1?x-w->x0:w->x1-x,dy=side==1?y-w->y0:w->y1-y;
        const float len=std::hypot(dx,dy);if(len<chord*0.02f)return false;
        const float angle=std::remainder(std::atan2(dy,dx)-w->rot,kTau);
        const float ratio=std::max(0.02f,std::min(1.5f,len/chord));
        if(side==1){b->manualStartHandle=true;b->startHandleAngle=angle;b->startHandleLength=ratio;}
        else{b->manualEndHandle=true;b->endHandleAngle=angle;b->endHandleLength=ratio;}
        touch();return true;
    }
    bool resetBendyHandles(int id,int side=0){
        Bone* b=findMutable(id);if(!b||!b->bendy||side<0||side>2)return false;
        bool changed=false;
        if(side==0||side==1){changed=changed||b->manualStartHandle;b->manualStartHandle=false;}
        if(side==0||side==2){changed=changed||b->manualEndHandle;b->manualEndHandle=false;}
        if (changed) touch();
        return changed;
    }
    int hitBendyHandle(int id,int frame,float x,float y,float tol)const{
        const Bone* b=find(id);if(!b||!b->bendy||frame<0||frame>=frames_||!std::isfinite(x)||!std::isfinite(y)||tol<0.f)return 0;
        BendyGeometry g;if(!bendyGeometryForBone(*b,pose(frame),bones_,g))return 0;
        const float ds=std::hypot(x-g.p1.first,y-g.p1.second),de=std::hypot(x-g.p2.first,y-g.p2.second);
        if (ds > tol && de > tol) return 0;
        return ds <= de ? 1 : 2;
    }
    std::vector<float> bendyHandles(int frame)const{
        const auto current=pose(frame);std::vector<float> out;
        for(const auto& b:bones_)if(b.bendy){BendyGeometry g;if(!bendyGeometryForBone(b,current,bones_,g))continue;
            out.insert(out.end(),{static_cast<float>(b.id),g.p0.first,g.p0.second,g.p1.first,g.p1.second,g.p3.first,g.p3.second,g.p2.first,g.p2.second});}
        return out;
    }
    bool setPoleTarget(int endBone,float x,float y){
        if(!find(endBone)||!std::isfinite(x)||!std::isfinite(y))return false;
        poleTargets_[endBone]={x,y};touch();return true;
    }
    bool clearPoleTarget(int endBone){if(poleTargets_.erase(endBone)==0)return false;touch();return true;}
    bool hasPoleTarget(int endBone)const{return poleTargets_.find(endBone)!=poleTargets_.end();}
    bool poleTarget(int endBone,float& x,float& y)const{
        const auto it=poleTargets_.find(endBone);if(it==poleTargets_.end())return false;x=it->second.x;y=it->second.y;return true;
    }
    bool paintWeight(int id, float x, float y, float radius, float value) {
        if (!find(id) || !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(radius) ||
            !std::isfinite(value) || radius < 1.f || radius > 2000.f) return false;
        weights_.push_back({id,x,y,radius,std::max(-1.f,std::min(1.f,value))});
        if (weights_.size() > 16000) weights_.erase(weights_.begin(),weights_.begin()+1000);
        touch(); return true;
    }
    void clearWeights(int id = -1) {
        if (id < 0) weights_.clear();
        else weights_.erase(std::remove_if(weights_.begin(),weights_.end(),[&](const WeightStamp& w){return w.bone==id;}),weights_.end());
        touch();
    }

    /** Número de frames do layer. Reduzir apaga os keyframes e marcas dos frames que saem. */
    void setFrameCount(int n) {
        n = std::max(0, n);
        if (n < frames_) {
            for (auto& [b, track] : keys_) track.erase(track.lower_bound(n), track.end());
        }
        frames_ = n;
        mesh_.resize(static_cast<size_t>(n), 0);
        drawn_.resize(static_cast<size_t>(n), 0);
        touch();
    }

    /** Cria um bone; [parent] = -1 para raiz. Devolve o id, ou -1 se o pai não existe. */
    int addBone(int parent, const std::string& name, const std::string& region, float rx, float ry, float rot, float len, bool parentAtTip = true) {
        if (parent != -1 && find(parent) == nullptr) return -1;
        Bone b;
        b.id = nextId_++;
        b.parent = parent; b.parentAtTip = parentAtTip; b.name = name; b.region = region; b.rx = rx; b.ry = ry; b.rot = rot; b.len = len;
        bones_.push_back(b);
        touch();  // FirstBone, e qualquer bone novo, pedem recálculo
        return b.id;
    }

    /** Apaga o bone e os descendentes (e os seus keyframes). Se era o último, as marcas de desenho saem também. */
    bool removeBone(int id) {
        if (find(id) == nullptr) return false;
        std::set<int> gone{id};
        for (bool grew = true; grew;) {
            grew = false;
            for (const auto& b : bones_) if (gone.count(b.parent) && gone.insert(b.id).second) grew = true;
        }
        bones_.erase(std::remove_if(bones_.begin(), bones_.end(), [&](const Bone& b) { return gone.count(b.id) > 0; }), bones_.end());
        for (int g : gone) keys_.erase(g);
        weights_.erase(std::remove_if(weights_.begin(),weights_.end(),[&](const WeightStamp& w){return gone.count(w.bone)>0;}),weights_.end());
        for(int g:gone)poleTargets_.erase(g);
        if (bones_.empty()) std::fill(drawn_.begin(), drawn_.end(), 0);
        touch();
        return true;
    }

    bool setKey(int bone, int frame, const Key& k) {
        if (find(bone) == nullptr || frame < 0 || frame >= frames_ ||
            !std::isfinite(k.rot) || !std::isfinite(k.tx) || !std::isfinite(k.ty)) return false;
        keys_[bone][frame] = k;
        touch();
        return true;
    }
    bool removeKey(int bone, int frame) {
        auto it = keys_.find(bone);
        if (it == keys_.end() || it->second.erase(frame) == 0) return false;
        if (it->second.empty()) keys_.erase(it);
        touch();
        return true;
    }
    int keyCount() const { int n = 0; for (const auto& [b, t] : keys_) n += static_cast<int>(t.size()); return n; }

    // IK planar de cadeia: resolve todos os ossos ligados até à primeira raiz
    // (ou até uma ligação feita pela base). Usa CCD com limites locais e preserva
    // o lado de dobra atual; apenas cria/atualiza rotações no frame editado.
    bool solveIK(int endId, int frame, float tx, float ty, int bendSign = 1,
                 int chainLength = 0, int iterations = 96, float influence = 1.f) {
        if (frame < 0 || frame >= frames_ || !std::isfinite(tx) || !std::isfinite(ty) ||
            !std::isfinite(influence)) return false;
        influence = std::max(0.f, std::min(1.f, influence));
        if (influence <= 0.f) return false;
        const int chainLimit = chainLength <= 0 ? 256 : std::max(1, std::min(256, chainLength));
        const int maxIterations = std::max(1, std::min(256, iterations));
        const Bone* end = find(endId);
        if (!end) return false;

        // Recolhe a cadeia terminal -> raiz. Uma ligação à base encerra a cadeia:
        // o osso continua a herdar o pai, mas esse pai não é dobrado pelo IK.
        std::vector<const Bone*> chain;
        const Bone* cursor = end;
        while (cursor && chain.size() < static_cast<size_t>(chainLimit)) {
            chain.push_back(cursor);
            if (cursor->parent == -1 || !cursor->parentAtTip) break;
            cursor = find(cursor->parent);
        }
        if (chain.empty()) return false;
        std::reverse(chain.begin(), chain.end());

        float sign = bendSign < 0 ? -1.f : 1.f;
        constexpr float kEpsilon = 1e-5f;

        auto findWorld = [](const std::vector<World>& ws, int id) -> const World* {
            for (const auto& w : ws) if (w.id == id) return &w;
            return nullptr;
        };

        std::vector<World> current = pose(frame);
        const World* rootWorld = findWorld(current, chain.front()->id);
        const World* endWorld = findWorld(current, endId);
        if (!rootWorld || !endWorld) return false;
        const float rootX = rootWorld->x0, rootY = rootWorld->y0;
        const float targetDx = tx - rootX, targetDy = ty - rootY;
        const float targetDistance = std::hypot(targetDx, targetDy);
        if (targetDistance < kEpsilon) return false;
        const auto poleIt=poleTargets_.find(endId);
        if(poleIt!=poleTargets_.end()){
            const float poleCross=targetDx*(poleIt->second.y-rootY)-targetDy*(poleIt->second.x-rootX);
            if(std::fabs(poleCross)>kEpsilon)sign=poleCross>0.f?-1.f:1.f;
        }

        // A drag in IK creates a pose key for every participating bone, even
        // when one joint already happens to be at its final angle. This keeps
        // the complete chain stable when adjacent frames are edited later.
        std::vector<Key> originalKeys;
        originalKeys.reserve(chain.size());
        for (const Bone* b : chain) {
            if (!(b->len > kEpsilon) || !std::isfinite(b->len)) return false;
            originalKeys.push_back(sample(b->id, frame));
        }
        for (size_t i = 0; i < chain.size(); ++i) {
            if (!setKey(chain[i]->id, frame, originalKeys[i])) return false;
        }

        float totalLength = 0.f;
        std::vector<float> lengths;
        lengths.reserve(chain.size());
        std::vector<std::pair<float,float>> joints;
        joints.reserve(chain.size() + 1);
        joints.emplace_back(rootX, rootY);
        for (const Bone* b : chain) {
            if (!(b->len > kEpsilon) || !std::isfinite(b->len)) return false;
            lengths.push_back(b->len);
            totalLength += b->len;
            const World* w = findWorld(current, b->id);
            if (!w) return false;
            joints.emplace_back(w->x1, w->y1);
        }

        // Se a cadeia começou perfeitamente reta, cria uma pequena preferência
        // de dobra para o lado pedido. Sem esta perturbação, uma cadeia colinear
        // pode ficar presa numa solução singular do CCD.
        if (chain.size() > 1 && targetDistance < totalLength - 0.01f) {
            const float lineLen = targetDistance;
            float sideSum = 0.f;
            for (size_t i = 1; i < joints.size() - 1; ++i) {
                const float px = joints[i].first - rootX;
                const float py = joints[i].second - rootY;
                sideSum += targetDx * py - targetDy * px;
            }
            if (std::fabs(sideSum) < 0.01f * lineLen * totalLength) {
                const Bone* seed = chain.front();
                const World* parentWorld = seed->parent == -1 ? nullptr : findWorld(current, seed->parent);
                Key k = sample(seed->id, frame);
                const float wanted = k.rot - sign * 0.14f;
                const float seeded = clampEquivalent(*seed, wanted, k.rot);
                if (std::fabs(seeded - k.rot) > kEpsilon) {
                    k.rot = seeded;
                    setKey(seed->id, frame, k);
                    current = pose(frame);
                    joints.clear();
                    const World* rw = findWorld(current, chain.front()->id);
                    if (!rw) return false;
                    joints.emplace_back(rw->x0, rw->y0);
                    for (const Bone* b : chain) {
                        const World* w = findWorld(current, b->id);
                        if (!w) return false;
                        joints.emplace_back(w->x1, w->y1);
                    }
                }
                (void)parentWorld;
            } else {
                // As duas soluções espelhadas são válidas. Se a orientação pedida
                // diferir da pose atual, espelha a cadeia em relação à linha raiz-alvo.
                const float wantedSide = sign > 0.f ? -1.f : 1.f;
                if (sideSum * wantedSide < 0.f) {
                    const float ux = targetDx / lineLen, uy = targetDy / lineLen;
                    const float nx = -uy, ny = ux;
                    std::vector<std::pair<float,float>> mirrored = joints;
                    for (size_t i = 1; i < mirrored.size(); ++i) {
                        const float vx = joints[i].first - rootX;
                        const float vy = joints[i].second - rootY;
                        const float along = vx * ux + vy * uy;
                        const float across = vx * nx + vy * ny;
                        mirrored[i] = {rootX + along * ux - across * nx,
                                       rootY + along * uy - across * ny};
                    }
                    float parentAngle = 0.f;
                    const Bone* first = chain.front();
                    if (first->parent != -1) {
                        const World* pw = findWorld(current, first->parent);
                        if (pw) parentAngle = pw->rot;
                    }
                    for (size_t i = 0; i < chain.size(); ++i) {
                        const Bone* b = chain[i];
                        const float ax = mirrored[i+1].first - mirrored[i].first;
                        const float ay = mirrored[i+1].second - mirrored[i].second;
                        const float desiredWorld = std::atan2(ay, ax);
                        Key k = sample(b->id, frame);
                        k.rot = clampEquivalent(*b, desiredWorld - parentAngle - b->rot, k.rot);
                        setKey(b->id, frame, k);
                        parentAngle = desiredWorld;
                    }
                    current = pose(frame);
                }
            }
        }

        // Cyclic Coordinate Descent: roda cada osso do terminal para a raiz,
        // sempre em torno do seu próprio pivô. Os limites são aplicados no espaço
        // local de cada osso, e os comprimentos permanecem constantes.
        const float tolerance = std::max(0.02f, totalLength * 0.0002f);
        for (int iteration = 0; iteration < maxIterations; ++iteration) {
            current = pose(frame);
            const World* effector = findWorld(current, endId);
            if (!effector) return false;
            const float ex = tx - effector->x1, ey = ty - effector->y1;
            if (std::hypot(ex, ey) <= tolerance) break;

            bool changed = false;
            for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
                const Bone* b = *it;
                current = pose(frame);
                const World* joint = findWorld(current, b->id);
                const World* tip = findWorld(current, endId);
                if (!joint || !tip) return false;

                const float ax = tip->x1 - joint->x0;
                const float ay = tip->y1 - joint->y0;
                const float bx = tx - joint->x0;
                const float by = ty - joint->y0;
                if (std::hypot(ax, ay) < kEpsilon || std::hypot(bx, by) < kEpsilon) continue;

                const float dot = ax * bx + ay * by;
                const float cross = ax * by - ay * bx;
                const float delta = std::atan2(cross, dot);
                if (std::fabs(delta) < 1e-7f) continue;

                float parentAngle = 0.f;
                if (b->parent != -1) {
                    const World* pw = findWorld(current, b->parent);
                    if (pw) parentAngle = pw->rot;
                }
                Key k = sample(b->id, frame);
                const float desiredLocal = joint->rot + delta - parentAngle - b->rot;
                const float constrained = clampEquivalent(*b, desiredLocal, k.rot);
                if (std::fabs(constrained - k.rot) > 1e-7f) {
                    k.rot = constrained;
                    if (!setKey(b->id, frame, k)) return false;
                    changed = true;
                }
            }
            if (!changed) break;
        }

        // Influência do constraint: permite misturar o resultado IK com a pose original
        // sem destruir a animação já existente (0 = FK original, 1 = IK total).
        if (influence < 0.999999f) {
            for (size_t i = 0; i < chain.size(); ++i) {
                const Key solved = sample(chain[i]->id, frame);
                const Key& original = originalKeys[i];
                Key blended;
                blended.rot = original.rot + std::remainder(solved.rot - original.rot, kTau) * influence;
                blended.tx = original.tx + (solved.tx - original.tx) * influence;
                blended.ty = original.ty + (solved.ty - original.ty) * influence;
                if (!setKey(chain[i]->id, frame, blended)) return false;
            }
        }
        // Alvos fora do alcance continuam válidos: o CCD deixa a cadeia na melhor
        // extensão possível, respeitando limites, pole target e comprimentos.
        return true;
    }

    // Compatibilidade com os chamadores antigos: resolve toda a cadeia de ancestrais.
    bool solveTwoBoneIK(int endId, int frame, float tx, float ty, int bendSign = 1) {
        return solveIK(endId, frame, tx, ty, bendSign, 0, 96, 1.f);
    }

    /** Deformação de malha ativa neste frame (conta como pose). */
    bool setMesh(int frame, bool on) {
        if (frame < 0 || frame >= frames_) return false;
        mesh_[static_cast<size_t>(frame)] = on ? 1 : 0;
        touch();
        return true;
    }
    /** O utilizador desenhou (ou colou) conteúdo novo, à mão, neste frame. Só conta se já existem bones. */
    bool markDrawn(int frame, bool on) {
        if (frame < 0 || frame >= frames_) return false;
        drawn_[static_cast<size_t>(frame)] = (on && hasBones()) ? 1 : 0;
        touch();
        return true;
    }
    /** Fração do desenho coberta pelos bones (0..1); negativo = desconhecida (então decidem as regiões dos bones). */
    void setCoverage(float c) { coverage_ = c; touch(); }

    /** -1 = deteção automática; 0/1/2 = forçar Traditional/Rigged/Hybrid (3.8). */
    void setOverride(int mode) { override_ = (mode >= 0 && mode <= 2) ? mode : -1; touch(); }
    int override() const { return override_; }

    /** Eventos que vêm de fora do modelo (colar, abrir projeto, mudança de frame). */
    void onEvent(Event e) {
        if (e == Event::FrameChanged) {
            if (!computed_) dirty_ = true;  // só se for preciso (3.5)
            return;
        }
        touch();
    }

    // ------------------------------------------------------------------ pose e edição no ecrã
    /** Pose de todos os bones no frame [f] (na ordem de criação; os pais vêm sempre antes dos filhos). [useKeys] falso = repouso. */
    std::vector<World> pose(int f, bool useKeys = true) const {
        std::vector<World> out;
        out.reserve(bones_.size());
        std::map<int, size_t> at;
        for (const Bone& b : bones_) {
            const Key k = useKeys ? sample(b.id, f) : Key{};
            World w;
            w.id = b.id;
            float bx = b.rx, by = b.ry, base = 0.f;
            auto pi = at.find(b.parent);
            if (pi != at.end()) { const World& p = out[pi->second]; bx = b.parentAtTip ? p.x1 : p.x0; by = b.parentAtTip ? p.y1 : p.y0; base = p.rot; }
            w.x0 = bx + k.tx; w.y0 = by + k.ty;
            w.rot = base + b.rot + k.rot;
            w.x1 = w.x0 + b.len * std::cos(w.rot);
            w.y1 = w.y0 + b.len * std::sin(w.rot);
            at[b.id] = out.size();
            out.push_back(w);
        }
        return out;
    }

    /** Dados planos: [id, contagem, x0, y0, ...] por osso curvo. */
    std::vector<float> boneCurves(int f)const{
        const auto current=pose(f);std::vector<float> out;
        for(const auto& b:bones_)if(b.bendy){const auto pts=curvePointsForBone(b,current,bones_);if(pts.size()<2)continue;
            out.push_back(static_cast<float>(b.id));out.push_back(static_cast<float>(pts.size()));
            for(const auto& p:pts){out.push_back(p.first);out.push_back(p.second);}}
        return out;
    }

    /** Cria um bone arrastando de (x0,y0) a (x1,y1) em repouso; com pai, nasce na ponta dele. Devolve o id, ou -1 (curto demais/pai inexistente). */
    int addBoneWorld(int parent, const std::string& name, const std::string& region, float x0, float y0, float x1, float y1, bool parentAtTip = true) {
        float ox = x0, oy = y0, baseRot = 0.f;
        if (parent != -1) {
            if (find(parent) == nullptr) return -1;
            for (const World& w : pose(0, false)) if (w.id == parent) { ox = parentAtTip ? w.x1 : w.x0; oy = parentAtTip ? w.y1 : w.y0; baseRot = w.rot; }
        }
        const float dx = x1 - ox, dy = y1 - oy, len = std::sqrt(dx * dx + dy * dy);
        if (len < 2.f) return -1;
        return addBone(parent, name, region, ox, oy, std::atan2(dy, dx) - baseRot, len, parentAtTip);
    }

    /** Arrasta a ponta do bone até (x,y) no frame [f]: cria/atualiza o keyframe de rotação desse frame. */
    bool poseDrag(int bone, int f, float x, float y) {
        const Bone* b = find(bone);
        if (b == nullptr || f < 0 || f >= frames_) return false;
        float baseRot = 0.f, ox = b->rx, oy = b->ry;
        const std::vector<World> w = pose(f);
        std::map<int, const World*> byId;
        for (const World& e : w) byId[e.id] = &e;
        auto pi = byId.find(b->parent);
        if (pi != byId.end()) baseRot = pi->second->rot;
        const World* me = byId[bone];
        if (me != nullptr) { ox = me->x0; oy = me->y0; }
        Key k = sample(bone, f);
        const float desiredLocal = std::atan2(y - oy, x - ox) - baseRot - b->rot;
        k.rot = clampEquivalent(*b, desiredLocal, k.rot);
        return setKey(bone, f, k);
    }

    /** Desloca a base/pivô do osso por (dx,dy) no frame [f]: cria/atualiza o keyframe local. */
    bool poseShift(int bone, int f, float dx, float dy) {
        if (find(bone) == nullptr || f < 0 || f >= frames_) return false;
        Key k = sample(bone, f);
        k.tx += dx; k.ty += dy;
        return setKey(bone, f, k);
    }

    /** Bone sob (x,y) no frame [f]: [id, parte] (parte 2 = base de osso raiz, 1 = ponta, 0 = corpo), ou {-1,0}. [tol] = tolerância, mesma unidade de x,y. */
    std::pair<int, int> hit(int f, float x, float y, float tol) const {
        std::pair<int, int> best{-1, 0};
        float bestD = tol;
        const auto posed=pose(f);
        for (const World& w : posed) {
            const Bone* bone = find(w.id);
            // C0 é o pivô principal da raiz. As articulações intermédias pertencem
            // à ponta do osso pai, para que o filho continue ligado ao mesmo nó.
            if (bone != nullptr && bone->parent == -1) {
                const float db = std::hypot(x - w.x0, y - w.y0);
                if (db < bestD || (best.first < 0 && db <= bestD)) {
                    bestD = db; best = {w.id, 2}; continue;
                }
            }
            const float dt = std::hypot(x - w.x1, y - w.y1);
            if (dt < bestD || (best.first < 0 && dt <= bestD)) {
                bestD = dt; best = {w.id, 1}; continue;
            }
            const auto path=bone&&bone->bendy?curvePointsForBone(*bone,posed,bones_):std::vector<CurvePoint>{{w.x0,w.y0},{w.x1,w.y1}};
            for(size_t pi=1;pi<path.size();++pi){
                const float vx=path[pi].first-path[pi-1].first,vy=path[pi].second-path[pi-1].second,l2=vx*vx+vy*vy;
                float t=l2>0.f?((x-path[pi-1].first)*vx+(y-path[pi-1].second)*vy)/l2:0.f;
                t=std::max(0.f,std::min(1.f,t));
                const float d=std::hypot(x-(path[pi-1].first+vx*t),y-(path[pi-1].second+vy*t));
                if(d<bestD){bestD=d;best={w.id,0};}
            }
        }
        return best;
    }
    bool hasKey(int bone, int f) const {
        auto it = keys_.find(bone);
        return it != keys_.end() && it->second.count(f) > 0;
    }

    // ---------------------------------------------------------------- deteção
    /** Devolve a deteção; recalcula só se algo mudou desde a última (cache por layer, 3.6). */
    const Detection& detect(int64_t timeMs = -1) {
        if (!dirty_ && computed_) { cache_.changed = false; return cache_; }
        refreshSpan();
        Detection d;
        d.hasBones = hasBones();
        d.totalFrames = frames_;
        d.framesWithBones = posedCount_;
        d.usageRatio = frames_ > 0 ? static_cast<float>(posedCount_) / static_cast<float>(frames_) : 0.f;
        // regiões rigadas = regiões dos bones que têm keyframes (ou todas, se nenhum tem)
        std::set<std::string> regs;
        bool anyWhole = false, anyKeyed = false;
        for (const auto& b : bones_) {
            const bool keyed = keys_.count(b.id) > 0;
            if (keyed) anyKeyed = true;
            if (keyed || keys_.empty()) {
                if (b.region.empty()) anyWhole = true; else regs.insert(b.region);
            }
        }
        d.regions.assign(regs.begin(), regs.end());
        d.partial = coverage_ >= 0.f ? coverage_ < kFullCoverage : (anyKeyed && !anyWhole && !regs.empty());
        for (int f = 0; f < frames_; ++f)
            if (drawn_[static_cast<size_t>(f)] && !posed_[static_cast<size_t>(f)]) { d.drawnAfterBones = true; break; }

        // Algoritmo 3.3 com as regras de refinamento 3.4 (por ordem de precedência):
        Mode m;
        if (!d.hasBones) m = Mode::Traditional;                 // sem bones
        else if (posedCount_ == 0) m = Mode::Traditional;       // bones que nunca foram usados
        else if (d.partial) m = Mode::Hybrid;                   // bones só numa região
        else if (d.drawnAfterBones) m = Mode::Hybrid;           // frame desenhado à mão depois dos bones
        else if (d.usageRatio >= kRiggedThreshold) m = Mode::Rigged;
        else m = Mode::Hybrid;                                  // 0 < uso < 85%
        d.autoMode = m;
        d.manual = override_ >= 0;
        d.mode = d.manual ? static_cast<Mode>(override_) : m;
        d.previous = computed_ ? cache_.mode : d.mode;
        d.changed = computed_ && d.previous != d.mode;
        d.calculatedAtMs = timeMs >= 0 ? timeMs : nowMs();
        cache_ = std::move(d);
        dirty_ = false;
        computed_ = true;
        return cache_;
    }

    /** O frame [f] tem pose (keyframe, interpolação entre keyframes de algum bone, ou malha). */
    bool posed(int f) { refreshSpan(); return f >= 0 && f < frames_ && posed_[static_cast<size_t>(f)] != 0; }

    // ------------------------------------------------------------ persistência
    std::string toText() const {
        std::ostringstream o;
        o << "RIG6\nF " << frames_ << "\nC " << coverage_ << "\nO " << override_ << "\n";
        for (int64_t id : targetStrokeIds_) o << "S " << id << "\n";
        o << "T " << (targetExplicit_ ? 1 : 0) << "\n";
        for (const auto& b : bones_)
            o << "B " << b.id << ' ' << b.parent << ' ' << b.rx << ' ' << b.ry << ' ' << b.rot << ' ' << b.len << ' ' << esc(b.name) << ' ' << esc(b.region) << ' ' << b.minRot << ' ' << b.maxRot << ' ' << b.influenceRadius << ' ' << (b.parentAtTip ? 1 : 0)
              << ' ' << (b.bendy ? 1 : 0) << ' ' << (b.bendy ? b.bendSegments : 1)
              << ' ' << (b.manualStartHandle ? 1 : 0) << ' ' << b.startHandleAngle << ' ' << b.startHandleLength
              << ' ' << (b.manualEndHandle ? 1 : 0) << ' ' << b.endHandleAngle << ' ' << b.endHandleLength << "\n";
        for(const auto& [bone,pole]:poleTargets_)o<<"P "<<bone<<' '<<pole.x<<' '<<pole.y<<"\n";
        for (const auto& w : weights_) o << "W " << w.bone << ' ' << w.x << ' ' << w.y << ' ' << w.radius << ' ' << w.value << "\n";
        for (const auto& [bone, tr] : keys_) for (const auto& [f, k] : tr) o << "K " << bone << ' ' << f << ' ' << k.rot << ' ' << k.tx << ' ' << k.ty << "\n";
        for (int f = 0; f < frames_; ++f) {
            if (mesh_[static_cast<size_t>(f)]) o << "M " << f << "\n";
            if (drawn_[static_cast<size_t>(f)]) o << "D " << f << "\n";
        }
        return o.str();
    }
    /** Falso se o texto é inválido (o modelo fica vazio). */
    bool fromText(const std::string& s) {
        *this = LayerRig();
        std::istringstream in(s);
        std::string line;
        if (!std::getline(in, line) || (line != "RIG1" && line != "RIG2" && line != "RIG3" && line != "RIG4" && line != "RIG5" && line != "RIG6")) return false;
        const bool v2 = line == "RIG2" || line == "RIG3" || line == "RIG4" || line == "RIG5" || line == "RIG6";
        const bool v3 = line == "RIG3" || line == "RIG4" || line == "RIG5" || line == "RIG6";
        const bool v4 = line == "RIG4" || line == "RIG5" || line == "RIG6";
        const bool v5 = line == "RIG5" || line == "RIG6";
        const bool v6 = line == "RIG6";
        while (std::getline(in, line)) {
            std::istringstream l(line);
            std::string tag;
            l >> tag;
            if (tag == "F") { int n; if (!(l >> n) || n < 0 || n > 1000000) return fail(); setFrameCount(n); }
            else if (tag == "C") { float c; if (!(l >> c)) return fail(); coverage_ = c; }
            else if (tag == "O") { int o; if (!(l >> o)) return fail(); override_ = (o >= 0 && o <= 2) ? o : -1; }
            else if (tag == "B") {
                Bone b; std::string n, r;
                if (!(l >> b.id >> b.parent >> b.rx >> b.ry >> b.rot >> b.len >> n >> r)) return fail();
                if (b.parent != -1 && find(b.parent) == nullptr) return fail();
                if (v2 && !(l >> b.minRot >> b.maxRot >> b.influenceRadius)) return fail();
                if (v3) { int attach = 1; if (!(l >> attach) || (attach != 0 && attach != 1)) return fail(); b.parentAtTip = attach != 0; }
                if (v5) { int bendy=0,segments=1; if(!(l>>bendy>>segments)||(bendy!=0&&bendy!=1)||segments<1||segments>24||(bendy==1&&segments<2))return fail(); b.bendy=bendy!=0;b.bendSegments=segments; }
                if (v6) {
                    int ms=0,me=0;
                    if(!(l>>ms>>b.startHandleAngle>>b.startHandleLength>>me>>b.endHandleAngle>>b.endHandleLength)||
                       (ms!=0&&ms!=1)||(me!=0&&me!=1)||!std::isfinite(b.startHandleAngle)||!std::isfinite(b.endHandleAngle)||
                       !std::isfinite(b.startHandleLength)||!std::isfinite(b.endHandleLength)||
                       b.startHandleLength<0.02f||b.startHandleLength>1.5f||b.endHandleLength<0.02f||b.endHandleLength>1.5f||
                       ((ms||me)&&!b.bendy))return fail();
                    b.manualStartHandle=ms!=0;b.manualEndHandle=me!=0;
                }
                if (!std::isfinite(b.rx) || !std::isfinite(b.ry) || !std::isfinite(b.rot) || !std::isfinite(b.len) ||
                    b.len < 0.f || b.minRot > b.maxRot || b.influenceRadius < 0.f) return fail();
                b.name = unesc(n); b.region = unesc(r);
                bones_.push_back(b);
                nextId_ = std::max(nextId_, b.id + 1);
            } else if (tag == "P") {
                int bone;PoleTarget p;
                if(!v6||!(l>>bone>>p.x>>p.y)||!find(bone)||!std::isfinite(p.x)||!std::isfinite(p.y)||poleTargets_.count(bone))return fail();
                poleTargets_[bone]=p;
            } else if (tag == "W") {
                WeightStamp w;
                if (!v2 || !(l >> w.bone >> w.x >> w.y >> w.radius >> w.value) || !find(w.bone) ||
                    !std::isfinite(w.x) || !std::isfinite(w.y) || !std::isfinite(w.radius) || !std::isfinite(w.value) ||
                    w.radius < 1.f || w.radius > 2000.f || w.value < -1.f || w.value > 1.f) return fail();
                weights_.push_back(w);
            } else if (tag == "S") {
                int64_t id;
                if (!v4 || !(l >> id) || id <= 0) return fail();
                if (std::find(targetStrokeIds_.begin(), targetStrokeIds_.end(), id) != targetStrokeIds_.end()) return fail();
                targetStrokeIds_.push_back(id);
                targetExplicit_ = true; // RIG4 antigo com S é explicitamente associado, mesmo sem tag T.
            } else if (tag == "T") {
                int enabled;
                if (!v4 || !(l >> enabled) || (enabled != 0 && enabled != 1)) return fail();
                targetExplicit_ = enabled != 0;
            } else if (tag == "K") {
                int bone, f; Key k;
                if (!(l >> bone >> f >> k.rot >> k.tx >> k.ty) || find(bone) == nullptr || f < 0 || f >= frames_) return fail();
                keys_[bone][f] = k;
            } else if (tag == "M" || tag == "D") {
                int f;
                if (!(l >> f) || f < 0 || f >= frames_) return fail();
                (tag == "M" ? mesh_ : drawn_)[static_cast<size_t>(f)] = 1;
            } else if (!tag.empty()) return fail();
        }
        touch();
        return true;
    }

private:
    /** Keyframe do bone no frame [f]: interpolado entre keyframes; antes do primeiro e depois do último mantém o mais próximo. */
    Key sample(int bone, int f) const {
        auto it = keys_.find(bone);
        if (it == keys_.end() || it->second.empty()) return Key{};
        const auto& tr = it->second;
        auto hi = tr.lower_bound(f);
        if (hi == tr.end()) return std::prev(hi)->second;
        if (hi->first == f || hi == tr.begin()) return hi->second;
        auto lo = std::prev(hi);
        const float t = static_cast<float>(f - lo->first) / static_cast<float>(hi->first - lo->first);
        // Interpolar ângulos pelo arco mais curto evita uma volta quase completa
        // quando um keyframe passa de +179° para -179° (ou vice-versa).
        const float deltaRot = std::remainder(hi->second.rot - lo->second.rot, kTau);
        return {lo->second.rot + deltaRot * t, lo->second.tx + (hi->second.tx - lo->second.tx) * t,
                lo->second.ty + (hi->second.ty - lo->second.ty) * t};
    }
    const Bone* find(int id) const {
        for (const auto& b : bones_) if (b.id == id) return &b;
        return nullptr;
    }
    Bone* findMutable(int id) { for (auto& b : bones_) if (b.id == id) return &b; return nullptr; }
    static constexpr float kTau = 6.2831853071795864769f;
    static float clampLocal(const Bone& b, float v) { return std::max(b.minRot,std::min(b.maxRot,v)); }

    /** Escolhe a representação equivalente do ângulo que respeita os limites locais. */
    static float clampEquivalent(const Bone& b, float angle, float reference) {
        const float wrapped = std::remainder(angle, kTau);
        const int first = static_cast<int>(std::ceil((b.minRot - wrapped) / kTau));
        const int last = static_cast<int>(std::floor((b.maxRot - wrapped) / kTau));
        if (first <= last) {
            int turns = static_cast<int>(std::lround((reference - wrapped) / kTau));
            turns = std::max(first, std::min(last, turns));
            return wrapped + static_cast<float>(turns) * kTau;
        }
        return clampLocal(b, angle);
    }
    void normalizeBoneOrder() {
        std::vector<Bone> sorted; std::set<int> done;
        while (sorted.size() < bones_.size()) {
            bool progress=false;
            for (const auto& b : bones_) if (!done.count(b.id) && (b.parent==-1 || done.count(b.parent))) {
                sorted.push_back(b); done.insert(b.id); progress=true;
            }
            if (!progress) return;
        }
        bones_.swap(sorted);
    }
    bool fail() { *this = LayerRig(); return false; }
    void touch() { dirty_ = true; spanDirty_ = true; }

    /** Frames com pose: união dos intervalos [primeiro, último keyframe] de cada bone, mais os frames com malha. */
    void refreshSpan() {
        if (!spanDirty_ && posed_.size() == static_cast<size_t>(frames_)) return;
        posed_.assign(static_cast<size_t>(frames_), 0);
        for (const auto& [bone, tr] : keys_) {
            if (tr.empty()) continue;
            const int a = std::max(0, tr.begin()->first), b = std::min(frames_ - 1, tr.rbegin()->first);
            for (int f = a; f <= b; ++f) posed_[static_cast<size_t>(f)] = 1;
        }
        if (hasBones()) for (int f = 0; f < frames_; ++f) if (mesh_[static_cast<size_t>(f)]) posed_[static_cast<size_t>(f)] = 1;
        posedCount_ = static_cast<int>(std::count(posed_.begin(), posed_.end(), uint8_t{1}));
        spanDirty_ = false;
    }

    static std::string esc(const std::string& s) {
        if (s.empty()) return "~";
        std::string o;
        char buf[4];
        for (unsigned char c : s) {
            if (std::isalnum(c) || c == '_' || c == '-' || c == '.') o.push_back(static_cast<char>(c));
            else { std::snprintf(buf, sizeof buf, "%%%02X", c); o += buf; }
        }
        return o;
    }
    static std::string unesc(const std::string& s) {
        if (s == "~") return "";
        std::string o;
        for (size_t i = 0; i < s.size(); ++i) {
            if (s[i] == '%' && i + 2 < s.size()) {
                o.push_back(static_cast<char>(std::stoi(s.substr(i + 1, 2), nullptr, 16)));
                i += 2;
            } else o.push_back(s[i]);
        }
        return o;
    }

    int frames_ = 0;
    int nextId_ = 1;
    float coverage_ = -1.f;
    int override_ = -1;
    std::vector<Bone> bones_;
    std::vector<WeightStamp> weights_;
    std::map<int,PoleTarget> poleTargets_;
    std::vector<int64_t> targetStrokeIds_;
    bool targetExplicit_ = false;
    std::map<int, std::map<int, Key>> keys_;
    std::vector<uint8_t> mesh_, drawn_, posed_;
    int posedCount_ = 0;
    bool dirty_ = true, spanDirty_ = true, computed_ = false;
    Detection cache_;
};

/** Vários layers; só se analisam o layer ativo e os visíveis (3.6). Seguro entre fios. */
class Rig {
public:
    LayerRig* layer(int64_t id, bool create = true) {
        auto it = layers_.find(id);
        if (it != layers_.end()) return &it->second;
        return create ? &layers_[id] : nullptr;
    }
    void remove(int64_t id) { layers_.erase(id); }
    bool syncStructure(int64_t sourceId, const std::vector<int64_t>& targetIds) {
        LayerRig* source = layer(sourceId, false);
        if (source == nullptr) return false;
        for (int64_t targetId : targetIds) {
            if (targetId <= 0 || targetId == sourceId) continue;
            layer(targetId)->copySharedStructureFrom(*source);
        }
        return true;
    }
    bool syncPoseAtFrame(int64_t sourceId, const std::vector<int64_t>& targetIds, int frame) {
        LayerRig* source = layer(sourceId, false);
        if (source == nullptr || frame < 0 || frame >= source->frameCount()) return false;
        for (int64_t targetId : targetIds) {
            if (targetId <= 0 || targetId == sourceId) continue;
            layer(targetId)->copyPoseAtFrameFrom(*source, frame);
        }
        return true;
    }

    std::mutex& mutex() { return mu_; }

    std::vector<std::pair<int64_t, Detection>> detectVisible(int64_t active, const std::vector<int64_t>& visible) {
        std::vector<std::pair<int64_t, Detection>> out;
        std::set<int64_t> ids(visible.begin(), visible.end());
        ids.insert(active);
        for (int64_t id : ids) {
            LayerRig* l = layer(id, false);
            if (l != nullptr) out.emplace_back(id, l->detect());
        }
        return out;
    }

private:
    std::mutex mu_;
    std::map<int64_t, LayerRig> layers_;
};

}  // namespace studio::rig
