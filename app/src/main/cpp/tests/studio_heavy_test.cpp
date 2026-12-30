// Peças com muitas faces (uma argola partida e chanfrada): as ferramentas não param a app, não passam do que um telemóvel aguenta, e largar a peça a meio
// de uma ferramenta não a fecha. Os tempos têm muita folga: apanham contas que crescem com o quadrado das faces, não uma máquina lenta.
#include <chrono>
#include <cstdio>
#include <random>
#include <string>
#include "studio_workshop.hpp"
using namespace studio;
using namespace studio::ui::workshop;
#define OK(x) do { if (!(x)) { std::printf("falhou na linha %d: %s\n", __LINE__, #x); return 1; } } while (0)
namespace {
double now() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
struct Hand {
    Workshop& w;
    int64_t t = 1000;
    void tap(float x, float y) { w.touch(app::Down, 0, x, y, t += 400); w.touch(app::Up, 0, x, y, t += 30); }
    bool key(Act a, int i = 0) {
        for (int n = 0; n < 4; ++n) {
            const auto z = w.wayTo(a, i);
            if (z.box.w <= 0) return false;
            tap(z.box.x + z.box.w * 0.5f, z.box.y + z.box.h * 0.5f);
            if (z.act == a && z.i == i) return true;
        }
        return false;
    }
};
std::set<int> every(const Mesh& m) { std::set<int> s; for (size_t k = 0; k < m.faces.size(); ++k) s.insert(s.end(), static_cast<int>(k)); return s; }
std::set<Edge> lines(const Mesh& m) { std::set<Edge> s; for (const auto& e : solid::Web(m).sides) s.insert(e.first); return s; }
}  // namespace

