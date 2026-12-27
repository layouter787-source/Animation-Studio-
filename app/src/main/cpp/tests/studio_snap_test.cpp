// Desenhar e segurar: formas feitas à mão (com tremor) viram a forma certa; rabiscos e letras ficam como estão.
#include "../studio_snap.hpp"

#include <cstdio>
#include <functional>
using namespace studio;
using snap::V;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

static std::vector<V> hand(const std::function<V(float)>& f, float shake, int n = 90) {
    std::vector<V> p;
    for (int i = 0; i < n; ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(n - 1), s = static_cast<float>(i);
        p.push_back(f(u) + V{shake * std::sin(s * 0.31f + 1.f), shake * std::sin(s * 0.23f + 2.f)});
    }
    for (int i = 0; i < 12; ++i) p.push_back(p.back());  // a mão parada
    return p;
}
static std::vector<V> poly(const std::vector<V>& q, float shake) {
    return hand([&](float u) { const float s = u * static_cast<float>(q.size() - 1); const size_t k = std::min(q.size() - 2, static_cast<size_t>(s)); return q[k] + (q[k + 1] - q[k]) * (s - static_cast<float>(k)); }, shake);
}

int main() {
    // reta torta: vira reta entre as pontas; quase na horizontal, fica certa
    snap::Shape s = snap::recognize(hand([](float u) { return V{100 + 300 * u, 50 + 200 * u}; }, 4.f));
    CHECK(s.kind == snap::LINE && !s.closed());
    for (const V& p : s.outline) CHECK(snap::detail::toSegment(p, s.outline.front(), s.outline.back()) < 0.01f);
    s = snap::recognize(hand([](float u) { return V{100 + 300 * u, 50 + 6 * u}; }, 2.f));
    CHECK(s.kind == snap::LINE && s.outline.front().y == s.outline.back().y);
    // puxar o fim leva a ponta ao dedo e deixa o princípio
    const std::vector<V> far = snap::pulled(s, s.outline.back(), {250.f, 400.f});
    CHECK(snap::len(far.back() - V{250.f, 400.f}) < 0.05f && snap::len(far.front() - s.outline.front()) < 0.01f);

    s = snap::recognize(hand([](float u) { return V{200 + 150 * std::cos(2.4f * u), 200 + 150 * std::sin(2.4f * u)}; }, 3.f));
    CHECK(s.kind == snap::ARC);

    // círculos nos dois sentidos, elipse inclinada, a acabar um pouco antes ou depois do princípio
    for (const float way : {6.0f, 6.28f, 6.6f, -6.1f}) {
        s = snap::recognize(hand([&](float u) { return V{300 + 120 * std::cos(1 + way * u), 250 + 114 * std::sin(1 + way * u)}; }, 4.f));
        CHECK(s.kind == snap::CIRCLE);
        float r0 = 1e9f, r1 = 0;
        for (const V& p : s.outline) { r0 = std::min(r0, snap::len(p - s.pivot)); r1 = std::max(r1, snap::len(p - s.pivot)); }
        CHECK(r1 - r0 < 0.1f && std::fabs(r0 - 117.f) < 6.f && snap::len(s.pivot - V{300, 250}) < 8.f);
        CHECK(snap::len(s.outline[0] - V{300 + 120 * std::cos(1.f), 250 + 114 * std::sin(1.f)}) < 14.f);  // começa onde a mão começou
        const V a = s.outline[0] - s.pivot, b = s.outline[5] - s.pivot;
        CHECK((snap::cross(a, b) > 0) == (way > 0));
    }
    s = snap::recognize(hand([](float u) { const float t = 6.2f * u, x = 160 * std::cos(t), y = 70 * std::sin(t); return V{300 + 0.9f * x - 0.436f * y, 250 + 0.436f * x + 0.9f * y}; }, 3.f));
    CHECK(s.kind == snap::ELLIPSE);

    s = snap::recognize(poly({{100, 100}, {400, 112}, {396, 300}, {104, 296}, {101, 106}}, 3.f));
    CHECK(s.kind == snap::RECT);
    int straight = 0;
    for (size_t i = 1; i < s.outline.size(); ++i) { const V d = s.outline[i] - s.outline[i - 1]; straight += std::fabs(d.x) < 0.01f || std::fabs(d.y) < 0.01f; }
    CHECK(straight == static_cast<int>(s.outline.size()) - 1);  // quase direito: fica direito
    s = snap::recognize(poly({{200, 100}, {330, 230}, {200, 360}, {70, 230}, {198, 104}}, 2.f));
    CHECK(s.kind == snap::RECT);  // um losango de cantos retos é um quadrado rodado
    s = snap::recognize(poly({{250, 80}, {420, 330}, {90, 320}, {246, 86}}, 3.f));
    CHECK(s.kind == snap::TRIANGLE && s.closed());
    s = snap::recognize(poly({{100, 100}, {420, 100}, {330, 300}, {180, 300}, {102, 104}}, 3.f));
    CHECK(s.kind == snap::QUAD);

    // o que não é forma nenhuma fica como a mão fez
    CHECK(snap::recognize(hand([](float u) { return V{100 + 300 * u, 200 + 60 * std::sin(6.28f * u)}; }, 0.f)).kind == snap::NONE);  // onda
    CHECK(snap::recognize(hand([](float u) { return V{200 + 80 * std::sin(12 * u), 200 + 80 * std::sin(18 * u + 1)}; }, 0.f)).kind == snap::NONE);  // rabisco
    CHECK(snap::recognize(hand([](float u) { return V{200 + 120 * u * std::cos(14 * u), 200 + 120 * u * std::sin(14 * u)}; }, 0.f)).kind == snap::NONE);  // espiral
    CHECK(snap::recognize(poly({{100, 100}, {100, 300}, {250, 300}}, 1.f)).kind == snap::NONE);  // um L
    CHECK(snap::recognize({{1, 1}, {1, 1}, {1, 1}, {1, 1}}).kind == snap::NONE && snap::recognize({}).kind == snap::NONE);
    if (!fails) std::printf("studio_snap_test OK\n");
    return fails ? 1 : 0;
}
