// Os keyframes de uma cena 3D: passam pelo que se marcou, andam sem saltos, e uma volta inteira é mesmo uma volta.
#include <cstdio>
#include "studio_key3d.hpp"
using namespace studio;
using namespace studio::key3d;
#define OK(x) do { if (!(x)) { std::printf("falhou na linha %d: %s\n", __LINE__, #x); return 1; } } while (0)
static bool near(float a, float b, float e = 1e-3f) { return std::fabs(a - b) < e; }
static bool same(Turn a, Turn b, float e = 1e-3f) { return std::fabs(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w) > 1 - e; }
static Place spot(float x, Turn q = {}) { Place p; p.at.x = x; p.turn = q; return p; }
/** Quanto roda ao todo, à volta de Y, somando o que anda de um bocadinho para o outro; [worst]: o maior salto. */
static float swept(const Keys& k, float a, float b, float* worst) {
    float all = 0; *worst = 0;
    Turn was = at(k, a).turn;
    const int n = 2000;
    for (int i = 1; i <= n; ++i) { const Turn q = at(k, a + (b - a) * static_cast<float>(i) / n).turn; const float d = angle(was, q, {0, 1, 0}); all += d; *worst = std::max(*worst, std::fabs(d)); was = q; }
    return all;
}
int main() {
    const Vec y{0, 1, 0};
    Keys k;
    mark(k, 0, spot(0)); mark(k, 24, spot(2)); mark(k, 12, spot(3)); mark(k, 24, spot(4));
    OK(k.size() == 3 && k[1].at == 12 && k[2].place.at.x == 4);
    for (const Key& i : k) OK(at(k, static_cast<float>(i.at)).at.x == i.place.at.x);
    OK(at(k, -5).at.x == 0 && at(k, 99).at.x == 4);
    // suave: sem saltos nem passar do que se marcou
    for (int e = 0; e < motion::kEases; ++e) {
        for (Key& i : k) i.ease = e;
        float was = 0, low = 9, high = -9, jump = 0;
        for (int i = 0; i <= 2400; ++i) { const float v = at(k, static_cast<float>(i) / 100.f).at.x; jump = std::max(jump, std::fabs(v - was)); was = v; low = std::min(low, v); high = std::max(high, v); }
        OK(e == motion::Cut ? jump > 0.9f : jump < 0.05f);
        if (e != motion::Overshoot) OK(low >= -1e-4f && high <= 4.0001f); else OK(high > 4.05f);
    }
    OK(before(k, 11.5f) == 0 && before(k, 12) == 1 && before(k, -1) == -1);
    OK(carry(k, 12, 30) && k.back().at == 30 && !carry(k, 12, 5) && carry(k, 30, 24) && k.size() == 2 && k.back().place.at.x == 3);
    stretch(k, 0.5f);
    OK(k.back().at == 12);

    // uma volta inteira: acaba como começou, e roda 360 graus pelo caminho
    float worst;
    for (const float turns : {1.f, -1.f, 2.5f, 0.4f, -0.9f}) {
        Keys r;
        mark(r, 0, spot(0));
        const float a = turns * kWhole;
        mark(r, 48, spot(0, about(y, a)), y, a);
        OK(near(swept(r, 0, 48, &worst), a, 0.01f) && worst < 0.03f);
        OK(same(at(r, 48).turn, about(y, a)));
        // mais um bocado no mesmo keyframe soma-se
        mark(r, 48, spot(0, about(y, a + 1.f)), y, 1.f);
        OK(near(swept(r, 0, 48, &worst), a + 1.f, 0.01f));
        // um keyframe no meio não muda quanto se roda
        const Place mid = at(r, 20);
        mark(r, 20, mid);
        OK(r.size() == 3 && near(swept(r, 0, 48, &worst), a + 1.f, 0.01f) && worst < 0.05f && same(at(r, 20).turn, mid.turn));
    }
    // noutro eixo as voltas ficam
    { Keys r; mark(r, 0, spot(0)); mark(r, 48, spot(0), y, kWhole); mark(r, 48, spot(0, about({1, 0, 0}, 0.5f)), {1, 0, 0}, 0.5f); OK(r[1].rounds == 1 && same(at(r, 48).turn, about({1, 0, 0}, 0.5f))); }
    // quatro quartos seguidos: roda por igual, sem parar em cada um
    {
        Keys r;
        for (int i = 0; i <= 4; ++i) mark(r, i * 10, spot(0, about(y, 1.5707963f * static_cast<float>(i))));
        float least = 9;
        for (int i = 60; i < 340; ++i) least = std::min(least, angle(at(r, static_cast<float>(i) / 10.f).turn, at(r, static_cast<float>(i + 1) / 10.f).turn, y));
        OK(least > 0.008f && near(swept(r, 0, 40, &worst), kWhole, 0.01f) && worst < 0.01f);
        for (const Key& i : r) OK(same(at(r, static_cast<float>(i.at)).turn, i.place.turn));
    }
    // parado entre dois iguais é parado
    { Keys r; mark(r, 0, spot(0)); mark(r, 10, spot(1, about(y, 1))); mark(r, 20, spot(1, about(y, 1))); mark(r, 30, spot(5, about(y, 2))); for (int i = 10; i <= 20; ++i) OK(at(r, static_cast<float>(i)).at.x == 1 && same(at(r, static_cast<float>(i)).turn, about(y, 1), 1e-6f)); }
    // a câmara: pelo lado mais curto, e sem saltos
    {
        Sights s;
        put(s, Sight{0, {}, 3.0f, 0.2f, 4}); put(s, Sight{10, {1, 0, 0}, -3.0f, 0.4f, 8}); put(s, Sight{20, {1, 0, 0}, -2.0f, 0.4f, 2});
        float was = at(s, 0).turn, all = 0, jump = 0;
        for (int i = 1; i <= 200; ++i) { const float v = at(s, static_cast<float>(i) / 10.f).turn, d = std::remainder(v - was, kWhole); all += d; jump = std::max(jump, std::fabs(d)); was = v; }
        OK(near(all, kWhole - 6.f + 1.f, 0.01f) && jump < 0.03f && near(at(s, 10).far, 8, 0.01f) && near(at(s, 20).turn, -2.f));
    }
    std::printf("studio_key3d_test OK\n");
}
