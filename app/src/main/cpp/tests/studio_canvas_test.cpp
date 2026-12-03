#include <cstdio>
#include "../studio_canvas.hpp"
using namespace studio::canvas;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main() {
    Layer L(300, 200);
    uint8_t red[3] = {255, 0, 0};
    CHECK(L.tileCount() == 0);
    L.beginStroke();
    Rect r = L.stampLine(20, 20, 200, 120, 10, 1.f, 1.f, red, false);
    auto undo = L.endStroke();
    CHECK(!r.empty());
    uint8_t p[4];
    L.pixel(20, 20, p); CHECK(p[0] == 255 && p[3] == 255);
    L.pixel(110, 70, p); CHECK(p[3] == 255);
    L.pixel(280, 180, p); CHECK(p[3] == 0);
    CHECK(L.tileCount() < 15);  // só os tiles tocados
    // borracha
    L.beginStroke();
    uint8_t none[3] = {0, 0, 0};
    L.stampDab(20, 20, 6, 1.f, 1.f, none, true);
    auto undoE = L.endStroke();
    L.pixel(20, 20, p); CHECK(p[3] == 0);
    L.pixel(20, 28, p); CHECK(p[3] == 255);
    // desfazer a borracha e depois o traço
    auto redoE = L.apply(std::move(undoE));
    L.pixel(20, 20, p); CHECK(p[3] == 255);
    L.apply(std::move(redoE));
    L.pixel(20, 20, p); CHECK(p[3] == 0);
    auto redo = L.apply(std::move(undo));
    (void)redo;
    L.pixel(110, 70, p); CHECK(p[3] == 0);
    // composição
    Layer A(64, 64);
    uint8_t blue[3] = {0, 0, 255};
    A.stampDab(32, 32, 10, 1.f, 1.f, blue, false);
    std::vector<uint8_t> out(64 * 64 * 4);
    uint8_t white[3] = {255, 255, 255};
    composite({&A}, {0.5f}, white, Rect{0, 0, 64, 64}, out, 64);
    const uint8_t* c = out.data() + (32 * 64 + 32) * 4;
    CHECK(c[0] >= 126 && c[0] <= 129 && c[2] >= 254);
    // bordas fora da folha não rebentam
    A.stampDab(-5, -5, 20, 0.5f, 1.f, blue, false);
    A.stampDab(500, 500, 20, 0.5f, 1.f, blue, false);
    std::printf(fails ? "canvas: %d falhas\n" : "canvas: tudo OK\n", fails);
    return fails != 0;
}
