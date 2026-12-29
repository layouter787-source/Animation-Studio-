// As amostras que se veem nos painéis do 3D: uma bola de cada material e uma de cada ambiente de luz, com a mesma luz das peças. Fazem-se uma vez.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <tuple>
#include <vector>

#include "studio_fabric.hpp"
#include "studio_light.hpp"

namespace studio::fabric {

class Samples {
public:
    /** Uma bola do material [kind], em [side] x [side], transparente à volta. */
    const std::vector<uint32_t>& fabric(int kind, int side) {
        std::vector<uint32_t>& o = balls_[{kind, side}];
        if (!o.empty()) return o;
        o.assign(static_cast<size_t>(side) * static_cast<size_t>(side), 0);
        const Set s = make(kind, 128);
        const Look& l = look(kind);
        for (int y = 0; y < side; ++y) for (int x = 0; x < side; ++x) {
            float c[3];
            const float in = ball(light::mood(0), s.color ? &s : nullptr, l.color, static_cast<float>(l.metal) / 100.f, static_cast<float>(l.rough) / 100.f, (static_cast<float>(x) + 0.5f) / static_cast<float>(side) * 2.f - 1.f,
                                  1.f - (static_cast<float>(y) + 0.5f) / static_cast<float>(side) * 2.f, static_cast<float>(side), c);
            if (kind == Smoke) {  // o fumo desfaz-se na beira
                const float px = (static_cast<float>(x) + 0.5f) / static_cast<float>(side), py = (static_cast<float>(y) + 0.5f) / static_cast<float>(side), d = 1.f - 4.f * ((px - 0.5f) * (px - 0.5f) + (py - 0.5f) * (py - 0.5f));
                const png::Image& i = *s.color;
                const float k = static_cast<float>(i.rgba[(static_cast<size_t>(py * static_cast<float>(i.h) * 0.5f) * static_cast<size_t>(i.w) + static_cast<size_t>(px * static_cast<float>(i.w) * 0.5f)) * 4]) / 255.f;
                const float white[3] = {0.72f, 0.70f, 0.68f};
                if (d > 0.f) o[static_cast<size_t>(y) * static_cast<size_t>(side) + static_cast<size_t>(x)] = ink(white, std::min(1.f, d * (0.15f + 1.1f * k)));
                continue;
            }
            if (in > 0.f) o[static_cast<size_t>(y) * static_cast<size_t>(side) + static_cast<size_t>(x)] = ink(c, in);
        }
        return o;
    }
    /** O ambiente [i]: o céu dele com uma bola à frente, com os cantos redondos. */
    const std::vector<uint32_t>& mood(int i, int w, int h, float round) {
        std::vector<uint32_t>& o = moods_[{i, w, h}];
        if (!o.empty() || w < 1 || h < 1) return o;
        const light::Mood& m = light::mood(i);
        const float W = static_cast<float>(w), H = static_cast<float>(h), r = H * 0.36f;
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
            const float px = static_cast<float>(x) + 0.5f, py = static_cast<float>(y) + 0.5f;
            float c[3], b[3];
            light::sky(m, world::unit(world::Vec{(px / W - 0.5f) * 1.5f + m.sun[0] * 0.8f, 0.62f - py / H * 0.85f, m.sun[2] > 0 ? 1.f : -1.f}), c);
            light::develop(c);
            const float in = ball(m, nullptr, 0xD8DAE0, 0.f, 0.35f, (px - W * 0.5f) / r, (H * 0.54f - py) / r, r * 2.f, b);
            for (int k = 0; k < 3; ++k) c[k] += (b[k] - c[k]) * in;
            const float dx = std::max({round - px, px - (W - round), 0.f}), dy = std::max({round - py, py - (H - round), 0.f});
            o.push_back(ink(c, std::max(0.f, std::min(1.f, round + 0.5f - std::sqrt(dx * dx + dy * dy)))));
        }
        return o;
    }

private:
    static uint32_t ink(const float c[3], float a) {
        uint32_t o = static_cast<uint32_t>(a * 255.f + 0.5f) << 24;
        for (int k = 0; k < 3; ++k) { const float x = std::max(0.f, std::min(1.f, c[k])), v = x <= 0.0031308f ? x * 12.92f : 1.055f * std::pow(x, 1.f / 2.4f) - 0.055f; o |= static_cast<uint32_t>(v * 255.f + 0.5f) << (16 - 8 * k); }
        return o;
    }
    /** A cor da bola em [x], [y] (de -1 a 1); devolve quanto a bola tapa esse ponto. */
    static float ball(const light::Mood& m, const Set* s, uint32_t color, float metal, float rough, float x, float y, float side, float c[3]) {
        const float far = std::sqrt(x * x + y * y), in = std::max(0.f, std::min(1.f, (1.f - far) * side * 0.5f));
        c[0] = c[1] = c[2] = 0.f;
        if (in <= 0.f) return 0.f;
        const float k = std::min(1.f, 0.995f / std::max(1e-6f, far)), z = std::sqrt(std::max(0.f, 1.f - x * x * k * k - y * y * k * k));
        world::Vec n{x * k, y * k, z};
        float tint[3] = {1, 1, 1};
        if (s) {
            const auto at = [&](const png::Image& i, float u, float v) { const int a = detail::turn(static_cast<int>(std::floor(u * static_cast<float>(i.w))), i.w), b = detail::turn(static_cast<int>(std::floor(v * static_cast<float>(i.h))), i.h); return &i.rgba[(static_cast<size_t>(b) * static_cast<size_t>(i.w) + static_cast<size_t>(a)) * 4]; };
            float up[2] = {0, 0}, f[2] = {0, 0};
            tint[0] = tint[1] = tint[2] = 0.f;
            for (int j = 0; j < 3; ++j) for (int i = 0; i < 3; ++i) {  // nove pontos por cada um: em pequeno, a textura tremia
                const float u = (x + static_cast<float>(i - 1) * 0.7f / side) * 0.45f + 0.5f, v = (static_cast<float>(j - 1) * 0.7f / side - y) * 0.45f + 0.5f;
                const uint8_t *q = at(*s->color, u, v), *w = at(*s->finish, u, v), *b = at(*s->bump, u, v);
                for (int e = 0; e < 3; ++e) tint[e] += world::light(static_cast<float>(q[e]) / 255.f) / 9.f;
                for (int e = 0; e < 2; ++e) { f[e] += static_cast<float>(w[1 + e]) / 255.f / 9.f; up[e] += (static_cast<float>(b[e]) / 127.5f - 1.f) / 9.f; }
            }
            rough *= f[0]; metal *= f[1];
            n = world::unit(n + world::Vec{up[0], up[1], 0});
        }
        for (int e = 0; e < 3; ++e) c[e] = tint[e] * world::light(static_cast<float>(color >> (16 - 8 * e) & 255) / 255.f);
        light::shade(m, c, metal, rough, 1.f, 1.f, n, {0, 0, 1});
        light::develop(c);
        return in;
    }
    std::map<std::pair<int, int>, std::vector<uint32_t>> balls_;
    std::map<std::tuple<int, int, int>, std::vector<uint32_t>> moods_;
};

}  // namespace studio::fabric
