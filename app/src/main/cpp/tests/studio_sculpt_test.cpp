// O barro: refazer a malha, os pincéis, a simetria, a máscara, desfazer, e o tempo que custa.
#include <chrono>
#include <cstdio>
#include <cstdlib>

#include "studio_remesh.hpp"
#include "studio_sculpt.hpp"

using namespace studio;
using namespace studio::sculpt;
#define OK(c) do { if (!(c)) { std::printf("FALHOU linha %d: %s\n", __LINE__, #c); std::exit(1); } } while (0)

static double now() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static float bulk(const Clay& c, const Mesh& m) { Mesh q = m; q.at = c.out(); return solid::volume(q); }
/** Um traço de [a] a [b] visto de cima (de +z para -z). */
static void stroke(Clay& c, const Tip& t, Vec a, Vec b) {
    const Vec to{0, 0, -1};
    Hit h;
    OK(c.ray(a, to, &h));
    c.begin(t, h);
    if (hauls(t.brush)) { for (int i = 0; i < 10; ++i) c.haul((b - a) * 0.1f); return; }
    const int n = std::max(1, static_cast<int>(solid::length(b - a) / (t.radius * kEvery)));
    for (int i = 0; i <= n; ++i) if (c.ray(a + (b - a) * (static_cast<float>(i) / static_cast<float>(n)), to, &h)) c.dab(h);
}
static float far(const Clay& c) { float r = 0; for (const Vec& p : c.at()) r = std::max(r, solid::length(p)); return r; }
static float rough(const Clay& c) { float a = 0; for (const Vec& p : c.at()) { const float d = solid::length(p) - 0.5f; a += d * d; } return a; }

