// Carimbos procedurais (13 formas) gerados em C++: sem imagens embutidas. Cada forma é uma máscara de alfa 0..255
// quadrada [size x size]; o pincel pinta-a com qualquer cor (tingimento) com rotação/tamanho/dispersão variáveis.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace studio::stamps {

enum Kind {
    kGlowSoft = 0,   // disco de luz suave
    kGrassThin,      // lâminas finas e curvas
    kFoliage,        // nuvem de folhagem irregular
    kFrond,          // feto/pinheiro: haste com folíolos
    kTuft,           // tufo de erva grosso
    kBlobRough,      // mancha redonda de bordo áspero
    kSmoke,          // nuvem de fumo suave
    kGlowSmall,      // brilho gaussiano pequeno
    kGlowBig,        // brilho suave grande
    kDisc,           // círculo duro
    kFan,            // leque de folhas/erva
    kTuftBig,        // tufo grande de erva
    kPaw,            // pata
    kCount
};

namespace detail {
inline float sstep(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}
inline uint32_t hash(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return x;
}
inline float rnd(uint32_t seed, uint32_t i) { return (hash(seed * 2654435761u + i * 40503u + 1u) & 0xFFFFFF) / 16777216.f; }
inline float vnoise(float x, float y, uint32_t seed) {
    const int xi = static_cast<int>(std::floor(x)), yi = static_cast<int>(std::floor(y));
    const float fx = x - xi, fy = y - yi;
    auto h = [&](int a, int b) { return rnd(seed, static_cast<uint32_t>(a * 73856093) ^ static_cast<uint32_t>(b * 19349663)); };
    const float u = fx * fx * (3 - 2 * fx), v = fy * fy * (3 - 2 * fy);
    return (h(xi, yi) * (1 - u) + h(xi + 1, yi) * u) * (1 - v) + (h(xi, yi + 1) * (1 - u) + h(xi + 1, yi + 1) * u) * v;
}
inline float fbm(float x, float y, uint32_t seed, int oct = 4) {
    float s = 0, a = 0.5f;
    for (int i = 0; i < oct; ++i) { s += a * vnoise(x, y, seed + i * 17); x *= 2.03f; y *= 2.03f; a *= 0.5f; }
    return s;
}

// Buffer em coordenadas [-1,1]; y para cima (base do tufo em y=-1).
struct Buf {
    int n;
    std::vector<float> a;
    explicit Buf(int size) : n(size), a(static_cast<size_t>(size) * size, 0.f) {}
    float& at(int px, int py) { return a[static_cast<size_t>(py) * n + px]; }
    float u(int px) const { return (px + 0.5f) / n * 2.f - 1.f; }
    float v(int py) const { return 1.f - (py + 0.5f) / n * 2.f; }
    void maxIn(int px, int py, float c) { float& r = at(px, py); r = std::max(r, c); }
};

// Cápsula afunilada: de (x0,y0) raio r0 a (x1,y1) raio r1. Cobertura com bordo suave de 1 pixel.
inline void capsule(Buf& b, float x0, float y0, float r0, float x1, float y1, float r1, float peak = 1.f) {
    const float px = 2.f / b.n;
    const float rmax = std::max(r0, r1) + px;
    const int ix0 = std::max(0, static_cast<int>((std::min(x0, x1) - rmax + 1.f) / 2.f * b.n) - 1);
    const int ix1 = std::min(b.n - 1, static_cast<int>((std::max(x0, x1) + rmax + 1.f) / 2.f * b.n) + 1);
    const int iy0 = std::max(0, static_cast<int>((1.f - std::max(y0, y1) - rmax) / 2.f * b.n) - 1);
    const int iy1 = std::min(b.n - 1, static_cast<int>((1.f - std::min(y0, y1) + rmax) / 2.f * b.n) + 1);
    const float dx = x1 - x0, dy = y1 - y0, L2 = dx * dx + dy * dy + 1e-9f;
    for (int j = iy0; j <= iy1; ++j)
        for (int i = ix0; i <= ix1; ++i) {
            const float x = b.u(i), y = b.v(j);
            const float t = std::clamp(((x - x0) * dx + (y - y0) * dy) / L2, 0.f, 1.f);
            const float cx = x0 + dx * t, cy = y0 + dy * t, r = r0 + (r1 - r0) * t;
            const float d = std::hypot(x - cx, y - cy);
            b.maxIn(i, j, std::clamp((r - d) / px + 0.5f, 0.f, 1.f) * peak);
        }
}

// Lâmina curva: quadrática da base (bx,by) a (tx,ty) com a curvatura [bend]; largura afunila até zero.
inline void blade(Buf& b, float bx, float by, float tx, float ty, float bend, float w) {
    const float cx = (bx + tx) / 2 + bend, cy = (by + ty) / 2;
    const int seg = 14;
    float px = bx, py = by;
    for (int s = 1; s <= seg; ++s) {
        const float t = static_cast<float>(s) / seg;
        const float x = (1 - t) * (1 - t) * bx + 2 * (1 - t) * t * cx + t * t * tx;
        const float y = (1 - t) * (1 - t) * by + 2 * (1 - t) * t * cy + t * t * ty;
        const float t0 = static_cast<float>(s - 1) / seg;
        capsule(b, px, py, w * (1.f - t0 * 0.95f), x, y, w * (1.f - t * 0.95f));
        px = x; py = y;
    }
}

inline void ellipse(Buf& b, float cx, float cy, float rx, float ry, float rot, float soft = 0.f) {
    const float px = 2.f / b.n, cs = std::cos(rot), sn = std::sin(rot);
    for (int j = 0; j < b.n; ++j)
        for (int i = 0; i < b.n; ++i) {
            const float x = b.u(i) - cx, y = b.v(j) - cy;
            const float lx = x * cs + y * sn, ly = -x * sn + y * cs;
            const float d = (std::hypot(lx / rx, ly / ry) - 1.f) * std::min(rx, ry);
            const float c = soft > 0 ? 1.f - sstep(-soft, soft, d) : std::clamp(0.5f - d / px, 0.f, 1.f);
            b.maxIn(i, j, c);
        }
}

inline void tuft(Buf& b, uint32_t seed, int blades, float width, float spread, float height) {
    for (int k = 0; k < blades; ++k) {
        const float f = blades > 1 ? static_cast<float>(k) / (blades - 1) : 0.5f;
        const float side = f * 2.f - 1.f;
        const float bx = side * 0.45f + (rnd(seed, k * 5) - 0.5f) * 0.1f;
        const float h = height * (0.55f + 0.45f * (1.f - std::fabs(side) * 0.7f)) * (0.8f + 0.2f * rnd(seed, k * 5 + 1));
        const float tx = bx + side * spread + (rnd(seed, k * 5 + 2) - 0.5f) * 0.2f;
        blade(b, bx * 0.8f, -0.95f, tx, -0.95f + h * 1.9f, side * 0.25f + (rnd(seed, k * 5 + 3) - 0.5f) * 0.3f,
              width * (0.75f + 0.5f * rnd(seed, k * 5 + 4)));
    }
}

inline void frond(Buf& b, uint32_t seed) {
    const float bend = 0.18f;
    // haste
    const int steps = 16;
    float sx = 0, sy = -0.95f;
    for (int s = 1; s <= steps; ++s) {
        const float t = static_cast<float>(s) / steps;
        const float x = bend * t * t, y = -0.95f + 1.85f * t;
        capsule(b, sx, sy, 0.03f * (1 - t * 0.5f), x, y, 0.03f * (1 - t * 0.6f));
        // folíolos em pares, mais curtos para a ponta
        if (s >= 2 && s < steps) {
            const float len = 0.55f * (1.f - t) * (0.85f + 0.3f * rnd(seed, s)) + 0.06f;
            for (int sd = -1; sd <= 1; sd += 2) {
                const float ang = 0.9f + 0.15f * rnd(seed, s * 3 + (sd > 0));
                capsule(b, x, y, 0.028f, x + sd * std::sin(ang) * len, y + std::cos(ang) * len * 0.45f, 0.004f);
            }
        }
        sx = x; sy = y;
    }
}
}  // namespace detail

