// O barro: uma peça com muitos pontos que se empurra com pincéis. Só contas, sem ecrã. Os pontos estão arrumados em blocos com uma caixa à volta: um toque
// só olha para os blocos onde o pincel chega, e refaz a luz só do que mexeu. Por isso custa o mesmo numa peça pequena e numa de cem mil pontos.
// Tudo no espaço da peça já com o tamanho dela (sem a rotação nem o lugar), para o pincel ser redondo mesmo numa peça esticada.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numeric>
#include <utility>
#include <vector>

#include "studio_relief.hpp"
#include "studio_scenery.hpp"
#include "studio_solid.hpp"

namespace studio::sculpt {

using solid::Mesh;

/** Os que levam o que agarram, em vez de irem deixando toques. */
inline bool hauls(Brush b) { return b == Brush::Grab || b == Brush::Pull; }
struct Tip {
    Brush brush = Brush::Clay;
    float radius = 0.2f, force = 0.5f;  // [force]: 0 a 1
    bool invert = false;                // tirar em vez de pôr
    int mirror = 0;                     // os eixos com simetria, um por bit
};
struct Hit { Vec at, normal; float far = -1.f; };
/** De quanto em quanto se dá um toque, em raios do pincel. */
constexpr float kEvery = 0.15f;

class Clay {
public:
    /** Prepara [m], esticada por [size]. [mask]: o que está protegido em cada ponto (0 a 255), ou vazio. */
    Clay(const Mesh& m, Vec size, const std::vector<uint8_t>& mask = {}) : size_{part(size.x), part(size.y), part(size.z)} {
        const size_t n = m.at.size();
        from_.resize(n);
        std::iota(from_.begin(), from_.end(), 0u);
        std::vector<Vec> p(n);
        for (size_t i = 0; i < n; ++i) p[i] = grown(m.at[i]);
        split(p, 0, n);
        std::vector<uint32_t> now(n);
        for (size_t i = 0; i < n; ++i) now[from_[i]] = static_cast<uint32_t>(i);
        at_.resize(n); normal_.resize(n); mask_.assign(n, 0.f);
        for (size_t i = 0; i < n; ++i) { at_[i] = p[from_[i]]; if (mask.size() == n) mask_[i] = static_cast<float>(mask[from_[i]]) / 255.f; }
        std::vector<uint32_t>& home = home_;
        home.resize(n);
        for (size_t b = 0; b < blocks_.size(); ++b) for (uint32_t i = blocks_[b].v0; i < blocks_[b].v1; ++i) home[i] = static_cast<uint32_t>(b);
        // os triângulos, arrumados pelos mesmos blocos
        struct Tri { std::array<uint32_t, 3> v; int paint; };
        std::vector<Tri> all;
        std::vector<std::array<int, 3>> t;
        const bool flipped = size_.x * size_.y * size_.z < 0;
        for (const solid::Face& f : m.faces) {
            t.clear();
            solid::triangles(m, f, &t);
            for (const auto& c : t) { Tri q{{now[static_cast<size_t>(c[0])], now[static_cast<size_t>(c[1])], now[static_cast<size_t>(c[2])]}, f.paint}; if (flipped) std::swap(q.v[1], q.v[2]); all.push_back(q); }
        }
        std::vector<uint32_t> count(blocks_.size() + 1, 0);
        for (const Tri& q : all) ++count[home[q.v[0]] + 1];
        for (size_t b = 0; b < blocks_.size(); ++b) { count[b + 1] += count[b]; blocks_[b].t0 = count[b]; blocks_[b].t1 = count[b + 1]; }
        tri_.resize(all.size()); paint_.resize(all.size()); block_.resize(all.size()); face_.resize(all.size());
        for (const Tri& q : all) { const uint32_t b = home[q.v[0]], i = count[b]++; tri_[i] = q.v; paint_[i] = q.paint; block_[i] = b; }
        // à volta de cada ponto
        about_.assign(n + 1, 0);
        for (const auto& q : tri_) for (const uint32_t v : q) ++about_[v + 1];
        for (size_t i = 0; i < n; ++i) about_[i + 1] += about_[i];
        around_.resize(tri_.size() * 3);
        std::vector<uint32_t> next(about_.begin(), about_.end() - 1);
        for (size_t i = 0; i < tri_.size(); ++i) for (const uint32_t v : tri_[i]) around_[next[v]++] = static_cast<uint32_t>(i);
        near_.assign(n + 1, 0);
        std::vector<uint32_t> few;
        for (size_t i = 0; i < n; ++i) {
            few.clear();
            for (uint32_t k = about_[i]; k < about_[i + 1]; ++k) for (const uint32_t v : tri_[around_[k]]) if (v != i) few.push_back(v);
            std::sort(few.begin(), few.end());
            few.erase(std::unique(few.begin(), few.end()), few.end());
            next_.insert(next_.end(), few.begin(), few.end());
            near_[i + 1] = static_cast<uint32_t>(next_.size());
        }
        seenV_.assign(n, 0); seenT_.assign(tri_.size(), 0); seenB_.assign(blocks_.size(), 0);
        double edge = 0;
        size_t many = 0;
        for (size_t i = 0; i < n; i += 1 + n / 2000) for (uint32_t k = near_[i]; k < near_[i + 1]; ++k) { edge += solid::length(at_[i] - at_[next_[k]]); ++many; }
        edge_ = many ? static_cast<float>(edge / static_cast<double>(many)) : 0.f;
        live_.index.reserve(tri_.size() * 3);
        std::vector<int> paints(paint_);
        std::sort(paints.begin(), paints.end());
        paints.erase(std::unique(paints.begin(), paints.end()), paints.end());
        for (const int c : paints) {
            const size_t first = live_.index.size();
            for (size_t i = 0; i < tri_.size(); ++i) if (paint_[i] == c) live_.index.insert(live_.index.end(), tri_[i].begin(), tri_[i].end());
            live_.runs.push_back({c, first, live_.index.size() - first});
        }
        live_.dots.resize(n);
        static uint64_t forms = 0;
        live_.form = ++forms;
        settle();
    }

