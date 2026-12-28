// Gravar o gesto: poucos keyframes, perto do que se fez, sem mexer no resto do movimento.
#include <chrono>
#include <cstdio>
#include <random>

#include "../studio_take.hpp"

using namespace studio;
using namespace studio::motion;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

int main() {
    std::mt19937 rnd(7);
    const auto noise = [&](float a) { return std::uniform_real_distribution<float>(-a, a)(rnd); };
    const auto path = [](float t) { return Pose{300.f * std::sin(t / 30.f), 200.f * std::sin(t / 45.f + 1.f), std::exp(0.4f * std::sin(t / 70.f)), 1.2f * std::sin(t / 60.f), 1.f}; };
    const auto take = [&](int from, int to, float shake) {
        std::vector<Key> v;
        for (int t = from; t <= to; t += 1 + static_cast<int>(rnd() % 3)) { Pose p = path(static_cast<float>(t)); p.dx += noise(shake); p.dy += noise(shake); v.push_back({t, p, Linear}); }
        return v;
    };
    const auto off = [](const Motion& m, const std::vector<Key>& v) {
        float worst = 0.f;
        for (const Key& k : v) { const Pose p = at(m, static_cast<float>(k.at)); worst = std::max(worst, std::hypot(p.dx - k.pose.dx, p.dy - k.pose.dy)); }
        return worst;
    };
    {   // 5 s de gesto: cabe em poucos keyframes e não se afasta mais do que se deixou
        const std::vector<Key> v = take(60, 360, 0.6f);
        Motion m;
        record(m, v, 0.f, 600.f, 3.f);
        std::printf("%zu amostras, %zu keyframes, afasta-se %.2f\n", v.size(), m.keys.size(), off(m, v));
        CHECK(m.keys.size() >= 6 && m.keys.size() < 45 && off(m, v) <= 3.f);
        CHECK(m.keys.front().at == v.front().at && m.keys.back().at == v.back().at && m.keys.front().pose == v.front().pose && m.keys.back().pose == v.back().pose);
        for (size_t i = 1; i < m.keys.size(); ++i) CHECK(m.keys[i].at > m.keys[i - 1].at);
    }
    {   // com tremor: alisar aproxima do que se queria fazer, com menos keyframes, e não puxa as pontas
        const std::vector<Key> v = take(0, 300, 8.f);
        std::vector<Key> clean = v;
        for (Key& k : clean) k.pose = path(static_cast<float>(k.at));
        Motion raw, soft;
        record(raw, v, 0.f, 600.f, 3.f);
        record(soft, v, 0.3f, 600.f, 3.f);
        std::printf("com tremor: %zu keyframes a %.1f do que se queria; alisado: %zu a %.1f\n", raw.keys.size(), off(raw, clean), soft.keys.size(), off(soft, clean));
        CHECK(soft.keys.size() * 2 < raw.keys.size() && soft.keys.back().pose == v.back().pose);
        size_t before = raw.keys.size();
        for (const float s : {0.2f, 0.5f, 1.f}) { Motion m; record(m, v, s, 600.f, 3.f); CHECK(m.keys.size() <= before + 2); before = m.keys.size(); }
    }
    {   // só troca o troço por onde passou
        Motion m;
        for (const int t : {0, 50, 100, 150, 200, 400}) put(m, t, {static_cast<float>(t), 0, 1, 0, 1});
        m.keys[0].ease = SpeedUp;
        const Motion was = m;
        const std::vector<Key> v = take(90, 210, 0.f);
        record(m, v, 0.f, 600.f, 3.f);
        CHECK(m.keys[0] == was.keys[0] && m.keys[1] == was.keys[1] && m.keys.back() == was.keys.back() && m.keys[2].at == 90 && m.find(150) != 3);
        CHECK(off(m, v) <= 3.f);
        Motion r = was;
        replace(r, v);
        CHECK(r.keys.size() == v.size() + 3 && off(r, v) == 0.f);
    }
    {   // parado: dois keyframes; um só instante: nada; transparência também conta
        std::vector<Key> v;
        for (int t = 0; t < 100; ++t) v.push_back({t, {5, 5, 1, 0, 1}, Linear});
        Motion m;
        record(m, v, 0.f, 600.f, 3.f);
        CHECK(m.keys.size() == 2);
        Motion none;
        record(none, {v[0]}, 0.f, 600.f, 3.f);
        CHECK(none.empty());
        for (Key& k : v) k.pose.alpha = 0.5f + 0.5f * std::sin(static_cast<float>(k.at) / 12.f);
        record(m, v, 0.f, 600.f, 3.f);
        for (const Key& k : v) CHECK(std::fabs(at(m, static_cast<float>(k.at)).alpha - k.pose.alpha) < 0.02f);
        CHECK(m.keys.size() < 20);
    }
    {   // um gesto de dois minutos, a tremer, não faz esperar
        std::vector<Key> v;
        for (int t = 0; t < 7200; ++t) { Pose p = path(static_cast<float>(t)); p.dx += noise(6.f); v.push_back({t, p, Linear}); }
        const auto t0 = std::chrono::steady_clock::now();
        Motion m;
        record(m, v, 0.f, 600.f, 3.f);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        std::printf("dois minutos: %zu keyframes em %.0f ms\n", m.keys.size(), ms);
        CHECK(ms < 400);
    }
    std::printf(fails ? "%d falhas\n" : "studio_take_test OK\n", fails);
    return fails != 0;
}
