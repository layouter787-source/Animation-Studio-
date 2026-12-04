#include <cassert>
#include <cstdio>
#include "../studio_recolor.hpp"
using namespace studio::recolor;
int main() {
    // traço laranja (cor própria) -> recolor para azul
    std::vector<uint32_t> px(100, 0xFFFF9020u);
    px[0] = 0xFFFFF0C0u; px[1] = 0u;
    float blue[3] = {0.1f, 0.3f, 1.f};
    assert(isOwnColor(px.data(), px.size()));
    recolorPixels(px.data(), px.size(), blue);
    uint32_t p = px[50];
    assert((p & 255) > ((p >> 16) & 255));  // azul > vermelho
    assert(px[1] == 0u);                    // transparente fica transparente
    // magenta puro não é cor própria
    std::vector<uint32_t> m(50, 0xFFFF00FFu);
    assert(!isOwnColor(m.data(), m.size()));
    // preto
    float black[3] = {0, 0, 0};
    std::vector<uint32_t> q(10, 0xFFFFA000u);
    recolorPixels(q.data(), q.size(), black);
    assert((q[3] >> 24) == 0xFF);
    puts("recolor ok");
}