    size_t points() const { return at_.size(); }
    size_t triangles() const { return tri_.size(); }
    const std::vector<Vec>& at() const { return at_; }
    const std::vector<Vec>& normals() const { return normal_; }
    float masked(size_t i) const { return mask_[i]; }
    /** O tamanho médio de uma aresta. */
    float edge() const { return edge_; }
    /** O que a GPU pinta; muda de número ([stir]) quando alguma coisa mexe. */
    const scenery::Live& live() const { return live_; }
    void box(Vec* lo, Vec* hi) const {
        *lo = {1e30f, 1e30f, 1e30f}; *hi = {-1e30f, -1e30f, -1e30f};
        for (const Block& b : blocks_) grow(lo, hi, b.lo, b.hi);
    }

    /** Onde uma linha de vista toca primeiro no barro. */
    bool ray(Vec from, Vec to, Hit* out) const {
        float best = 1e30f;
        size_t who = tri_.size();
        const Vec inv{1.f / keep(to.x), 1.f / keep(to.y), 1.f / keep(to.z)};
        for (const Block& b : blocks_) {
            const float x0 = (b.lo.x - from.x) * inv.x, x1 = (b.hi.x - from.x) * inv.x, y0 = (b.lo.y - from.y) * inv.y, y1 = (b.hi.y - from.y) * inv.y, z0 = (b.lo.z - from.z) * inv.z, z1 = (b.hi.z - from.z) * inv.z;
            const float in = std::max({std::min(x0, x1), std::min(y0, y1), std::min(z0, z1), 0.f}), end = std::min({std::max(x0, x1), std::max(y0, y1), std::max(z0, z1), best});
            if (in > end) continue;
            for (uint32_t i = b.t0; i < b.t1; ++i) {
                const auto& t = tri_[i];
                const Vec a = at_[t[0]], u = at_[t[1]] - a, v = at_[t[2]] - a, p = cross(to, v);
                const float d = dot(u, p);
                if (std::fabs(d) < 1e-20f) continue;
                const Vec s = from - a, q = cross(s, u);
                const float k = 1.f / d, x = dot(s, p) * k, y = dot(to, q) * k, far = dot(v, q) * k;
                if (x < -1e-4f || y < -1e-4f || x + y > 1.0001f || far <= 0 || far >= best) continue;
                best = far; who = i;
            }
        }
        if (who == tri_.size()) return false;
        if (out) { out->at = from + to * best; out->far = best; out->normal = solid::way(face_[who]); if (dot(out->normal, to) > 0) out->normal = out->normal * -1.f; }
        return true;
    }

