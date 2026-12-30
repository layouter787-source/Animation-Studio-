// Grava uma imagem em JPEG (ITU T.81, o modo de base): quadradinhos de 8 x 8, cosseno, tabelas do anexo K. A cor vai inteira (4:4:4), para as
// letras e as linhas finas de uma fotografia montada não ficarem sujas à volta.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include "studio_pool.hpp"

namespace studio::jpeg {

namespace detail {
constexpr uint8_t kZig[64] = {0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28,
                              35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};
constexpr uint8_t kLight[64] = {16, 11, 10, 16, 24, 40, 51, 61, 12, 12, 14, 19, 26, 58, 60, 55, 14, 13, 16, 24, 40, 57, 69, 56, 14, 17, 22, 29, 51, 87, 80, 62,
                                18, 22, 37, 56, 68, 109, 103, 77, 24, 35, 55, 64, 81, 104, 113, 92, 49, 64, 78, 87, 103, 121, 120, 101, 72, 92, 95, 98, 112, 100, 103, 99};
constexpr uint8_t kTint[64] = {17, 18, 24, 47, 99, 99, 99, 99, 18, 21, 26, 66, 99, 99, 99, 99, 24, 26, 56, 99, 99, 99, 99, 99, 47, 66, 99, 99, 99, 99, 99, 99,
                               99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99};
/** Um código por comprimento: quantos há de cada (1 a 16 bits), e os símbolos por ordem. */
struct Table { std::array<uint8_t, 16> count; std::vector<uint8_t> symbols; };
inline const Table& table(bool ac, bool tint) {
    static const Table all[4] = {
        {{0, 1, 5, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0}, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}},
        {{0, 3, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0}, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}},
        {{0, 2, 1, 3, 3, 2, 4, 3, 5, 5, 4, 4, 0, 0, 1, 0x7d},
         {0x01, 0x02, 0x03, 0x00, 0x04, 0x11, 0x05, 0x12, 0x21, 0x31, 0x41, 0x06, 0x13, 0x51, 0x61, 0x07, 0x22, 0x71, 0x14, 0x32, 0x81, 0x91, 0xa1, 0x08, 0x23, 0x42, 0xb1, 0xc1, 0x15, 0x52, 0xd1, 0xf0, 0x24,
          0x33, 0x62, 0x72, 0x82, 0x09, 0x0a, 0x16, 0x17, 0x18, 0x19, 0x1a, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2a, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3a, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a, 0x53,
          0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5a, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7a, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x8a, 0x92, 0x93,
          0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9a, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xaa, 0xb2, 0xb3, 0xb4, 0xb5, 0xb6, 0xb7, 0xb8, 0xb9, 0xba, 0xc2, 0xc3, 0xc4, 0xc5, 0xc6, 0xc7, 0xc8, 0xc9,
          0xca, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd8, 0xd9, 0xda, 0xe1, 0xe2, 0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9, 0xea, 0xf1, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0xfa}},
        {{0, 2, 1, 2, 4, 4, 3, 4, 7, 5, 4, 4, 0, 1, 2, 0x77},
         {0x00, 0x01, 0x02, 0x03, 0x11, 0x04, 0x05, 0x21, 0x31, 0x06, 0x12, 0x41, 0x51, 0x07, 0x61, 0x71, 0x13, 0x22, 0x32, 0x81, 0x08, 0x14, 0x42, 0x91, 0xa1, 0xb1, 0xc1, 0x09, 0x23, 0x33, 0x52, 0xf0, 0x15,
          0x62, 0x72, 0xd1, 0x0a, 0x16, 0x24, 0x34, 0xe1, 0x25, 0xf1, 0x17, 0x18, 0x19, 0x1a, 0x26, 0x27, 0x28, 0x29, 0x2a, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3a, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a,
          0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5a, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7a, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x8a,
          0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9a, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xaa, 0xb2, 0xb3, 0xb4, 0xb5, 0xb6, 0xb7, 0xb8, 0xb9, 0xba, 0xc2, 0xc3, 0xc4, 0xc5, 0xc6, 0xc7,
          0xc8, 0xc9, 0xca, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd8, 0xd9, 0xda, 0xe2, 0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9, 0xea, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0xfa}}};
    return all[(ac ? 2 : 0) + (tint ? 1 : 0)];
}
struct Codes {
    uint16_t bits[256] = {};
    uint8_t size[256] = {};
    explicit Codes(const Table& t) {
        uint32_t code = 0;
        size_t k = 0;
        for (int n = 0; n < 16; ++n, code <<= 1) for (int i = 0; i < t.count[static_cast<size_t>(n)]; ++i, ++code, ++k) { bits[t.symbols[k]] = static_cast<uint16_t>(code); size[t.symbols[k]] = static_cast<uint8_t>(n + 1); }
    }
};
/** O cosseno dos 64 pontos, sem nada multiplicado por fora. */
inline void turn(const float* in, float* out) {
    static const auto K = [] { std::array<float, 64> k{}; for (size_t u = 0; u < 8; ++u) for (size_t x = 0; x < 8; ++x) k[u * 8 + x] = static_cast<float>((u ? 0.5 : 0.35355339059327373) * std::cos((2.0 * static_cast<double>(x) + 1.0) * static_cast<double>(u) * 3.14159265358979323846 / 16.0)); return k; }();
    float t[64];
    for (size_t y = 0; y < 8; ++y) for (size_t u = 0; u < 8; ++u) { float s = 0.f; for (size_t x = 0; x < 8; ++x) s += K[u * 8 + x] * in[y * 8 + x]; t[y * 8 + u] = s; }
    for (size_t v = 0; v < 8; ++v) { for (size_t u = 0; u < 8; ++u) out[v * 8 + u] = 0.f; for (size_t y = 0; y < 8; ++y) for (size_t u = 0; u < 8; ++u) out[v * 8 + u] += K[v * 8 + y] * t[y * 8 + u]; }
}
}  // namespace detail

