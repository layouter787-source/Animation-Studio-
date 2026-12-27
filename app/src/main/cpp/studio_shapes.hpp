// Pincéis de geometria: aparos de caligrafia, linhas com desenho (corrente, corda, costura) e formas espalhadas (folhas, relva,
// árvores, estrelas). Tudo são contornos calculados na folha: nítidos em qualquer zoom, nenhuma imagem.
//
// O traço é a UNIÃO de polígonos convexos, todos virados para o mesmo lado ([n, x0, y0, ...], o formato de studio_raster.hpp).
// A CPU enche a união; a GPU faz de cada polígono um leque de triângulos (studio_glmesh.hpp). As sobreposições não escurecem.
//
// Uma forma desenha-se num quadrado de -1 a 1, com o y para CIMA, e o [Ink] põe-na na folha. Para juntar uma forma: um nome em
// [Shape] e um caso em [draw] (espalhadas) ou em [pattern] (ao longo da linha).
// O que já saiu nunca muda quando o traço cresce. Só C++ padrão.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

#include "studio_brush.hpp"
#include "studio_tip.hpp"
#include "studio_tone.hpp"

namespace studio::shapes {

enum Shape : int {
    NIB = 1,  // aparo chato ou oval arrastado pelo traço
    // ao longo da linha
    DOUBLE_LINE, TRIPLE_LINE, COMB, WAVE, ZIGZAG, DASHES, DOTS, DASH_DOT, TICKS, CHAIN, BRAID, STITCH, CROSS_STITCH, PEARLS, BARBED,
    RAIL, FENCE, LACE, MEANDER, FLAGS, LIGHTS, LADDER, SCALLOP, ZIPPER, BAMBOO, HATCH, CROSS_HATCH, FUR, HAIR, VINE, ARROW, BOLT, SPEED_LINES,
    CLOUD_EDGE, CLOUD_BODY, SMOKE_EDGE, LEAF_EDGE, FIRE_EDGE, WATER_LINES, TRUNK, WOOD_GRAIN,
    // espalhadas
    LEAF = 64, LEAF_OUTLINE, MAPLE, GINKGO, CLOVER, BRANCH, FERN, PINE_NEEDLES, PALM_LEAF, PETAL, SAKURA, DAISY, TULIP, ROSE, GRASS, MEADOW, REEDS,
    WHEAT, MUSHROOM, BUSH, TREE, PINE, BARE_TREE, PALM, CACTUS, ROCK, PEBBLES, CRACK, STAR, STAR_SOFT, SPARK4, SPARK8, STAR_OUTLINE, HEART, HEART_OUTLINE,
    SNOWFLAKE, DROP, RAIN, BUBBLE, DISC, SQUARE, TRIANGLE, HEXAGON, CLOUD, PAW, BUTTERFLY, BIRD, FEATHER, NOTE, CROWN, GEAR, DIAMOND, CONFETTI,
    SPLAT, IMPACT, PUFF, SWEAT, ANGER, SWIRL, COBWEB, BONE, FISH, SUN, MOON, FLAME, HATCH_PATCH, DANDELION,
    CLOUD_LINE, SUN_LINE, MOON_FULL, TALL_GRASS, FOLIAGE,
};

/** Vértices que um traço pode ter: acima disto pára de crescer em pormenor (milhares de folhas num só traço). */
constexpr size_t kMaxFloats = 1200000;

struct V { float x = 0, y = 0; };
inline V operator+(V a, V b) { return {a.x + b.x, a.y + b.y}; }
inline V operator-(V a, V b) { return {a.x - b.x, a.y - b.y}; }
inline V operator*(V a, float k) { return {a.x * k, a.y * k}; }
inline float len(V a) { return std::hypot(a.x, a.y); }
inline V polar(float a, float r) { return {std::cos(a) * r, std::sin(a) * r}; }

constexpr float kPi = brush::kPi;

/** Número em 0..1 que só depende de [seed] e [i]. */
inline float rnd(uint32_t seed, int i) {
    uint32_t v = seed * 2654435761u + static_cast<uint32_t>(i) * 2246822519u + 0x9E3779B9u;
    v ^= v >> 16; v *= 0x7FEB352Du; v ^= v >> 15; v *= 0x846CA68Bu; v ^= v >> 16;
    return static_cast<float>(v & 0xFFFFFF) / static_cast<float>(0x1000000);
}

/** Põe peças na lista, passando do quadrado da forma para a folha. */
class Ink {
public:
    /** Com [tones], cada vértice leva um tom de -2 (sombra funda) a 1 (luz); 0 é a cor escolhida. As peças de trás põem-se primeiro. */
    explicit Ink(std::vector<float>& out, std::vector<float>* tones = nullptr) : out_(out), tones_(tones) {}
    bool shaded() const { return tones_ != nullptr; }
    /** O tom das peças seguintes: [t] no centro da forma, mais [gx] por unidade para a direita e [gy] para cima. */
    void tint(float t, float gx = 0.f, float gy = 0.f) { t_ = t; gx_ = gx; gy_ = gy; }
    /** Centro, tamanho (meio lado do quadrado), rotação e espelho da forma. */
    void at(float x, float y, float half, float rot, bool flip = false) {
        raw_ = false;
        cx_ = x; cy_ = y; k_ = half; c_ = std::cos(rot); s_ = std::sin(rot); f_ = flip ? -1.f : 1.f;
    }
    void identity() { cx_ = cy_ = 0.f; k_ = 1.f; c_ = 1.f; s_ = 0.f; f_ = 1.f; raw_ = true; }
    bool full() const { return out_.size() > kMaxFloats; }

