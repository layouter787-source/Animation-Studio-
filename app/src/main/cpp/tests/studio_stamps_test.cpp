#include <cassert>
#include <cstdio>
#include "../studio_stamps_raster.hpp"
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
    // rasterização: traço com tufos de erva
    Params g; g.kind = kTuft; g.size = 40; g.spacing = 0.6f; g.rotJitter = 0.5f; g.seed = 3;
    float line[6] = {10, 100, 1, 300, 100, 1};
    Raster r = raster(line, 2, g);
    assert(r.w > 200 && r.h > 30 && r.argb.size() == static_cast<size_t>(r.w) * r.h);
    int opaque = 0; for (auto c : r.argb) { assert((c & 0xFFFFFF) == 0xFFFFFF); if (c >> 24 > 200) ++opaque; }
    assert(opaque > 500);
    // limite de pixéis
    Params big; big.kind = kDisc; big.size = 3000; big.spacing = 1.f;
    float l2[6] = {0, 0, 1, 5000, 0, 1};
    Raster rb = raster(l2, 2, big, 128, 1.0e6);
    assert(rb.scale < 1.f && static_cast<double>(rb.w) * rb.h < 1.3e6);
    // carimbo único a seguir o caminho
    Params one; one.kind = kDisc; one.size = 50; one.followPath = true;
    float p1[3] = {100, 100, 1};
    Raster ro = raster(p1, 1, one);
    assert(ro.w > 40 && ro.h > 40);
    puts("stamps ok");
}
