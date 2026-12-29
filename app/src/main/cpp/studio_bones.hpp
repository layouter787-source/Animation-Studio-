// Os ossos de uma camada: dobram o desenho sem o alterar. Cada osso tem um sítio de repouso, feito sobre o desenho, e o movimento dele
// é o de todas as coisas (studio_motion.hpp): o ângulo, quanto andou e quanto esticou, em keyframes que são frames da animação.
//
// Uma pose marca todos os ossos ao mesmo tempo: os keyframes deles estão sempre nos mesmos frames, e na barra são um só. Guardam-se em
// cada camada (pdoc::Layer::bones), e valem para todos os desenhos dela: pode-se animar com ossos e continuar a desenhar frame a frame.
//
// Mexem-se de duas maneiras. FK: roda-se um osso e o que sai dele vai atrás. IK: leva-se a ponta e a cadeia toda dobra para lá chegar
// (pull). Uma ponta pode ficar presa à folha (Bone::goal): em cada frame a cadeia dela volta a resolver-se, por isso um pé não escorrega;
// a transparência do keyframe do alvo é quanto manda o IK, e entre um keyframe solto e um preso passa-se de um ao outro aos poucos.
// O que sai de uma ponta presa guarda o ângulo que faz com a folha, e não com o osso de trás: o pé fica assente.
//
// Skin é a conta de um frame. Um ponto segue os ossos que tem mais perto; onde dois se encontram, a mistura é de rotações (números
// complexos duais) e não de posições: um cotovelo dobrado não encolhe.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

#include "studio_motion.hpp"
#include "studio_net.hpp"
#include "studio_xform.hpp"

