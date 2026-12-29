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
