// Hybrid Animation Engine (modo Studio): deteção automática Traditional / Rigged / Hybrid de cada layer.
// Modelo: hierarquia de bones por layer, keyframes de pose por bone (interpolados entre o primeiro e o último), deformação
// de malha por frame, frames desenhados à mão depois de existirem bones e a cobertura dos bones sobre o desenho.
// Regras: ver o PDF "Modo Studio + Hybrid Animation Engine" (secções 3.1 a 3.10); os números ficam em constantes abaixo.
// A deteção é incremental: só se recalcula quando algo relevante muda (eventos 3.5), por isso custa microssegundos
// mesmo com 200+ frames, e nunca corre no fio de desenho (a ponte JNI chama-a de um fio de fundo).
#pragma once
#include <algorithm>
#include <cctype>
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
    std::string name;
    std::string region;  // "" = o desenho todo; senão ex.: "arm_l", "leg_r"
    float rx = 0, ry = 0, rot = 0, len = 0;  // repouso: origem, ângulo, comprimento
};

struct Key { float rot = 0, tx = 0, ty = 0; };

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
    int addBone(int parent, const std::string& name, const std::string& region, float rx, float ry, float rot, float len) {
        if (parent != -1 && find(parent) == nullptr) return -1;
        Bone b;
        b.id = nextId_++;
        b.parent = parent; b.name = name; b.region = region; b.rx = rx; b.ry = ry; b.rot = rot; b.len = len;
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
        if (bones_.empty()) std::fill(drawn_.begin(), drawn_.end(), 0);
        touch();
        return true;
    }

    bool setKey(int bone, int frame, const Key& k) {
        if (find(bone) == nullptr || frame < 0 || frame >= frames_) return false;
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
        o << "RIG1\nF " << frames_ << "\nC " << coverage_ << "\nO " << override_ << "\n";
        for (const auto& b : bones_)
            o << "B " << b.id << ' ' << b.parent << ' ' << b.rx << ' ' << b.ry << ' ' << b.rot << ' ' << b.len << ' ' << esc(b.name) << ' ' << esc(b.region) << "\n";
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
        if (!std::getline(in, line) || line != "RIG1") return false;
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
                b.name = unesc(n); b.region = unesc(r);
                bones_.push_back(b);
                nextId_ = std::max(nextId_, b.id + 1);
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
    const Bone* find(int id) const {
        for (const auto& b : bones_) if (b.id == id) return &b;
        return nullptr;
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
