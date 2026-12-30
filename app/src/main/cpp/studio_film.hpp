// O motor da timeline do modo Studio: o filme, as faixas e os pedaços. Só contas, sem ecrã nem ficheiros abertos.
// A arquitetura está em docs/superpowers/specs/2026-12-28-modo-studio-design.md.
//
// O tempo do filme conta-se em amostras de som (kRate por segundo). Um pedaço mostra a sua fonte a partir de [from]; cortar e aparar só mudam
// a parte que se mostra. A faixa principal é a primeira: os pedaços dela estão sempre colados, a começar no zero.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "studio_effects.hpp"
#include "studio_grade.hpp"
#include "studio_motion.hpp"
#include "studio_passages.hpp"
#include "studio_style.hpp"
#include "studio_pdoc.hpp"
#include "studio_text.hpp"

namespace studio::film {

constexpr int64_t kRate = 48000;              // amostras por segundo
constexpr int64_t kLeast = kRate / 20;        // um pedaço nunca fica mais curto do que isto
constexpr int64_t kLongest = kRate * 60 * 60 * 6;
constexpr int64_t kStep = kRate / 60;         // os keyframes de um pedaço contam-se em sexagésimos de segundo da fonte
constexpr int32_t kSlowest = 100, kFastest = 10000;  // a velocidade, em milésimos

enum Kind : int32_t { Animation = 0, Video, Picture, Sound, Text, World, Coat, kKinds };  // [Coat]: uma camada de ajuste, que não tem imagem: a cor e os efeitos dela são para tudo o que está por baixo

/** Como se passa de um pedaço para o que está colado a seguir. Guarda-se no segundo. */
constexpr int64_t kShortJoint = kRate / 10, kUsualJoint = kRate * 6 / 10, kLongJoint = kRate * 3;

/** O que um vídeo tem a mais: o tamanho, a velocidade dele e o som, que é um ficheiro à parte ([voice], -1 = nenhum ou já separado). */
struct Footage {
    int32_t w = 0, h = 0, fps = 0;
    int64_t voice = -1, late = 0, spoken = 0;  // o som começa [late] depois da imagem e dura [spoken]
};

/** Plantado num cenário 3D: em que cenário, e como ele se via quando o desenho lá foi posto. */
struct Seat {
    bool on = false;
    int64_t world = 0, us = 0;                // o pedaço do cenário, e o instante dele
    float turn = 0.f, tilt = 0.f;
    motion::Walk walk;
    Xform at;                                 // onde estava no filme, sem a câmara
    bool operator==(const Seat& o) const { return on == o.on && world == o.world && us == o.us && turn == o.turn && tilt == o.tilt && walk == o.walk && at == o.at; }
};

/** O que se cortou de cada beira da imagem, em partes dela. */
struct Crop {
    float l = 0.f, t = 0.f, r = 0.f, b = 0.f;
    bool none() const { return l <= 0.f && t <= 0.f && r <= 0.f && b <= 0.f; }
    bool operator==(const Crop& o) const { return l == o.l && t == o.t && r == o.r && b == o.b; }
    bool operator!=(const Crop& o) const { return !(*this == o); }
};
constexpr float kLeastCrop = 0.05f;           // o que fica tem sempre pelo menos isto
/** A forma por onde se vê o pedaço. O lugar e o tamanho medem-se no lado menor da imagem dele, a contar do meio, e andam com ela. */
struct Mask {
    int32_t shape = 0, soft = 0;              // [soft]: quanto se esbate a beira, de 0 a 100
    bool out = false;                         // vê-se o que está fora dela
    float x = 0.f, y = 0.f, w = 0.3f, h = 0.3f, angle = 0.f;  // [w], [h]: metade dos lados
    bool operator==(const Mask& o) const { return shape == o.shape && soft == o.soft && out == o.out && x == o.x && y == o.y && w == o.w && h == o.h && angle == o.angle; }
    bool operator!=(const Mask& o) const { return !(*this == o); }
};
constexpr const char* kMaskNames[] = {"Nenhuma", "Retângulo", "Cantos redondos", "Círculo", "Metade", "Faixa", "Coração", "Estrela", "Triângulo", "Hexágono", "Losango"};
constexpr int kMasks = static_cast<int>(sizeof kMaskNames / sizeof kMaskNames[0]);
inline Mask tidy(Mask m) {
    if (m.shape < 0 || m.shape >= kMasks || !std::isfinite(m.x + m.y + m.w + m.h + m.angle)) return {};
    m.soft = std::max(0, std::min(100, m.soft));
    m.x = std::max(-5.f, std::min(5.f, m.x)); m.y = std::max(-5.f, std::min(5.f, m.y));
    m.w = std::max(0.02f, std::min(5.f, m.w)); m.h = std::max(0.02f, std::min(5.f, m.h));
    m.angle = std::remainder(m.angle, 6.2831853f);
    return m;
}
inline Crop tidy(Crop c) {
    if (!std::isfinite(c.l + c.t + c.r + c.b)) return {};
    const auto pair = [](float& a, float& b) { a = std::max(0.f, std::min(1.f - kLeastCrop, a)); b = std::max(0.f, std::min(1.f - kLeastCrop - a, b)); };
    pair(c.l, c.r); pair(c.t, c.b);
    return c;
}

/** Como a velocidade muda ao longo de um pedaço: o desenho dela (kRamps) e que parte dele lhe toca, que ao cortar cada metade fica com a sua. */
struct Ramp {
    int32_t kind = 0;                         // 0 = sempre igual
    float a = 0.f, b = 1.f;
    bool operator==(const Ramp& o) const { return kind == o.kind && a == o.a && b == o.b; }
    bool operator!=(const Ramp& o) const { return !(*this == o); }
};
struct RampShape { const char* name; float v[7]; };  // a velocidade em sete pontos, a direito de uns para os outros
constexpr RampShape kRamps[] = {
    {"Igual", {1, 1, 1, 1, 1, 1, 1}},
    {"Golpe", {2.4f, 2.2f, 0.5f, 0.3f, 0.5f, 2.2f, 2.4f}},
    {"Bala", {3.2f, 3.2f, 3.2f, 0.22f, 0.22f, 3.2f, 3.2f}},
    {"Salto", {0.6f, 0.6f, 1.6f, 3.4f, 1.6f, 0.6f, 0.6f}},
    {"Acelerar", {0.3f, 0.4f, 0.6f, 0.9f, 1.4f, 2.1f, 3.f}},
    {"Travar", {3.f, 2.1f, 1.4f, 0.9f, 0.6f, 0.4f, 0.3f}},
    {"Batida", {2.8f, 0.4f, 2.8f, 0.4f, 2.8f, 0.4f, 2.8f}},
    {"Chegar", {3.4f, 3.f, 1.4f, 0.5f, 0.5f, 0.5f, 0.5f}},
    {"Partir", {0.5f, 0.5f, 0.5f, 0.5f, 1.4f, 3.f, 3.4f}},
};
constexpr int kRampCount = static_cast<int>(sizeof kRamps / sizeof kRamps[0]);
/** A velocidade do desenho [kind] em [u] (0 a 1), e quanto já passou até aí (sem ser a dividir pelo todo). */
inline double rampSpeed(int kind, double u) {
    const float* v = kRamps[kind].v;
    const double x = std::max(0., std::min(1., u)) * 6.;
    const int i = std::min(5, static_cast<int>(x));
    return v[i] + (v[i + 1] - v[i]) * (x - i);
}
inline double rampDone(int kind, double u) {
    const float* v = kRamps[kind].v;
    const double x = std::max(0., std::min(1., u)) * 6.;
    const int i = std::min(5, static_cast<int>(x));
    double sum = 0.;
    for (int k = 0; k < i; ++k) sum += (v[k] + v[k + 1]) * 0.5;
    const double e = x - i;
    return (sum + v[i] * e + (v[i + 1] - v[i]) * e * e * 0.5) / 6.;
}

struct Piece {
    int64_t id = 0;
    int32_t kind = Animation;
    int64_t source = -1;                      // a animação, ou o ficheiro guardado no projeto
    std::string name;                         // num texto, o próprio texto
    int64_t start = 0, length = 0;            // no filme
    int64_t from = 0, total = 0;              // na fonte: onde começa, e quanto ela dura (0 = não acaba: imagem, texto)
    int32_t speed = 1000;
    int32_t volume = 100, opacity = 100;
    int64_t fadeIn = 0, fadeOut = 0;
    motion::Pose base;                        // onde se arrumou no filme; o movimento soma-se por cima e nunca lhe mexe
    bool flip = false;                        // virado ao espelho
    motion::Motion move;
    Footage video;
    int64_t group = 0;                        // os pedaços com o mesmo número andam juntos; 0 = está sozinho
    int32_t joint = Straight;                 // como entra, se tiver outro colado antes
    int64_t blend = 0;                        // e quanto isso dura, metade para cada lado do corte
    text::Look look;                          // o aspeto, se for um texto
    grade::Grade grade;                       // o filtro e os ajustes de cor
    fx::List effects;                         // os efeitos, por ordem (depois da cor)
    Lively lively;                            // como entra, como sai e o que faz enquanto lá está
    int32_t depth = 0;                        // a que distância está da câmara do filme: -100 perto, 0 no plano dela, 100 tão longe que não mexe
    float turn = 0.f, tilt = 0.f;             // num cenário 3D, quanto se andou à volta dele (o resto do lugar é a câmara que faz)
    motion::Walk walk;                        // e quanto se andou por dentro dele
    std::map<int64_t, int32_t> depths;        // e as camadas dele que estão noutra, a contar da dele (pelo id da camada)
    Seat seat;                                // dentro de um cenário 3D: aí [depth] vai da frente (-100) ao fundo dele (100)
    Crop crop;                                // o que se cortou das beiras, e a forma por onde se vê
    Mask mask;
    warp::Warp warp;                          // e como a imagem dele se dobra
    int32_t mode = 0;                         // como se mistura com o que está por baixo (style::Mode)
    Ramp ramp;                                // a velocidade que muda pelo caminho: [speed] é a média
    bool beats = false;                       // com as batidas da música marcadas na fita
    vocal::Recipe voice;                      // o tratamento do som dele (studio_vocal.hpp)
    int64_t still = -1;                       // congelado: mostra sempre este instante da fonte; -1 = não está
    int64_t end() const { return start + length; }
};
struct Lane {
    int64_t id = 0;
    bool sound = false, hidden = false, muted = false;
    std::vector<Piece> pieces;                // por ordem, nunca uns por cima dos outros
};
constexpr int64_t kCamera = -1;               // o número da câmara, para se lhe mexer como a um pedaço
constexpr int32_t kLens = 100;                // e a espécie dela: não está em faixa nenhuma
/** A câmara do filme: dura o filme todo e os keyframes dela contam-se no tempo dele. */
inline Piece lens() { Piece p; p.id = kCamera; p.kind = kLens; p.length = 1; return p; }
/**
 * O corte de uma fotografia inteira: um retângulo sobre o filme, com o meio em ([x], [y]) e rodado [angle]. Só diz o que se mostra e o que se
 * exporta; os pedaços ficam onde estavam, e por isso alarga-se outra vez quando se quiser.
 */
struct Trimmed {
    bool on = false;
    float x = 0.f, y = 0.f, w = 0.f, h = 0.f, angle = 0.f;
    bool operator==(const Trimmed& o) const { return on == o.on && x == o.x && y == o.y && w == o.w && h == o.h && angle == o.angle; }
    /** Do filme para o que se mostra, com o canto em (0, 0). */
    Xform out() const {
        Xform v;
        if (!on) return v;
        v.angle = -angle;
        const float c = std::cos(v.angle), s = std::sin(v.angle);
        v.ox = w * 0.5f - (c * x - s * y); v.oy = h * 0.5f - (s * x + c * y);
        return v;
    }
};
struct Film {
    int32_t w = 0, h = 0, fps = 30;           // o formato do filme, em píxeis (0 = o da folha)
    int32_t back = -1;                        // a cor do fundo, 0xRRGGBB; -1 = a folha branca
    Trimmed cut;                              // só nas fotografias
    Piece camera = lens();
    std::vector<Lane> lanes;                  // [0]: a principal; depois as de cima, de baixo para cima; as de som no fim
    bool empty() const { return std::all_of(lanes.begin(), lanes.end(), [](const Lane& l) { return l.pieces.empty(); }); }
    int64_t length() const { int64_t n = 0; for (const Lane& l : lanes) if (!l.pieces.empty()) n = std::max(n, l.pieces.back().end()); return n; }
};
struct Where { size_t lane = 0, at = 0; };

/** Quanto da fonte passa em [t] do filme, e o contrário. */
inline int64_t toSource(int64_t t, int32_t speed) { return t * speed / 1000; }
inline int64_t toFilm(int64_t t, int32_t speed) { return t * 1000 / speed; }
/** O mesmo dentro de um pedaço, que pode mudar de velocidade pelo caminho: [t] conta-se do princípio dele, e o que devolve também. */
inline int64_t passed(const Piece& p, int64_t t) {
    if (!p.ramp.kind || t <= 0 || t >= p.length) return toSource(t, p.speed);
    const double a = p.ramp.a, b = p.ramp.b, lo = rampDone(p.ramp.kind, a), all = rampDone(p.ramp.kind, b) - lo;
    return static_cast<int64_t>((rampDone(p.ramp.kind, a + (b - a) * static_cast<double>(t) / static_cast<double>(p.length)) - lo) / all * static_cast<double>(toSource(p.length, p.speed)));
}
inline int64_t reached(const Piece& p, int64_t s) {
    const int64_t shown = toSource(p.length, p.speed);
    if (!p.ramp.kind || s <= 0 || s >= shown) return toFilm(s, p.speed);
    int64_t lo = 0, hi = p.length;  // o primeiro instante em que já lá se chegou
    while (lo < hi) { const int64_t m = lo + (hi - lo) / 2; if (passed(p, m) >= s) hi = m; else lo = m + 1; }
    return lo;
}
/** O ponto da fonte que se vê no instante [t] do filme. */
inline int64_t sourceAt(const Piece& p, int64_t t) {
    const int64_t s = p.from + passed(p, t - p.start);
    return p.total > 0 ? std::max<int64_t>(0, std::min(p.total - 1, s)) : std::max<int64_t>(0, s);
}
/** O que ele mostra: num pedaço congelado, sempre o mesmo. */
inline int64_t shownAt(const Piece& p, int64_t t) { return p.still >= 0 ? p.still : sourceAt(p, t); }
inline motion::Pose poseAt(const Piece& p, int64_t t) { return motion::at(p.move, static_cast<float>(static_cast<double>(sourceAt(p, t)) / static_cast<double>(kStep))); }
/** Onde fica o pedaço no instante [t], num filme em que ele nasce com o meio em ([cx], [cy]). */
inline Xform placeAt(const Piece& p, int64_t t, float cx, float cy) {
    Xform home = Xform::around(cx, cy, p.base.scale, p.base.angle, p.flip);
    home.ox += p.base.dx; home.oy += p.base.dy;
    return p.move.empty() ? home : motion::xform(poseAt(p, t), p.move.px, p.move.py).after(home);
}

// ---------- o movimento de um pedaço: keyframes no tempo do que ele mostra ----------
/** O keyframe que se marca no instante [t]: o primeiro que não fica para trás dele, dentro do pedaço. */
inline int32_t tickAt(const Piece& p, int64_t t) {
    const int64_t s = sourceAt(p, t), k = (s + kStep - 1) / kStep;
    return static_cast<int32_t>(std::max<int64_t>(0, std::min<int64_t>(motion::kLastFrame, k > 0 && p.start + reached(p, k * kStep - p.from) >= p.end() ? k - 1 : k)));
}
/** O instante do filme em que passa o keyframe [at]. */
inline int64_t timeOf(const Piece& p, int32_t at) { return p.start + reached(p, static_cast<int64_t>(at) * kStep - p.from); }
inline bool holds(const Piece& p, int64_t t) { return t >= p.start && t < p.end(); }
/** O índice do keyframe que está em [t], com [near] de folga; -1 = nenhum. */
inline int keyNear(const Piece& p, int64_t t, int64_t near) {
    int best = -1;
    for (size_t i = 0; i < p.move.keys.size(); ++i) if (const int64_t d = std::llabs(timeOf(p, p.move.keys[i].at) - t); d <= near) { near = d; best = static_cast<int>(i); }
    return best;
}
/** O keyframe visível a seguir a [t] (way = 1) ou antes dele (-1); -1 = não há. */
inline int keyBeside(const Piece& p, int64_t t, int way, int64_t near) {
    int best = -1;
    for (size_t i = 0; i < p.move.keys.size(); ++i) {
        const int64_t at = timeOf(p, p.move.keys[i].at);
        if (!holds(p, at)) continue;
        if (way > 0 ? at > t + near && best < 0 : at < t - near) best = static_cast<int>(i);
    }
    return best;
}
constexpr float kSteep = 1.5f;  // até onde se vai por cima (ou por baixo) de um cenário 3D
/** Leva o pedaço inteiro, com o seu movimento, por [by] (que roda [turn]): em todos os instantes fica como estava, levado por [by]. */
inline void carry(Piece& p, const Xform& by, float turn, float cx, float cy) {
    Xform home = Xform::around(cx, cy, p.base.scale, p.base.angle, p.flip);
    home.ox += p.base.dx; home.oy += p.base.dy;
    p.base = motion::poseOf(by.after(home), cx, cy, p.base.angle + turn, p.base.alpha);
    if (p.move.empty()) return;
    by.apply(p.move.px, p.move.py, &p.move.px, &p.move.py);
    const float c = std::cos(by.angle) * by.scale, s = std::sin(by.angle) * by.scale;
    for (motion::Key& k : p.move.keys) { const float x = k.pose.dx, y = k.pose.dy; k.pose.dx = c * x - s * y; k.pose.dy = s * x + c * y; }
}

// ---------- a câmara e a distância ----------
/** Quanto anda uma folha à distância [depth] por cada passo do plano da câmara: 4 vezes mais ao pé dela, nada no horizonte. */
inline float pace(int32_t depth) { const float d = static_cast<float>(std::max(-100, std::min(100, depth))) / 100.f; return d >= 0.f ? 1.f - d : 1.f - 3.f * d; }
/**
 * Uma folha à distância [depth], vista por uma câmara que está em [cam] (a pose do plano dela, à volta de ([cx], [cy])). Com a câmara
 * parada no sítio de onde partiu nada muda, esteja a folha onde estiver: a distância só se nota quando ela anda. A aproximar é a câmara que
 * avança, e por isso o que está perto cresce mais depressa, até ficar para trás dela. [seen]: quanto ainda se vê (0 = já passou).
 */
inline Xform seenFrom(const motion::Pose& cam, float cx, float cy, int32_t depth, float* seen = nullptr) {
    if (seen) *seen = 1.f;
    if (cam.still()) return {};
    if (depth == 0) return motion::xform(cam, cx, cy);
    const float p = pace(depth), left = 1.f - p + p / cam.scale, gone = 0.02f, soft = 0.08f;  // [left]: o que falta para lá chegar
    if (p > 1.f && seen) *seen = std::max(0.f, std::min(1.f, (left / p - gone) / (soft - gone)));
    motion::Pose q = cam;
    q.scale = 1.f / std::max(gone, left);
    q.dx *= p / cam.scale * q.scale; q.dy *= p / cam.scale * q.scale;
    return motion::xform(q, cx, cy);
}
inline Xform lensAt(const Film& f, int32_t depth, int64_t t, float cx, float cy, float* seen = nullptr) { return seenFrom(poseAt(f.camera, t), cx, cy, depth, seen); }
/** A distância de uma camada do pedaço. */
inline int32_t depthOf(const Piece& p, int64_t layer) { const auto it = p.depths.find(layer); return std::max(-100, std::min(100, p.depth + (it != p.depths.end() ? it->second : 0))); }
inline void stretch(Film& f) { f.camera.length = std::max<int64_t>(1, f.length()); }

inline int64_t halfOf(const Lane& l, size_t i);
/** Há alguma coisa a mexer-se entre dois desenhos: um movimento, ou uma passagem? */
inline bool moves(const Film& f) {
    if (f.camera.move.keys.size() > 1) return true;
    for (const Lane& l : f.lanes) for (const Piece& p : l.pieces) if (p.move.keys.size() > 1) return true;
    for (const Lane& l : f.lanes) for (const Piece& p : l.pieces) if ((p.kind == Text && p.look.typed) || p.kind == World || !p.lively.still() || std::any_of(p.effects.begin(), p.effects.end(), [](const fx::Effect& e) { return fx::moves(e); }) || p.warp.knots.size() > 1) return true;
    for (const Lane& l : f.lanes) for (size_t i = 1; i < l.pieces.size(); ++i) if (halfOf(l, i) > 0) return true;
    return false;
}
/** As imagens por segundo do filme: as dos desenhos, multiplicadas até haver pelo menos 24. Os desenhos trocam quando devem e o movimento não anda aos saltos. */
inline int smooth(int fps) {
    fps = std::max(1, fps);
    int k = 1;
    while (fps * k < 24) ++k;
    return fps * k;
}

/** A imagem mais rápida dos vídeos do filme; 0 = não tem nenhum. */
inline int quickest(const Film& f) {
    int n = 0;
    for (const Lane& l : f.lanes) for (const Piece& p : l.pieces) if (p.kind == Video) n = std::max(n, std::max(1, std::min(60, p.video.fps)));
    return n;
}
/** As imagens por segundo a que o filme se vê e se exporta: chegam para os desenhos, para o movimento e para os vídeos. */
inline int rate(const Film& f, int fps) { return std::max(smooth(fps), quickest(f)); }

/** Quanto pode durar, no filme, um pedaço que começa onde este começa na fonte. */
inline int64_t room(const Piece& p) { return p.total > 0 ? toFilm(p.total - p.from, p.speed) : kLongest; }

inline bool find(const Film& f, int64_t id, Where* w) {
    for (size_t l = 0; l < f.lanes.size(); ++l) for (size_t i = 0; i < f.lanes[l].pieces.size(); ++i)
        if (f.lanes[l].pieces[i].id == id) { *w = {l, i}; return true; }
    return false;
}
inline Piece* pieceOf(Film& f, int64_t id) { if (id == kCamera) return &f.camera; Where w; return find(f, id, &w) ? &f.lanes[w.lane].pieces[w.at] : nullptr; }
/** O pedaço da faixa [l] que está no instante [t]; nullptr = nenhum. */
inline const Piece* pieceAt(const Lane& l, int64_t t) {
    const auto it = std::upper_bound(l.pieces.begin(), l.pieces.end(), t, [](int64_t v, const Piece& p) { return v < p.start; });
    return it != l.pieces.begin() && t < (it - 1)->end() ? &*(it - 1) : nullptr;
}
/** O pedaço [i] entra com uma passagem? Quanto dela fica de cada lado do corte (0 = é um corte a direito). Nunca passa do meio de nenhum dos dois. */
inline int64_t halfOf(const Lane& l, size_t i) {
    if (i < 1 || i >= l.pieces.size() || l.sound) return 0;
    const Piece &a = l.pieces[i - 1], &b = l.pieces[i];
    if (b.joint == Straight || a.end() != b.start) return 0;
    return std::max<int64_t>(0, std::min(b.blend, std::min(a.length, b.length)) / 2);
}
/** O índice do pedaço que está a entrar no instante [t], e a que altura vai a passagem (0 a 1); -1 = nenhum. */
inline int joinAt(const Lane& l, int64_t t, float* u) {
    for (size_t i = 1; i < l.pieces.size(); ++i) {
        const int64_t half = halfOf(l, i), cut = l.pieces[i].start;
        if (half < 1 || t < cut - half || t >= cut + half) continue;
        *u = static_cast<float>(static_cast<double>(t - cut + half) / static_cast<double>(2 * half));
        return static_cast<int>(i);
    }
    return -1;
}
/** O que se vê no instante [t], de baixo para cima. */
inline std::vector<const Piece*> seenAt(const Film& f, int64_t t) {
    std::vector<const Piece*> out;
    for (const Lane& l : f.lanes) if (!l.sound && !l.hidden) if (const Piece* p = pieceAt(l, t)) out.push_back(p);
    return out;
}
inline bool fits(const Lane& l, int32_t kind) { return l.sound == (kind == Sound); }

/** Cola os pedaços da faixa principal; nas outras põe-nos por ordem. */
inline void settle(Film& f, size_t lane) {
    std::vector<Piece>& v = f.lanes[lane].pieces;
    if (lane == 0) { int64_t t = 0; for (Piece& p : v) { p.start = t; t += p.length; } }
    else std::stable_sort(v.begin(), v.end(), [](const Piece& a, const Piece& b) { return a.start < b.start; });
}
/** O sítio livre mais perto de [want] para um pedaço de [length]; o do fim serve sempre. */
inline int64_t freeSpot(const Lane& l, int64_t length, int64_t want) {
    want = std::max<int64_t>(0, want);
    int64_t best = -1, from = 0;
    const auto offer = [&](int64_t lo, int64_t hi) {  // o intervalo onde o princípio pode ficar
        if (hi < lo) return;
        const int64_t s = std::max(lo, std::min(hi, want));
        if (best < 0 || std::llabs(s - want) < std::llabs(best - want)) best = s;
    };
    for (const Piece& p : l.pieces) { offer(from, p.start - length); from = p.end(); }
    offer(from, std::max(from, want));
    return best;
}
/** Põe [p] na faixa [lane], perto de [p.start]. Na principal entra entre dois pedaços e os outros chegam-se para o lado. */
inline bool insert(Film& f, size_t lane, Piece p) {
    if (lane >= f.lanes.size() || !fits(f.lanes[lane], p.kind) || (p.kind == Coat && lane == 0) || p.length < 1) return false;
    std::vector<Piece>& v = f.lanes[lane].pieces;
    if (lane == 0) {
        size_t i = 0;
        while (i < v.size() && v[i].start + v[i].length / 2 < p.start) ++i;
        v.insert(v.begin() + static_cast<std::ptrdiff_t>(i), std::move(p));
    } else {
        p.start = freeSpot(f.lanes[lane], p.length, p.start);
        v.push_back(std::move(p));
    }
    settle(f, lane);
    return true;
}
/** Tira o pedaço; na faixa principal os seguintes encostam. */
inline bool remove(Film& f, int64_t id) {
    Where w;
    if (!find(f, id, &w)) return false;
    f.lanes[w.lane].pieces.erase(f.lanes[w.lane].pieces.begin() + static_cast<std::ptrdiff_t>(w.at));
    settle(f, w.lane);
    return true;
}
/** Leva o pedaço para [start], na faixa [lane]. */
inline bool move(Film& f, int64_t id, size_t lane, int64_t start) {
    Where w;
    if (!find(f, id, &w) || lane >= f.lanes.size() || !fits(f.lanes[lane], f.lanes[w.lane].pieces[w.at].kind) || (lane == 0 && f.lanes[w.lane].pieces[w.at].kind == Coat)) return false;
    Piece p = f.lanes[w.lane].pieces[w.at];
    remove(f, id);
    p.start = start;
    return insert(f, lane, std::move(p));
}
/** Leva uma ponta do pedaço até [at], sem passar do que existe na fonte nem, fora da principal, dos vizinhos. */
inline bool trim(Film& f, int64_t id, bool left, int64_t at) {
    Where w;
    if (!find(f, id, &w)) return false;
    std::vector<Piece>& v = f.lanes[w.lane].pieces;
    Piece& p = v[w.at];
    const bool main = w.lane == 0;
    if (left) {
        int64_t lo = p.total > 0 ? p.start - toFilm(p.from, p.speed) : main ? p.start - kLongest : 0;
        if (!main) lo = std::max(lo, w.at > 0 ? v[w.at - 1].end() : 0);
        const int64_t to = std::max(lo, std::min(p.end() - kLeast, at)), by = to - p.start;
        if (p.length - by < kLeast && by > 0) return false;
        p.from = p.total > 0 ? std::max<int64_t>(0, p.from + toSource(by, p.speed)) : p.from + toSource(by, p.speed);
        p.start = to;
        p.length = std::min(p.length - by, std::max<int64_t>(1, room(p)));  // a contar em amostras pode sobrar uma
    } else {
        int64_t hi = p.start + room(p);
        if (!main && w.at + 1 < v.size()) hi = std::min(hi, v[w.at + 1].start);
        p.length = std::max(std::min(kLeast, p.length), std::min(hi, at) - p.start);
    }
    p.length = std::min(p.length, kLongest);
    p.fadeIn = std::min(p.fadeIn, p.length);
    p.fadeOut = std::min(p.fadeOut, p.length - p.fadeIn);
    settle(f, w.lane);
    return true;
}
/** Corta o pedaço em dois no instante [at]; o segundo fica com o id [fresh]. A imagem e o som não mudam. */
inline bool split(Film& f, int64_t id, int64_t at, int64_t fresh) {
    Where w;
    if (!find(f, id, &w)) return false;
    std::vector<Piece>& v = f.lanes[w.lane].pieces;
    Piece& a = v[w.at];
    if (at - a.start < kLeast || a.end() - at < kLeast) return false;
    Piece b = a;
    b.id = fresh;
    b.start = at;
    b.length = a.end() - at;
    b.from = a.from + passed(a, at - a.start);
    if (a.ramp.kind) {  // cada metade leva a sua parte do desenho, e a média dela
        const int64_t shown = toSource(a.length, a.speed), first = b.from - a.from;
        const float cut = a.ramp.a + (a.ramp.b - a.ramp.a) * static_cast<float>(static_cast<double>(at - a.start) / static_cast<double>(a.length));
        a.ramp.b = b.ramp.a = cut;
        const auto mean = [](int64_t s, int64_t t) { return std::max(kSlowest, std::min(kFastest, static_cast<int32_t>(s * 1000 / std::max<int64_t>(1, t)))); };
        a.speed = mean(first, at - a.start); b.speed = mean(shown - first, b.length);
    }
    a.length = at - a.start;
    a.fadeOut = 0; b.fadeIn = 0;
    b.joint = Straight; b.blend = 0;
    a.lively.go = NoCome; b.lively.come = NoCome;
    a.fadeIn = std::min(a.fadeIn, a.length); b.fadeOut = std::min(b.fadeOut, b.length);
    v.insert(v.begin() + static_cast<std::ptrdiff_t>(w.at) + 1, std::move(b));
    return true;
}
/**
 * Congela o que se vê do pedaço em [at], durante [length]: a imagem parada entra ali, no sítio e com o aspeto que ele tinha, e o resto dele fica para
 * depois. [fresh] e [rest]: os números da imagem parada e do resto. ([cx], [cy]): o meio do filme.
 */
inline bool freeze(Film& f, int64_t id, int64_t at, int64_t length, int64_t fresh, int64_t rest, float cx, float cy) {
    Where w;
    if (!find(f, id, &w)) return false;
    const Piece a = f.lanes[w.lane].pieces[w.at];
    if ((a.kind != Video && a.kind != Animation) || a.still >= 0 || !holds(a, at) || length < kLeast) return false;
    Piece b = a;
    b.id = fresh;
    b.still = sourceAt(a, at);
    b.from = b.total = 0; b.speed = 1000; b.ramp = {}; b.beats = false;
    b.length = length;
    b.video.voice = -1;
    b.fadeIn = b.fadeOut = 0;
    b.joint = Straight; b.blend = 0; b.lively = {};
    const motion::Pose was = poseAt(a, at);
    b.move = {};
    if (!a.move.empty()) carry(b, motion::xform(was, a.move.px, a.move.py), was.angle, cx, cy);
    b.opacity = static_cast<int32_t>(std::lround(static_cast<float>(a.opacity) * std::max(0.f, std::min(1.f, was.alpha))));
    for (fx::Effect& e : b.effects) {  // os keyframes dos efeitos contam-se no tempo da fonte, que aqui já não anda
        const float when = static_cast<float>(static_cast<double>(b.still) / static_cast<double>(kStep));
        const int32_t force = static_cast<int32_t>(std::lround(fx::valueAt(e, 0, when))), size = static_cast<int32_t>(std::lround(fx::valueAt(e, 1, when)));
        if (!e.knots.empty()) { e.force = force; e.size = size; e.knots.clear(); }
    }
    if (!b.warp.knots.empty()) { b.warp.net = warp::netAt(b.warp, static_cast<float>(static_cast<double>(b.still) / static_cast<double>(kStep))); b.warp.knots.clear(); }
    size_t put = w.at + 1;
    if (at - a.start < kLeast) put = w.at;                 // ao princípio: entra antes
    else if (a.end() - at >= kLeast) split(f, id, at, rest);
    std::vector<Piece>& v = f.lanes[w.lane].pieces;
    b.start = put == w.at ? a.start : v[w.at].end();
    int64_t t = b.end();
    v.insert(v.begin() + static_cast<std::ptrdiff_t>(put), std::move(b));
    if (w.lane != 0) for (size_t i = put + 1; i < v.size() && v[i].start < t; ++i) { v[i].start = t; t = v[i].end(); }  // os seguintes chegam-se só o preciso
    settle(f, w.lane);
    return true;
}
/** Uma cópia logo a seguir. */
inline bool duplicate(Film& f, int64_t id, int64_t fresh) {
    Where w;
    if (!find(f, id, &w)) return false;
    Piece b = f.lanes[w.lane].pieces[w.at];
    b.id = fresh;
    b.start = b.end();
    b.group = 0; b.joint = Straight; b.blend = 0;
    if (w.lane == 0) {
        std::vector<Piece>& v = f.lanes[0].pieces;
        v.insert(v.begin() + static_cast<std::ptrdiff_t>(w.at) + 1, std::move(b));
        settle(f, 0);
        return true;
    }
    return insert(f, w.lane, std::move(b));
}
/** Muda a velocidade: mostra-se a mesma parte em mais ou menos tempo. Fora da principal, se não couber, fica até ao vizinho. */
inline bool setSpeed(Film& f, int64_t id, int32_t speed) {
    Where w;
    if (!find(f, id, &w)) return false;
    std::vector<Piece>& v = f.lanes[w.lane].pieces;
    Piece& p = v[w.at];
    if (p.total <= 0) return false;  // uma imagem parada não tem velocidade
    speed = std::max(kSlowest, std::min(kFastest, speed));
    const int64_t shown = toSource(p.length, p.speed);
    p.speed = speed;
    p.length = std::max<int64_t>(1, std::min(kLongest, std::min(room(p), std::max(kLeast, toFilm(shown, speed)))));
    if (w.lane != 0 && w.at + 1 < v.size()) p.length = std::min(p.length, v[w.at + 1].start - p.start);
    p.fadeIn = std::min(p.fadeIn, p.length);
    p.fadeOut = std::min(p.fadeOut, p.length - p.fadeIn);
    settle(f, w.lane);
    return true;
}
/** Os formatos de um filme: os lados, um para o outro. O primeiro é o do que se juntou primeiro. */
struct Ratio { int w, h; };
constexpr Ratio kRatios[] = {{0, 0}, {9, 16}, {16, 9}, {1, 1}, {4, 5}, {3, 4}, {4, 3}, {21, 9}};
constexpr int kRatioCount = static_cast<int>(sizeof kRatios / sizeof kRatios[0]);
/** O filme passa a ter o formato [r]. A folha ([w] x [h]) cabe sempre lá inteira, e tudo fica do mesmo tamanho e à mesma distância do meio. */
inline void reshape(Film& f, int w, int h, const Ratio& r) {
    const int wasW = f.w > 0 ? f.w : w, wasH = f.h > 0 ? f.h : h;
    if (r.w < 1) f.w = f.h = 0;
    else {
        const auto as = [](double v, int side) { const int n = static_cast<int>(std::lround(v)); return std::min(8192 - side % 2, n + (n + side) % 2); };  // o meio dos dois calha no mesmo píxel
        const bool flat = static_cast<int64_t>(w) * r.h >= static_cast<int64_t>(h) * r.w;
        f.w = flat ? w : as(static_cast<double>(h) * r.w / r.h, w);
        f.h = flat ? as(static_cast<double>(w) * r.h / r.w, h) : h;
    }
    const float x = static_cast<float>((f.w > 0 ? f.w : w) - wasW) * 0.5f, y = static_cast<float>((f.h > 0 ? f.h : h) - wasH) * 0.5f;
    if (x == 0.f && y == 0.f) return;
    const auto shift = [&](Piece& p) {  // o que está marcado a contar do canto anda com o meio
        if (!p.move.empty()) { p.move.px += x; p.move.py += y; }
        if (p.seat.on) p.seat.at = Xform::shift(x, y).after(p.seat.at).after(Xform::shift(-x, -y));
    };
    shift(f.camera);
    for (Lane& l : f.lanes) for (Piece& p : l.pieces) shift(p);
}
/** Qual dos formatos é o do filme; -1 = nenhum deles. */
inline int ratioOf(const Film& f) {
    if (f.w < 1 || f.h < 1) return 0;
    for (int i = 1; i < kRatioCount; ++i) if (std::fabs(static_cast<double>(f.w) * kRatios[i].h / (static_cast<double>(f.h) * kRatios[i].w) - 1.) < 0.01) return i;
    return -1;
}
/** A animação [source] passou a durar [total]: os pedaços dela encolhem se já não houver o que mostravam. */
inline void refit(Film& f, int32_t kind, int64_t source, int64_t total) {
    total = std::max<int64_t>(1, total);
    for (size_t l = 0; l < f.lanes.size(); ++l) {
        std::vector<Piece>& v = f.lanes[l].pieces;
        for (Piece& p : v) {
            if (p.kind != kind || p.source != source || p.total == total || p.still >= 0) continue;
            if (p.from + toSource(p.length, p.speed) >= p.total && p.from == 0 && total > p.total && l == 0) p.length = std::min(kLongest, toFilm(total, p.speed));  // mostrava-a toda: continua a mostrá-la toda
            p.total = total;
            p.from = std::min(p.from, total - 1);
            p.length = std::max<int64_t>(1, std::min(p.length, room(p)));
            p.fadeIn = std::min(p.fadeIn, p.length);
            p.fadeOut = std::min(p.fadeOut, p.length - p.fadeIn);
        }
        settle(f, l);
    }
}
/**
 * A animação [source] mudou enquanto se desenhava: passou a durar [total] (0 = tem um só frame, é uma imagem parada). Um pedaço que a mostrava
 * toda continua a mostrá-la toda, até ao vizinho; uma imagem que ganhou frames passa a durar o que eles duram.
 */
inline void follow(Film& f, int64_t source, int64_t total) {
    for (size_t l = 0; l < f.lanes.size(); ++l) {
        std::vector<Piece>& v = f.lanes[l].pieces;
        for (size_t i = 0; i < v.size(); ++i) {
            Piece& p = v[i];
            if ((p.kind != Animation && p.kind != Picture) || p.source != source || p.total == total || p.still >= 0) continue;
            if (total <= 0) { p.kind = Picture; p.total = p.from = 0; continue; }
            const bool whole = p.total <= 0 || (p.from == 0 && toSource(p.length + 1, p.speed) >= p.total);
            p.kind = Animation;
            p.total = total;
            p.from = whole ? 0 : std::min(p.from, total - 1);
            p.length = std::max<int64_t>(1, whole ? std::min(kLongest, room(p)) : std::min(p.length, room(p)));
            if (l > 0 && i + 1 < v.size()) p.length = std::max<int64_t>(1, std::min(p.length, v[i + 1].start - p.start));
            p.fadeIn = std::min(p.fadeIn, p.length);
            p.fadeOut = std::min(p.fadeOut, p.length - p.fadeIn);
        }
        settle(f, l);
    }
}
/** A faixa onde cabe um pedaço de [length] em [start], sem empurrar ninguém: a primeira de cima (ou de som) que lá tenha lugar; se não houver, uma nova. */
inline size_t laneFor(Film& f, int32_t kind, int64_t start, int64_t length);
/**
 * Tira as pausas de uma voz: do pedaço [id] só ficam os bocados [talk] (na fonte dele), encostados uns aos outros. Num vídeo a imagem salta com eles e o que vem
 * depois na faixa chega-se à frente; um som não puxa os outros. [fresh] dá números novos. Diz quanto saiu.
 */
inline int64_t dense(Film& f, int64_t id, const std::vector<std::pair<int64_t, int64_t>>& talk, const std::function<int64_t()>& fresh) {
    Where w;
    if (talk.empty() || !find(f, id, &w)) return 0;
    std::vector<Piece>& v = f.lanes[w.lane].pieces;
    const Piece whole = v[w.at];
    std::vector<std::pair<int64_t, int64_t>> keep;  // agora no filme, a contar do princípio dele
    for (const auto& [a, b] : talk) {
        const int64_t s = std::max<int64_t>(0, reached(whole, std::max<int64_t>(0, a - whole.from))), e = std::min(whole.length, reached(whole, std::max<int64_t>(0, b - whole.from)));
        if (e - s < kLeast) continue;
        if (!keep.empty() && s - keep.back().second < kLeast) keep.back().second = e; else keep.push_back({s, e});
    }
    if (keep.empty()) return 0;
    if (keep.front().first < kLeast) keep.front().first = 0;
    if (whole.length - keep.back().second < kLeast) keep.back().second = whole.length;
    int64_t left = 0;
    for (const auto& k : keep) left += k.second - k.first;
    if (left >= whole.length) return 0;
    std::vector<Piece> parts;
    int64_t to = whole.start;
    for (const auto& k : keep) {
        Film one;
        one.lanes.resize(1);
        one.lanes[0].pieces.push_back(whole);
        std::vector<Piece>& p = one.lanes[0].pieces;
        if (k.second < whole.length) { split(one, whole.id, whole.start + k.second, -7); p.pop_back(); }
        if (k.first > 0) { split(one, whole.id, whole.start + k.first, -8); p.erase(p.begin()); }
        p[0].id = parts.empty() ? whole.id : fresh();
        p[0].start = to;
        to += p[0].length;
        parts.push_back(p[0]);
    }
    const int64_t out = whole.end() - to;
    if (whole.kind == Video) for (size_t i = w.at + 1; i < v.size(); ++i) v[i].start -= out;
    v.erase(v.begin() + static_cast<std::ptrdiff_t>(w.at));
    v.insert(v.begin() + static_cast<std::ptrdiff_t>(w.at), parts.begin(), parts.end());
    return out;
}
inline size_t laneFor(Film& f, int32_t kind, int64_t start, int64_t length) {
    size_t at = 1;
    for (; at < f.lanes.size(); ++at) {
        if (!fits(f.lanes[at], kind)) { if (kind == Sound) continue; break; }  // as de som ficam no fim
        if (freeSpot(f.lanes[at], length, start) == start) return at;
    }
    Lane l;
    l.sound = kind == Sound;
    at = std::min(at, f.lanes.size());
    f.lanes.insert(f.lanes.begin() + static_cast<std::ptrdiff_t>(at), l);
    return at;
}
/** Um cenário fica por trás de tudo: com desenhos na principal, passam estes para a faixa de cima, no mesmo instante, e ele apanha o filme inteiro. */
inline bool behind(Film& f, Piece p) {
    if (f.lanes.empty()) f.lanes.resize(1);
    const std::vector<Piece>& main = f.lanes[0].pieces;
    if (main.empty() || std::any_of(main.begin(), main.end(), [](const Piece& q) { return q.kind == World; })) return insert(f, 0, p);
    p.length = std::max(p.length, f.length());
    p.start = 0;
    f.lanes.insert(f.lanes.begin(), Lane{});
    return insert(f, 0, p);
}
/** As faixas à vista: a principal, as de cima com uma vazia por cima delas, e as de som (pelo menos uma). */
inline void lanes(Film& f) {
    std::vector<Lane> over, sound;
    Lane main;
    for (size_t i = 0; i < f.lanes.size(); ++i) {
        if (i == 0) main = std::move(f.lanes[0]);
        else if (!f.lanes[i].pieces.empty()) (f.lanes[i].sound ? sound : over).push_back(std::move(f.lanes[i]));
    }
    over.push_back({});
    if (sound.empty()) { sound.push_back({}); sound[0].sound = true; }
    f.lanes.clear();
    f.lanes.push_back(std::move(main));
    for (auto* v : {&over, &sound}) for (Lane& l : *v) f.lanes.push_back(std::move(l));
}
// ---------- vários de uma vez ----------
/** Os de [ids] que existem, mais os que estão no grupo deles. */
inline std::set<int64_t> together(const Film& f, const std::set<int64_t>& ids) {
    std::set<int64_t> groups, all;
    for (const Lane& l : f.lanes) for (const Piece& p : l.pieces) if (p.group && ids.count(p.id)) groups.insert(p.group);
    for (const Lane& l : f.lanes) for (const Piece& p : l.pieces) if (ids.count(p.id) || (p.group && groups.count(p.group))) all.insert(p.id);
    return all;
}
/** Os pedaços de [ids], com a faixa de cada um, por ordem no tempo. */
inline std::vector<std::pair<size_t, Piece>> pick(const Film& f, const std::set<int64_t>& ids) {
    std::vector<std::pair<size_t, Piece>> v;
    for (size_t l = 0; l < f.lanes.size(); ++l) for (const Piece& p : f.lanes[l].pieces) if (ids.count(p.id)) v.push_back({l, p});
    std::stable_sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.second.start < b.second.start; });
    return v;
}
/**
 * Põe [v] no filme, andados [by]. Os da principal ficam seguidos, no lugar [at] dela; os outros guardam a distância ao primeiro deles, e a
 * faixa em que estavam se ela tiver lugar.
 */
