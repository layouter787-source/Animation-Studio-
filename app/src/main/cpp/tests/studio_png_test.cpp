#include <cstdio>
#include <vector>
#include "studio_png.hpp"
#include "png_cases.hpp"
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main() {
    for (const PngCase& c : kPngCases) {
        studio::png::Image im;
        const bool ok = studio::png::decode(c.png, c.n, &im);
        if (!ok) { std::printf("não descodificou %s\n", c.name); ++fails; continue; }
        CHECK(im.w == c.w && im.h == c.h);
        if (c.rgba) {
            bool same = im.rgba.size() == static_cast<size_t>(c.w) * c.h * 4;
            for (size_t i = 0; same && i < im.rgba.size(); ++i) if (im.rgba[i] != c.rgba[i]) { std::printf("%s difere no byte %zu: %d != %d\n", c.name, i, im.rgba[i], c.rgba[i]); same = false; }
            CHECK(same);
        } else {  // gray16: valor alto (x*10000+y*100)>>8 no byte do RGB
            CHECK(im.rgba[0] == 0 && im.rgba[3] == 255);
            const int v = (5 * 10000 + 3 * 100) >> 8;
            const size_t o = (3 * 6 + 5) * 4;
            CHECK(std::abs(static_cast<int>(im.rgba[o]) - v) <= 1 && im.rgba[o] == im.rgba[o + 1] && im.rgba[o] == im.rgba[o + 2]);
        }
    }
    // entradas inválidas: nada de falhas nem leituras fora
    studio::png::Image im;
    CHECK(!studio::png::decode(nullptr, 0, &im));
    uint8_t junk[64] = {137, 80, 78, 71, 13, 10, 26, 10};
    CHECK(!studio::png::decode(junk, sizeof(junk), &im));
    for (const PngCase& c : kPngCases)
        for (unsigned cut : {20u, 33u, 50u, c.n / 2, c.n - 5}) if (cut < c.n) { studio::png::Image t; studio::png::decode(c.png, cut, &t); }
    std::vector<uint8_t> corrupt(kPngCases[0].png, kPngCases[0].png + kPngCases[0].n);
    for (size_t i = 40; i < corrupt.size() - 12; i += 7) corrupt[i] ^= 0x5A;
    studio::png::decode(corrupt.data(), corrupt.size(), &im);
    std::printf(fails ? "FALHOU (%d)\n" : "studio_png_test OK\n", fails);
    return fails ? 1 : 0;
}
