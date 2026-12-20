// Texturas de grão (papel, tela, madeira, pedra...) geradas em C++: 256x256, valores 0..1, repetem sem costuras. É a mesma receita que havia em Kotlin (Render.kt), com o mesmo gerador de números aleatórios (o LCG de 48 bits do java.util.Random) e a
// mesma semente por tipo (7 + ordem), por isso a textura é igual em qualquer sítio. Só C++ padrão.
#pragma once
#include <algorithm>
#include <cmath>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <utility>
#include <vector>

namespace studio::grain {

constexpr int kSize = 256;
constexpr int kKinds = 10;  // PAPER, CANVAS, WOOD, STONE, CLOUD, LEATHER, SAND, GRUNGE, METAL, CONCRETE

/** java.util.Random. */
class JRand {
public:
    explicit JRand(int64_t seed) : s_((static_cast<uint64_t>(seed) ^ 0x5DEECE66DULL) & kMask) {}
    float nextFloat() { return static_cast<float>(next(24)) / static_cast<float>(1 << 24); }
    /** Só para limites potência de 2 (o único uso: 65536). */
    int nextIntPow2(int bound) { return static_cast<int>((static_cast<int64_t>(bound) * static_cast<int64_t>(next(31))) >> 31); }

private:
    static constexpr uint64_t kMask = (1ULL << 48) - 1;
    int32_t next(int bits) {
        s_ = (s_ * 0x5DEECE66DULL + 0xBULL) & kMask;
        return static_cast<int32_t>(static_cast<int64_t>(s_) >> (48 - bits));
    }
    uint64_t s_;
};

namespace detail {

using F = std::vector<float>;

inline F valueNoise(int n, int cx, int cy, JRand& rnd) {
    F grid(static_cast<size_t>(cx) * cy);
    for (auto& g : grid) g = rnd.nextFloat();
    F out(static_cast<size_t>(n) * n);
    const float sx = static_cast<float>(n) / cx, sy = static_cast<float>(n) / cy;
    for (int y = 0; y < n; ++y) {
        const float fy = y / sy;
        const int y0 = static_cast<int>(fy) % cy, y1 = (y0 + 1) % cy;
        const float t0 = fy - static_cast<float>(static_cast<int>(fy));
        const float ty = t0 * t0 * (3.f - 2.f * t0);
        for (int x = 0; x < n; ++x) {
            const float fx = x / sx;
            const int x0 = static_cast<int>(fx) % cx, x1 = (x0 + 1) % cx;
            const float u0 = fx - static_cast<float>(static_cast<int>(fx));
            const float tx = u0 * u0 * (3.f - 2.f * u0);
            const float a = grid[y0 * cx + x0] + (grid[y0 * cx + x1] - grid[y0 * cx + x0]) * tx;
            const float b = grid[y1 * cx + x0] + (grid[y1 * cx + x1] - grid[y1 * cx + x0]) * tx;
            out[static_cast<size_t>(y) * n + x] = a + (b - a) * ty;
        }
    }
    return out;
}

inline F normalized(const F& a) {
    float lo = 3.4e38f, hi = -3.4e38f;
    for (float v : a) { lo = std::min(lo, v); hi = std::max(hi, v); }
    const float span = std::max(1e-4f, hi - lo);
    F o(a.size());
    for (size_t i = 0; i < a.size(); ++i) o[i] = (a[i] - lo) / span;
    return o;
}

inline F blendNoise(int n, const std::vector<std::pair<F, float>>& parts) {
    F out(static_cast<size_t>(n) * n, 0.f);
    for (const auto& p : parts)
        for (size_t i = 0; i < out.size(); ++i) out[i] += p.first[i] * p.second;
    return normalized(out);
}

inline std::pair<F, F> worley(int n, int cells, JRand& rnd) {
    F ptx(static_cast<size_t>(cells) * cells), pty(static_cast<size_t>(cells) * cells);
    for (auto& v : ptx) v = rnd.nextFloat();
    for (auto& v : pty) v = rnd.nextFloat();
    F f1(static_cast<size_t>(n) * n), f2(static_cast<size_t>(n) * n);
    const float k = static_cast<float>(cells) / n;
    for (int y = 0; y < n; ++y) {
        const float v = y * k;
        const int cy0 = static_cast<int>(std::floor(v));
        for (int x = 0; x < n; ++x) {
            const float u = x * k;
            const int cx0 = static_cast<int>(std::floor(u));
            float m1 = 9.f, m2 = 9.f;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    const int ncx = cx0 + dx, ncy = cy0 + dy;
                    const int idx = (((ncy % cells) + cells) % cells) * cells + (((ncx % cells) + cells) % cells);
                    const float d = std::hypot(ncx + ptx[idx] - u, ncy + pty[idx] - v);
                    if (d < m1) { m2 = m1; m1 = d; } else if (d < m2) m2 = d;
                }
            f1[static_cast<size_t>(y) * n + x] = std::min(1.f, std::max(0.f, m1 / 1.1f));
            f2[static_cast<size_t>(y) * n + x] = std::min(1.f, std::max(0.f, m2 / 1.4f));
        }
    }
    return {f1, f2};
}

}  // namespace detail

