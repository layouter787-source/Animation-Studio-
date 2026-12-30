// Documento do projeto (dono dos dados em C++) e a sua gravação/leitura no diário binário (studio_pfile.hpp).
//
// O documento guarda tudo o que o desenhista fez: traços COM pressão e tempo, camadas (cada uma com os seus frames) e as
// definições gerais (meta). Preenchimentos e imagens/vídeo vivem em registos Blob/Extra do mesmo ficheiro.
//
// Registos (tipo, chave):
//   Meta(0)        pares nome->valor (nome do projeto, fps, tamanho da folha, fundo, câmara, ...)
//   Frames(0)      cena: quadro atual, próximo id, duração fixa, ordem das camadas
//   LayerRec(id)   uma camada (nome, tipo, opacidade, visibilidade, fim, os seus frames, ids dos desenhos)
//   DrawingRec(id) um desenho (lista de traços)
// A gravação (Saver) só acrescenta os registos que mudaram desde a última vez (compara CRC do conteúdo codificado) e
// põe lápides nos que desapareceram; um desenho que o editor sabe que não mexeu nem é recodificado (markDrawing).
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "studio_bones.hpp"
#include "studio_motion.hpp"
#include "studio_pfile.hpp"
#include "studio_recipe.hpp"
#include "studio_tune.hpp"
#include "studio_style.hpp"
#include "studio_xform.hpp"

namespace studio::pdoc {

struct Pt {
    float x = 0, y = 0, p = 1, t = 0;  // posição, pressão 0..1, ms desde o início do traço
};

// Uma zona da folha feita com riscos fechados, pela ordem: cada um junta o que tem dentro ou ([off]) tira-o. [all]: começa com a folha toda.
struct Loop {
    bool off = false;
    std::vector<float> xy;
};
struct Region {
    bool all = false;
    std::vector<Loop> loops;
};
/** O recorte de um traço: só se vê dentro da zona ([keep]) ou só fora dela. A zona está no sistema do traço (antes de [place]). */
struct Cut {
    bool keep = true;
    Region area;
};

struct Stroke {
    std::vector<Pt> pts;
    uint32_t color = 0xFF000000u;
    float width = 4.f, taper = 0.6f, hardness = 1.f;
    bool erase = false;
    int32_t mode = 0;          // 0 normal, 1 só onde há tinta, 2 por trás
    std::string brush;         // id do catálogo; vazio = traço contínuo
    int64_t fillBlob = -1;     // preenchimento (id de Blob), -1 = nenhum
    int64_t imageBlob = -1;    // imagem (id de Blob), -1 = nenhuma
    // Semente do aspeto (cerdas, lápis, carimbos). Por defeito sai do primeiro ponto; um traço movido fixa a original aqui, para
    // a textura não mudar. Gravada num bloco opcional no fim do registo do desenho (ficheiros antigos não o têm).
    bool hasSeed = false;
    int32_t seed = 0;
    // Onde está agora o que se mexeu com o laço (traço, tinta do balde ou imagem). O original nunca se altera: move-se, roda-se e
    // aumenta-se as vezes que se quiser sem perder nada. Também num bloco opcional.
    Xform place;
    // Um conjunto: traços seguidos com o mesmo número (0 = nenhum) pintam-se à parte e só depois se juntam ao desenho, e as borrachas
    // do conjunto só apagam nele. É assim que o que estava apagado num traço continua apagado, e só nele, depois de o laço o levar.
    uint32_t set = 0;
    // Os recortes que o laço lhe fez: o traço continua inteiro e vê-se só onde todos deixam. Nunca se muda um recorte já feito.
    std::vector<std::shared_ptr<const Cut>> cuts;
    tune::Ref tune;  // como o pincel estava afinado (studio_tune.hpp); vazio = tal como é. Noutro bloco opcional
    uint64_t uid = 0;  // só em memória: o mesmo número é o mesmo traço (pontos, cor, pincel e recortes), esteja onde estiver
};
inline uint64_t freshUid() {
    static std::atomic<uint64_t> last{0};
    return ++last;
}

/** Os pontos do traço onde ele está agora. */
inline std::vector<Pt> pointsOf(const Stroke& s) {
    std::vector<Pt> p = s.pts;
    if (!s.place.identity()) for (Pt& q : p) s.place.apply(q.x, q.y, &q.x, &q.y);
    return p;
}
inline float widthOf(const Stroke& s) { return s.width * s.place.scale; }
/** A espessura no ponto [i], medida atravessada à linha: esticado ou em perspetiva muda ao longo dela. */
inline float widthAt(const Stroke& s, const std::vector<Pt>& pts, size_t i) {
    if (!s.place.bent || pts.size() < 2) return widthOf(s);
    const Pt &a = pts[i ? i - 1 : 0], &b = pts[std::min(i + 1, pts.size() - 1)], &p = pts[i];
    const float dx = b.x - a.x, dy = b.y - a.y, len = std::hypot(dx, dy);
    if (len < 1e-6f) return widthOf(s);
    const float nx = -dy / len * 0.5f, ny = dx / len * 0.5f, tx = dx / len * 0.5f, ty = dy / len * 0.5f;
    float x[4], y[4];
    s.place.apply(p.x - nx, p.y - ny, &x[0], &y[0]); s.place.apply(p.x + nx, p.y + ny, &x[1], &y[1]);
    s.place.apply(p.x - tx, p.y - ty, &x[2], &y[2]); s.place.apply(p.x + tx, p.y + ty, &x[3], &y[3]);
    const float ux = x[3] - x[2], uy = y[3] - y[2], along = std::hypot(ux, uy);
    return along < 1e-6f ? widthOf(s) : s.width * std::fabs((x[1] - x[0]) * uy - (y[1] - y[0]) * ux) / along;
}
/** O mais largo que o traço pode ficar em algum sítio (esticado ou em perspetiva não é igual em todo ele). */
inline float widestOf(const Stroke& s) {
    float k = s.place.scale;
    if (s.place.bent) for (const Pt& p : s.pts) k = std::max(k, s.place.growth(p.x, p.y));
    return s.width * k;
}

struct Drawing {
    int64_t id = 0;
    std::vector<Stroke> strokes;
};

// O que a camada mostra depois do seu último frame (quando a animação é mais longa do que ela).
enum Tail : int32_t { TailHold = 0, TailEmpty = 1, TailLoop = 2 };

// Como uma camada de desenho entra no tempo da animação.
// Nenhuma camada espera por outra: mexer no tempo de uma nunca muda o das restantes.
//  - Normal: começa no primeiro frame da animação.
//  - Loop: os seus frames são um ciclo que se repete a partir do primeiro frame da animação; acabadas as repetições não mostra nada.
//  - Livre: começa no frame escolhido (os vídeos importados, que têm de acertar com o som deles).
enum Timing : int32_t { TimeNormal = 0, TimeLoop = 1, TimeFree = 2 };
constexpr int32_t kMostRepeats = 99, kMostStart = 99999;

// Cada camada tem a sua própria sequência de frames, independente das outras: acrescentar um frame numa camada não toca nas
// restantes. A duração da animação é a da camada mais longa (ou a que o utilizador fixou em Doc::sceneLength).
struct Layer {
    int64_t id = 0;
    std::string name;
    int32_t kind = 0;          // 0 desenho, 1 cenário
    int32_t opacity = 100;
    bool visible = true;
    int32_t tail = TailHold;
    int32_t timing = TimeNormal;
    int32_t repeats = 1;       // do loop; 0 = até ao fim da animação
    int32_t start = 0;         // da camada livre: o frame em que começa
    bool keep = false;         // cada frame continua do desenho do anterior: o que se muda num vale daí para a frente (Editor::continueFrame)
    style::Style style;        // como se vê: mistura, máscara, quadradinhos, brilho (studio_style.hpp)
    motion::Motion move;       // para onde a camada anda (studio_motion.hpp); os keyframes são frames da animação
    bones::Rig bones;          // os ossos, que dobram os desenhos dela (studio_bones.hpp); os keyframes também
    net::Net net;              // a malha, que os dobra antes dos ossos (studio_net.hpp)
    std::vector<int32_t> binds;            // no modo Boneco: os ossos que a mexem (vazio = todos; um só = vai presa a ele)
    std::vector<int64_t> frames;           // desenho de cada frame desta camada (por índice); -1 = frame vazio
    std::vector<int64_t> drawingIds;       // desenhos da camada (podem ser partilhados por vários frames)
    std::vector<int64_t> mouths;           // numa camada que fala: o desenho de cada boca (mouth::Shape); vazio nas outras

