#include <cassert>
#include <cstdio>
#include "../studio_stamps.hpp"
using namespace studio::stamps;
int main() {
    for (int k = 0; k < kCount; ++k) {
        auto a = generate(k, 128, 7), b = generate(k, 128, 7);
        assert(a == b);  // determinista
        long sum = 0; int mx = 0;
        for (auto v : a) { sum += v; mx = std::max<int>(mx, v); }
        if (mx <= 150) { std::printf("fraco kind %d max %d\n", k, mx); return 1; }
        assert(sum > 128 * 3);
        assert(sum < 128L * 128 * 255 * 0.95);
        if (!(a[0] == 0 && a[127] == 0 && a[128 * 127 + 127] == 0)) { std::printf("canto sujo kind %d\n", k); return 1; }
        std::printf("kind %2d ok  cobertura %.1f%%\n", k, 100.0 * sum / (255.0 * 128 * 128));
    }
    float pts[9] = {0, 0, 1, 50, 0, 1, 100, 0, 0.5f};
    Params p; p.size = 20; p.spacing = 0.5f;
    auto v = place(pts, 3, p);
    assert(v.size() >= 10 && v.size() <= 13);
    assert(place(pts, 3, p).size() == v.size() && place(pts, 3, p)[3].x == v[3].x);
    puts("stamps ok");
}