inline bool drop(Film& f, std::vector<std::pair<size_t, Piece>> v, int64_t by, size_t at) {
    std::vector<Piece>& main = f.lanes[0].pieces;
    at = std::min(at, main.size());
    int64_t was = -1;
    size_t n = at;
    for (const auto& q : v) if (q.first == 0) { if (was < 0) was = q.second.start; main.insert(main.begin() + static_cast<std::ptrdiff_t>(n++), q.second); }
    settle(f, 0);
    if (was >= 0) by = main[at].start - was;
    else for (const auto& q : v) by = std::max(by, -q.second.start);
    for (size_t i = 0; i < v.size(); ++i) {
        auto& q = v[i];
        if (q.first == 0) continue;
        Piece& p = q.second;
        p.start = std::max<int64_t>(0, p.start + by);
        size_t l = q.first;
        if (l >= f.lanes.size() || !fits(f.lanes[l], p.kind) || freeSpot(f.lanes[l], p.length, p.start) != p.start) {
            const size_t had = f.lanes.size();
            l = laneFor(f, p.kind, p.start, p.length);
            if (f.lanes.size() > had) for (size_t k = i + 1; k < v.size(); ++k) if (v[k].first >= l) ++v[k].first;  // uma faixa nova empurra as de cima dela
        }
        if (!insert(f, l, p)) return false;
    }
    return true;
}
/** Leva os pedaços [ids] de modo que [lead] comece em [start]. */
inline bool moveAll(Film& f, const std::set<int64_t>& ids, int64_t lead, int64_t start) {
    const auto v = pick(f, ids);
    const auto one = std::find_if(v.begin(), v.end(), [&](const auto& q) { return q.second.id == lead; });
    if (one == v.end()) return false;
    const int64_t by = start - one->second.start;
    for (Lane& l : f.lanes) l.pieces.erase(std::remove_if(l.pieces.begin(), l.pieces.end(), [&](const Piece& p) { return ids.count(p.id) > 0; }), l.pieces.end());
    settle(f, 0);
    size_t at = 0;
    for (const auto& q : v) if (q.first == 0) {  // o lugar mais perto do dedo, como quando se leva um só
        for (const Piece& p : f.lanes[0].pieces) if (q.second.start + by > p.start + p.length / 2) ++at;
        break;
    }
    return drop(f, v, by, at);
}
/** Cópias dos pedaços [ids], logo a seguir a eles. [fresh] dá números novos; [made]: os das cópias, pela ordem de [pick]. */
template <class Fresh> inline bool twiceAll(Film& f, const std::set<int64_t>& ids, const Fresh& fresh, std::vector<int64_t>* made) {
    auto v = pick(f, ids);
    if (v.empty()) return false;
    int64_t a = v[0].second.start, b = 0;
    size_t at = 0;
    for (const auto& q : v) b = std::max(b, q.second.end());
    for (size_t i = 0; i < f.lanes[0].pieces.size(); ++i) if (ids.count(f.lanes[0].pieces[i].id)) at = i + 1;
    std::map<int64_t, int64_t> groups;
    for (auto& q : v) {
        q.second.id = fresh();
        made->push_back(q.second.id);
        if (q.second.group) { int64_t& g = groups[q.second.group]; if (!g) g = fresh(); q.second.group = g; }
    }
    return drop(f, std::move(v), b - a, at);
}