namespace studio::bones {

constexpr size_t kMost = 64;
constexpr float kShortest = 4.f;  // na folha

struct Bone {
    int32_t id = 0;
    int32_t parent = -1;                       // o id do osso de que depende; -1 = nenhum
    float x0 = 0.f, y0 = 0.f, x1 = 0.f, y1 = 0.f;  // em repouso, na folha: de onde roda e a ponta
    motion::Motion move;                       // em cada keyframe: angle e scale são dele; dx e dy, quanto andou visto do osso de que depende
    motion::Motion goal;                       // onde a ponta está presa (dx, dy: na folha) e quanto (alpha); vazio = nunca se prendeu
    bool limited = false, elastic = false;     // só roda entre [low] e [high]; a cadeia estica quando o alvo fica longe de mais
    float low = -1.f, high = 1.f;              // radianos, a partir do repouso
    float grip = 1.f;                          // com que força puxa o desenho; 0 = não o puxa
    float spring = 0.f;                        // de 0 (rijo) a 1 (muito solto): vai atrás do movimento e balança
    bool plain() const { return goal.empty() && !limited && !elastic && low == -1.f && high == 1.f && grip == 1.f && spring == 0.f; }
    float length() const { return std::hypot(x1 - x0, y1 - y0); }
    bool operator==(const Bone& o) const { return id == o.id && parent == o.parent && x0 == o.x0 && y0 == o.y0 && x1 == o.x1 && y1 == o.y1 && move == o.move && goal == o.goal && limited == o.limited && elastic == o.elastic && low == o.low && high == o.high && grip == o.grip && spring == o.spring; }
};
/** Por ordem: um osso vem sempre depois daquele de que depende. */
using Rig = std::vector<Bone>;

inline int find(const Rig& r, int32_t id) {
    for (size_t i = 0; i < r.size(); ++i) if (r[i].id == id) return static_cast<int>(i);
    return -1;
}
/** Os keyframes de todos (são os mesmos). */
inline const motion::Motion& timeline(const Rig& r) {
    static const motion::Motion none;
    return r.empty() ? none : r.front().move;
}
inline int64_t length(const Rig& r) { return motion::length(timeline(r)); }

// ---------- um frame ----------
/** Onde está um osso num frame. [turn]: quanto rodou ao todo desde o repouso. */
struct Place {
    float x0 = 0.f, y0 = 0.f, x1 = 0.f, y1 = 0.f, turn = 0.f, stretch = 1.f;
};
/** Põe em [out] o osso [i]; os de trás já lá têm de estar. */
inline void place(const Rig& r, const std::vector<motion::Pose>& poses, size_t i, std::vector<Place>& out) {
    const Bone& b = r[i];
    const motion::Pose& p = poses[i];
    Place& o = out[i];
    o = {};
    o.x0 = b.x0 + p.dx; o.y0 = b.y0 + p.dy;
    const int k = b.parent < 0 ? -1 : find(r, b.parent);
    if (k >= 0) {
        const Bone& a = r[static_cast<size_t>(k)];
        const Place& q = out[static_cast<size_t>(k)];
        const float len = std::max(1e-3f, a.length()), ux = (a.x1 - a.x0) / len, uy = (a.y1 - a.y0) / len;
        float dx = o.x0 - a.x0, dy = o.y0 - a.y0;
        const float more = (dx * ux + dy * uy) * (q.stretch - 1.f);  // o que está preso a um osso que estica vai com ele
        dx += ux * more; dy += uy * more;
        const float c = std::cos(q.turn), s = std::sin(q.turn);
        o.x0 = q.x0 + c * dx - s * dy; o.y0 = q.y0 + s * dx + c * dy;
        o.turn = q.turn;
    }
    o.turn += p.angle;
    o.stretch = p.scale;
    const float c = std::cos(o.turn) * o.stretch, s = std::sin(o.turn) * o.stretch, dx = b.x1 - b.x0, dy = b.y1 - b.y0;
    o.x1 = o.x0 + c * dx - s * dy; o.y1 = o.y0 + s * dx + c * dy;
}
inline std::vector<Place> places(const Rig& r, const std::vector<motion::Pose>& poses) {
    std::vector<Place> out(r.size());
    for (size_t i = 0; i < r.size(); ++i) place(r, poses, i, out);
    return out;
}
inline float direction(const Place& p) { return std::atan2(p.y1 - p.y0, p.x1 - p.x0); }
constexpr float kTurn = 6.2831853f;

// ---------- IK ----------
/** O ângulo do osso, dentro dos limites dele. */
inline float held(const Bone& b, float angle) {
    if (!b.limited) return angle;
    const float a = std::remainder(angle, kTurn);
    return a < b.low || a > b.high ? std::max(b.low, std::min(b.high, a)) : angle;
}
/** A cadeia que dobra para a ponta do osso [i] chegar a um sítio, da raiz para a ponta: pára onde sai mais do que um osso, e num que esteja preso. */
inline std::vector<size_t> chain(const Rig& r, size_t i) {
    std::vector<size_t> out{i};
    for (int k = r[i].parent < 0 ? -1 : find(r, r[i].parent); k >= 0; k = r[static_cast<size_t>(k)].parent < 0 ? -1 : find(r, r[static_cast<size_t>(k)].parent)) {
        const Bone& b = r[static_cast<size_t>(k)];
        if (!b.goal.empty() || std::count_if(r.begin(), r.end(), [&](const Bone& o) { return o.parent == b.id; }) > 1) break;
        out.insert(out.begin(), static_cast<size_t>(k));
    }
    return out;
}
/** Leva a ponta da cadeia [c] a (x, y): todos os ossos dobram um pouco, cada um dentro dos seus limites, e a dobra fica para o lado onde já estava. */
inline void pull(const Rig& r, std::vector<motion::Pose>& poses, const std::vector<size_t>& c, float x, float y) {
    const size_t n = c.size();
    struct P { float x, y; };
    std::vector<P> at(n + 1);
    float reach = 0.f;
    const auto look = [&] {
        const std::vector<Place> all = places(r, poses);
        for (size_t k = 0; k < n; ++k) at[k] = {all[c[k]].x0, all[c[k]].y0};
        at[n] = {all[c[n - 1]].x1, all[c[n - 1]].y1};
        reach = 0.f;
        for (size_t k = 0; k < n; ++k) reach += std::hypot(at[k + 1].x - at[k].x, at[k + 1].y - at[k].y);
    };
    look();
    float want = std::hypot(x - at[0].x, y - at[0].y);
    if (reach < 1e-3f || want < 1e-4f || std::hypot(x - at[n].x, y - at[n].y) < 1e-3f) return;
    if (r[c[n - 1]].elastic && want > reach) {  // estica tudo por igual
        const float more = std::min(4.f, want / reach);
        for (const size_t k : c) poses[k].scale *= more;
        look();
    } else if (r[c[n - 1]].elastic && want < reach) {  // e volta ao tamanho dela quando o alvo se chega
        for (const size_t k : c) poses[k].scale = std::max(std::min(1.f, poses[k].scale), poses[k].scale * want / reach);
        look();
    }
    bool tied = false;
    for (const size_t k : c) tied = tied || r[k].limited;
    /** Roda o osso [k] da cadeia; devolve se rodou tudo o que se pediu. */
    const auto turn = [&](size_t k, float by) {
        motion::Pose& p = poses[c[k]];
        const float to = held(r[c[k]], p.angle + by), did = std::remainder(to - p.angle, kTurn), s = std::sin(did), o = std::cos(did);
        p.angle += did;
        for (size_t j = k + 1; j <= n; ++j) { const float dx = at[j].x - at[k].x, dy = at[j].y - at[k].y; at[j] = {at[k].x + o * dx - s * dy, at[k].y + s * dx + o * dy}; }
    };
    const auto aim = [&](size_t k) { turn(k, std::remainder(std::atan2(y - at[k].y, x - at[k].x) - std::atan2(at[n].y - at[k].y, at[n].x - at[k].x), kTurn)); };
    if (n == 1) { aim(0); return; }
    /** Certo à primeira, com dois lados: da raiz à junta [m] e daí à ponta. */
    const auto corner = [&](size_t m) {
        const float a = std::hypot(at[m].x - at[0].x, at[m].y - at[0].y), b = std::hypot(at[n].x - at[m].x, at[n].y - at[m].y);
        if (a < 1e-3f || b < 1e-3f) { aim(0); return; }
        const float far = std::max(std::fabs(a - b) + 1e-4f, std::min(a + b, std::hypot(x - at[0].x, y - at[0].y)));
        const float side = (at[m].x - at[0].x) * (at[n].y - at[0].y) - (at[m].y - at[0].y) * (at[n].x - at[0].x) > 0.f ? -1.f : 1.f;
        const float open = std::acos(std::max(-1.f, std::min(1.f, (a * a + far * far - b * b) / (2.f * a * far))));
        turn(0, std::remainder(std::atan2(y - at[0].y, x - at[0].x) + side * open - std::atan2(at[m].y - at[0].y, at[m].x - at[0].x), kTurn));
        aim(m);
    };
    if (want >= reach && n > 2) {  // não chega lá: toda esticada para esse lado
        for (size_t k = 0; k < n; ++k) turn(k, std::remainder(std::atan2(y - at[0].y, x - at[0].x) - std::atan2(at[k + 1].y - at[k].y, at[k + 1].x - at[k].x), kTurn));
        return;
    }
    if (n > 2 || tied) {
        if (std::hypot(at[n].x - at[0].x, at[n].y - at[0].y) > reach * 0.9999f && want < reach * 0.9999f)  // toda esticada não sabia para que lado dobrar
            for (size_t k = 1; k < n; ++k) { turn(k, 0.02f); if (std::hypot(at[n].x - at[0].x, at[n].y - at[0].y) > reach * 0.9999f) turn(k, -0.04f); }
        for (int round = 0; round < 40; ++round) {
            // cada osso ajuda na medida em que consegue; o amortecimento evita saltos quando está quase esticada
            float ex = x - at[n].x, ey = y - at[n].y;
            const float off = std::hypot(ex, ey), step = reach * 0.25f;
            if (off < reach * 1e-4f) break;
            if (off > step) { ex *= step / off; ey *= step / off; }
            float a = 0.f, b = 0.f, d = 0.f;
            std::vector<P> j(n);
            for (size_t k = 0; k < n; ++k) {
                j[k] = {at[k].y - at[n].y, at[n].x - at[k].x};
                if (r[c[k]].limited) {  // encostado ao limite e a pedir mais: não conta
                    const float now = std::remainder(poses[c[k]].angle, kTurn), way = j[k].x * ex + j[k].y * ey;
                    if ((now <= r[c[k]].low + 1e-5f && way < 0.f) || (now >= r[c[k]].high - 1e-5f && way > 0.f)) j[k] = {0.f, 0.f};
                }
                a += j[k].x * j[k].x; b += j[k].x * j[k].y; d += j[k].y * j[k].y;
            }
            const float soft = reach * reach * 0.002f;
            a += soft; d += soft;
            const float det = a * d - b * b;
            const float vx = (d * ex - b * ey) / det, vy = (a * ey - b * ex) / det;
            for (size_t k = 0; k < n; ++k) turn(k, std::max(-0.5f, std::min(0.5f, j[k].x * vx + j[k].y * vy)));
        }
    }
    if (!tied) corner(n / 2);
}
/** Vira a dobra da cadeia para o outro lado (o joelho para a frente ou para trás), sem tirar a ponta do sítio. */
inline void flip(const Rig& r, std::vector<motion::Pose>& poses, const std::vector<size_t>& c) {
    const std::vector<Place> was = places(r, poses);
    const Place &a = was[c.front()], &b = was[c.back()];
    const float line = std::atan2(b.y1 - a.y0, b.x1 - a.x0);
    for (const size_t k : c) {
        const float now = direction(places(r, poses)[k]);
        poses[k].angle = held(r[k], poses[k].angle + std::remainder(2.f * line - direction(was[k]) - now, kTurn));
    }
}

// ---------- a pose de um frame ----------
/** Como estão todos: [poses] já com o IK feito, e os alvos (alpha = quanto cada ponta está presa). */
struct Stance { std::vector<motion::Pose> poses, goals; };
inline float pinned(const Stance& s, int i) { return i < 0 ? 0.f : s.goals[static_cast<size_t>(i)].alpha; }
inline int parentOf(const Rig& r, size_t i) { return r[i].parent < 0 ? -1 : find(r, r[i].parent); }
/** Dá a [s] a forma que se guarda: o que sai de uma ponta presa mede-se com a folha. */
inline void loosen(const Rig& r, Stance& s, const std::vector<Place>& at) {
    for (size_t i = 0; i < r.size(); ++i) if (const int k = parentOf(r, i); pinned(s, k) > 0.f) s.poses[i].angle += pinned(s, k) * at[static_cast<size_t>(k)].turn;
}
/** O contrário, a resolver as pontas presas pelo caminho. */
inline void settle(const Rig& r, Stance& s) {
    std::vector<Place> at(r.size());
    for (size_t i = 0; i < r.size(); ++i) {
        const int k = parentOf(r, i);
        const float m = pinned(s, static_cast<int>(i));
        if (pinned(s, k) > 0.f) s.poses[i].angle -= pinned(s, k) * at[static_cast<size_t>(k)].turn;
        place(r, s.poses, i, at);
        if (m <= 0.f) continue;
        const std::vector<size_t> c = chain(r, i);
        pull(r, s.poses, c, at[i].x1 + (s.goals[i].dx - at[i].x1) * m, at[i].y1 + (s.goals[i].dy - at[i].y1) * m);
        for (size_t j = c.front(); j <= i; ++j) place(r, s.poses, j, at);
    }
}
/** A pose marcada, com as pontas presas no sítio e sem as molas: é nela que se mexe. */
inline Stance stanceAt(const Rig& r, float frame) {
    Stance s;
    s.poses.resize(r.size()); s.goals.resize(r.size());
    bool any = false;
    for (size_t i = 0; i < r.size(); ++i) {
        s.poses[i] = motion::at(r[i].move, frame);
        s.goals[i] = motion::at(r[i].goal, frame);
        if (r[i].goal.empty()) s.goals[i].alpha = 0.f;
        any = any || s.goals[i].alpha > 0.f;
    }
    if (any) settle(r, s);
    return s;
}
inline std::vector<Place> placesOf(const Rig& r, float frame) { return places(r, stanceAt(r, frame).poses); }
inline bool springy(const Rig& r) { return std::any_of(r.begin(), r.end(), [](const Bone& b) { return b.spring > 0.f; }); }
/**
 * As molas: a ponta persegue o sítio onde a pose a quer, como um peso numa mola, e o osso aponta para ela. Sai só do que veio antes,
 * por isso cada frame dá sempre o mesmo, seja qual for a ordem por que se veem. Numa fila de ossos soltos, os de trás demoram mais: faz onda.
 */
inline void sway(const Rig& r, float frame, std::vector<motion::Pose>& poses) {
    std::vector<int> depth(r.size(), -1);
    std::vector<char> tied(r.size(), 0);
    for (size_t i = 0; i < r.size(); ++i) if (!r[i].goal.empty()) for (const size_t k : chain(r, i)) tied[k] = 1;
    int most = -1;
    for (size_t i = 0; i < r.size(); ++i) if (r[i].spring > 0.f && !tied[i]) { const int k = parentOf(r, i); depth[i] = k >= 0 ? depth[static_cast<size_t>(k)] + 1 : 0; most = std::max(most, depth[i]); }
    if (most < 0) return;
    constexpr int kPast = 60;
    constexpr float kCalm = 0.32f;
    std::vector<std::vector<Place>> past;
    for (int k = 0; k <= kPast; ++k) {
        const float t = frame - static_cast<float>(k);
        if (t < 0.f && k) { past.push_back(placesOf(r, 0.f)); break; }
        past.push_back(k ? placesOf(r, t) : places(r, poses));
    }
    std::vector<Place> at(r.size());
    for (size_t i = 0; i < r.size(); ++i) {
        place(r, poses, i, at);
        if (depth[i] < 0) continue;
        const float period = (3.f + 17.f * std::min(1.f, r[i].spring)) * (1.f + 0.3f * static_cast<float>(depth[i])), w = kTurn / period, d = w * std::sqrt(1.f - kCalm * kCalm);
        const auto step = [&](float t) { return t <= 0.f ? 0.f : 1.f - std::exp(-kCalm * w * t) * (std::cos(d * t) + kCalm * w / d * std::sin(d * t)); };
        float x = 0.f, y = 0.f, all = 0.f;
        for (size_t k = 0; k < past.size(); ++k) {
            const bool last = k + 1 == past.size();
            const float now = (last ? 1.f : step(static_cast<float>(k) + 0.5f)) - (k ? step(static_cast<float>(k) - 0.5f) : 0.f);
            x += past[k][i].x1 * now; y += past[k][i].y1 * now; all += now;
        }
        x /= all; y /= all;
        if (std::hypot(x - at[i].x0, y - at[i].y0) < r[i].length() * 0.05f) continue;
        const float by = std::remainder(std::atan2(y - at[i].y0, x - at[i].x0) - direction(at[i]), kTurn);
        if (std::fabs(by) < 2e-4f) continue;  // parado é parado
        poses[i].angle = held(r[i], poses[i].angle + by);
        place(r, poses, i, at);
    }
}
/** O que se vê num frame, já com as molas ([still]: sem elas). */
inline std::vector<motion::Pose> posesAt(const Rig& r, float frame, bool still = false) {
    std::vector<motion::Pose> p = stanceAt(r, frame).poses;
    if (!still && springy(r)) sway(r, frame, p);
    return p;
}
inline std::vector<Place> placesAt(const Rig& r, float frame, bool still = false) { return places(r, posesAt(r, frame, still)); }

/** Para onde vai cada ponto da folha num frame. */
class Skin {
public:
    /** Só a malha, sem ossos a mexer. */
    explicit Skin(net::Ref net) : net_(std::move(net)) {}
    /** [only]: os ossos que mexem este desenho (os ids); vazio = todos. */
    Skin(const Rig& r, const std::vector<motion::Pose>& poses, const std::vector<int32_t>& only = {}, net::Ref net = nullptr) : net_(std::move(net)) {
        const bool some = std::any_of(r.begin(), r.end(), [&](const Bone& b) { return std::find(only.begin(), only.end(), b.id) != only.end(); });
        const std::vector<Place> at = places(r, poses);
        for (size_t i = 0; i < r.size(); ++i) {
            Part p;
            const Bone& b = r[i];
            if (some && std::find(only.begin(), only.end(), b.id) == only.end()) continue;
            const float len = std::max(1e-3f, b.length());
            p.x = b.x0; p.y = b.y0; p.ux = (b.x1 - b.x0) / len; p.uy = (b.y1 - b.y0) / len; p.len = len;
            p.more = at[i].stretch - 1.f;
            p.near = b.grip > 0.f ? 1.f / (b.grip * b.grip) : 1e4f;
            p.qc = std::cos(at[i].turn * 0.5f); p.qs = std::sin(at[i].turn * 0.5f);
            const float c = std::cos(at[i].turn), s = std::sin(at[i].turn);
            const float tx = at[i].x0 - (c * b.x0 - s * b.y0), ty = at[i].y0 - (s * b.x0 + c * b.y0);
            p.dx = tx * p.qc + ty * p.qs; p.dy = ty * p.qc - tx * p.qs;  // a translação vezes o conjugado de meia volta
            parts_.push_back(p);
            kin_.push_back({b.id, b.parent});
        }
    }
    /** O ponto (x, y) do desenho em repouso; devolve o osso que mais manda nele. */
    int apply(float x, float y, float* ox, float* oy) const {
        float mx = x, my = y;
        if (net_) net_->apply(x, y, &mx, &my);
        return carry(x, y, mx, my, ox, oy);
    }
    /** O mesmo ponto (x, y), que a malha levou para (mx, my): só falta os ossos levarem-no. */
    int carry(float x, float y, float mx, float my, float* ox, float* oy) const {
        if (parts_.empty()) { *ox = mx; *oy = my; return 0; }
        float w[kMost], all = 0.f;
        int most = 0;
        const size_t n = std::min(kMost, parts_.size());
        for (size_t i = 0; i < n; ++i) {
            const Part& p = parts_[i];
            const float dx = x - p.x, dy = y - p.y, t = std::max(0.f, std::min(p.len, dx * p.ux + dy * p.uy));
            const float ex = dx - t * p.ux, ey = dy - t * p.uy, d = (ex * ex + ey * ey + 0.25f) * p.near;
            w[i] = 1.f / (d * d * d);  // cai depressa: longe da junta manda um só
            all += w[i];
            if (w[i] > w[most]) most = static_cast<int>(i);
        }
        // um osso só se mistura à vontade com os vizinhos dele no esqueleto: um braço não puxa a cabeça só por lhe estar perto
        size_t some[kMost], many = 0;
        for (size_t i = 0; i < n; ++i) if ((w[i] /= all) > 1e-4f || static_cast<int>(i) == most) some[many++] = i;
        float share[kMost];
        all = 0.f;
        for (size_t a = 0; a < many; ++a) {
            float with = 0.f;
            for (size_t b = 0; b < many; ++b) with += w[some[b]] * (a == b || kin_[some[a]].second == kin_[some[b]].first || kin_[some[b]].second == kin_[some[a]].first ? 1.f : 0.05f);
            all += share[a] = w[some[a]] * with;
        }
        float px = mx, py = my, c = 0.f, s = 0.f, tx = 0.f, ty = 0.f;
        for (size_t a = 0; a < many; ++a) {
            const size_t i = some[a];
            const Part& p = parts_[i];
            const float k = share[a] / all, along = ((mx - p.x) * p.ux + (my - p.y) * p.uy) * p.more * k;
            px += p.ux * along; py += p.uy * along;
            c += k * p.qc; s += k * p.qs; tx += k * p.dx; ty += k * p.dy;
        }
        const float len = std::max(1e-6f, std::hypot(c, s));
        c /= len; s /= len; tx /= len; ty /= len;
        const float rc = c * c - s * s, rs = 2.f * c * s;
        *ox = rc * px - rs * py + tx * c - ty * s;
        *oy = rs * px + rc * py + tx * s + ty * c;
        return most;
    }
    /** Quantos caminhos diferentes há: um por osso, ou um só se é a malha sozinha. */
    size_t size() const { return std::max<size_t>(1, parts_.size()); }
    const net::Ref& net() const { return net_; }
    /** O caminho de quem só segue o osso [i]. */
    Xform alone(size_t i) const {
        if (parts_.empty()) return {};
        const Part& p = parts_[i];
        Xform o;
        o.angle = 2.f * std::atan2(p.qs, p.qc);
        o.ox = p.dx * p.qc - p.dy * p.qs; o.oy = p.dx * p.qs + p.dy * p.qc;
        if (p.more == 0.f) return o;
        const float along = std::atan2(p.uy, p.ux);
        return o.after(Xform::around(p.x, p.y, 1.f, along)).after(Xform::stretch(p.x, p.y, 1.f + p.more, 1.f)).after(Xform::around(p.x, p.y, 1.f, -along));
    }
    bool operator==(const Skin& o) const { return parts_ == o.parts_ && (net_ == o.net_ || (net_ && o.net_ && *net_ == *o.net_)); }
    /** Um número que muda quando a pose muda. */
    uint64_t mark() const {
        uint64_t h = 1469598103934665603ull;
        for (const Part& p : parts_) for (const float v : {p.x, p.y, p.ux, p.uy, p.len, p.more, p.qc, p.qs, p.dx, p.dy, p.near}) h = (h ^ static_cast<uint64_t>(static_cast<int64_t>(std::lround(static_cast<double>(v) * 4096.)))) * 1099511628211ull;
        if (net_) h = net_->mark(h);
        return h | 1u;
    }

private:
    struct Part {
        float x, y, ux, uy, len, more, qc, qs, dx, dy, near;
        bool operator==(const Part& o) const { return x == o.x && y == o.y && ux == o.ux && uy == o.uy && len == o.len && more == o.more && qc == o.qc && qs == o.qs && dx == o.dx && dy == o.dy && near == o.near; }
    };
    std::vector<Part> parts_;
    net::Ref net_;  // vazio = sem malha, ou em repouso
    std::vector<std::pair<int, int>> kin_;  // de cada um: ele e o osso de que sai
};
using Ref = std::shared_ptr<const Skin>;  // vazio = em repouso
inline bool same(const Ref& a, const Ref& b) { return a == b || (a && b && *a == *b); }

/** A pose do frame [frame]; vazia se não há ossos ou se estão todos em repouso. */
inline Ref skinAt(const Rig& r, float frame, bool still = false, const std::vector<int32_t>& only = {}, net::Ref net = nullptr) {
    const auto bare = [&]() -> Ref { return net ? std::make_shared<const Skin>(net) : nullptr; };
    if (timeline(r).empty()) return bare();
    const std::vector<motion::Pose> p = posesAt(r, frame, still);
    if (std::all_of(p.begin(), p.end(), [](const motion::Pose& q) { return q.still(); })) return bare();
    return std::make_shared<const Skin>(r, p, only, std::move(net));
}

// ---------- mexer nos ossos ----------
/** Marca a pose de todos no frame [at]. */
inline void put(Rig& r, int32_t at, Stance s) {
    const std::vector<Place> now = places(r, s.poses);
    loosen(r, s, now);
    for (size_t i = 0; i < r.size(); ++i) {
        motion::put(r[i].move, at, s.poses[i]);
        if (r[i].goal.empty()) continue;
        if (s.goals[i].alpha <= 0.f) { s.goals[i].dx = now[i].x1; s.goals[i].dy = now[i].y1; }  // solta: o alvo fica onde a ponta está
        motion::put(r[i].goal, at, s.goals[i]);
    }
}
inline void put(Rig& r, int32_t at, const std::vector<motion::Pose>& poses) {
    Stance s = stanceAt(r, static_cast<float>(at));
    s.poses = poses;
    put(r, at, std::move(s));
}
/** O dedo mexeu em [now], que antes estava como [was]: as pontas presas voltam ao sítio delas, e o que sai delas não roda. */
inline void hold(const Rig& r, const Stance& was, Stance& now) {
    loosen(r, now, places(r, was.poses));
    settle(r, now);
}
/** Prende à folha a ponta do osso [i], onde está agora, ou solta-a: do frame [at] em diante. */
inline void pin(Rig& r, size_t i, int32_t at, bool on) {
    if (r[i].move.find(at) < 0) put(r, at, stanceAt(r, static_cast<float>(at)));
    std::vector<Stance> all;
    for (const motion::Key& k : timeline(r).keys) all.push_back(stanceAt(r, static_cast<float>(k.at)));
    const motion::Motion marks = timeline(r);
    if (r[i].goal.empty()) { r[i].goal = marks; r[i].goal.px = r[i].goal.py = 0.f; for (motion::Key& k : r[i].goal.keys) { k.pose = {}; k.pose.alpha = 0.f; } }
    for (size_t n = 0; n < marks.keys.size(); ++n) {
        if (marks.keys[n].at >= at) {
            const Place p = places(r, all[n].poses)[i];
            all[n].goals[i] = {};
            all[n].goals[i].dx = p.x1; all[n].goals[i].dy = p.y1; all[n].goals[i].alpha = on ? 1.f : 0.f;
        }
        put(r, marks.keys[n].at, all[n]);
    }
    if (std::all_of(r[i].goal.keys.begin(), r[i].goal.keys.end(), [](const motion::Key& k) { return k.pose.alpha <= 0.f; })) r[i].goal = {};
}
/** O par de cada osso, do outro lado do corpo (braço com braço, perna com perna); o próprio, se não tem. */
inline std::vector<size_t> pairs(const Rig& r) {
    std::vector<size_t> out(r.size());
    for (size_t i = 0; i < r.size(); ++i) out[i] = i;
    const auto below = [&](size_t i) { int n = 0; for (size_t k = i + 1; k < r.size(); ++k) for (int p = static_cast<int>(k); p >= 0; p = parentOf(r, static_cast<size_t>(p))) if (p == static_cast<int>(i)) { ++n; break; } return n; };
    std::vector<char> done(r.size(), 0);
    // por cada osso de trás (e o par dele), os que saem dali: primeiro os que mais se parecem
    for (int up = -1; up < static_cast<int>(r.size()); ++up) {
        const int other = up < 0 ? -1 : static_cast<int>(out[static_cast<size_t>(up)]);
        struct Match { float cost; size_t a, b; };
        std::vector<Match> all;
        for (size_t i = 0; i < r.size(); ++i) for (size_t k = 0; k < r.size(); ++k) {
            if (i == k || done[i] || done[k] || parentOf(r, i) != up || parentOf(r, k) != other || (other == up && k < i)) continue;
            float cost = std::fabs(std::log(std::max(1e-3f, r[i].length()) / std::max(1e-3f, r[k].length()))) + 0.3f * static_cast<float>(std::abs(below(i) - below(k)));
            if (up >= 0) {
                const Bone &p = r[static_cast<size_t>(up)], &q = r[static_cast<size_t>(other)];
                cost += 0.5f * std::fabs(std::hypot(r[i].x0 - p.x0, r[i].y0 - p.y0) - std::hypot(r[k].x0 - q.x0, r[k].y0 - q.y0)) / std::max(1e-3f, p.length());
            }
            if (cost < 0.45f) all.push_back({cost, i, k});
        }
        std::stable_sort(all.begin(), all.end(), [](const Match& x, const Match& y) { return x.cost < y.cost; });
        for (const Match& m : all) if (!done[m.a] && !done[m.b]) { done[m.a] = done[m.b] = 1; out[m.a] = m.b; out[m.b] = m.a; }
    }
    return out;
}
/** Cada membro fica como estava o do outro lado: metade de um passo faz a outra metade. [mirror]: e o corpo todo vira-se, como num espelho. */
inline std::vector<motion::Pose> swapped(const Rig& r, const std::vector<motion::Pose>& poses, bool mirror) {
    const std::vector<size_t> pair = pairs(r);
    const std::vector<Place> was = places(r, poses);
    std::vector<motion::Pose> out = poses;
    std::vector<Place> at(r.size());
    for (size_t i = 0; i < r.size(); ++i) {
        const size_t k = pair[i];
        out[i].scale = poses[k].scale;
        if (r[i].parent >= 0) { out[i].dx = poses[k].dx; out[i].dy = poses[k].dy; }
        if (mirror) out[i].dx = -out[i].dx;
        place(r, out, i, at);
        const float to = mirror ? kTurn * 0.5f - direction(was[k]) : direction(was[k]);
        out[i].angle = held(r[i], out[i].angle + std::remainder(to - direction(at[i]), kTurn));
        place(r, out, i, at);
    }
    return out;
}
/** Um esqueleto de pessoa inteiro, de frente, do tamanho da caixa: a bacia é a raiz, e dela saem o tronco e as duas pernas. */
inline int add(Rig& r, int parent, float x0, float y0, float x1, float y1);
inline Rig person(float x0, float y0, float x1, float y1) {
    const float h = std::max(40.f, y1 - y0), cx = (x0 + x1) * 0.5f, side = std::max(h * 0.14f, std::min(h * 0.5f, (x1 - x0) * 0.5f));
    Rig r;
    const auto X = [&](float u) { return cx + u * h; };
    const auto Y = [&](float v) { return y0 + v * h; };
    const int hip = add(r, -1, X(0), Y(0.52f), X(0), Y(0.57f));
    const int waist = add(r, hip, X(0), Y(0.52f), X(0), Y(0.36f)), chest = add(r, waist, X(0), Y(0.36f), X(0), Y(0.2f));
    add(r, chest, X(0), Y(0.2f), X(0), Y(0.02f));
    for (const float s : {-1.f, 1.f}) {
        const float hand = cx + s * side * 0.95f, arm = cx + s * h * 0.09f;
        const int up = add(r, chest, arm, Y(0.23f), arm + (hand - arm) * 0.5f, Y(0.385f)), low = add(r, up, arm + (hand - arm) * 0.5f, Y(0.385f), arm + (hand - arm) * 0.86f, Y(0.52f));
        add(r, low, arm + (hand - arm) * 0.86f, Y(0.52f), hand, Y(0.58f));
    }
    for (const float s : {-1.f, 1.f}) {
        const int thigh = add(r, hip, X(s * 0.055f), Y(0.55f), X(s * 0.075f), Y(0.755f)), shin = add(r, thigh, X(s * 0.075f), Y(0.755f), X(s * 0.07f), Y(0.95f));
        add(r, shin, X(s * 0.07f), Y(0.95f), X(s * 0.13f), Y(0.985f));
    }
    return r;
}
/** Um osso novo, com os keyframes dos outros (quieto em todos). Devolve o id; -1 = não coube ou é pequeno de mais. */
inline int32_t add(Rig& r, int32_t parent, float x0, float y0, float x1, float y1) {
    if (r.size() >= kMost || std::hypot(x1 - x0, y1 - y0) < kShortest) return -1;
    Bone b;
    for (const Bone& o : r) b.id = std::max(b.id, o.id + 1);
    b.parent = find(r, parent) < 0 ? -1 : parent;
    b.x0 = x0; b.y0 = y0; b.x1 = x1; b.y1 = y1;
    b.move = timeline(r);
    b.move.px = b.move.py = 0.f;
    for (motion::Key& k : b.move.keys) k.pose = {};
    r.push_back(std::move(b));
    return r.back().id;
}
/** Tira um osso; os que dependiam dele passam para o de trás. */
inline bool remove(Rig& r, int32_t id) {
    const int i = find(r, id);
    if (i < 0) return false;
    const int32_t up = r[static_cast<size_t>(i)].parent;
    for (Bone& b : r) if (b.parent == id) b.parent = up;
    r.erase(r.begin() + i);
    return true;
}
/** Roda o osso [i] para a ponta ficar virada para (x, y), pelo caminho mais curto a partir de como está. */
inline void aim(const Rig& r, std::vector<motion::Pose>& poses, size_t i, float x, float y) {
    const Place p = places(r, poses)[i];
    if (std::hypot(x - p.x0, y - p.y0) < 1e-3f) return;
    poses[i].angle += std::remainder(std::atan2(y - p.y0, x - p.x0) - std::atan2(p.y1 - p.y0, p.x1 - p.x0), 6.2831853f);
}
/** Leva a ponta do osso [i] a (x, y), a dobrar a cadeia dele. */
inline void reach(const Rig& r, std::vector<motion::Pose>& poses, size_t i, float x, float y) { pull(r, poses, chain(r, i), x, y); }
/** Estica ou encolhe o osso [i] até a ponta ficar em (x, y). */
inline void stretch(const Rig& r, std::vector<motion::Pose>& poses, size_t i, float x, float y) {
    aim(r, poses, i, x, y);
    const Place p = places(r, poses)[i];
    poses[i].scale = std::max(0.1f, std::min(8.f, std::hypot(x - p.x0, y - p.y0) / std::max(1e-3f, r[i].length())));
}
/** Leva o osso [i] e tudo o que depende dele para (x, y). */
inline void carry(const Rig& r, std::vector<motion::Pose>& poses, size_t i, float x, float y) {
    const std::vector<Place> at = places(r, poses);
    float dx = x - at[i].x0, dy = y - at[i].y0;
    const int k = r[i].parent < 0 ? -1 : find(r, r[i].parent);
    if (k >= 0) {
        const Bone& a = r[static_cast<size_t>(k)];
        const Place& q = at[static_cast<size_t>(k)];
        const float c = std::cos(q.turn), s = std::sin(q.turn), u = c * dx + s * dy, v = c * dy - s * dx;
        const float len = std::max(1e-3f, a.length()), ux = (a.x1 - a.x0) / len, uy = (a.y1 - a.y0) / len, less = (u * ux + v * uy) * (1.f / q.stretch - 1.f);
        dx = u + ux * less; dy = v + uy * less;
    }
    poses[i].dx += dx; poses[i].dy += dy;
}

/** O que veio de um ficheiro, posto em ordem: cada um depois daquele de que depende, e todos com os mesmos keyframes. */
inline void tidy(Rig& r) {
    Rig in, out;
    for (Bone& b : r) {
        bool fine = b.id >= 0 && find(in, b.id) < 0 && in.size() < kMost;
        for (const float v : {b.x0, b.y0, b.x1, b.y1}) fine = fine && std::isfinite(v) && std::fabs(v) <= motion::kFar;
        if (!std::isfinite(b.low) || !std::isfinite(b.high)) { b.low = -1.f; b.high = 1.f; }
        b.low = std::max(-3.1415f, std::min(3.1415f, b.low)); b.high = std::max(b.low, std::min(3.1415f, b.high));
        b.grip = std::isfinite(b.grip) ? std::max(0.f, std::min(4.f, b.grip)) : 1.f;
        b.spring = std::isfinite(b.spring) ? std::max(0.f, std::min(1.f, b.spring)) : 0.f;
        if (fine) { motion::tidy(b.move); motion::tidy(b.goal); in.push_back(std::move(b)); }
    }
    for (Bone& b : in) if (find(in, b.parent) < 0) b.parent = -1;
    while (!in.empty()) {
        auto next = std::find_if(in.begin(), in.end(), [&](const Bone& b) { return b.parent < 0 || find(out, b.parent) >= 0; });
        if (next == in.end()) { next = in.begin(); next->parent = -1; }  // andavam em roda
        out.push_back(std::move(*next));
        in.erase(next);
    }
    std::vector<int32_t> all;
    for (const Bone& b : out) for (const motion::Key& k : b.move.keys) all.push_back(k.at);
    for (const int32_t at : all) for (Bone& b : out) if (b.move.find(at) < 0) motion::put(b.move, at, motion::at(b.move, static_cast<float>(at)));
    for (Bone& b : out) if (!b.goal.empty()) {
        for (const int32_t at : all) if (b.goal.find(at) < 0) motion::put(b.goal, at, motion::at(b.goal, static_cast<float>(at)));
        b.goal.keys.erase(std::remove_if(b.goal.keys.begin(), b.goal.keys.end(), [&](const motion::Key& k) { return b.move.find(k.at) < 0; }), b.goal.keys.end());
    }
    for (Bone& b : out) for (motion::Motion* m : {&b.move, &b.goal}) for (size_t i = 0; i < m->keys.size(); ++i) m->keys[i].ease = out.front().move.keys[i].ease;
    r = std::move(out);
}

}  // namespace studio::bones