    // ---------- os traços ----------
    /** Começa um traço em [h]. */
    void begin(const Tip& tip, const Hit& h) {
        tip_ = tip; hub_ = h.at; dragged_ = {};
        changed_ = false;
        ++stroke_; way_ = 0; dabs_ = 0; ink_.clear();
        held_.clear();
        if (tip_.brush == Brush::Grab) for (const int s : sides()) {
            Held g;
            g.side = s;
            gather(turned(h.at, s), tip_.radius);
            const float part = share(h.at, s);
            for (const Near& q : close_) g.dots.push_back({q.i, soft(q.far) * (1.f - mask_[q.i]) * part, at_[q.i]});
            held_.push_back(std::move(g));
        }
    }
    /** Um toque em [h] (os pincéis que não agarram). */
    void dab(const Hit& h) {
        if (embosses(tip_.brush)) { emboss(h); settle(moved_); moved_.clear(); return; }
        for (const int s : sides()) press(turned(h.at, s), turned(h.normal, s), tip_.force * share(h.at, s));
        settle(moved_);
        moved_.clear();
    }
    /** O dedo andou [by] desde a última vez (os que agarram). */
    void haul(Vec by) {
        const float k = std::min(1.f, tip_.force * 2.f);
        if (tip_.brush == Brush::Grab) {
            dragged_ = dragged_ + by * k;
            ++round_;
            for (const Held& g : held_) for (const Kept& d : g.dots) if (seenV_[d.i] != round_) { seenV_[d.i] = round_; at_[d.i] = d.was; moved_.push_back(d.i); }
            for (const Held& g : held_) { const Vec w = turned(dragged_, g.side); for (const Kept& d : g.dots) at_[d.i] = at_[d.i] + w * d.k; }
        } else {
            // puxar uma ponta: agarra outra vez a cada passo, e o centro vai com ela
            const int steps = std::max(1, std::min(24, static_cast<int>(std::ceil(solid::length(by) / std::max(1e-6f, tip_.radius * 0.2f)))));
            for (int i = 0; i < steps; ++i) {
                const Vec w = by * (k / static_cast<float>(steps));
                push_.clear();
                for (const int s : sides()) { gather(turned(hub_, s), tip_.radius); const Vec q = turned(w, s) * share(hub_, s); for (const Near& d : close_) push_.push_back({d.i, q * (soft(d.far) * (1.f - mask_[d.i]))}); }
                for (const Push& p : push_) { at_[p.i] = at_[p.i] + p.by; moved_.push_back(p.i); }
                hub_ = hub_ + w;
                ++round_;
                refit(moved_);
            }
        }
        changed_ = changed_ || !moved_.empty();
        settle(moved_);
        moved_.clear();
    }
    /** O traço mudou alguma coisa? */
    bool changed() const { return changed_; }

    // ---------- a máscara ----------
    void mask(float v) { for (float& m : mask_) m = v; settle(); }
    void turnMask() { for (float& m : mask_) m = 1.f - m; settle(); }
    bool anyMask() const { return std::any_of(mask_.begin(), mask_.end(), [](float m) { return m > 0.002f; }); }
    /** Na ordem dos pontos da peça. */
    std::vector<uint8_t> maskOut() const { std::vector<uint8_t> o(mask_.size()); for (size_t i = 0; i < o.size(); ++i) o[from_[i]] = static_cast<uint8_t>(std::lround(mask_[i] * 255.f)); return o; }

    // ---------- de e para a peça ----------
    /** Os pontos, na ordem e no tamanho da peça de onde veio. */
    std::vector<Vec> out() const { std::vector<Vec> o(at_.size()); for (size_t i = 0; i < o.size(); ++i) o[from_[i]] = {at_[i].x / size_.x, at_[i].y / size_.y, at_[i].z / size_.z}; return o; }
    /** Volta a pôr os pontos de [m] (desfazer): a mesma peça, com as mesmas faces. */
    void put(const Mesh& m, const std::vector<uint8_t>& mask) {
        for (size_t i = 0; i < at_.size(); ++i) { at_[i] = grown(m.at[from_[i]]); mask_[i] = mask.size() == at_.size() ? static_cast<float>(mask[from_[i]]) / 255.f : 0.f; }
        settle();
    }
    Vec size() const { return size_; }

private:
    struct Block { uint32_t v0 = 0, v1 = 0, t0 = 0, t1 = 0; Vec lo, hi; };
    struct Near { uint32_t i; float far; };             // [far]: 0 no meio, 1 na beira
    struct Kept { uint32_t i; float k; Vec was; };
    struct Held { int side = 0; std::vector<Kept> dots; };
    struct Push { uint32_t i; Vec by; };
    struct Ink { Vec from, up, skin; float high = 0, cover = 0, near = 9.f; };  // um ponto apanhado por este traço: de onde saiu, e que relevo tem
    static constexpr size_t kBlock = 256;

