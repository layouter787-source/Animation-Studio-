// Os ossos de uma camada: dobram o desenho sem o alterar. Cada osso tem um sítio de repouso, feito sobre o desenho, e o movimento dele
// é o de todas as coisas (studio_motion.hpp): o ângulo, quanto andou e quanto esticou, em keyframes que são frames da animação.
//
// Uma pose marca todos os ossos ao mesmo tempo: os keyframes deles estão sempre nos mesmos frames, e na barra são um só. Guardam-se em
// cada camada (pdoc::Layer::bones), e valem para todos os desenhos dela: pode-se animar com ossos e continuar a desenhar frame a frame.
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
#include "studio_xform.hpp"

namespace studio::bones {

constexpr size_t kMost = 64;
constexpr float kShortest = 4.f;  // na folha

struct Bone {
    int32_t id = 0;
    int32_t parent = -1;                       // o id do osso de que depende; -1 = nenhum
    float x0 = 0.f, y0 = 0.f, x1 = 0.f, y1 = 0.f;  // em repouso, na folha: de onde roda e a ponta
    motion::Motion move;                       // em cada keyframe: angle e scale são dele; dx e dy, quanto andou visto do osso de que depende
    float length() const { return std::hypot(x1 - x0, y1 - y0); }
    bool operator==(const Bone& o) const { return id == o.id && parent == o.parent && x0 == o.x0 && y0 == o.y0 && x1 == o.x1 && y1 == o.y1 && move == o.move; }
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
inline std::vector<Place> places(const Rig& r, const std::vector<motion::Pose>& poses) {
    std::vector<Place> out(r.size());
    for (size_t i = 0; i < r.size(); ++i) {
        const Bone& b = r[i];
        const motion::Pose& p = poses[i];
        Place& o = out[i];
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
    return out;
}
inline std::vector<motion::Pose> posesAt(const Rig& r, float frame) {
    std::vector<motion::Pose> p(r.size());
    for (size_t i = 0; i < r.size(); ++i) p[i] = motion::at(r[i].move, frame);
    return p;
}
inline std::vector<Place> placesAt(const Rig& r, float frame) { return places(r, posesAt(r, frame)); }

/** Para onde vai cada ponto da folha num frame. */
class Skin {
public:
    Skin(const Rig& r, const std::vector<motion::Pose>& poses) {
        const std::vector<Place> at = places(r, poses);
        for (size_t i = 0; i < r.size(); ++i) {
            Part p;
            const Bone& b = r[i];
            const float len = std::max(1e-3f, b.length());
            p.x = b.x0; p.y = b.y0; p.ux = (b.x1 - b.x0) / len; p.uy = (b.y1 - b.y0) / len; p.len = len;
            p.more = at[i].stretch - 1.f;
            p.qc = std::cos(at[i].turn * 0.5f); p.qs = std::sin(at[i].turn * 0.5f);
            const float c = std::cos(at[i].turn), s = std::sin(at[i].turn);
            const float tx = at[i].x0 - (c * b.x0 - s * b.y0), ty = at[i].y0 - (s * b.x0 + c * b.y0);
            p.dx = tx * p.qc + ty * p.qs; p.dy = ty * p.qc - tx * p.qs;  // a translação vezes o conjugado de meia volta
            parts_.push_back(p);
        }
    }
    /** O ponto (x, y) do desenho em repouso; devolve o osso que mais manda nele. */
    int apply(float x, float y, float* ox, float* oy) const {
        float w[kMost], all = 0.f;
        int most = 0;
        const size_t n = std::min(kMost, parts_.size());
        for (size_t i = 0; i < n; ++i) {
            const Part& p = parts_[i];
            const float dx = x - p.x, dy = y - p.y, t = std::max(0.f, std::min(p.len, dx * p.ux + dy * p.uy));
            const float ex = dx - t * p.ux, ey = dy - t * p.uy, d = ex * ex + ey * ey + 0.25f;
            w[i] = 1.f / (d * d * d);  // cai depressa: longe da junta manda um só
            all += w[i];
            if (w[i] > w[most]) most = static_cast<int>(i);
        }
        float px = x, py = y, c = 0.f, s = 0.f, tx = 0.f, ty = 0.f;
        for (size_t i = 0; i < n; ++i) {
            const Part& p = parts_[i];
            const float k = w[i] / all, along = ((x - p.x) * p.ux + (y - p.y) * p.uy) * p.more * k;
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
    size_t size() const { return parts_.size(); }
    /** O caminho de quem só segue o osso [i]. */
    Xform alone(size_t i) const {
        const Part& p = parts_[i];
        Xform o;
        o.angle = 2.f * std::atan2(p.qs, p.qc);
        o.ox = p.dx * p.qc - p.dy * p.qs; o.oy = p.dx * p.qs + p.dy * p.qc;
        if (p.more == 0.f) return o;
        const float along = std::atan2(p.uy, p.ux);
        return o.after(Xform::around(p.x, p.y, 1.f, along)).after(Xform::stretch(p.x, p.y, 1.f + p.more, 1.f)).after(Xform::around(p.x, p.y, 1.f, -along));
    }
    bool operator==(const Skin& o) const { return parts_ == o.parts_; }
    /** Um número que muda quando a pose muda. */
    uint64_t mark() const {
        uint64_t h = 1469598103934665603ull;
        for (const Part& p : parts_) for (const float v : {p.x, p.y, p.ux, p.uy, p.len, p.more, p.qc, p.qs, p.dx, p.dy}) h = (h ^ static_cast<uint64_t>(static_cast<int64_t>(std::lround(static_cast<double>(v) * 4096.)))) * 1099511628211ull;
        return h | 1u;
    }

private:
    struct Part {
        float x, y, ux, uy, len, more, qc, qs, dx, dy;
        bool operator==(const Part& o) const { return x == o.x && y == o.y && ux == o.ux && uy == o.uy && len == o.len && more == o.more && qc == o.qc && qs == o.qs && dx == o.dx && dy == o.dy; }
    };
    std::vector<Part> parts_;
};
using Ref = std::shared_ptr<const Skin>;  // vazio = em repouso
inline bool same(const Ref& a, const Ref& b) { return a == b || (a && b && *a == *b); }

/** A pose do frame [frame]; vazia se não há ossos ou se estão todos em repouso. */
inline Ref skinAt(const Rig& r, float frame) {
    if (timeline(r).empty()) return nullptr;
    const std::vector<motion::Pose> p = posesAt(r, frame);
    if (std::all_of(p.begin(), p.end(), [](const motion::Pose& q) { return q.still(); })) return nullptr;
    return std::make_shared<const Skin>(r, p);
}

// ---------- mexer nos ossos ----------
/** Marca a pose de todos no frame [at]. */
inline void put(Rig& r, int32_t at, const std::vector<motion::Pose>& poses) {
    for (size_t i = 0; i < r.size(); ++i) motion::put(r[i].move, at, poses[i]);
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
/** Leva a ponta do osso [i] a (x, y) dobrando também o de trás, como uma perna; a dobra fica para o lado para onde já estava. */
inline void reach(const Rig& r, std::vector<motion::Pose>& poses, size_t i, float x, float y) {
    const int k = r[i].parent < 0 ? -1 : find(r, r[i].parent);
    if (k < 0) { aim(r, poses, i, x, y); return; }
    const size_t up = static_cast<size_t>(k);
    const std::vector<Place> at = places(r, poses);
    const float ax = at[up].x0, ay = at[up].y0, bx = at[i].x0, by = at[i].y0;
    const float a = std::hypot(bx - ax, by - ay), b = std::hypot(at[i].x1 - bx, at[i].y1 - by);
    if (a < 1e-3f || b < 1e-3f) { aim(r, poses, i, x, y); return; }
    const float far = std::max(std::fabs(a - b) + 1e-3f, std::min(a + b - 1e-3f, std::hypot(x - ax, y - ay)));
    const float side = (bx - ax) * (at[i].y1 - ay) - (by - ay) * (at[i].x1 - ax) >= 0.f ? -1.f : 1.f;
    const float corner = std::acos(std::max(-1.f, std::min(1.f, (a * a + far * far - b * b) / (2.f * a * far))));
    const float to = std::atan2(y - ay, x - ax) + side * corner;
    poses[up].angle += std::remainder(to - std::atan2(by - ay, bx - ax), 6.2831853f);
    aim(r, poses, i, x, y);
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
        if (fine) { motion::tidy(b.move); in.push_back(std::move(b)); }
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
    for (Bone& b : out) for (size_t i = 0; i < b.move.keys.size(); ++i) b.move.keys[i].ease = out.front().move.keys[i].ease;
    r = std::move(out);
}

}  // namespace studio::bones
