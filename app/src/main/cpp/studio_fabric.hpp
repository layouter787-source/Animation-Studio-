// Os materiais com textura das peças 3D (metal riscado, pedra, madeira, couro…). Não são imagens guardadas na app: fazem-se por contas, uma vez cada um, e
// repetem-se sem se ver a emenda. Cada um dá três imagens, como manda o PBR: a cor (que multiplica a que se escolheu), a rugosidade com o metal, e o relevo.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "studio_png.hpp"

namespace studio::fabric {

enum Kind : int { Plain, Scratched, Carbon, Cloth, Leather, Wood, Stone, Concrete, Rust, Brick, Earth, Scales, Grass, Smoke,
    Marble, Tiles, Sand, Snow, Lava, Denim, Roof, Bark, Fur, Checker, Stripes, Mosaic, Planks, Ice, kKinds };
/** O que cada um traz quando se escolhe: cor, metal e rugosidade. */
struct Look { const char* name; uint32_t color; int metal, rough; };
inline const Look& look(int k) {
    static const Look all[kKinds] = {
        {"Liso", 0xC9CCD6, 0, 55}, {"Metal", 0xC4C8CF, 100, 62}, {"Carbono", 0x3A3D43, 20, 60}, {"Tecido", 0x7F8FB5, 0, 100}, {"Couro", 0x8A5638, 0, 72}, {"Madeira", 0xC08A55, 0, 80},
        {"Pedra", 0x9B978F, 0, 95}, {"Betão", 0xA9A9A6, 0, 95}, {"Ferrugem", 0xB9BCC0, 100, 90}, {"Tijolo", 0xB4573F, 0, 95}, {"Terra", 0x8A6A48, 0, 100}, {"Escamas", 0x4F8F6B, 25, 55},
        {"Relva", 0x5E8C3A, 0, 95}, {"Fumo", 0xD6D2CC, 0, 100},
        {"Mármore", 0xE6E3DE, 0, 28}, {"Azulejo", 0xE9ECEF, 0, 30}, {"Areia", 0xD9BE8C, 0, 100}, {"Neve", 0xF0F4FA, 0, 85}, {"Lava", 0xFF6A1F, 0, 90}, {"Ganga", 0x3F5F94, 0, 100}, {"Telha", 0xB8593B, 0, 90},
        {"Casca", 0x7A5C43, 0, 100}, {"Pelo", 0xA97C50, 0, 90}, {"Xadrez", 0xE4E4E6, 0, 35}, {"Riscas", 0xF2EFEA, 0, 80}, {"Mosaico", 0x3FA3B5, 0, 32}, {"Soalho", 0xB98352, 0, 60}, {"Gelo", 0xB9DDF0, 0, 22},
    };
    return all[k >= 0 && k < kKinds ? k : 0];
}
/** A cor, a rugosidade (verde) com o metal (azul), e o relevo. */
struct Set { std::shared_ptr<const png::Image> color, finish, bump; };

namespace detail {
inline float unit(float x) { return std::max(0.f, std::min(1.f, x)); }
inline float soft(float a, float b, float x) { x = unit((x - a) / (b - a)); return x * x * (3.f - 2.f * x); }
inline float mix(float a, float b, float u) { return a + (b - a) * u; }
inline uint32_t hash(int x, int y, int s) { uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u + static_cast<uint32_t>(s) * 2147483647u; h = (h ^ (h >> 13)) * 1274126177u; return h ^ (h >> 16); }
inline float chance(int x, int y, int s) { return static_cast<float>(hash(x, y, s) & 0xFFFFFF) / 16777215.f; }
inline int turn(int i, int n) { i %= n; return i < 0 ? i + n : i; }
/** Manchas suaves, de 0 a 1, que se repetem ao fim de [nx] x [ny] quadrados. */
inline float noise(float u, float v, int nx, int ny, int s) {
    const float x = u * static_cast<float>(nx), y = v * static_cast<float>(ny), fx = std::floor(x), fy = std::floor(y);
    const int i = static_cast<int>(fx), j = static_cast<int>(fy);
    float a = x - fx, b = y - fy;
    a = a * a * a * (a * (a * 6.f - 15.f) + 10.f); b = b * b * b * (b * (b * 6.f - 15.f) + 10.f);
    const auto c = [&](int p, int q) { return chance(turn(p, nx), turn(q, ny), s); };
    return mix(mix(c(i, j), c(i + 1, j), a), mix(c(i, j + 1), c(i + 1, j + 1), a), b);
}
/** Várias por cima umas das outras, cada vez mais finas. */
inline float cloud(float u, float v, int n, int many, int s) {
    float sum = 0, k = 0.5f, all = 0;
    for (int o = 0; o < many; ++o) { sum += k * noise(u, v, n << o, n << o, s + o * 17); all += k; k *= 0.55f; }
    return sum / all;
}
/** Células: a distância ao ponto mais perto e à segunda, e que célula é. */
struct Cell { float one, two; uint32_t who; };
inline Cell cells(float u, float v, int n, int s) {
    const float x = u * static_cast<float>(n), y = v * static_cast<float>(n);
    const int i = static_cast<int>(std::floor(x)), j = static_cast<int>(std::floor(y));
    Cell c{9.f, 9.f, 0};
    for (int q = j - 1; q <= j + 1; ++q) for (int p = i - 1; p <= i + 1; ++p) {
        const int a = turn(p, n), b = turn(q, n);
        const float dx = static_cast<float>(p) + 0.1f + 0.8f * chance(a, b, s) - x, dy = static_cast<float>(q) + 0.1f + 0.8f * chance(a, b, s + 1) - y, d = std::sqrt(dx * dx + dy * dy);
        if (d < c.one) { c.two = c.one; c.one = d; c.who = hash(a, b, s + 2); } else c.two = std::min(c.two, d);
    }
    return c;
}
/** Um ponto do material: a altura, quanto se multiplica a cor, e quanto contam a rugosidade e o metal. */
struct Dot { float high = 0.5f, r = 1.f, g = 1.f, b = 1.f, rough = 1.f, metal = 1.f; void shade(float k) { r *= k; g *= k; b *= k; } };
/** Riscos: compridos, finos, em várias direções. Devolve a força do que lá passa. */
inline float scratches(float u, float v, int n, int s) {
    float best = 0;
    for (int k = 0; k < 3; ++k) {
        // voltas inteiras de inclinação, para a imagem se repetir
        const float a = k == 0 ? u + v * 2.f : k == 1 ? u * 1.f - v * 3.f : u * 2.f + v, along = k == 2 ? v : u;
        const float x = a * static_cast<float>(n), f = std::floor(x);
        const int i = turn(static_cast<int>(f), n);
        const float where = 0.2f + 0.6f * chance(i, k, s), d = std::fabs(x - f - where), from = chance(i, k, s + 5), long1 = 0.08f + 0.25f * chance(i, k, s + 6);
        float t = along - from; t -= std::floor(t);
        if (t < long1) best = std::max(best, (1.f - soft(0.02f, 0.10f, d)) * std::sin(t / long1 * 3.14159f) * (0.3f + 0.7f * chance(i, k, s + 7)));
    }
    return best;
}
inline Dot at(int kind, float u, float v) {
    Dot o;
    switch (kind) {
        case Scratched: {
            const float worn = cloud(u, v, 4, 5, 11), fine = noise(u, v, 6, 256, 12), lines = scratches(u, v, 34, 13), deep = scratches(v, u, 13, 14);
            o.high = 0.5f + 0.02f * fine - 0.10f * lines - 0.22f * deep;
            o.shade(0.80f + 0.14f * worn + 0.06f * fine - 0.12f * deep);
            o.rough = unit(0.40f + 0.75f * soft(0.35f, 0.75f, worn) + 0.10f * fine + 0.25f * lines);
            const float dirt = soft(0.60f, 0.80f, cloud(u, v, 6, 5, 15));
            o.shade(1.f - 0.45f * dirt); o.metal = 1.f - 0.55f * dirt; o.rough = unit(o.rough + 0.3f * dirt);
            break;
        }
        case Carbon: {
            const float x = u * 32.f, y = v * 32.f;
            const int i = static_cast<int>(std::floor(x)), j = static_cast<int>(std::floor(y));
            const bool up = ((i + j) & 3) < 2;  // sarja de dois por dois
            const float fx = x - std::floor(x), fy = y - std::floor(y), across = up ? fx : fy, round = std::sin(across * 3.14159f), thread = 0.5f + 0.5f * std::sin(across * 3.14159f * 10.f);
            o.high = 0.35f + 0.22f * round + 0.03f * thread;
            o.shade((up ? 1.f : 0.62f) * (0.72f + 0.28f * round) * (0.9f + 0.1f * thread));
            o.rough = 0.55f + 0.25f * (1.f - round) + 0.1f * noise(u, v, 16, 16, 21);
            break;
        }
        case Cloth: {
            const float x = u * 64.f, y = v * 64.f;
            const int i = static_cast<int>(std::floor(x)), j = static_cast<int>(std::floor(y));
            const bool up = (i + j) & 1;
            const float fx = x - std::floor(x), fy = y - std::floor(y), a = up ? fx : fy, l = up ? fy : fx;
            const float round = std::sin(a * 3.14159f) * (0.55f + 0.45f * std::sin(l * 3.14159f)), fuzz = noise(u, v, 256, 256, 31), fold = cloud(u, v, 3, 4, 32);
            o.high = 0.25f + 0.40f * round + 0.10f * fuzz + 0.15f * fold;
            o.shade((0.58f + 0.42f * round) * (0.88f + 0.12f * fuzz) * (0.82f + 0.26f * fold) * (0.94f + 0.12f * chance(up ? i : -1, up ? -1 : j, 33)));
            o.rough = 0.85f + 0.15f * fuzz;
            break;
        }
        case Leather: {
            const Cell big = cells(u + 0.012f * cloud(u, v, 16, 2, 41), v + 0.012f * cloud(v, u, 16, 2, 42), 30, 43), small = cells(u, v, 72, 44);
            const float fold = soft(0.f, 0.17f, big.two - big.one), grain = soft(0.f, 0.3f, small.two - small.one), worn = cloud(u, v, 4, 5, 45);
            o.high = 0.2f + 0.45f * fold + 0.10f * grain + 0.08f * worn;
            o.shade((0.66f + 0.27f * fold + 0.07f * grain) * (0.80f + 0.34f * worn));
            o.rough = unit(0.95f - 0.35f * fold * soft(0.4f, 0.7f, worn));
            break;
        }
        case Wood: {
            const float bend = cloud(u, v, 2, 4, 51), plank = v * 4.f;
            const int row = static_cast<int>(std::floor(plank));
            const float gap = std::min(plank - std::floor(plank), 1.f - (plank - std::floor(plank))), own = chance(row, 3, 52);
            const float rings = 0.5f + 0.5f * std::sin((v * 14.f + 3.2f * noise(u, v, 2, 8, 53 + row) + 0.8f * bend + own * 7.f) * 6.28318f * 1.f), fiber = noise(u, v, 10, 220, 54), pore = soft(0.72f, 0.95f, noise(u, v, 40, 256, 55));
            const float dark = 0.30f * rings + 0.18f * fiber + 0.30f * pore, seam = 1.f - soft(0.f, 0.035f, gap);
            o.high = 0.55f - 0.06f * rings - 0.05f * fiber - 0.10f * pore - 0.40f * seam;
            o.shade((1.04f - dark) * (0.80f + 0.30f * own) * (1.f - 0.75f * seam));
            o.g *= 1.f - 0.10f * rings; o.b *= 1.f - 0.20f * rings;
            o.rough = 0.72f + 0.28f * (fiber * 0.5f + pore);
            break;
        }
        case Stone: {
            const float bx = 0.05f * (cloud(u, v, 5, 4, 61) - 0.5f), by = 0.05f * (cloud(v, u, 5, 4, 62) - 0.5f);
            const Cell c = cells(u + bx, v + by, 5, 63);
            const float gap = soft(0.03f, 0.16f, c.two - c.one), own = static_cast<float>(c.who & 255) / 255.f, rough1 = cloud(u, v, 8, 6, 64), chip = cloud(u, v, 24, 4, 65);
            o.high = 0.10f + gap * (0.42f + 0.16f * own) + 0.22f * rough1 * gap + 0.08f * chip;
            o.shade((0.34f + 0.66f * gap) * (0.66f + 0.30f * own) * (0.62f + 0.62f * rough1) * (0.88f + 0.2f * chip));
            const float moss = soft(0.55f, 0.75f, cloud(u, v, 5, 5, 66)) * (1.f - 0.6f * gap);
            o.r *= 1.f - 0.35f * moss; o.b *= 1.f - 0.45f * moss;
            o.rough = 0.85f + 0.15f * rough1;
            break;
        }
        case Concrete: {
            const float big = cloud(u, v, 3, 6, 71), fine = cloud(u, v, 48, 3, 72);
            const Cell hole = cells(u, v, 22, 73);
            const float pit = (hole.who & 7) < 3 ? 1.f - soft(0.05f, 0.05f + 0.16f * static_cast<float>(hole.who >> 8 & 255) / 255.f, hole.one) : 0.f;
            const float bent = std::fabs(cloud(u, v, 4, 5, 74) - 0.5f), crack = (1.f - soft(0.f, 0.009f, bent)) * soft(0.45f, 0.60f, cloud(u, v, 3, 3, 75)), stain = soft(0.50f, 0.78f, cloud(u, v, 5, 5, 76));
            o.high = 0.55f + 0.10f * big + 0.08f * fine - 0.35f * pit - 0.40f * crack;
            o.shade((0.70f + 0.36f * big) * (0.88f + 0.16f * fine) * (1.f - 0.45f * pit) * (1.f - 0.60f * crack) * (1.f - 0.32f * stain));
            o.rough = unit(0.95f - 0.45f * stain * soft(0.4f, 0.7f, big));
            break;
        }
        case Rust: {
            const float where = cloud(u, v, 4, 6, 81), fine = cloud(u, v, 30, 4, 82), line = scratches(u, v, 24, 83), old = soft(0.44f, 0.56f, where + 0.10f * (fine - 0.5f));
            o.high = 0.5f - 0.08f * line * (1.f - old) + old * (0.10f + 0.34f * (fine - 0.35f));
            const float k = 0.45f + 0.75f * fine;
            o.r = mix(0.86f - 0.1f * line, 0.72f * k, old); o.g = mix(0.86f - 0.1f * line, 0.33f * k, old); o.b = mix(0.86f - 0.1f * line, 0.14f * k, old);
            o.metal = 1.f - old; o.rough = mix(0.42f + 0.3f * line + 0.2f * fine, 1.f, old);
            break;
        }
        case Brick: {
            const float y = v * 8.f;
            const int row = static_cast<int>(std::floor(y));
            const float x = u * 4.f + (row & 1 ? 0.5f : 0.f), fx = x - std::floor(x), fy = y - std::floor(y), n = 0.02f * (noise(u, v, 40, 40, 91) - 0.5f);
            const float edge = std::min(std::min(fx, 1.f - fx) * 2.f, std::min(fy, 1.f - fy)) + n * 4.f, own = chance(turn(static_cast<int>(std::floor(x)), 4), row, 92), rough1 = cloud(u, v, 20, 5, 93), body = soft(0.06f, 0.14f, edge);
            o.high = mix(0.25f + 0.08f * rough1, 0.60f + 0.10f * own + 0.16f * (rough1 - 0.4f), body);
            const float k = (0.62f + 0.42f * own) * (0.70f + 0.48f * rough1);
            o.r = mix(0.78f, 1.f, body) * mix(0.75f + 0.2f * rough1, k, body); o.g = mix(1.25f, 1.f, body) * mix(0.75f + 0.2f * rough1, k, body); o.b = mix(1.5f, 1.f, body) * mix(0.75f + 0.2f * rough1, k, body);
            o.rough = 0.9f + 0.1f * rough1;
            break;
        }
        case Earth: {
            const float big = cloud(u, v, 4, 6, 101), fine = cloud(u, v, 40, 4, 102);
            const Cell c = cells(u, v, 26, 103);
            const float own = static_cast<float>(c.who >> 8 & 255) / 255.f, pebble = (c.who & 7) < 3 ? 1.f - soft(0.10f, 0.14f + 0.22f * own, c.one) : 0.f;
            o.high = 0.25f + 0.35f * big + 0.16f * fine + 0.28f * pebble;
            const float k = (0.55f + 0.55f * big) * (0.70f + 0.45f * fine), p = 0.8f + 0.3f * own;
            o.r = mix(k, p, pebble); o.g = mix(k * 0.97f, p * 1.08f, pebble); o.b = mix(k * 0.92f, p * 1.25f, pebble);
            o.rough = 1.f - 0.2f * pebble;
            break;
        }
        case Grass: {  // folhas deitadas, cada tufo para o seu lado
            const Cell c = cells(u, v, 9, 121);
            const float to = static_cast<float>(c.who & 1023) / 1023.f, bow = cloud(u, v, 5, 4, 122), y = v + 0.05f * bow, x = u + 0.04f * cloud(u, v, 7, 3, 123);
            const float a = noise(x + y, y, 110, 14, 124), b = noise(x - y, y, 100, 16, 125), e = noise(y, x, 96, 18, 126);
            const float blade = to < 0.36f ? a : to < 0.7f ? b : e, fine = noise(x + y * 2.f, y, 170, 24, 127), k = unit(0.65f * blade + 0.35f * fine), dry = soft(0.55f, 0.85f, cloud(u, v, 3, 4, 128));
            o.high = 0.2f + 0.6f * k;
            o.shade(0.38f + 0.85f * k * k + 0.12f * bow);
            o.r *= 1.f + 0.45f * dry; o.g *= 1.f + 0.08f * dry; o.b *= 0.85f;
            o.rough = 1.f - 0.15f * k;
            break;
        }
        case Smoke: { const float k = cloud(u, v, 3, 6, 131); o.high = 0.5f; o.shade(soft(0.22f, 0.78f, k)); break; }  // aqui a imagem diz quanto tapa
        case Scales: {
            const float x = u * 14.f, y = v * 20.f;
            float best = 0, own = 0;
            for (int r = 0; r < 3; ++r) {  // cada fila tapa a de baixo
                const int row = static_cast<int>(std::floor(y)) + r;
                const float sx = x + (turn(row, 2) ? 0.5f : 0.f), i = std::floor(sx), dx = (sx - i - 0.5f) * 2.f, dy = (static_cast<float>(row) + 0.35f - y) / 1.7f, d = std::sqrt(dx * dx + dy * dy);
                if (d < 1.f || r == 2) { best = 1.f - d; own = chance(turn(static_cast<int>(i), 14), turn(row, 20), 111); break; }
            }
            const float edge = soft(0.f, 0.22f, best), ridge = soft(0.3f, 0.9f, best), worn = cloud(u, v, 5, 5, 112);
            o.high = 0.15f + 0.38f * edge + 0.22f * ridge;
            o.shade((0.35f + 0.65f * edge) * (0.72f + 0.34f * own) * (0.80f + 0.32f * worn));
            o.rough = unit(0.9f - 0.4f * edge + 0.2f * worn);
            break;
        }
        case Marble: {
            const float bend = cloud(u, v, 3, 6, 141), a = std::fabs(cloud(u + 0.10f * bend, v, 3, 6, 142) - 0.5f), b = std::fabs(cloud(u, v + 0.08f * bend, 6, 5, 143) - 0.5f);
            const float vein = (1.f - soft(0.f, 0.050f, a)) * soft(0.35f, 0.65f, cloud(u, v, 3, 3, 144)), thin = (1.f - soft(0.f, 0.022f, b)) * 0.45f, fog = cloud(u, v, 4, 5, 145);
            o.high = 0.5f;
            const float k = (0.86f + 0.18f * fog) * (1.f - 0.55f * vein) * (1.f - 0.5f * thin);
            o.r = k; o.g = k * (1.f - 0.02f * vein); o.b = k * (1.f + 0.05f * vein);
            o.rough = 0.8f + 0.5f * vein;
            break;
        }
        case Tiles: {
            const float x = u * 4.f, y = v * 4.f, fx = x - std::floor(x), fy = y - std::floor(y), edge = std::min(std::min(fx, 1.f - fx), std::min(fy, 1.f - fy)), body = soft(0.016f, 0.045f, edge);
            const float own = chance(static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), 151), dirt = cloud(u, v, 24, 4, 152);
            o.high = 0.2f + 0.5f * body + 0.03f * own;
            o.shade(mix(0.42f + 0.16f * dirt, 0.90f + 0.10f * own, body));
            o.rough = mix(3.2f, 0.75f + 0.35f * cloud(u, v, 6, 4, 153), body);
            break;
        }
        case Sand: {
            const float bend = 0.06f * noise(u, v, 3, 3, 161) + 0.025f * noise(u, v, 9, 9, 162), wave = 0.5f + 0.5f * std::sin((v + bend) * 6.28318f * 9.f), grain = chance(static_cast<int>(u * 512.f), static_cast<int>(v * 512.f), 163), fine = cloud(u, v, 60, 3, 164);
            o.high = 0.25f + 0.34f * std::pow(wave, 1.6f) + 0.05f * fine + 0.02f * grain;
            o.shade((0.80f + 0.18f * wave) * (0.86f + 0.16f * grain) * (0.93f + 0.10f * fine));
            break;
        }
        case Snow: {
            const float big = cloud(u, v, 3, 5, 171), fine = cloud(u, v, 60, 3, 172), spark = chance(static_cast<int>(u * 512.f), static_cast<int>(v * 512.f), 173);
            o.high = 0.3f + 0.45f * big + 0.07f * fine;
            const float k = 0.84f + 0.17f * big + 0.04f * fine;
            o.r = k * 0.985f; o.g = k; o.b = k * 1.03f;
            o.rough = spark > 0.985f ? 0.15f : 0.9f + 0.1f * fine;
            break;
        }
        case Lava: {
            const Cell c = cells(u + 0.07f * cloud(u, v, 6, 4, 181), v + 0.07f * cloud(v, u, 6, 4, 182), 6, 183);
            const float crust = soft(0.02f, 0.20f, c.two - c.one), rough1 = cloud(u, v, 18, 5, 184), hot = 1.f - crust;
            o.high = 0.15f + crust * (0.45f + 0.30f * rough1);
            const float dark = 0.10f + 0.10f * rough1;
            o.r = mix(dark, 1.f, hot); o.g = mix(dark * 2.0f, 0.55f + 1.3f * hot * hot, hot); o.b = mix(dark * 6.f, 0.4f + hot * hot, hot);
            o.rough = 0.6f + 0.4f * crust;
            break;
        }
        case Denim: {
            const float x = u * 96.f, y = v * 96.f, fy = y - std::floor(y), d = (x + std::floor(y)) / 3.f, fd = d - std::floor(d);
            const float light1 = soft(0.55f, 0.70f, fd) * (1.f - soft(0.88f, 1.f, fd)), row = std::sin(fy * 3.14159f), fuzz = noise(u, v, 200, 200, 191), wash = cloud(u, v, 4, 5, 192), slub = noise(u, v, 128, 5, 193);
            o.high = 0.3f + 0.25f * (0.4f + 0.6f * row) * (0.5f + 0.5f * light1) + 0.06f * fuzz;
            const float k = (0.55f + 0.30f * row) * (0.78f + 0.4f * wash) * (0.88f + 0.2f * slub);
            o.r = mix(k, 1.55f, 0.55f * light1); o.g = mix(k, 1.35f, 0.55f * light1); o.b = mix(k, 1.05f, 0.55f * light1);
            break;
        }
        case Roof: {
            const float y = v * 6.f;
            const int row = static_cast<int>(std::floor(y));
            const float x = u * 6.f + (row & 1 ? 0.5f : 0.f), fx = x - std::floor(x), fy = y - std::floor(y), own = chance(turn(static_cast<int>(std::floor(x)), 6), row, 201), arch = std::sin(fx * 3.14159f), worn = cloud(u, v, 8, 5, 202);
            const float lip = 1.f - soft(0.f, 0.10f, fy), end = soft(0.90f, 1.f, fy), gap = 1.f - soft(0.f, 0.05f, std::min(fx, 1.f - fx));
            o.high = 0.10f + 0.38f * arch + 0.30f * fy - 0.25f * end - 0.15f * gap;
            o.shade((0.68f + 0.38f * own) * (0.74f + 0.42f * worn) * (0.62f + 0.38f * arch) * (1.f - 0.55f * lip) * (1.f - 0.4f * gap));
            break;
        }
        case Bark: {
            const float bx = 0.05f * (cloud(u, v, 4, 4, 211) - 0.5f), a = noise(u + bx, v, 16, 4, 212), b = noise(u + bx * 1.4f, v, 34, 9, 213), fine = cloud(u, v, 40, 3, 214);
            const float ridge = 1.f - std::fabs(2.f * a - 1.f), small = 1.f - std::fabs(2.f * b - 1.f), k = unit(0.62f * ridge + 0.38f * small);
            o.high = 0.12f + 0.62f * soft(0.30f, 0.95f, k) + 0.10f * fine;
            o.shade((0.28f + 0.80f * soft(0.25f, 0.95f, k)) * (0.80f + 0.30f * fine));
            break;
        }
        case Fur: {
            const float bend = 0.05f * noise(u, v, 4, 3, 221), a = noise(u + bend, v, 150, 7, 222), b = noise(u - bend, v, 200, 11, 223), tuft = noise(u + bend, v, 26, 5, 224), k = 0.45f * a + 0.30f * b + 0.25f * tuft;
            o.high = 0.2f + 0.6f * k;
            o.shade(0.40f + 0.95f * k * (0.6f + 0.5f * k));
            o.rough = 1.f - 0.25f * a;
            break;
        }
        case Checker: {
            const float x = u * 8.f, y = v * 8.f;
            const bool dark = (static_cast<int>(std::floor(x)) + static_cast<int>(std::floor(y))) & 1;
            o.shade((dark ? 0.06f : 1.f) * (0.94f + 0.06f * cloud(u, v, 5, 4, 231)));
            break;
        }
        case Stripes: {
            const float x = u * 6.f, f = x - std::floor(x), weave = 0.5f + 0.5f * std::sin(v * 6.28318f * 128.f) * std::sin(u * 6.28318f * 128.f), white = soft(0.485f, 0.5f, f) * (1.f - soft(0.985f, 1.f, f));
            o.high = 0.4f + 0.06f * weave;
            o.r = mix(0.80f, 1.f, white); o.g = mix(0.20f, 1.f, white); o.b = mix(0.17f, 1.f, white);
            o.shade(0.90f + 0.10f * weave);
            break;
        }
        case Mosaic: {
            const float x = u * 14.f, y = v * 14.f, fx = x - std::floor(x), fy = y - std::floor(y), edge = std::min(std::min(fx, 1.f - fx), std::min(fy, 1.f - fy)), body = soft(0.05f, 0.13f, edge);
            const int i = static_cast<int>(std::floor(x)), j = static_cast<int>(std::floor(y));
            const float a = chance(i, j, 241), b = chance(i, j, 242);
            o.high = 0.2f + 0.45f * body + 0.10f * a;
            const float k = 0.55f + 0.6f * a;
            o.r = mix(1.9f, k * (0.6f + 0.9f * b), body); o.g = mix(0.75f, k, body); o.b = mix(0.65f, k * (1.1f - 0.25f * b), body);
            o.rough = mix(3.f, 0.7f + 0.5f * b, body);
            break;
        }
        case Planks: {
            const float y = v * 6.f;
            const int row = static_cast<int>(std::floor(y));
            const float x = u * 2.f + chance(row, 7, 251), fx = x - std::floor(x), fy = y - std::floor(y), own = chance(turn(static_cast<int>(std::floor(x)), 2), row, 252);
            const float gap = std::min(std::min(fx, 1.f - fx) * 3.f, std::min(fy, 1.f - fy)), seam = 1.f - soft(0.004f, 0.022f, gap), fiber = noise(u, v, 8, 256, 253), rings = 0.5f + 0.5f * std::sin(6.28318f * (fy * 3.f + 2.2f * noise(u, v, 4, 12, 254 + row) + own * 9.f));
            o.high = 0.6f - 0.35f * seam - 0.02f * fiber;
            o.shade((0.70f + 0.42f * own) * (1.05f - 0.20f * rings - 0.14f * fiber) * (1.f - 0.7f * seam));
            o.b *= 1.f - 0.12f * rings;
            o.rough = 0.75f + 0.2f * fiber + 0.6f * seam;
            break;
        }
        case Ice: {
            const Cell c = cells(u + 0.05f * cloud(u, v, 5, 3, 261), v + 0.05f * cloud(v, u, 5, 3, 262), 4, 263);
            const float crack = 1.f - soft(0.f, 0.030f, c.two - c.one), vein = 1.f - soft(0.f, 0.02f, std::fabs(cloud(u, v, 5, 5, 264) - 0.5f)), frost = cloud(u, v, 5, 6, 265);
            o.high = 0.5f + 0.08f * frost - 0.10f * crack;
            const float white = unit(0.75f * crack + 0.35f * vein + 0.5f * soft(0.5f, 0.8f, frost)), k = 0.72f + 0.25f * frost;
            o.r = mix(k * 0.88f, 1.30f, white); o.g = mix(k, 1.13f, white); o.b = mix(k * 1.03f, 1.05f, white);
            o.rough = 0.6f + 2.2f * white * frost;
            break;
        }
        default: break;
    }
    return o;
}
constexpr float kDeep[kKinds] = {0, 5, 6, 4, 9, 7, 20, 9, 9, 13, 15, 10, 16, 0, 0, 9, 12, 14, 18, 4, 18, 18, 10, 0, 2, 9, 7, 4};  // quanto sobe o relevo, em 512 pontos
}  // namespace detail