/** O ponto a que [t] se agarra (pontas dos pedaços, o zero e [needle]), se estiver a menos de [near]; [but]: os pedaços que se levam. */
inline int64_t snap(const Film& f, int64_t t, int64_t near, int64_t needle, const std::set<int64_t>& but = {}, const std::vector<int64_t>& more = {}) {
    int64_t best = t, gap = near + 1;
    const auto offer = [&](int64_t v) { if (const int64_t d = std::llabs(v - t); d < gap) { gap = d; best = v; } };
    offer(0); offer(needle);
    for (const int64_t m : more) offer(m);
    for (const Lane& l : f.lanes) for (const Piece& p : l.pieces) if (!but.count(p.id)) { offer(p.start); offer(p.end()); }
    return best;
}

/** O que veio de um ficheiro, posto dentro das regras. */
inline void tidy(Film& f) {
    f.fps = std::max(1, std::min(120, f.fps));
    f.w = std::max(0, std::min(8192, f.w)); f.h = std::max(0, std::min(8192, f.h));
    if (!f.lanes.empty() && f.lanes[0].sound) f.lanes.insert(f.lanes.begin(), Lane{});
    for (size_t l = 0; l < f.lanes.size(); ++l) {
        Lane& lane = f.lanes[l];
        lane.pieces.erase(std::remove_if(lane.pieces.begin(), lane.pieces.end(), [&](const Piece& p) { return p.kind < 0 || p.kind >= kKinds || !fits(lane, p.kind) || p.length < 1; }), lane.pieces.end());
        int64_t t = 0;
        if (l > 0) settle(f, l);
        for (Piece& p : lane.pieces) {
            p.speed = std::max(kSlowest, std::min(kFastest, p.speed));
            if (p.ramp.kind < 0 || p.ramp.kind >= kRampCount || p.total <= 0 || !(p.ramp.a >= 0.f && p.ramp.b <= 1.f && p.ramp.b - p.ramp.a > 1e-4f)) p.ramp = {};
            p.total = std::max<int64_t>(0, std::min(kLongest * 10, p.total));
            p.from = p.total > 0 ? std::max<int64_t>(0, std::min(p.total - 1, p.from)) : std::max(-kLongest * 10, std::min(kLongest * 10, p.from));
            p.length = std::max<int64_t>(1, std::min(p.length, std::min(kLongest, room(p))));
            p.start = std::max(t, std::min(kLongest * 10, p.start));
            t = p.end();
            p.base = motion::sane(p.base);
            p.volume = std::max(0, std::min(200, p.volume));
            p.opacity = std::max(0, std::min(100, p.opacity));
            p.video.w = std::max(0, std::min(16384, p.video.w)); p.video.h = std::max(0, std::min(16384, p.video.h));
            if (p.joint < 0 || p.joint >= kJoints) p.joint = Straight;
            p.blend = p.joint == Straight ? 0 : std::max(kShortJoint, std::min(kLongJoint, p.blend));
            p.group = std::max<int64_t>(0, p.group);
            p.depth = std::max(-100, std::min(100, p.depth));
            for (auto it = p.depths.begin(); it != p.depths.end();) { it->second = std::max(-200, std::min(200, it->second)); it = it->second ? std::next(it) : p.depths.erase(it); }
            if (p.kind != World || !std::isfinite(p.turn) || !std::isfinite(p.tilt)) p.turn = p.tilt = 0.f;
            p.walk = p.kind == World ? motion::sane(p.walk) : motion::Walk{}; p.seat.walk = motion::sane(p.seat.walk);
            if (p.kind == World || p.kind == Sound || !std::isfinite(p.seat.turn + p.seat.tilt + p.seat.at.ox + p.seat.at.oy + p.seat.at.angle) || !(p.seat.at.scale > 1e-4f && p.seat.at.scale < 1e4f)) p.seat = {};
            p.look.face = std::max(0, std::min(text::Faces::kCount - 1, p.look.face));
            p.look = p.kind == Text ? text::tidy(p.look) : text::Look{};
            p.grade = p.kind == Sound ? grade::Grade{} : grade::tidy(p.grade);
            p.effects = p.kind == Sound ? fx::List{} : fx::tidy(std::move(p.effects));
            p.lively = p.kind == Sound ? Lively{} : tidy(p.lively);
            p.crop = p.kind == Sound || p.kind == Text ? Crop{} : tidy(p.crop);
            p.mask = p.kind == Sound ? Mask{} : tidy(p.mask);
            p.warp = p.kind == Animation || p.kind == Picture || p.kind == Video ? warp::tidy(std::move(p.warp)) : warp::Warp{};
            if (p.mode < 0 || p.mode >= style::kModes || p.kind == Sound || p.kind == Coat) p.mode = 0;
            if (p.kind != Video && p.kind != Animation) p.still = -1;
            p.still = std::max<int64_t>(-1, std::min(kLongest * 10, p.still));
            p.fadeIn = std::max<int64_t>(0, std::min(p.fadeIn, p.length));
            p.fadeOut = std::max<int64_t>(0, std::min(p.fadeOut, p.length - p.fadeIn));
        }
        settle(f, l);
    }
    stretch(f);
}

