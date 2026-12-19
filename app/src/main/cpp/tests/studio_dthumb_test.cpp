#include <cstdio>
#include <cstdlib>
#include <vector>
#include "studio_dthumb.hpp"
using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

int main() {
    int tw, th;
    dthumb::fit(1920, 1080, 160, 160, &tw, &th);
    CHECK(tw == 160 && th == 90);
    dthumb::fit(100, 400, 50, 50, &tw, &th);
    CHECK(tw == 13 && th == 50);
    dthumb::fit(40, 30, 160, 160, &tw, &th);
    CHECK(tw == 40 && th == 30);  // nunca amplia
    dthumb::fit(0, 5, 10, 10, &tw, &th);
    CHECK(tw == 1 && th == 1);
    dthumb::fit(1000, 1, 10, 10, &tw, &th);
    CHECK(tw == 10 && th == 1);

    // cor lisa fica igual
    std::vector<uint8_t> a(64 * 48 * 4);
    for (size_t i = 0; i < a.size(); i += 4) { a[i] = 10; a[i + 1] = 200; a[i + 2] = 99; a[i + 3] = 255; }
    std::vector<uint8_t> o(7 * 5 * 4);
    dthumb::downscale(a.data(), 64, 48, o.data(), 7, 5);
    for (size_t i = 0; i < o.size(); i += 4) CHECK(o[i] == 10 && o[i + 1] == 200 && o[i + 2] == 99 && o[i + 3] == 255);

    // metade preta / metade branca em 4x2 -> 2x1: cada píxel é a média exata de 2x2
    uint8_t s[4 * 2 * 4];
    for (int y = 0; y < 2; ++y)
        for (int x = 0; x < 4; ++x) { uint8_t v = x < 2 ? 0 : 255; uint8_t* p = s + (y * 4 + x) * 4; p[0] = p[1] = p[2] = v; p[3] = 255; }
    uint8_t d[2 * 4];
    dthumb::downscale(s, 4, 2, d, 2, 1);
    CHECK(d[0] == 0 && d[4] == 255);
    // 3x1 -> 2x1: fronteira a meio de um píxel (pesos 2/3 e 1/3 em 16.16): 0,128,255 -> (0*1 + 128*0.5)/1.5=42.7, (128*.5+255)/1.5=212.3
    uint8_t s3[3 * 4] = {0, 0, 0, 255, 128, 128, 128, 255, 255, 255, 255, 255};
    uint8_t d3[2 * 4];
    dthumb::downscale(s3, 3, 1, d3, 2, 1);
    CHECK(std::abs(d3[0] - 43) <= 1 && std::abs(d3[4] - 212) <= 1);
    // 1x1 a partir de qualquer coisa = média de tudo; não ultrapassa limites (ASan)
    uint8_t one[4];
    dthumb::downscale(a.data(), 64, 48, one, 1, 1);
    CHECK(one[0] == 10 && one[3] == 255);
    // ampliar também não rebenta
    uint8_t big[8 * 8 * 4];
    dthumb::downscale(s3, 3, 1, big, 8, 8);
    CHECK(big[0] == 0 && big[7 * 4] == 255);

    if (fails) { std::printf("%d falhas\n", fails); return 1; }
    std::printf("studio_dthumb_test OK\n");
    return 0;
}
