#pragma once
// Moldar uma peça inteira: repetir em fila e em roda, torcer, dobrar, afunilar, dar espessura, arredondar; e as formas prontas que não são redondas.
// Só contas. Cada ferramenta dá uma [Drive], como as de faces: vê-se logo, e a medida acerta-se a arrastar.

#include "studio_solid.hpp"

namespace studio::forge {

using solid::Drive;
using solid::Edge;
using solid::Face;
using solid::Mesh;
using solid::Vec;

constexpr size_t kMost = 60000;  // cantos a que uma ferramenta pode chegar: mais do que isto emperrava um telemóvel fraco

inline float& part(Vec& v, int axis) { return axis == 0 ? v.x : axis == 1 ? v.y : v.z; }
inline float part(const Vec& v, int axis) { return axis == 0 ? v.x : axis == 1 ? v.y : v.z; }
struct Room { Vec lo{1e30f, 1e30f, 1e30f}, hi{-1e30f, -1e30f, -1e30f}; Vec middle() const { return (lo + hi) * 0.5f; } float wide(int axis) const { return part(hi, axis) - part(lo, axis); } };
inline Room room(const Mesh& m) {
    Room r;
    for (const Vec& v : m.at) for (int i = 0; i < 3; ++i) { part(r.lo, i) = std::min(part(r.lo, i), part(v, i)); part(r.hi, i) = std::max(part(r.hi, i), part(v, i)); }
    return r;
}

/** Corta todas as faces pelo plano [axis] = [at], sem mudar a forma. Um ponto que já lá está aproveita-se. */
inline void slice(Mesh& m, int axis, float at, float near) {
    std::map<Edge, int> made;
    std::vector<Face> out;
    out.reserve(m.faces.size() * 2);
    const auto side = [&](int i) { const float d = part(m.p(i), axis) - at; return std::fabs(d) <= near ? 0 : d > 0 ? 1 : -1; };
    const Mesh& was = m;
    for (const Face& f : was.faces) {
        Face g{{}, f.paint};
        std::vector<size_t> on;
        for (size_t i = 0; i < f.v.size(); ++i) {
            const int a = f.v[i], b = f.v[(i + 1) % f.v.size()], sa = side(a), sb = side(b);
            if (sa == 0) on.push_back(g.v.size());
            g.v.push_back(a);
            if (sa * sb >= 0) continue;
            const auto k = made.find(solid::edge(a, b));
            int n;
            if (k != made.end()) n = k->second;
            else {
                const int lo = std::min(a, b), hi = std::max(a, b);  // sempre a partir do mesmo lado: as duas faces dão o mesmo ponto
                const float t = (at - part(m.p(lo), axis)) / (part(m.p(hi), axis) - part(m.p(lo), axis));
                n = m.add(m.p(lo) + (m.p(hi) - m.p(lo)) * t);
                made[solid::edge(a, b)] = n;
            }
            on.push_back(g.v.size());
            g.v.push_back(n);
        }
        // só se parte uma face que o plano atravesse uma vez; as outras ficam com os pontos novos na beira
        const size_t n = g.v.size();
        if (on.size() != 2 || on[1] - on[0] < 2 || on[1] - on[0] > n - 2) { out.push_back(std::move(g)); continue; }
        Face one{{}, f.paint}, two{{}, f.paint};
        for (size_t i = on[0]; i <= on[1]; ++i) one.v.push_back(g.v[i]);
        for (size_t i = on[1]; i <= on[0] + n; ++i) two.v.push_back(g.v[i % n]);
        out.push_back(std::move(one));
        out.push_back(std::move(two));
    }
    m.faces = std::move(out);
}
/** Parte a peça em [n] fatias iguais ao longo de [axis], para ela poder curvar. */
inline void slices(Mesh& m, int axis, int n) {
    const Room r = room(m);
    const float wide = r.wide(axis);
    if (wide < 1e-6f) return;
    for (int i = 1; i < n && m.at.size() < kMost; ++i) slice(m, axis, part(r.lo, axis) + wide * static_cast<float>(i) / static_cast<float>(n), wide * 1e-4f);
}

/** Quantas cópias cabem, contando com a primeira. */
inline int fit(const Mesh& m, int many) { return std::max(1, std::min(many, static_cast<int>(kMost / std::max<size_t>(1, m.at.size())))); }
/** Junta mais uma cópia de [one], rodada [turn] à volta de [axis] pelo meio [c]. Devolve o primeiro ponto dela. */
inline int again(Mesh& m, const Mesh& one, int axis, float turn, Vec c) {
    const int first = static_cast<int>(m.at.size()), b = (axis + 1) % 3, d = (axis + 2) % 3;
    const float cs = std::cos(turn), sn = std::sin(turn);
    for (Vec v : one.at) { v = v - c; const float x = part(v, b), y = part(v, d); part(v, b) = x * cs - y * sn; part(v, d) = x * sn + y * cs; m.add(v + c); }
    for (Face f : one.faces) { for (int& i : f.v) i += first; m.faces.push_back(std::move(f)); }
    return first;
}
/** [many] peças em fila; a medida é a distância de uma à outra. */
inline Drive chain(Mesh& m, int axis, int many) {
    Drive d;
    const Mesh one = m;
    many = fit(one, many);
    if (many < 2) return d;
    const float wide = std::max(0.05f, room(m).wide(axis));
    for (int k = 1; k < many; ++k) {
        const int first = again(m, one, axis, 0, {});
        Vec way; part(way, axis) = static_cast<float>(k);
        for (size_t i = 0; i < one.at.size(); ++i) d.hold(m, first + static_cast<int>(i), way);
    }
    d.least = -wide * 4; d.most = wide * 4; d.start = wide * 1.25f;
    return d;
}
/** [many] peças em roda, todas viradas para fora; a medida é o raio. */
inline Drive around(Mesh& m, int axis, int many) {
    Drive d;
    const Mesh one = m;
    many = fit(one, many);
    if (many < 2) return d;
    const Room r = room(m);
    const Vec c = r.middle();
    const int b = (axis + 1) % 3, e = (axis + 2) % 3;
    const float wide = std::max(0.05f, std::max(r.wide(b), r.wide(e)));
    m = {};
    for (int k = 0; k < many; ++k) {
        const float a = 6.2831853f * static_cast<float>(k) / static_cast<float>(many);
        const int first = again(m, one, axis, a, c);
        Vec way; part(way, b) = std::cos(a); part(way, e) = std::sin(a);
        for (size_t i = 0; i < one.at.size(); ++i) d.hold(m, first + static_cast<int>(i), way);
    }
    const float snug = std::max(wide, wide * static_cast<float>(many) / 6.2831853f);
    d.least = 0; d.most = snug * 4; d.start = snug * 1.3f;
    return d;
}
/** Roda o cimo em relação à base; a medida é em graus. */
inline Drive twist(Mesh& m, int axis, int steps) {
    slices(m, axis, steps);
    Drive d;
    const Room r = room(m);
    const float wide = r.wide(axis);
    if (wide < 1e-6f) return d;
    for (size_t i = 0; i < m.at.size(); ++i) d.hold(m, static_cast<int>(i), {});
    const int b = (axis + 1) % 3, e = (axis + 2) % 3;
    d.bend = [=, c = r.middle(), low = part(r.lo, axis)](Vec v, float deg) {
        const float a = deg * 0.017453293f * (part(v, axis) - low) / wide, cs = std::cos(a), sn = std::sin(a), x = part(v, b) - part(c, b), y = part(v, e) - part(c, e);
        part(v, b) = part(c, b) + x * cs - y * sn; part(v, e) = part(c, e) + x * sn + y * cs;
        return v;
    };
    d.least = -720; d.most = 720; d.start = 90;
    return d;
}
/** Dobra a peça em arco, com a base parada; a medida é em graus. O comprimento a meio não muda. */
inline Drive curl(Mesh& m, int axis, int steps) {
    slices(m, axis, steps);
    Drive d;
    const Room r = room(m);
    const float wide = r.wide(axis);
    if (wide < 1e-6f) return d;
    for (size_t i = 0; i < m.at.size(); ++i) d.hold(m, static_cast<int>(i), {});
    const int b = (axis + 1) % 3;
    d.bend = [=, mid = part(r.middle(), b), low = part(r.lo, axis)](Vec v, float deg) {
        const float all = deg * 0.017453293f;
        if (std::fabs(all) < 1e-4f) return v;
        const float far = wide / all, a = all * (part(v, axis) - low) / wide, x = far - (part(v, b) - mid);
        part(v, b) = mid + far - x * std::cos(a); part(v, axis) = low + x * std::sin(a);
        return v;
    };
    d.least = -360; d.most = 360; d.start = 90;
    return d;
}
/** Aperta ou alarga o cimo; a medida é em centésimos do que lá estava. */
inline Drive taper(Mesh& m, int axis) {
    Drive d;
    const Room r = room(m);
    const float wide = r.wide(axis);
    if (wide < 1e-6f) return d;
    for (size_t i = 0; i < m.at.size(); ++i) {
        Vec way = (m.at[i] - r.middle()) * (-0.01f * (part(m.at[i], axis) - part(r.lo, axis)) / wide);
        part(way, axis) = 0;
        d.hold(m, static_cast<int>(i), way);
    }
    d.least = -100; d.most = 98; d.start = 50;
    return d;
}
/** Dá parede a uma peça oca ou a uma folha: outra pele por dentro, e a beira fechada. */
inline Drive shell(Mesh& m) {
    Drive d;
    if (m.at.size() * 2 > kMost) return d;
    const int n = static_cast<int>(m.at.size());
    std::vector<Vec> out(m.at.size());
    std::vector<std::vector<Vec>> faced(m.at.size());
    std::map<Edge, std::pair<int, std::pair<int, int>>> lines;
    for (const Face& f : std::as_const(m).faces) {
        const Vec q = solid::normal(m, f);
        for (size_t i = 0; i < f.v.size(); ++i) {
            const int a = f.v[i], b = f.v[(i + 1) % f.v.size()];
            faced[static_cast<size_t>(a)].push_back(q);
            auto& e = lines[solid::edge(a, b)];
            ++e.first; e.second = {a, b};
        }
    }
    float thin = 1e30f;
    const Room r = room(m);
    for (int i = 0; i < 3; ++i) if (r.wide(i) > 1e-4f) thin = std::min(thin, r.wide(i));
    if (thin > 1e29f) return d;
    for (size_t i = 0; i < m.at.size(); ++i) {
        Vec s;
        for (const Vec& q : faced[i]) s = s + q;
        s = solid::way(s);
        float flat = 0;
        for (const Vec& q : faced[i]) flat += dot(q, s);
        out[i] = faced[i].empty() ? Vec{} : s * (-1.f / std::max(0.35f, flat / static_cast<float>(faced[i].size())));  // num canto anda mais, para as paredes ficarem da mesma grossura
    }
    const std::vector<Face> skin(std::as_const(m).faces.begin(), std::as_const(m).faces.end());
    for (int i = 0; i < n; ++i) { const int k = m.add(m.p(i)); d.hold(m, k, out[static_cast<size_t>(i)]); }
    for (Face f : skin) { std::reverse(f.v.begin(), f.v.end()); for (int& i : f.v) i += n; m.faces.push_back(std::move(f)); }
    const int paint = skin.empty() ? 0 : skin.front().paint;
    for (const auto& l : lines) if (l.second.first == 1) { const auto [a, b] = l.second.second; m.faces.push_back({{b, a, a + n, b + n}, paint}); }
    d.least = 0; d.most = thin * 0.5f; d.start = thin * 0.1f;
    return d;
}
/** Leva a peça para a forma de uma bola; a medida é em centésimos do caminho. */
inline Drive puff(Mesh& m, int steps) {
    for (int i = 0; i < 3; ++i) slices(m, i, steps);
    Drive d;
    const Room r = room(m);
    const Vec c = r.middle();
    const float far = (r.wide(0) + r.wide(1) + r.wide(2)) / 6.f;
    if (far < 1e-6f) return d;
    for (size_t i = 0; i < m.at.size(); ++i) d.hold(m, static_cast<int>(i), (c + solid::way(m.at[i] - c) * far - m.at[i]) * 0.01f);
    d.least = 0; d.most = 100; d.start = 60;
    return d;
}
/** Faz [f] à medida que se vê na cena, mesmo que a peça esteja esticada ([size]). */
template <class F> Drive sized(Mesh& m, Vec size, F&& f) {
    for (int i = 0; i < 3; ++i) if (std::fabs(part(size, i)) < 1e-5f) part(size, i) = 1e-5f;
    const auto grow = [size](Vec v) { return Vec{v.x * size.x, v.y * size.y, v.z * size.z}; };
    const auto back = [size](Vec v) { return Vec{v.x / size.x, v.y / size.y, v.z / size.z}; };
    for (Vec& v : m.at) v = grow(v);
    Drive d = f(m);
    for (Vec& v : m.at) v = back(v);
    for (Vec& v : d.base) v = back(v);
    for (Vec& v : d.way) v = back(v);
    if (d.bend) d.bend = [bend = std::move(d.bend), grow, back](Vec v, float a) { return back(bend(grow(v), a)); };
    return d;
}

// ---------- formas prontas ----------
/** Uma silhueta (no sentido contrário ao dos ponteiros, vista de frente) com fundo. */
inline Mesh solidOf(const std::vector<Vec>& line, float deep) {
    Mesh m;
    const int n = static_cast<int>(line.size());
    Face front, back;
    for (const Vec& v : line) m.add({v.x, v.y, deep * 0.5f});
    for (const Vec& v : line) m.add({v.x, v.y, -deep * 0.5f});
    for (int i = 0; i < n; ++i) { front.v.push_back(i); back.v.push_back(2 * n - 1 - i); }
    m.faces.push_back(front); m.faces.push_back(back);
    for (int i = 0; i < n; ++i) { const int j = (i + 1) % n; m.faces.push_back({{j, i, i + n, j + n}}); }
    return m;
}
inline Mesh capsule(int n = 24, int rows = 6, float r = 0.3f, float h = 1.f) {
    Mesh m;
    const float up = h * 0.5f - r;
    const int low = m.add({0, -h * 0.5f, 0});
    std::vector<int> at;
    for (int k = 1; k <= rows; ++k) { const float a = 1.5707963f * static_cast<float>(k) / static_cast<float>(rows); at.push_back(solid::ring(m, n, r * std::sin(a), -up - r * std::cos(a))); }
    for (int k = rows; k >= 1; --k) { const float a = 1.5707963f * static_cast<float>(k) / static_cast<float>(rows); at.push_back(solid::ring(m, n, r * std::sin(a), up + r * std::cos(a))); }
    const int top = m.add({0, h * 0.5f, 0});
    for (int i = 0; i < n; ++i) m.faces.push_back({{low, at.front() + (i + 1) % n, at.front() + i}});
    for (size_t k = 0; k + 1 < at.size(); ++k) solid::band(m, at[k], at[k + 1], n);
    for (int i = 0; i < n; ++i) m.faces.push_back({{at.back() + i, at.back() + (i + 1) % n, top}});
    return m;
}
inline Mesh tube(int n = 24, float r = 0.5f, float in = 0.36f, float h = 1.f) {
    Mesh m;
    const int a = solid::ring(m, n, r, -h * 0.5f), b = solid::ring(m, n, r, h * 0.5f), c = solid::ring(m, n, in, h * 0.5f), d = solid::ring(m, n, in, -h * 0.5f);
    solid::band(m, a, b, n); solid::band(m, b, c, n); solid::band(m, c, d, n); solid::band(m, d, a, n);
    return m;
}
inline Mesh pyramid() {
    Mesh m;
    const float h = 0.5f;
    m.at = {{-h, -h, h}, {h, -h, h}, {h, -h, -h}, {-h, -h, -h}, {0, h, 0}};
    m.faces = {{{0, 1, 4}}, {{1, 2, 4}}, {{2, 3, 4}}, {{3, 0, 4}}, {{3, 2, 1, 0}}};
    return m;
}
inline Mesh hexagon() { return solid::cylinder(6); }
inline Mesh ramp() { return solidOf({{-0.5f, -0.5f, 0}, {0.5f, -0.5f, 0}, {0.5f, 0.5f, 0}}, 1.f); }
inline Mesh stairs(int n = 5) {
    std::vector<Vec> l{{-0.5f, -0.5f, 0}, {0.5f, -0.5f, 0}, {0.5f, 0.5f, 0}};
    const float k = 1.f / static_cast<float>(n);
    for (int i = n - 1; i > 0; --i) { const float x = -0.5f + k * static_cast<float>(i); l.push_back({x, -0.5f + k * static_cast<float>(i + 1), 0}); l.push_back({x, -0.5f + k * static_cast<float>(i), 0}); }
    l.push_back({-0.5f, -0.5f + k, 0});
    return solidOf(l, 1.f);
}
/** Um arco de porta: dois pés e meia volta por cima. */
inline Mesh arch(int n = 12) {
    std::vector<Vec> l{{0.5f, -0.5f, 0}};
    const auto over = [&](float r, bool back) { for (int i = 0; i <= n; ++i) { const float a = 3.1415927f * static_cast<float>(back ? n - i : i) / static_cast<float>(n); l.push_back({r * std::cos(a), r * std::sin(a), 0}); } };
    over(0.5f, false);
    l.push_back({-0.5f, -0.5f, 0}); l.push_back({-0.34f, -0.5f, 0});
    over(0.34f, true);
    l.push_back({0.34f, -0.5f, 0});
    return solidOf(l, 0.3f);
}
inline Mesh star(int n = 5) {
    std::vector<Vec> l;
    for (int i = 0; i < 2 * n; ++i) { const float a = 1.5707963f + 3.1415927f * static_cast<float>(i) / static_cast<float>(n), r = i & 1 ? 0.22f : 0.54f; l.push_back({r * std::cos(a), r * std::sin(a), 0}); }
    return solidOf(l, 0.25f);
}
inline Mesh heart(int n = 32) {
    std::vector<Vec> l;
    for (int i = 0; i < n; ++i) {
        const float t = 6.2831853f * static_cast<float>(i) / static_cast<float>(n), s = std::sin(t);
        l.push_back({-0.5f * s * s * s * -1.f, (13.f * std::cos(t) - 5.f * std::cos(2 * t) - 2.f * std::cos(3 * t) - std::cos(4 * t)) / 32.f + 0.08f, 0});
    }
    std::reverse(l.begin(), l.end());
    return solidOf(l, 0.28f);
}

}  // namespace studio::forge