    /** Desenho mostrado no instante [t] (índice do frame da animação), ou -1 se a camada não mostra nada. */
    int64_t drawingAt(int64_t t) const {
        const int64_t n = static_cast<int64_t>(frames.size());
        if (n == 0 || t < 0) return -1;
        if (t < n) return frames[static_cast<size_t>(t)];
        if (tail == TailHold) return frames[static_cast<size_t>(n - 1)];
        if (tail == TailLoop) return frames[static_cast<size_t>(t % n)];
        return -1;
    }
};

// Som: faixas com pedaços. O tempo é em amostras a 48 kHz.
constexpr int kSoundRate = 48000;
struct Clip {
    int64_t id = 0;
    int64_t blob = -1;                     // o ficheiro tal como veio (registo Blob)
    std::string name;
    int64_t start = 0, from = 0, length = 0;  // onde começa na animação, de que ponto do som, e quanto dura
    int64_t total = 0;                     // o som inteiro
    int64_t fadeIn = 0, fadeOut = 0;
    int32_t volume = 100;
    int32_t speed = 1000;                  // em milésimos; só no filme do Studio (não se grava aqui)
    /** Também só no filme: tudo o que se ouve num pedaço, junto, a entrar de um instante ao outro e a sair de um ao outro (iguais = não). */
    struct Swell {
        int64_t enter = 0, entered = 0, leave = 0, left = 0;
        bool any() const { return entered > enter || left > leave; }
        float at(int64_t t) const {
            float g = 1.f;
            if (entered > enter && t < entered) g = t <= enter ? 0.f : static_cast<float>(t - enter) / static_cast<float>(entered - enter);
            if (left > leave && t > leave) g *= t >= left ? 0.f : static_cast<float>(left - t) / static_cast<float>(left - leave);
            return g;
        }
    } swell;
    vocal::Recipe treat;                   // e só no filme: o tratamento da voz (studio_vocal.hpp)
};
struct Track {
    int64_t id = 0;
    std::string name;
    int32_t volume = 100;
    bool muted = false;
    std::vector<Clip> clips;               // por ordem de início, nunca uns por cima dos outros
};

/** Uma animação do projeto: o que se desenha no modo Desenho. */
struct Animation {
    int64_t number = 0;                    // a primeira do projeto é a 0; as outras têm um número só delas
    std::string title;
    std::vector<Layer> layers;             // de baixo para cima
    std::vector<Track> tracks;             // de cima para baixo
    int32_t currentFrame = 0;
    int32_t sceneLength = 0;               // 0 = automático (a camada mais longa)
    motion::Motion camera;                 // onde está o quadro do vídeo sobre a folha
    bool puppet = false;                   // modo Boneco: um esqueleto só, e cada camada é uma parte do corpo
    bones::Rig skeleton;
    static constexpr int32_t kLoose = -1;  // em Layer::binds: a camada não segue o esqueleto

    /** Os ossos que mexem a camada: os do boneco, ou os dela. */
    const bones::Rig& rigOf(const Layer& l) const { return puppet && l.kind == 0 ? skeleton : l.bones; }
    /** Como os ossos dobram a camada no frame [t]; vazio = em repouso. */
    bones::Ref skinOf(const Layer& l, float t, bool still = false) const {
        const net::Ref bent = net::bentAt(l.net, t);
        static const bones::Rig none;
        if (!puppet || l.kind != 0) return bones::skinAt(l.bones, t, still, {}, bent);
        return !l.binds.empty() && l.binds.front() == kLoose ? bones::skinAt(none, t, still, {}, bent) : bones::skinAt(skeleton, t, still, l.binds, bent);
    }

    // ---------- o tempo de cada camada: é daqui que o ecrã, a reprodução, as miniaturas e a exportação sabem o que se vê ----------

    static bool loops(const Layer& l) { return l.kind == 0 && l.timing == TimeLoop && !l.frames.empty(); }
    /** O frame da animação em que a camada começa: o primeiro, a não ser numa camada livre. */
    static int64_t startOf(const Layer& l) { return l.kind == 0 && l.timing == TimeFree ? l.start : 0; }
    /** O frame da animação [t] visto de dentro da camada (num loop, o frame do ciclo); -1 = a camada ainda não começou, ou o loop já acabou. */
    int64_t localOf(const Layer& l, int64_t t) const {
        if (t < 0) return -1;
        if (!loops(l)) return std::max<int64_t>(-1, t - startOf(l));
        const int64_t n = static_cast<int64_t>(l.frames.size());
        return l.repeats == 0 || t < l.repeats * n ? t % n : -1;
    }
    /** Em que repetição do ciclo se está (0 = os frames originais). */
    static int64_t roundOf(const Layer& l, int64_t t) { return loops(l) ? t / static_cast<int64_t>(l.frames.size()) : 0; }
    /** O desenho que a camada mostra no frame [t] da animação; -1 = nenhum. */
    int64_t drawingAt(const Layer& l, int64_t t) const { return l.drawingAt(localOf(l, t)); }

    /** Quanto se vê a camada no frame [t], de 0 a 100: 0 = não se vê. */
    static int opacityAt(const Layer& l, int64_t t) {
        if (!l.visible) return 0;
        const int own = std::max(0, std::min(100, static_cast<int>(l.opacity)));
        return l.move.empty() ? own : static_cast<int>(std::lround(static_cast<float>(own) * motion::at(l.move, static_cast<float>(t)).alpha));
    }