/** Textura [kind] (0..9) de n x n valores em 0..1. */
inline std::vector<float> generate(int kind, int n = kSize) {
    using namespace detail;
    JRand rnd(7 + kind);
    const float twoPi = 6.28318530717958647692f;
    const size_t N = static_cast<size_t>(n) * n;
    switch (kind) {
        case 0: {
            F a = valueNoise(n, 16, 16, rnd), b = valueNoise(n, 32, 32, rnd), c = valueNoise(n, 64, 64, rnd), d = valueNoise(n, 128, 128, rnd);
            return blendNoise(n, {{a, 0.18f}, {b, 0.30f}, {c, 0.32f}, {d, 0.20f}});
        }
        case 1: {
            F weave(N);
            for (size_t i = 0; i < N; ++i) {
                const int x = static_cast<int>(i % n), y = static_cast<int>(i / n);
                weave[i] = (std::sin(twoPi * x / 8.f) * 0.5f + 0.5f) * (std::sin(twoPi * y / 8.f) * 0.5f + 0.5f);
            }
            F a = valueNoise(n, 64, 64, rnd);
            return blendNoise(n, {{weave, 0.65f}, {a, 0.35f}});
        }
        case 2: {
            F a = valueNoise(n, 3, 96, rnd), b = valueNoise(n, 6, 160, rnd);
            return blendNoise(n, {{a, 0.6f}, {b, 0.4f}});
        }
        case 3: {
            F f1 = worley(n, 10, rnd).first;
            F inv(N);
            for (size_t i = 0; i < N; ++i) inv[i] = 1.f - f1[i];
            F a = valueNoise(n, 16, 16, rnd), b = valueNoise(n, 48, 48, rnd);
            return blendNoise(n, {{inv, 0.5f}, {a, 0.25f}, {b, 0.25f}});
        }
        case 4: {
            F a = valueNoise(n, 4, 4, rnd), b = valueNoise(n, 8, 8, rnd), c = valueNoise(n, 16, 16, rnd), d = valueNoise(n, 32, 32, rnd);
            return blendNoise(n, {{a, 0.45f}, {b, 0.30f}, {c, 0.15f}, {d, 0.10f}});
        }
        case 5: {
            auto w = worley(n, 24, rnd);
            F edge(N);
            for (size_t i = 0; i < N; ++i) edge[i] = w.second[i] - w.first[i];
            F a = valueNoise(n, 64, 64, rnd);
            return blendNoise(n, {{edge, 0.8f}, {a, 0.2f}});
        }
        case 6: {
            F white(N);
            for (auto& v : white) v = rnd.nextFloat();  // o ruído branco sai primeiro, como no Kotlin
            F a = valueNoise(n, 128, 128, rnd);
            return blendNoise(n, {{a, 0.5f}, {white, 0.5f}});
        }
        case 7: {
            F a = valueNoise(n, 6, 6, rnd), b = valueNoise(n, 12, 12, rnd), c = valueNoise(n, 24, 24, rnd), d = valueNoise(n, 48, 48, rnd), e = valueNoise(n, 96, 96, rnd);
            F base = blendNoise(n, {{a, 0.3f}, {b, 0.25f}, {c, 0.2f}, {d, 0.15f}, {e, 0.1f}});
            for (auto& v : base) {
                const float t = std::min(1.f, std::max(0.f, (v - 0.35f) / 0.3f));
                v = t * t * (3.f - 2.f * t);
            }
            return base;
        }
        case 8: {
            F a = valueNoise(n, 2, 160, rnd), b = valueNoise(n, 4, 200, rnd);
            return blendNoise(n, {{a, 0.7f}, {b, 0.3f}});
        }
        default: {
            F a = valueNoise(n, 8, 8, rnd), b = valueNoise(n, 16, 16, rnd), c = valueNoise(n, 32, 32, rnd), d = valueNoise(n, 64, 64, rnd);
            F base = blendNoise(n, {{a, 0.3f}, {b, 0.3f}, {c, 0.25f}, {d, 0.15f}});
            for (int i = 0; i < 500; ++i) base[static_cast<size_t>(rnd.nextIntPow2(static_cast<int>(N)))] = 1.f;
            return base;
        }
    }
}

/** Textura em cache (gerada uma só vez por tipo). */
inline const std::vector<float>& texture(int kind) {
    // Seguro entre threads (a composição pinta desenhos em paralelo): geração uma só vez por tipo, sob trinco.
    static std::vector<float> cache[kKinds];
    static std::atomic<bool> done[kKinds];
    static std::mutex mu;
    kind = std::min(kKinds - 1, std::max(0, kind));
    if (!done[kind].load(std::memory_order_acquire)) {
        std::lock_guard<std::mutex> lk(mu);
        if (!done[kind].load(std::memory_order_relaxed)) { cache[kind] = generate(kind); done[kind].store(true, std::memory_order_release); }
    }
    return cache[kind];
}

}  // namespace studio::grain

