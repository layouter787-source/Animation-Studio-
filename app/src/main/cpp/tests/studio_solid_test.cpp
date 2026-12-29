// O motor de modelagem: as formas prontas, cada ferramenta (a peça tem de ficar inteira e fechada), espelhar, alisar e partir em triângulos.
#include <cassert>
#include <cstdio>
#include "studio_solid.hpp"
using namespace studio;
using namespace studio::solid;
static bool near(float a, float b, float e = 1e-3f) { return std::fabs(a - b) < e; }
static std::set<int> all(const Mesh& m) { std::set<int> s; for (size_t i = 0; i < m.faces.size(); ++i) s.insert(static_cast<int>(i)); return s; }
static std::set<Edge> edges(const Mesh& m) { std::set<Edge> s; for (const auto& e : Web(m).sides) s.insert(e.first); return s; }
static int top(const Mesh& m) { for (size_t i = 0; i < m.faces.size(); ++i) if (normal(m, m.faces[i]).y > 0.9f) return static_cast<int>(i); return -1; }
static world::Mat away(Vec v) { world::Mat m; m.m[12] = v.x; m.m[13] = v.y; m.m[14] = v.z; return m; }
#define OK(x) do { if (!(x)) { std::printf("falhou na linha %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main() {
    const Mesh made[] = {cube(), cylinder(), cone(), ball(), torus()};
    for (const Mesh& m : made) { OK(sound(m) && closed(m) && volume(m) > 0); }
    OK(near(volume(cube()), 1.f) && near(volume(cube(2.f)), 8.f) && near(volume(ball(64, 32)), 0.5236f, 0.01f));
    OK(sound(plane()) && !closed(plane()) && normal(plane(), plane().faces[0]).y > 0.99f && normal(disc(), disc().faces[0]).y > 0.99f);

    {   // puxar uma face: cresce o que se puxou, e nada fica aberto
        Mesh m = cube();
        const Drive d = extrude(m, {top(m)});
        OK(d.ok() && m.faces.size() == 10 && m.at.size() == 12);
        d.put(m, 0.5f);
        OK(sound(m) && closed(m) && near(volume(m), 1.5f));
        d.put(m, -0.25f);
        OK(near(volume(m), 0.75f));
    }
    {   // duas faces a par sobem juntas, sem parede no meio
        Mesh m = cube();
        loopCut(m, {6, 7});
        std::set<int> up;
        for (size_t i = 0; i < m.faces.size(); ++i) if (normal(m, m.faces[i]).y > 0.9f) up.insert(static_cast<int>(i));
        OK(up.size() == 2);
        const Drive d = extrude(m, up);
        d.put(m, 1.f);
        OK(sound(m) && closed(m) && near(volume(m), 2.f));
    }
    {   // a casca toda cresce por igual
        Mesh m = cube();
        const Drive d = extrude(m, all(m));
        OK(m.faces.size() == 6 && m.at.size() == 8);
        d.put(m, 0.5f);
        OK(near(volume(m), 8.f, 0.01f));
    }
    {   // uma folha passa a ser uma caixa fechada
        Mesh m = plane();
        const Drive d = extrude(m, {0});
        d.put(m, 0.5f);
        OK(sound(m) && closed(m) && near(volume(m), 0.5f));
        Mesh p = plane();
        divide(p, {0});
        const Drive e = extrude(p, all(p));
        e.put(p, 0.5f);
        OK(sound(p) && closed(p) && near(volume(p), 0.5f));
    }
    {   // uma beira aberta estica-se
        Mesh m = plane();
        std::set<Edge> out;
        const Drive d = extrude(m, std::set<Edge>{{0, 1}}, &out);
        OK(d.ok() && out.size() == 1 && m.faces.size() == 2);
        d.put(m, 1.f);
        float a = 0;
        OK(normal(m, m.faces[1], &a).y > 0.99f && near(a, 1.f));
        Mesh c = cube();
        OK(!extrude(c, std::set<Edge>{{0, 1}}, &out).ok() && c.faces.size() == 6);
    }
    {   // a moldura tem a mesma largura dos quatro lados
        Mesh m = cube();
        const int t = top(m);
        const Drive d = inset(m, {t});
        d.put(m, 0.1f);
        float a = 0;
        normal(m, m.faces[static_cast<size_t>(t)], &a);
        OK(sound(m) && closed(m) && near(a, 0.64f) && near(volume(m), 1.f) && near(d.most, 0.49f));
        Mesh b = cube();
        OK(!inset(b, all(b)).ok());  // não tem beira
    }
    {   // chanfrar: uma aresta, uma face, todas, e à volta de um ponto
        Mesh m = cube();
        std::set<int> fresh;
        Drive d = bevel(m, {{6, 7}}, &fresh);
        d.put(m, 0.2f);
        OK(d.ok() && sound(m) && (tidy(m), closed(m)) && m.faces.size() == 7 && fresh.size() == 1 && near(volume(m), 1.f - 0.02f));
        for (const Mesh& s : made) {
            Mesh q = s;
            d = bevel(q, edges(q));
            d.put(q, d.most * 0.5f);
            tidy(q);
            OK(sound(q) && closed(q) && volume(q) > 0 && volume(q) < volume(s));
        }
        Mesh c = cube();
        d = bevel(c, edges(c));
        d.put(c, 0.1f);
        tidy(c);
        OK(c.faces.size() == 6 + 12 + 8 && c.at.size() == 24);
        Mesh r = cube();
        d = bevel(r, {{6, 7}, {3, 7}, {2, 3}, {2, 6}});
        d.put(r, 0.1f);
        tidy(r);
        OK(sound(r) && closed(r) && r.faces.size() == 10);
        // qualquer conjunto de arestas, em qualquer peça
        uint32_t seed = 7;
        for (int k = 0; k < 600; ++k) {
            Mesh q = made[static_cast<size_t>(k) % 5];
            const bool was = closed(q);
            std::set<Edge> some;
            for (const Edge& e : edges(q)) { seed = seed * 1664525u + 1013904223u; if ((seed >> 16) % 5 == 0) some.insert(e); }
            d = bevel(q, some);
            if (!d.ok()) continue;
            d.put(q, d.most * 0.4f);
            tidy(q);
            OK(sound(q) && was && closed(q) && volume(q) > 0);
        }
        // com degraus: um cubo de cantos redondos, fechado, que acaba nas bolas dos cantos e nos cilindros das arestas
        for (const int n : {2, 4, 6, 8}) {
            Mesh q = cube();
            std::set<int> bits;
            d = bevel(q, edges(q), &bits, n);
            d.put(q, 0.2f);
            tidy(q);
            const size_t h = static_cast<size_t>(n) / 2;
            OK(sound(q) && closed(q) && q.faces.size() == 6 + 12 * static_cast<size_t>(n) + 8 * 3 * h * h && bits.size() == q.faces.size() - 6);
            for (const Vec& p : q.at) {
                const Vec in{std::max(-0.3f, std::min(0.3f, p.x)), std::max(-0.3f, std::min(0.3f, p.y)), std::max(-0.3f, std::min(0.3f, p.z))};
                OK(near(length(p - in), 0.2f, 0.004f));
            }
            if (n == 8) OK(near(volume(q), 0.216f + 6 * 0.36f * 0.2f + 12 * 0.6f * 0.25f * 3.14159f * 0.04f + 4.18879f * 0.008f, 0.01f));
        }
        for (int k = 0; k < 400; ++k) {
            Mesh q = made[static_cast<size_t>(k) % 5];
            std::set<Edge> some;
            for (const Edge& e : edges(q)) { seed = seed * 1664525u + 1013904223u; if ((seed >> 16) % 3 == 0) some.insert(e); }
            d = bevel(q, some, nullptr, 2 + 2 * (k % 3));
            if (!d.ok()) continue;
            d.put(q, d.most * 0.4f);
            tidy(q);
            OK(sound(q) && closed(q) && volume(q) > 0);
        }
        Mesh o = plane();
        OK(!bevel(o, edges(o)).ok());
        divide(o, {0});
        d = bevel(o, edges(o));
        d.put(o, 0.05f);
        OK(d.ok() && sound(o));
    }
    {   // cortar em anel dá a volta, e desliza
        Mesh m = cube();
        std::set<Edge> out;
        const Drive d = loopCut(m, {5, 7}, &out);
        OK(d.points.size() == 4 && out.size() == 4 && m.faces.size() == 10);
        d.put(m, 0.5f);
        OK(sound(m) && closed(m) && near(volume(m), 1.f));
        float h = 0;
        for (const int i : d.points) h += std::fabs(m.p(i).y);
        OK(near(h, 1.f));
        for (const int n : {2, 5}) {
            Mesh q = cube();
            std::set<Edge> on;
            const Drive w = loopCut(q, {5, 7}, &on, n);
            OK(w.points.size() == 4 * static_cast<size_t>(n) && on.size() == w.points.size() && q.faces.size() == 6 + 4 * static_cast<size_t>(n));
            for (const float a : {0.f, 0.9f, -0.9f}) { w.put(q, a); OK(sound(q) && closed(q) && near(volume(q), 1.f)); for (const Face& f : q.faces) { float area = 0; normal(q, f, &area); OK(area > 0.01f); } }
        }
        Mesh c = cylinder(12);
        const Drive e = loopCut(c, {0, 12});
        OK(e.points.size() == 12 && sound(c) && closed(c));
        Mesh n = cone();
        loopCut(n, {0, 1});
        OK(sound(n) && closed(n));
        const std::set<Edge> line = loopOf(m, *out.begin());
        OK(line == out);
    }
    {   // partir, juntar, apagar, fechar
        Mesh m = cube();
        std::set<int> four;
        divide(m, {top(m)}, &four);
        OK(sound(m) && closed(m) && four.size() == 4 && near(volume(m), 1.f));
        divide(m, all(m));
        OK(sound(m) && closed(m));
        Mesh j = cube();
        OK(merge(j, {6, 7}) >= 0 && sound(j) && closed(j) && j.at.size() == 7);
        Mesh e = cube();
        Pick s;
        s.sides = {top(e)};
        erase(e, s);
        OK(e.faces.size() == 5 && !closed(e));
        Pick rim;
        for (const auto& w : Web(e).sides) if (w.second.size() == 1) { rim.lines.insert(w.first); break; }
        OK(fill(e, rim) == 5 && closed(e) && near(volume(e), 1.f));
        OK(fill(e, rim) < 0);
        Pick p;
        p.points = {0};
        erase(e, p);
        OK(e.faces.size() == 3 && e.at.size() == 7 && sound(e));
        Pick none;
        for (size_t i = 0; i < e.at.size(); ++i) none.points.insert(static_cast<int>(i));
        erase(e, none);
        OK(e.at.empty() && e.faces.empty() && sound(e));
    }
    {   // ligar duas faces: duas caixas viram uma, e uma moldura de cada lado abre um buraco que passa a peça toda
        Mesh two = cube();
        add(two, cube(), away({3, 0, 0}));
        OK(sound(two) && two.faces.size() == 12 && near(volume(two), 2.f));
        const auto facing = [](const Mesh& m, Vec n, float at) { for (size_t f = 0; f < m.faces.size(); ++f) if (dot(normal(m, m.faces[f]), n) > 0.99f && near(dot(middle(m, m.faces[f]), n), at, 0.001f)) return static_cast<int>(f); return -1; };
        Pick s;
        s.sides = {facing(two, {1, 0, 0}, 0.5f), facing(two, {-1, 0, 0}, -2.5f)};
        std::set<int> made;
        OK(bridge(two, s, &made) && made.size() == 4 && sound(two) && closed(two) && near(volume(two), 4.f));
        Mesh h = cube();
        s.sides = {facing(h, {0, 1, 0}, 0.5f), facing(h, {0, -1, 0}, 0.5f)};
        Mesh same = h;
        OK(!bridge(same, s) && same.faces.size() == 6);  // de canto a canto já há paredes
        inset(h, s.sides).put(h, 0.25f);
        made.clear();
        OK(bridge(h, s, &made) && made.size() == 4 && sound(h) && closed(h) && near(volume(h), 0.75f));
        s.sides = {0, 1};
        OK(!bridge(h, s));  // encostadas uma à outra
        // duas voltas com pontos a mais de um lado
        Mesh c = cylinder(24, 0.5f, 0.2f);
        add(c, cylinder(10, 0.5f, 0.2f), away({0, 1, 0}));
        s = {};
        s.sides = {facing(c, {0, 1, 0}, 0.1f), facing(c, {0, -1, 0}, -0.9f)};
        OK(bridge(c, s) && sound(c) && closed(c) && volume(c) > 0.8f && volume(c) < 0.95f);
        // arestas da beira: duas folhas soltas, só de um lado
        Mesh f = plane();
        add(f, plane(), away({2, 0, 0}));
        s = {};
        for (const auto& e : Web(f).sides) if (near(f.p(e.first.first).x, f.p(e.first.second).x) && f.p(e.first.first).x > 0 && f.p(e.first.first).x < 2) s.lines.insert(e.first);
        made.clear();
        OK(s.lines.size() == 2 && bridge(f, s, &made) && made.size() == 1 && f.faces.size() == 3 && sound(f));
        for (const Face& k : f.faces) OK(normal(f, k).y > 0.99f);
    }
    {   // dissolver desfaz um corte, e as faces de um lado dividido
        Mesh m = cube();
        std::set<Edge> on;
        loopCut(m, {5, 7}, &on, 3).put(m, 0.f);
        std::set<int> fresh;
        OK(m.faces.size() == 18 && dissolve(m, on, &fresh) && m.faces.size() == 6 && m.at.size() == 8 && sound(m) && closed(m) && near(volume(m), 1.f) && fresh.size() == 4);
        std::set<int> four;
        divide(m, {top(m)}, &four);
        std::set<Edge> in;
        const Web w(m);
        for (const auto& e : w.sides) if (e.second.size() == 2 && four.count(e.second[0]) && four.count(e.second[1])) in.insert(e.first);
        OK(in.size() == 4 && dissolve(m, in) && m.faces.size() == 6 && m.at.size() == 8 && sound(m) && closed(m));
        const auto all_ = edges(m);
        Mesh k = m;
        OK(!dissolve(k, all_) && k.faces.size() == 6);
        uint32_t seed = 11;
        for (int i = 0; i < 300; ++i) {
            Mesh q = made[static_cast<size_t>(i) % 5];
            std::set<Edge> some;
            for (const Edge& e : edges(q)) { seed = seed * 1664525u + 1013904223u; if ((seed >> 16) % 5 == 0) some.insert(e); }
            const bool was = closed(q);
            if (dissolve(q, some)) OK(sound(q) && closed(q) == was);
        }
        // separar: as duas partes somam a peça
        Mesh b = cube();
        const Mesh lid_ = part(b, {top(b)});
        OK(sound(b) && sound(lid_) && b.faces.size() == 5 && lid_.faces.size() == 1 && lid_.at.size() == 4 && b.at.size() == 8);
        Mesh z;
        world::Mat over;
        over.m[0] = -1;
        add(z, cube(), over);
        OK(near(volume(z), 1.f) && closed(z));
    }
    {   // ao espelho, e lisa
        Mesh m = cube();
        for (Vec& v : m.at) v.x += 0.5f;
        const Mesh o = mirrored(m, 0);
        OK(sound(o) && closed(o) && near(volume(o), 2.f) && o.at.size() == 12);
        Mesh s = cube(2.f);
        for (int i = 0; i < 3; ++i) s = smoothed(s);
        OK(sound(s) && closed(s) && s.faces.size() == 384 && volume(s) > 2.f && volume(s) < 5.f);
        float lo = 9, hi = 0;
        for (const Vec& v : s.at) { lo = std::min(lo, length(v)); hi = std::max(hi, length(v)); }
        OK(hi / lo < 1.25f);  // quase uma bola
        const Mesh p = smoothed(smoothed(plane()));
        for (const Vec& v : p.at) OK(near(v.y, 0));
        OK(sound(p));
    }
    {   // uma face em L não se pinta por fora
        Mesh m;
        m.at = {{0, 0, 0}, {2, 0, 0}, {2, 1, 0}, {1, 1, 0}, {1, 2, 0}, {0, 2, 0}};
        m.faces = {{{0, 1, 2, 3, 4, 5}}};
        std::vector<std::array<int, 3>> t;
        triangles(m, m.faces[0], &t);
        float a = 0;
        for (const auto& k : t) { const Vec c = cross(m.p(k[1]) - m.p(k[0]), m.p(k[2]) - m.p(k[0])); OK(c.z > 0); a += c.z * 0.5f; }
        OK(t.size() == 4 && near(a, 3.f));
        Mesh q;
        q.at = {{0, 0, 0}, {2, 0, 0}, {0.4f, 0.4f, 0}, {0, 2, 0}};
        for (int r = 0; r < 4; ++r) {
            Face f;
            for (int i = 0; i < 4; ++i) f.v.push_back((i + r) % 4);
            t.clear();
            triangles(q, f, &t);
            for (const auto& k : t) OK(cross(q.p(k[1]) - q.p(k[0]), q.p(k[2]) - q.p(k[0])).z > 0);
        }
    }
    std::puts("studio_solid_test OK");
}