/** Gera a máscara de alfa [size*size] (size 16..512) da forma [kind]. [seed] varia o pormenor. */
inline std::vector<uint8_t> generate(int kind, int size, uint32_t seed) {
    using namespace detail;
    size = std::clamp(size, 16, 512);
    Buf b(size);
    const float px = 2.f / size;
    auto each = [&](auto fn) {
        for (int j = 0; j < size; ++j)
            for (int i = 0; i < size; ++i) b.at(i, j) = std::clamp(fn(b.u(i), b.v(j)), 0.f, 1.f);
    };
    switch (kind) {
        case kGlowSoft: each([&](float x, float y) { const float r = std::hypot(x, y); return std::pow(1.f - sstep(0.f, 0.98f, r), 1.6f); }); break;
        case kGlowSmall: each([&](float x, float y) { const float r2 = x * x + y * y; return std::exp(-r2 * 14.f) * (1.f - sstep(0.85f, 1.f, std::sqrt(r2))); }); break;
        case kGlowBig: each([&](float x, float y) { const float r = std::hypot(x, y); return std::pow(1.f - sstep(0.f, 1.f, r), 1.1f); }); break;
        case kDisc: each([&](float x, float y) { return std::clamp((0.96f - std::hypot(x, y)) / px + 0.5f, 0.f, 1.f); }); break;
        case kBlobRough:
            each([&](float x, float y) {
                const float ang = std::atan2(y, x);
                const float r = 0.78f + 0.2f * (fbm(std::cos(ang) * 2.5f + 5, std::sin(ang) * 2.5f + 5, seed, 3) - 0.35f) * 2.f +
                                0.05f * (vnoise(x * 18, y * 18, seed + 9) - 0.5f);
                return std::clamp((r - std::hypot(x, y)) / px + 0.5f, 0.f, 1.f);
            });
            break;
        case kSmoke:
            each([&](float x, float y) {
                const float r = std::hypot(x, y);
                const float fall = 1.f - sstep(0.15f, 1.f, r);
                const float n = fbm(x * 2.2f + 3.f, y * 2.2f + 3.f, seed, 5);
                return std::clamp((0.3f + 1.1f * n) * fall * 1.2f, 0.f, 1.f) * 0.9f;
            });
            break;
        case kFoliage: {
            // cacho de lóbulos com bordo irregular
            const int lobes = 9;
            std::vector<float> cx(lobes), cy(lobes), cr(lobes);
            for (int k = 0; k < lobes; ++k) {
                const float a = rnd(seed, k * 3) * 6.2832f, d = std::sqrt(rnd(seed, k * 3 + 1)) * 0.5f;
                cx[k] = std::cos(a) * d; cy[k] = std::sin(a) * d * 0.85f;
                cr[k] = 0.28f + 0.2f * rnd(seed, k * 3 + 2);
            }
            each([&](float x, float y) {
                float m = -9.f;
                for (int k = 0; k < lobes; ++k) m = std::max(m, cr[k] - std::hypot(x - cx[k], y - cy[k]));
                m += (vnoise(x * 9, y * 9, seed + 3) - 0.5f) * 0.09f + (vnoise(x * 22, y * 22, seed + 5) - 0.5f) * 0.04f;
                return std::clamp(m / px + 0.5f, 0.f, 1.f) * (0.82f + 0.18f * vnoise(x * 6 + 1, y * 6, seed + 7));
            });
            break;
        }
        case kGrassThin: tuft(b, seed, 9, 0.022f, 0.35f, 1.f); break;
        case kTuft: tuft(b, seed, 7, 0.07f, 0.28f, 0.8f); break;
        case kTuftBig: tuft(b, seed, 14, 0.085f, 0.4f, 1.f); break;
        case kFan: {
            const int n = 11;
            for (int k = 0; k < n; ++k) {
                const float f = static_cast<float>(k) / (n - 1), a = (f - 0.5f) * 2.1f;
                const float len = 1.55f * (0.8f + 0.2f * rnd(seed, k));
                blade(b, 0.f, -0.95f, std::sin(a) * len, -0.95f + std::cos(a) * len, std::sin(a) * 0.15f, 0.055f);
            }
            break;
        }
        case kFrond: frond(b, seed); break;
        case kPaw: {
            const float tx[4] = {-0.66f, -0.24f, 0.24f, 0.66f}, ty[4] = {0.04f, 0.5f, 0.5f, 0.04f};
            const float rr[4] = {0.45f, 0.1f, -0.1f, -0.45f};
            ellipse(b, 0.f, -0.36f, 0.5f, 0.38f, 0.f);   // almofada principal
            ellipse(b, 0.f, -0.14f, 0.28f, 0.22f, 0.f);
            for (int k = 0; k < 4; ++k) ellipse(b, tx[k], ty[k] + 0.12f, 0.17f, 0.24f, rr[k]);  // quatro dedos
            break;
        }
        default: break;
    }
    std::vector<uint8_t> out(static_cast<size_t>(size) * size);
    for (size_t i = 0; i < out.size(); ++i) out[i] = static_cast<uint8_t>(std::lround(std::clamp(b.a[i], 0.f, 1.f) * 255.f));
    return out;
}

