// g++ -std=c++17 -O2 -Wall -I.. studio_edit_test.cpp -o t && ./t
#include <cstdio>
#include "studio_edit.hpp"
using namespace studio::edit;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHOU %s:%d  %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)
static bool near(float a, float b, float e = 1e-3f) { return std::fabs(a - b) <= e; }
int main() {
    const float sq[8] = {0, 0, 10, 0, 10, 10, 0, 10};
    CHECK(pointInPolygon(5, 5, sq, 4) && !pointInPolygon(15, 5, sq, 4));
    auto e = ellipse(0, 0, 10, 4, 48);
    CHECK(e.size() == 96 && near(e[0], 10.f) && near(e[1], 2.f));
    CHECK(supersample(100, 100, 0.3f) == 2 && supersample(100, 100, 3.f) == 5 && supersample(100, 100, 5.f) == 8 && supersample(1920, 1080, 3.f) == 2 && supersample(4000, 3000, 3.f) == 1);
    Step s = playbackStep(2, 3, 0, 1);
    CHECK(s.finished == 1 && s.index == 2);
    CHECK(playbackStep(2, 3, 1, 1).index == 0);
    s = playbackStep(2, 3, 2, 1);
    CHECK(s.index == 1 && s.direction == -1);
    s = playbackStep(0, 3, 2, -1);
    CHECK(s.index == 1 && s.direction == 1);
    Quad q{0, 0, 10, 0, 10, 10, 0, 10};
    float x, y;
    centroid(q, &x, &y); CHECK(near(x, 5) && near(y, 5));
    outwardNormal(q, 2, &x, &y); CHECK(near(x, 0) && near(y, 1));
    Quad d = dragEdge(q, 0, 4.f, -3.f);
    CHECK(near(d[1], -3) && near(d[3], -3) && near(d[0], 0) && near(d[2], 10) && near(d[5], 10) && near(d[7], 10));
    Quad d2 = dragEdge(q, 1, -4.f, 0.f);
    CHECK(near(d2[2], 6) && near(d2[4], 6));
    Quad r = rotate(q, 2, 3, 0.7f);
    for (int i = 0; i < 4; ++i) CHECK(near(std::hypot(q[2*i]-2, q[2*i+1]-3), std::hypot(r[2*i]-2, r[2*i+1]-3), 1e-2f));
    CHECK(near(area(q), 100.f));
    if (!g_fail) std::printf("TUDO OK\n");
    return g_fail ? 1 : 0;
}