int main() {
    // em linha: o mesmo que uma a uma, e sem refazer as contas da peça por cada aresta
    Mesh ring = solid::torus(32, 12);
    {
        const std::set<Edge> all = lines(ring), some{*all.begin(), *std::next(all.begin(), 100), *std::next(all.begin(), 301)};
        std::set<Edge> one;
        for (const Edge& e : some) { const auto l = solid::loopOf(ring, e); one.insert(l.begin(), l.end()); }
        OK(solid::loopsOf(ring, some) == one && one.size() > some.size());
        Mesh big = ring;
        for (int i = 0; i < 3; ++i) solid::divide(big, every(big));
        OK(big.faces.size() == 24576);
        const std::set<Edge> on = lines(big);
        const double t = now();
        OK(solid::loopsOf(big, on) == on);
        OK(now() - t < 3000);  // aresta a aresta eram minutos
    }
    // uma face com muitos cantos
    {
        Mesh m;
        solid::Face f;
        constexpr int n = 1500;
        for (int i = 0; i < n; ++i) { const float a = 6.2831853f * static_cast<float>(i) / n, r = 1.f + 0.3f * std::sin(9.f * a); f.v.push_back(m.add({r * std::cos(a), r * std::sin(a), 0})); }
        std::vector<std::array<int, 3>> tri;
        const double t = now();
        solid::triangles(m, f, &tri);
        OK(now() - t < 3000 && tri.size() == n - 2);
        float area = 0, whole = 0;
        for (const auto& k : tri) { const float s = cross(m.p(k[1]) - m.p(k[0]), m.p(k[2]) - m.p(k[0])).z * 0.5f; area += std::fabs(s); whole += s; }
        OK(std::fabs(area - whole) < 1e-3f);  // nenhum triângulo ao contrário nem por cima de outro
    }
    // alisar enquanto se arrasta: as contas guardadas dão exatamente o mesmo
    {
        maker::Thing t;
        t.mesh = std::make_shared<const Mesh>(ring);
        t.soft = 2;
        maker::Steps steps;
        OK(maker::shown(t, &steps).at.size() == maker::shown(t).at.size() && steps.size() == 2);
        const auto had = steps[0];
        Mesh moved = ring;
        for (int i = 0; i < 40; ++i) moved.p(i).y += 0.1f;
        t.mesh = std::make_shared<const Mesh>(moved);
        const Mesh a = maker::shown(t, &steps), b = maker::shown(t);
        OK(steps[0] == had && a.faces.size() == b.faces.size());
        for (size_t i = 0; i < a.at.size(); ++i) OK(solid::length(a.at[i] - b.at[i]) == 0.f);
        for (size_t i = 0; i < a.faces.size(); ++i) OK(a.faces.all()[i].v == b.faces.all()[i].v);
        solid::divide(moved, {0});
        t.mesh = std::make_shared<const Mesh>(moved);
        OK(maker::shown(t, &steps).at.size() == maker::shown(t).at.size() && steps[0] != had);
        t.soft = 8;
        OK(maker::shown(t).faces.size() <= maker::kSleekest && maker::softest(t) >= 3);
    }
    // o chanfro cabe na conta que se faz antes
    for (const int n : {1, 2, 4}) { Mesh m = ring; std::set<int> made; const auto d = solid::bevel(m, lines(ring), &made, n); OK(d.ok() && m.faces.size() <= solid::kRoom); }
    OK(solid::bevelFit(ring, lines(ring), 12) >= 8);

    const float density = 2.f;
    const font::Font font;
    const auto start = [&](Workshop& w, Hand& h, int mode) { w.layout(1640, 720); w.open({}, {}); return h.key(Act::Add) && h.key(Act::Shape, 4) && (!mode || h.key(Act::Mode, mode)); };
    // por mais que se carregue em Dividir e em Chanfrar, a peça não passa do que cabe
    {
        Workshop w(density, font);
        Hand h{w};
        OK(start(w, h, 3));
        const auto faces = [&] { return w.bench().scene().things[0].mesh->faces.size(); };
        for (int i = 0; i < 8; ++i) { if (w.picked().sides.empty()) h.key(Act::All); h.key(Act::Divide); w.sight(); }
        OK(faces() == 24576);
        if (w.picked().sides.size() != faces()) { h.key(Act::All); if (w.picked().sides.empty()) h.key(Act::All); }
        h.key(Act::Bevel);
        OK(faces() <= solid::kRoom && w.panel() == Open::None);
        // de longe só se veem as linhas escolhidas; de perto voltam todas
        h.key(Act::All);
        OK(w.picked().sides.empty());
        w.sight();
        const size_t few = w.sight().body->lines.size();
        OK(few < 1000);
    }
    // uma ferramenta a meio e toca-se no vazio: fica feita, e os botões dela já não estão lá
    {
        Workshop w(density, font);
        Hand h{w};
        OK(start(w, h, 0) && h.key(Act::Twist) && w.panel() == Open::Work);
        const size_t faces = w.bench().scene().things[0].mesh->faces.size();
        h.tap(1500, 600);
        OK(w.panel() == Open::None && w.chosen().empty() && !w.bench().holding());
        OK(w.wayTo(Act::Way).box.w <= 0 && w.wayTo(Act::More).box.w <= 0);
        OK(w.bench().scene().things[0].mesh->faces.size() == faces);
    }
    // gestos ao acaso: nada se estraga, nada pára
    const Act acts[] = {Act::Extrude, Act::Inset, Act::Bevel, Act::Cut, Act::Loop, Act::Divide, Act::Join, Act::Fill, Act::Bridge, Act::Melt, Act::Apart, Act::Trash, Act::All, Act::Flip, Act::Chain, Act::Around,
                        Act::Twist, Act::Curl, Act::Taper, Act::Shell, Act::Puff, Act::More, Act::Less, Act::Done, Act::Mode, Act::Many, Act::Undo, Act::Bake, Act::Way};
    for (unsigned seed = 1; seed <= 250; ++seed) {
        std::mt19937 r(seed);
        const auto dice = [&](unsigned n) { return static_cast<int>(r() % n); };
        Workshop w(density, font);
        Hand h{w};
        OK(start(w, h, 0));
        for (int k = 0; k < 40; ++k) {
            const double t = now();
            const int n = dice(36);
            if (n < 29) h.key(acts[n], acts[n] == Act::Mode ? dice(4) : 0);
            else h.tap(500.f + static_cast<float>(dice(640)), 120.f + static_cast<float>(dice(420)));
            w.sight();
            size_t faces = 0;
            for (const auto& o : w.bench().scene().things) { faces += o.mesh->faces.size(); if (!solid::sound(*o.mesh)) { std::printf("peça estragada: semente %u, passo %d\n", seed, k); return 1; } }
            if (now() - t > 5000) { std::printf("parou %.0f ms: semente %u, passo %d, %zu faces\n", now() - t, seed, k, faces); return 1; }
            if (faces > 2 * solid::kRoom) break;
        }
    }
    std::printf("studio_heavy_test OK\n");
    return 0;
}