    /** Número de frames da animação: até ao último de qualquer camada, ou ao último keyframe. */
    int32_t length() const {
        int64_t n = std::max<int64_t>({static_cast<int64_t>(sceneLength), motion::length(camera), puppet ? bones::length(skeleton) : 0});
        for (const Layer& l : layers) n = std::max({n, motion::length(l.move), bones::length(l.bones), net::length(l.net), loops(l) ? std::max(1, l.repeats) * static_cast<int64_t>(l.frames.size()) : startOf(l) + static_cast<int64_t>(l.frames.size())});
        return static_cast<int32_t>(std::max<int64_t>(n, 1));
    }
};

/**
 * O projeto: a animação que está aberta (é ela própria), as outras à espera, e o filme que as junta. A folha, os frames por segundo e os
 * desenhos são de todos: um desenho encontra-se pelo id sem se saber de que animação é.
 */
struct Doc : Animation {
    std::map<std::string, std::string> meta;
    std::map<int64_t, Drawing> drawings;   // por id (ids únicos no projeto)
    int64_t nextId = 1;
    std::vector<Animation> parked;
    std::vector<uint8_t> film;             // o filme do modo Studio, tal como se grava (studio_film.hpp); vazio = ainda não há
    std::vector<int64_t> filmBlobs;        // os ficheiros guardados de que ele precisa