int main() {
    // ---------- refazer a malha ----------
    for (const Mesh& m : {solid::cube(), solid::ball(48, 24), solid::torus(), solid::cone(), solid::cylinder()}) for (const float cell : {0.05f, 0.021f}) {
        const Mesh r = solid::remeshed(m, cell);
        OK(solid::sound(r) && solid::closed(r));
        OK(std::fabs(solid::volume(r) - solid::volume(m)) < solid::volume(m) * 0.06f);
        for (const solid::Face& f : r.faces) OK(f.v.size() == 4);
    }
    {
        Mesh two = solid::cube();
        const Mesh b = solid::ball(48, 24);
        const int k = static_cast<int>(two.at.size());
        for (Vec p : b.at) two.at.push_back(p + Vec{0.5f, 0.45f, 0});
        for (solid::Face f : b.faces) { for (int& i : f.v) i += k; f.paint = 1; two.faces.push_back(f); }
        const Mesh r = solid::remeshed(two, 0.03f);
        OK(solid::closed(r) && solid::volume(r) < solid::volume(two) - 0.1f);  // o que estava metido uma na outra conta uma vez
        size_t of[2] = {};
        for (const solid::Face& f : r.faces) { OK(f.paint == 0 || f.paint == 1); ++of[f.paint]; }
        OK(of[0] > 500 && of[1] > 200);
        OK(solid::remeshed(solid::plane(), 0.05f).faces.empty() && solid::remeshed(two, 0.0001f).faces.empty() && solid::remeshed({}, 0.1f).faces.empty());
        const Mesh flat = solid::smoothed(solid::smoothed(solid::plane(), true), true);
        OK(flat.faces.size() == 16 && solid::sound(flat) && std::fabs(flat.p(0).x + 0.5f) < 1e-6f);
        const size_t many = solid::remeshed(solid::cube(), solid::cellFor(solid::cube(), 20000)).faces.size();
        OK(many > 17000 && many < 23000);
    }
    // ---------- o que parecia redondo fica redondo, e as esquinas ficam vivas ----------
    {
        const Mesh b = solid::rounded(solid::rounded(solid::ball(24, 12)));
        for (const Vec& p : b.at) OK(std::fabs(solid::length(p) - 0.5f) < 0.003f);
        OK(solid::closed(b) && std::fabs(solid::volume(solid::rounded(solid::cube())) - 1.f) < 1e-5f);
        const Mesh c = solid::rounded(solid::rounded(solid::cylinder(12)));
        OK(solid::closed(c) && std::fabs(solid::volume(c) - 0.7854f) < 0.008f);
        for (const Vec& p : c.at) OK(std::fabs(p.y) <= 0.5001f && std::hypot(p.x, p.z) < 0.503f);
    }
    // ---------- copiar uma peça não copia as faces ----------
    {
        Mesh a = solid::cube(), b = a;
        OK(b.faces.same(a.faces) && b.faces[0] == static_cast<const Mesh&>(a).faces[0]);
        b.faces[0].paint = 3;
        OK(!b.faces.same(a.faces) && static_cast<const Mesh&>(a).faces[0].paint == 0);
    }
    const Mesh ball = solid::remeshed(solid::ball(64, 32), 0.018f);
    const float full = solid::volume(ball);
    const auto fresh = [&] { return Clay(ball, {1, 1, 1}); };
    // ---------- ida e volta, e a linha de vista ----------
    {
        Clay c = fresh();
        const std::vector<Vec> o = c.out();
        for (size_t i = 0; i < o.size(); ++i) OK(solid::length(o[i] - ball.at[i]) < 1e-6f);
        Hit h;
        OK(c.ray({0, 0, 3}, {0, 0, -1}, &h) && std::fabs(h.at.z - 0.5f) < 0.01f && h.normal.z > 0.98f && !c.ray({0.7f, 0, 3}, {0, 0, -1}, &h));
        for (size_t i = 0; i < c.points(); ++i) OK(world::dot(c.normals()[i], solid::way(c.at()[i])) > 0.95f);
        OK(c.live().index.size() == c.triangles() * 3 && c.live().runs.size() == 1);
        Clay wide(ball, {-2, 1, 1});  // esticada e ao espelho: a luz continua para fora
        for (size_t i = 0; i < wide.points(); i += 7) OK(world::dot(wide.normals()[i], wide.at()[i]) > 0);
        OK(solid::length(wide.out()[5] - ball.at[5]) < 1e-6f);
    }
    // ---------- cada pincel faz o que diz ----------
    const auto after = [&](Brush b, bool invert, float force = 0.6f) { Clay c = fresh(); Tip t; t.brush = b; t.invert = invert; t.radius = 0.16f; t.force = force; stroke(c, t, {-0.2f, 0, 2}, {0.2f, 0, 2}); OK(c.changed()); for (const Vec& p : c.at()) OK(std::isfinite(p.x + p.y + p.z)); return c; };
    for (const Brush b : {Brush::Clay, Brush::Draw, Brush::Inflate}) {
        OK(bulk(after(b, false), ball) > full * 1.002f && bulk(after(b, true), ball) < full * 0.998f);
        OK(bulk(after(b, false, 0.9f), ball) > bulk(after(b, false, 0.3f), ball));
    }
    OK(bulk(after(Brush::Crease, false), ball) < full && bulk(after(Brush::Crease, true), ball) > full);
    OK(bulk(after(Brush::Flatten, false), ball) < full);
    {
        // beliscar junta os pontos no meio do pincel
        const auto close = [](const Clay& c) { int n = 0; for (const Vec& p : c.at()) n += p.z > 0 && std::hypot(p.x, p.y) < 0.05f; return n; };
        Clay c = fresh();
        Tip t; t.brush = Brush::Pinch; t.radius = 0.2f; t.force = 0.8f;
        const int was = close(c);
        Hit h;
        for (int i = 0; i < 12; ++i) { OK(c.ray({0, 0, 2}, {0, 0, -1}, &h)); if (!i) c.begin(t, h); c.dab(h); }
        OK(close(c) > was);
    }
    {
        Clay c = after(Brush::Draw, false, 0.9f);
        const float was = rough(c);
        Tip t; t.brush = Brush::Smooth; t.radius = 0.25f; t.force = 1.f;
        for (int i = 0; i < 6; ++i) stroke(c, t, {-0.25f, 0, 2}, {0.25f, 0, 2});
        OK(rough(c) < was * 0.7f);
    }
    for (const Brush b : {Brush::Grab, Brush::Pull}) {
        Clay c = fresh();
        Tip t; t.brush = b; t.radius = 0.2f;
        stroke(c, t, {0, 0.3f, 2}, {0, 0.9f, 2});
        OK(far(c) > 0.8f);
        size_t still = 0;
        for (size_t i = 0; i < c.points(); ++i) still += c.at()[i].z < -0.1f && std::fabs(solid::length(c.at()[i]) - 0.5f) < 0.01f;
        OK(still > c.points() / 4);  // o outro lado não mexeu
    }
    // agarrar e voltar ao sítio deixa tudo como estava
    {
        Clay c = fresh();
        Tip t; t.brush = Brush::Grab; t.radius = 0.3f;
        Hit h;
        OK(c.ray({0, 0, 2}, {0, 0, -1}, &h));
        c.begin(t, h);
        c.haul({0.3f, 0.1f, 0}); c.haul({-0.3f, -0.1f, 0});
        const std::vector<Vec> o = c.out();
        for (size_t i = 0; i < o.size(); ++i) OK(solid::length(o[i] - ball.at[i]) < 1e-5f);
    }
    // ---------- a simetria ----------
    for (const Brush b : {Brush::Clay, Brush::Draw, Brush::Grab, Brush::Pull, Brush::Mask}) {
        Clay c = fresh();
        Tip t; t.brush = b; t.radius = 0.12f; t.mirror = 1; t.force = 0.7f;
        stroke(c, t, {0.2f, -0.1f, 2}, {0.32f, 0.2f, 2});
        double l = 0, r = 0;
        for (size_t i = 0; i < c.points(); ++i) { const double k = std::fabs(solid::length(c.at()[i]) - 0.5) + c.masked(i); if (c.at()[i].x < 0) l += k; else r += k; }
        OK(l > 0.05 && std::fabs(l - r) < 0.06 * (l + r));
        // mesmo ao meio, a simetria não dobra a força
        Clay one = fresh(), two = fresh();
        t.mirror = 0; stroke(one, t, {0, -0.1f, 2}, {0, 0.2f, 2});
        t.mirror = 1; stroke(two, t, {0, -0.1f, 2}, {0, 0.2f, 2});
        if (b != Brush::Mask) OK(std::fabs(bulk(one, ball) - bulk(two, ball)) < full * 0.01f);
    }
    // ---------- a máscara protege, e volta a sair igual ----------
    {
        Clay c = fresh();
        c.mask(1.f);
        Tip t; t.brush = Brush::Draw;
        stroke(c, t, {-0.2f, 0, 2}, {0.2f, 0, 2});
        const std::vector<Vec> o = c.out();
        for (size_t i = 0; i < o.size(); ++i) OK(solid::length(o[i] - ball.at[i]) < 1e-6f);
        c.turnMask();
        OK(!c.anyMask());
        t.brush = Brush::Mask;
        stroke(c, t, {-0.2f, 0, 2}, {0.2f, 0, 2});
        OK(c.anyMask());
        const std::vector<uint8_t> m = c.maskOut();
        Clay again(ball, {1, 1, 1}, m);
        OK(again.maskOut() == m);
        t.invert = true; t.force = 1.f;
        for (int i = 0; i < 4; ++i) stroke(c, t, {-0.3f, 0, 2}, {0.3f, 0, 2});
        float left = 0; for (size_t i = 0; i < c.points(); ++i) if (std::hypot(c.at()[i].x, c.at()[i].y) < 0.1f && c.at()[i].z > 0) left = std::max(left, c.masked(i));
        OK(left < 0.05f);
        c.put(ball, m);
        OK(c.maskOut() == m);
    }
    // ---------- só refaz à volta, mas fica como se refizesse tudo ----------
    {
        Clay c = fresh();
        Tip t; t.brush = Brush::Pull; t.radius = 0.2f;
        stroke(c, t, {0, 0.3f, 2}, {0.2f, 0.9f, 2});
        t.brush = Brush::Clay; stroke(c, t, {-0.2f, 0, 2}, {0.2f, 0.1f, 2});
        Mesh m = ball; m.at = c.out();
        Clay all(m, {1, 1, 1});
        std::vector<Vec> a(c.points()), b(c.points());
        Mesh n = ball;
        Clay same = c;
        same.put(m, {});
        for (size_t i = 0; i < c.points(); ++i) OK(solid::length(same.normals()[i] - c.normals()[i]) < 1e-3f);
        for (int i = 0; i < 400; ++i) {
            const Vec from{std::sin(static_cast<float>(i)) * 0.6f, std::cos(static_cast<float>(i) * 1.7f), 3};
            Hit p, q;
            const bool x = c.ray(from, {0, 0, -1}, &p), y = all.ray(from, {0, 0, -1}, &q);
            OK(x == y && (!x || std::fabs(p.far - q.far) < 1e-4f));
        }
    }
    // ---------- o tempo ----------
    {
        double t0 = now();
        const Mesh big = solid::remeshed(solid::cube(), solid::cellFor(solid::cube(), 100000));
        const double made = now() - t0;
        t0 = now();
        Clay c(big, {1, 1, 1});
        const double ready = now() - t0;
        Tip t; t.radius = 0.12f;
        Hit h;
        OK(c.ray({-0.3f, 0, 2}, {0, 0, -1}, &h));
        c.begin(t, h);
        t0 = now();
        int n = 0;
        for (float x = -0.3f; x < 0.3f; x += t.radius * kEvery) { c.ray({x, 0.1f, 2}, {0, 0, -1}, &h); c.dab(h); ++n; }
        const double each = (now() - t0) / n;
        std::printf("%zu pontos: refazer %.0f ms, preparar %.0f ms, cada toque %.2f ms\n", c.points(), made, ready, each);
        OK(made < 1500 && ready < 1500 && each < 12);
    }
    // ---------- os pincéis com relevo ----------
    {
        const Mesh ball = solid::remeshed(solid::ball(64, 32), solid::cellFor(solid::ball(64, 32), 24000));
        double worst = 0;
        for (int b = 0; b < kBrushes; ++b) {
            const Brush who = static_cast<Brush>(b);
            OK(b >= kFamilyAt[familyOf(who)] && b < kFamilyAt[familyOf(who) + 1] && (!fine(who) || embosses(who)));
            if (!embosses(who)) continue;
            const auto pic = relief::swatch(who, 80, 50);
            int lo = 255, hi = 0; for (size_t i = 0; i < pic.size(); i += 4) { lo = std::min<int>(lo, pic[i]); hi = std::max<int>(hi, pic[i]); }
            OK(hi - lo > 40);  // a amostra mostra alguma coisa
            Tip t; t.brush = who; t.radius = 0.2f;
            Clay c(ball, {1, 1, 1});
            const double t0 = now(); stroke(c, t, {-0.25f, 0, 2}, {0.25f, 0.05f, 2}); worst = std::max(worst, now() - t0);
            const std::vector<Vec> once = c.out();
            size_t moved = 0;
            for (size_t i = 0; i < once.size(); ++i) { const float d = solid::length(once[i] - ball.at[i]); OK(std::isfinite(d) && d < 0.35f); moved += d > 0.001f; if (ball.at[i].z < -0.1f) OK(d == 0); }
            OK(c.changed() && moved > 60);
            // com simetria, os dois lados ficam iguais
            if (who == Brush::Rock || who == Brush::Rope) {
                t.mirror = 1; Clay m(ball, {1, 1, 1}); stroke(m, t, {0.2f, -0.2f, 2}, {0.3f, 0.2f, 2});
                float left = 0, right = 0; const auto o = m.out();
                for (size_t i = 0; i < o.size(); ++i) (ball.at[i].x < 0 ? left : right) += solid::length(o[i] - ball.at[i]);
                OK(right > 0.1f && std::fabs(left - right) < right * 0.12f);
            }
        }
        // parar o dedo no mesmo sítio não empilha
        Tip t; t.brush = Brush::Rock; t.radius = 0.2f;
        Clay c(ball, {1, 1, 1}); Hit h; OK(c.ray({0, 0, 2}, {0, 0, -1}, &h)); c.begin(t, h); c.dab(h); const auto a = c.out(); for (int i = 0; i < 20; ++i) c.dab(h);
        const auto z = c.out(); for (size_t i = 0; i < a.size(); ++i) OK(solid::length(a[i] - z[i]) < 0.004f);
        // a máscara protege
        c.mask(1.f); t.brush = Brush::Rope; const auto was = c.out(); stroke(c, t, {-0.2f, 0, 2}, {0.2f, 0, 2}); const auto is = c.out(); for (size_t i = 0; i < was.size(); ++i) OK(solid::length(was[i] - is[i]) < 1e-6f);
        std::printf("o traço com relevo mais caro: %.1f ms\n", worst);
    }
    std::printf("studio_sculpt_test OK\n");
    return 0;
}
