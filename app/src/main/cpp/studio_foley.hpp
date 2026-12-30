// Efeitos sonoros feitos por contas, sem ficheiros: ruído filtrado, tons que sobem e descem, sinos. Uma amostra é sempre igual à outra vez que se fez.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace studio::foley {

constexpr int kRate = 48000;
constexpr const char* kNames[] = {
    "Vuuu", "Chicote", "Pop", "Clique", "Estrondo", "Suspense", "Soco", "Estalo", "Mola", "Queda", "Moeda", "Laser", "Bip", "Erro",
    "Acerto", "Falha", "Fotografia", "Teclado", "Sino", "Relógio", "Coração", "Passos", "Chuva", "Vento", "Trovão", "Bolhas", "Fogueira", "Magia"};
constexpr int kCount = static_cast<int>(sizeof kNames / sizeof kNames[0]);

namespace detail {
constexpr float kTurn = 6.28318531f;
struct Dice {
    uint32_t s;
    float operator()() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return static_cast<float>(s) / 2147483648.f - 1.f; }  // de -1 a 1
    float up() { return (*this)() * 0.5f + 0.5f; }
};
/** Um filtro que se pode afinar a meio. */
struct Sieve {
    float a = 0.f, b = 0.f, low = 0.f, band = 0.f, high = 0.f;
    void operator()(float x, float hz, float q) {
        const float g = std::tan(3.14159265f * std::min(0.45f, hz / kRate)), k = 1.f / q, d = 1.f / (1.f + g * (g + k));
        high = (x - a * (g + k) - b) * d;
        band = high * g + a; low = band * g + b;
        a = high * g + band; b = band * g + low;
    }
};
/** Uma onda cuja altura muda pelo caminho. */
struct Wave {
    float at = 0.f;
    float sine(float hz) { at += hz / kRate; at -= std::floor(at); return std::sin(kTurn * at); }
    float square(float hz) { const float s = sine(hz); return std::tanh(s * 6.f); }
    float saw(float hz) { at += hz / kRate; at -= std::floor(at); return std::tanh((1.f - 2.f * at) * 3.f) * std::min(1.f, at * 40.f); }
};
inline float hit(float t, float speed) { return t < 0.f ? 0.f : std::min(1.f, t * 900.f) * std::exp(-t * speed); }
}  // namespace detail