/** [px]: RGBA, [w] x [h]; a transparência não conta. [quality]: de 1 a 100. */
inline std::vector<uint8_t> encode(const uint8_t* px, int w, int h, int quality = 95) {
    using namespace detail;
    std::vector<uint8_t> o;
    if (w < 1 || h < 1 || w > 65535 || h > 65535) return o;
    const int q = std::max(1, std::min(100, quality)), scale = q < 50 ? 5000 / q : 200 - 2 * q;
    uint8_t quant[2][64];
    for (int t = 0; t < 2; ++t) for (int i = 0; i < 64; ++i) quant[t][i] = static_cast<uint8_t>(std::max(1, std::min(255, ((t ? kTint : kLight)[i] * scale + 50) / 100)));
    const auto two = [&](int v) { o.push_back(static_cast<uint8_t>(v >> 8)); o.push_back(static_cast<uint8_t>(v)); };
    o = {0xFF, 0xD8, 0xFF, 0xE0, 0, 16, 'J', 'F', 'I', 'F', 0, 1, 1, 0, 0, 1, 0, 1, 0, 0};
    for (int t = 0; t < 2; ++t) { o.insert(o.end(), {0xFF, 0xDB, 0, 67, static_cast<uint8_t>(t)}); for (const uint8_t z : kZig) o.push_back(quant[t][z]); }
    o.insert(o.end(), {0xFF, 0xC0, 0, 17, 8}); two(h); two(w);
    o.insert(o.end(), {3, 1, 0x11, 0, 2, 0x11, 1, 3, 0x11, 1});
    for (int ac = 0; ac < 2; ++ac) for (int t = 0; t < 2; ++t) {
        const Table& k = table(ac != 0, t != 0);
        o.insert(o.end(), {0xFF, 0xC4}); two(19 + static_cast<int>(k.symbols.size()));
        o.push_back(static_cast<uint8_t>(ac << 4 | t));
        o.insert(o.end(), k.count.begin(), k.count.end()); o.insert(o.end(), k.symbols.begin(), k.symbols.end());
    }
    const int across = (w + 7) / 8, down = (h + 7) / 8;
    const bool rows = across <= 65535;  // cada fila de quadradinhos recomeça do zero: assim fazem-se várias ao mesmo tempo
    if (rows) { o.insert(o.end(), {0xFF, 0xDD, 0, 4}); two(across); }
    o.insert(o.end(), {0xFF, 0xDA, 0, 12, 3, 1, 0, 2, 0x11, 3, 0x11, 0, 63, 0});
    static const Codes kDc[2] = {Codes(table(false, false)), Codes(table(false, true))}, kAc[2] = {Codes(table(true, false)), Codes(table(true, true))};
    std::vector<std::vector<uint8_t>> done(static_cast<size_t>(down));
    pool::parallelFor(static_cast<size_t>(down), [&](size_t row) {
        std::vector<uint8_t>& b = done[row];
        b.reserve(static_cast<size_t>(across) * 48);
        uint64_t held = 0;
        int n = 0, last[3] = {0, 0, 0};
        const auto put = [&](uint32_t v, int size) {
            held = held << size | (v & ((1u << size) - 1u));
            for (n += size; n >= 8; n -= 8) { const uint8_t c = static_cast<uint8_t>(held >> (n - 8)); b.push_back(c); if (c == 0xFF) b.push_back(0); }
        };
        const auto size = [](int v) { int s = 0; for (v = std::abs(v); v; v >>= 1) ++s; return s; };
        for (int bx = 0; bx < across; ++bx) {
            float in[3][64], out[64];
            for (int y = 0; y < 8; ++y) for (int x = 0; x < 8; ++x) {
                const uint8_t* p = px + (static_cast<size_t>(std::min(h - 1, static_cast<int>(row) * 8 + y)) * static_cast<size_t>(w) + static_cast<size_t>(std::min(w - 1, bx * 8 + x))) * 4;
                const float r = p[0], g = p[1], c = p[2];
                const int i = y * 8 + x;
                in[0][i] = 0.299f * r + 0.587f * g + 0.114f * c - 128.f;
                in[1][i] = -0.168736f * r - 0.331264f * g + 0.5f * c;
                in[2][i] = 0.5f * r - 0.418688f * g - 0.081312f * c;
            }
            for (int k = 0; k < 3; ++k) {
                const int t = k ? 1 : 0;
                turn(in[k], out);
                int z[64], end = 0;
                for (int i = 0; i < 64; ++i) { z[i] = static_cast<int>(std::lround(out[kZig[i]] / static_cast<float>(quant[t][kZig[i]]))); if (z[i]) end = i; }
                const int d = z[0] - last[k], ds = size(d);
                last[k] = z[0];
                put(kDc[t].bits[ds], kDc[t].size[ds]);
                if (ds) put(static_cast<uint32_t>(d < 0 ? d - 1 : d), ds);
                int zeros = 0;
                for (int i = 1; i <= end; ++i) {
                    if (!z[i]) { ++zeros; continue; }
                    for (; zeros > 15; zeros -= 16) put(kAc[t].bits[0xF0], kAc[t].size[0xF0]);
                    const int s = std::min(10, size(z[i])), v = std::max(-1023, std::min(1023, z[i]));
                    put(kAc[t].bits[zeros << 4 | s], kAc[t].size[zeros << 4 | s]);
                    put(static_cast<uint32_t>(v < 0 ? v - 1 : v), s);
                    zeros = 0;
                }
                if (end < 63) put(kAc[t].bits[0], kAc[t].size[0]);
            }
        }
        if (n) put(0x7F, 8 - n);
        if (rows && row + 1 < static_cast<size_t>(down)) { b.push_back(0xFF); b.push_back(static_cast<uint8_t>(0xD0 + row % 8)); }
    });
    for (const auto& b : done) o.insert(o.end(), b.begin(), b.end());
    o.insert(o.end(), {0xFF, 0xD9});
    return o;
}

}  // namespace studio::jpeg
