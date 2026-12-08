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
};
struct WeightStamp { int bone = -1; float x = 0, y = 0, radius = 1, value = 1; };

/** Keyframe de um osso. [ease] decide a curva até ao keyframe seguinte: 0 linear, 1 suave, 2 parado (hold), 3 entrada lenta, 4 saída lenta. */
/** Pose local de um osso num keyframe: rotação, deslocamento da base, curva de saída e escala do comprimento (stretch; 1 = repouso). */
struct Key { float rot = 0, tx = 0, ty = 0; int ease = 0; float sc = 1.f; };
inline constexpr float kMinStretch = 0.2f, kMaxStretch = 4.f;
inline float segLen(float x0, float y0, float x1, float y1) { return std::hypot(x1 - x0, y1 - y0); }

/** Curva de interpolação (t em 0..1) para o modo [ease] do keyframe de partida. */
inline float easeCurve(int ease, float t) {
    switch (ease) {
        case 1: return t * t * (3.f - 2.f * t);
        case 2: return 0.f;
        case 3: return t * t;
        case 4: return 1.f - (1.f - t) * (1.f - t);
        default: return t;
    }
}

/** Posição de um bone no mundo, num frame: origem, ponta e ângulo absoluto (radianos). */
struct World { int id = 0; float x0 = 0, y0 = 0, x1 = 0, y1 = 0, rot = 0; };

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
        if (bind_ >= n) bind_ = -1;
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
        if (bones_.empty()) std::fill(drawn_.begin(), drawn_.end(), 0);
        touch();
        return true;
    }

    bool setKey(int bone, int frame, const Key& k) {
        if (find(bone) == nullptr || frame < 0 || frame >= frames_ ||
            !std::isfinite(k.rot) || !std::isfinite(k.tx) || !std::isfinite(k.ty) || !std::isfinite(k.sc)) return false;
        Key c = k; c.sc = std::max(kMinStretch, std::min(kMaxStretch, c.sc));
        keys_[bone][frame] = c;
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

    // IK planar de dois segmentos. O osso terminal e o seu pai são a cadeia.
    bool solveTwoBoneIK(int endId, int frame, float tx, float ty, int bendSign = 1) {
        const Bone* end = find(endId);
        if (!end || end->parent == -1 || !end->parentAtTip || frame < 0 || frame >= frames_ || !std::isfinite(tx) || !std::isfinite(ty)) return false;
        const Bone* root = find(end->parent); if (!root) return false;
        const auto world = pose(frame);
        const World* rw = nullptr; const World* pw = nullptr; const World* ew = nullptr;
        for (const auto& w : world) { if (w.id == root->id) rw=&w; if (w.id == root->parent) pw=&w; if (w.id == end->id) ew=&w; }
        if (!rw || !ew || root->len < 1.f || end->len < 1.f) return false;
        const float rl = segLen(rw->x0, rw->y0, rw->x1, rw->y1), el = segLen(ew->x0, ew->y0, ew->x1, ew->y1);
        const float dx=tx-rw->x0, dy=ty-rw->y0, raw=std::hypot(dx,dy);
        if (raw < 1e-4f) return false;
        const float d=std::max(std::fabs(rl-el)+0.001f,std::min(rl+el-0.001f,raw));
        const float target=std::atan2(dy,dx);
        const float c1=std::max(-1.f,std::min(1.f,(rl*rl+d*d-el*el)/(2.f*rl*d)));
        const float c2=std::max(-1.f,std::min(1.f,(rl*rl+el*el-d*d)/(2.f*rl*el)));
        const float sign=bendSign<0?-1.f:1.f, parentRot=pw?pw->rot:0.f;
        const float alpha=std::acos(c1), beta=std::acos(c2);
        Key rk=sample(root->id,frame);
        const float rootLocal = target-sign*alpha-parentRot-root->rot;
        rk.rot=clampEquivalent(*root,rootLocal,rk.rot);
        if (!setKey(root->id,frame,rk)) return false;

        // beta é o ângulo INTERNO no cotovelo. A rotação mundial do segmento
        // terminal usa o seu suplemento (π-beta), no lado indicado pelo sinal.
        // Converte a direção mundial para local relativamente ao osso pai e
        // subtrai também o ângulo de repouso do terminal.
        const float rootWorld=parentRot+root->rot+rk.rot;
        const float endWorld = rootWorld+sign*(3.14159265358979323846f-beta);
        Key ek=sample(end->id,frame);
        ek.rot=clampEquivalent(*end,endWorld-rootWorld-end->rot,ek.rot);
        return setKey(end->id,frame,ek);
    }

    // ------------------------------------------------------------ edição avançada de pose
    /** IK de cadeia: [chainLen] ossos a contar do osso terminal [endId] para os pais (ligados pela ponta). FABRIK com a base da raiz fixa
     *  e limites de rotação respeitados. Com 2 ossos usa a solução analítica. Escreve keyframes de rotação (IK "cozinhado" em FK). */
    bool solveChainIK(int endId, int chainLen, int frame, float tx, float ty, int bendSign = 1) {
        if (chainLen < 2 || frame < 0 || frame >= frames_ || !std::isfinite(tx) || !std::isfinite(ty)) return false;
        if (chainLen == 2) return solveTwoBoneIK(endId, frame, tx, ty, bendSign);
        std::vector<const Bone*> chain;
        for (const Bone* b = find(endId); b != nullptr && static_cast<int>(chain.size()) < chainLen;) {
            if (b->len < 1.f) return false;
            chain.push_back(b);
            if (b->parent == -1 || !b->parentAtTip) break;
            b = find(b->parent);
        }
        if (chain.size() < 2) return false;
        std::reverse(chain.begin(), chain.end());  // raiz primeiro
        const size_t n = chain.size();
        const auto world = pose(frame);
        std::map<int, const World*> at;
        for (const World& w : world) at[w.id] = &w;
        std::vector<std::pair<float, float>> p(n + 1);
        const World* rw = at[chain[0]->id];
        if (!rw) return false;
        p[0] = {rw->x0, rw->y0};
        for (size_t i = 0; i < n; ++i) { const World* w = at[chain[i]->id]; if (!w) return false; p[i + 1] = {w->x1, w->y1}; }
        std::vector<float> len(n);
        float reach = 0.f;
        for (size_t i = 0; i < n; ++i) { { const World* w = at[chain[i]->id]; len[i] = segLen(w->x0, w->y0, w->x1, w->y1); } reach += len[i]; }
        const float bx = p[0].first, by = p[0].second;
        const float dx = tx - bx, dy = ty - by, dist = std::hypot(dx, dy);
        if (dist < 1e-4f) return false;
        auto unit = [](float x, float y) { const float l = std::hypot(x, y); return l > 1e-6f ? std::make_pair(x / l, y / l) : std::make_pair(1.f, 0.f); };
        if (dist >= reach) {
            const auto u = unit(dx, dy);
            for (size_t i = 0; i < n; ++i) p[i + 1] = {p[i].first + u.first * len[i], p[i].second + u.second * len[i]};
        } else {
            // Se a cadeia está esticada, FABRIK não sabe para que lado dobrar: empurra as articulações para o lado pedido.
            const auto u = unit(p[n].first - bx, p[n].second - by);
            float dev = 0.f;
            for (size_t i = 1; i < n; ++i) dev = std::max(dev, std::fabs((p[i].first - bx) * -u.second + (p[i].second - by) * u.first));
            if (dev < 0.5f) {
                const float sg = bendSign < 0 ? -1.f : 1.f;
                for (size_t i = 1; i < n; ++i) { p[i].first += -u.second * sg * 0.12f * reach; p[i].second += u.first * sg * 0.12f * reach; }
            }
            for (int it = 0; it < 32; ++it) {
                if (std::hypot(p[n].first - tx, p[n].second - ty) < 0.05f) break;
                p[n] = {tx, ty};
                for (size_t i = n; i-- > 0;) {
                    const auto u2 = unit(p[i].first - p[i + 1].first, p[i].second - p[i + 1].second);
                    p[i] = {p[i + 1].first + u2.first * len[i], p[i + 1].second + u2.second * len[i]};
                }
                p[0] = {bx, by};
                for (size_t i = 0; i < n; ++i) {
                    const auto u2 = unit(p[i + 1].first - p[i].first, p[i + 1].second - p[i].second);
                    p[i + 1] = {p[i].first + u2.first * len[i], p[i].second + u2.second * len[i]};
                }
            }
        }
        float parentRot = 0.f;
        if (chain[0]->parent != -1) { auto it = at.find(chain[0]->parent); if (it != at.end()) parentRot = it->second->rot; }
        for (size_t i = 0; i < n; ++i) {
            const float a = std::atan2(p[i + 1].second - p[i].second, p[i + 1].first - p[i].first);
            Key k = sample(chain[i]->id, frame);
            k.rot = clampEquivalent(*chain[i], std::remainder(a - parentRot - chain[i]->rot, kTau), k.rot);
            if (!setKey(chain[i]->id, frame, k)) return false;
            parentRot += chain[i]->rot + k.rot;
        }
        return true;
    }

    /** Apaga a pose do frame: remove os keyframes de todos os ossos nesse frame (o osso volta ao que a interpolação der). */
    int resetPose(int frame) {
        int n = 0;
        for (auto it = keys_.begin(); it != keys_.end();) {
            n += static_cast<int>(it->second.erase(frame));
            it = it->second.empty() ? keys_.erase(it) : std::next(it);
        }
        if (n) touch();
        return n;
    }
    /** Guarda a pose atual (interpolada) de todos os ossos como keyframes no frame. */
    int keyAll(int frame) { return copyPose(frame, frame); }
    /** Copia a pose do frame [src] (interpolada) para keyframes no frame [dst]. */
    int copyPose(int src, int dst) {
        if (src < 0 || src >= frames_ || dst < 0 || dst >= frames_) return 0;
        std::vector<std::pair<int, Key>> ks;
        for (const Bone& b : bones_) ks.push_back({b.id, sample(b.id, src)});
        int n = 0;
        for (auto& [id, k] : ks) {
            const auto it = keys_.find(id);
            const bool had = it != keys_.end() && it->second.count(dst) > 0;
            if (!had) k.ease = 0; else k.ease = it->second.at(dst).ease;
            if (setKey(id, dst, k)) ++n;
        }
        return n;
    }
    bool setEase(int bone, int frame, int ease) {
        auto it = keys_.find(bone);
        if (ease < 0 || ease > 4 || it == keys_.end()) return false;
        auto k = it->second.find(frame);
        if (k == it->second.end()) return false;
        k->second.ease = ease; touch(); return true;
    }
    int easeAt(int bone, int frame) const {
        auto it = keys_.find(bone);
        if (it == keys_.end()) return -1;
        auto k = it->second.find(frame);
        return k == it->second.end() ? -1 : k->second.ease;
    }
    /** Frames com keyframe do osso (bone >= 0) ou de qualquer osso (bone = -1), por ordem. */
    std::vector<int> keyFrames(int bone) const {
        std::set<int> fs;
        for (const auto& [b, tr] : keys_) if (bone < 0 || b == bone) for (const auto& kv : tr) fs.insert(kv.first);
        return std::vector<int>(fs.begin(), fs.end());
    }
    bool renameBone(int id, const std::string& name) {
        Bone* b = findMutable(id);
        if (!b || name.empty() || name.size() > 64) return false;
        b->name = name; touch(); return true;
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
            const float L = b.len * k.sc;
            w.x1 = w.x0 + L * std::cos(w.rot);
            w.y1 = w.y0 + L * std::sin(w.rot);
            at[b.id] = out.size();
            out.push_back(w);
        }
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

    /** Escala do comprimento do osso no frame [f] (interpolada). */
    float stretchAt(int bone, int f) const { return sample(bone, f).sc; }
    /** Define só a escala do comprimento (stretch) do osso no frame [f], mantendo o resto da pose. */
    bool setStretch(int bone, int f, float sc) {
        if (find(bone) == nullptr || f < 0 || f >= frames_ || !std::isfinite(sc)) return false;
        Key k = sample(bone, f);
        k.sc = sc;
        return setKey(bone, f, k);
    }
    /** Estica o osso para a ponta chegar a (x,y) no frame [f] (a rotação segue o dedo; o comprimento vai de kMinStretch a kMaxStretch vezes o repouso). */
    bool poseStretch(int bone, int f, float x, float y) {
        const Bone* b = find(bone);
        if (!b || b->len < 1.f || f < 0 || f >= frames_ || !std::isfinite(x) || !std::isfinite(y)) return false;
        if (!poseDrag(bone, f, x, y)) return false;
        for (const World& w : pose(f)) {
            if (w.id != bone) continue;
            Key k = sample(bone, f);
            k.sc = std::hypot(x - w.x0, y - w.y0) / b->len;
            return setKey(bone, f, k);
        }
        return false;
    }

    /** Bone sob (x,y) no frame [f]: [id, parte] (parte 2 = base de osso raiz, 1 = ponta, 0 = corpo), ou {-1,0}. [tol] = tolerância, mesma unidade de x,y. */
    std::pair<int, int> hit(int f, float x, float y, float tol) const {
        std::pair<int, int> best{-1, 0};
        float bestD = tol;
        for (const World& w : pose(f, f >= 0)) {  // f < 0 = pose de repouso (frame de bind)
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
            const float vx = w.x1 - w.x0, vy = w.y1 - w.y0, l2 = vx * vx + vy * vy;
            float t = l2 > 0 ? ((x - w.x0) * vx + (y - w.y0) * vy) / l2 : 0.f;
            t = std::max(0.f, std::min(1.f, t));
            const float d = std::hypot(x - (w.x0 + vx * t), y - (w.y0 + vy * t));
            if (d < bestD) { bestD = d; best = {w.id, 0}; }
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
        // Com frame de bind (rig vivo): o bind é a pose de repouso e não conta; todo o frame que não foi desenhado à mão é guiado
        // pelos ossos (o desenho do bind acompanha a pose, mesmo depois do último keyframe). Sem bind, vale a contagem por keyframes.
        const bool live = bind_ >= 0 && bind_ < frames_ && hasBones();
        int handDrawn = 0;
        if (live) {
            for (int f = 0; f < frames_; ++f) if (f != bind_ && drawn_[static_cast<size_t>(f)]) ++handDrawn;
            const int others = frames_ - 1;
            d.framesWithBones = others - handDrawn;
            d.usageRatio = others > 0 ? static_cast<float>(others - handDrawn) / static_cast<float>(others) : 0.f;
        } else {
            d.framesWithBones = posedCount_;
            d.usageRatio = frames_ > 0 ? static_cast<float>(posedCount_) / static_cast<float>(frames_) : 0.f;
        }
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
        if (live) d.drawnAfterBones = handDrawn > 0;
        else for (int f = 0; f < frames_; ++f)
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

    /** Frame de bind (pose de repouso) do rig vivo; -1 = sem bind. Não é gravado: quem abre o projeto volta a defini-lo. */
    void setBindFrame(int f) { bind_ = (f >= 0 && f < frames_) ? f : -1; touch(); }
    int bindFrame() const { return bind_; }
    /** Natureza de cada frame: 0 = bind/sem rig, 1 = guiado pelos ossos, 2 = desenhado à mão. */
    std::vector<uint8_t> frameKinds() const {
        std::vector<uint8_t> k(static_cast<size_t>(frames_), 0);
        if (!hasBones() || bind_ < 0) return k;
        for (int f = 0; f < frames_; ++f) {
            if (f == bind_) continue;
            k[static_cast<size_t>(f)] = drawn_[static_cast<size_t>(f)] ? 2 : 1;
        }
        return k;
    }

    /** O frame [f] tem pose (keyframe, interpolação entre keyframes de algum bone, ou malha). */
    bool posed(int f) { refreshSpan(); return f >= 0 && f < frames_ && posed_[static_cast<size_t>(f)] != 0; }

    // ------------------------------------------------------------ persistência
    std::string toText() const {
        std::ostringstream o;
        o << "RIG5\nF " << frames_ << "\nC " << coverage_ << "\nO " << override_ << "\n";
        for (int64_t id : targetStrokeIds_) o << "S " << id << "\n";
        o << "T " << (targetExplicit_ ? 1 : 0) << "\n";
        for (const auto& b : bones_)
            o << "B " << b.id << ' ' << b.parent << ' ' << b.rx << ' ' << b.ry << ' ' << b.rot << ' ' << b.len << ' ' << esc(b.name) << ' ' << esc(b.region) << ' ' << b.minRot << ' ' << b.maxRot << ' ' << b.influenceRadius << ' ' << (b.parentAtTip ? 1 : 0) << "\n";
        for (const auto& w : weights_) o << "W " << w.bone << ' ' << w.x << ' ' << w.y << ' ' << w.radius << ' ' << w.value << "\n";
        for (const auto& [bone, tr] : keys_) for (const auto& [f, k] : tr) o << "K " << bone << ' ' << f << ' ' << k.rot << ' ' << k.tx << ' ' << k.ty << ' ' << k.ease << ' ' << k.sc << "\n";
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
        if (!std::getline(in, line) || (line != "RIG1" && line != "RIG2" && line != "RIG3" && line != "RIG4" && line != "RIG5")) return false;
        const bool v2 = line == "RIG2" || line == "RIG3" || line == "RIG4" || line == "RIG5";
        const bool v3 = line == "RIG3" || line == "RIG4" || line == "RIG5";
        const bool v4 = line == "RIG4" || line == "RIG5";
        const bool v5 = line == "RIG5";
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
                if (!std::isfinite(b.rx) || !std::isfinite(b.ry) || !std::isfinite(b.rot) || !std::isfinite(b.len) ||
                    b.len < 0.f || b.minRot > b.maxRot || b.influenceRadius < 0.f) return fail();
                b.name = unesc(n); b.region = unesc(r);
                bones_.push_back(b);
                nextId_ = std::max(nextId_, b.id + 1);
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
                if (v5 && (!(l >> k.ease) || k.ease < 0 || k.ease > 4)) return fail();
                if (v5) { float sc; if (l >> sc) { if (!std::isfinite(sc)) return fail(); k.sc = std::max(kMinStretch, std::min(kMaxStretch, sc)); } }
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
        const float t = easeCurve(lo->second.ease, static_cast<float>(f - lo->first) / static_cast<float>(hi->first - lo->first));
        // Interpolar ângulos pelo arco mais curto evita uma volta quase completa
        // quando um keyframe passa de +179° para -179° (ou vice-versa).
        const float deltaRot = std::remainder(hi->second.rot - lo->second.rot, kTau);
        return {lo->second.rot + deltaRot * t, lo->second.tx + (hi->second.tx - lo->second.tx) * t,
                lo->second.ty + (hi->second.ty - lo->second.ty) * t, 0, lo->second.sc + (hi->second.sc - lo->second.sc) * t};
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
    std::vector<int64_t> targetStrokeIds_;
    bool targetExplicit_ = false;
    std::map<int, std::map<int, Key>> keys_;
    std::vector<uint8_t> mesh_, drawn_, posed_;
    int posedCount_ = 0;
    int bind_ = -1;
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