    /** Um polígono convexo. */
    void convex(const std::vector<V>& p) {
        const size_t n = p.size();
        if (n < 3 || full()) return;
        const size_t from = out_.size();
        out_.push_back(static_cast<float>(n));
        for (const V& v : p) { const V q = map(v); out_.push_back(q.x); out_.push_back(q.y); }
        const size_t toneAt = tones_ ? tones_->size() : 0;
        if (tones_) for (const V& v : p) tones_->push_back(tone::pack(t_ + gx_ * v.x + gy_ * v.y));
        float* q = &out_[from + 1];
        double area = 0;
        for (size_t i = 0, j = n - 1; i < n; j = i++) area += static_cast<double>(q[2 * j]) * q[2 * i + 1] - static_cast<double>(q[2 * i]) * q[2 * j + 1];
        if (!(std::fabs(area) > 1e-9)) { out_.resize(from); if (tones_) tones_->resize(toneAt); return; }
        if (area < 0) return;
        for (size_t i = 0, j = n - 1; i < j; ++i, --j) { std::swap(q[2 * i], q[2 * j]); std::swap(q[2 * i + 1], q[2 * j + 1]); if (tones_) std::swap((*tones_)[toneAt + i], (*tones_)[toneAt + j]); }
    }
    /** Lados de um arco de raio [r] (unidades da forma) para se ver redondo até com muito zoom. */
    int sides(float r, float angle = 2.f * kPi) const {
        const float px = std::max(0.05f, std::fabs(r) * k_);
        const float each = 2.f * std::acos(std::max(0.f, 1.f - std::min(1.f, 0.02f / px)));
        return std::max(3, std::min(72, static_cast<int>(std::ceil(angle / std::max(0.06f, each)))));
    }
    void ellipse(V c, float rx, float ry, float rot = 0.f) {
        const int n = std::max(8, sides(std::max(rx, ry)));
        std::vector<V> p(static_cast<size_t>(n));
        const float cs = std::cos(rot), sn = std::sin(rot);
        for (int i = 0; i < n; ++i) {
            const float a = 2.f * kPi * static_cast<float>(i) / static_cast<float>(n), x = std::cos(a) * rx, y = std::sin(a) * ry;
            p[static_cast<size_t>(i)] = {c.x + cs * x - sn * y, c.y + sn * x + cs * y};
        }
        convex(p);
    }
    void disc(V c, float r) { ellipse(c, r, r); }
    /** Polígono em estrela à volta de [c] (qualquer contorno que se veja todo do centro). */
    void around(V c, const std::vector<V>& p) {
        for (size_t i = 0; i < p.size(); ++i) convex({c, p[i], p[(i + 1) % p.size()]});
    }
    /** Linha de espessura variável com pontas redondas; [r] é o raio em cada ponto. */
    void line(const std::vector<V>& p, const std::vector<float>& r, bool caps = true) {
        const size_t n = p.size();
        if (n < 2) { if (n == 1) disc(p[0], r[0]); return; }
        std::vector<V> dir(n - 1);
        for (size_t i = 0; i + 1 < n; ++i) { const V d = p[i + 1] - p[i]; const float l = len(d); dir[i] = l > 0.f ? d * (1.f / l) : V{1.f, 0.f}; }
        auto normal = [](V d) { return V{-d.y, d.x}; };
        std::vector<V> in(n), on(n);  // a normal à chegada e à saída de cada ponto (iguais nas curvas suaves)
        for (size_t i = 0; i < n; ++i) {
            const V a = dir[i > 0 ? i - 1 : 0], b = dir[i + 1 < n ? i : n - 2];
            const float dot = a.x * b.x + a.y * b.y;
            if (dot > 0.9f) {
                const V m = a + b;
                in[i] = on[i] = normal(m * (1.f / std::max(1e-6f, len(m))));
            } else {
                in[i] = normal(a); on[i] = normal(b);
                disc(p[i], r[i]);
            }
        }
        for (size_t i = 0; i + 1 < n; ++i)
            convex({p[i] + on[i] * r[i], p[i + 1] + in[i + 1] * r[i + 1], p[i + 1] - in[i + 1] * r[i + 1], p[i] - on[i] * r[i]});
        if (caps) { disc(p[0], r[0]); disc(p[n - 1], r[n - 1]); }
    }
    void line(V a, V b, float r0, float r1) { line(std::vector<V>{a, b}, std::vector<float>{r0, r1}); }
    /** Curva de [a] a [b] puxada para [c], de raio r0 a r1. */
    void curve(V a, V c, V b, float r0, float r1, bool caps = true) {
        const int n = std::max(6, sides(len(b - a), 1.6f));
        std::vector<V> p;
        std::vector<float> r;
        for (int i = 0; i <= n; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(n), u = 1.f - t;
            p.push_back({u * u * a.x + 2 * u * t * c.x + t * t * b.x, u * u * a.y + 2 * u * t * c.y + t * t * b.y});
            r.push_back(r0 + (r1 - r0) * t);
        }
        line(p, r, caps);
    }
    /** Lâmina: grossa em baixo, ponta de agulha, inclinada por [bend]. */
    void blade(V a, V b, float bend, float w) { curve(a, {(a.x + b.x) * 0.5f - bend * 0.4f, (a.y + b.y) * 0.5f + std::fabs(bend) * 0.25f}, b, w, w * 0.04f, false); }
    void arc(V c, float r, float a0, float a1, float w0, float w1) {
        const int n = std::max(4, sides(r, std::fabs(a1 - a0)));
        std::vector<V> p;
        std::vector<float> w;
        for (int i = 0; i <= n; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(n);
            p.push_back(c + polar(a0 + (a1 - a0) * t, r));
            w.push_back(w0 + (w1 - w0) * t);
        }
        line(p, w);
    }
    void ring(V c, float rx, float ry, float w, float rot = 0.f) {
        const int n = std::max(10, sides(std::max(rx, ry)));
        const float cs = std::cos(rot), sn = std::sin(rot);
        std::vector<V> p;
        for (int i = 0; i <= n; ++i) {
            const float a = 2.f * kPi * static_cast<float>(i) / static_cast<float>(n), x = std::cos(a) * rx, y = std::sin(a) * ry;
            p.push_back({c.x + cs * x - sn * y, c.y + sn * x + cs * y});
        }
        line(p, std::vector<float>(p.size(), w), false);
    }
    /** Folha de [a] à ponta [b], com [w] de meia largura; [vein] > 0 deixa a nervura em branco. */
    void leaf(V a, V b, float w, float vein = 0.f, float belly = 0.42f) {
        const V d = b - a;
        const float l = len(d);
        if (l <= 0.f) return;
        const V t = d * (1.f / l), nn{-t.y, t.x};
        const int n = std::max(5, sides(l * 0.6f, 1.4f));
        for (float side : {1.f, -1.f}) {
            std::vector<V> p;
            const float gap = vein * w * 0.09f;
            for (int i = 0; i <= n; ++i) {
                const float u = static_cast<float>(i) / static_cast<float>(n);
                const float s = u < belly ? u / belly * 0.5f : 0.5f + (u - belly) / (1.f - belly) * 0.5f;
                const float h = std::max(gap * (1.f - u), w * std::sin(kPi * s) * (u < belly ? 1.f : 0.75f + 0.25f * std::sin(kPi * s)));
                p.push_back(a + t * (l * u) + nn * (side * h));
            }
            if (gap > 0.f) { p.push_back(b); p.push_back(a + nn * (side * gap)); }
            else { p.push_back(b); p.push_back(a); }
            around(a + t * (l * belly) + nn * (side * w * 0.4f), p);
        }
    }
    void leafOutline(V a, V b, float w, float r) {
        const V d = b - a;
        const float l = len(d);
        const V t = d * (1.f / std::max(1e-6f, l)), nn{-t.y, t.x};
        const int n = std::max(8, sides(l * 0.6f, 1.4f));
        for (float side : {1.f, -1.f}) {
            std::vector<V> p;
            for (int i = 0; i <= n; ++i) {
                const float u = static_cast<float>(i) / static_cast<float>(n), s = u < 0.42f ? u / 0.42f * 0.5f : 0.5f + (u - 0.42f) / 0.58f * 0.5f;
                p.push_back(a + t * (l * u) + nn * (side * w * std::sin(kPi * s)));
            }
            line(p, std::vector<float>(p.size(), r));
        }
        line(a, a + d * 0.72f, r * 0.9f, r * 0.4f);
    }
    /** Falha dentro de uma forma cheia, em ângulo e distância ao centro: a luz que se deixa em branco. */
    struct Slit {
        std::vector<float> a, r, w;  // ângulo (sempre a subir), distância e meia largura
        /** Meia largura no ângulo [q] (0 fora da falha) e a distância [out]. */
        float at(float q, float* out) const {
            const size_t i = static_cast<size_t>(std::lower_bound(a.begin(), a.end(), q) - a.begin());
            if (i == 0) { *out = r.front(); return 0.f; }
            if (i == a.size()) { *out = r.back(); return 0.f; }
            const float t = (q - a[i - 1]) / std::max(1e-6f, a[i] - a[i - 1]);
            *out = r[i - 1] + (r[i] - r[i - 1]) * t;
            return w[i - 1] + (w[i] - w[i - 1]) * t;
        }
        bool touches(float a0, float a1) const { return !a.empty() && a.front() < a1 && a.back() > a0; }
    };
    /** Falha em amêndoa de [a0] a [a1], à distância [r], com [w] de meia largura. */
    static Slit almond(float a0, float a1, float r, float w) {
        Slit s;
        for (int i = 0; i <= 14; ++i) {
            const float t = static_cast<float>(i) / 14.f;
            s.a.push_back(a0 + (a1 - a0) * t); s.r.push_back(r); s.w.push_back(w * std::sin(kPi * t));
        }
        return s;
    }
    /** Falha redonda de raio [size], a [rr] do centro na direção [a]. */
    static Slit spot(float a, float rr, float size) {
        Slit s;
        const float span = std::asin(std::min(0.95f, size / rr));
        for (int i = 0; i <= 20; ++i) {
            const float q = -span * std::cos(kPi * static_cast<float>(i) / 20.f), d = rr * std::sin(q);
            s.a.push_back(a + q); s.r.push_back(rr * std::cos(q)); s.w.push_back(std::sqrt(std::max(0.f, size * size - d * d)));
        }
        return s;
    }
    /** Forma cheia à volta de [c], de contorno [p] (ângulos iguais a partir de 0), com falhas que não se sobrepõem em ângulo. */
    void carved(V c, const std::vector<V>& p, const std::vector<Slit>& cuts) {
        const size_t n = p.size();
        for (size_t i = 0; i < n; ++i) {
            const size_t j = (i + 1) % n;
            const float a = 2.f * kPi * static_cast<float>(i) / static_cast<float>(n), b = a + 2.f * kPi / static_cast<float>(n);
            const Slit* cut = nullptr;
            for (const Slit& s : cuts) if (s.touches(a, b)) { cut = &s; break; }
            if (!cut) { convex({c, p[i], p[j]}); continue; }
            float ra, rb;
            const float wa = cut->at(a, &ra), wb = cut->at(b, &rb);
            convex({c, c + polar(a, std::max(0.f, ra - wa)), c + polar(b, std::max(0.f, rb - wb))});
            convex({c + polar(a, ra + wa), p[i], p[j], c + polar(b, rb + wb)});
        }
    }
    /** Faixa entre as margens [l] e [r], linha a linha, com um buraco entre [hl] e [hr] (iguais = sem buraco). */
    void slab(const std::vector<V>& l, const std::vector<V>& r, const std::vector<V>& hl, const std::vector<V>& hr) {
        for (size_t i = 0; i + 1 < l.size(); ++i) {
            if (len(hr[i] - hl[i]) + len(hr[i + 1] - hl[i + 1]) < 1e-5f) { convex({l[i], r[i], r[i + 1], l[i + 1]}); continue; }
            convex({l[i], hl[i], hl[i + 1], l[i + 1]});
            convex({hr[i], r[i], r[i + 1], hr[i + 1]});
        }
    }
    /** Estrela de [n] pontas, com o raio de dentro [inner]. */
    void star(V c, int n, float outer, float inner, float rot = kPi * 0.5f) {
        for (int i = 0; i < n; ++i) {
            const float a = rot + 2.f * kPi * static_cast<float>(i) / static_cast<float>(n), h = kPi / static_cast<float>(n);
            convex({c, c + polar(a - h, inner), c + polar(a, outer), c + polar(a + h, inner)});
        }
    }
    void starOutline(V c, int n, float outer, float inner, float w, float rot = kPi * 0.5f) {
        std::vector<V> p;
        for (int i = 0; i <= 2 * n; ++i) p.push_back(c + polar(rot + kPi * static_cast<float>(i) / static_cast<float>(n), i % 2 ? inner : outer));
        line(p, std::vector<float>(p.size(), w));
    }
    void rect(V c, float hw, float hh, float rot = 0.f) {
        const float cs = std::cos(rot), sn = std::sin(rot);
        auto q = [&](float x, float y) { return V{c.x + cs * x - sn * y, c.y + sn * x + cs * y}; };
        convex({q(-hw, -hh), q(hw, -hh), q(hw, hh), q(-hw, hh)});
    }
    /** Mancha redonda de beira irregular. */
    void blob(V c, float r, float rough, uint32_t seed, float squash = 1.f, int bumps = 3) {
        const int n = std::max(24, sides(r));
        std::vector<V> p;
        const float p1 = rnd(seed, 1) * 6.28f, p2 = rnd(seed, 2) * 6.28f, p3 = rnd(seed, 3) * 6.28f;
        for (int i = 0; i < n; ++i) {
            const float a = 2.f * kPi * static_cast<float>(i) / static_cast<float>(n);
            const float k = 1.f + rough * (0.5f * std::sin(a * static_cast<float>(bumps) + p1) + 0.3f * std::sin(a * static_cast<float>(bumps + 2) + p2) + 0.2f * std::sin(a * static_cast<float>(bumps * 2 + 1) + p3));
            p.push_back({c.x + std::cos(a) * r * k, c.y + std::sin(a) * r * k * squash});
        }
        around(c, p);
    }
    /** Gota com a ponta para cima. */
    void drop(V c, float r, float tall) {
        const int n = std::max(12, sides(r));
        std::vector<V> p;
        for (int i = 0; i <= n; ++i) p.push_back(c + polar(kPi * 0.92f + (kPi * 1.16f) * static_cast<float>(i) / static_cast<float>(n), r));
        // os lados fecham na ponta com uma curva para dentro
        const V top{c.x, c.y + tall}, a = p.back(), b = p.front();
        for (int i = 1; i <= 8; ++i) {
            const float t = static_cast<float>(i) / 8.f, u = 1.f - t;
            const V m{c.x + r * 0.42f, c.y + tall * 0.52f};
            p.push_back({u * u * a.x + 2 * u * t * m.x + t * t * top.x, u * u * a.y + 2 * u * t * m.y + t * t * top.y});
        }
        for (int i = 1; i < 8; ++i) {
            const float t = static_cast<float>(i) / 8.f, u = 1.f - t;
            const V m{c.x - r * 0.42f, c.y + tall * 0.52f};
            p.push_back({u * u * top.x + 2 * u * t * m.x + t * t * b.x, u * u * top.y + 2 * u * t * m.y + t * t * b.y});
        }
        around(c, p);
    }
    std::vector<V> heartPath(V c, float s) const {
        std::vector<V> p;
        const int n = std::max(28, sides(s));
        for (int i = 0; i < n; ++i) {
            const float t = 2.f * kPi * static_cast<float>(i) / static_cast<float>(n), q = std::sin(t);
            p.push_back({c.x + s * q * q * q, c.y + s * (13.f * std::cos(t) - 5.f * std::cos(2 * t) - 2.f * std::cos(3 * t) - std::cos(4 * t)) / 16.f + s * 0.12f});
        }
        return p;
    }

private:
    V map(V p) const {
        if (raw_) return p;
        const float x = p.x * k_ * f_, y = -p.y * k_;  // o y da folha cresce para baixo
        return {cx_ + c_ * x - s_ * y, cy_ + s_ * x + c_ * y};
    }
    std::vector<float>& out_;
    std::vector<float>* tones_;
    float t_ = 0.f, gx_ = 0.f, gy_ = 0.f;
    float cx_ = 0, cy_ = 0, k_ = 1, c_ = 1, s_ = 0, f_ = 1;
    bool raw_ = false;
};

namespace detail {

/** Ramo que se divide, para árvores e raízes. */
inline void limb(Ink& g, V a, float ang, float l, float w, int depth, uint32_t seed, float spread, std::vector<V>* tips) {
    const float bend = (rnd(seed, 1) - 0.5f) * 0.5f;
    const V b = a + polar(ang, l), m = (a + b) * 0.5f + polar(ang + kPi * 0.5f, l * bend * 0.4f);
    g.curve(a, m, b, w, w * 0.62f);
    if (depth <= 0) { if (tips) tips->push_back(b); return; }
    const int n = rnd(seed, 2) < 0.35f ? 3 : 2;
    for (int i = 0; i < n; ++i) {
        const float side = n == 2 ? (i ? 1.f : -1.f) : static_cast<float>(i - 1);
        limb(g, b, ang + side * spread * (0.6f + 0.6f * rnd(seed, 3 + i)) + (rnd(seed, 7 + i) - 0.5f) * 0.25f, l * (0.62f + 0.2f * rnd(seed, 11 + i)), w * 0.6f,
             depth - 1, seed * 31u + static_cast<uint32_t>(i) + 7u, spread, tips);
    }
}

/** Lâmina de relva: nasce fina, engrossa e cai para o lado com o próprio peso. */
inline void grassBlade(Ink& g, V a, float h, float lean, float droop, float w) {
    std::vector<V> p;
    std::vector<float> r;
    const V c{a.x + lean * 0.15f, a.y + h * 0.75f}, b{a.x + lean, a.y + h - droop};
    for (int i = 0; i <= 12; ++i) {
        const float t = static_cast<float>(i) / 12.f, u = 1.f - t;
        p.push_back({u * u * a.x + 2 * u * t * c.x + t * t * b.x, u * u * a.y + 2 * u * t * c.y + t * t * b.y});
        r.push_back(w * (0.03f + (0.55f + 1.3f * t) * std::pow(u, 0.75f)));
    }
    g.line(p, r, false);
}

/** Tufo: as lâminas de trás são altas e escuras, as da frente baixas e claras; em baixo todas fazem sombra umas às outras. */
inline void tuft(Ink& g, uint32_t seed, int n, float w, float spread, float tall, float base = 0.5f) {
    for (int i = 0; i < n; ++i) {
        const float front = n > 1 ? static_cast<float>(i) / static_cast<float>(n - 1) : 1.f, f = rnd(seed, i * 6) * 2.f - 1.f;
        const float x = f * base, h = tall * (1.f - 0.38f * front) * (0.62f + 0.38f * rnd(seed, i * 6 + 1)) * (1.f - 0.25f * f * f);
        const float lean = f * spread * (0.6f + 0.8f * rnd(seed, i * 6 + 2)) + (rnd(seed, i * 6 + 3) - 0.5f) * 0.5f * spread;
        g.tint(-0.28f + 0.3f * front + 0.7f * (rnd(seed, i * 6 + 5) - 0.5f), 0.f, 0.85f);
        grassBlade(g, {x, -1.f}, h, lean, std::fabs(lean) * (0.25f + 0.5f * rnd(seed, i * 6 + 4)), w * (0.7f + 0.6f * rnd(seed, i * 6 + 4)));
    }
}

/** Uma árvore às passagens: o contorno de todos os ramos, depois a madeira, depois a sombra e os riscos da casca. */
inline void timber(Ink& g, V a, float ang, float l, float w, int depth, uint32_t seed, float spread, int pass) {
    const float bend = (rnd(seed, 1) - 0.5f) * 0.9f, end = depth > 0 ? 0.66f : 0.12f;
    const V b = a + polar(ang, l), m = (a + b) * 0.5f + polar(ang + kPi * 0.5f, l * bend * 0.4f);
    const V side = polar(ang - kPi * 0.5f, 1.f);  // a sombra fica do lado direito e por baixo
    const float dark = side.x * 0.8f - side.y * 0.6f > 0.f ? 1.f : -1.f;
    if (pass == 0) { g.tint(-1.9f); g.curve(a, m, b, w + 0.011f, w * end + 0.007f); }
    else if (pass == 1) { g.tint(-0.1f + 0.2f * rnd(seed, 20), -0.1f, 0.12f); g.curve(a, m, b, w, w * end); }
    else {
        g.tint(-0.8f);
        const V o = side * (dark * 0.5f);
        g.curve(a + o * w, m + o * (w * 0.85f), b + o * (w * end), w * 0.46f, w * end * 0.45f);
        g.tint(-1.7f);
        for (int i = 0; i < 2 + depth * 2; ++i) {  // casca
            const float t0 = rnd(seed, 30 + i) * 0.7f, t1 = t0 + 0.12f + 0.25f * rnd(seed, 40 + i), off = (rnd(seed, 50 + i) * 2.f - 1.f) * 0.75f;
            auto on = [&](float t) { const float u = 1.f - t, k = w * (1.f - (1.f - end) * t); return V{u * u * a.x + 2 * u * t * m.x + t * t * b.x, u * u * a.y + 2 * u * t * m.y + t * t * b.y} + side * (off * k); };
            const float r = std::min(0.007f, w * 0.1f);
            g.line({on(t0), on((t0 + t1) * 0.5f), on(t1)}, {r * 0.2f, r, r * 0.1f}, false);
        }
    }
    if (depth <= 0) return;
    const int n = rnd(seed, 2) < 0.4f ? 3 : 2;
    for (int i = 0; i < n; ++i) {
        const float s = n == 2 ? (i ? 1.f : -1.f) : static_cast<float>(i - 1);
        const V from = i == 2 ? (a + b) * 0.5f + (m - (a + b) * 0.5f) * 0.5f : b;
        timber(g, from, ang + s * spread * (0.55f + 0.75f * rnd(seed, 3 + i)) + (rnd(seed, 7 + i) - 0.5f) * 0.3f, l * (0.62f + 0.24f * rnd(seed, 11 + i)), w * (i == 2 ? 0.42f : 0.62f), depth - 1,
               seed * 31u + static_cast<uint32_t>(i) + 7u, spread, pass);
    }
}

/** Folhagem: manchas de folhas arredondadas; as de cima, viradas ao sol, ficam por cima e mais claras. */
inline void leafage(Ink& g, V c, float rx, float ry, int n, float size, uint32_t seed) {
    struct L { V p; float light; int id; };
    std::vector<L> all;
    for (int i = 0; i < n; ++i) {
        const float a = rnd(seed, i * 5) * 2.f * kPi, d = std::sqrt(rnd(seed, i * 5 + 1));
        const V p{std::cos(a) * d, std::sin(a) * d};
        all.push_back({p, 0.75f * p.y - 0.35f * p.x + 0.7f * (rnd(seed, i * 5 + 2) - 0.5f), i});
    }
    std::sort(all.begin(), all.end(), [](const L& a, const L& b) { return a.light < b.light; });
    for (const L& k : all) {
        // quatro tons, como quem pinta com quatro tintas
        const float t = -0.95f + 0.42f * std::floor(std::min(3.99f, std::max(0.f, (k.light + 1.1f) * 1.85f)));
        g.tint(t + 0.12f * rnd(seed, k.id * 5 + 3));
        const V o = c + V{k.p.x * rx, k.p.y * ry};
        const float turn = rnd(seed, k.id * 5 + 4) * 2.f * kPi, z = size * (0.7f + 0.6f * rnd(seed, k.id * 5 + 3));
        for (int j = 0; j < 3; ++j) {
            const float a = turn + static_cast<float>(j) * 2.1f;
            g.leaf(o + polar(a, z * 0.05f), o + polar(a, z), z * 0.34f, 0.f, 0.55f);
        }
    }
}

/**
 * Nuvem de lóbulos com a base quase direita. O contorno é a união dos lóbulos vista do centro; onde dois se encontram, a linha
 * do que está à frente entra um pouco na nuvem. [line]: só o desenho a tinta, mais grosso em baixo; senão, cheia, com essas
 * linhas em branco.
 */
inline void cloud(Ink& g, uint32_t seed, int lobes, bool line, float ink) {
    struct Lobe { V c; float r; };
    std::vector<Lobe> L;
    const float peak = 0.3f + 0.4f * rnd(seed, 1), base = -0.42f;  // o ponto mais alto não fica ao meio
    for (int i = 0; i < lobes; ++i) {
        const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(lobes), d = (t - peak) / (t < peak ? peak : 1.f - peak);
        const float up = std::sqrt(std::max(0.f, 1.f - d * d)), r = (0.2f + 0.2f * up) * (0.82f + 0.36f * rnd(seed, 10 + i));
        L.push_back({{(t * 2 - 1) * 0.76f, base + r + (i == 0 || i + 1 == lobes ? 0.f : 0.34f * up * (0.8f + 0.3f * rnd(seed, 30 + i)))}, r});
    }
    const V o{0.f, -0.14f};
    const int n = std::max(96, std::min(240, g.sides(1.f) * 4));
    std::vector<V> p(static_cast<size_t>(n));
    std::vector<int> own(static_cast<size_t>(n), -1);
    for (int i = 0; i < n; ++i) {
        const float a = 2.f * kPi * static_cast<float>(i) / static_cast<float>(n);
        const V u = polar(a, 1.f);
        float best = 0.12f;
        for (int k = 0; k < lobes; ++k) {
            const V d = L[static_cast<size_t>(k)].c - o;
            const float b = d.x * u.x + d.y * u.y, q = b * b - (d.x * d.x + d.y * d.y) + L[static_cast<size_t>(k)].r * L[static_cast<size_t>(k)].r;
            if (q > 0.f && b + std::sqrt(q) > best) { best = b + std::sqrt(q); own[static_cast<size_t>(i)] = k; }
        }
        // a base: direita entre os dois lóbulos das pontas, que a fecham em redondo
        if (u.y < 0.f) {
            const float t = (base - o.y) / u.y, x = o.x + u.x * t;
            if (x > L.front().c.x && x < L.back().c.x) { best = t; own[static_cast<size_t>(i)] = -1; }
        }
        p[static_cast<size_t>(i)] = o + u * best;
    }
    // as linhas que entram: o lóbulo maior fica à frente do vizinho
    std::vector<Ink::Slit> cuts;
    for (int i = 0; i < n; ++i) {
        const int k0 = own[static_cast<size_t>(i)], k1 = own[static_cast<size_t>((i + 1) % n)];
        if (k0 < 0 || k1 < 0 || k0 == k1) continue;
        const bool first = L[static_cast<size_t>(k0)].r > L[static_cast<size_t>(k1)].r;
        const Lobe& f = L[static_cast<size_t>(first ? k0 : k1)];
        const V from = (p[static_cast<size_t>(i)] + p[static_cast<size_t>((i + 1) % n)]) * 0.5f - f.c;
        const float a0 = std::atan2(from.y, from.x), turn = (first ? 1.f : -1.f) * (0.9f + 0.5f * rnd(seed, 60 + i));
        std::vector<V> q;
        std::vector<float> w;
        for (int j = 0; j <= 16; ++j) {
            const float t = static_cast<float>(j) / 16.f;
            q.push_back(f.c + polar(a0 + turn * t, f.r * (1.f - 0.12f * t)));
            w.push_back(ink * (line ? 0.9f - 0.75f * t : std::sin(kPi * (0.12f + 0.88f * t)) + 0.02f));
        }
        if (line) { g.line(q, w); continue; }
        Ink::Slit s;
        for (size_t j = 0; j < q.size(); ++j) {
            const V d = q[j] - o;
            float a = std::atan2(d.y, d.x);
            if (a < 0.f) a += 2.f * kPi;
            if (!s.a.empty() && (std::fabs(a - s.a.back()) > 1.f || (s.a.size() > 1 && (a - s.a.back()) * (s.a[1] - s.a[0]) <= 0.f))) break;
            s.a.push_back(a); s.r.push_back(len(d)); s.w.push_back(w[j]);
        }
        if (s.a.size() < 4) continue;
        s.w.back() = 0.f;
        if (s.a.front() > s.a.back()) { std::reverse(s.a.begin(), s.a.end()); std::reverse(s.r.begin(), s.r.end()); std::reverse(s.w.begin(), s.w.end()); }
        bool clear = true;
        for (const Ink::Slit& c : cuts) clear = clear && !c.touches(s.a.front(), s.a.back());
        if (clear) cuts.push_back(std::move(s));
    }
    if (!line) { g.carved(o, p, cuts); return; }
    std::vector<float> w;
    std::vector<V> loop = p;
    loop.push_back(p[0]);
    for (int i = 0; i <= n; ++i) {
        const V d = p[static_cast<size_t>((i + 1) % n)] - p[static_cast<size_t>((i + n - 1) % n)];
        const V out = V{d.y, -d.x} * (1.f / std::max(1e-6f, len(d)));
        w.push_back(ink * (0.55f + 0.75f * std::max(0.f, out.x * 0.45f - out.y * 0.85f)));  // a sombra engrossa a linha em baixo à direita
    }
    g.line(loop, w, false);
}

/** Raio de sol ondulado, de [r0] a [r1] na direção [a]. */
inline void ray(Ink& g, float a, float r0, float r1, float w, float wave) {
    std::vector<V> p;
    std::vector<float> k;
    const V d = polar(a, 1.f), n{-d.y, d.x};
    for (int i = 0; i <= 18; ++i) {
        const float t = static_cast<float>(i) / 18.f;
        p.push_back(d * (r0 + (r1 - r0) * t) + n * (wave * std::sin(t * kPi * 1.7f) * (0.4f + 0.6f * t)));
        k.push_back(w * std::pow(std::sin(kPi * (0.3f + 0.7f * t)), 1.25f));
    }
    g.line(p, k);
}

/** Língua de fogo de base [x], com a ponta a enrolar para [lean]; [core]: chama de dentro em branco. */
inline void tongue(Ink& g, float x, float y0, float y1, float w, float lean, float sway, bool core) {
    std::vector<V> l, r, hl, hr;
    const int n = 36;
    for (int i = 0; i <= n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(n), y = y0 + (y1 - y0) * t;
        const float c = x + lean * t * t * t + sway * std::sin(t * 5.2f) * t;
        const float half = t < 0.3f ? w * std::sqrt(std::max(0.f, 1.f - (1.f - t / 0.3f) * (1.f - t / 0.3f))) : w * std::pow(std::max(0.f, 0.5f + 0.5f * std::cos(kPi * (t - 0.3f) / 0.7f)), 0.85f);
        l.push_back({c - half, y}); r.push_back({c + half, y});
        const float u = (t - 0.07f) / 0.5f;
        const float in = !core || u <= 0.f || u >= 1.f ? 0.f : w * 0.52f * (u < 0.3f ? std::sqrt(1.f - (1.f - u / 0.3f) * (1.f - u / 0.3f)) : 0.5f + 0.5f * std::cos(kPi * (u - 0.3f) / 0.7f));
        const float hc = c - sway * 0.5f * std::sin(u * 4.f);
        hl.push_back({hc - in, y}); hr.push_back({hc + in, y});
    }
    g.slab(l, r, hl, hr);
}

/** Desenha a forma [kind] no seu quadrado; [seed] dá a variante. */
inline void draw(Ink& g, int kind, uint32_t seed) {
    auto r = [&](int i) { return rnd(seed, i); };
    switch (kind) {
        case LEAF: g.leaf({0, -0.72f}, {0, 0.95f}, 0.4f + 0.1f * r(1), 1.f); g.curve({0, -0.7f}, {0.02f, -0.85f}, {0.1f, -1.f}, 0.03f, 0.035f); break;
        case LEAF_OUTLINE: g.leafOutline({0, -0.7f}, {0, 0.95f}, 0.42f, 0.03f); g.line({0, -0.7f}, {0.06f, -0.98f}, 0.03f, 0.035f); break;
        case MAPLE: {
            static const float tip[11][2] = {{270, 0.12f}, {232, 0.42f}, {200, 0.62f}, {172, 0.9f}, {140, 0.72f}, {90, 1.f}, {40, 0.72f}, {8, 0.9f}, {-20, 0.62f}, {-52, 0.42f}, {-90, 0.12f}};
            std::vector<V> p;
            for (int i = 0; i + 1 < 11; ++i) {
                const float a0 = tip[i][0] * kPi / 180.f, a1 = tip[i + 1][0] * kPi / 180.f, da = a1 - a0;
                const float big = std::max(tip[i][1], tip[i + 1][1]);
                p.push_back(polar(a0, tip[i][1]));
                p.push_back(polar(a0 + da * 0.2f, tip[i][1] * 0.66f));
                p.push_back(polar(a0 + da * 0.27f, tip[i][1] * 0.72f));
                p.push_back(polar(a0 + da * 0.52f, big * 0.4f));
                p.push_back(polar(a1 - da * 0.27f, tip[i + 1][1] * 0.72f));
                p.push_back(polar(a1 - da * 0.2f, tip[i + 1][1] * 0.66f));
            }
            for (V& v : p) v.y -= 0.08f;
            g.around({0, -0.08f}, p);
            g.curve({0, -0.1f}, {0.02f, -0.6f}, {0.1f, -1.f}, 0.03f, 0.035f);
            break;
        }
        case GINKGO: {
            std::vector<V> p{{0, -0.35f}};
            for (int i = 0; i <= 40; ++i) {
                const float t = static_cast<float>(i) / 40.f, a = (158.f - 136.f * t) * kPi / 180.f;
                const float notch = 0.42f * std::exp(-std::pow((t - 0.5f) / 0.045f, 2.f));
                const float edge = 1.12f + 0.025f * std::sin(t * 46.f) - notch * 0.9f;
                p.push_back(V{0, -0.35f} + polar(a, edge));
            }
            for (size_t i = 1; i + 1 < p.size(); ++i) g.convex({p[0], p[i], p[i + 1]});
            g.curve({0, -0.33f}, {0, -0.7f}, {0.12f, -1.f}, 0.035f, 0.03f);
            break;
        }
        case CLOVER: {
            const int n = seed % 5 == 0 ? 4 : 3;
            for (int i = 0; i < n; ++i) {
                const float a = kPi * 0.5f + 2.f * kPi * static_cast<float>(i) / static_cast<float>(n) + (n == 4 ? kPi / 4 : 0.f);
                const V c = V{0, 0.15f} + polar(a, 0.42f), s = polar(a + kPi * 0.5f, 0.17f);
                g.ellipse(c + s, 0.3f, 0.24f, a); g.ellipse(c - s, 0.3f, 0.24f, a);
                g.convex({{0, 0.15f}, c + s * 2.1f, c - s * 2.1f});
            }
            g.curve({0, 0.12f}, {0.03f, -0.5f}, {0.18f, -1.f}, 0.035f, 0.04f);
            break;
        }
        case BRANCH: {
            const float b = 0.25f * (r(0) - 0.5f);
            g.curve({-b, -1.f}, {b, -0.2f}, {0, 0.7f}, 0.035f, 0.012f);
            for (int i = 0; i < 9; ++i) {
                const float t = 0.1f + 0.1f * static_cast<float>(i), side = i % 2 ? 1.f : -1.f, u = 1.f - t;
                const V a{u * u * -b + 2 * u * t * b, u * u * -1.f + 2 * u * t * -0.2f + t * t * 0.7f};
                const float s = 0.52f * (1.f - 0.45f * t) * (0.85f + 0.3f * r(i + 3));
                g.leaf(a, a + polar(kPi * 0.5f - side * (0.85f + 0.2f * r(i + 13)), s), s * 0.27f, 1.f);
            }
            g.leaf({0, 0.62f}, {0.02f, 1.f}, 0.1f, 1.f);
            break;
        }
        case FERN: {
            const float b = 0.3f + 0.2f * r(0);
            const int n = 17;
            for (int i = 0; i < n; ++i) {
                const float t = static_cast<float>(i + 1) / static_cast<float>(n + 1), l = 0.62f * std::pow(std::sin(kPi * std::pow(1.f - t, 0.75f) * 0.86f + 0.12f), 0.8f);
                const V a{b * t * t, -1.f + 1.95f * t};
                const float up = kPi * 0.5f - std::atan2(2 * b * t, 1.95f);
                for (float side : {1.f, -1.f}) g.leaf(a, a + polar(up - side * 1.15f, l), std::max(0.014f, l * 0.085f), 0.f, 0.3f);
            }
            g.curve({0, -1.f}, {0, 0.f}, {b, 0.95f}, 0.03f, 0.008f);
            break;
        }
        case PINE_NEEDLES: {
            g.line({0, -1.f}, {0, 0.75f}, 0.035f, 0.02f);
            for (int i = 0; i < 30; ++i) {
                const float t = static_cast<float>(i) / 30.f, side = i % 2 ? 1.f : -1.f;
                const V a{0, -0.85f + 1.6f * t};
                g.blade(a, a + polar(kPi * 0.5f - side * (0.55f + 0.35f * r(i)), 0.42f * (1.f - 0.35f * t) * (0.8f + 0.4f * r(i + 40))), 0.05f * side, 0.018f);
            }
            break;
        }
        case PALM_LEAF: {
            const float b = 0.55f;
            for (int i = 0; i < 22; ++i) {
                const float t = 0.12f + 0.88f * static_cast<float>(i) / 22.f, l = 0.66f * std::sin(kPi * std::min(1.f, 0.18f + 0.8f * t)) + 0.08f;
                const V a{b * t * t, -1.f + 1.85f * t - 0.35f * t * t};
                for (float side : {1.f, -1.f}) g.leaf(a, a + polar(kPi * 0.5f - b * t * 1.2f - side * (1.05f - 0.35f * t), l), 0.021f, 0.f, 0.25f);
            }
            g.curve({0, -1.f}, {0.02f, -0.1f}, {b, 0.5f}, 0.035f, 0.01f);
            break;
        }
        case PETAL: {
            std::vector<V> p;
            for (int i = 0; i <= 28; ++i) {
                const float t = static_cast<float>(i) / 28.f, a = -kPi * 0.5f + 2.f * kPi * t, up = std::sin(a);
                const float notch = 0.2f * std::exp(-std::pow((t - 0.5f) / 0.05f, 2.f));
                p.push_back({std::cos(a) * 0.55f * (0.75f + 0.25f * up), up * 0.9f - notch});
            }
            g.around({0, 0}, p);
            break;
        }
        case SAKURA:
            for (int i = 0; i < 5; ++i) {
                const float a = kPi * 0.5f + 2.f * kPi * static_cast<float>(i) / 5.f;
                std::vector<V> p{polar(a, 0.1f)};
                for (int j = 0; j <= 20; ++j) {
                    const float t = static_cast<float>(j) / 20.f, q = (t - 0.5f) * 2.f;
                    const float rad = 0.95f - 0.62f * std::pow(std::fabs(q), 2.6f) - 0.16f * std::exp(-std::pow(q / 0.14f, 2.f));
                    p.push_back(polar(a - q * 0.56f, rad));
                }
                g.around(polar(a, 0.5f), p);
                for (int j = -1; j <= 1; ++j) { const float b = a + kPi / 5.f + 0.16f * static_cast<float>(j); g.line(polar(b, 0.05f), polar(b, 0.3f), 0.012f, 0.012f); g.disc(polar(b, 0.32f), 0.028f); }
            }
            break;
        case DAISY: {
            const int n = 13;
            for (int i = 0; i < n; ++i) { const float a = 2.f * kPi * static_cast<float>(i) / static_cast<float>(n); g.leaf(polar(a, 0.33f), polar(a, 0.98f), 0.12f, 0.f, 0.6f); }
            g.disc({0, 0}, 0.24f);
            break;
        }
        case TULIP:
            g.curve({0, 0.1f}, {0.02f, -0.5f}, {-0.02f, -1.f}, 0.028f, 0.035f);
            g.leaf({0, -0.98f}, {-0.5f, 0.02f}, 0.12f, 0.f, 0.4f); g.leaf({0, -0.98f}, {0.46f, -0.2f}, 0.11f, 0.f, 0.4f);
            g.leaf({-0.1f, 0.06f}, {-0.36f, 0.92f}, 0.2f, 0.f, 0.45f); g.leaf({0.1f, 0.06f}, {0.36f, 0.92f}, 0.2f, 0.f, 0.45f);
            g.leaf({0, 0.02f}, {0, 0.98f}, 0.24f, 0.f, 0.42f); g.ellipse({0, 0.2f}, 0.28f, 0.2f);
            break;
        case ROSE: {
            g.disc({0, 0}, 0.13f);
            for (int ring = 0; ring < 4; ++ring) {
                const int n = 3 + ring;
                const float rad = 0.22f + 0.2f * static_cast<float>(ring);
                for (int i = 0; i < n; ++i) {
                    const float a = 2.f * kPi * (static_cast<float>(i) + 0.37f * static_cast<float>(ring)) / static_cast<float>(n), h = kPi / static_cast<float>(n) * 1.08f;
                    std::vector<V> p;
                    std::vector<float> w;
                    for (int j = 0; j <= 14; ++j) {
                        const float t = static_cast<float>(j) / 14.f, q = t * 2.f - 1.f;
                        p.push_back(polar(a + q * h, rad + 0.05f * (1.f - q * q) + 0.05f * q));
                        w.push_back(0.02f + 0.055f * (1.f - q * q));
                    }
                    g.line(p, w);
                }
            }
            break;
        }
        case GRASS: tuft(g, seed, 13, 0.03f, 0.75f, 1.8f, 0.42f); break;
        case TALL_GRASS: tuft(g, seed, 16, 0.02f, 0.95f, 2.f, 0.3f); break;
        case FOLIAGE: leafage(g, {0, 0}, 0.62f, 0.55f, 16, 0.36f, seed); break;
        case MEADOW:
            tuft(g, seed, 16, 0.024f, 0.6f, 1.6f, 0.8f);
            g.tint(0.2f);
            if (r(90) < 0.4f) { const float x = (r(91) - 0.5f) * 0.8f; g.curve({x, -1.f}, {x, 0}, {x + 0.1f, 0.6f}, 0.018f, 0.014f); for (int i = 0; i < 6; ++i) g.disc(V{x + 0.1f, 0.68f} + polar(static_cast<float>(i) * kPi / 3.f, 0.1f), 0.07f); }
            break;
        case REEDS:
            tuft(g, seed, 9, 0.026f, 0.5f, 1.9f, 0.35f);
            g.tint(-0.7f, 0.f, 0.3f);
            for (int i = 0; i < 2; ++i) { const float x = i ? 0.22f : -0.12f, h = 0.55f + 0.3f * r(i + 60); g.line({x, -1.f}, {x + 0.04f, h + 0.1f}, 0.016f, 0.01f); g.line({x + 0.03f, h - 0.42f}, {x + 0.035f, h - 0.06f}, 0.055f, 0.055f); }
            break;
        case WHEAT: {
            const float b = 0.25f * (r(0) - 0.3f);
            g.curve({0, -1.f}, {0, 0}, {b, 0.35f}, 0.018f, 0.014f);
            for (int i = 0; i < 6; ++i) {
                const V a{b + 0.02f * static_cast<float>(i) * b, 0.28f + 0.1f * static_cast<float>(i)};
                for (float side : {1.f, -1.f}) { g.leaf(a, a + polar(kPi * 0.5f - side * 0.5f, 0.24f), 0.05f, 0.f, 0.5f); g.blade(a + polar(kPi * 0.5f - side * 0.5f, 0.2f), a + polar(kPi * 0.5f - side * 0.34f, 0.52f), 0, 0.007f); }
            }
            break;
        }
        case MUSHROOM: {  // chapéu com pintas em branco
            const V o{0.f, 0.3f};
            std::vector<V> p;
            const int n = 120;
            for (int i = 0; i < n; ++i) {  // cúpula em cima, beira arqueada em baixo
                const V u = polar(2.f * kPi * static_cast<float>(i) / static_cast<float>(n), 1.f);
                const float top = 1.f / std::pow(std::pow(std::fabs(u.x) / 0.84f, 2.3f) + std::pow(std::fabs(u.y) / 0.56f, 2.3f), 1.f / 2.3f);
                const float low = u.y < -1e-3f ? (0.2f + 0.08f * u.x * u.x) / -u.y : 9.f;
                p.push_back(o + u * std::min(top, low));
            }
            g.carved(o, p, {Ink::spot(1.35f + 0.3f * r(1), 0.3f, 0.12f), Ink::spot(2.5f, 0.45f, 0.085f), Ink::spot(0.5f, 0.48f, 0.1f), Ink::spot(3.02f, 0.62f, 0.05f)});
            g.convex({{-0.17f, -0.06f}, {0.17f, -0.06f}, {0.24f, -0.86f}, {0.12f, -0.97f}, {-0.12f, -0.97f}, {-0.24f, -0.86f}});
            break;
        }
        case BUSH:
            g.tint(-1.2f); g.ellipse({0, -0.45f}, 0.6f, 0.42f);
            leafage(g, {0, -0.35f}, 0.78f, 0.55f, 70, 0.2f, seed);
            break;
        case TREE: {
            for (int pass = 0; pass < 3; ++pass) timber(g, {0, -1.f}, kPi * 0.5f, 0.6f, 0.1f, 2, seed, 0.55f, pass);
            for (int k = 0; k < 7; ++k) {  // copas menores, de trás para a frente
                static constexpr float at[7][3] = {{-0.42f, 0.18f, 0.32f}, {0.44f, 0.2f, 0.32f}, {0.f, 0.62f, 0.34f}, {-0.24f, 0.46f, 0.34f}, {0.26f, 0.44f, 0.34f}, {0.02f, 0.18f, 0.36f}, {-0.02f, 0.4f, 0.3f}};
                const V c{at[k][0] + 0.12f * (r(k + 60) - 0.5f), at[k][1] + 0.1f * (r(k + 70) - 0.5f)};
                g.tint(-1.2f); g.ellipse(c, at[k][2] * 0.8f, at[k][2] * 0.7f);
                leafage(g, c, at[k][2], at[k][2] * 0.85f, 30, 0.12f, seed + static_cast<uint32_t>(k) * 97u);
            }
            break;
        }
        case PINE: {
            g.tint(-1.2f); g.line({0, -1.f}, {0, 0.9f}, 0.05f, 0.01f);
            const int n = 9;
            for (int i = 0; i < n; ++i) {
                const float t = static_cast<float>(i) / static_cast<float>(n), y = -0.72f + 1.6f * t, w = 0.66f * (1.f - t) + 0.08f;
                for (float side : {1.f, -1.f}) {
                    const float k = w * (0.85f + 0.3f * r(i * 2 + (side > 0)));
                    const V a{0, y + 0.18f}, b{side * k, y - 0.1f - 0.05f * r(i + 30)};
                    const float lit = -0.5f - side * 0.2f + 0.3f * r(i * 2 + 60 + (side > 0));
                    g.tint(lit - 0.4f, side * 0.6f); g.curve(a, {side * k * 0.5f, y + 0.02f}, b, 0.06f, 0.008f); g.tint(lit, side * 0.9f);
                    for (int j = 1; j < 8; ++j) { const float u = static_cast<float>(j) / 8.f; const V m = a * (1 - u) + b * u; g.blade({m.x, m.y - 0.02f * u}, {m.x + side * 0.05f, m.y - 0.17f * (1.2f - u * 0.6f)}, 0, 0.028f); }
                }
            }
            break;
        }
        case BARE_TREE: for (int pass = 0; pass < 3; ++pass) timber(g, {0, -1.f}, kPi * 0.5f, 0.62f, 0.11f, 5, seed, 0.52f, pass); break;
        case PALM: {
            const float b = 0.22f * (r(0) < 0.5f ? 1.f : -1.f);
            g.tint(-0.7f, -3.f); g.curve({-b, -1.f}, {b * 0.6f, -0.3f}, {b, 0.35f}, 0.075f, 0.045f);
            for (int i = 0; i < 9; ++i) {
                const float a = -0.35f + (kPi + 0.7f) * static_cast<float>(i) / 8.f + (r(i + 5) - 0.5f) * 0.15f, l = 0.72f * (0.85f + 0.2f * r(i + 15));
                const V o{b, 0.36f}, e = o + polar(a, l) + V{0, -0.28f}, m = o + polar(a, l * 0.6f) + V{0, 0.1f};
                std::vector<V> p;
                for (int j = 0; j <= 14; ++j) { const float t = static_cast<float>(j) / 14.f, u = 1 - t; p.push_back({u * u * o.x + 2 * u * t * m.x + t * t * e.x, u * u * o.y + 2 * u * t * m.y + t * t * e.y}); }
                std::vector<float> w(p.size(), 0.012f);
                g.tint(-0.75f + 0.6f * r(i + 25), -0.15f, 0.75f);
                g.line(p, w);
                for (size_t j = 2; j < p.size(); ++j) {
                    const V d = p[j] - p[j - 1];
                    const float dir = std::atan2(d.y, d.x), s = 0.24f * std::sin(kPi * (0.15f + 0.8f * static_cast<float>(j) / 14.f));
                    for (float side : {1.f, -1.f}) g.leaf(p[j], p[j] + polar(dir - side * 0.95f, s) + V{0, -0.05f}, 0.02f, 0.f, 0.3f);
                }
            }
            break;
        }
        case CACTUS: {
            g.line({0, -1.f}, {0, 0.75f}, 0.2f, 0.18f);
            const float h = 0.1f + 0.25f * r(1), k = -0.15f + 0.25f * r(2);
            g.line(std::vector<V>{{0.05f, h - 0.4f}, {0.42f, h - 0.36f}, {0.55f, h - 0.2f}, {0.56f, h + 0.25f}}, {0.1f, 0.11f, 0.11f, 0.1f});
            g.line(std::vector<V>{{-0.05f, k - 0.25f}, {-0.4f, k - 0.2f}, {-0.53f, k - 0.05f}, {-0.54f, k + 0.45f}}, {0.1f, 0.11f, 0.11f, 0.1f});
            for (int i = 0; i < 16; ++i) { const float side = i % 2 ? 1.f : -1.f, y = -0.85f + 0.1f * static_cast<float>(i); g.blade({side * 0.18f, y}, {side * 0.29f, y + 0.05f}, 0, 0.01f); }
            break;
        }
        case ROCK: {
            std::vector<V> p;
            const int n = 7 + static_cast<int>(r(1) * 3.f);
            for (int i = 0; i < n; ++i) { const float a = 2 * kPi * (static_cast<float>(i) + 0.5f * r(i + 4)) / static_cast<float>(n); const V q = polar(a, 0.7f + 0.28f * r(i + 20)); p.push_back({q.x, std::max(-0.5f, q.y * 0.72f)}); }
            std::vector<V> edge = p;
            edge.push_back(p[0]);
            g.line(edge, std::vector<float>(edge.size(), 0.035f));
            const V c{(r(40) - 0.5f) * 0.4f, 0.1f};
            for (int i = 0; i < 3; ++i) g.line(p[static_cast<size_t>(i * n / 3)], c + polar(r(i + 50) * 6.28f, 0.12f), 0.03f, 0.01f);
            g.line(c + V{-0.1f, 0}, c + V{0.12f, -0.1f}, 0.02f, 0.008f);
            break;
        }
        case PEBBLES:
            for (int i = 0; i < 5; ++i) { const float s = 0.16f + 0.2f * r(i); g.blob({(r(i + 10) - 0.5f) * 1.5f, (r(i + 20) - 0.5f) * 1.3f}, s, 0.16f, seed + static_cast<uint32_t>(i) * 17u, 0.72f); }
            break;
        case CRACK: {
            for (int k = 0; k < 4; ++k) {
                float a = 2 * kPi * (static_cast<float>(k) + 0.6f * r(k)) / 4.f;
                V p{0, 0};
                float w = 0.045f;
                for (int i = 0; i < 6; ++i) {
                    a += (r(k * 10 + i + 5) - 0.5f) * 1.3f;
                    const V q = p + polar(a, 0.19f);
                    g.line(p, q, w, w * 0.75f);
                    if (r(k * 10 + i + 60) < 0.35f) g.line(q, q + polar(a + (r(i + k) < 0.5f ? 1.f : -1.f), 0.22f), w * 0.6f, 0.004f);
                    p = q; w *= 0.75f;
                }
            }
            break;
        }
        case STAR: g.star({0, 0}, 5, 1.f, 0.39f); break;
        case STAR_SOFT: {
            std::vector<V> p;
            for (int i = 0; i < 80; ++i) { const float a = 2 * kPi * static_cast<float>(i) / 80.f, c = std::cos(5.f * (a - kPi * 0.5f)); p.push_back(polar(a, 0.68f + 0.26f * c + 0.04f * c * c)); }
            g.around({0, 0}, p);
            break;
        }
        case SPARK4: case SPARK8: {
            const int n = kind == SPARK4 ? 4 : 8;
            for (int i = 0; i < n; ++i) {
                const float a = kPi * 0.5f + 2 * kPi * static_cast<float>(i) / static_cast<float>(n), h = kPi / static_cast<float>(n), l = kind == SPARK8 && i % 2 ? 0.55f : 1.f;
                std::vector<V> p;  // lados côncavos: raios finos que nascem do centro
                for (int j = 0; j <= 10; ++j) { const float t = static_cast<float>(j) / 10.f; p.push_back(polar(a, l * t) + polar(a + kPi * 0.5f, 0.17f * std::pow(1 - t, 2.4f) * (n == 4 ? 1.f : 0.7f))); }
                for (size_t j = 0; j + 1 < p.size(); ++j) {
                    const V e = polar(a, 1.f), u = p[j], v = p[j + 1];
                    auto mirror = [&](V q) { const float d = q.x * e.x + q.y * e.y; return e * (2 * d) - q; };
                    g.convex({u, v, mirror(v), mirror(u)});
                }
                (void)h;
            }
            g.disc({0, 0}, n == 4 ? 0.14f : 0.15f);
            break;
        }
        case STAR_OUTLINE: g.starOutline({0, 0}, 5, 0.94f, 0.38f, 0.05f); break;
        case HEART: g.around({0, 0.05f}, g.heartPath({0, 0}, 0.95f)); break;
        case HEART_OUTLINE: { std::vector<V> p = g.heartPath({0, 0}, 0.9f); p.push_back(p[0]); g.line(p, std::vector<float>(p.size(), 0.06f)); break; }
        case SNOWFLAKE: {
            const float k1 = 0.35f + 0.15f * r(1), k2 = 0.62f + 0.12f * r(2), l = 0.2f + 0.14f * r(3);
            for (int i = 0; i < 6; ++i) {
                const float a = kPi * static_cast<float>(i) / 3.f + kPi * 0.5f;
                g.line({0, 0}, polar(a, 0.97f), 0.035f, 0.03f);
                for (float side : {1.f, -1.f}) { g.line(polar(a, k1), polar(a, k1) + polar(a + side * kPi / 3.f, l * 1.1f), 0.03f, 0.024f); g.line(polar(a, k2), polar(a, k2) + polar(a + side * kPi / 3.f, l * 0.8f), 0.03f, 0.024f); }
                if (seed & 1u) g.line(polar(a, 0.22f), polar(a + kPi / 3.f, 0.22f), 0.028f, 0.028f);
            }
            break;
        }
        case DROP: g.drop({0, -0.35f}, 0.52f, 1.3f); break;
        case RAIN: g.line({0.1f, 1.f}, {-0.1f, -0.9f}, 0.008f, 0.03f); break;
        case BUBBLE: {
            const float q = 0.6f + 0.38f * r(1);
            g.ring({0, 0}, q, q, 0.032f);
            g.arc({0, 0}, q * 0.72f, 2.2f, 3.0f, 0.02f, 0.05f);
            g.disc(polar(2.0f, q * 0.72f), 0.04f);
            break;
        }
        case DISC: g.disc({0, 0}, 0.95f); break;
        case SQUARE: g.rect({0, 0}, 0.82f, 0.82f); break;
        case TRIANGLE: g.star({0, -0.2f}, 3, 1.1f, 0.55f); break;
        case HEXAGON: { std::vector<V> p; for (int i = 0; i < 6; ++i) p.push_back(polar(kPi / 6 + kPi * static_cast<float>(i) / 3.f, 0.95f)); g.convex(p); break; }
        case CLOUD: cloud(g, seed, 5 + static_cast<int>(r(90) * 3.f), false, 0.03f); break;
        case CLOUD_LINE: cloud(g, seed, 5 + static_cast<int>(r(90) * 3.f), true, 0.03f); break;
        case PAW:
            g.ellipse({0, -0.35f}, 0.48f, 0.38f); g.ellipse({-0.22f, -0.55f}, 0.24f, 0.22f); g.ellipse({0.22f, -0.55f}, 0.24f, 0.22f);
            for (int i = 0; i < 4; ++i) { static const float px[4] = {-0.68f, -0.26f, 0.26f, 0.68f}, py[4] = {0.18f, 0.55f, 0.55f, 0.18f}; g.ellipse({px[i], py[i]}, 0.18f, 0.26f, -px[i] * 0.45f); }
            break;
        case BUTTERFLY:
            for (float side : {1.f, -1.f}) {
                std::vector<V> up, low;
                for (int i = 0; i <= 26; ++i) {
                    const float t = 2 * kPi * static_cast<float>(i) / 26.f;
                    const V u = polar(t, 1.f), w{0.45f + u.x * 0.44f, 0.42f + u.y * 0.33f + u.x * 0.2f};
                    up.push_back({side * std::max(0.05f, w.x), w.y});
                    const V l{0.34f + u.x * 0.31f, -0.4f + u.y * 0.32f - u.x * 0.1f};
                    low.push_back({side * std::max(0.05f, l.x), l.y});
                }
                g.around({side * 0.45f, 0.42f}, up); g.around({side * 0.34f, -0.4f}, low);
                g.convex({{0, 0.25f}, {side * 0.3f, 0.3f}, {side * 0.25f, -0.25f}, {0, -0.2f}});
                g.curve({0, 0.5f}, {side * 0.1f, 0.8f}, {side * 0.28f, 0.95f}, 0.015f, 0.012f); g.disc({side * 0.28f, 0.95f}, 0.03f);
                g.leaf({side * 0.42f, -0.62f}, {side * 0.5f, -1.f}, 0.05f, 0, 0.3f);
            }
            g.ellipse({0, 0.05f}, 0.055f, 0.5f);
            break;
        case BIRD: {
            const float f = 0.35f * r(1);
            for (float side : {1.f, -1.f}) {
                std::vector<V> p;
                std::vector<float> w;
                for (int i = 0; i <= 16; ++i) { const float t = static_cast<float>(i) / 16.f; p.push_back({side * t * 0.98f, -0.1f + (0.6f - f) * std::sin(kPi * std::pow(t, 0.75f)) - 0.08f * t}); w.push_back(0.085f * std::pow(1 - t, 0.7f) + 0.004f); }
                g.line(p, w);
            }
            break;
        }
        case FEATHER: {
            const float b = 0.2f;
            for (float side : {1.f, -1.f})
                for (int i = 0; i < 26; ++i) {
                    const float t = 0.2f + 0.78f * static_cast<float>(i) / 26.f;
                    if (r(i + (side > 0 ? 50 : 90)) < 0.06f) continue;  // falhas naturais nas barbas
                    const V a{b * t * t, -1.f + 1.95f * t};
                    const float l = 0.44f * std::sin(kPi * std::pow((t - 0.16f) / 0.86f, 0.7f)) + 0.05f;
                    g.leaf(a, a + polar(kPi * 0.5f - b - side * (0.75f - 0.35f * t), l), 0.04f, 0, 0.5f);
                }
            g.curve({0, -1.f}, {0, 0}, {b, 0.92f}, 0.025f, 0.008f);
            break;
        }
        case NOTE:
            if (seed % 2) {
                g.ellipse({-0.5f, -0.68f}, 0.26f, 0.19f, 0.35f); g.ellipse({0.42f, -0.5f}, 0.26f, 0.19f, 0.35f);
                g.line({-0.28f, -0.62f}, {-0.28f, 0.6f}, 0.035f, 0.035f); g.line({0.64f, -0.44f}, {0.64f, 0.8f}, 0.035f, 0.035f);
                g.convex({{-0.315f, 0.64f}, {0.675f, 0.84f}, {0.675f, 0.56f}, {-0.315f, 0.36f}});
            } else {
                g.ellipse({-0.18f, -0.68f}, 0.28f, 0.2f, 0.35f);
                g.line({0.06f, -0.6f}, {0.06f, 0.9f}, 0.035f, 0.035f);
                g.curve({0.06f, 0.85f}, {0.16f, 0.45f}, {0.5f, 0.3f}, 0.08f, 0.05f, false); g.curve({0.5f, 0.3f}, {0.62f, 0.1f}, {0.42f, -0.2f}, 0.05f, 0.006f);
            }
            break;
        case CROWN: {
            g.rect({0, -0.6f}, 0.78f, 0.1f);
            const float x[5] = {-0.88f, -0.45f, 0, 0.45f, 0.88f}, y[5] = {0.45f, 0.6f, 0.78f, 0.6f, 0.45f};
            for (int i = 0; i < 5; ++i) { const float a = -0.78f + 1.56f * static_cast<float>(i) / 5.f; g.convex({{a, -0.44f}, {a + 0.312f, -0.44f}, {x[i], y[i]}}); g.disc({x[i], y[i] + 0.06f}, 0.09f); }
            g.convex({{-0.78f, -0.44f}, {0.78f, -0.44f}, {0.7f, -0.2f}, {-0.7f, -0.2f}});
            break;
        }
        case GEAR:
            g.ring({0, 0}, 0.52f, 0.52f, 0.2f);
            for (int i = 0; i < 9; ++i) { const float a = 2 * kPi * static_cast<float>(i) / 9.f; const V d = polar(a, 1.f), n{-d.y, d.x}; g.convex({d * 0.62f + n * 0.17f, d * 0.98f + n * 0.11f, d * 0.98f - n * 0.11f, d * 0.62f - n * 0.17f}); }
            break;
        case DIAMOND: {
            const V p[6] = {{-0.95f, 0.3f}, {-0.55f, 0.75f}, {0.55f, 0.75f}, {0.95f, 0.3f}, {0, -0.9f}, {-0.95f, 0.3f}};
            const float w = 0.035f;
            g.line(std::vector<V>(p, p + 6), std::vector<float>(6, w));
            g.line({-0.95f, 0.3f}, {0.95f, 0.3f}, w, w); g.line({-0.32f, 0.3f}, {0, -0.9f}, w, w); g.line({0.32f, 0.3f}, {0, -0.9f}, w, w);
            g.line(std::vector<V>{{-0.55f, 0.75f}, {-0.32f, 0.3f}, {0, 0.75f}, {0.32f, 0.3f}, {0.55f, 0.75f}}, std::vector<float>(5, w));
            break;
        }
        case CONFETTI: {
            const int k = static_cast<int>(r(1) * 4.f);
            if (k == 0) g.rect({0, 0}, 0.7f, 0.32f);
            else if (k == 1) g.disc({0, 0}, 0.42f);
            else if (k == 2) { std::vector<V> p; for (int i = 0; i <= 16; ++i) { const float t = static_cast<float>(i) / 16.f; p.push_back({(t * 2 - 1) * 0.9f, 0.26f * std::sin(t * 9.f)}); } g.line(p, std::vector<float>(p.size(), 0.12f)); }
            else g.star({0, 0}, 3, 0.75f, 0.375f);
            break;
        }
        case SPLAT: {
            std::vector<V> p;
            const int n = 11;
            for (int i = 0; i < n; ++i) {
                const float a = 2 * kPi * (static_cast<float>(i) + 0.5f * r(i)) / static_cast<float>(n), l = 0.45f + 0.42f * r(i + 20) * r(i + 40), w = 0.05f + 0.05f * r(i + 60);
                g.line(polar(a, 0.2f), polar(a, l), 0.13f, w * 0.6f); g.disc(polar(a, l), w);
                if (r(i + 80) < 0.5f) g.ellipse(polar(a, l + 0.16f + 0.1f * r(i + 90)), 0.05f, 0.028f, a);
            }
            g.blob({0, 0}, 0.42f, 0.2f, seed, 1.f, 5);
            break;
        }
        case IMPACT: {
            const int n = 14;
            for (int i = 0; i < n; ++i) { const float a = 2 * kPi * (static_cast<float>(i) + 0.4f * r(i)) / static_cast<float>(n), in = 0.38f + 0.12f * r(i + 20), l = 0.7f + 0.3f * r(i + 40); const V d = polar(a, 1.f), m{-d.y, d.x}; g.convex({d * in, d * (in + 0.12f) + m * 0.05f, d * l, d * (in + 0.12f) - m * 0.05f}); }
            break;
        }
        case PUFF: cloud(g, seed, 4 + static_cast<int>(r(90) * 2.f), true, 0.045f); break;
        case SWEAT: g.drop({-0.35f, -0.3f}, 0.28f, 0.75f); g.drop({0.35f, 0.15f}, 0.2f, 0.55f); break;
        case ANGER:
            for (int i = 0; i < 4; ++i) { const float a = kPi * 0.25f + kPi * 0.5f * static_cast<float>(i); g.arc(polar(a, 1.05f), 0.62f, a + kPi - 0.95f, a + kPi + 0.95f, 0.075f, 0.075f); }
            break;
        case SWIRL: {
            std::vector<V> p;
            std::vector<float> w;
            for (int i = 0; i <= 60; ++i) { const float t = static_cast<float>(i) / 60.f; p.push_back(polar(t * 4.4f * kPi, 0.05f + 0.9f * t)); w.push_back(0.02f + 0.06f * std::sin(kPi * t)); }
            g.line(p, w);
            break;
        }
        case COBWEB:
            for (int i = 0; i < 8; ++i) {
                const float a = kPi * static_cast<float>(i) / 4.f, b = a + kPi / 4.f;
                g.line({0, 0}, polar(a, 1.f), 0.012f, 0.012f);
                for (int k = 1; k <= 5; ++k) { const float q = 0.18f * static_cast<float>(k); const V u = polar(a, q), v = polar(b, q); g.curve(u, (u + v) * 0.41f, v, 0.01f, 0.01f, false); }
            }
            break;
        case BONE: g.line({-0.55f, 0}, {0.55f, 0}, 0.14f, 0.14f); for (float s : {1.f, -1.f}) { g.disc({s * 0.68f, 0.17f}, 0.2f); g.disc({s * 0.68f, -0.17f}, 0.2f); } break;
        case FISH: g.leaf({0.98f, 0}, {-0.6f, 0}, 0.36f, 0.f, 0.4f); g.convex({{-0.38f, 0}, {-0.95f, 0.42f}, {-0.78f, 0}}); g.convex({{-0.38f, 0}, {-0.78f, 0}, {-0.95f, -0.42f}}); g.leaf({0.3f, 0.25f}, {-0.3f, 0.52f}, 0.1f); break;
        case SUN: {  // disco com um brilho recortado e raios de fogo entre raios curtos
            std::vector<V> p;
            const int n = std::max(48, g.sides(0.4f));
            for (int i = 0; i < n; ++i) p.push_back(polar(2.f * kPi * static_cast<float>(i) / static_cast<float>(n), 0.4f));
            g.carved({0, 0}, p, {Ink::almond(1.75f, 3.35f, 0.29f, 0.026f), Ink::almond(3.5f, 3.75f, 0.29f, 0.02f)});
            for (int i = 0; i < 20; ++i) {
                const float a = kPi * static_cast<float>(i) / 10.f;
                if (i % 2) g.leaf(polar(a, 0.49f), polar(a, 0.72f), 0.035f, 0.f, 0.4f);
                else ray(g, a, 0.5f, 0.99f, 0.062f, 0.045f);
            }
            break;
        }
        case SUN_LINE: {  // sol à mão: espiral de pincel e pinceladas soltas
            std::vector<V> p;
            std::vector<float> w;
            for (int i = 0; i <= 90; ++i) {
                const float t = static_cast<float>(i) / 90.f;
                p.push_back(polar(kPi * (0.3f + 4.3f * t), 0.06f + 0.36f * std::min(1.f, t / 0.62f)));
                w.push_back(0.012f + 0.034f * std::pow(std::sin(kPi * (0.05f + 0.95f * t)), 0.7f));
            }
            g.line(p, w);
            for (int i = 0; i < 13; ++i) {
                const float a = 2.f * kPi * (static_cast<float>(i) + 0.3f * (r(i) - 0.5f)) / 13.f, e = (i % 2 ? 0.78f : 0.96f) + 0.06f * r(i + 20);
                const V b = polar(a, 0.56f + 0.04f * r(i + 40)), z = polar(a + 0.05f, e);
                g.curve(b, (b + z) * 0.5f + polar(a + kPi * 0.5f, 0.03f), z, 0.042f, 0.012f);
            }
            break;
        }
        case MOON: {  // crescente com crateras e uma estrela no vão
            std::vector<V> l, k, hl, hr;
            const float horn = 1.02f;  // ângulo das pontas
            const V c{0.f, 0.f}, in{0.36f, 0.f};
            const V tip = polar(horn, 0.94f);
            const float r2 = len(tip - in), b0 = std::atan2(tip.y - in.y, tip.x - in.x);
            const int n = 72;
            const float at[3] = {0.36f, 0.55f, 0.66f}, across[3] = {0.45f, 0.4f, 0.6f}, half[3] = {0.028f, 0.042f, 0.022f}, wide[3] = {0.13f, 0.17f, 0.1f};
            for (int i = 0; i <= n; ++i) {
                const float t = static_cast<float>(i) / static_cast<float>(n);
                const V o = c + polar(horn + (2 * kPi - 2 * horn) * t, 0.94f), q = in + polar(b0 + (2 * kPi - 2 * b0) * t, r2);
                float s0 = 0.5f, e = 0.f;
                for (int j = 0; j < 3; ++j) { const float u = (t - at[j]) / half[j]; if (std::fabs(u) < 1.f) { s0 = across[j]; e = wide[j] * std::sqrt(1.f - u * u); } }
                l.push_back(o); k.push_back(q);
                hl.push_back(o + (q - o) * (s0 - e)); hr.push_back(o + (q - o) * (s0 + e));
            }
            g.slab(l, k, hl, hr);
            g.star({0.52f, 0.1f}, 4, 0.3f, 0.07f);
            g.star({0.74f, -0.34f}, 4, 0.13f, 0.035f);
            break;
        }
        case MOON_FULL: {
            std::vector<V> p;
            const int n = 144;
            for (int i = 0; i < n; ++i) p.push_back(polar(2.f * kPi * static_cast<float>(i) / static_cast<float>(n), 0.94f));
            g.carved({0, 0}, p, {Ink::spot(0.75f, 0.52f, 0.2f), Ink::spot(1.6f, 0.62f, 0.09f), Ink::spot(2.45f, 0.46f, 0.14f), Ink::spot(3.25f, 0.68f, 0.07f), Ink::spot(4.05f, 0.5f, 0.23f), Ink::spot(5.05f, 0.66f, 0.12f), Ink::spot(5.75f, 0.42f, 0.08f)});
            break;
        }
        case FLAME: {  // língua principal com a chama de dentro em branco, duas menores e uma fagulha
            const float s = (r(1) - 0.5f) * 2.f;
            tongue(g, 0.f, -0.86f, 0.86f + 0.12f * r(2), 0.46f, 0.3f * s, 0.07f + 0.04f * r(3), true);
            tongue(g, -0.36f, -0.7f, 0.12f + 0.3f * r(4), 0.17f, -0.2f, 0.05f, false);
            tongue(g, 0.37f, -0.7f, 0.f + 0.35f * r(5), 0.16f, 0.2f, -0.05f, false);
            g.leaf({-0.42f * s - 0.1f, 0.42f}, {-0.36f * s - 0.1f, 0.72f}, 0.055f, 0.f, 0.35f);
            break;
        }
        case HATCH_PATCH: for (int i = 0; i < 7; ++i) { const float y = -0.84f + 0.28f * static_cast<float>(i); g.line({-0.95f + 0.1f * r(i), y}, {0.95f - 0.1f * r(i + 9), y + 0.03f * (r(i + 20) - 0.5f)}, 0.018f, 0.03f); } break;
        case DANDELION: {
            g.leaf({0, -1.f}, {0, -0.55f}, 0.05f, 0, 0.4f); g.line({0, -0.6f}, {0, 0.2f}, 0.012f, 0.01f);
            for (int i = 0; i < 13; ++i) { const float a = kPi * (0.08f + 0.84f * static_cast<float>(i) / 12.f), l = 0.72f * (0.85f + 0.2f * r(i)); g.curve({0, 0.2f}, V{0, 0.2f} + polar(a, l * 0.5f), V{0, 0.2f} + polar(a, l) + V{0, 0.06f}, 0.01f, 0.006f); }
            break;
        }
        default: g.disc({0, 0}, 0.9f); break;
    }
}

/** A linha do traço, medida ao longo do comprimento. */
struct Path {
    std::vector<V> p;
    std::vector<float> cum;
    explicit Path(const std::vector<brush::P2>& in, float step) {
        for (const brush::P2& q : brush::sample(in, step)) {
            const V v{q.x, q.y};
            if (!p.empty() && len(v - p.back()) < 1e-4f) continue;
            cum.push_back(p.empty() ? 0.f : cum.back() + len(v - p.back()));
            p.push_back(v);
        }
    }
    float total() const { return cum.empty() ? 0.f : cum.back(); }
    /** Ponto e direção à distância [s]. As distâncias pedem-se quase sempre por ordem. */
    void at(float s, V* pos, V* dir) const {
        if (p.size() < 2) { *pos = p.empty() ? V{} : p[0]; *dir = {1.f, 0.f}; return; }
        if (seg_ >= p.size() - 1 || cum[seg_] > s) seg_ = 0;
        while (seg_ + 2 < p.size() && cum[seg_ + 1] < s) ++seg_;
        const V a = p[seg_], b = p[seg_ + 1];
        const float l = cum[seg_ + 1] - cum[seg_], t = std::min(1.f, std::max(0.f, (s - cum[seg_]) / l));
        *pos = a + (b - a) * t;
        *dir = (b - a) * (1.f / l);
    }
    /** (ao longo, para o lado) -> folha. */
    V bent(float s, float off) const { V q, d; at(s, &q, &d); return {q.x - d.y * off, q.y + d.x * off}; }
    mutable size_t seg_ = 0;
};

/** Para que lado o traço é bojudo: +1 = à esquerda de quem o percorre, -1 = à direita; um traço quase direito cresce para cima. */
inline float outward(const Path& L) {
    float area = 0.f;
    for (size_t i = 0, j = L.p.size() - 1; i < L.p.size(); j = i++) area += L.p[j].x * L.p[i].y - L.p[i].x * L.p[j].y;
    const float flat = 0.04f * L.total() * L.total();
    if (std::fabs(area) < flat) return L.p.back().x >= L.p.front().x ? 1.f : -1.f;
    return area > 0.f ? 1.f : -1.f;
}

/** Linhas com desenho: tudo se mede ao longo do traço e acompanha as curvas. */
inline bool pattern(Ink& g, const Path& L, float w, const tip::Tip& T, uint32_t seed) {
    const float h = w * 0.5f, total = L.total();
    const int K = T.shape;
    const float fine = std::max(0.35f, std::min(2.5f, w * 0.08f));  // passo das linhas que se dobram
    auto follow = [&](float s0, float s1, float r, auto offset, float step) {
        std::vector<V> p;
        const int n = std::max(1, static_cast<int>(std::ceil((s1 - s0) / step)));
        for (int i = 0; i <= n; ++i) { const float s = s0 + (s1 - s0) * static_cast<float>(i) / static_cast<float>(n); p.push_back(L.bent(s, offset(s))); }
        g.line(p, std::vector<float>(p.size(), r));
    };
    auto straight = [&](float off, float r) { follow(0, total, r, [&](float) { return off; }, fine * 1.5f); };
    /** Repete um motivo de comprimento [period]; [f] recebe o início e o número. Só saem motivos inteiros (o traço cresce sem mudar o que já está). */
    auto each = [&](float period, auto f) {
        period = std::max(0.5f, period);
        const int n = std::max(1, static_cast<int>(std::floor(total / period)));
        for (int i = 0; i < n && !g.full(); ++i) f(static_cast<float>(i) * period, i);
    };
    auto bar = [&](float s0, float o0, float s1, float o1, float r0, float r1) { g.line(L.bent(s0, o0), L.bent(s1, o1), r0, r1); };
    g.identity();
    switch (T.shape) {
        case DOUBLE_LINE: straight(-h * 0.8f, h * 0.2f); straight(h * 0.8f, h * 0.2f); return true;
        case TRIPLE_LINE: straight(-h * 0.88f, h * 0.12f); straight(0, h * 0.34f); straight(h * 0.88f, h * 0.12f); return true;
        case COMB: for (int i = 0; i < 5; ++i) straight(-h * 0.88f + h * 0.44f * static_cast<float>(i), h * 0.1f); return true;
        case WAVE: follow(0, total, h * 0.16f, [&](float s) { return h * 0.84f * std::sin(s * 2 * kPi / (w * 2.2f)); }, w * 0.09f); return true;
        case ZIGZAG: {
            std::vector<V> p;
            const float step = w * 0.7f;
            for (int i = 0; static_cast<float>(i) * step <= total; ++i) p.push_back(L.bent(static_cast<float>(i) * step, i % 2 ? h * 0.82f : -h * 0.82f));
            if (p.size() < 2) p.push_back(L.bent(total, 0));
            g.line(p, std::vector<float>(p.size(), h * 0.18f));
            return true;
        }
        case DASHES: each(w * 4.2f, [&](float s, int) { follow(s, std::min(total, s + w * 2.4f), h, [](float) { return 0.f; }, fine * 1.5f); }); return true;
        case DOTS: each(w * 2.1f, [&](float s, int) { g.disc(L.bent(s, 0), h); }); return true;
        case DASH_DOT: each(w * 6.6f, [&](float s, int) { follow(s, std::min(total, s + w * 2.6f), h, [](float) { return 0.f; }, fine * 1.5f); if (s + w * 4.6f <= total) g.disc(L.bent(s + w * 4.6f, 0), h); }); return true;
        case TICKS: straight(0, h * 0.09f); each(w * 0.4f, [&](float s, int i) { const float l = i % 5 ? 0.45f : 0.95f; bar(s, -h * l, s, h * l, h * 0.06f, h * 0.06f); }); return true;
        case CHAIN: each(w * 1.15f, [&](float s, int i) {
            V q, d; L.at(s + w * 0.55f, &q, &d);
            if (i % 2) bar(s - w * 0.02f, 0, s + w * 1.14f, 0, h * 0.2f, h * 0.2f);
            else g.ring(q, w * 0.66f, h * 0.74f, h * 0.2f, std::atan2(d.y, d.x));
        }); return true;
        case BRAID: for (int k = 0; k < 3; ++k) {  // três fios com a folga onde passam por baixo
            const float per = w * 2.4f, ph = static_cast<float>(k) / 3.f;
            each(per * 0.5f, [&](float s, int i) {
                const float up = (i % 2) ? -1.f : 1.f, s0 = s + ph * per, s1 = s0 + per * 0.5f;
                if (s1 > total) return;
                follow(s0 + per * 0.045f, s1 - per * 0.045f, h * 0.24f, [&](float q) { return up * h * 0.72f * std::cos((q - s0) / (per * 0.5f) * kPi); }, w * 0.12f);
            });
        } return true;
        case STITCH: each(w * 2.f, [&](float s, int) { bar(s, 0, s + w * 1.25f, 0, h * 0.3f, h * 0.3f); g.disc(L.bent(s - w * 0.12f, 0), h * 0.16f); g.disc(L.bent(s + w * 1.37f, 0), h * 0.16f); }); return true;
        case CROSS_STITCH: each(w * 1.15f, [&](float s, int) { bar(s, -h * 0.82f, s + w * 0.85f, h * 0.82f, h * 0.16f, h * 0.16f); bar(s, h * 0.82f, s + w * 0.85f, -h * 0.82f, h * 0.16f, h * 0.16f); }); return true;
        case PEARLS: straight(0, h * 0.07f); each(w * 1.02f, [&](float s, int i) { const float r = i % 6 ? 0.74f : 1.f; g.ring(L.bent(s, 0), h * r * 0.88f, h * r * 0.88f, h * 0.12f); g.disc(L.bent(s - h * 0.28f, -h * 0.28f), h * 0.16f); }); return true;
        case BARBED: for (float up : {1.f, -1.f}) follow(0, total, h * 0.09f, [&](float s) { return up * h * 0.16f * std::sin(s * kPi / (w * 0.8f)); }, w * 0.12f);
            each(w * 2.4f, [&](float s, int) { bar(s + w * 0.7f, -h * 0.95f, s + w * 1.0f, h * 0.95f, h * 0.05f, h * 0.05f); bar(s + w * 1.0f, -h * 0.95f, s + w * 0.7f, h * 0.95f, h * 0.05f, h * 0.05f); g.ring(L.bent(s + w * 0.85f, 0), h * 0.2f, h * 0.3f, h * 0.08f); }); return true;
        case RAIL: straight(-h * 0.6f, h * 0.07f); straight(h * 0.6f, h * 0.07f); each(w * 0.46f, [&](float s, int) { bar(s, -h, s, h, h * 0.13f, h * 0.13f); }); return true;
        case LADDER: straight(-h * 0.88f, h * 0.12f); straight(h * 0.88f, h * 0.12f); each(w * 0.7f, [&](float s, int) { bar(s, -h * 0.88f, s, h * 0.88f, h * 0.09f, h * 0.09f); }); return true;
        case FENCE: straight(-h * 0.25f, h * 0.09f); straight(h * 0.45f, h * 0.09f);
            each(w * 0.55f, [&](float s, int) { const float a = s + w * 0.05f, b = s + w * 0.33f; g.convex({L.bent(a, h), L.bent(b, h), L.bent(b, -h * 0.7f), L.bent((a + b) * 0.5f, -h), L.bent(a, -h * 0.7f)}); }); return true;
        case LACE: straight(-h * 0.8f, h * 0.1f);
            each(w * 0.9f, [&](float s, int) {
                V q, d; L.at(s + w * 0.45f, &q, &d);
                const float a = std::atan2(d.y, d.x);
                const V c{q.x + d.y * h * 0.72f, q.y - d.x * h * 0.72f};
                g.arc(c, w * 0.41f, a, a + kPi, h * 0.09f, h * 0.09f); g.arc(c, w * 0.24f, a, a + kPi, h * 0.07f, h * 0.07f);
                for (int k = 0; k < 5; ++k) g.disc(c + polar(a + kPi * (0.1f + 0.2f * static_cast<float>(k)), w * 0.56f), h * 0.09f);
            }); return true;
        case SCALLOP: each(w * 1.1f, [&](float s, int) { V q, d; L.at(s + w * 0.55f, &q, &d); const float a = std::atan2(d.y, d.x); g.arc({q.x + d.y * h * 0.5f, q.y - d.x * h * 0.5f}, w * 0.5f, a, a + kPi, h * 0.14f, h * 0.14f); }); return true;
        case MEANDER: each(w * 1.25f, [&](float s, int) {
            static const float x[8] = {0, 0, 4, 4, 1.7f, 1.7f, 5, 5}, y[8] = {4, 0, 0, 2.6f, 2.6f, 1.4f, 4, 4};  // sobe, dá a volta para dentro
            const float u = w * 0.25f, r = h * 0.1f;
            std::vector<V> p;
            for (int i = 0; i < 6; ++i) p.push_back(L.bent(s + x[i] * u, h * (0.9f - y[i] * 0.45f)));
            g.line(p, std::vector<float>(p.size(), r));
            bar(s, h * 0.9f, s + 5 * u, h * 0.9f, r, r);
        }); return true;
        case FLAGS: straight(-h * 0.92f, h * 0.05f); each(w * 0.95f, [&](float s, int) { g.convex({L.bent(s + w * 0.05f, -h * 0.9f), L.bent(s + w * 0.85f, -h * 0.9f), L.bent(s + w * 0.45f, h)}); }); return true;
        case LIGHTS: straight(-h * 0.85f, h * 0.05f); each(w * 1.3f, [&](float s, int) { const float c = s + w * 0.6f; bar(c, -h * 0.85f, c, -h * 0.45f, h * 0.13f, h * 0.13f); g.ellipse(L.bent(c, h * 0.2f), h * 0.42f, h * 0.42f); g.convex({L.bent(c - h * 0.13f, -h * 0.4f), L.bent(c + h * 0.13f, -h * 0.4f), L.bent(c + h * 0.36f, h * 0.02f), L.bent(c - h * 0.36f, h * 0.02f)}); }); return true;
        case ZIPPER: each(w * 0.5f, [&](float s, int) { bar(s, -h * 0.95f, s, h * 0.12f, h * 0.11f, h * 0.11f); g.disc(L.bent(s, h * 0.12f), h * 0.17f); bar(s + w * 0.25f, h * 0.95f, s + w * 0.25f, -h * 0.12f, h * 0.11f, h * 0.11f); g.disc(L.bent(s + w * 0.25f, -h * 0.12f), h * 0.17f); }); return true;
        case BAMBOO: each(w * 3.4f, [&](float s, int i) {
            if (total > s + w * 0.4f) follow(s + w * 0.4f, std::min(total, s + w * 3.0f), h * 0.72f, [](float) { return 0.f; }, fine * 2.f);
            bar(s + w * 0.02f, -h * 0.9f, s + w * 0.02f, h * 0.9f, h * 0.09f, h * 0.09f);
            if (rnd(seed, i) < 0.6f) { V q, d; const float side = rnd(seed, i + 500) < 0.5f ? 1.f : -1.f; L.at(s, &q, &d); const float a = std::atan2(d.y, d.x) + side * 0.8f; const V o = L.bent(s, side * h * 0.8f); for (int k = 0; k < 3; ++k) g.leaf(o, o + polar(a + side * (0.35f * static_cast<float>(k) - 0.3f), w * (1.5f - 0.2f * static_cast<float>(k))), w * 0.14f, 0, 0.35f); }
        }); return true;
        case HATCH: each(w * 0.2f, [&](float s, int i) { bar(s, h * (0.95f - 0.1f * rnd(seed, i)), s + w * 0.35f, -h * (0.95f - 0.2f * rnd(seed, i + 7000)), h * 0.05f, h * 0.025f); }); return true;
        case CROSS_HATCH: each(w * 0.22f, [&](float s, int i) { bar(s, h * 0.95f, s + w * 0.4f, -h * (0.95f - 0.15f * rnd(seed, i)), h * 0.045f, h * 0.03f); bar(s, -h * 0.95f, s + w * 0.4f, h * (0.95f - 0.15f * rnd(seed, i + 7000)), h * 0.045f, h * 0.03f); }); return true;
        case FUR: each(std::max(1.f, w * 0.05f), [&](float s, int i) {
            const float side = (rnd(seed, i * 3) - 0.5f) * 0.9f, l = w * (0.45f + 0.35f * rnd(seed, i * 3 + 1));
            const V a = L.bent(s, side * h), b = L.bent(std::min(total, s + l * 0.55f), side * h) + (L.bent(s, 1.f) - L.bent(s, 0.f)) * ((side >= 0 ? 1.f : -1.f) * l * (0.25f + 0.5f * std::fabs(side)));
            g.curve(a, (a + b) * 0.5f + (L.bent(s, 0) - a) * 0.25f, b, w * 0.02f, w * 0.002f, false);
        }); return true;
        case HAIR: for (int k = 0; k < 14; ++k) {  // fios soltos ao longo do traço inteiro, que ondulam cada um à sua maneira
            const float off = (static_cast<float>(k) / 13.f * 2 - 1) * 0.9f, a = rnd(seed, k) * 6.28f, wl = w * (2.5f + 2.f * rnd(seed, k + 40)), from = w * 0.8f * rnd(seed, k + 20) * std::fabs(off);
            std::vector<V> p;
            std::vector<float> r;
            const int n = std::max(2, static_cast<int>(std::ceil((total - from) / (w * 0.14f))));
            const float ends = std::min(total * 0.4f, w * 1.6f);
            for (int i = 0; i <= n && total > from; ++i) {
                const float s = from + (total - from) * static_cast<float>(i) / static_cast<float>(n), e = std::min(1.f, std::min(s - from, total - s) / std::max(1e-3f, ends));
                p.push_back(L.bent(s, h * (off * (0.35f + 0.65f * e) + 0.13f * std::sin(s / wl * 6.28f + a))));
                r.push_back(w * (0.004f + 0.016f * std::sqrt(e)) * (0.7f + 0.6f * rnd(seed, k + 60)));
            }
            g.line(p, r);
        } return true;
        case VINE: follow(0, total, w * 0.025f, [&](float s) { return h * 0.25f * std::sin(s * 2 * kPi / (w * 2.6f)); }, w * 0.12f);
            each(w * 0.42f, [&](float s, int i) {
                const float side = i % 2 ? 1.f : -1.f, base = h * 0.25f * std::sin(s * 2 * kPi / (w * 2.6f));
                V q, d; L.at(s, &q, &d);
                const V o = L.bent(s, base);
                const float a = std::atan2(d.y, d.x) + side * (0.8f + 0.35f * rnd(seed, i)), l = w * (0.4f + 0.14f * rnd(seed, i + 900));
                g.line(o, o + polar(a, l * 0.25f), w * 0.014f, w * 0.012f);
                g.leaf(o + polar(a, l * 0.2f), o + polar(a, l), l * 0.27f, 1.f, 0.35f);
            }); return true;
        case ARROW: {
            const float head = std::min(total * 0.5f, w * 2.4f);
            follow(0, std::max(0.f, total - head * 0.8f), h * 0.42f, [](float) { return 0.f; }, fine * 1.5f);
            V e, d; L.at(total, &e, &d);
            V b, c; L.at(std::max(0.f, total - head), &b, &c);
            const V dir = (e - b) * (1.f / std::max(1e-3f, len(e - b))), n{-dir.y, dir.x};
            g.convex({e, b + n * (head * 0.5f), b + dir * (head * 0.22f)}); g.convex({e, b + dir * (head * 0.22f), b - n * (head * 0.5f)});
            return true;
        }
        // para desenhar à mão: o traço é o contorno e a forma nasce para fora da curva
        case CLOUD_EDGE: case SMOKE_EDGE: case LEAF_EDGE: {
            const float side = outward(L), size = K == LEAF_EDGE ? 0.42f : 1.f;
            float s = 0.f;
            for (int i = 0; s < total && !g.full(); ++i) {
                const float l = w * size * (0.6f + 0.9f * rnd(seed, i * 5)), e = std::min(total, s + l);
                const V a = L.bent(s, 0), b = L.bent(e, 0), d = b - a;
                const float c = len(d);
                s = e;
                if (c < w * 0.04f) continue;
                if (K == LEAF_EDGE && rnd(seed, i * 5 + 1) < 0.16f) continue;  // falhas: a copa respira
                const V t = d * (1.f / c), n = V{t.y, -t.x} * side;
                const float bulge = 0.42f + 0.2f * rnd(seed, i * 5 + 2), r = c * (0.25f + bulge * bulge) / (2.f * bulge);  // arco com a corda e a altura dadas
                const V o = (a + b) * 0.5f + n * (bulge * c - r);
                const float a0 = std::atan2(a.y - o.y, a.x - o.x);
                float sweep = std::atan2(b.y - o.y, b.x - o.x) - a0;
                if (side > 0) { while (sweep <= 0) sweep += 2 * kPi; } else while (sweep >= 0) sweep -= 2 * kPi;
                const float dirn = sweep > 0 ? 1.f : -1.f, curl = K == SMOKE_EDGE ? 3.6f + 1.6f * rnd(seed, i * 5 + 3) : K == CLOUD_EDGE ? 0.35f + 0.8f * rnd(seed, i * 5 + 3) : 0.2f;
                std::vector<V> p;
                std::vector<float> k;
                const int m = 34;
                const float thick = w * (K == LEAF_EDGE ? 0.03f : 0.042f);
                for (int j = 0; j <= m; ++j) {
                    const float u = static_cast<float>(j) / static_cast<float>(m), q = u * (std::fabs(sweep) + curl), in = std::max(0.f, q - std::fabs(sweep)) / curl;
                    p.push_back(o + polar(a0 + dirn * q, r * (1.f - (K == SMOKE_EDGE ? 0.62f : 0.16f) * in)));
                    k.push_back(thick * (0.35f + 0.75f * std::sin(kPi * std::min(1.f, 0.12f + 0.8f * u))) * (1.f - 0.8f * in));
                }
                g.line(p, k);
                if (K == LEAF_EDGE && rnd(seed, i * 5 + 4) < 0.45f) {  // folhas soltas dentro da copa
                    const V z = a - n * (w * (0.3f + 0.7f * rnd(seed, i * 5 + 1))) + t * (w * 0.2f);
                    g.arc(z, w * 0.13f, a0, a0 + dirn * 2.2f, thick * 0.7f, thick * 0.25f);
                }
            }
            return true;
        }
        case CLOUD_BODY: follow(0, total, h * 0.55f, [](float) { return 0.f; }, fine * 1.5f); each(w * 0.2f, [&](float s, int i) {
            const float r = h * (0.32f + 0.4f * rnd(seed, i * 3)), side = i % 2 ? 1.f : -1.f, end = std::min(1.f, 0.35f + std::min(s, total - s) / (w * 0.9f));
            g.disc(L.bent(s, side * (h - r) * end), r * (0.6f + 0.4f * end));
        }); return true;
        case FIRE_EDGE: {
            const float side = outward(L);
            follow(0, total, h * 0.16f, [&](float s) { return h * 0.05f * std::sin(s / w * 5.f); }, fine * 1.5f);
            each(w * 0.2f, [&](float s, int i) {
                V q, d; L.at(s, &q, &d);
                const float ends = std::min(1.f, 0.35f + std::min(s, total - s) / (w * 1.2f)), tall = w * ends * (i % 3 == 0 ? 0.95f + 0.45f * rnd(seed, i) : 0.4f + 0.35f * rnd(seed, i));
                const V n = V{d.y, -d.x} * side, up = V{n.x * 0.75f, n.y * 0.75f - 0.45f} * (1.f / std::max(0.3f, len(V{n.x * 0.75f, n.y * 0.75f - 0.45f}))), t{-up.y, up.x};
                const float lean = (rnd(seed, i + 400) - 0.5f) * 0.7f;
                std::vector<V> p;
                std::vector<float> k;
                for (int j = 0; j <= 20; ++j) {
                    const float u = static_cast<float>(j) / 20.f;
                    p.push_back(q + up * (tall * u) + t * (tall * (lean * u * u * u + 0.09f * std::sin(u * 5.5f + static_cast<float>(i)))));
                    k.push_back(tall * 0.17f * std::pow(0.5f + 0.5f * std::cos(kPi * u), 0.8f) + w * 0.002f);
                }
                g.line(p, k, false);
                if (rnd(seed, i + 900) < 0.12f) g.leaf(q + up * (tall * 1.12f), q + up * (tall * 1.32f), w * 0.035f, 0.f, 0.35f);
            });
            return true;
        }
        case WATER_LINES: for (int k = 0; k < 5; ++k) {  // reflexos: riscos ondulados que engrossam ao meio e se interrompem
            const float off = h * (static_cast<float>(k) - 2.f) * 0.42f;
            float s = -w * rnd(seed, k * 97);
            for (int i = 0; s < total && !g.full(); ++i) {
                const float l = w * (0.7f + 1.8f * rnd(seed, k * 97 + i * 2 + 1)), a = std::max(0.f, s), b = std::min(total, s + l);
                s += l + w * (0.15f + 0.5f * rnd(seed, k * 97 + i * 2 + 2));
                if (b - a < w * 0.15f) continue;
                std::vector<V> p;
                std::vector<float> r;
                for (int j = 0; j <= 28; ++j) {
                    const float u = static_cast<float>(j) / 28.f, x = a + (b - a) * u;
                    p.push_back(L.bent(x, off + h * 0.09f * std::sin(x / w * 7.f + static_cast<float>(k) * 1.7f)));
                    r.push_back(h * 0.055f * std::sin(kPi * u) + w * 0.002f);
                }
                g.line(p, r, false);
            }
        } return true;
        case BOLT: {  // o mesmo raio da luz, a tinta
            std::vector<brush::P2> line;
            for (const V& v : L.p) line.push_back({v.x, v.y});
            for (const tip::Strand& b : tip::strands(line, w, tip::FORKED, static_cast<int32_t>(seed))) {
                std::vector<V> p;
                std::vector<float> r;
                for (size_t i = 0; i < b.p.size(); ++i) { p.push_back({b.p[i].x, b.p[i].y}); r.push_back(std::max(w * 0.003f, w * 0.09f * b.size[i])); }
                g.line(p, r);
            }
            return true;
        }
        case TRUNK: case WOOD_GRAIN: {
            const bool smooth = K == WOOD_GRAIN;
            // cilindro: a luz vem de cima e da esquerda; o lado de lá escurece e ganha um pouco de luz refletida na beira
            auto half = [&](float s) {
                const float tip = std::min(1.f, std::max(0.f, (total - s) / (3.5f * w))), foot = std::max(0.f, 1.f - s / (1.2f * w));
                return h * (0.06f + 0.94f * std::pow(tip, 0.65f)) * (1.f + 0.3f * foot * foot) * (0.94f + 0.12f * tip::detail::along(seed, s / w * 1.3f));
            };
            auto lit = [&](float s, float o) {
                V q, d;
                L.at(s, &q, &d);
                const float side = -(-d.y * -0.75f + d.x * -0.66f) * o;  // > 0 na sombra
                const float n = std::max(0.f, side + 0.15f);
                return 0.18f - 1.35f * n * n + (side > 0.85f ? 0.22f : 0.f) - 0.3f * std::max(0.f, -side - 0.6f);
            };
            const int rows = std::max(1, static_cast<int>(total / (w * 0.12f))), bands = 12;
            auto strip = [&](float s0, float s1, float o0, float o1, float shift) {
                const V a = L.bent(s0, o0 * half(s0)), b = L.bent(s1, o0 * half(s1)), c = L.bent(s1, o1 * half(s1)), e = L.bent(s0, o1 * half(s0));
                g.tint(lit((s0 + s1) * 0.5f, (o0 + o1) * 0.5f) + shift);
                g.convex({a, b, c, e});
            };
            if (!smooth) {
                std::vector<V> p; std::vector<float> rr;
                for (int i = 0; i <= rows; ++i) { const float s = total * static_cast<float>(i) / static_cast<float>(rows); p.push_back(L.bent(s, 0.f)); rr.push_back(half(s) + w * 0.018f); }
                g.tint(-1.9f); g.line(p, rr, false);
            }
            for (int i = 0; i < rows && !g.full(); ++i)
                for (int b = 0; b < bands; ++b)
                    strip(total * static_cast<float>(i) / static_cast<float>(rows), total * static_cast<float>(i + 1) / static_cast<float>(rows), -1.f + 2.f * static_cast<float>(b) / bands, -1.f + 2.f * static_cast<float>(b + 1) / bands, 0.f);
            // veios: fios compridos que seguem o tronco e se desviam juntos à volta dos nós
            const float gap = w * (smooth ? 0.05f : 0.09f);
            for (int i = 0; static_cast<float>(i) * gap < total && !g.full(); ++i) {
                const float s0 = static_cast<float>(i) * gap, l = w * (0.5f + 2.2f * rnd(seed, i * 5)), off = rnd(seed, i * 5 + 1) * 1.9f - 0.95f;
                if (s0 + l > total) continue;
                std::vector<V> p; std::vector<float> rr;
                for (int j = 0; j <= 14; ++j) {
                    const float u = static_cast<float>(j) / 14.f, s = s0 + l * u;
                    const float o = std::min(0.97f, std::max(-0.97f, off + 0.3f * (tip::detail::field(seed + 40u, s / w * 1.1f, off * 1.2f) - 0.5f)));
                    p.push_back(L.bent(s, o * half(s)));
                    rr.push_back(w * (smooth ? 0.011f : 0.012f) * std::sin(kPi * (0.03f + 0.94f * u)) * (0.4f + rnd(seed, i * 5 + 2)));
                }
                const float mid = lit(s0 + l * 0.5f, off);
                g.tint(smooth ? mid + (rnd(seed, i * 5 + 3) < 0.55f ? -0.38f : 0.32f) : (rnd(seed, i * 5 + 3) < 0.7f ? -1.6f : mid + 0.3f));
                g.line(p, rr, false);
            }
        } return true;
        case SPEED_LINES: each(w * 0.06f, [&](float s, int i) {
            const float l = w * (0.8f + 2.4f * rnd(seed, i * 3)), off = (rnd(seed, i * 3 + 1) * 2 - 1) * h, r = w * (0.004f + 0.014f * rnd(seed, i * 3 + 2));
            if (s + l > total) return;
            std::vector<V> p;
            std::vector<float> k;
            for (int j = 0; j <= 16; ++j) {  // segue a curva do traço; grossa a 40 % e fina nas pontas
                const float u = static_cast<float>(j) / 16.f;
                p.push_back(L.bent(s + l * u, off));
                k.push_back(r * (0.05f + 0.95f * (u < 0.4f ? u / 0.4f : (1.f - u) / 0.6f)));
            }
            g.line(p, k, false);
        }); return true;
        default: return false;
    }
}

/** Aparo chato ou oval arrastado: a união das pontas por onde passou (cada troço é o invólucro de duas pontas seguidas). */
inline void nib(Ink& g, const Path& L, float w, const tip::Tip& T, float taper) {
    g.identity();
    const float total = L.total(), rnd2 = std::max(0.03f, T.round), ends = std::min(total / 2.2f, w * 2.2f * taper);
    std::vector<V> tip;
    if (T.square) {
        // cantos um pouco redondos: um aparo real não corta o papel
        const float rx = 0.5f, ry = 0.5f * rnd2, c = std::min(rx, ry) * 0.35f;
        for (int k = 0; k < 4; ++k) {
            const float cx = (k == 0 || k == 3 ? 1.f : -1.f) * (rx - c), cy = (k < 2 ? 1.f : -1.f) * (ry - c);
            for (int i = 0; i <= 3; ++i) tip.push_back(V{cx, cy} + polar(kPi * 0.5f * (static_cast<float>(k) + static_cast<float>(i) / 3.f), c));
        }
    } else for (int i = 0; i < 40; ++i) { const float a = 2 * kPi * static_cast<float>(i) / 40.f; tip.push_back({std::cos(a) * 0.5f, std::sin(a) * 0.5f * rnd2}); }
    const size_t n = tip.size();
    const float fixed = -T.angle * kPi / 180.f;
    auto place = [&](size_t i, std::vector<V>* out) {
        V q, d;
        L.at(L.cum[i], &q, &d);
        const float rot = T.follow ? std::atan2(d.y, d.x) + kPi * 0.5f + fixed : fixed, cs = std::cos(rot), sn = std::sin(rot);
        float k = 1.f;
        if (ends > 0.f) { const float u = 1.f - std::min(1.f, std::min(L.cum[i], total - L.cum[i]) / ends); k = 0.06f + 0.94f * std::sqrt(std::max(0.f, 1.f - u * u)); }
        out->resize(n);
        for (size_t j = 0; j < n; ++j) { const V v = tip[j] * (w * k); (*out)[j] = {L.p[i].x + cs * v.x - sn * v.y, L.p[i].y + sn * v.x + cs * v.y}; }
    };
    auto hull = [](std::vector<V> p) {
        std::sort(p.begin(), p.end(), [](V a, V b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
        std::vector<V> h(p.size() * 2);
        size_t k = 0;
        auto turn = [](V o, V a, V b) { return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x); };
        for (size_t i = 0; i < p.size(); ++i) { while (k >= 2 && turn(h[k - 2], h[k - 1], p[i]) <= 0) --k; h[k++] = p[i]; }
        for (size_t i = p.size() - 1, t = k + 1; i-- > 0;) { while (k >= t && turn(h[k - 2], h[k - 1], p[i]) <= 0) --k; h[k++] = p[i]; }
        h.resize(k > 0 ? k - 1 : 0);
        return h;
    };
    std::vector<V> a, b;
    place(0, &a);
    if (L.p.size() < 2) { g.convex(hull(a)); return; }
    for (size_t i = 1; i < L.p.size() && !g.full(); ++i) {
        place(i, &b);
        std::vector<V> both = a;
        both.insert(both.end(), b.begin(), b.end());
        g.convex(hull(std::move(both)));
        a = b;
    }
}

/** Formas que ficam de pé na folha (o chão está em baixo) e não rodam com o traço. */
inline bool upright(int kind) {
    switch (kind) {
        case GRASS: case MEADOW: case REEDS: case WHEAT: case MUSHROOM: case BUSH: case TREE: case PINE: case BARE_TREE: case PALM: case CACTUS: case TULIP: case TALL_GRASS: return true;
        default: return false;
    }
}

}  // namespace detail

namespace detail {

/** Uma forma já desenhada, num quadrado de lado 2 com o y da folha: o que custa é desenhá-la, não pousá-la. */
struct Mould { std::vector<float> polys, tones; float reach = 0.f; };  // reach: o ponto mais longe do centro
constexpr uint32_t kMoulds = 24;  // desenhos diferentes de cada forma

inline std::shared_ptr<const Mould> mould(int kind, uint32_t variant, float half, bool shaded) {
    static std::mutex lock;
    static std::unordered_map<uint64_t, std::shared_ptr<const Mould>> all;
    static size_t held = 0;
    const int size = std::max(0, static_cast<int>(std::ceil(std::log2(std::max(1.f, half)))));  // o pormenor das curvas depende do tamanho
    const uint64_t key = (static_cast<uint64_t>(kind) << 24) | (static_cast<uint64_t>(size) << 16) | (static_cast<uint64_t>(variant) << 1) | (shaded ? 1u : 0u);
    {
        std::lock_guard<std::mutex> hold(lock);
        const auto it = all.find(key);
        if (it != all.end()) return it->second;
    }
    auto m = std::make_shared<Mould>();
    const float real = static_cast<float>(1 << std::min(size, 16));
    Ink g(m->polys, shaded ? &m->tones : nullptr);
    g.at(0.f, 0.f, real, 0.f);
    if (shaded) g.tint(-0.1f, -0.1f, 0.4f);
    draw(g, kind, variant * 2731u + 1u);
    for (size_t k = 0; k < m->polys.size();) {
        const size_t n = static_cast<size_t>(m->polys[k]);
        for (size_t i = 1; i <= 2 * n; ++i) m->polys[k + i] /= real;
        for (size_t i = 0; i < n; ++i) m->reach = std::max(m->reach, std::hypot(m->polys[k + 1 + 2 * i], m->polys[k + 2 + 2 * i]));
        k += 1 + 2 * n;
    }
    std::lock_guard<std::mutex> hold(lock);
    if (held > 6000000) { all.clear(); held = 0; }  // uns 24 MB
    held += m->polys.size() + m->tones.size();
    all[key] = m;
    return m;
}

/** Pousa a forma na folha. [shift] clareia ou escurece toda. */
inline void stampMould(std::vector<float>& out, std::vector<float>* tones, const Mould& m, V at, float half, float rot, bool flip, float shift) {
    if (out.size() + m.polys.size() > kMaxFloats) return;
    const float c = std::cos(rot) * half, s = std::sin(rot) * half, f = flip ? -1.f : 1.f;
    size_t w = out.size();
    out.resize(w + m.polys.size());
    for (size_t k = 0; k < m.polys.size();) {
        const size_t n = static_cast<size_t>(m.polys[k]);
        out[w] = m.polys[k];
        for (size_t i = 0; i < n; ++i) {
            const size_t j = flip ? n - 1 - i : i;  // o espelho vira a peça ao contrário
            const float x = m.polys[k + 1 + 2 * i] * f, y = m.polys[k + 2 + 2 * i];
            out[w + 1 + 2 * j] = at.x + c * x - s * y;
            out[w + 2 + 2 * j] = at.y + s * x + c * y;
        }
        w += 1 + 2 * n; k += 1 + 2 * n;
    }
    if (!tones) return;
    size_t v = 0;
    for (size_t k = 0; k < m.polys.size(); k += 1 + 2 * static_cast<size_t>(m.polys[k])) {
        const size_t n = static_cast<size_t>(m.polys[k]);
        for (size_t i = 0; i < n; ++i) tones->push_back(std::min(1.f, std::max(0.f, m.tones[v + (flip ? n - 1 - i : i)] + shift)));
        v += n;
    }
}

/** Passa as peças para a ordem em que se pintam: a da frente primeiro. */
inline void frontFirst(std::vector<float>* polys, std::vector<float>* tones) {
    std::vector<float> p(polys->size()), t(tones->size());
    size_t w = p.size(), v = t.size(), r = 0;
    for (size_t k = 0; k < polys->size();) {
        const size_t n = static_cast<size_t>((*polys)[k]), all = 1 + 2 * n;
        w -= all; v -= n;
        std::copy_n(polys->begin() + static_cast<std::ptrdiff_t>(k), all, p.begin() + static_cast<std::ptrdiff_t>(w));
        std::copy_n(tones->begin() + static_cast<std::ptrdiff_t>(r), n, t.begin() + static_cast<std::ptrdiff_t>(v));
        k += all; r += n;
    }
    polys->swap(p);
    tones->swap(t);
}

}  // namespace detail

/** Uma forma pousada na folha. */
struct Cast {
    std::shared_ptr<const detail::Mould> mould;
    V at;
    float half = 0, rot = 0, shift = 0;
    bool flip = false;
    bool operator==(const Cast& o) const {
        return mould == o.mould && at.x == o.at.x && at.y == o.at.y && half == o.half && rot == o.rot && shift == o.shift && flip == o.flip;
    }
    float reach() const { return mould->reach * half; }
};

/** Se o traço é feito de formas independentes, pousadas ao longo dele. */
inline bool scattered(const tip::Tip& T) { return T.shape != NIB && T.shape >= LEAF; }

/** Onde caem as formas do traço, da primeira à última. Cada posição tem os seus números, que não dependem do comprimento do traço. */
inline std::vector<Cast> casts(const std::vector<brush::P2>& points, float width, const tip::Tip& T, uint32_t seed, bool shaded) {
    std::vector<Cast> out;
    if (points.empty() || width <= 0.f) return out;
    const detail::Path L(points, std::max(0.4f, std::min(4.f, width * 0.12f)));
    const float step = std::max(1.f, width * std::max(0.05f, T.spacing)), total = L.total();
    const bool stands = detail::upright(T.shape);
    size_t floats = 0;
    int id = 0;
    for (float s = 0.f; s <= total + 1e-3f && floats <= kMaxFloats; s += step)
        for (int k = 0; k < std::max(1, T.count); ++k, ++id) {
            const uint32_t own = seed * 7919u + static_cast<uint32_t>(id) * 104729u + 1u;
            V q, d;
            L.at(s, &q, &d);
            const float lat = (rnd(own, 1) * 2 - 1) * T.scatter * width * 0.5f, lon = (rnd(own, 2) * 2 - 1) * std::min(step, T.scatter * width) * 0.5f;
            Cast c;
            c.half = width * 0.5f * (1.f - T.sizeJitter * rnd(own, 3));
            // de pé, a forma nasce do traço e cresce para cima
            const float lift = stands ? -c.half * 0.95f : 0.f, dy = d.x * lat + d.y * lon;
            c.rot = (T.follow ? std::atan2(d.y, d.x) + kPi * 0.5f : 0.f) + (T.angle + (rnd(own, 4) - 0.5f) * T.turn) * kPi / 180.f;
            // cada uma tem o seu tom, e as que caem mais acima apanham mais luz
            c.shift = 0.12f * (rnd(own, 7) - 0.5f) + (stands ? 0.f : -0.16f * std::min(1.f, std::max(-1.f, dy / width)));
            c.mould = detail::mould(T.shape, static_cast<uint32_t>(rnd(own, 6) * static_cast<float>(detail::kMoulds)), c.half, shaded);
            c.at = {q.x - d.y * lat + d.x * lon, q.y + dy + lift};
            c.flip = stands && rnd(own, 5) < 0.5f;
            if (floats + c.mould->polys.size() > kMaxFloats) continue;
            floats += c.mould->polys.size();
            out.push_back(std::move(c));
        }
    return out;
}

/** As peças de [list]. Com [tones], também o tom de cada vértice, e as peças vêm da frente para trás. */
inline std::vector<float> pieces(const std::vector<Cast>& list, std::vector<float>* tones) {
    std::vector<float> out;
    for (const Cast& c : list) detail::stampMould(out, tones, *c.mould, c.at, c.half, c.rot, c.flip, c.shift);
    if (tones) detail::frontFirst(&out, tones);
    return out;
}

/** As peças do traço [points] com a espessura [width]. Com [tones], também o tom de cada vértice, e as peças vêm da frente para trás. */
inline std::vector<float> build(const std::vector<brush::P2>& points, float width, const tip::Tip& T, float taper, uint32_t seed, std::vector<float>* tones = nullptr) {
    std::vector<float> out;
    if (points.empty() || width <= 0.f) return out;
    if (scattered(T)) return pieces(casts(points, width, T, seed, tones != nullptr), tones);
    Ink g(out, tones);
    const detail::Path L(points, std::max(0.4f, std::min(4.f, width * 0.12f)));
    auto done = [&] { if (tones) detail::frontFirst(&out, tones); return std::move(out); };
    if (T.shape == NIB) { detail::nib(g, L, width, T, taper); return done(); }
    if (L.p.size() < 2) { g.identity(); g.disc(L.p[0], width * 0.2f); return done(); }
    if (detail::pattern(g, L, width, T, seed)) return done();
    return pieces(casts(points, width, T, seed, tones != nullptr), tones);
}

}  // namespace studio::shapes
