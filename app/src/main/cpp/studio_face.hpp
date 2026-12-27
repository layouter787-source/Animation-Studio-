// O que uma ponta traz desenhado nela, tudo calculado:
//  - moon(): a face da Lua cheia. Os mares e as crateras estão nos seus sítios verdadeiros (latitude, longitude e raio); o solo, as
//    beiras dos mares e os raios de poeira saem de ruído. Guarda só quão claro é cada sítio: a cor vem do pincel, o desenho nunca muda.
//  - hairs(): os fios de uma folha de fumo vista de topo, ao longo da ponta.
// Cada uma traz as suas versões reduzidas (metade, um quarto...), para não cintilar em pequeno. A CPU e a GPU leem os mesmos valores.
// Só C++ padrão.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "studio_dabs.hpp"
#include "studio_grain.hpp"
#include "studio_tip.hpp"

namespace studio::face {

using dabs::Skin;
using dabs::kSide;

namespace detail {
struct Spot { float lat, lon, r, a; };  // graus; [a]: força
inline float soft(float x) { return dabs::detail::smooth(x); }
/** Ruído de 0 a 1 com manchas de vários tamanhos. */
inline float cloudy(const float* m, float x, float y) {
    return 0.45f * dabs::detail::sample(m, x * 60.f, y * 60.f) + 0.3f * dabs::detail::sample(m, x * 171.f + 41.f, y * 171.f + 7.f) + 0.25f * dabs::detail::sample(m, y * 437.f + 19.f, 83.f - x * 437.f);
}

inline Skin makeMoon() {
    constexpr float rad = brush::kPi / 180.f;
    // mares: centro e raio
    static constexpr Spot seas[] = {
        {33, -16, 18, 1}, {28, 17.5f, 11, 1}, {8.5f, 31, 13, 1}, {2, 25, 8, 1}, {17, 59, 7.5f, 1}, {-4, 51, 9.5f, 1}, {-14, 52, 6, 0.9f}, {-15, 35, 5.6f, 0.95f},
        {-20, -16, 10.5f, 0.95f}, {-28, -21, 6, 0.8f}, {-24, -39, 6.8f, 1}, {-10, -23, 7, 0.9f}, {12, 3.f, 5.5f, 0.6f}, {7, -31, 9, 0.75f},
        {18, -56, 15, 1}, {4, -48, 13, 0.95f}, {36, -56, 11, 0.95f}, {-6, -42, 9, 0.9f}, {48, -52, 8, 0.85f}, {44, -32, 4.3f, 1}, {10, -9, 5.5f, 0.55f}, {3, -1, 5.f, 0.42f},
        {55, -36, 6, 0.55f}, {58, -20, 6, 0.5f}, {58, -5, 6, 0.55f}, {57, 9, 6, 0.55f}, {55, 22, 6, 0.55f}, {52, 34, 5, 0.45f}, {37, 29, 5, 0.55f}, {43, 38, 3.5f, 0.45f},
        {-1, 87, 5, 0.8f}, {13, 85, 5, 0.7f}, {57, 81, 4, 0.75f}, {-38, 88, 6, 0.6f}, {-5, -68, 3, 1}, {51.6f, -9.4f, 1.8f, 1}, {27, -43, 3, 0.4f}, {-44.5f, -55, 3, 0.45f}, {6, 68, 3, 0.55f}, {1, 69, 3, 0.55f}};
    // crateras de poeira clara: raio da cratera e força; a seguir, até onde vão os raios
    struct Star { Spot s; float reach; int spokes; };
    static constexpr Star stars[] = {
        {{-43.3f, -11.4f, 1.5f, 1.f}, 62, 15}, {{9.6f, -20, 1.6f, 0.8f}, 15, 17}, {{8.1f, -38, 0.8f, 0.8f}, 11, 13}, {{23.7f, -47.4f, 0.9f, 1.f}, 8, 9}, {{16.1f, 46.8f, 0.6f, 0.8f}, 8, 7},
        {{-8.9f, 61, 2.f, 0.6f}, 9, 9}, {{-33, 54.5f, 0.9f, 0.9f}, 14, 11}, {{-24.7f, -64, 0.8f, 0.8f}, 13, 11}, {{73.5f, -10, 1.f, 0.7f}, 15, 11}, {{-0.2f, -64, 0.6f, 0.5f}, 6, 9}, {{34, 1, 1.f, 0.35f}, 3, 9},
        {{30, -1.5f, 1.3f, 0.3f}, 3, 9}, {{-11, 26, 1.6f, 0.45f}, 5, 11}, {{61, 57, 0.8f, 0.6f}, 12, 9}, {{46, 44, 1.2f, 0.3f}, 5, 9}, {{16.3f, 16, 0.6f, 0.6f}, 3, 7}, {{-2, 47.5f, 0.5f, 0.6f}, 6, 5}};
    const int N = kSide;
    const size_t all = static_cast<size_t>(N) * N;
    const float* mist = grain::texture(13).data();
    std::vector<float> sea(all, 0.f), light(all, 0.f), shade(all, 0.f);
    auto dir = [&](float lat, float lon, float v[3]) { v[0] = std::cos(lat * rad) * std::sin(lon * rad); v[1] = std::sin(lat * rad); v[2] = std::cos(lat * rad) * std::cos(lon * rad); };
    /** Passa pelos píxeis a menos de [far] graus de (lat, lon): f(índice, distância em graus, x, y na folha da Lua). */
    auto around = [&](float lat, float lon, float far, auto f) {
        float c[3];
        dir(lat, lon, c);
        const float reach = far >= 90.f ? 2.f : std::sin(far * rad) + 0.004f, half = static_cast<float>(N) * 0.5f, least = std::cos(std::min(179.f, far) * rad);
        const int x0 = std::max(0, static_cast<int>((c[0] - reach + 1.f) * half)), x1 = std::min(N - 1, static_cast<int>((c[0] + reach + 1.f) * half) + 1);
        const int y0 = std::max(0, static_cast<int>((1.f - c[1] - reach) * half)), y1 = std::min(N - 1, static_cast<int>((1.f - c[1] + reach) * half) + 1);
        for (int j = y0; j <= y1; ++j)
            for (int i = x0; i <= x1; ++i) {
                float x = (static_cast<float>(i) + 0.5f) / half - 1.f, y = 1.f - (static_cast<float>(j) + 0.5f) / half, q = x * x + y * y;
                if (q > 1.06f) continue;
                if (q > 0.9999f) { const float k = 0.99995f / std::sqrt(q); x *= k; y *= k; q = x * x + y * y; }
                const float dot = x * c[0] + y * c[1] + std::sqrt(1.f - q) * c[2];
                if (dot < least) continue;
                f(static_cast<size_t>(j) * N + i, std::acos(std::min(1.f, dot)) / rad, x, y);
            }
    };
    // cada mar é um monte de lava; onde se tocam juntam-se, e o relevo antigo (o ruído) decide até onde a lava chegou
    for (const Spot& s : seas)
        around(s.lat, s.lon, s.r * 2.1f + 2.f, [&](size_t k, float d, float, float) {
            const float q = d / (s.r * 1.04f), q2 = q * q, bump = 1.f / (1.f + q2 * q2 * q2 * q2) - 0.004f;
            sea[k] += s.a * std::max(0.f, bump) * (1.f - 0.6f * std::min(1.f, sea[k]));
        });
    for (int j = 0; j < N; ++j)
        for (int i = 0; i < N; ++i) {
            const float half = static_cast<float>(N) * 0.5f, x = (static_cast<float>(i) + 0.5f) / half - 1.f, y = 1.f - (static_cast<float>(j) + 0.5f) / half;
            float& f = sea[static_cast<size_t>(j) * N + i];
            if (f <= 0.02f) { f = 0.f; continue; }
            const float n = 1.5f * (cloudy(mist, x * 1.1f, y * 1.1f) - 0.5f) + 1.1f * (cloudy(mist, x * 3.3f + 1.f, y * 3.3f) - 0.5f);
            f = soft((std::min(1.f, f) * 1.05f + n - 0.12f) / 0.95f);
        }
    uint32_t seed = 11;
    for (const Star& t : stars) {
        float c[3], e[3], u[3];
        dir(t.s.lat, t.s.lon, c);
        const float el = std::sqrt(c[2] * c[2] + c[0] * c[0]);
        e[0] = c[2] / el; e[1] = 0.f; e[2] = -c[0] / el;                                      // leste
        u[0] = c[1] * e[2]; u[1] = c[2] * e[0] - c[0] * e[2]; u[2] = -c[1] * e[0];            // norte
        const uint32_t own = seed += 97;
        around(t.s.lat, t.s.lon, t.reach, [&](size_t k, float d, float x, float y) {
            const float z = std::sqrt(std::max(0.f, 1.f - x * x - y * y));
            const float a = std::atan2(x * u[0] + y * u[1] + z * u[2], x * e[0] + z * e[2]) / (2.f * brush::kPi) + 0.5f;
            auto spokes = [&](uint32_t id, int n) {  // dá a volta sem costura
                const float q = a * static_cast<float>(n), f = std::floor(q), v = brush::smooth(q - f);
                const int i = static_cast<int>(f) % n;
                return tip::detail::along(id, static_cast<float>(i)) * (1.f - v) + tip::detail::along(id, static_cast<float>((i + 1) % n)) * v;
            };
            const float far = d / t.reach, wide = spokes(own, t.spokes), fine = spokes(own + 5u, t.spokes * 5);
            const float ray = soft((wide - 0.22f) / 0.5f) * (0.35f + 0.65f * fine) * (0.55f + 0.9f * (cloudy(mist, x * 3.1f, y * 3.1f) - 0.25f));
            const float fall = (1.f - soft(far)) * (0.35f + 0.65f / (1.f + d / (t.s.r * 5.f)));
            const float apron = std::exp(-(d * d) / (t.s.r * t.s.r * 7.f));
            const float bowl = soft((t.s.r - d) / 0.35f + 0.5f), rim = std::exp(-(d - t.s.r) * (d - t.s.r) / (0.08f + 0.03f * t.s.r));
            light[k] = std::max(light[k], t.s.a * std::min(1.f, 1.5f * ray * fall + 0.55f * (1.f - soft(far)) * std::exp(-d / (t.s.r * 8.f)) + 0.6f * apron + 0.2f * rim));
            shade[k] -= t.s.a * 0.07f * bowl;
        });
    }
    // crateras miúdas, à sorte: muitas nas terras altas do sul, poucas nos mares
    tip::detail::Dice dice{4242u};
    for (int i = 0; i < 900; ++i) {
        const float lat = std::asin(dice() * 2.f - 1.f) / rad, lon = (dice() - 0.5f) * 170.f, r = 0.3f / std::pow(0.015f + dice(), 0.5f), pick = dice(), power = 0.35f + 0.65f * dice();
        if (pick > (lat < 0.f ? 1.f : 0.45f)) continue;
        around(lat, lon, r * 1.6f + 0.4f, [&](size_t k, float d, float x, float y) {
            const float q = (d + (cloudy(mist, x * 4.f, y * 4.f) - 0.5f) * r * 0.5f) / r, calm = 1.f - 0.75f * sea[k];
            shade[k] += calm * power * (0.075f * std::exp(-(q - 1.f) * (q - 1.f) * 22.f) - 0.07f * soft((0.9f - q) / 0.4f));
        });
    }
    // impactos recentes, à sorte: um ponto claro com um pouco de poeira à volta
    for (int i = 0; i < 170; ++i) {
        const float lat = std::asin(dice() * 2.f - 1.f) / rad, lon = (dice() - 0.5f) * 172.f, r = 0.22f + 0.5f * dice() * dice(), power = 0.2f + 0.6f * dice() * dice();
        around(lat, lon, r * 5.f, [&](size_t k, float d, float x, float y) {
            const float q = d / r, dust = (1.f - soft(q / 5.f)) * std::max(0.f, 1.4f * cloudy(mist, x * 5.f, y * 5.f) - 0.35f);
            light[k] = std::max(light[k], power * std::min(1.f, std::exp(-q * q) + 0.55f * dust));
        });
    }
    Skin out;
    out.w = out.h = N;
    out.levels.emplace_back(all);
    for (int j = 0; j < N; ++j)
        for (int i = 0; i < N; ++i) {
            const size_t k = static_cast<size_t>(j) * N + i;
            const float half = static_cast<float>(N) * 0.5f;
            float x = (static_cast<float>(i) + 0.5f) / half - 1.f, y = 1.f - (static_cast<float>(j) + 0.5f) / half, q = std::sqrt(x * x + y * y);
            if (q > 1.f) { x /= q; y /= q; q = 1.f; }
            const float open = q > 1e-3f ? std::asin(q) / q : 1.f, gx = x * open, gy = y * open;  // o ruído aperta para a beira, como num globo
            const float big = cloudy(mist, gx * 0.9f + 3.f, gy * 0.9f), fine = cloudy(mist, gx * 3.7f, gy * 3.7f + 1.f);
            const float grit = cloudy(mist, gx * 9.f + 2.f, gy * 9.f);
            const float high = 0.75f - 0.05f * gy + 0.36f * (big - 0.5f) + 0.4f * (fine - 0.5f) + 0.2f * (grit - 0.5f), low = 0.27f + 0.45f * (big - 0.5f) + 0.35f * (fine - 0.5f) + 0.14f * (grit - 0.5f);
            float v = high + (low - high) * std::min(1.f, sea[k]) + shade[k];
            v += (1.f - v) * 0.85f * std::min(1.f, light[k]);
            v -= 0.1f * soft((q - 0.9f) / 0.1f);
            out.levels[0][k] = static_cast<uint8_t>(std::lround(std::min(1.f, std::max(0.f, v)) * 255.f));
        }
    out.reduce();
    return out;
}

/** Folha de fumo: um véu com mais e menos ar e muitos fios, uns juntos em feixes; as beiras são sempre fios. */
inline Skin makeHairs() {
    Skin out;
    out.w = kSide; out.h = 1;
    std::vector<float> v(kSide, 0.f);
    for (int i = 0; i < kSide; ++i) {
        const float u = (static_cast<float>(i) + 0.5f) / kSide;
        v[static_cast<size_t>(i)] = 0.05f + 0.16f * tip::detail::along(3u, u * 7.f) * tip::detail::along(4u, u * 19.f);
    }
    tip::detail::Dice d{977u};
    for (int k = 0; k < 150; ++k) {
        const float bundle = tip::detail::along(21u, static_cast<float>(k % 11)), spread = d() - 0.5f;
        const float at = k < 6 ? 0.03f + 0.025f * d() : k < 12 ? 0.97f - 0.025f * d() : k % 3 ? 0.04f + 0.92f * d() : 0.05f + 0.9f * std::min(1.f, std::max(0.f, bundle + spread * 0.12f));
        const float thin = 0.0011f + 0.0022f * d() * d(), force = 0.1f + 0.75f * std::pow(d(), 2.5f);
        for (int i = std::max(0, static_cast<int>((at - 4.f * thin) * kSide)); i <= std::min(kSide - 1, static_cast<int>((at + 4.f * thin) * kSide) + 1); ++i) {
            const float q = ((static_cast<float>(i) + 0.5f) / kSide - at) / thin;
            v[static_cast<size_t>(i)] += force * std::exp(-0.5f * q * q);
        }
    }
    out.levels.emplace_back(kSide);
    for (int i = 0; i < kSide; ++i) {
        const float u = (static_cast<float>(i) + 0.5f) / kSide;
        out.levels[0][static_cast<size_t>(i)] = static_cast<uint8_t>(std::lround(std::min(1.f, v[static_cast<size_t>(i)] * soft(std::min(u, 1.f - u) / 0.03f)) * 255.f));
    }
    out.reduce();
    return out;
}
}  // namespace detail

/** Feitas uma só vez; na app, num fio à parte logo ao abrir. */
inline const Skin& moon() { static const Skin s = detail::makeMoon(); return s; }
inline const Skin& hairs() { static const Skin s = detail::makeHairs(); return s; }

}  // namespace studio::face
