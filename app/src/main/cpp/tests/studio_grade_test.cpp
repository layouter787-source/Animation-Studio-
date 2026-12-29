// A cor de um pedaço do filme: os filtros, os ajustes, o desfocado, a vinheta e o grão, e o que se grava deles.
#include <cstdio>
#include <random>
#include <string>
#include "../studio_scene.hpp"
using namespace studio;
using namespace studio::grade;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { if (fails < 20) std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

static float grey(const Grade& g, float v) { float c[3] = {v, v, v}; Colours{g}(c); return luma(c); }
static Grade with(Knob k, int v) { Grade g; g.v[k] = v; return g; }

int main() {
    CHECK(Grade{}.still() && kLookCount > 12);
    for (int k = 0; k < kKnobs; ++k) CHECK(!with(static_cast<Knob>(k), 40).still());
    {   // sem nada não muda nada, nem um bocadinho
        float c[3] = {.2f, .5f, .9f}; Colours{Grade{}}(c);
        CHECK(c[0] == .2f && c[1] == .5f && c[2] == .9f);
    }
    for (int k = 0; k <= Fade; ++k) for (const int v : {-100, -60, 60, 100}) {  // nunca sai do sítio nem vira ao contrário: o mais claro continua mais claro
        if (v < 0 && oneWay(k)) continue;
        float last = -1.f;
        for (int i = 0; i <= 100; ++i) { const float y = grey(with(static_cast<Knob>(k), v), static_cast<float>(i) / 100.f); CHECK(y >= 0.f && y <= 1.0001f && y >= last - 0.004f); last = y; }
    }
    for (int l = 1; l < kLookCount; ++l) {
        Grade g; g.look = l;
        float last = -1.f;
        for (int i = 0; i <= 100; ++i) { const float y = grey(g, static_cast<float>(i) / 100.f); if (y < last - 0.012f) { std::printf("%s desce em %d\n", kLooks[l].name, i); ++fails; } last = y; }
        g.strength = 0; CHECK(g.still());
        for (int m = 1; m < l; ++m) CHECK(std::string(kLooks[l].name) != kLooks[m].name);
    }
    CHECK(grey(with(Light, 60), .4f) > .5f && grey(with(Light, -60), .4f) < .3f && grey(with(Light, 100), 1.f) > .99f && grey(with(Light, 100), 0.f) < .01f);
    CHECK(grey(with(Contrast, 80), .8f) > .85f && grey(with(Contrast, 80), .2f) < .15f && grey(with(Contrast, -80), .9f) < .75f);
    CHECK(grey(with(Low, 100), .15f) > .25f && std::abs(grey(with(Low, 100), .95f) - .95f) < .01f && std::abs(grey(with(High, -100), .1f) - .1f) < .01f && grey(with(High, -100), .95f) < .7f);
    CHECK(grey(with(Fade, 100), 0.f) > .15f);
    {
        float c[3] = {.9f, .3f, .2f}; Colours{with(Colour, -100)}(c); CHECK(std::abs(c[0] - c[1]) < 1e-4f && std::abs(c[1] - c[2]) < 1e-4f);
        float w[3] = {.5f, .5f, .5f}; Colours{with(Warm, 80)}(w); CHECK(w[0] > w[1] && w[1] > w[2]);
        float t[3] = {.5f, .5f, .5f}; Colours{with(Tint, 80)}(t); CHECK(t[0] > t[1] && t[2] > t[1]);
    }
    {   // a força anda do original ao filtro
        Grade g; g.look = 5; float full[3] = {.7f, .4f, .2f}, half[3] = {.7f, .4f, .2f}; Colours{g}(full); g.strength = 50; Colours{g}(half);
        CHECK(std::abs(half[0] - (.7f + full[0]) * .5f) < 1e-4f);
    }
    {   // uma imagem: a transparência fica, a beira escurece, o grão não muda a média, o desfocado não escurece a borda
        const int W = 120, H = 80;
        Where at; at.w = at.iw = W; at.h = at.ih = H;
        const std::vector<float> flat(static_cast<size_t>(W * H * 4), .5f);  // meio transparente, branco
        const auto px = [&](const std::vector<float>& v, int x, int y, int c) { return v[static_cast<size_t>((y * W + x) * 4 + c)]; };
        for (int l = 1; l < kLookCount; ++l) { Grade g; g.look = l; auto v = flat; apply(g, at, v, 0, 0, W, H); bool ok = true; for (size_t i = 0; i < v.size(); i += 4) ok = ok && std::abs(v[i + 3] - .5f) < 1e-3f && v[i] <= v[i + 3] + 1e-4f && v[i + 1] <= v[i + 3] + 1e-4f; CHECK(ok); }
        auto v = flat; apply(with(Edge, 100), at, v, 0, 0, W, H);
        CHECK(px(v, 60, 40, 0) > .49f && px(v, 1, 1, 0) < .1f && px(v, 1, 1, 3) == .5f);
        v = flat; for (float& f : v) f *= 1.f; for (size_t i = 0; i < v.size(); i += 4) { v[i] = v[i + 1] = v[i + 2] = .25f; }
        auto n = v; apply(with(Grain, 100), at, n, 0, 0, W, H);
        double sum = 0, off = 0; for (size_t i = 0; i < n.size(); i += 4) { sum += n[i]; off += std::abs(n[i] - .25f); }
        CHECK(std::abs(sum / (W * H) - .25) < .01 && off / (W * H) > .02);
        auto other = v; at.seed = 1; apply(with(Grain, 100), at, other, 0, 0, W, H); CHECK(other != n);
        auto b = v; apply(with(Sharp, -100), at, b, 0, 0, W, H); CHECK(std::abs(px(b, 0, 0, 0) - .25f) < 1e-3f && std::abs(px(b, 119, 79, 3) - .5f) < 1e-3f);
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) for (int c = 0; c < 4; ++c) v[static_cast<size_t>((y * W + x) * 4 + c)] = c == 3 ? 1.f : x < 60 ? .2f : .8f;
        b = v; apply(with(Sharp, -60), at, b, 0, 0, W, H); CHECK(px(b, 58, 40, 0) > .3f && px(b, 61, 40, 0) < .7f && std::abs(px(b, 5, 40, 0) - .2f) < .01f);
        b = v; apply(with(Sharp, 100), at, b, 0, 0, W, H); CHECK(px(b, 59, 40, 0) < .19f && px(b, 60, 40, 0) > .81f && std::abs(px(b, 5, 40, 0) - .2f) < .001f);
    }
    {   // o que se grava volta igual; sem cor, o filme grava-se como dantes; e lixo não rebenta
        using namespace film;
        Film f; f.lanes.resize(1);
        for (int i = 0; i < 3; ++i) { Piece p; p.id = i + 1; p.kind = Picture; p.source = 7; p.start = i * kRate; p.length = kRate; insert(f, 0, p); }
        const auto old = encode(f); CHECK(old[0] < 9);
        Grade g; g.look = 5; g.strength = 70; g.v[Light] = -30; g.v[Grain] = 80;
        for (const int back : {-1, 0x123456}) {
            f.back = back;
            pieceOf(f, 2)->grade = g;
            const auto bytes = encode(f); Film r;
            CHECK(decode(bytes, &r) && r.back == back && pieceOf(r, 2)->grade == g && pieceOf(r, 1)->grade.still() && encode(r) == bytes);
            std::mt19937 rng(5);
            for (int i = 0; i < 3000; ++i) { auto bad = bytes; for (int k = 0; k < 3; ++k) bad[rng() % bad.size()] = static_cast<uint8_t>(rng()); if (i % 3 == 0) bad.resize(rng() % bad.size()); Film q; if (decode(bad, &q)) for (const Lane& l : q.lanes) for (const Piece& p : l.pieces) CHECK(p.grade == tidy(p.grade)); }
            pieceOf(f, 2)->grade = {};
        }
        f.back = -1; CHECK(encode(f) == old);
        // cortar deixa a cor nos dois bocados, e o grão muda com o tempo
        pieceOf(f, 2)->grade = g;
        CHECK(split(f, 2, kRate + kRate / 2, 9));
        int n = 0; for (const Piece& p : f.lanes[0].pieces) n += p.grade == g; CHECK(n == 2);
    }
    std::printf(fails ? "%d falhas\n" : "studio_grade_test OK\n", fails);
    return fails ? 1 : 0;
}