    const Animation* animation(int64_t n) const {
        if (n == number) return this;
        for (const Animation& a : parked) if (a.number == n) return &a;
        return nullptr;
    }
    /** Passa a estar aberta a animação [n]; a que estava fica à espera, tal como está. */
    bool swapTo(int64_t n) {
        if (n == number) return true;
        for (Animation& a : parked) if (a.number == n) { std::swap(static_cast<Animation&>(*this), a); return true; }
        return false;
    }
    template <class Each> void every(Each&& each) const { each(static_cast<const Animation&>(*this)); for (const Animation& a : parked) each(a); }
};

// ---------- codificação de bytes ----------

class Out {
public:
    std::vector<uint8_t> b;
    void u8(uint8_t v) { b.push_back(v); }
    void u32(uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back(static_cast<uint8_t>(v >> (8 * i))); }
    void i32(int32_t v) { u32(static_cast<uint32_t>(v)); }
    void i64(int64_t v) { const uint64_t u = static_cast<uint64_t>(v); for (int i = 0; i < 8; ++i) b.push_back(static_cast<uint8_t>(u >> (8 * i))); }
    void f32(float v) { uint32_t u; std::memcpy(&u, &v, 4); u32(u); }
    void str(const std::string& s) { u32(static_cast<uint32_t>(s.size())); b.insert(b.end(), s.begin(), s.end()); }
};

class In {
public:
    In(const uint8_t* p, size_t n) : p_(p), n_(n) {}
    bool ok() const { return ok_; }
    size_t left() const { return ok_ ? n_ - at_ : 0; }
    uint8_t u8() { return need(1) ? p_[at_++] : 0; }
    uint32_t u32() { if (!need(4)) return 0; uint32_t v = 0; for (int i = 3; i >= 0; --i) v = (v << 8) | p_[at_ + i]; at_ += 4; return v; }
    int32_t i32() { return static_cast<int32_t>(u32()); }
    int64_t i64() { if (!need(8)) return 0; uint64_t v = 0; for (int i = 7; i >= 0; --i) v = (v << 8) | p_[at_ + i]; at_ += 8; return static_cast<int64_t>(v); }
    float f32() { const uint32_t u = u32(); float v; std::memcpy(&v, &u, 4); return v; }
    std::string str() {
        const uint32_t n = u32();
        if (!need(n)) return {};
        std::string s(reinterpret_cast<const char*>(p_ + at_), n);
        at_ += n;
        return s;
    }
    /** Número de elementos declarado, recusado se não couber nos bytes que restam (cada um ocupa pelo menos [minBytes]). */
    uint32_t count(size_t minBytes) {
        const uint32_t n = u32();
        if (!ok_) return 0;
        if (minBytes > 0 && static_cast<uint64_t>(n) * minBytes > left()) { ok_ = false; return 0; }
        return n;
    }

private:
    bool need(size_t n) {
        if (!ok_ || n_ - at_ < n) { ok_ = false; return false; }
        return true;
    }
    const uint8_t* p_;
    size_t n_, at_ = 0;
    bool ok_ = true;
};

// ---------- registos ----------

inline std::vector<uint8_t> encodeMeta(const Doc& d) {
    Out o;
    o.u32(static_cast<uint32_t>(d.meta.size()));
    for (const auto& kv : d.meta) { o.str(kv.first); o.str(kv.second); }
    return o.b;
}
inline bool decodeMeta(const std::vector<uint8_t>& v, Doc* d) {
    In in(v.data(), v.size());
    const uint32_t n = in.count(8);
    d->meta.clear();
    for (uint32_t i = 0; i < n && in.ok(); ++i) { std::string k = in.str(); std::string val = in.str(); d->meta[k] = val; }
    return in.ok();
}

inline std::vector<uint8_t> encodeFrames(const Animation& d, int64_t nextId) {
    Out o;
    o.i32(d.currentFrame);
    o.i64(nextId);
    o.i32(d.sceneLength);
    o.u32(static_cast<uint32_t>(d.layers.size()));  // ordem da pilha de camadas, de baixo para cima
    for (const Layer& l : d.layers) o.i64(l.id);
    return o.b;
}
inline bool decodeFrames(const std::vector<uint8_t>& v, Animation* d, int64_t* nextId, std::vector<int64_t>* layerOrder) {
    In in(v.data(), v.size());
    d->currentFrame = in.i32();
    *nextId = in.i64();
    d->sceneLength = in.i32();
    const uint32_t nl = in.count(8);
    layerOrder->clear();
    for (uint32_t i = 0; i < nl && in.ok(); ++i) layerOrder->push_back(in.i64());
    return in.ok();
}

inline std::vector<uint8_t> encodeSound(const Animation& d) {
    Out o;
    o.u32(1);  // versão
    o.u32(static_cast<uint32_t>(d.tracks.size()));
    for (const Track& t : d.tracks) {
        o.i64(t.id); o.str(t.name); o.i32(t.volume); o.u8(t.muted ? 1 : 0);
        o.u32(static_cast<uint32_t>(t.clips.size()));
        for (const Clip& c : t.clips) {
            o.i64(c.id); o.i64(c.blob); o.str(c.name);
            for (const int64_t v : {c.start, c.from, c.length, c.total, c.fadeIn, c.fadeOut}) o.i64(v);
            o.i32(c.volume);
        }
    }
    return o.b;
}
inline bool decodeSound(const std::vector<uint8_t>& v, Animation* d) {
    In in(v.data(), v.size());
    if (in.u32() != 1) return false;
    std::vector<Track> all(in.count(21));
    for (Track& t : all) {
        t.id = in.i64(); t.name = in.str(); t.volume = in.i32(); t.muted = in.u8() != 0;
        t.clips.resize(in.count(72));
        for (Clip& c : t.clips) {
            c.id = in.i64(); c.blob = in.i64(); c.name = in.str();
            for (int64_t* p : {&c.start, &c.from, &c.length, &c.total, &c.fadeIn, &c.fadeOut}) *p = in.i64();
            c.volume = in.i32();
            constexpr int64_t kMost = int64_t{1} << 40;
            for (const int64_t p : {c.start, c.from, c.length, c.total, c.fadeIn, c.fadeOut}) if (p < 0 || p > kMost) return false;
        }
    }
    if (!in.ok()) return false;
    d->tracks = std::move(all);
    return true;
}
constexpr uint64_t kSoundKey = 1;          // o registo Extra das faixas
/** Os registos de dados (preenchimentos, imagens, sons) que o documento usa. */
inline void blobsOf(const std::vector<Track>& tracks, std::set<uint64_t>* used) {
    for (const Track& t : tracks) for (const Clip& c : t.clips) if (c.blob >= 0) used->insert(static_cast<uint64_t>(c.blob));
}
inline void blobsOf(const Doc& d, std::set<uint64_t>* used) {
    for (const auto& kv : d.drawings)
        for (const Stroke& s : kv.second.strokes)
            for (const int64_t b : {s.fillBlob, s.imageBlob}) if (b >= 0) used->insert(static_cast<uint64_t>(b));
    d.every([&](const Animation& a) { blobsOf(a.tracks, used); });
    for (const int64_t b : d.filmBlobs) if (b >= 0) used->insert(static_cast<uint64_t>(b));
}

constexpr uint32_t kTimeMagic = 0x454D4954u;   // "TIME"
constexpr uint32_t kStyleMagic = 0x4C4F4F4Bu;  // "LOOK"
constexpr uint32_t kKeepMagic = 0x5045454Bu;   // "KEEP"
constexpr uint32_t kMoveMagic = 0x45564F4Du;   // "MOVE"
constexpr uint32_t kBonesMagic = 0x454E4F42u;  // "BONE"
constexpr uint32_t kJointMagic = 0x544E494Au;  // "JINT": o que os ossos têm além do lugar e do movimento
constexpr uint32_t kBindMagic = 0x444E4942u;   // "BIND": que ossos do boneco mexem a camada
constexpr uint32_t kMouthMagic = 0x5350494Cu;  // "LIPS"

inline void writeMotion(Out& o, const motion::Motion& m) {
    o.f32(m.px); o.f32(m.py);
    o.u32(static_cast<uint32_t>(m.keys.size()));
    for (const motion::Key& k : m.keys) {
        o.i32(k.at); o.i32(k.ease);
        for (const float v : {k.pose.dx, k.pose.dy, k.pose.scale, k.pose.angle, k.pose.alpha}) o.f32(v);
    }
}
inline motion::Motion readMotion(In& in) {
    motion::Motion m;
    m.px = in.f32(); m.py = in.f32();
    m.keys.resize(in.count(28));
    for (motion::Key& k : m.keys) {
        k.at = in.i32(); k.ease = in.i32();
        for (float* v : {&k.pose.dx, &k.pose.dy, &k.pose.scale, &k.pose.angle, &k.pose.alpha}) *v = in.f32();
    }
    motion::tidy(m);
    return m;
}
inline void writeBones(Out& o, const bones::Rig& r) {
    o.u32(static_cast<uint32_t>(r.size()));
    for (const bones::Bone& b : r) {
        o.i32(b.id); o.i32(b.parent);
        for (const float v : {b.x0, b.y0, b.x1, b.y1}) o.f32(v);
        writeMotion(o, b.move);
    }
}
inline bones::Rig readBones(In& in) {
    bones::Rig r(in.count(36));
    for (bones::Bone& b : r) {
        b.id = in.i32(); b.parent = in.i32();
        for (float* v : {&b.x0, &b.y0, &b.x1, &b.y1}) *v = in.f32();
        b.move = readMotion(in);
    }
    if (!in.ok()) return {};
    bones::tidy(r);
    return r;
}
constexpr uint32_t kNetMagic = 0x5754454Eu;    // "NETW": a malha
inline void writeNet(Out& o, const net::Net& n) {
    o.i32(n.kind);
    if (n.web) {                       // os pontos soltos; os triângulos fazem-se deles
        o.i32(n.many); o.u32(static_cast<uint32_t>(n.cuts.size()));
        for (const auto& [a, b] : n.cuts) { o.i32(a); o.i32(b); }
        o.u32(static_cast<uint32_t>(n.web->pts.size()));
        for (const float v : n.web->pts) o.f32(v);
    }
    o.i32(n.cols); o.i32(n.rows);
    for (const float v : {n.x0, n.y0, n.x1, n.y1}) o.f32(v);
    o.u32(static_cast<uint32_t>(n.held.size()));
    for (const uint8_t v : n.held) o.u8(v);
    o.u32(static_cast<uint32_t>(n.keys.size()));
    for (const net::Shape& k : n.keys) { o.i32(k.at); o.i32(k.ease); o.u32(static_cast<uint32_t>(k.d.size())); for (const float v : k.d) o.f32(v); }
}
inline net::Net readNet(In& in) {
    net::Net n;
    n.kind = in.i32();
    if (n.kind != net::Grid) {
        n.many = in.i32();
        n.cuts.resize(in.count(8));
        for (auto& [a, b] : n.cuts) { a = in.i32(); b = in.i32(); }
        std::vector<float> p(in.count(4));
        for (float& v : p) v = in.f32();
        const bool sane = p.size() % 2 == 0 && p.size() <= net::kMostPoints * 2 && std::all_of(p.begin(), p.end(), [](float v) { return std::isfinite(v) && std::fabs(v) < net::kFarthest; });
        n.web = net::weave(sane ? std::move(p) : std::vector<float>{});
    }
    n.cols = in.i32(); n.rows = in.i32();
    for (float* v : {&n.x0, &n.y0, &n.x1, &n.y1}) *v = in.f32();
    n.held.resize(in.count(1));
    for (uint8_t& v : n.held) v = in.u8() ? 1 : 0;
    n.keys.resize(in.count(12));
    for (net::Shape& k : n.keys) { k.at = in.i32(); k.ease = in.i32(); k.d.resize(in.count(4)); for (float& v : k.d) v = in.f32(); }
    net::tidy(n);
    return n;
}
inline void writeJoints(Out& o, const bones::Rig& r) {
    o.u32(static_cast<uint32_t>(r.size()));
    for (const bones::Bone& b : r) {
        o.i32((b.limited ? 1 : 0) | (b.elastic ? 2 : 0));
        for (const float v : {b.low, b.high, b.grip, b.spring}) o.f32(v);
        writeMotion(o, b.goal);
    }
}
inline void readJoints(In& in, bones::Rig& r) {
    const size_t n = in.count(32);
    for (size_t i = 0; i < n && in.ok(); ++i) {
        bones::Bone b;
        const int32_t is = in.i32();
        for (float* v : {&b.low, &b.high, &b.grip, &b.spring}) *v = in.f32();
        b.goal = readMotion(in);
        if (n != r.size()) continue;
        r[i].limited = is & 1; r[i].elastic = is & 2;
        r[i].low = b.low; r[i].high = b.high; r[i].grip = b.grip; r[i].spring = b.spring;
        r[i].goal = std::move(b.goal);
    }
    bones::tidy(r);
}
constexpr uint64_t kPuppetKey = 4;         // o registo Extra do modo Boneco
inline std::vector<uint8_t> encodePuppet(const Animation& d) {
    Out o;
    o.u32(1);  // versão
    o.u8(d.puppet ? 1 : 0);
    writeBones(o, d.skeleton);
    writeJoints(o, d.skeleton);
    return o.b;
}
inline bool decodePuppet(const std::vector<uint8_t>& v, Animation* d) {
    In in(v.data(), v.size());
    if (in.u32() != 1) return false;
    const bool puppet = in.u8() != 0;
    bones::Rig r = readBones(in);
    readJoints(in, r);
    if (in.ok()) { d->puppet = puppet; d->skeleton = std::move(r); }
    return in.ok();
}
constexpr uint64_t kCameraKey = 2;         // o registo Extra da câmara
inline std::vector<uint8_t> encodeCamera(const Animation& d) {
    Out o;
    o.u32(1);  // versão
    writeMotion(o, d.camera);
    return o.b;
}
inline bool decodeCamera(const std::vector<uint8_t>& v, Animation* d) {
    In in(v.data(), v.size());
    if (in.u32() != 1) return false;
    motion::Motion m = readMotion(in);
    if (in.ok()) d->camera = std::move(m);
    return in.ok();
}

inline std::vector<uint8_t> encodeLayer(const Layer& l) {
    Out o;
    o.i64(l.id);
    o.str(l.name);
    o.i32(l.kind);
    o.i32(l.opacity);
    o.u8(l.visible ? 1 : 0);
    o.i32(l.tail);
    o.u32(static_cast<uint32_t>(l.frames.size()));
    for (int64_t f : l.frames) o.i64(f);
    o.u32(static_cast<uint32_t>(l.drawingIds.size()));
    for (int64_t id : l.drawingIds) o.i64(id);
    // Blocos opcionais: numa camada normal e parada não se escreve nada, e o registo fica igual ao de sempre.
    if (l.timing != TimeNormal || l.repeats != 1 || l.start != 0) { o.u32(kTimeMagic); o.i32(l.timing); o.i32(l.repeats); o.i32(l.start); }
    if (!l.move.empty()) { o.u32(kMoveMagic); writeMotion(o, l.move); }
    if (!l.bones.empty()) { o.u32(kBonesMagic); writeBones(o, l.bones); }
    if (std::any_of(l.bones.begin(), l.bones.end(), [](const bones::Bone& b) { return !b.plain(); })) { o.u32(kJointMagic); writeJoints(o, l.bones); }
    if (!l.net.empty()) { o.u32(kNetMagic); writeNet(o, l.net); }
    if (!l.binds.empty()) { o.u32(kBindMagic); o.i32(1); o.u32(static_cast<uint32_t>(l.binds.size())); for (const int32_t id : l.binds) o.i32(id); }
    if (l.mouths.size() > 1) { o.u32(kMouthMagic); o.u32(static_cast<uint32_t>(l.mouths.size())); for (const int64_t id : l.mouths) o.i64(id); }
    if (const style::Style& s = l.style; s != style::Style{}) {
        o.u32(kStyleMagic); o.i32(s.mode); o.u8(static_cast<uint8_t>((s.lock ? 1 : 0) | (s.clip ? 2 : 0) | (s.glow ? 4 : 0)));
        o.i32(s.pixel); o.i32(s.size); o.i32(s.solid); o.i32(s.alpha); o.u32(s.color);
    }
    if (l.keep) { o.u32(kKeepMagic); o.i32(1); o.i64(0); }  // um bloco tem pelo menos 16 bytes
    return o.b;
}
inline bool decodeLayer(const std::vector<uint8_t>& v, Layer* l) {
    In in(v.data(), v.size());
    l->id = in.i64();
    l->name = in.str();
    l->kind = in.i32();
    l->opacity = in.i32();
    l->visible = in.u8() != 0;
    l->tail = in.i32();
    uint32_t n = in.count(8);
    l->frames.clear();
    for (uint32_t i = 0; i < n && in.ok(); ++i) l->frames.push_back(in.i64());
    n = in.count(8);
    l->drawingIds.clear();
    for (uint32_t i = 0; i < n && in.ok(); ++i) l->drawingIds.push_back(in.i64());
    l->timing = TimeNormal; l->repeats = 1; l->start = 0; l->keep = false;
    l->move = {};
    l->bones = {};
    l->net = {};
    l->binds.clear();
    l->mouths.clear();
    l->style = {};
    while (in.ok() && in.left() >= 16) {
        const uint32_t magic = in.u32();
        if (magic == kTimeMagic) {
            const int32_t timing = in.i32();
            l->timing = timing == TimeLoop || timing == TimeFree ? timing : TimeNormal;
            l->repeats = std::max(0, std::min(kMostRepeats, in.i32()));
            l->start = std::max(0, std::min(kMostStart, in.i32()));
        } else if (magic == kMoveMagic) l->move = readMotion(in);
        else if (magic == kBonesMagic) l->bones = readBones(in);
        else if (magic == kJointMagic) readJoints(in, l->bones);
        else if (magic == kNetMagic) l->net = readNet(in);
        else if (magic == kBindMagic) { in.i32(); const uint32_t many = in.count(4); for (uint32_t i = 0; i < many && in.ok(); ++i) l->binds.push_back(in.i32()); }
        else if (magic == kMouthMagic) { const uint32_t many = in.count(8); for (uint32_t i = 0; i < many && in.ok(); ++i) l->mouths.push_back(in.i64()); }
        else if (magic == kKeepMagic) { l->keep = in.i32() != 0; in.i64(); }
        else if (magic == kStyleMagic) {
            style::Style s;
            s.mode = in.i32();
            const int flags = in.u8();
            s.lock = flags & 1; s.clip = flags & 2; s.glow = flags & 4;
            s.pixel = in.i32(); s.size = in.i32(); s.solid = in.i32(); s.alpha = in.i32(); s.color = in.u32();
            if (in.ok()) l->style = style::tidy(s);
        } else break;  // de uma versão mais nova
    }
    return in.ok();
}

constexpr uint32_t kSeedMagic = 0x53454544u;   // "SEED"
constexpr uint32_t kPlaceMagic = 0x504C4143u;  // "PLAC"
constexpr uint32_t kSetMagic = 0x53455453u;    // "SETS"
constexpr uint32_t kCutMagic = 0x43555453u;    // "CUTS"
constexpr uint32_t kTuneMagic = 0x54554E45u;   // "TUNE"
constexpr uint32_t kBendMagic = 0x42454E44u;   // "BEND"

inline std::vector<uint8_t> encodeDrawing(const Drawing& d) {
    Out o;
    o.i64(d.id);
    o.u32(static_cast<uint32_t>(d.strokes.size()));
    for (const Stroke& s : d.strokes) {
        o.u32(s.color);
        o.f32(s.width); o.f32(s.taper); o.f32(s.hardness);
        o.u8(s.erase ? 1 : 0);
        o.i32(s.mode);
        o.str(s.brush);
        o.i64(s.fillBlob);
        o.i64(s.imageBlob);
        o.u32(static_cast<uint32_t>(s.pts.size()));
        for (const Pt& p : s.pts) { o.f32(p.x); o.f32(p.y); o.f32(p.p); o.f32(p.t); }
    }
    // Bloco opcional: sementes fixadas. Quem não o conhece (versões antigas) ignora os bytes a mais.
    uint32_t nseed = 0;
    for (const Stroke& s : d.strokes) if (s.hasSeed) ++nseed;
    if (nseed > 0) {
        o.u32(kSeedMagic);
        o.u32(nseed);
        for (size_t i = 0; i < d.strokes.size(); ++i)
            if (d.strokes[i].hasSeed) { o.u32(static_cast<uint32_t>(i)); o.i32(d.strokes[i].seed); }
    }
    // Outro: o lugar do que se mexeu com o laço.
    uint32_t moved = 0;
    for (const Stroke& s : d.strokes) if (!s.place.identity()) ++moved;
    if (moved > 0) {
        o.u32(kPlaceMagic);
        o.u32(moved);
        for (size_t i = 0; i < d.strokes.size(); ++i) {
            const Xform& p = d.strokes[i].place;
            if (p.identity()) continue;
            o.u32(static_cast<uint32_t>(i));
            o.f32(p.scale); o.f32(p.angle); o.f32(p.ox); o.f32(p.oy);
            o.u8(p.flip ? 1 : 0);
        }
    }
    // O que está esticado ou em perspetiva, por cima do lugar.
    uint32_t bent = 0;
    for (const Stroke& s : d.strokes) if (s.place.bent) ++bent;
    if (bent > 0) {
        o.u32(kBendMagic);
        o.u32(bent);
        for (size_t i = 0; i < d.strokes.size(); ++i) {
            if (!d.strokes[i].place.bent) continue;
            o.u32(static_cast<uint32_t>(i));
            for (const float v : d.strokes[i].place.bend.m) o.f32(v);
        }
    }
    // A afinação do pincel: cada uma escrita uma vez, e depois quem a usa.
    std::map<const tune::Tune*, uint32_t> tuned;
    std::vector<const tune::Tune*> tunes;
    uint32_t users = 0;
    for (const Stroke& s : d.strokes)
        if (s.tune) { ++users; if (tuned.emplace(s.tune.get(), static_cast<uint32_t>(tunes.size())).second) tunes.push_back(s.tune.get()); }
    if (users > 0) {
        o.u32(kTuneMagic);
        o.u32(static_cast<uint32_t>(tunes.size()));
        for (const tune::Tune* t : tunes) { o.u32(tune::kCount); for (const float v : t->v) o.f32(v); }
        o.u32(users);
        for (size_t i = 0; i < d.strokes.size(); ++i)
            if (d.strokes[i].tune) { o.u32(static_cast<uint32_t>(i)); o.u32(tuned[d.strokes[i].tune.get()]); }
    }
    // E os conjuntos.
    uint32_t grouped = 0;
    for (const Stroke& s : d.strokes) if (s.set) ++grouped;
    if (grouped > 0) {
        o.u32(kSetMagic);
        o.u32(grouped);
        for (size_t i = 0; i < d.strokes.size(); ++i)
            if (d.strokes[i].set) { o.u32(static_cast<uint32_t>(i)); o.u32(d.strokes[i].set); }
    }
    // Os recortes: cada um escrito uma vez, e depois quem os usa.
    std::map<const Cut*, uint32_t> number;
    std::vector<const Cut*> cuts;
    uint32_t trimmed = 0;
    for (const Stroke& s : d.strokes) {
        trimmed += !s.cuts.empty();
        for (const auto& c : s.cuts) if (number.emplace(c.get(), static_cast<uint32_t>(cuts.size())).second) cuts.push_back(c.get());
    }
    if (trimmed > 0) {
        o.u32(kCutMagic);
        o.u32(static_cast<uint32_t>(cuts.size()));
        for (const Cut* c : cuts) {
            o.u8(c->keep ? 1 : 0);
            o.u8(c->area.all ? 1 : 0);
            o.u32(static_cast<uint32_t>(c->area.loops.size()));
            for (const Loop& l : c->area.loops) {
                o.u8(l.off ? 1 : 0);
                o.u32(static_cast<uint32_t>(l.xy.size() / 2));
                for (size_t k = 0; k < l.xy.size() / 2 * 2; ++k) o.f32(l.xy[k]);
            }
        }
        o.u32(trimmed);
        for (size_t i = 0; i < d.strokes.size(); ++i) {
            if (d.strokes[i].cuts.empty()) continue;
            o.u32(static_cast<uint32_t>(i));
            o.u32(static_cast<uint32_t>(d.strokes[i].cuts.size()));
            for (const auto& c : d.strokes[i].cuts) o.u32(number[c.get()]);
        }
    }
    return o.b;
}
inline bool decodeDrawing(const std::vector<uint8_t>& v, Drawing* d) {
    In in(v.data(), v.size());
    d->id = in.i64();
    const uint32_t ns = in.count(45);
    d->strokes.clear();
    for (uint32_t i = 0; i < ns && in.ok(); ++i) {
        Stroke s;
        s.color = in.u32();
        s.width = in.f32(); s.taper = in.f32(); s.hardness = in.f32();
        s.erase = in.u8() != 0;
        s.mode = in.i32();
        s.brush = in.str();
        s.fillBlob = in.i64();
        s.imageBlob = in.i64();
        const uint32_t np = in.count(16);
        s.pts.reserve(np);
        for (uint32_t k = 0; k < np && in.ok(); ++k) { Pt p; p.x = in.f32(); p.y = in.f32(); p.p = in.f32(); p.t = in.f32(); s.pts.push_back(p); }
        d->strokes.push_back(std::move(s));
    }
    while (in.ok() && in.left() >= 8) {
        const uint32_t block = in.u32();
        if (block == kSeedMagic) {
            const uint32_t nseed = in.count(8);
            for (uint32_t i = 0; i < nseed && in.ok(); ++i) {
                const uint32_t idx = in.u32();
                const int32_t seed = in.i32();
                if (in.ok() && idx < d->strokes.size()) { d->strokes[idx].hasSeed = true; d->strokes[idx].seed = seed; }
            }
        } else if (block == kPlaceMagic) {
            const uint32_t moved = in.count(21);
            for (uint32_t i = 0; i < moved && in.ok(); ++i) {
                const uint32_t idx = in.u32();
                Xform p;
                p.scale = in.f32(); p.angle = in.f32(); p.ox = in.f32(); p.oy = in.f32();
                p.flip = in.u8() != 0;
                const bool sane = std::isfinite(p.scale) && std::isfinite(p.angle) && std::isfinite(p.ox) && std::isfinite(p.oy) && p.scale > 0.f;
                if (in.ok() && sane && idx < d->strokes.size()) d->strokes[idx].place = p;
            }
        } else if (block == kBendMagic) {
            const uint32_t bent = in.count(40);
            for (uint32_t i = 0; i < bent && in.ok(); ++i) {
                const uint32_t idx = in.u32();
                Bend b;
                bool sane = true;
                for (float& v : b.m) { v = in.f32(); sane = sane && std::isfinite(v); }
                if (in.ok() && sane && idx < d->strokes.size()) { d->strokes[idx].place.bend = b; d->strokes[idx].place.bent = true; }
            }
        } else if (block == kTuneMagic) {
            std::vector<tune::Ref> tunes;
            const uint32_t n = in.count(4);
            for (uint32_t i = 0; i < n && in.ok(); ++i) {
                auto t = std::make_shared<tune::Tune>();
                const uint32_t fields = in.count(4);  // uma versão mais nova pode ter mais: os que não se conhecem saltam-se
                for (uint32_t k = 0; k < fields && in.ok(); ++k) t->set(static_cast<int>(k), in.f32());
                tunes.push_back(std::move(t));
            }
            const uint32_t users = in.count(8);
            for (uint32_t i = 0; i < users && in.ok(); ++i) {
                const uint32_t idx = in.u32(), which = in.u32();
                if (in.ok() && idx < d->strokes.size() && which < tunes.size()) d->strokes[idx].tune = tunes[which];
            }
        } else if (block == kSetMagic) {
            const uint32_t grouped = in.count(8);
            for (uint32_t i = 0; i < grouped && in.ok(); ++i) {
                const uint32_t idx = in.u32(), set = in.u32();
                if (in.ok() && idx < d->strokes.size()) d->strokes[idx].set = set;
            }
        } else if (block == kCutMagic) {
            std::vector<std::shared_ptr<const Cut>> cuts;
            const uint32_t n = in.count(6);
            for (uint32_t i = 0; i < n && in.ok(); ++i) {
                auto c = std::make_shared<Cut>();
                c->keep = in.u8() != 0;
                c->area.all = in.u8() != 0;
                const uint32_t loops = in.count(5);
                for (uint32_t k = 0; k < loops && in.ok(); ++k) {
                    Loop l;
                    l.off = in.u8() != 0;
                    const uint32_t points = in.count(8);
                    l.xy.reserve(2 * static_cast<size_t>(points));
                    for (uint32_t q = 0; q < 2 * points && in.ok(); ++q) { const float v = in.f32(); l.xy.push_back(std::isfinite(v) ? v : 0.f); }
                    c->area.loops.push_back(std::move(l));
                }
                cuts.push_back(std::move(c));
            }
            const uint32_t trimmed = in.count(8);
            for (uint32_t i = 0; i < trimmed && in.ok(); ++i) {
                const uint32_t idx = in.u32(), used = in.count(4);
                for (uint32_t k = 0; k < used && in.ok(); ++k) {
                    const uint32_t c = in.u32();
                    if (in.ok() && idx < d->strokes.size() && c < cuts.size()) d->strokes[idx].cuts.push_back(cuts[c]);
                }
            }
        } else break;  // de uma versão mais nova
    }
    return in.ok();
}

constexpr uint64_t kFilmKey = 3;           // o registo Extra com a lista das animações e o filme
/** A chave do som ou da câmara da animação [number] (os números das outras animações são sempre 1 ou mais). */
inline uint64_t extraKey(int64_t number, uint64_t kind) { return static_cast<uint64_t>(number) << 4 | kind; }

inline std::vector<uint8_t> encodeFilm(const Doc& d) {
    Out o;
    o.u32(1);  // versão
    o.i64(d.number);  // a que está aberta
    std::vector<const Animation*> all;
    d.every([&](const Animation& a) { all.push_back(&a); });
    std::sort(all.begin(), all.end(), [](const Animation* a, const Animation* b) { return a->number < b->number; });
    o.u32(static_cast<uint32_t>(all.size()));
    for (const Animation* a : all) { o.i64(a->number); o.str(a->title); }
    o.str(std::string(d.film.begin(), d.film.end()));
    o.u32(static_cast<uint32_t>(d.filmBlobs.size()));
    for (const int64_t b : d.filmBlobs) o.i64(b);
    return o.b;
}
struct Titles { int64_t open = 0; std::map<int64_t, std::string> of; };
inline bool decodeFilm(const std::vector<uint8_t>& v, Doc* d, Titles* t) {
    In in(v.data(), v.size());
    if (in.u32() != 1) return false;
    Titles r;
    r.open = in.i64();
    const uint32_t n = in.count(12);
    for (uint32_t i = 0; i < n && in.ok(); ++i) { const int64_t id = in.i64(); r.of[id] = in.str(); }
    const std::string film = in.str();
    std::vector<int64_t> blobs(in.count(8));
    for (int64_t& b : blobs) b = in.i64();
    if (!in.ok()) return false;
    *t = std::move(r);
    d->film.assign(film.begin(), film.end());
    d->filmBlobs = std::move(blobs);
    return true;
}

/** Lê uma animação. [get] traz um registo (false = não há), [layer] uma camada; o que falhar soma-se em [bad]. false = não tem a cena. */
template <class Get, class GetLayer> bool readAnimation(const Get& get, const GetLayer& layer, int64_t number, Animation* a, int64_t* nextId, int* bad) {
    std::vector<uint8_t> v;
    std::vector<int64_t> order;
    a->number = number;
    if (get(pfile::Extra, extraKey(number, kSoundKey), &v) && !decodeSound(v, a)) ++*bad;
    if (get(pfile::Extra, extraKey(number, kCameraKey), &v) && !decodeCamera(v, a)) ++*bad;
    if (get(pfile::Extra, extraKey(number, kPuppetKey), &v) && !decodePuppet(v, a)) ++*bad;
    if (!get(pfile::Frames, static_cast<uint64_t>(number), &v) || !decodeFrames(v, a, nextId, &order)) return false;
    for (const int64_t id : order) { Layer l; if (layer(id, &l)) a->layers.push_back(std::move(l)); else ++*bad; }
    return true;
}
/** Lê as outras animações ([numbers]: as que o ficheiro tem) e o filme, e abre a que estava aberta. A primeira já está em [d]. */
template <class Get, class GetLayer> void readOthers(const Get& get, const GetLayer& layer, const std::vector<uint64_t>& numbers, Doc* d, int* bad) {
    std::vector<uint8_t> v;
    Titles names;
    if (get(pfile::Extra, kFilmKey, &v) && !decodeFilm(v, d, &names)) ++*bad;
    for (const uint64_t k : numbers) {
        if (k == 0) continue;
        Animation a;
        int64_t next = 0;
        if (!readAnimation(get, layer, static_cast<int64_t>(k), &a, &next, bad)) { ++*bad; continue; }
        d->nextId = std::max(d->nextId, next);
        const auto t = names.of.find(a.number);
        a.title = t != names.of.end() ? t->second : "Animação";
        d->parked.push_back(std::move(a));
    }
    for (const auto& kv : names.of) if (kv.first != 0 && !d->animation(kv.first)) ++*bad;
    if (const auto t = names.of.find(0); t != names.of.end()) d->title = t->second;
    d->swapTo(names.open);
}

/** Todos os registos do documento, numa só sequência de bytes (para comparar documentos). */
inline std::vector<uint8_t> canonical(const Doc& d) {
    std::vector<uint8_t> all = encodeMeta(d);
    auto add = [&](const std::vector<uint8_t>& v) { all.insert(all.end(), v.begin(), v.end()); };
    std::vector<const Animation*> anims;
    d.every([&](const Animation& a) { anims.push_back(&a); });
    std::sort(anims.begin(), anims.end(), [](const Animation* a, const Animation* b) { return a->number < b->number; });
    for (const Animation* a : anims) {
        add(encodeFrames(*a, d.nextId));
        if (!a->tracks.empty()) add(encodeSound(*a));
        if (!a->camera.empty()) add(encodeCamera(*a));
        if (a->puppet) add(encodePuppet(*a));
        for (const Layer& l : a->layers) add(encodeLayer(l));
    }
    if (d.parked.size() + d.film.size() > 0) add(encodeFilm(d));
    for (const auto& kv : d.drawings) add(encodeDrawing(kv.second));
    return all;
}

// ---------- gravação incremental ----------

struct SaveResult {
    bool ok = false;
    size_t records = 0;   // registos escritos (sem contar o commit)
    uint64_t bytes = 0;   // bytes de dados escritos
    std::string err;
};

class Saver {
public:
    /** O editor mexeu neste desenho: recodifica-o na próxima gravação. */
    void markDrawing(int64_t id) { dirty_.insert(id); }
    /** Recodifica tudo na próxima gravação (depois de um import, por exemplo). */
    void markAll() { all_ = true; }

