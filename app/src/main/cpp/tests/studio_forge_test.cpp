// Moldar peças inteiras e as formas prontas: continuam fechadas, viradas para fora e do tamanho certo.
#include <cstdio>
#include <cstdlib>
#include "../studio_forge.hpp"
using namespace studio;
using namespace studio::forge;
#define OK(c) do { if (!(c)) { std::printf("FALHOU linha %d: %s\n", __LINE__, #c); std::exit(1); } } while (0)
static bool near(float a, float b, float e = 1e-3f) { return std::fabs(a - b) < e; }
static bool good(const Mesh& m) { return solid::sound(m) && solid::closed(m) && solid::volume(m) > 0; }

int main() {
    for (const Mesh& m : {capsule(), tube(), pyramid(), hexagon(), ramp(), stairs(), arch(), star(), heart()}) OK(good(m));
    OK(near(solid::volume(ramp()), 0.5f) && near(solid::volume(pyramid()), 1.f / 3) && near(solid::volume(stairs()), 0.6f));
    OK(near(room(stairs()).lo.y, -0.5f) && near(room(arch()).lo.y, -0.5f) && near(room(capsule()).lo.y, -0.5f));
    {   // fatiar não muda a forma
        for (Mesh m : {solid::cube(), solid::ball(), arch(), star(), stairs()}) { const float v = solid::volume(m); slices(m, 1, 7); slices(m, 0, 5); OK(solid::sound(m) && solid::closed(m) && near(solid::volume(m), v, 2e-3f)); }
        Mesh c = solid::cube(); slices(c, 1, 4); OK(c.at.size() == 20 && c.faces.size() == 18);
        slices(c, 1, 4); OK(c.at.size() == 20);  // o que já lá estava aproveita-se
    }
    {   // fila
        Mesh m = solid::cube(); const Drive d = chain(m, 0, 4); d.put(m, 2);
        OK(good(m) && near(solid::volume(m), 4) && near(room(m).wide(0), 7) && near(room(m).lo.x, -0.5f));
        Mesh big = solid::ball(200, 200); const size_t n = big.at.size(); chain(big, 0, 32); OK(big.at.size() <= std::max(n, kMost));
    }
    {   // roda
        Mesh m = solid::cube(); const Drive d = around(m, 1, 8); d.put(m, 3);
        OK(good(m) && near(solid::volume(m), 8, 1e-2f) && near(room(m).wide(1), 1) && near(room(m).hi.x, 3.5f) && near(room(m).hi.z, 3.5f));
    }
    {   // torcer uma volta certa deixa a base e o cimo onde estavam
        Mesh m = solid::cube(); const Drive d = twist(m, 1, 12); const Mesh was = m; d.put(m, 360);
        OK(good(m));
        for (size_t i = 0; i < m.at.size(); ++i) if (std::fabs(was.at[i].y) > 0.49f) OK(solid::length(m.at[i] - was.at[i]) < 1e-3f);
        d.put(m, 0); for (size_t i = 0; i < m.at.size(); ++i) OK(solid::length(m.at[i] - was.at[i]) < 1e-5f);
    }
    for (int axis = 0; axis < 3; ++axis) {   // dobrar: a base não sai do sítio, e meia volta põe o cimo ao lado dela, virado para baixo
        Mesh m = solid::cube(); for (Vec& v : m.at) part(v, axis) *= 6;
        const Drive d = curl(m, axis, 16); const Mesh was = m; d.put(m, 180);
        OK(good(m) && near(solid::volume(m), 6, 0.1f));
        for (size_t i = 0; i < m.at.size(); ++i) { if (part(was.at[i], axis) < -2.99f) OK(solid::length(m.at[i] - was.at[i]) < 1e-3f); if (part(was.at[i], axis) > 2.99f) OK(near(part(m.at[i], axis), -3)); }
        d.put(m, 0); OK(near(solid::volume(m), 6));
    }
    {   // afunilar
        Mesh m = solid::cube(); const Drive d = taper(m, 1); d.put(m, 50);
        OK(good(m)); for (const Vec& v : m.at) OK(near(std::fabs(v.x), v.y > 0 ? 0.25f : 0.5f));
        d.put(m, d.most); OK(good(m));
    }
    {   // espessura: uma folha passa a tábua, e uma caixa sem tampa fica com paredes
        Mesh p = solid::plane(2); shell(p).put(p, 0.1f); OK(solid::sound(p)); 
        Mesh q = solid::cube(); solid::Pick top; top.sides = {4}; solid::erase(q, top);
        const Drive d = shell(q); d.put(q, 0.1f);
        OK(good(q) && near(solid::volume(q), 1 - 0.8f * 0.8f * 0.9f, 0.05f));
        for (const Vec& v : q.at) OK(std::fabs(v.x) < 0.501f && std::fabs(v.z) < 0.501f);
    }
    {   // arredondar um cubo todo dá uma bola
        Mesh m = solid::cube(); const Drive d = puff(m, 6); d.put(m, 100);
        OK(good(m)); for (const Vec& v : m.at) OK(near(solid::length(v), 0.5f));
    }
    {   // numa peça esticada as medidas são as que se veem
        Mesh m = solid::cube(); const Drive d = sized(m, {4, 1, 1}, [](Mesh& o) { return chain(o, 0, 2); }); d.put(m, 5);
        OK(near(room(m).wide(0) * 4, 9));
        Mesh t = solid::cube(); const Drive e = sized(t, {1, 6, 1}, [](Mesh& o) { return curl(o, 1, 16); }); e.put(t, 180);
        for (Vec& v : t.at) v.y *= 6;
        OK(good(t) && near(solid::volume(t), 6, 0.1f));
    }
    std::puts("studio_forge_test OK");
}