/** Faz o material [kind] em [side] x [side] pontos. */
inline Set make(int kind, int side) {
    if (kind <= Plain || kind >= kKinds) return {};
    const size_t n = static_cast<size_t>(side);
    std::vector<float> high(n * n);
    auto color = std::make_shared<png::Image>(), finish = std::make_shared<png::Image>(), bump = std::make_shared<png::Image>();
    for (png::Image* i : {color.get(), finish.get(), bump.get()}) { i->w = i->h = side; i->rgba.assign(n * n * 4, 255); }
    const auto rows = [&](const auto& each) {
        const int many = side < 128 ? 1 : 4;
        std::vector<std::thread> crew;
        for (int k = 1; k < many; ++k) crew.emplace_back([&, k] { for (int y = k; y < side; y += many) each(y); });
        for (int y = 0; y < side; y += many) each(y);
        for (std::thread& t : crew) t.join();
    };
    const auto byte = [](float v) { return static_cast<uint8_t>(detail::unit(v) * 255.f + 0.5f); };
    rows([&](int y) {
        for (int x = 0; x < side; ++x) {
            const detail::Dot d = detail::at(kind, (static_cast<float>(x) + 0.5f) / static_cast<float>(side), (static_cast<float>(y) + 0.5f) / static_cast<float>(side));
            const size_t i = static_cast<size_t>(y) * n + static_cast<size_t>(x);
            high[i] = d.high;
            color->rgba[i * 4] = byte(d.r); color->rgba[i * 4 + 1] = byte(d.g); color->rgba[i * 4 + 2] = byte(d.b);
            finish->rgba[i * 4 + 1] = byte(d.rough); finish->rgba[i * 4 + 2] = byte(d.metal);
        }
    });
    rows([&](int y) {
        const auto h = [&](int p, int q) { return high[static_cast<size_t>(detail::turn(q, side)) * n + static_cast<size_t>(detail::turn(p, side))]; };
        const float k = detail::kDeep[kind] * static_cast<float>(side) / 512.f;
        for (int x = 0; x < side; ++x) {
            const float dx = (h(x - 1, y) - h(x + 1, y)) * k, dy = (h(x, y + 1) - h(x, y - 1)) * k, l = 1.f / std::sqrt(dx * dx + dy * dy + 1.f);
            uint8_t* o = &bump->rgba[(static_cast<size_t>(y) * n + static_cast<size_t>(x)) * 4];
            o[0] = byte(0.5f + 0.5f * dx * l); o[1] = byte(0.5f + 0.5f * dy * l); o[2] = byte(0.5f + 0.5f * l);
        }
    });
    return {std::move(color), std::move(finish), std::move(bump)};
}
/** O material [kind], feito à primeira vez que é preciso. */
inline const Set& of(int kind) {
    static std::array<Set, kKinds> all;
    static std::mutex guard;
    const std::lock_guard<std::mutex> lock(guard);
    Set& s = all[static_cast<size_t>(kind > Plain && kind < kKinds ? kind : 0)];
    if (kind > Plain && kind < kKinds && !s.color) s = make(kind, 512);
    return s;
}
/** De quantas em quantas unidades se repete a textura: [size] de 0 a 100, com 50 repete de uma em uma. */
inline float span(int size) { return std::exp2(static_cast<float>(size - 50) / 12.5f); }

}  // namespace studio::fabric