    SaveResult save(pfile::Journal& j, const Doc& d, bool sync = true) {
        SaveResult r;
        if (!j.writable()) { r.err = "ficheiro não gravável"; return r; }
        std::map<pfile::Key, uint32_t> staged;
        auto stage = [&](uint32_t type, uint64_t key, const std::vector<uint8_t>& bytes) {
            const uint32_t c = pfile::crc32(0, bytes.data(), bytes.size());
            const pfile::Key k{type, key};
            auto it = known_.find(k);
            if (it != known_.end() && it->second == c && j.has(type, key)) return;
            j.put(type, key, bytes);
            staged[k] = c;
            ++r.records;
            r.bytes += bytes.size();
        };
        stage(pfile::Meta, 0, encodeMeta(d));
        std::set<uint64_t> layerIds, drawingIds;
        d.every([&](const Animation& a) {
            stage(pfile::Frames, static_cast<uint64_t>(a.number), encodeFrames(a, d.nextId));
            const uint64_t sound = extraKey(a.number, kSoundKey), camera = extraKey(a.number, kCameraKey), puppet = extraKey(a.number, kPuppetKey);
            if (!a.tracks.empty() || j.has(pfile::Extra, sound)) stage(pfile::Extra, sound, encodeSound(a));
            if (!a.camera.empty() || j.has(pfile::Extra, camera)) stage(pfile::Extra, camera, encodeCamera(a));
            if (a.puppet || j.has(pfile::Extra, puppet)) stage(pfile::Extra, puppet, encodePuppet(a));
            for (const Layer& l : a.layers) { layerIds.insert(static_cast<uint64_t>(l.id)); stage(pfile::LayerRec, static_cast<uint64_t>(l.id), encodeLayer(l)); }
        });
        if (d.parked.size() + d.film.size() > 0 || j.has(pfile::Extra, kFilmKey)) stage(pfile::Extra, kFilmKey, encodeFilm(d));
        for (const auto& kv : d.drawings) {
            const uint64_t id = static_cast<uint64_t>(kv.first);
            drawingIds.insert(id);
            const bool fresh = !j.has(pfile::DrawingRec, id) || known_.find(pfile::Key{pfile::DrawingRec, id}) == known_.end();
            if (all_ || fresh || dirty_.count(kv.first)) stage(pfile::DrawingRec, id, encodeDrawing(kv.second));
        }
        std::vector<pfile::Key> gone;
        for (uint64_t id : j.keys(pfile::LayerRec)) if (!layerIds.count(id)) gone.push_back(pfile::Key{pfile::LayerRec, id});
        for (uint64_t id : j.keys(pfile::DrawingRec)) if (!drawingIds.count(id)) gone.push_back(pfile::Key{pfile::DrawingRec, id});
        for (const pfile::Key& k : gone) { j.remove(k.first, k.second); ++r.records; }
        if (!j.commit(&r.err, sync)) return r;
        for (const auto& kv : staged) known_[kv.first] = kv.second;
        for (const pfile::Key& k : gone) known_.erase(k);
        dirty_.clear();
        all_ = false;
        r.ok = true;
        return r;
    }