    static float part(float v) { return std::fabs(v) < 1e-4f ? (v < 0 ? -1e-4f : 1e-4f) : v; }
    static float keep(float v) { return std::fabs(v) < 1e-12f ? (v < 0 ? -1e-12f : 1e-12f) : v; }
    static void grow(Vec* lo, Vec* hi, Vec a, Vec b) { *lo = {std::min(lo->x, a.x), std::min(lo->y, a.y), std::min(lo->z, a.z)}; *hi = {std::max(hi->x, b.x), std::max(hi->y, b.y), std::max(hi->z, b.z)}; }
    Vec grown(Vec v) const { return {v.x * size_.x, v.y * size_.y, v.z * size_.z}; }
    static Vec turned(Vec v, int s) { return {s & 1 ? -v.x : v.x, s & 2 ? -v.y : v.y, s & 4 ? -v.z : v.z}; }
    std::vector<int> sides() const { std::vector<int> o; for (int s = 0; s < 8; ++s) if ((s & tip_.mirror) == s) o.push_back(s); return o; }
    /** Mesmo no meio da simetria, os dois lados do pincel caem no mesmo sítio: cada um faz só a sua parte. */
    float share(Vec c, int s) const {
        float all = 0;
        for (const int o : sides()) all += std::max(0.f, 1.f - solid::length(turned(c, s) - turned(c, o)) / (2.f * tip_.radius));
        return 1.f / std::max(1.f, all);
    }
    static float soft(float d) { const float q = 1.f - d * d; return q * q; }