/** O som [kind], num canal a 48 kHz. */
inline std::vector<int16_t> make(int kind) {
    using namespace detail;
    std::vector<float> s;
    Dice die{0x9E3779B9u ^ (static_cast<uint32_t>(kind + 1) * 2654435761u)};
    float soft = 0.004f;  // quanto demora a entrar e a sair
    const auto run = [&](float seconds, const auto& f) { s.resize(static_cast<size_t>(seconds * kRate)); for (size_t i = 0; i < s.size(); ++i) s[i] = f(static_cast<float>(i) / kRate); };
    const auto put = [&](float from, float seconds, const auto& f) {
        const size_t a = static_cast<size_t>(std::max(0.f, from) * kRate), n = static_cast<size_t>(seconds * kRate);
        for (size_t i = 0; i < n && a + i < s.size(); ++i) s[a + i] += f(static_cast<float>(i) / kRate);
    };
    const auto blank = [&](float seconds) { s.assign(static_cast<size_t>(seconds * kRate), 0.f); };
    Sieve f, g;
    Wave w, v;
    switch (kind) {
        case 0: run(0.75f, [&](float t) { const float u = t / 0.75f, e = std::sin(3.1416f * std::pow(u, 0.75f)); f(die(), 260.f + 2300.f * e * e, 2.2f); return f.band * e * e + f.low * 0.4f * e; }); break;
        case 1: run(0.3f, [&](float t) { const float u = t / 0.3f, e = std::sin(3.1416f * std::pow(u, 1.5f)); f(die(), 900.f + 5200.f * u, 3.f); return f.band * e * e; }); break;
        case 2: run(0.14f, [&](float t) { return w.sine(320.f + 900.f * std::min(1.f, t * 16.f)) * hit(t, 34.f); }); break;
        case 3: run(0.06f, [&](float t) { f(die(), 3200.f, 1.5f); return f.band * hit(t, 220.f) + 0.5f * w.sine(1900.f) * hit(t, 150.f); }); break;
        case 4: run(2.f, [&](float t) { f(die(), 90.f + 900.f * std::exp(-t * 5.f), 0.8f); return std::tanh(1.8f * w.sine(34.f + 70.f * std::exp(-t * 7.f)) * hit(t, 2.2f) + 2.2f * f.low * hit(t, 2.8f)); }); soft = 0.02f; break;
        case 5: run(2.6f, [&](float t) { const float u = t / 2.6f, hz = 90.f * std::pow(8.f, u * u); f(die(), 400.f + 7000.f * u * u, 1.2f); return (0.35f * w.saw(hz) + 0.35f * v.saw(hz * 1.007f) + 0.9f * f.band) * u * u; }); soft = 0.015f; break;
        case 6: run(0.3f, [&](float t) { f(die(), 1500.f * std::exp(-t * 22.f) + 160.f, 0.9f); return std::tanh(2.f * w.sine(46.f + 150.f * std::exp(-t * 34.f)) * hit(t, 15.f) + 2.4f * f.low * hit(t, 32.f)); }); break;
        case 7: run(0.18f, [&](float t) { f(die(), 1700.f, 0.9f); return f.band * (hit(t, 60.f) + 0.6f * hit(t - 0.011f, 45.f)) + 0.3f * w.sine(240.f) * hit(t, 60.f); }); break;
        case 8: run(0.9f, [&](float t) { const float wob = std::sin(kTurn * (9.f + 9.f * t) * t); return (w.sine(190.f + 90.f * wob * std::exp(-t * 2.f) + 60.f * t) + 0.35f * v.sine(2.f * (190.f + 90.f * wob * std::exp(-t * 2.f) + 60.f * t))) * hit(t, 4.2f); }); break;
        case 9: run(1.1f, [&](float t) { const float u = t / 1.1f, hz = 1700.f * std::pow(0.16f, u) * (1.f + 0.012f * std::sin(kTurn * 7.f * t)); return (w.sine(hz) + 0.15f * v.sine(hz * 2.f)) * (1.f - 0.35f * u); }); soft = 0.03f; break;
        case 10: run(0.75f, [&](float t) { const bool two = t > 0.085f; return (0.6f * w.square(two ? 1318.5f : 987.8f) + 0.4f * v.sine(two ? 2637.f : 1975.5f)) * (two ? hit(t - 0.08f, 5.5f) : hit(t, 4.f)); }); break;
        case 11: run(0.36f, [&](float t) { const float hz = 170.f + 2600.f * std::exp(-t * 11.f); f(w.saw(hz), 5200.f, 0.8f); return f.low * hit(t, 7.f); }); break;
        case 12: run(0.2f, [&](float) { return w.sine(1000.f); }); break;
        case 13: run(0.5f, [&](float t) { const float in = t < 0.2f ? 1.f : t > 0.25f && t < 0.48f ? 1.f : 0.f; f(0.5f * w.square(155.f) + 0.5f * v.square(196.f), 2400.f, 0.7f); return f.low * in; }); break;
        case 14: {
            blank(1.1f);
            constexpr float kUp[] = {523.25f, 659.25f, 783.99f, 1046.5f};
            for (int i = 0; i < 4; ++i) { Wave a, b; put(0.09f * static_cast<float>(i), 0.8f, [&](float t) { return (a.sine(kUp[i]) + 0.3f * b.sine(kUp[i] * 2.f)) * hit(t, i == 3 ? 5.f : 9.f); }); }
            break;
        }
        case 15: { float hz = 200.f, on = 1.f, held = 0.f; int left = 0, skip = 0; run(0.6f, [&](float) { if (--left <= 0) { left = static_cast<int>(400.f + 1900.f * die.up()); hz = 60.f * std::pow(40.f, die.up()); on = die.up() > 0.25f ? 1.f : 0.f; } if (--skip <= 0) { skip = 9; held = 0.6f * w.square(hz) + 0.7f * die() * (hz > 900.f ? 1.f : 0.2f); } return held * on; }); break; }
        case 16: blank(0.28f); for (const float at : {0.f, 0.03f, 0.13f}) { Sieve a; put(at, 0.09f, [&](float t) { a(die(), at > 0.1f ? 2100.f : 3300.f, 1.6f); return (a.band + 0.25f * a.low) * hit(t, at > 0.1f ? 60.f : 110.f); }); } break;
        case 17: {
            blank(1.9f);
            for (float at = 0.02f; at < 1.75f; at += 0.075f + 0.11f * die.up()) { Sieve a; Wave b; const float hz = 1700.f + 1500.f * die.up(), loud = 0.55f + 0.45f * die.up(); put(at, 0.06f, [&](float t) { a(die(), hz, 1.8f); return loud * (a.band * (hit(t, 170.f) + 0.45f * hit(t - 0.03f, 200.f)) + 0.35f * b.sine(180.f) * hit(t, 120.f)); }); }
            break;
        }
        case 18: { constexpr float kRing[][3] = {{0.5f, 0.5f, 0.9f}, {1.f, 1.f, 1.3f}, {1.19f, 0.6f, 1.8f}, {1.5f, 0.4f, 2.4f}, {2.f, 0.6f, 2.8f}, {2.74f, 0.4f, 4.f}, {3.76f, 0.25f, 6.f}}; blank(3.2f); for (const auto& r : kRing) { Wave a; put(0.f, 3.2f, [&](float t) { return r[1] * a.sine(620.f * r[0]) * hit(t, r[2]); }); } soft = 0.05f; break; }
        case 19: blank(4.f); for (int i = 0; i < 8; ++i) { Sieve a; Wave b; const float hz = i % 2 ? 1750.f : 2350.f; put(0.5f * static_cast<float>(i) + 0.01f, 0.09f, [&](float t) { a(die(), hz, 7.f); return a.band * hit(t, 90.f) + 0.35f * b.sine(hz) * hit(t, 130.f); }); } break;
        case 20: blank(3.4f); for (int i = 0; i < 8; ++i) { Wave a; const bool two = i % 2; put(0.84f * static_cast<float>(i / 2) + (two ? 0.27f : 0.02f), 0.3f, [&](float t) { return std::tanh(1.6f * a.sine((two ? 58.f : 48.f) + 50.f * std::exp(-t * 40.f))) * std::min(1.f, t * 90.f) * std::exp(-t * 17.f) * (two ? 0.75f : 1.f); }); } break;
        case 21: blank(2.6f); for (int i = 0; i < 5; ++i) { Sieve a, b; const float at = 0.52f * static_cast<float>(i) + 0.02f; put(at, 0.16f, [&](float t) { a(die(), 420.f, 0.9f); return 1.6f * a.low * hit(t, 45.f); }); put(at + 0.055f, 0.16f, [&](float t) { b(die(), 1500.f, 0.8f); return 0.45f * b.band * hit(t, 38.f); }); } break;
        case 22: run(6.f, [&](float) { f(die(), 1100.f, 0.6f); g(f.high, 7200.f, 0.7f); return 0.34f * g.low; }); for (float at = 0.f; at < 5.9f; at += 0.004f + 0.03f * die.up()) { Wave a; const float hz = 1400.f + 3600.f * die.up(), loud = 0.35f * die.up() * die.up(); put(at, 0.03f, [&](float t) { return loud * a.sine(hz) * hit(t, 190.f); }); } soft = 0.35f; break;
        case 23: run(6.f, [&](float t) { const float a = 0.5f + 0.5f * std::sin(kTurn * 0.21f * t - 1.f), b = 0.5f + 0.5f * std::sin(kTurn * 0.47f * t + 2.f); f(die(), 260.f + 520.f * a + 160.f * b, 3.4f); g(die(), 420.f, 0.7f); return f.band * (0.35f + 0.65f * a) + 0.35f * g.low; }); soft = 0.5f; break;
        case 24: { float roll = 0.f; run(4.f, [&](float t) { roll += (die.up() - 0.5f) * 0.012f - roll * 0.0004f; f(die(), 110.f + 2600.f * std::exp(-t * 9.f), 0.7f); g(f.low, 900.f, 0.7f); return std::tanh(2.6f * (g.low + 0.5f * f.low * hit(t, 7.f)) * (hit(t, 1.1f) * (0.75f + std::min(1.f, std::fabs(roll)) * 1.4f))); }); soft = 0.3f; break; }
        case 25: blank(2.2f); for (float at = 0.02f; at < 2.f; at += 0.05f + 0.13f * die.up()) { Wave a; const float hz = 330.f + 620.f * die.up(), long_ = 0.05f + 0.06f * die.up(), loud = 0.5f + 0.5f * die.up(); put(at, long_, [&](float t) { return loud * a.sine(hz * (1.f + 1.3f * t / long_)) * std::sin(3.1416f * t / long_); }); } break;
        case 26: run(6.f, [&](float t) { f(die(), 260.f, 0.7f); return 0.5f * f.low * (0.8f + 0.2f * std::sin(kTurn * 0.9f * t)); }); for (float at = 0.f; at < 5.9f; at += 0.015f + 0.16f * die.up() * die.up()) { Sieve a; const float hz = 1100.f + 3800.f * die.up(), loud = 0.15f + 0.85f * std::pow(die.up(), 4.f); put(at, 0.03f, [&](float t) { a(die(), hz, 1.4f); return loud * a.band * hit(t, 230.f); }); } soft = 0.35f; break;
        default: {
            blank(1.9f);
            constexpr float kStars[] = {1046.5f, 1318.5f, 1568.f, 1975.5f, 2093.f, 2637.f, 3136.f, 3951.f, 4186.f};
            for (int i = 0; i < 16; ++i) { Wave a, b; const float hz = kStars[std::min(8, i / 2 + (i % 2) * 2)]; put(0.055f * static_cast<float>(i), 0.9f, [&](float t) { return 0.5f * (a.sine(hz) + 0.3f * b.sine(hz * 2.76f)) * hit(t, 6.5f); }); }
            soft = 0.05f;
            break;
        }
    }
    float most = 1e-6f;
    const size_t edge = std::min(s.size() / 2, static_cast<size_t>(soft * kRate)), in = std::min(edge, static_cast<size_t>(soft > 0.1f ? edge : kRate / 2000));  // o que bate tem de bater logo
    for (size_t i = 0; i < s.size(); ++i) {
        if (i < in) s[i] *= static_cast<float>(i) / static_cast<float>(in);
        if (s.size() - 1 - i < edge) s[i] *= static_cast<float>(s.size() - 1 - i) / static_cast<float>(edge);
        most = std::max(most, std::fabs(s[i]));
    }
    std::vector<int16_t> out(s.size());
    for (size_t i = 0; i < s.size(); ++i) out[i] = static_cast<int16_t>(std::lround(s[i] / most * 23000.f));
    return out;
}

}  // namespace studio::foley