    /** Depois de abrir um ficheiro: regista o CRC do que já está lá, para não o regravar sem mudança. */
    void adopt(const pfile::Journal& j) {
        known_.clear();
        std::vector<uint8_t> v;
        for (const auto& kv : j.index().live) {
            const uint32_t t = kv.first.first;
            if (t != pfile::Meta && t != pfile::Frames && t != pfile::LayerRec && t != pfile::DrawingRec && t != pfile::Extra) continue;
            if (j.read(t, kv.first.second, &v)) known_[kv.first] = pfile::crc32(0, v.data(), v.size());
        }
        all_ = false;
        dirty_.clear();
    }

private:
    std::map<pfile::Key, uint32_t> known_;
    std::set<int64_t> dirty_;
    bool all_ = true;
};

// ---------- leitura ----------

struct LoadReport {
    bool ok = false;
    int badRecords = 0;       // registos com CRC certo mas conteúdo ilegível (não deve acontecer)
    int missingDrawings = 0;  // desenhos referenciados por uma camada e ausentes do ficheiro
    std::string err;
};

inline LoadReport load(const pfile::Journal& j, Doc* d, Saver* saver = nullptr) {
    LoadReport r;
    *d = Doc{};
    std::vector<uint8_t> v;
    const auto get = [&](uint32_t type, uint64_t key, std::vector<uint8_t>* out) { return j.read(type, key, out); };
    const auto layer = [&](int64_t id, Layer* l) { return j.read(pfile::LayerRec, static_cast<uint64_t>(id), &v) && decodeLayer(v, l); };
    if (!readAnimation(get, layer, 0, d, &d->nextId, &r.badRecords)) { r.err = "o ficheiro não tem a cena"; return r; }
    if (j.read(pfile::Meta, 0, &v) && !decodeMeta(v, d)) ++r.badRecords;
    readOthers(get, layer, j.keys(pfile::Frames), d, &r.badRecords);
    for (uint64_t id : j.keys(pfile::DrawingRec)) {
        Drawing dr;
        if (j.read(pfile::DrawingRec, id, &v) && decodeDrawing(v, &dr)) d->drawings[dr.id] = std::move(dr); else ++r.badRecords;
    }
    d->every([&](const Animation& a) {
        for (const Layer& l : a.layers) {
            for (int64_t id : l.drawingIds) if (!d->drawings.count(id)) ++r.missingDrawings;
            for (int64_t id : l.frames) if (id >= 0 && !d->drawings.count(id)) ++r.missingDrawings;
        }
    });
    if (saver) saver->adopt(j);
    r.ok = true;
    return r;
}

}  // namespace studio::pdoc
