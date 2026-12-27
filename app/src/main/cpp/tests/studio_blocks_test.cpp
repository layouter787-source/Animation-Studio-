// Os quadradinhos dizem a verdade? O que contam como cheio ou vazio tem de o ser em todo o alcance de um píxel, a qualquer zoom.
#include <cstdio>
#include <random>

#include "studio_blocks.hpp"
using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

int main() {
    std::mt19937 rnd(7);
    auto in = [&](int a, int b) { return a + static_cast<int>(rnd() % static_cast<uint32_t>(b - a + 1)); };
    // ---- balde ----
    for (int round = 0; round < 60; ++round) {
        const int w = in(1, 420), h = in(1, 300);
        const float unit = round % 3 == 0 ? 1.f : round % 3 == 1 ? 0.33f : 0.12f;
        std::vector<uint8_t> grid(static_cast<size_t>(w) * h, round % 4 == 3 ? 0 : 255);
        for (int k = 0; k < round % 7; ++k) {  // riscos e buracos
            const int x0 = in(0, w - 1), y0 = in(0, h - 1), x1 = std::min(w, x0 + in(1, 60)), y1 = std::min(h, y0 + in(1, 4));
            const uint8_t v = in(0, 1) ? 255 : 0;
            for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x) grid[static_cast<size_t>(y) * w + x] = v;
        }
        const blocks::Fill f = blocks::split(grid, w, h, unit);
        const int G = f.group, side = f.side();
        CHECK(static_cast<float>(G) * unit >= 8.f && G % 8 == 0);
        auto cell = [&](int x, int y) { return x >= 0 && y >= 0 && x < w && y < h && grid[static_cast<size_t>(y) * w + x]; };
        std::vector<uint8_t> kind(static_cast<size_t>(w + 2 * G) * (h + 2 * G), 0);  // 0 nenhum, 1 borda, 2 cheio
        for (const auto* list : {&f.full, &f.edge})
            for (size_t i = 0; i < list->size(); i += 2) {
                const int bx = static_cast<int>((*list)[i]) * side, by = static_cast<int>((*list)[i + 1]) * side;
                for (int y = std::max(by, -G); y < std::min(by + side, h + G); ++y)
                    for (int x = std::max(bx, -G); x < std::min(bx + side, w + G); ++x) {
                        uint8_t& k = kind[static_cast<size_t>(y + G) * (w + 2 * G) + x + G];
                        CHECK(k == 0);  // nenhum quadradinho repetido
                        k = list == &f.full ? 2 : 1;
                    }
            }
        for (int n = 0; n < 4000; ++n) {
            const int x = in(-G, w + G - 1), y = in(-G, h + G - 1), dx = in(-G, G), dy = in(-G, G);
            const uint8_t k = kind[static_cast<size_t>(y + G) * (w + 2 * G) + x + G];
            if (k == 2) CHECK(cell(x + dx, y + dy));
            if (k == 0) CHECK(!cell(x + dx, y + dy));
            const int mx = (x + G) / G, my = (y + G) / G;
            const int m = mx < f.mapW && my < f.mapH ? f.map[static_cast<size_t>(my) * f.mapW + mx] : 0;
            if (m == 255) CHECK(cell(x + dx, y + dy));
            if (m == 0) CHECK(!cell(x + dx, y + dy));
        }
        if (fails > 20) break;
    }
    {   // uma folha cheia: quase tudo é liso
        const blocks::Fill f = blocks::split(std::vector<uint8_t>(1920 * 1080, 255), 1920, 1080);
        CHECK(f.full.size() > 4 * f.edge.size());
        CHECK(blocks::fits(8, 0.25f) && !blocks::fits(8, 0.1f));
        CHECK(blocks::split({}, 0, 0).full.empty());
    }
    // ---- toques ----
    for (int round = 0; round < 40; ++round) {
        std::vector<float> d;
        const float size = 2.f + static_cast<float>(in(0, 80)), reach = round % 2 ? 0.5f : 0.7f;
        float x = static_cast<float>(in(-200, 600)), y = static_cast<float>(in(-200, 600));
        for (int i = 0; i < 300; ++i) {
            x += static_cast<float>(in(-2, 6)); y += static_cast<float>(in(-3, 5));
            d.insert(d.end(), {x, y, size * (0.3f + 0.007f * static_cast<float>(in(0, 100))), 0.f, 1.f});
        }
        d[5] = NAN;
        const blocks::Cover c = blocks::cover(d.data(), d.size() / 5, 5, reach);
        if (c.at.empty()) continue;
        for (size_t i = 0; i < d.size(); i += 5) {
            if (!std::isfinite(d[i])) continue;
            for (int k = 0; k < 8; ++k) {
                const float a = 0.785f * static_cast<float>(k), r = d[i + 2] * reach + c.side * blocks::kPad * 0.99f;
                const float cx = std::floor((d[i] + r * std::cos(a)) / c.side), cy = std::floor((d[i + 1] + r * std::sin(a)) / c.side);
                bool found = false;
                for (size_t j = 0; j < c.at.size() && !found; j += 2) found = c.at[j] == cx && c.at[j + 1] == cy;
                CHECK(found);
            }
        }
    }
    // ---- interface ----
    {
        const int w = 170, h = 95;
        std::vector<uint8_t> px(static_cast<size_t>(w) * h * 4, 0);
        CHECK(blocks::painted(px.data(), w, h).empty());
        px[(94u * 170 + 169) * 4 + 3] = 1;
        px[(3u * 170 + 41) * 4] = 9;
        CHECK((blocks::painted(px.data(), w, h) == std::vector<float>{1, 0, 4, 2}));
    }
    std::printf(fails ? "%d falhas\n" : "studio_blocks_test OK\n", fails);
    return fails ? 1 : 0;
}
