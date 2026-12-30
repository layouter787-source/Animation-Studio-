// Os pincéis do 3D e o relevo que cada um deixa na peça. Não têm nada a ver com os de desenhar: não pintam, mudam a forma.
// Uns enchem uma superfície (rocha, escamas, casca): o relevo é uma conta sobre o sítio no espaço, e por isso passar outra vez não o borra.
// Outros seguem o traço (corda, costura, corrente): a conta é sobre o caminho andado e a distância ao meio. Só contas, próprias da app.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "studio_world.hpp"

namespace studio::sculpt {

using world::Vec;

/** A ordem é a dos botões; cada família vai de seguida. */
enum class Brush : int {
    Clay, Draw, Inflate, Crease, Pinch, Flatten, Smooth, Grab, Pull, Mask,                                   // forma
    Scrape, Fill, Twirl, Layer, Cut, Groove, Cord, Vein, Spike,                                             // recorte
    Rock, Scales, Skin, Bark, Cracks, Craters, Bubbles, Sand, Sponge, Crystal, Moss, Lava,                   // superfície
    Rope, Braid, Stitch, Chain, Zip, Rivet, Tread, Brick, Dragon, Feather, Fur, Muscle, Fold                 // detalhes
};
constexpr int kBrushes = 44, kFamilies = 4;
constexpr int kFamilyAt[kFamilies + 1] = {0, 10, 19, 31, kBrushes};
constexpr int familyOf(Brush b) { int f = 0; while (static_cast<int>(b) >= kFamilyAt[f + 1]) ++f; return f; }

/** Enche a superfície; segue o traço; ou os dois: tem relevo próprio. */
constexpr bool fills(Brush b) { return b == Brush::Layer || (b >= Brush::Rock && b <= Brush::Lava); }
constexpr bool follows(Brush b) { return (b >= Brush::Cut && b <= Brush::Spike) || b >= Brush::Rope; }
constexpr bool embosses(Brush b) { return fills(b) || follows(b); }
/** Tem pormenor pequeno, que pede uma peça com muitas faces? */
constexpr bool fine(Brush b) { return b >= Brush::Rock; }

namespace relief {

inline float hash(int x, int y, int z, int k = 0) {
    uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u + static_cast<uint32_t>(z) * 2147483647u + static_cast<uint32_t>(k) * 1274126177u;
    h = (h ^ (h >> 13)) * 1274126177u; h ^= h >> 16; h *= 2246822519u; h ^= h >> 13;
    return static_cast<float>(h & 0xFFFFFFu) / 16777215.f;
}
inline float clamp(float v) { return std::max(0.f, std::min(1.f, v)); }
inline float ease(float v) { v = clamp(v); return v * v * (3.f - 2.f * v); }
inline float dome(float d) { return std::fabs(d) >= 1.f ? 0.f : std::sqrt(1.f - d * d); }
inline int low(float v) { return static_cast<int>(std::floor(v)); }
/** Um acaso liso, de 0 a 1. */
inline float noise(Vec p) {
    const int x = low(p.x), y = low(p.y), z = low(p.z);
    const float u = ease(p.x - static_cast<float>(x)), v = ease(p.y - static_cast<float>(y)), w = ease(p.z - static_cast<float>(z));
    const auto line = [&](int j, int k) { const float a = hash(x, j, k); return a + (hash(x + 1, j, k) - a) * u; };
    const float a = line(y, z), b = line(y + 1, z), c = line(y, z + 1), d = line(y + 1, z + 1), e = a + (b - a) * v, f = c + (d - c) * v;
    return e + (f - e) * w;
}
inline float rough(Vec p) { return noise(p) * 0.55f + noise(p * 2.03f + Vec{7.1f, 3.7f, 1.9f}) * 0.3f + noise(p * 4.1f + Vec{2.3f, 8.9f, 5.1f}) * 0.15f; }
/** Pedras encostadas: a mais perto, a segunda, para onde fica o meio dela, e quem é. */
struct Cell { float near = 9, next = 9; Vec to; float who = 0; Vec lean; };
inline Cell cells(Vec p, float loose = 0.8f) {
    Cell c;
    const int x = low(p.x), y = low(p.y), z = low(p.z);
    int bx = 0, by = 0, bz = 0;
    for (int k = z - 1; k <= z + 1; ++k) for (int j = y - 1; j <= y + 1; ++j) for (int i = x - 1; i <= x + 1; ++i) {
        const Vec q{static_cast<float>(i) + 0.5f + (hash(i, j, k, 1) - 0.5f) * loose, static_cast<float>(j) + 0.5f + (hash(i, j, k, 2) - 0.5f) * loose, static_cast<float>(k) + 0.5f + (hash(i, j, k, 3) - 0.5f) * loose};
        const Vec d = p - q;
        const float l = std::sqrt(dot(d, d));
        if (l < c.near) { c.next = c.near; c.near = l; c.to = d; bx = i; by = j; bz = k; } else if (l < c.next) c.next = l;
    }
    c.who = hash(bx, by, bz, 4);
    c.lean = {hash(bx, by, bz, 5) - 0.5f, hash(bx, by, bz, 6) - 0.5f, hash(bx, by, bz, 7) - 0.5f};
    return c;
}

/** O tamanho do desenho (em raios do pincel) e a altura dele. */
struct Shape { float cell, high; };
inline Shape shapeOf(Brush b) {
    switch (b) {
        case Brush::Layer: return {1.f, 0.16f};
        case Brush::Cut: return {1.f, 0.24f};
        case Brush::Groove: case Brush::Cord: case Brush::Vein: return {1.f, 0.24f};
        case Brush::Spike: return {1.f, 0.9f};
        case Brush::Rock: return {0.62f, 0.24f};
        case Brush::Scales: return {0.4f, 0.13f};
        case Brush::Skin: return {0.26f, 0.05f};
        case Brush::Bark: return {0.3f, 0.2f};
        case Brush::Cracks: return {0.7f, 0.18f};
        case Brush::Craters: return {0.7f, 0.17f};
        case Brush::Bubbles: return {0.45f, 0.2f};
        case Brush::Sand: return {0.13f, 0.055f};
        case Brush::Sponge: return {0.32f, 0.17f};
        case Brush::Crystal: return {0.55f, 0.32f};
        case Brush::Moss: return {0.3f, 0.16f};
        case Brush::Lava: return {0.6f, 0.2f};
        case Brush::Fur: return {1.f, 0.17f};
        case Brush::Rope: case Brush::Braid: case Brush::Muscle: return {1.f, 0.3f};
        case Brush::Fold: return {1.f, 0.26f};
        default: return {1.f, 0.2f};
    }
}

/** O relevo dos que enchem, em [q] (o sítio a dividir pelo tamanho do desenho). */
inline float field(Brush b, Vec q) {
    switch (b) {
        case Brush::Layer: return 1.f;
        case Brush::Rock: { const Cell c = cells(q + Vec{noise(q * 1.7f), noise(q * 1.7f + Vec{9, 0, 0}), noise(q * 1.7f + Vec{0, 9, 0})} * 0.35f); return clamp((c.next - c.near) * 1.5f) * (0.55f + 0.45f * c.who) + dot(c.lean, c.to) * 0.7f + (rough(q * 2.5f) - 0.5f) * 0.35f - 0.15f; }
        case Brush::Scales: { const Cell c = cells(q, 0.68f); return clamp((c.next - c.near) * 5.f) * (0.35f + 0.65f * dome(c.near / 0.85f)); }
        case Brush::Skin: { const Cell c = cells(q, 0.95f), d = cells(q * 0.45f + Vec{3, 1, 7}, 0.95f); return clamp((c.next - c.near) * 3.2f) * 0.6f - (1.f - ease((d.next - d.near) * 5.f)) * 0.7f; }
        case Brush::Bark: { const Vec p{q.x + (noise(q * 0.8f) - 0.5f) * 1.2f, q.y * 0.17f, q.z + (noise(q * 0.8f + Vec{5, 5, 5}) - 0.5f) * 1.2f}; const Cell c = cells(p, 0.9f); return ease((c.next - c.near) * 2.6f) * (0.7f + 0.3f * c.who) + (rough({q.x * 2, q.y * 0.6f, q.z * 2}) - 0.5f) * 0.4f - 0.25f; }
        case Brush::Cracks: { const Cell c = cells(q + Vec{noise(q * 2.f), noise(q * 2.f + Vec{4, 0, 0}), noise(q * 2.f + Vec{0, 4, 0})} * 0.4f, 1.f); return -(1.f - ease((c.next - c.near) * 6.f)); }
        case Brush::Craters: { const Cell c = cells(q, 0.9f); const float r = 0.28f + 0.26f * c.who, d = c.near / r; return d < 1.f ? -0.9f + 1.35f * d * d : 0.45f * std::exp(-(d - 1.f) * 5.f); }
        case Brush::Bubbles: { const Cell c = cells(q, 0.8f); return dome(c.near / (0.3f + 0.22f * c.who)); }
        case Brush::Sand: return rough(q) * 2.f - 1.f;
        case Brush::Sponge: { const Cell c = cells(q, 0.9f); return -ease(1.25f - c.near / (0.3f + 0.25f * c.who)); }
        case Brush::Crystal: { const Cell c = cells(q, 0.9f); return 0.25f + 0.55f * c.who + dot(c.lean, c.to) * 2.2f; }
        case Brush::Moss: { const Cell c = cells(q, 1.f), d = cells(q * 0.52f + Vec{3, 3, 3}, 1.f); return dome(c.near / 0.75f) * 0.55f + dome(d.near / 0.9f) * 0.6f + (rough(q * 1.3f) - 0.5f) * 0.5f; }
        case Brush::Lava: { const Cell c = cells(q + Vec{noise(q * 1.5f), 0, noise(q * 1.5f + Vec{0, 6, 0})} * 0.4f, 1.f); return ease((c.next - c.near) * 3.4f) * (0.65f + 0.35f * c.who) - 0.2f; }
        default: return 0.f;
    }
}

/** O relevo dos que seguem o traço: [u] é o caminho andado e [v] a distância ao meio, em raios do pincel (v de -1 a 1). */
inline float track(Brush b, float u, float v) {
    constexpr float kPi = 3.1415927f;
    const float a = std::fabs(v);
    const auto frac = [](float x) { return x - std::floor(x); };
    /** Quanto se está dentro de um retângulo de cantos redondos: 0 fora, 1 lá para dentro. */
    const auto plate = [](float x, float y, float w, float h, float rim) { return ease(std::min(w - std::fabs(x), h - std::fabs(y)) / rim); };
    switch (b) {
        case Brush::Cut: return a < 0.22f ? -(1.f - a / 0.22f) : 0.22f * std::exp(-(a - 0.22f) * 9.f) * ease((a - 0.22f) * 14.f);
        case Brush::Groove: return -dome(a / 0.55f);
        case Brush::Cord: return dome(a / 0.5f);
        case Brush::Vein: { const float c = (noise({u * 0.9f, 3.3f, 0}) - 0.5f) * 0.9f, w = 0.16f + 0.12f * noise({u * 0.7f, 9.1f, 0}), d = (noise({u * 1.3f, 21.f, 0}) - 0.5f) * 1.5f; return std::max(dome((v - c) / w), 0.6f * dome((v - d) / (w * 0.6f))); }
        case Brush::Spike: { const float x = (frac(u / 1.15f) - 0.5f) * 1.15f, d = std::sqrt(x * x + v * v) / 0.5f; const float k = clamp(1.f - d); return k * k * 0.35f + k * 0.65f; }
        case Brush::Rope: { const float s = std::fabs(std::sin(kPi * (u * 1.5f + v * 0.8f))); return dome(a / 0.62f) * (0.55f + 0.45f * std::sqrt(s)); }
        case Brush::Braid: {
            float h = 0;
            for (int k = 0; k < 3; ++k) { const float p = kPi * (u * 0.8f + 2.f * static_cast<float>(k) / 3.f), c = 0.42f * std::sin(p), up = std::cos(2.f * p); h = std::max(h, dome((v - c) / 0.36f) * (0.72f + 0.28f * up)); }
            return h;
        }
        case Brush::Stitch: {  // a linha entra e sai do pano, e o pano afunda um pouco
            const float x = (frac(u / 0.8f) - 0.5f) * 0.8f, y = v + x * 0.25f, end = std::max(0.f, std::fabs(x) - 0.2f), d = std::sqrt(end * end + y * y);
            return std::max(dome(d / 0.17f), -0.3f * std::exp(-a * a * 9.f));
        }
        case Brush::Chain: {
            const auto link = [&](float x, bool flat) {
                const float side = std::max(0.f, std::fabs(x) - 0.26f);
                if (!flat) return 0.95f * dome(std::sqrt(side * side + v * v) / 0.15f);  // de lado
                const float d = std::sqrt(side * side + v * v);
                return 0.75f * dome((d - 0.34f) / 0.15f);
            };
            const float x = frac(u / 1.5f) * 1.5f;
            return std::max({link(x - 0.375f, true), link(x - 1.125f, false), link(x - 1.875f, true), link(x + 0.375f, false)});
        }
        case Brush::Zip: {
            const float x = frac(u / 0.44f), left = plate(x - 0.25f, v + 0.12f, 0.17f, 0.24f, 0.07f), right = plate(x - 0.75f, v - 0.12f, 0.17f, 0.24f, 0.07f);
            return std::max({left, right, 0.35f * plate(0, a - 0.72f, 1.f, 0.24f, 0.08f)});
        }
        case Brush::Rivet: { const float x = (frac(u / 0.9f) - 0.5f) * 0.9f; return std::max(dome(std::sqrt(x * x + v * v) / 0.3f), 0.22f * plate(0, v, 1.f, 0.62f, 0.08f)); }
        case Brush::Tread: { const float x = frac(u * 1.7f + a * 0.9f), k = ease(std::min(x, 0.68f - x) * 9.f); return a < 0.07f ? 0.f : k * ease((0.9f - a) * 8.f) * ease((a - 0.07f) * 12.f); }
        case Brush::Brick: {
            const int row = low((v + 0.9f) / 0.45f);
            const float y = v + 0.9f - (static_cast<float>(row) + 0.5f) * 0.45f, x = (frac(u / 0.95f + (row & 1 ? 0.5f : 0.f)) - 0.5f) * 0.95f;
            return row < 0 || row > 3 ? 0.f : plate(x, y, 0.44f, 0.195f, 0.06f) * (0.8f + 0.2f * hash(low(u / 0.95f + (row & 1 ? 0.5f : 0.f)), row, 0));
        }
        case Brush::Dragon: case Brush::Feather: {  // placas em filas desencontradas, cada uma por cima da de trás
            const bool plume = b == Brush::Feather;
            const float gap = plume ? 0.5f : 0.42f, wide = plume ? 0.42f : 0.5f, tall = plume ? 0.95f : 0.62f;
            const int last = low((u + tall) / gap);
            for (int r = last; r > last - 5; --r) {  // a de cima primeiro
                const float x = u - static_cast<float>(r) * gap, off = r & 1 ? 0.5f * wide : 0.f, col = std::round((v - off) / wide), y = (v - off - col * wide) / (wide * 0.56f), t = x / tall;
                if (std::fabs(off + col * wide) > 0.8f || std::fabs(y) >= 1.f || t > 0.f || t < -1.f) continue;
                const float edge = 1.f + t;  // 0 na ponta, 1 onde nasce
                const float round = std::sqrt(std::max(0.f, 1.f - y * y));
                if (edge < (1.f - round) * 0.75f) continue;
                const float body = 0.35f + 0.65f * (1.f - edge), ridge = plume ? 0.18f * std::fabs(std::sin((edge * 3.2f + std::fabs(y) * 1.4f) * kPi * 2.f)) - 0.12f : 0.f;
                return clamp(body * (0.7f + 0.3f * round) + ridge + (plume && std::fabs(y) < 0.1f ? 0.18f : 0.f));
            }
            return 0.f;
        }
        case Brush::Fur: {  // madeixas deitadas ao longo do traço
            const float w = v + (noise({u * 0.9f, v * 2.f, 1.f}) - 0.5f) * 0.35f, big = noise({w * 6.f, u * 0.55f, 2.f}), thin = noise({w * 17.f, u * 0.9f, 5.f});
            return (big * 0.75f + thin * 0.45f) * 1.5f - 0.7f;
        }
        case Brush::Muscle: { const float w = v + (noise({u * 0.6f, 4.f, 0}) - 0.5f) * 0.12f; return std::sqrt(clamp(1.f - v * v * 1.1f)) * (0.72f + 0.28f * std::fabs(std::sin(w * 9.f + noise({u * 0.5f, v * 3.f, 8.f}) * 1.2f))); }
        case Brush::Fold: { const float w = v * 5.2f + (noise({u * 0.55f, 1.f, 0}) - 0.5f) * 3.2f, s = 0.5f + 0.5f * std::sin(w); return (s * s * 1.5f - 0.35f) * clamp((1.f - a) * 2.2f); }
        default: return 0.f;
    }
}

/** Como fica, visto de cima e com luz de lado: a amostra do botão. Quatro bytes por ponto. */
inline std::vector<uint8_t> swatch(Brush b, int w, int h) {
    const bool runs = follows(b);
    const Shape shape = shapeOf(b);
    const float unit = static_cast<float>(h) * (runs ? 0.5f : 0.62f);  // quantos pontos tem o raio do pincel
    const auto at = [&](float x, float y) {
        x = (x - static_cast<float>(w) * 0.5f) / unit; y = (static_cast<float>(h) * 0.5f - y) / unit;
        if (b == Brush::Layer) return ease((0.62f - std::sqrt(x * x * 0.45f + y * y)) * 6.f) * shape.high;
        return (runs ? track(b, x + 3.f, y) : field(b, Vec{x / shape.cell + 4.3f, y / shape.cell + 2.6f, 1.4f})) * shape.high;
    };
    const Vec sun = world::unit(Vec{-0.55f, 0.6f, 0.58f});
    std::vector<uint8_t> o(static_cast<size_t>(w) * static_cast<size_t>(h) * 4);
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        const float px = static_cast<float>(x), py = static_cast<float>(y), k = unit;
        const Vec n = world::unit(Vec{(at(px - 0.5f, py) - at(px + 0.5f, py)) * k, (at(px, py + 0.5f) - at(px, py - 0.5f)) * k, 1.f});
        const float l = std::min(1.f, 0.2f + 0.86f * std::max(0.f, dot(n, sun)));
        uint8_t* q = &o[(static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4];
        q[0] = static_cast<uint8_t>(232.f * l); q[1] = static_cast<uint8_t>(198.f * l); q[2] = static_cast<uint8_t>(172.f * l); q[3] = 255;
    }
    return o;
}

}  // namespace relief
}  // namespace studio::sculpt
