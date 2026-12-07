#include <cstdio>
#include "../studio_smooth.hpp"
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main() {
    std::vector<float> p;
    for (int i = 0; i < 20; ++i) { p.push_back((float)i); p.push_back(i % 2 ? 1.f : -1.f); p.push_back(1.f); p.push_back((float)i * 10); }
    CHECK(studio::smooth::smooth(p, 0.f) == p);
    auto s = studio::smooth::smooth(p, 0.6f);
    CHECK(s.size() > p.size());
    CHECK(s[0] == p[0] && s[1] == p[1]);
    CHECK(s[s.size() - 4] == p[p.size() - 4] && s[s.size() - 3] == p[p.size() - 3]);
    float maxy = 0; for (size_t i = 1 + 4 * 8; i + 4 * 8 < s.size(); i += 4) maxy = std::max(maxy, std::fabs(s[i]));
    CHECK(maxy < 1.f);
    float previousTime = -1.f;
    for (size_t i = 3; i < s.size(); i += 4) {
        CHECK(s[i] >= previousTime);
        previousTime = s[i];
    }
    CHECK(s[2] == p[2]);
    CHECK(s[s.size() - 2] == p[p.size() - 2]);
    std::vector<float> two = {0, 0, 1, 0, 5, 5, 1, 1};
    CHECK(studio::smooth::smooth(two, 1.f) == two);
    std::printf(fails ? "smooth: %d falhas\n" : "smooth: tudo OK\n", fails);
    return fails != 0;
}