// ---- Carimbos ao longo do traço --------------------------------------------------------------------------
struct Params {
    int kind = kGlowSoft;
    float size = 24.f;        // diâmetro do carimbo em unidades da folha
    float spacing = 0.35f;    // distância entre carimbos como fração do tamanho
    float sizeJitter = 0.2f;  // 0..1
    float rotJitter = 0.f;    // radianos de variação (6.28 = livre)
    float scatter = 0.f;      // deslocamento lateral aleatório, fração do tamanho
    float alpha = 1.f;
    bool followPath = false;  // roda o carimbo com a direção do traço
    uint32_t seed = 1;
};

struct Placed { float x, y, size, rot, alpha; int variant; };

/** Posiciona carimbos ao longo de [pts] (x,y,pressão por ponto). Determinista para a mesma [seed]. */
inline std::vector<Placed> place(const float* pts, int count, const Params& p) {
    std::vector<Placed> out;
    if (count < 1) return out;
    uint32_t n = 0;
    auto emit = [&](float x, float y, float pr, float dirx, float diry) {
        using detail::rnd;
        const float jr = rnd(p.seed, n * 4), ja = rnd(p.seed, n * 4 + 1), js = rnd(p.seed, n * 4 + 2), jv = rnd(p.seed, n * 4 + 3);
        float sz = p.size * (0.35f + 0.65f * std::clamp(pr, 0.f, 1.f)) * (1.f + (jr - 0.5f) * 2.f * p.sizeJitter);
        float rot = (ja - 0.5f) * p.rotJitter + (p.followPath ? std::atan2(diry, dirx) + 1.5708f : 0.f);
        const float off = (js - 0.5f) * 2.f * p.scatter * sz;
        out.push_back({x - diry * off, y + dirx * off, sz, rot, p.alpha, static_cast<int>(jv * 4.f) & 3});
        ++n;
    };
    if (count == 1) { emit(pts[0], pts[1], pts[2], 1, 0); return out; }
    float carry = 0.f;
    emit(pts[0], pts[1], pts[2], pts[3] - pts[0], pts[4] - pts[1]);
    for (int i = 1; i < count; ++i) {
        const float x0 = pts[3 * (i - 1)], y0 = pts[3 * (i - 1) + 1], x1 = pts[3 * i], y1 = pts[3 * i + 1];
        const float dx = x1 - x0, dy = y1 - y0, len = std::hypot(dx, dy);
        if (len < 1e-6f) continue;
        const float ux = dx / len, uy = dy / len;
        float pos = p.size * p.spacing - carry;
        const float step = std::max(0.5f, p.size * p.spacing);
        while (pos <= len) {
            const float t = pos / len;
            emit(x0 + dx * t, y0 + dy * t, pts[3 * (i - 1) + 2] * (1 - t) + pts[3 * i + 2] * t, ux, uy);
            pos += step;
        }
        carry = len - (pos - step);
        if (carry < 0) carry = 0;
    }
    return out;
}

}  // namespace studio::stamps