    void split(const std::vector<Vec>& p, size_t a, size_t b) {
        if (b - a <= kBlock) { if (b > a) { Block k; k.v0 = static_cast<uint32_t>(a); k.v1 = static_cast<uint32_t>(b); blocks_.push_back(k); } return; }
        Vec lo = p[from_[a]], hi = lo;
        for (size_t i = a; i < b; ++i) grow(&lo, &hi, p[from_[i]], p[from_[i]]);
        const Vec s = hi - lo;
        const int k = s.x >= s.y && s.x >= s.z ? 0 : s.y >= s.z ? 1 : 2;
        const auto of = [&](uint32_t i) { return k == 0 ? p[i].x : k == 1 ? p[i].y : p[i].z; };
        const size_t mid = (a + b) / 2;
        std::nth_element(from_.begin() + static_cast<std::ptrdiff_t>(a), from_.begin() + static_cast<std::ptrdiff_t>(mid), from_.begin() + static_cast<std::ptrdiff_t>(b), [&](uint32_t x, uint32_t y) { return of(x) < of(y) || (of(x) == of(y) && x < y); });
        split(p, a, mid);
        split(p, mid, b);
    }
    /** Os pontos a menos de [r] de [c], para [close_]. */
    void gather(Vec c, float r) {
        close_.clear();
        const float most = r * r;
        for (const Block& b : blocks_) {
            const float x = std::max({b.lo.x - c.x, 0.f, c.x - b.hi.x}), y = std::max({b.lo.y - c.y, 0.f, c.y - b.hi.y}), z = std::max({b.lo.z - c.z, 0.f, c.z - b.hi.z});
            if (x * x + y * y + z * z >= most) continue;
            for (uint32_t i = b.v0; i < b.v1; ++i) { const Vec d = at_[i] - c; const float q = dot(d, d); if (q < most) close_.push_back({i, std::sqrt(q) / r}); }
        }
    }
    /**
     * Um toque dos que têm relevo próprio. Cada ponto guarda de onde saiu e quanto do pincel já o cobriu, e fica sempre a "de onde saiu + relevo":
     * passar mais vezes no mesmo traço não empilha nem borra. Nos que seguem o traço, manda o toque que lhe passou mais perto.
     */
    void emboss(Hit h) {
        const float r = tip_.radius;
        h = under(h);
        const relief::Shape shape = relief::shapeOf(tip_.brush);
        const float cell = std::max(r * shape.cell, edge_ * 3.5f), high = r * shape.high * std::min(1.6f, 0.2f + tip_.force * 1.6f) * (tip_.invert ? -1.f : 1.f);
        const bool runs = follows(tip_.brush);
        Vec by = h.at - hub_;
        const float gone = dabs_ ? solid::length(by) : 0.f;
        if (runs) {
            if (dabs_ && gone < r * 0.03f) return;
            by = by - h.normal * dot(by, h.normal);
            Vec t = solid::way(by);
            if (!dabs_ || dot(t, t) < 0.5f) { t = std::fabs(h.normal.y) < 0.9f ? cross(Vec{0, 1, 0}, h.normal) : Vec{1, 0, 0}; t = solid::way(t); } else if (dabs_ > 1) t = solid::way(ahead_ * 0.55f + t * 0.45f);  // sem tremer com o dedo
            if (dabs_ == 1) for (Ink& k : ink_) k.near = 9.f;  // o primeiro toque ainda não sabia para onde se ia
            ahead_ = t;
        }
        way_ += gone / r;
        hub_ = h.at;
        ++dabs_;
        if (inked_.size() != at_.size()) { inked_.assign(at_.size(), 0); slot_.assign(at_.size(), 0); }
        for (const int s : sides()) {
            const Vec c = turned(h.at, s), n = turned(h.normal, s), t = turned(ahead_, s), side = turned(cross(h.normal, ahead_), s);
            gather(c, r * 1.35f);  // o que já subiu está um pouco mais longe
            for (const Near& q : close_) {
                if (dot(normal_[q.i], n) < -0.2f && inked_[q.i] != stroke_) continue;
                if (inked_[q.i] != stroke_) {
                    inked_[q.i] = stroke_; slot_[q.i] = static_cast<uint32_t>(ink_.size());
                    Ink k; k.from = at_[q.i]; k.skin = normal_[q.i]; k.up = solid::way(k.skin + n * 0.5f);
                    if (!runs) { const Vec p = turned(k.from, s); k.high = relief::field(tip_.brush, p * (1.f / cell)); }
                    ink_.push_back(k);
                }
                Ink& k = ink_[slot_[q.i]];
                const Vec d = k.from - c;
                const float up = dot(d, n), far = std::sqrt(std::max(0.f, dot(d, d) - up * up)) / r;
                if (far >= 1.f || std::fabs(up) > r) continue;
                const float cover = relief::ease((1.f - far) * (runs ? 5.f : 2.2f));
                if (runs) {
                    if (far >= k.near) continue;
                    k.near = far; k.cover = std::max(k.cover, cover);
                    k.high = relief::track(tip_.brush, way_ + dot(d, t) / r, dot(d, side) / r);
                } else { if (cover <= k.cover) continue; k.cover = cover; }
                at_[q.i] = k.from + k.up * (k.high * k.cover * high * (1.f - mask_[q.i]));
                moved_.push_back(q.i);
            }
        }
        changed_ = changed_ || !moved_.empty();
    }
    /** Onde o dedo tocaria se este traço ainda não tivesse levantado nada: senão o pincel guiava-se pelo relevo que ele próprio faz, e tremia. */
    Hit under(Hit h) {
        gather(h.at, tip_.radius);
        Vec n, mid;
        float all = 0;
        for (const Near& q : close_) {
            const bool mine = inked_.size() == at_.size() && inked_[q.i] == stroke_;
            const Vec up = mine ? ink_[slot_[q.i]].skin : normal_[q.i];
            if (dot(up, dabs_ ? facing_ : h.normal) <= 0) continue;
            const float k = soft(q.far);
            n = n + up * k; mid = mid + (mine ? ink_[slot_[q.i]].from : at_[q.i]) * k; all += k;
        }
        n = solid::way(n);
        if (all > 0 && dot(n, n) > 0.5f) { h.normal = n; h.at = h.at + n * dot(mid * (1.f / all) - h.at, n); }
        facing_ = h.normal;
        return h;
    }
    void press(Vec c, Vec face, float s) {
        gather(c, tip_.radius);
        if (close_.empty()) return;
        const float r = tip_.radius, sign = tip_.invert ? -1.f : 1.f;
        if (tip_.brush == Brush::Mask) {
            for (const Near& q : close_) { const float m = std::max(0.f, std::min(1.f, mask_[q.i] + sign * std::min(1.f, (1.f - q.far) * 2.f) * (0.1f + s * 0.6f))); if (m != mask_[q.i]) { mask_[q.i] = m; moved_.push_back(q.i); changed_ = true; } }
            return;
        }
        if (tip_.brush == Brush::Smooth) { calm(s); return; }
        // para onde a pele está virada ali, e onde está: a média do que o pincel apanha deste lado
        Vec n, mid;
        float all = 0;
        for (const Near& q : close_) { if (dot(normal_[q.i], face) <= 0) continue; const float k = soft(q.far); n = n + normal_[q.i] * k; mid = mid + at_[q.i] * k; all += k; }
        if (all <= 0) return;
        n = solid::way(n); mid = mid * (1.f / all);
        if (dot(n, n) < 0.5f) n = face;
        for (const Near& q : close_) {
            const float side = std::max(0.f, std::min(1.f, (dot(normal_[q.i], n) + 0.35f) * 2.f)), f = soft(q.far), w = side * (1.f - mask_[q.i]);
            if (w <= 0) continue;
            Vec& p = at_[q.i];
            const Vec d = p - mid;
            const float up = dot(d, n);
            const Vec flat = (c - p) + n * dot(p - c, n);  // para o meio, sem sair da pele
            Vec by;
            switch (tip_.brush) {
                case Brush::Draw: by = n * (sign * r * s * 0.055f * f); break;
                case Brush::Clay: {  // enche até um plano um pouco acima: tapa as covas e deixa a camada direita
                    const float to = sign * r * (0.04f + 0.10f * s) - up, wide = std::min(1.f, (1.f - q.far) * 3.f);
                    if (to * sign > 0) by = n * (sign * std::min(std::fabs(to), r * 0.12f) * wide * wide * (3.f - 2.f * wide) * (0.15f + 0.45f * s));
                    break;
                }
                case Brush::Inflate: by = normal_[q.i] * (sign * r * s * 0.055f * f); break;
                case Brush::Crease: by = n * (-sign * r * s * 0.075f * f * f * f) + flat * (0.16f * s * f * f); break;
                case Brush::Pinch: by = flat * (sign * 0.18f * s * f); break;
                case Brush::Flatten: by = n * (-sign * up * f * std::min(1.f, 0.1f + s * 0.6f)); break;
                case Brush::Scrape: if (up * sign > 0) by = n * (-up * f * std::min(1.f, 0.2f + s)); break;  // só tira o que está acima
                case Brush::Fill: if (up * sign < 0) by = n * (-up * f * std::min(1.f, 0.2f + s)); break;   // só enche o que está abaixo
                case Brush::Twirl: { const float a = sign * 0.22f * s * f; by = cross(n, d) * std::sin(a) + (d - n * up) * (std::cos(a) - 1.f); break; }
                default: break;
            }
            p = p + by * w;
            moved_.push_back(q.i);
        }
        changed_ = true;
        // um pouco de calma por cima, para não ficarem bicos
        if (tip_.brush == Brush::Clay || tip_.brush == Brush::Draw || tip_.brush == Brush::Inflate) calm(0.12f);
    }
    /** Alisa o que está em [close_]: cada ponto vai para o meio dos vizinhos. Com a malha fina repete, para o pincel ter sempre a mesma força. */
    void calm(float s) {
        const int times = std::max(1, std::min(4, static_cast<int>(tip_.radius / std::max(1e-9f, edge_) * 0.15f * std::min(1.f, s * 2.f) + 0.5f)));
        for (int k = 0; k < times; ++k) {
            push_.clear();
            for (const Near& q : close_) {
                const uint32_t a = near_[q.i], b = near_[q.i + 1];
                const float w = soft(q.far) * s * (1.f - mask_[q.i]);
                if (a == b || w <= 0) continue;
                Vec c;
                for (uint32_t i = a; i < b; ++i) c = c + at_[next_[i]];
                push_.push_back({q.i, (c * (1.f / static_cast<float>(b - a)) - at_[q.i]) * w});
            }
            for (const Push& p : push_) at_[p.i] = at_[p.i] + p.by;
        }
        for (const Push& p : push_) moved_.push_back(p.i);
        changed_ = changed_ || !push_.empty();
    }
    void faceOf(uint32_t i) { const auto& t = tri_[i]; face_[i] = cross(at_[t[1]] - at_[t[0]], at_[t[2]] - at_[t[0]]); }
    void lightOf(uint32_t i) {
        Vec n;
        for (uint32_t k = about_[i]; k < about_[i + 1]; ++k) n = n + face_[around_[k]];
        normal_[i] = solid::way(n);
        scenery::Live::Dot& d = live_.dots[i];
        d.at[0] = at_[i].x; d.at[1] = at_[i].y; d.at[2] = at_[i].z;
        const auto ten = [](float v) { return static_cast<uint32_t>(static_cast<int32_t>(std::lround(std::max(-1.f, std::min(1.f, v)) * 511.f)) & 1023); };
        d.normal = ten(normal_[i].x) | ten(normal_[i].y) << 10 | ten(normal_[i].z) << 20;
        d.tint = static_cast<uint8_t>(255.f - 165.f * mask_[i]);
    }
    void wrap(Block& b) {
        b.lo = {1e30f, 1e30f, 1e30f}; b.hi = {-1e30f, -1e30f, -1e30f};
        for (uint32_t i = b.v0; i < b.v1; ++i) grow(&b.lo, &b.hi, at_[i], at_[i]);
        for (uint32_t i = b.t0; i < b.t1; ++i) for (const uint32_t v : tri_[i]) grow(&b.lo, &b.hi, at_[v], at_[v]);
    }
    /** Tudo de novo. */
    void settle() {
        for (uint32_t i = 0; i < tri_.size(); ++i) faceOf(i);
        for (uint32_t i = 0; i < at_.size(); ++i) lightOf(i);
        for (Block& b : blocks_) wrap(b);
        ++live_.stir;
    }
    /** As caixas dos blocos que estes pontos tocam. */
    void refit(const std::vector<uint32_t>& moved) {
        const auto once = [&](uint32_t b) { if (seenB_[b] != round_) { seenB_[b] = round_; wrap(blocks_[b]); } };
        for (const uint32_t v : moved) { once(home_[v]); for (uint32_t k = about_[v]; k < about_[v + 1]; ++k) once(block_[around_[k]]); }
    }
    /** Só à volta dos pontos que mexeram. */
    void settle(const std::vector<uint32_t>& moved) {
        if (moved.empty()) return;
        ++round_;
        dirty_.clear();
        for (const uint32_t v : moved) for (uint32_t k = about_[v]; k < about_[v + 1]; ++k) {
            const uint32_t t = around_[k];
            if (seenT_[t] == round_) continue;
            seenT_[t] = round_;
            faceOf(t);
            for (const uint32_t w : tri_[t]) if (seenV_[w] != round_) { seenV_[w] = round_; dirty_.push_back(w); }
        }
        for (const uint32_t v : dirty_) lightOf(v);
        refit(moved);
        ++live_.stir;
    }

    Vec size_;
    std::vector<uint32_t> from_;                 // que ponto da peça é cada um
    std::vector<Vec> at_, normal_, face_;
    std::vector<float> mask_;
    std::vector<std::array<uint32_t, 3>> tri_;
    std::vector<int> paint_;
    std::vector<uint32_t> home_;                 // o bloco de cada ponto
    std::vector<uint32_t> block_, about_, around_, near_, next_;
    std::vector<Block> blocks_;
    float edge_ = 0;
    scenery::Live live_;
    // o traço
    Tip tip_;
    Vec hub_, dragged_;
    bool changed_ = false;
    std::vector<Held> held_;
    std::vector<Ink> ink_;
    std::vector<uint32_t> inked_, slot_;
    uint32_t stroke_ = 0;
    Vec ahead_, facing_;
    float way_ = 0;  // o caminho andado, em raios
    int dabs_ = 0;
    std::vector<Near> close_;
    std::vector<Push> push_;
    std::vector<uint32_t> moved_, dirty_;
    uint32_t round_ = 0;
    std::vector<uint32_t> seenV_, seenT_, seenB_;
};

}  // namespace studio::sculpt