inline std::vector<uint8_t> encode(const Film& f) {
    pdoc::Out o;
    bool joined = false, deep = !f.camera.move.empty();
    for (const Lane& l : f.lanes) for (const Piece& p : l.pieces) deep = deep || p.depth || !p.depths.empty();
    for (const Lane& l : f.lanes) for (const Piece& p : l.pieces) joined = joined || p.group || p.joint != Straight || p.kind == Text;
    bool solid = false, round = false, inside = false;
    for (const Lane& l : f.lanes) for (const Piece& p : l.pieces) {
        solid = solid || p.kind == World;
        inside = inside || p.seat.on;
        for (const motion::Key& k : p.move.keys) round = round || k.pose.turn != 0.f || k.pose.tilt != 0.f;
    }
    round = round || inside;
    bool tinted = false, fancy = false;
    for (const Lane& l : f.lanes) for (const Piece& p : l.pieces) fancy = fancy || !p.effects.empty() || !p.lively.still();
    bool shaped = false;
    const auto more = [](const Piece& p) { return (p.crop.none() ? 0 : 1) | (p.mask.shape ? 2 : 0) | (p.grade.curved() ? 4 : 0) | (p.mode ? 8 : 0) | (p.still >= 0 ? 16 : 0) | (p.look.dressed() ? 32 : 0) | (p.warp.none() ? 0 : 64) | (p.ramp.kind ? 512 : 0) | (p.beats ? 1024 : 0) | (p.voice.any() ? 2048 : 0) | (!p.walk.still() || std::any_of(p.move.keys.begin(), p.move.keys.end(), [](const motion::Key& k) { return !k.pose.walk.still(); }) ? 128 : 0) | (p.seat.on && !p.seat.walk.still() ? 256 : 0); };
    const auto strode = [&](const motion::Walk& w) { for (const float v : {w.x, w.y, w.z, w.yaw, w.pitch}) o.f32(v); };
    for (const Lane& l : f.lanes) for (const Piece& p : l.pieces) shaped = shaped || more(p) || p.kind == Coat;
    shaped = shaped || f.cut.on;
    fancy = fancy || shaped;
    tinted = fancy;
    for (const Lane& l : f.lanes) for (const Piece& p : l.pieces) tinted = tinted || !p.grade.still();
    inside = inside || f.back >= 0 || tinted;
    round = round || inside;
    solid = solid || round;
    deep = deep || solid;
    joined = joined || deep;
    const bool filmed = joined || quickest(f) > 0;
    o.u32(f.cut.on ? 12 : shaped ? 11 : fancy ? 10 : tinted ? 9 : f.back >= 0 ? 8 : inside ? 7 : round ? 6 : solid ? 5 : deep ? 4 : joined ? 3 : filmed ? 2 : 1);  // versão: o que não tem nada de novo grava-se como dantes
    o.i32(f.w); o.i32(f.h); o.i32(f.fps);
    o.u32(static_cast<uint32_t>(f.lanes.size()));
    for (const Lane& l : f.lanes) {
        o.i64(l.id);
        o.i32((l.sound ? 1 : 0) | (l.hidden ? 2 : 0) | (l.muted ? 4 : 0));
        o.u32(static_cast<uint32_t>(l.pieces.size()));
        for (const Piece& p : l.pieces) {
            o.i64(p.id); o.i32(p.kind); o.i64(p.source); o.str(p.name);
            for (const int64_t v : {p.start, p.length, p.from, p.total, p.fadeIn, p.fadeOut}) o.i64(v);
            o.i32(p.speed); o.i32(p.volume); o.i32(p.opacity);
            for (const float v : {p.base.dx, p.base.dy, p.base.scale, p.base.angle}) o.f32(v);
            o.i32(p.flip ? 1 : 0);
            pdoc::writeMotion(o, p.move);
            if (filmed) { for (const int32_t v : {p.video.w, p.video.h, p.video.fps}) o.i32(v); for (const int64_t v : {p.video.voice, p.video.late, p.video.spoken}) o.i64(v); }
            if (joined) { o.i64(p.group); o.i32(p.joint); o.i64(p.blend); o.u32(p.look.rgb); o.i32(p.look.face); o.i32((p.look.line ? 1 : 0) | (p.look.typed ? 2 : 0)); }
            if (deep) { o.i32(p.depth); o.u32(static_cast<uint32_t>(p.depths.size())); for (const auto& d : p.depths) { o.i64(d.first); o.i32(d.second); } }
            if (solid) { o.f32(p.turn); o.f32(p.tilt); }
            if (round) for (const motion::Key& k : p.move.keys) { o.f32(k.pose.turn); o.f32(k.pose.tilt); }
            if (inside) { const Seat& s = p.seat; o.i32((s.on ? 1 : 0) | (s.at.flip ? 2 : 0)); if (s.on) { o.i64(s.world); o.i64(s.us); for (const float v : {s.turn, s.tilt, s.at.scale, s.at.angle, s.at.ox, s.at.oy}) o.f32(v); } }
            if (tinted) { const bool any = !p.grade.still(); o.i32(any ? 1 : 0); if (any) { o.i32(p.grade.look); o.i32(p.grade.strength); o.u32(static_cast<uint32_t>(p.grade.v.size())); for (const int32_t v : p.grade.v) o.i32(v); } }
            if (fancy) {
                o.i32(p.lively.still() ? 0 : 1);
                if (!p.lively.still()) { for (const int32_t v : {p.lively.come, p.lively.go, p.lively.loop, p.lively.pace, p.lively.reach}) o.i32(v); o.i64(p.lively.comeFor); o.i64(p.lively.goFor); }
                o.u32(static_cast<uint32_t>(p.effects.size()));
                for (const fx::Effect& e : p.effects) {
                    for (const int32_t v : {e.kind, e.force, e.size, e.speed}) o.i32(v);
                    o.u32(static_cast<uint32_t>(e.knots.size()));
                    for (const fx::Knot& k : e.knots) for (const int32_t v : {k.at, k.force, k.size}) o.i32(v);
                }
            }
            if (shaped) {
                const int32_t has = more(p);
                o.i32(has);
                if (has & 1) for (const float v : {p.crop.l, p.crop.t, p.crop.r, p.crop.b}) o.f32(v);
                if (has & 2) { for (const int32_t v : {p.mask.shape, p.mask.soft, p.mask.out ? 1 : 0}) o.i32(v); for (const float v : {p.mask.x, p.mask.y, p.mask.w, p.mask.h, p.mask.angle}) o.f32(v); }
                if (has & 4) for (const grade::Bend& b : p.grade.curves) { o.u32(static_cast<uint32_t>(b.size())); for (const grade::Dot& d : b) { o.i32(d.x); o.i32(d.y); } }
                if (has & 8) o.i32(p.mode);
                if (has & 16) o.i64(p.still);
                if (has & 32) for (const auto m : text::Look::kMore) o.i32(p.look.*m);
                if (has & 64) {
                    for (const float v : p.warp.net) o.f32(v);
                    o.u32(static_cast<uint32_t>(p.warp.knots.size()));
                    for (const warp::Knot& k : p.warp.knots) { o.i32(k.at); for (const float v : k.net) o.f32(v); }
                }
                if (has & 128) { strode(p.walk); for (const motion::Key& k : p.move.keys) strode(k.pose.walk); }
                if (has & 256) strode(p.seat.walk);
                if (has & 512) { o.i32(p.ramp.kind); o.f32(p.ramp.a); o.f32(p.ramp.b); }
                if (has & 2048) { o.u32(static_cast<uint32_t>(p.voice.v.size())); for (const int16_t v : p.voice.v) o.i32(v); }
            }
        }
    }
    if (deep) pdoc::writeMotion(o, f.camera.move);
    if (f.back >= 0 || tinted) o.i32(f.back);
    if (f.cut.on) for (const float v : {f.cut.x, f.cut.y, f.cut.w, f.cut.h, f.cut.angle}) o.f32(v);
    return o.b;
}
inline bool decode(const std::vector<uint8_t>& v, Film* f) {
    pdoc::In in(v.data(), v.size());
    const uint32_t version = in.u32();
    if (version < 1 || version > 12) return false;
    Film r;
    r.w = in.i32(); r.h = in.i32(); r.fps = in.i32();
    const uint32_t lanes = in.count(16);
    for (uint32_t i = 0; i < lanes && in.ok(); ++i) {
        Lane l;
        l.id = in.i64();
        const int32_t flags = in.i32();
        l.sound = flags & 1; l.hidden = flags & 2; l.muted = flags & 4;
        const uint32_t n = in.count(96);
        for (uint32_t k = 0; k < n && in.ok(); ++k) {
            Piece p;
            p.id = in.i64(); p.kind = in.i32(); p.source = in.i64(); p.name = in.str();
            for (int64_t* q : {&p.start, &p.length, &p.from, &p.total, &p.fadeIn, &p.fadeOut}) *q = in.i64();
            p.speed = in.i32(); p.volume = in.i32(); p.opacity = in.i32();
            for (float* q : {&p.base.dx, &p.base.dy, &p.base.scale, &p.base.angle}) *q = in.f32();
            p.flip = in.i32() != 0;
            p.move = pdoc::readMotion(in);
            if (version > 1) { for (int32_t* q : {&p.video.w, &p.video.h, &p.video.fps}) *q = in.i32(); for (int64_t* q : {&p.video.voice, &p.video.late, &p.video.spoken}) *q = in.i64(); }
            if (version > 2) { p.group = in.i64(); p.joint = in.i32(); p.blend = in.i64(); p.look.rgb = in.u32() & 0xFFFFFFu; p.look.face = in.i32(); const int32_t w = in.i32(); p.look.line = w & 1; p.look.typed = w & 2; }
            if (version > 3) { p.depth = in.i32(); for (uint32_t d = in.count(12); d > 0 && in.ok(); --d) { const int64_t id = in.i64(); p.depths[id] = in.i32(); } }
            if (version > 4) { p.turn = in.f32(); p.tilt = in.f32(); }
            if (version > 5) for (motion::Key& k : p.move.keys) { k.pose.turn = in.f32(); k.pose.tilt = in.f32(); k.pose = motion::sane(k.pose); }
            if (version > 6) { Seat& s = p.seat; const int32_t how = in.i32(); s.on = how & 1; if (s.on) { s.at.flip = how & 2; s.world = in.i64(); s.us = in.i64(); for (float* q : {&s.turn, &s.tilt, &s.at.scale, &s.at.angle, &s.at.ox, &s.at.oy}) *q = in.f32(); } }
            if (version > 8 && in.i32()) {  // os ajustes que esta versão não conhece ficam de fora
                p.grade.look = in.i32(); p.grade.strength = in.i32();
                const uint32_t n = in.count(4);
                for (uint32_t q = 0; q < n && in.ok(); ++q) { const int32_t v = in.i32(); if (q < p.grade.v.size()) p.grade.v[q] = v; }
            }
            if (version > 9 && in.i32()) { for (int32_t* q : {&p.lively.come, &p.lively.go, &p.lively.loop, &p.lively.pace, &p.lively.reach}) *q = in.i32(); p.lively.comeFor = in.i64(); p.lively.goFor = in.i64(); }
            if (version > 9) for (uint32_t n = in.count(20); n > 0 && in.ok(); --n) {
                fx::Effect e;
                for (int32_t* q : {&e.kind, &e.force, &e.size, &e.speed}) *q = in.i32();
                for (uint32_t k = in.count(12); k > 0 && in.ok(); --k) { fx::Knot at; for (int32_t* q : {&at.at, &at.force, &at.size}) *q = in.i32(); e.knots.push_back(at); }
                p.effects.push_back(std::move(e));
            }
            if (const int32_t has = version > 10 ? in.i32() : 0) {
                if (has & 1) for (float* q : {&p.crop.l, &p.crop.t, &p.crop.r, &p.crop.b}) *q = in.f32();
                if (has & 2) { p.mask.shape = in.i32(); p.mask.soft = in.i32(); p.mask.out = in.i32() != 0; for (float* q : {&p.mask.x, &p.mask.y, &p.mask.w, &p.mask.h, &p.mask.angle}) *q = in.f32(); }
                if (has & 4) for (grade::Bend& b : p.grade.curves) for (uint32_t n = in.count(8); n > 0 && in.ok(); --n) { grade::Dot d; d.x = in.i32(); d.y = in.i32(); b.push_back(d); }
                if (has & 8) p.mode = in.i32();
                if (has & 16) p.still = in.i64();
                if (has & 32) for (const auto m : text::Look::kMore) p.look.*m = in.i32();
                if (has & 64) {
                    for (float& v : p.warp.net) v = in.f32();
                    for (uint32_t n = in.count(4 + 4 * warp::kDots * 2); n > 0 && in.ok(); --n) { warp::Knot k; k.at = in.i32(); for (float& v : k.net) v = in.f32(); p.warp.knots.push_back(k); }
                }
                const auto strode = [&](motion::Walk* w) { for (float* v : {&w->x, &w->y, &w->z, &w->yaw, &w->pitch}) *v = in.f32(); *w = motion::sane(*w); };
                if (has & 128) { strode(&p.walk); for (motion::Key& k : p.move.keys) strode(&k.pose.walk); }
                if (has & 256) strode(&p.seat.walk);
                if (has & 512) { p.ramp.kind = in.i32(); p.ramp.a = in.f32(); p.ramp.b = in.f32(); }
                p.beats = has & 1024;
                if (has & 2048) { const uint32_t n = in.count(4); for (uint32_t q = 0; q < n && in.ok(); ++q) { const int32_t v = in.i32(); if (q < p.voice.v.size()) p.voice.v[q] = static_cast<int16_t>(std::max(-1000, std::min(1000, v))); } p.voice.tame(); }
            }
            l.pieces.push_back(std::move(p));
        }
        r.lanes.push_back(std::move(l));
    }
    if (version > 3) r.camera.move = pdoc::readMotion(in);
    if (version > 7) { r.back = in.i32(); if (version < 9 || r.back >= 0) r.back &= 0xFFFFFF; else r.back = -1; }
    if (version > 11) {
        for (float* q : {&r.cut.x, &r.cut.y, &r.cut.w, &r.cut.h, &r.cut.angle}) *q = in.f32();
        r.cut.on = std::isfinite(r.cut.x) && std::isfinite(r.cut.y) && std::isfinite(r.cut.angle) && r.cut.w >= 1.f && r.cut.h >= 1.f && r.cut.w < 16384.f && r.cut.h < 16384.f;
        if (!r.cut.on) r.cut = {};
    }
    if (!in.ok()) return false;
    tidy(r);
    *f = std::move(r);
    return true;
}

}  // namespace studio::film
