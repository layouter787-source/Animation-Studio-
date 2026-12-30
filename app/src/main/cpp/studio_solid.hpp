// Uma peça 3D que se modela: pontos e faces com os cantos que forem precisos (não só triângulos). Só contas, sem ecrã. Cada ferramenta recebe a
// peça e o que está escolhido, muda-a, e diz para onde andam os pontos novos (Drive): assim quem usa arrasta a medida e vê logo.
// As faces dão a volta ao contrário dos ponteiros do relógio vistas de fora; uma aresta normal é de duas faces, que a percorrem em sentidos opostos.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <utility>
#include <vector>

#include "studio_world.hpp"

namespace studio::solid {

using world::Vec;
using world::cross;
using world::dot;
using world::unit;
inline float length(Vec v) { return std::sqrt(dot(v, v)); }
/** Como unit, mas sem direção nenhuma dá zero. */
inline Vec way(Vec v) { const float n = length(v); return n > 1e-12f ? v * (1.f / n) : Vec{}; }

struct Face { std::vector<int> v; int paint = 0; bool operator==(const Face& o) const { return v == o.v && paint == o.paint; } };
/**
 * As faces de uma peça. Copiar uma peça não as copia: ficam as mesmas até alguém lhes mexer. Assim cada traço de escultura, que só muda os pontos,
 * guarda-se para desfazer sem repetir centenas de milhares de faces.
 */
class Faces {
public:
    using List = std::vector<Face>;
    using value_type = Face;
    Faces() = default;
    Faces(std::initializer_list<Face> l) : v_(std::make_shared<List>(l)) {}
    Faces(List l) : v_(std::make_shared<List>(std::move(l))) {}
    size_t size() const { return v_ ? v_->size() : 0; }
    bool empty() const { return size() == 0; }
    const Face& operator[](size_t i) const { return (*v_)[i]; }
    Face& operator[](size_t i) { return own()[i]; }
    List::const_iterator begin() const { return all().begin(); }
    List::const_iterator end() const { return all().end(); }
    List::iterator begin() { return own().begin(); }
    List::iterator end() { return own().end(); }
    void push_back(Face f) { own().push_back(std::move(f)); }
    void reserve(size_t n) { own().reserve(n); }
    template <class I> void insert(List::iterator at, I from, I to) { own().insert(at, from, to); }
    const List& all() const { static const List none; return v_ ? *v_ : none; }
    /** São as mesmas, sem olhar para dentro delas? */
    bool same(const Faces& o) const { return v_ == o.v_; }

private:
    List& own() { if (!v_) v_ = std::make_shared<List>(); else if (v_.use_count() > 1) v_ = std::make_shared<List>(*v_); return *v_; }
    std::shared_ptr<List> v_;
};
struct Mesh {
    std::vector<Vec> at;
    Faces faces;
    const Vec& p(int i) const { return at[static_cast<size_t>(i)]; }
    Vec& p(int i) { return at[static_cast<size_t>(i)]; }
    int add(Vec v) { at.push_back(v); return static_cast<int>(at.size()) - 1; }
};
using Edge = std::pair<int, int>;  // o número mais baixo primeiro
/** Até quantas faces uma ferramenta leva uma peça: partir tudo dá quatro vezes mais de cada vez, e daí para cima um telemóvel fraco pára ou fica sem memória. */
constexpr size_t kRoom = 60000;
inline Edge edge(int a, int b) { return a < b ? Edge{a, b} : Edge{b, a}; }

/** O que está escolhido numa peça. */
enum class Kind : int { Point, Line, Side };
struct Pick {
    std::set<int> points, sides;
    std::set<Edge> lines;
    bool empty() const { return points.empty() && sides.empty() && lines.empty(); }
    void clear() { points.clear(); sides.clear(); lines.clear(); }
    bool operator==(const Pick& o) const { return points == o.points && sides == o.sides && lines == o.lines; }
};
/** Os pontos do que está escolhido. */
inline std::set<int> pointsOf(const Mesh& m, const Pick& s) {
    std::set<int> out = s.points;
    for (const Edge& e : s.lines) { out.insert(e.first); out.insert(e.second); }
    for (const int f : s.sides) out.insert(m.faces[static_cast<size_t>(f)].v.begin(), m.faces[static_cast<size_t>(f)].v.end());
    return out;
}

/** Para onde vão os pontos quando se arrasta a medida: base + way * medida. */
struct Drive {
    std::vector<int> points;
    std::vector<Vec> base, way;
    float least = 0.f, most = 1.f, start = 0.f;  // a medida: até onde vai, e com quanto se começa
    bool ok() const { return !points.empty(); }
    void hold(const Mesh& m, int i, Vec w) { points.push_back(i); base.push_back(m.p(i)); way.push_back(w); }
    std::function<Vec(Vec, float)> bend;  // quando não andam a direito (torcer, dobrar): o sítio de cada um com esta medida
    void put(Mesh& m, float amount) const { for (size_t i = 0; i < points.size(); ++i) m.p(points[i]) = bend ? bend(base[i], amount) : base[i] + way[i] * amount; }
};

/** Para que lado olha uma face, mesmo que não seja bem plana; [area]: a área dela. */
inline Vec normal(const Mesh& m, const Face& f, float* area = nullptr) {
    Vec n;
    for (size_t i = 0; i < f.v.size(); ++i) n = n + cross(m.p(f.v[i]), m.p(f.v[(i + 1) % f.v.size()]));
    if (area) *area = 0.5f * length(n);
    return way(n);
}
inline Vec middle(const Mesh& m, const Face& f) { Vec c; for (const int i : f.v) c = c + m.p(i); return f.v.empty() ? c : c * (1.f / static_cast<float>(f.v.size())); }

/** Uns números seguidos, que são de outro. */
struct Few {
    const int* p = nullptr;
    size_t n = 0;
    const int* begin() const { return p; }
    const int* end() const { return p + n; }
    size_t size() const { return n; }
    bool empty() const { return n == 0; }
    int front() const { return *p; }
    int operator[](size_t i) const { return p[i]; }
};
/** Quem está ao lado de quem. */
struct Web {
    struct Side { Edge first; Few second; int id = 0; };  // uma aresta, as faces dela, e o número dela
    std::vector<Side> sides;                              // por ordem
    std::vector<Few> round;                               // as faces de cada ponto
    explicit Web(const Mesh& m) : round(m.at.size()) {
        struct One { Edge e; int f; };
        size_t all = 0;
        for (const Face& f : m.faces) all += f.v.size();
        const size_t n = m.at.size();
        std::vector<uint32_t> start(n + 1, 0), about(n + 1, 0);
        for (const Face& f : m.faces) for (size_t i = 0; i < f.v.size(); ++i) { ++start[static_cast<size_t>(std::min(f.v[i], f.v[(i + 1) % f.v.size()])) + 1]; ++about[static_cast<size_t>(f.v[i]) + 1]; }
        for (size_t i = 0; i < n; ++i) { start[i + 1] += start[i]; about[i + 1] += about[i]; }
        std::vector<One> list(all);
        round_.resize(all); of_.resize(all);
        std::vector<uint32_t> a(start.begin(), start.end()), b(about.begin(), about.end());
        for (size_t f = 0; f < m.faces.size(); ++f) {
            const std::vector<int>& v = m.faces[f].v;
            for (size_t i = 0; i < v.size(); ++i) { const Edge e = edge(v[i], v[(i + 1) % v.size()]); list[a[static_cast<size_t>(e.first)]++] = {e, static_cast<int>(f)}; round_[b[static_cast<size_t>(v[i])]++] = static_cast<int>(f); }
        }
        first_.assign(n + 1, 0);
        for (size_t p = 0; p < n; ++p) {
            round[p] = {round_.data() + about[p], about[p + 1] - about[p]};
            first_[p] = static_cast<uint32_t>(sides.size());
            std::stable_sort(list.begin() + start[p], list.begin() + start[p + 1], [](const One& x, const One& y) { return x.e.second < y.e.second; });
            for (uint32_t i = start[p]; i < start[p + 1]; ++i) {
                of_[i] = list[i].f;
                if (i > start[p] && list[i].e == list[i - 1].e) ++sides.back().second.n; else sides.push_back({list[i].e, {of_.data() + i, 1}, static_cast<int>(sides.size())});
            }
        }
        first_[n] = static_cast<uint32_t>(sides.size());
    }
    Web(const Web&) = delete;
    Web& operator=(const Web&) = delete;
    const Side* find(Edge e) const {
        if (e.first < 0 || static_cast<size_t>(e.first) + 1 >= first_.size()) return nullptr;
        for (uint32_t i = first_[static_cast<size_t>(e.first)]; i < first_[static_cast<size_t>(e.first) + 1]; ++i) if (sides[i].first.second == e.second) return &sides[i];
        return nullptr;
    }
    Few of(Edge e) const { const Side* s = find(e); return s ? s->second : Few{}; }

private:
    std::vector<int> of_, round_;
    std::vector<uint32_t> first_;
};

/** Está tudo no sítio? (os testes, e o que se lê de um ficheiro) */
inline bool sound(const Mesh& m) {
    for (const Face& f : m.faces) {
        if (f.v.size() < 3) return false;
        if (f.v.size() == 4) { if (f.v[0] == f.v[1] || f.v[0] == f.v[2] || f.v[0] == f.v[3] || f.v[1] == f.v[2] || f.v[1] == f.v[3] || f.v[2] == f.v[3]) return false; }
        else if (std::set<int>(f.v.begin(), f.v.end()).size() != f.v.size()) return false;
        for (const int i : f.v) if (i < 0 || static_cast<size_t>(i) >= m.at.size()) return false;
    }
    for (const Vec& p : m.at) if (!std::isfinite(p.x + p.y + p.z)) return false;
    return true;
}
/** Fechada: cada aresta tem duas faces, que a percorrem em sentidos opostos. */
inline bool closed(const Mesh& m) {
    std::map<std::pair<int, int>, int> by;
    for (const Face& f : m.faces) for (size_t i = 0; i < f.v.size(); ++i) if (++by[{f.v[i], f.v[(i + 1) % f.v.size()]}] > 1) return false;
    return std::all_of(by.begin(), by.end(), [&](const auto& e) { return by.count({e.first.second, e.first.first}) != 0; });
}
/** O que cabe dentro (positivo com as faces viradas para fora). */
inline float volume(const Mesh& m) {
    float v = 0;
    for (const Face& f : m.faces) for (size_t i = 1; i + 1 < f.v.size(); ++i) v += dot(m.p(f.v[0]), cross(m.p(f.v[i]), m.p(f.v[i + 1]))) / 6.f;
    return v;
}

/** Tira as faces que ficaram sem corpo e os pontos que ninguém usa. [to]: o número novo de cada ponto (-1 = saiu). */
inline void tidy(Mesh& m, std::vector<int>* to = nullptr) {
    std::vector<Face> keep;
    for (Face& f : m.faces) {
        std::vector<int> v;
        for (const int i : f.v) if (v.empty() || v.back() != i) v.push_back(i);
        while (v.size() > 1 && v.front() == v.back()) v.pop_back();
        if (v.size() < 3 || std::set<int>(v.begin(), v.end()).size() != v.size()) continue;
        f.v = std::move(v);
        keep.push_back(std::move(f));
    }
    m.faces = std::move(keep);
    std::vector<int> now(m.at.size(), -1);
    std::vector<Vec> at;
    for (Face& f : m.faces) for (int& i : f.v) {
        int& n = now[static_cast<size_t>(i)];
        if (n < 0) { n = static_cast<int>(at.size()); at.push_back(m.p(i)); }
        i = n;
    }
    m.at = std::move(at);
    if (to) *to = std::move(now);
}

// ---------- formas prontas ----------
/** Uma volta de [n] pontos à altura [y]. */
inline int ring(Mesh& m, int n, float r, float y) {
    const int first = static_cast<int>(m.at.size());
    for (int i = 0; i < n; ++i) { const float a = 6.2831853f * static_cast<float>(i) / static_cast<float>(n); m.add({r * std::cos(a), y, -r * std::sin(a)}); }
    return first;
}
inline void band(Mesh& m, int low, int high, int n) { for (int i = 0; i < n; ++i) { const int j = (i + 1) % n; m.faces.push_back({{low + i, low + j, high + j, high + i}}); } }
inline void lid(Mesh& m, int first, int n, bool up) { Face f; for (int i = 0; i < n; ++i) f.v.push_back(first + (up ? i : n - 1 - i)); m.faces.push_back(f); }

inline Mesh cube(float s = 1.f) {
    Mesh m;
    const float h = s * 0.5f;
    for (int i = 0; i < 8; ++i) m.add({i & 1 ? h : -h, i & 2 ? h : -h, i & 4 ? h : -h});
    m.faces = {{{4, 5, 7, 6}}, {{1, 0, 2, 3}}, {{5, 1, 3, 7}}, {{0, 4, 6, 2}}, {{6, 7, 3, 2}}, {{0, 1, 5, 4}}};
    return m;
}
inline Mesh plane(float s = 1.f) { Mesh m; const float h = s * 0.5f; m.at = {{-h, 0, h}, {h, 0, h}, {h, 0, -h}, {-h, 0, -h}}; m.faces = {{{0, 1, 2, 3}}}; return m; }
inline Mesh disc(int n = 24, float r = 0.5f) { Mesh m; lid(m, ring(m, n, r, 0), n, true); return m; }
inline Mesh cylinder(int n = 24, float r = 0.5f, float h = 1.f) { Mesh m; const int a = ring(m, n, r, -h * 0.5f), b = ring(m, n, r, h * 0.5f); band(m, a, b, n); lid(m, a, n, false); lid(m, b, n, true); return m; }
inline Mesh cone(int n = 24, float r = 0.5f, float h = 1.f) {
    Mesh m;
    const int a = ring(m, n, r, -h * 0.5f), top = m.add({0, h * 0.5f, 0});
    for (int i = 0; i < n; ++i) m.faces.push_back({{a + i, a + (i + 1) % n, top}});
    lid(m, a, n, false);
    return m;
}
inline Mesh ball(int n = 24, int rows = 12, float r = 0.5f) {
    Mesh m;
    const int low = m.add({0, -r, 0});
    std::vector<int> at;
    for (int k = 1; k < rows; ++k) { const float a = 3.1415927f * static_cast<float>(k) / static_cast<float>(rows); at.push_back(ring(m, n, r * std::sin(a), -r * std::cos(a))); }
    const int top = m.add({0, r, 0});
    for (int i = 0; i < n; ++i) m.faces.push_back({{low, at.front() + (i + 1) % n, at.front() + i}});
    for (size_t k = 0; k + 1 < at.size(); ++k) band(m, at[k], at[k + 1], n);
    for (int i = 0; i < n; ++i) m.faces.push_back({{at.back() + i, at.back() + (i + 1) % n, top}});
    return m;
}
inline Mesh torus(int n = 32, int thick = 12, float r = 0.4f, float t = 0.14f) {
    Mesh m;
    for (int i = 0; i < n; ++i) for (int k = 0; k < thick; ++k) {
        const float a = 6.2831853f * static_cast<float>(i) / static_cast<float>(n), b = 6.2831853f * static_cast<float>(k) / static_cast<float>(thick), q = r + t * std::cos(b);
        m.add({q * std::cos(a), t * std::sin(b), -q * std::sin(a)});
    }
    for (int i = 0; i < n; ++i) for (int k = 0; k < thick; ++k) {
        const int j = (i + 1) % n, l = (k + 1) % thick;
        m.faces.push_back({{i * thick + k, j * thick + k, j * thick + l, i * thick + l}});
    }
    return m;
}

// ---------- ferramentas ----------
/** O que sai da beira das faces escolhidas: cada aresta (na volta da face) que não é de duas delas. */
inline std::vector<std::pair<int, int>> rim(const Mesh& m, const Web& web, const std::set<int>& sides) {
    std::vector<std::pair<int, int>> out;
    for (const int f : sides) {
        const std::vector<int>& v = m.faces[static_cast<size_t>(f)].v;
        for (size_t i = 0; i < v.size(); ++i) {
            const int a = v[i], b = v[(i + 1) % v.size()];
            const Few by = web.of(edge(a, b));
            if (std::count_if(by.begin(), by.end(), [&](int g) { return sides.count(g) != 0; }) < 2) out.push_back({a, b});
        }
    }
    return out;
}
/** Uma parede nova à volta das faces escolhidas, que ficam presas aos pontos de dentro. [now]: o ponto novo de cada ponto da beira. */
inline std::map<int, int> lift(Mesh& m, const Web& web, const std::set<int>& sides, bool shut) {
    const auto border = rim(m, web, sides);
    std::map<int, int> now;
    // uma folha solta, sem mais nada agarrado: fecha-se por trás, para dar um corpo
    std::map<int, int> group;
    for (const int f : sides) group[f] = -1;
    int groups = 0;
    std::vector<char> alone;
    for (auto& g : group) if (g.second < 0) {
        std::vector<int> go{g.first};
        g.second = groups;
        bool lone = true;
        while (!go.empty()) {
            const int f = go.back();
            go.pop_back();
            for (const int p : m.faces[static_cast<size_t>(f)].v) for (const int q : web.round[static_cast<size_t>(p)]) {
                const auto it = group.find(q);
                if (it == group.end()) lone = false; else if (it->second < 0) { it->second = groups; go.push_back(q); }
            }
        }
        alone.push_back(lone);
        ++groups;
    }
    std::vector<Face> back;
    if (shut) {
        std::set<int> open;
        for (const auto& e : border) open.insert(group[web.of(edge(e.first, e.second)).front()]);
        for (const auto& g : group) if (alone[static_cast<size_t>(g.second)] && open.count(g.second)) { Face f = m.faces[static_cast<size_t>(g.first)]; std::reverse(f.v.begin(), f.v.end()); back.push_back(f); }
    }
    const auto twin = [&](int i) { const auto it = now.find(i); if (it != now.end()) return it->second; const int n = m.add(m.p(i)); now[i] = n; return n; };
    if (!back.empty()) for (const auto& g : group) if (alone[static_cast<size_t>(g.second)]) for (const int i : m.faces[static_cast<size_t>(g.first)].v) twin(i);
    std::map<std::pair<int, int>, int> paint;
    for (const int f : sides) { const Face& s = m.faces[static_cast<size_t>(f)]; for (size_t i = 0; i < s.v.size(); ++i) paint[{s.v[i], s.v[(i + 1) % s.v.size()]}] = s.paint; }
    for (const auto& e : border) { const int a = twin(e.first), b = twin(e.second); m.faces.push_back({{e.first, e.second, b, a}, paint[e]}); }
    for (const int f : sides) for (int& i : m.faces[static_cast<size_t>(f)].v) if (const auto it = now.find(i); it != now.end()) i = it->second;
    m.faces.insert(m.faces.end(), back.begin(), back.end());
    return now;
}
/** O tamanho do que está escolhido, para as medidas virem à escala dele. */
inline float span(const Mesh& m, const std::set<int>& points) {
    if (points.empty()) return 0.f;
    Vec lo = m.p(*points.begin()), hi = lo;
    for (const int i : points) { const Vec& p = m.p(i); lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)}; hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)}; }
    return length(hi - lo);
}
/** Puxa as faces escolhidas para fora, com paredes à volta. */
inline Drive extrude(Mesh& m, const std::set<int>& sides) {
    Drive d;
    if (sides.empty()) return d;
    const Web web(m);
    std::map<int, Vec> up;
    std::map<int, std::vector<Vec>> faces;
    for (const int f : sides) { const Vec n = normal(m, m.faces[static_cast<size_t>(f)]); for (const int i : m.faces[static_cast<size_t>(f)].v) { up[i] = up[i] + n; faces[i].push_back(n); } }
    // num canto entre faces viradas para lados diferentes, o ponto anda mais, para as paredes ficarem com a mesma espessura
    for (auto& u : up) { const Vec w = way(u.second); float least = 1.f; for (const Vec& n : faces[u.first]) least = std::min(least, dot(w, n)); u.second = w * (1.f / std::max(0.35f, least)); }
    std::set<int> all;
    for (const auto& u : up) all.insert(u.first);
    const float size = span(m, all);
    const std::map<int, int> now = lift(m, web, sides, true);
    for (const auto& u : up) { const auto it = now.find(u.first); d.hold(m, it == now.end() ? u.first : it->second, u.second); }
    d.most = std::max(1e-4f, size * 1.5f); d.least = -d.most; d.start = size * 0.25f;
    return d;
}
/** Faz uma parede a sair das arestas de uma beira aberta. [out]: as arestas novas. */
inline Drive extrude(Mesh& m, const std::set<Edge>& lines, std::set<Edge>* out) {
    Drive d;
    const Web web(m);
    std::map<int, Vec> to;
    std::vector<std::array<int, 3>> open;  // na volta da face que lá está
    std::set<int> all;
    for (const Edge& e : lines) {
        const Few by = web.of(e);
        if (by.size() != 1) continue;
        const Face& f = m.faces[static_cast<size_t>(by[0])];
        for (size_t i = 0; i < f.v.size(); ++i) {
            const int a = f.v[i], b = f.v[(i + 1) % f.v.size()];
            if (edge(a, b) != e) continue;
            open.push_back({a, b, f.paint});
            const Vec w = way(cross(m.p(b) - m.p(a), normal(m, f)));
            to[a] = to[a] + w; to[b] = to[b] + w;
            all.insert(a); all.insert(b);
        }
    }
    if (open.empty()) return d;
    const float size = span(m, all);
    std::map<int, int> now;
    for (const auto& t : to) { now[t.first] = m.add(m.p(t.first)); d.hold(m, now[t.first], way(t.second)); }
    for (const auto& e : open) { m.faces.push_back({{e[1], e[0], now[e[0]], now[e[1]]}, e[2]}); if (out) out->insert(edge(now[e[0]], now[e[1]])); }
    d.most = std::max(1e-4f, size * 1.5f); d.least = -d.most; d.start = size * 0.5f;
    return d;
}
/** Uma moldura por dentro das faces escolhidas. */
inline Drive inset(Mesh& m, const std::set<int>& sides) {
    Drive d;
    if (sides.empty()) return d;
    const Web web(m);
    const auto border = rim(m, web, sides);
    if (border.empty()) return d;
    // para dentro, em cada aresta da beira: na face, a direito com ela
    std::map<int, std::vector<Vec>> in;
    std::map<std::pair<int, int>, int> owner;
    for (const int f : sides) { const std::vector<int>& v = m.faces[static_cast<size_t>(f)].v; for (size_t i = 0; i < v.size(); ++i) owner[{v[i], v[(i + 1) % v.size()]}] = f; }
    float most = 1e30f;
    for (const auto& e : border) {
        const Face& f = m.faces[static_cast<size_t>(owner[e])];
        const Vec w = way(cross(normal(m, f), m.p(e.second) - m.p(e.first)));
        in[e.first].push_back(w); in[e.second].push_back(w);
        most = std::min(most, dot(middle(m, f) - m.p(e.first), w));
    }
    std::map<int, Vec> to;
    for (const auto& i : in) {
        Vec s;
        for (const Vec& w : i.second) s = s + w;
        const Vec w = way(s);
        float least = 1.f;
        for (const Vec& q : i.second) least = std::min(least, dot(w, q));
        to[i.first] = w * (1.f / std::max(0.25f, least));
    }
    const std::map<int, int> now = lift(m, web, sides, false);
    for (const auto& t : to) if (const auto it = now.find(t.first); it != now.end()) d.hold(m, it->second, t.second);
    d.most = std::max(1e-4f, most * 0.98f); d.start = d.most * 0.3f;
    return d;
}

/** A bola que passa por estes pontos, pelos mínimos quadrados; falso se estão todos num plano ou se não fazem bola. */
inline bool sphere(const std::vector<Vec>& at, Vec* middle, float* radius) {
    double a[4][5] = {};
    for (const Vec& p : at) {
        const double q[5] = {2.0 * p.x, 2.0 * p.y, 2.0 * p.z, 1.0, static_cast<double>(dot(p, p))};
        for (size_t i = 0; i < 4; ++i) for (size_t k = 0; k < 5; ++k) a[i][k] += q[i] * q[k];
    }
    double big = 0;
    for (size_t i = 0; i < 4; ++i) big = std::max(big, std::fabs(a[i][i]));
    for (size_t i = 0; i < 4; ++i) {
        size_t top = i;
        for (size_t k = i + 1; k < 4; ++k) if (std::fabs(a[k][i]) > std::fabs(a[top][i])) top = k;
        if (std::fabs(a[top][i]) < big * 1e-5) return false;
        std::swap(a[i], a[top]);
        for (size_t k = 0; k < 4; ++k) if (k != i) { const double f = a[k][i] / a[i][i]; for (size_t j = i; j < 5; ++j) a[k][j] -= f * a[i][j]; }
    }
    *middle = {static_cast<float>(a[0][4] / a[0][0]), static_cast<float>(a[1][4] / a[1][1]), static_cast<float>(a[2][4] / a[2][2])};
    *radius = static_cast<float>(std::sqrt(std::max(0.0, a[3][4] / a[3][3] + static_cast<double>(dot(*middle, *middle)))));
    for (const Vec& p : at) if (std::fabs(length(p - *middle) - *radius) > *radius * 0.2f) return false;
    return *radius > 0;
}

/** Quantos degraus pode ter o chanfro destas arestas, até [want]; 0 = nem um. Cada um acrescenta uma tira por aresta, e nos cantos o quadrado deles. */
inline int bevelFit(const Mesh& m, const std::set<Edge>& lines, int want) {
    std::map<int, size_t> ends;
    for (const Edge& e : lines) { ++ends[e.first]; ++ends[e.second]; }
    double corners = 0;
    for (const auto& e : ends) if (e.second > 2) corners += static_cast<double>(e.second) * 0.25;
    for (int n = want; n > 0; --n) if (static_cast<double>(m.faces.size()) + static_cast<double>(lines.size()) * n + corners * n * n <= static_cast<double>(kRoom)) return n;
    return 0;
}
/**
 * Corta as arestas escolhidas: no lugar de cada uma nasce uma face, ou, com mais [steps] (1, ou um número par), uma curva com tantos degraus. Onde três ou mais
 * se encontram, o canto fica redondo. [out]: as faces novas.
 */
inline Drive bevel(Mesh& m, const std::set<Edge>& lines, std::set<int>* out = nullptr, int steps = 1) {
    Drive d;
    const Web web(m);
    std::set<Edge> cut;
    std::set<int> ends;
    for (const Edge& e : lines) if (web.of(e).size() == 2) { cut.insert(e); ends.insert(e.first); ends.insert(e.second); }
    if (cut.empty()) return d;
    std::map<std::pair<int, int>, int> along;   // (ponto, para onde): o ponto que desliza por essa aresta
    std::map<std::pair<int, int>, int> inner;   // (ponto, face): o ponto entre duas arestas cortadas
    std::map<int, std::vector<std::pair<int, int>>> loose;  // o que sobra à volta de cada ponto antigo
    std::map<int, int> from;                    // de que ponto antigo veio cada um novo
    float most = 1e30f;
    const auto fresh = [&](int v, Vec w) { const int i = m.add(m.p(v)); d.hold(m, i, w); from[i] = v; return i; };
    const auto sine = [&](Vec a, Vec b) { return std::max(0.2f, length(cross(a, b))); };
    // as arestas por onde se desliza são as que estão numa face ao lado de uma cortada
    const std::vector<Face> was = m.faces.all();
    for (const Face& f : was) for (size_t i = 0; i < f.v.size(); ++i) {
        const int v = f.v[i], a = f.v[(i + f.v.size() - 1) % f.v.size()], b = f.v[(i + 1) % f.v.size()];
        const bool ca = cut.count(edge(v, a)) != 0, cb = cut.count(edge(v, b)) != 0;
        if (ca == cb) continue;
        const int to = ca ? b : a, by = ca ? a : b;
        const Vec u = way(m.p(to) - m.p(v)), w = way(m.p(by) - m.p(v));
        const float k = 1.f / sine(u, w), room = length(m.p(to) - m.p(v)) * (ends.count(to) ? 0.5f : 1.f) / k;
        most = std::min(most, room);
        const auto it = along.find({v, to});
        if (it == along.end()) along[{v, to}] = fresh(v, u * k);
        else for (size_t q = 0; q < d.points.size(); ++q) if (d.points[q] == it->second) d.way[q] = u * std::max(k, length(d.way[q]));
    }
    std::vector<Face> now;
    std::map<std::pair<int, int>, std::array<int, 2>> beside;  // a aresta cortada, na volta da face: os pontos que lhe ficaram
    for (size_t n = 0; n < was.size(); ++n) {
        const Face& f = was[n];
        Face g;
        g.paint = f.paint;
        std::vector<std::array<int, 2>> corner;  // ao chegar e ao sair de cada canto
        for (size_t i = 0; i < f.v.size(); ++i) {
            const int v = f.v[i], a = f.v[(i + f.v.size() - 1) % f.v.size()], b = f.v[(i + 1) % f.v.size()];
            const bool ca = cut.count(edge(v, a)) != 0, cb = cut.count(edge(v, b)) != 0;
            const auto slid = [&](int to) { const auto it = along.find({v, to}); return it == along.end() ? v : it->second; };
            if (ca && cb) {
                const Vec u = way(m.p(a) - m.p(v)), w = way(m.p(b) - m.p(v));
                const float k = 1.f / sine(u, w);
                most = std::min(most, std::min(length(m.p(a) - m.p(v)), length(m.p(b) - m.p(v))) * 0.5f / k);
                const int p = fresh(v, (u + w) * k);
                corner.push_back({p, p});
            } else if (ca) { const int p = slid(b); corner.push_back({p, p}); }
            else if (cb) { const int p = slid(a); corner.push_back({p, p}); }
            else corner.push_back({slid(a), slid(b)});
        }
        for (size_t i = 0; i < f.v.size(); ++i) {
            g.v.push_back(corner[i][0]);
            if (corner[i][1] != corner[i][0]) { g.v.push_back(corner[i][1]); loose[f.v[i]].push_back({corner[i][0], corner[i][1]}); }
            const size_t j = (i + 1) % f.v.size();
            if (cut.count(edge(f.v[i], f.v[j]))) beside[{f.v[i], f.v[j]}] = {corner[i][1], corner[j][0]};
        }
        now.push_back(std::move(g));
    }
    const int first = static_cast<int>(now.size());
    // com degraus: os pontos da curva entre os dois lados do corte. Andam a direito com a medida, como os outros
    std::map<Edge, std::vector<int>> curves;
    std::set<size_t> caps;  // cantos que se fecham com uma face só
    std::map<int, Vec> ways;
    if (steps > 1) for (size_t i = 0; i < d.points.size(); ++i) ways[d.points[i]] = d.way[i];
    const auto spring = [&](int v, Vec w) { const int i = fresh(v, w); ways[i] = w; return i; };
    /** De [p] a [q], com as pontas. */
    const auto curve = [&](int v, int p, int q, const Edge& along_) {
        std::vector<int> o{p};
        if (p != q && steps > 1) {
            auto it = curves.find(edge(p, q));
            if (it == curves.end()) {
                const int a = std::min(p, q), b = std::max(p, q);
                const Vec wa = ways[a], wb = ways[b], u = way(m.p(along_.second) - m.p(along_.first)), k = u * ((dot(wa, u) + dot(wb, u)) * 0.5f);
                const float leg = 0.5f * (length(wa - k) + length(wb - k)), w = std::max(0.05f, std::min(1.f, 0.5f * length(wa - wb) / std::max(1e-9f, leg)));
                std::vector<int> in;
                for (int s = 1; s < steps; ++s) {
                    const float t = static_cast<float>(s) / static_cast<float>(steps), r = 1.f - t, x = r * r, y = 2.f * r * t * w, z = t * t;
                    in.push_back(spring(v, (wa * x + k * y + wb * z) * (1.f / (x + y + z))));
                }
                it = curves.emplace(edge(p, q), std::move(in)).first;
            }
            if (p < q) o.insert(o.end(), it->second.begin(), it->second.end()); else o.insert(o.end(), it->second.rbegin(), it->second.rend());
        }
        o.push_back(q);
        return o;
    };
    for (const Edge& e : cut) {
        const auto x = beside.find({e.first, e.second}), y = beside.find({e.second, e.first});
        if (x == beside.end() || y == beside.end()) continue;  // duas faces viradas ao contrário uma da outra
        const int a = x->second[0], b = x->second[1], c = y->second[1], z = y->second[0];
        const int paint = was[static_cast<size_t>(web.of(e)[0])].paint;
        const std::vector<int> near = curve(e.first, a, c, e), far = curve(e.second, b, z, e);
        const size_t n = std::max(near.size(), far.size());
        for (size_t i = 0; i + 1 < n; ++i) {  // de um lado pode não haver curva nenhuma, só um ponto
            const auto on = [&](const std::vector<int>& l, size_t k) { return l.size() == n ? l[k] : l[k == 0 ? 0 : l.size() - 1]; };
            now.push_back({{on(far, i), on(near, i), on(near, i + 1), on(far, i + 1)}, paint});
        }
        loose[e.first].push_back({a, c});
        loose[e.second].push_back({z, b});
    }
    // onde várias se encontram, fecha-se o buraco: dá-se a volta ao que ainda só tem uma face
    for (auto& l : loose) {
        std::multimap<int, int> next;
        for (const auto& e : l.second) if (std::find(l.second.begin(), l.second.end(), std::make_pair(e.second, e.first)) == l.second.end() && e.first != e.second) next.insert({e.second, e.first});
        while (!next.empty()) {
            Face f;
            f.paint = was[static_cast<size_t>(web.round[static_cast<size_t>(l.first)].front())].paint;
            const int start = next.begin()->first;
            int at = start;
            while (true) { const auto it = next.find(at); if (it == next.end()) break; f.v.push_back(at); at = it->second; next.erase(it); if (at == start) break; }
            if (at != start || f.v.size() < 3 || std::set<int>(f.v.begin(), f.v.end()).size() != f.v.size()) continue;
            const size_t k = f.v.size();
            bool round = steps > 1 && steps % 2 == 0;
            for (size_t i = 0; i < k && round; ++i) round = curves.count(edge(f.v[i], f.v[(i + 1) % k])) != 0;
            if (!round) { caps.insert(now.size()); now.push_back(std::move(f)); continue; }
            // o canto: uma grelha por cada ponta, que se encontram no meio, em cima da bola que passa pela beira
            const size_t h = static_cast<size_t>(steps) / 2;
            std::vector<std::vector<int>> side(k), spoke(k);
            std::vector<Vec> rim_;
            for (size_t i = 0; i < k; ++i) { side[i] = curve(l.first, f.v[i], f.v[(i + 1) % k], {0, 0}); for (const int q : side[i]) rim_.push_back(ways[q]); }
            Vec c, centre;
            for (size_t i = 0; i < k; ++i) c = c + ways[side[i][h]] * (1.f / static_cast<float>(k));
            float radius = 0;
            const bool ball = sphere(rim_, &centre, &radius) && length(c - centre) > radius * 0.05f;
            const auto out_ = [&](Vec w) { return ball ? centre + way(w - centre) * radius : w; };
            const int heart = spring(l.first, out_(c));
            const auto mix = [](Vec a, Vec b, float t) { return a * (1.f - t) + b * t; };
            for (size_t i = 0; i < k; ++i) { spoke[i] = {side[i][h]}; for (size_t s = 1; s < h; ++s) spoke[i].push_back(spring(l.first, out_(mix(ways[side[i][h]], ways[heart], static_cast<float>(s) / static_cast<float>(h))))); spoke[i].push_back(heart); }
            for (size_t i = 0; i < k; ++i) {
                const size_t j = (i + k - 1) % k;
                std::vector<std::vector<int>> grid(h + 1, std::vector<int>(h + 1));
                for (size_t s = 0; s <= h; ++s) { grid[s][0] = side[i][s]; grid[0][s] = side[j][2 * h - s]; grid[h][s] = spoke[i][s]; grid[s][h] = spoke[j][s]; }
                for (size_t x = 1; x < h; ++x) for (size_t y = 1; y < h; ++y) {
                    const float u = static_cast<float>(x) / static_cast<float>(h), w = static_cast<float>(y) / static_cast<float>(h);
                    const Vec flat = mix(ways[grid[0][y]], ways[grid[h][y]], u) + mix(ways[grid[x][0]], ways[grid[x][h]], w) - mix(mix(ways[grid[0][0]], ways[grid[h][0]], u), mix(ways[grid[0][h]], ways[grid[h][h]], u), w);
                    grid[x][y] = spring(l.first, out_(flat));
                }
                for (size_t x = 0; x < h; ++x) for (size_t y = 0; y < h; ++y) now.push_back({{grid[x][y], grid[x + 1][y], grid[x + 1][y + 1], grid[x][y + 1]}, f.paint});
            }
        }
    }
    // as faces que acabam numa curva ganham os pontos dela
    if (!curves.empty()) for (size_t at = 0; at < now.size(); ++at) {
        if (at >= static_cast<size_t>(first) && !caps.count(at)) continue;  // as da curva e as dos cantos redondos já os têm
        Face& f = now[at];
        const size_t n = f.v.size();
        bool any = false;
        for (size_t i = 0; i < n && !any; ++i) any = curves.count(edge(f.v[i], f.v[(i + 1) % n])) != 0;
        if (!any) continue;
        std::vector<int> v;
        for (size_t i = 0; i < n; ++i) {
            const int a = f.v[i], b = f.v[(i + 1) % n];
            v.push_back(a);
            if (const auto it = curves.find(edge(a, b)); it != curves.end()) { if (a < b) v.insert(v.end(), it->second.begin(), it->second.end()); else v.insert(v.end(), it->second.rbegin(), it->second.rend()); }
        }
        f.v = std::move(v);
    }
    if (out) for (int i = first; i < static_cast<int>(now.size()); ++i) out->insert(i);
    m.faces = std::move(now);
    d.most = std::max(1e-5f, most * 0.98f); d.start = d.most * 0.3f;
    return d;
}

/** As arestas atravessadas a partir de [e], de face de quatro lados em face de quatro lados; [round]: deu a volta. */
inline std::vector<std::pair<int, int>> across(const Mesh& m, const Web& web, Edge e, bool* round) {
    *round = false;
    std::vector<std::pair<int, int>> out{{e.first, e.second}};
    std::set<Edge> seen{e};
    const auto walk = [&](int side, std::pair<int, int> at, std::vector<std::pair<int, int>>* to) {
        while (side >= 0) {
            const std::vector<int>& v = m.faces[static_cast<size_t>(side)].v;
            if (v.size() != 4) return false;
            size_t i = 0;
            while (edge(v[i], v[(i + 1) % 4]) != edge(at.first, at.second)) ++i;
            // a do outro lado, com as pontas a par destas
            const std::pair<int, int> next = v[i] == at.first ? std::make_pair(v[(i + 3) % 4], v[(i + 2) % 4]) : std::make_pair(v[(i + 2) % 4], v[(i + 3) % 4]);
            const Edge k = edge(next.first, next.second);
            if (k == e) return true;
            if (!seen.insert(k).second) return false;
            to->push_back(next);
            int other = -1;
            for (const int q : web.of(k)) if (q != side) other = q;
            side = other;
            at = next;
        }
        return false;
    };
    const Few by = web.of(e);
    if (by.empty()) return out;
    *round = walk(by[0], out[0], &out);
    if (!*round && by.size() > 1) {
        std::vector<std::pair<int, int>> back;
        walk(by[1], out[0], &back);
        out.insert(out.begin(), back.rbegin(), back.rend());
    }
    return out;
}
/** Corta a peça em anel, a direito com a aresta [e], [many] vezes. A medida vai de -1 a 1: de uma ponta à outra. [out]: as arestas novas. */
inline Drive loopCut(Mesh& m, Edge e, std::set<Edge>* out = nullptr, int many = 1) {
    Drive d;
    const Web web(m);
    bool round = false;
    const auto way_ = across(m, web, e, &round);
    if (way_.size() < 2) return d;
    const float share = 1.f / static_cast<float>(many + 1);
    std::map<Edge, std::pair<int, std::vector<int>>> half;  // de que ponta se conta, e os pontos novos
    for (const auto& c : way_) {
        const Vec a = m.p(c.first), b = m.p(c.second);
        auto& h = half[edge(c.first, c.second)];
        if (!h.second.empty()) continue;
        h.first = c.first;
        for (int i = 1; i <= many; ++i) { h.second.push_back(m.add(a + (b - a) * (share * static_cast<float>(i)))); d.hold(m, h.second.back(), (b - a) * share); }
    }
    const auto cuts = [&](int a, int b) { const auto it = half.find(edge(a, b)); std::vector<int> o; if (it != half.end()) { o = it->second.second; if (it->second.first != a) std::reverse(o.begin(), o.end()); } return o; };
    const size_t faces = m.faces.size();
    for (size_t f = 0; f < faces; ++f) {
        const std::vector<int> v = m.faces[f].v;
        std::vector<size_t> on;
        for (size_t i = 0; i < v.size(); ++i) if (half.count(edge(v[i], v[(i + 1) % v.size()]))) on.push_back(i);
        if (on.empty()) continue;
        if (v.size() == 4 && on.size() == 2 && on[1] - on[0] == 2) {
            const size_t i = on[0];
            const int a = v[i], b = v[i + 1], c = v[(i + 2) % 4], z = v[(i + 3) % 4], paint = m.faces[f].paint;
            const std::vector<int> p = cuts(a, b), q = cuts(z, c);
            m.faces[f].v = {a, p[0], q[0], z};
            for (size_t k = 0; k < p.size(); ++k) {
                const bool last = k + 1 == p.size();
                m.faces.push_back({{p[k], last ? b : p[k + 1], last ? c : q[k + 1], q[k]}, paint});
                if (out) out->insert(edge(p[k], q[k]));
            }
        } else {  // onde o corte acaba, a face fica com mais uns cantos
            std::vector<int> w;
            for (size_t i = 0; i < v.size(); ++i) { w.push_back(v[i]); const std::vector<int> p = cuts(v[i], v[(i + 1) % v.size()]); w.insert(w.end(), p.begin(), p.end()); }
            m.faces[f].v = std::move(w);
        }
    }
    d.least = -0.98f; d.most = 0.98f; d.start = 0.f;
    return d;
}

/** Parte cada face escolhida em faces mais pequenas, uma por canto. */
inline void divide(Mesh& m, const std::set<int>& sides, std::set<int>* out = nullptr) {
    std::map<Edge, int> half;
    for (const int f : sides) {
        const std::vector<int>& v = m.faces[static_cast<size_t>(f)].v;
        for (size_t i = 0; i < v.size(); ++i) { const Edge e = edge(v[i], v[(i + 1) % v.size()]); if (!half.count(e)) half[e] = m.add((m.p(e.first) + m.p(e.second)) * 0.5f); }
    }
    std::vector<Face> now;
    for (size_t f = 0; f < m.faces.size(); ++f) {
        const Face& s = m.faces[f];
        const size_t n = s.v.size();
        if (!sides.count(static_cast<int>(f))) {
            Face g;
            g.paint = s.paint;
            for (size_t i = 0; i < n; ++i) { g.v.push_back(s.v[i]); if (const auto it = half.find(edge(s.v[i], s.v[(i + 1) % n])); it != half.end()) g.v.push_back(it->second); }
            now.push_back(std::move(g));
            continue;
        }
        const Vec c = middle(m, s);
        const int mid = m.add(c);
        for (size_t i = 0; i < n; ++i) {
            if (out) out->insert(static_cast<int>(now.size()));
            now.push_back({{s.v[i], half[edge(s.v[i], s.v[(i + 1) % n])], mid, half[edge(s.v[(i + n - 1) % n], s.v[i])]}, s.paint});
        }
    }
    m.faces = std::move(now);
}

/** Quantas faces teria a peça depois de partir estas. */
inline size_t dividedSize(const Mesh& m, const std::set<int>& sides) { size_t n = m.faces.size(); for (const int f : sides) n += m.faces.all()[static_cast<size_t>(f)].v.size() - 1; return n; }

/** Tira o que está escolhido; com pontos ou arestas, as faces que os usam. */
inline void erase(Mesh& m, const Pick& s) {
    std::vector<Face> keep;
    for (size_t f = 0; f < m.faces.size(); ++f) {
        const std::vector<int>& v = m.faces[f].v;
        bool go = s.sides.count(static_cast<int>(f)) != 0;
        for (size_t i = 0; i < v.size() && !go; ++i) go = s.points.count(v[i]) || s.lines.count(edge(v[i], v[(i + 1) % v.size()]));
        if (!go) keep.push_back(m.faces[f]);
    }
    m.faces = std::move(keep);
    tidy(m);
}
/** Junta os pontos num só, a meio deles. */
inline int merge(Mesh& m, const std::set<int>& points) {
    if (points.size() < 2) return -1;
    Vec c;
    for (const int i : points) c = c + m.p(i);
    const int one = *points.begin();
    m.p(one) = c * (1.f / static_cast<float>(points.size()));
    for (Face& f : m.faces) for (int& i : f.v) if (points.count(i)) i = one;
    std::vector<int> to;
    tidy(m, &to);
    return to[static_cast<size_t>(one)];
}
/** Faz uma face com o que está escolhido: fecha a beira a que as arestas pertencem, ou liga os pontos. Devolve-a, ou -1. */
inline int fill(Mesh& m, const Pick& s) {
    const Web web(m);
    std::map<int, int> next;  // a volta do buraco, ao contrário da face que lá está
    std::set<int> on = pointsOf(m, s);
    for (const auto& e : web.sides) if (e.second.size() == 1) {
        const std::vector<int>& v = m.faces[static_cast<size_t>(e.second[0])].v;
        for (size_t i = 0; i < v.size(); ++i) { const int a = v[i], b = v[(i + 1) % v.size()]; if (edge(a, b) == e.first) next[b] = a; }
    }
    for (const int start : on) {
        Face f;
        int at = start;
        while (next.count(at) && f.v.size() <= next.size()) { f.v.push_back(at); at = next[at]; if (at == start) break; }
        const bool whole = at == start && f.v.size() > 2 && std::set<int>(f.v.begin(), f.v.end()).size() == f.v.size();
        const bool wanted = whole && std::all_of(on.begin(), on.end(), [&](int i) { return std::find(f.v.begin(), f.v.end(), i) != f.v.end(); });
        if (!wanted) continue;
        if (!s.points.empty() && on.size() > 2 && on.size() < f.v.size()) break;  // escolheu só alguns: liga esses
        f.paint = m.faces[static_cast<size_t>(web.round[static_cast<size_t>(start)].front())].paint;
        m.faces.push_back(f);
        return static_cast<int>(m.faces.size()) - 1;
    }
    if (on.size() < 3 || on.size() > 64) return -1;
    // pela ordem em que estão à volta do meio deles
    Vec c, n;
    for (const int i : on) c = c + m.p(i);
    c = c * (1.f / static_cast<float>(on.size()));
    const std::vector<int> list(on.begin(), on.end());
    for (size_t i = 0; i < list.size() && length(n) < 1e-9f; ++i) for (size_t k = i + 1; k < list.size(); ++k) if (const Vec q = cross(m.p(list[i]) - c, m.p(list[k]) - c); length(q) > length(n)) n = q;
    n = way(n);
    if (length(n) < 0.5f) return -1;
    const Vec u = way(m.p(list[0]) - c), w = cross(n, u);
    std::vector<std::pair<float, int>> turn;
    for (const int i : list) { const Vec q = m.p(i) - c; turn.push_back({std::atan2(dot(q, w), dot(q, u)), i}); }
    std::sort(turn.begin(), turn.end());
    Face f;
    for (const auto& t : turn) f.v.push_back(t.second);
    int same = 0, against = 0;
    for (size_t i = 0; i < f.v.size(); ++i) {
        const int a = f.v[i], b = f.v[(i + 1) % f.v.size()];
        const Few by = web.of(edge(a, b));
        if (by.size() > 1) return -1;  // já lá há duas
        for (const int g : by) { const std::vector<int>& v = m.faces[static_cast<size_t>(g)].v; f.paint = m.faces[static_cast<size_t>(g)].paint; for (size_t k = 0; k < v.size(); ++k) { same += v[k] == a && v[(k + 1) % v.size()] == b; against += v[k] == b && v[(k + 1) % v.size()] == a; } }
    }
    if (same > against) std::reverse(f.v.begin(), f.v.end());
    m.faces.push_back(f);
    return static_cast<int>(m.faces.size()) - 1;
}
/** As faces escolhidas em grupos: as que se tocam por uma aresta ficam juntas. */
inline std::vector<std::set<int>> groups(const Mesh& m, const Web& web, const std::set<int>& sides) {
    std::vector<std::set<int>> out;
    std::set<int> left = sides;
    while (!left.empty()) {
        std::vector<int> go{*left.begin()};
        left.erase(left.begin());
        std::set<int> on;
        while (!go.empty()) {
            const int f = go.back();
            go.pop_back();
            on.insert(f);
            const std::vector<int>& v = m.faces[static_cast<size_t>(f)].v;
            for (size_t i = 0; i < v.size(); ++i) for (const int g : web.of(edge(v[i], v[(i + 1) % v.size()]))) if (left.erase(g)) go.push_back(g);
        }
        out.push_back(std::move(on));
    }
    return out;
}
/** Liga duas beiras com faces: duas faces (que se abrem) ou duas filas de arestas da beira, inteiras ou abertas. [out]: as faces novas. */
inline bool bridge(Mesh& m, const Pick& s, std::set<int>* out = nullptr) {
    struct Row { std::vector<int> v; bool ring = false; int paint = 0; };  // pela ordem da face que havia de tapar o buraco
    std::vector<Row> rows;
    const Web web(m);
    std::map<int, int> next, before;
    std::map<int, int> paint;
    if (!s.sides.empty()) {
        for (const auto& group : groups(m, web, s.sides)) for (const auto& e : rim(m, web, group)) {
            if (next.count(e.first) || before.count(e.second)) return false;
            next[e.first] = e.second; before[e.second] = e.first; paint[e.first] = m.faces[static_cast<size_t>(*group.begin())].paint;
        }
    } else for (const Edge& e : s.lines) {
        const Few by = web.of(e);
        if (by.size() != 1) return false;
        const Face& f = m.faces[static_cast<size_t>(by[0])];
        for (size_t i = 0; i < f.v.size(); ++i) {
            const int a = f.v[i], b = f.v[(i + 1) % f.v.size()];
            if (edge(a, b) != e) continue;
            if (next.count(b) || before.count(a)) return false;
            next[b] = a; before[a] = b; paint[b] = f.paint;
        }
    }
    while (!next.empty()) {
        int at = next.begin()->first;
        const int from = at;
        while (before.count(at)) { at = before[at]; if (at == from) break; }
        Row r;
        r.ring = before.count(at) != 0; r.paint = paint[at];
        const int start = at;
        while (true) {
            r.v.push_back(at);
            const auto it = next.find(at);
            if (it == next.end()) break;
            const int to = it->second;
            next.erase(it); before.erase(to);
            at = to;
            if (at == start) break;
        }
        rows.push_back(std::move(r));
    }
    if (rows.size() != 2 || rows[0].ring != rows[1].ring || rows[0].v.size() < (rows[0].ring ? 3u : 2u) || rows[1].v.size() < (rows[1].ring ? 3u : 2u)) return false;
    const std::vector<int>& a = rows[0].v;
    std::vector<int> b(rows[1].v.rbegin(), rows[1].v.rend());
    const bool ring = rows[0].ring;
    for (const int i : a) if (std::find(b.begin(), b.end(), i) != b.end()) return false;
    const size_t n = a.size(), k = b.size(), left = ring ? n : n - 1, right = ring ? k : k - 1;
    if (ring) {  // a volta que deixa as ligações mais curtas
        size_t best = 0;
        float least = -1;
        for (size_t o = 0; o < k; ++o) {
            float sum = 0;
            for (size_t i = 0; i < n; ++i) { const Vec d = m.p(a[i]) - m.p(b[(o + (i * k + n / 2) / n) % k]); sum += dot(d, d); }
            if (least < 0 || sum < least * 0.9999f) { least = sum; best = o; }
        }
        std::rotate(b.begin(), b.begin() + static_cast<std::ptrdiff_t>(best), b.end());
    }
    std::vector<Face> made;
    for (size_t i = 0, j = 0; i < left || j < right;) {
        // de um lado e do outro anda-se ao mesmo passo; quando um tem menos pontos, espera, e nasce um triângulo
        const float x = i < left ? static_cast<float>(i + 1) / static_cast<float>(left) : 2.f, y = j < right ? static_cast<float>(j + 1) / static_cast<float>(right) : 2.f, half = 0.5f / static_cast<float>(std::max(left, right));
        const bool p = x < y + half, q = y < x + half;
        Face f;
        f.paint = rows[0].paint;
        f.v.push_back(a[i % n]);
        if (p) f.v.push_back(a[(i + 1) % n]);
        if (q) f.v.push_back(b[(j + 1) % k]);
        f.v.push_back(b[j % k]);
        i += p; j += q;
        made.push_back(std::move(f));
    }
    Mesh now = m;
    if (!s.sides.empty()) { now.faces = {}; for (size_t f = 0; f < m.faces.size(); ++f) if (!s.sides.count(static_cast<int>(f))) now.faces.push_back(m.faces[f]); }
    const size_t first = now.faces.size();
    now.faces.insert(now.faces.end(), made.begin(), made.end());
    for (const auto& e : Web(now).sides) if (e.second.size() > 2) return false;  // já estavam ligadas por ali
    if (out) for (size_t f = first; f < now.faces.size(); ++f) out->insert(static_cast<int>(f));
    tidy(now);
    m = std::move(now);
    return true;
}
/** Tira as arestas, e as faces dos dois lados passam a ser uma só. Um ponto que fica a meio de uma aresta sai também. [out]: as faces que ficaram. */
inline bool dissolve(Mesh& m, const std::set<Edge>& lines, std::set<int>* out = nullptr) {
    const Web web(m);
    std::vector<int> boss(m.faces.size());
    for (size_t i = 0; i < boss.size(); ++i) boss[i] = static_cast<int>(i);
    const auto top = [&](int f) { while (boss[static_cast<size_t>(f)] != f) f = boss[static_cast<size_t>(f)] = boss[static_cast<size_t>(boss[static_cast<size_t>(f)])]; return f; };
    std::set<int> ends;
    for (const Edge& e : lines) if (const Few by = web.of(e); by.size() == 2) { boss[static_cast<size_t>(top(by[0]))] = top(by[1]); ends.insert(e.first); ends.insert(e.second); }
    std::map<int, std::vector<int>> group;
    for (size_t f = 0; f < boss.size(); ++f) group[top(static_cast<int>(f))].push_back(static_cast<int>(f));
    Mesh now;
    now.at = m.at;
    std::set<size_t> joined;
    for (const auto& g : group) {
        if (g.second.size() > 1) {
            std::map<int, int> next;
            size_t many = 0;
            bool plain = true;
            for (const int f : g.second) {
                const std::vector<int>& v = m.faces[static_cast<size_t>(f)].v;
                for (size_t i = 0; i < v.size(); ++i) {
                    const int a = v[i], b = v[(i + 1) % v.size()];
                    int mine = 0;
                    for (const int o : web.of(edge(a, b))) mine += top(o) == g.first;
                    if (mine > 1) continue;
                    ++many;
                    plain = plain && next.emplace(a, b).second;
                }
            }
            Face f;
            f.paint = m.faces[static_cast<size_t>(g.second[0])].paint;
            if (plain && !next.empty()) for (int at = next.begin()->first; f.v.size() < many;) { f.v.push_back(at); const auto it = next.find(at); if (it == next.end()) break; at = it->second; if (at == f.v[0]) break; }
            if (plain && f.v.size() == many && many > 2) { joined.insert(now.faces.size()); now.faces.push_back(std::move(f)); continue; }
        }
        for (const int f : g.second) now.faces.push_back(m.faces[static_cast<size_t>(f)]);  // não dava uma face só: fica como estava
    }
    if (joined.empty()) return false;
    {
        const Web after(now);
        std::map<int, int> many;
        for (const auto& e : after.sides) { if (ends.count(e.first.first)) ++many[e.first.first]; if (ends.count(e.first.second)) ++many[e.first.second]; }
        for (const auto& p : many) {
            if (p.second != 2) continue;
            const Few by = after.round[static_cast<size_t>(p.first)];
            if (std::any_of(by.begin(), by.end(), [&](int f) { return now.faces[static_cast<size_t>(f)].v.size() < 4; })) continue;
            for (const int f : by) { std::vector<int>& v = now.faces[static_cast<size_t>(f)].v; v.erase(std::remove(v.begin(), v.end(), p.first), v.end()); }
        }
    }
    for (const auto& e : Web(now).sides) if (e.second.size() > 2) return false;
    if (out) for (const size_t f : joined) out->insert(static_cast<int>(f));
    tidy(now);
    m = std::move(now);
    return true;
}
/** Tira estas faces da peça e devolve-as, noutra. */
inline Mesh part(Mesh& m, const std::set<int>& sides) {
    Mesh o;
    o.at = m.at;
    std::vector<Face> keep, go;
    for (size_t f = 0; f < m.faces.size(); ++f) (sides.count(static_cast<int>(f)) ? go : keep).push_back(m.faces[f]);
    m.faces = std::move(keep); o.faces = std::move(go);
    tidy(m); tidy(o);
    return o;
}
/** Junta [o] a esta peça, posta no lugar por [to]. */
inline void add(Mesh& m, const Mesh& o, const world::Mat& to) {
    const int first = static_cast<int>(m.at.size());
    for (const Vec& p : o.at) m.at.push_back(to.point(p));
    const bool over = dot(cross(to.way({1, 0, 0}), to.way({0, 1, 0})), to.way({0, 0, 1})) < 0;  // virada do avesso
    for (Face f : o.faces) { for (int& i : f.v) i += first; if (over) std::reverse(f.v.begin(), f.v.end()); m.faces.push_back(std::move(f)); }
}
/** Vira as faces do avesso. */
inline void flip(Mesh& m, const std::set<int>& sides) { for (const int f : sides) std::reverse(m.faces[static_cast<size_t>(f)].v.begin(), m.faces[static_cast<size_t>(f)].v.end()); }

/** As arestas em linha com [e]: segue a direito nos pontos com quatro. */
inline std::set<Edge> loopOf(const Mesh& m, const Web& web, Edge e) {
    std::set<Edge> out{e};
    for (const bool back : {false, true}) {
        int from = back ? e.second : e.first, at = back ? e.first : e.second;
        while (true) {
            const Few near = web.round[static_cast<size_t>(at)];
            if (near.size() != 4) break;
            std::set<int> busy;  // os pontos das faces que tocam na aresta por onde se veio
            for (const int f : web.of(edge(from, at))) busy.insert(m.faces[static_cast<size_t>(f)].v.begin(), m.faces[static_cast<size_t>(f)].v.end());
            int to = -1;
            for (const int f : near) { const std::vector<int>& v = m.faces[static_cast<size_t>(f)].v; for (size_t i = 0; i < v.size(); ++i) if (v[i] == at) for (const int q : {v[(i + 1) % v.size()], v[(i + v.size() - 1) % v.size()]}) if (!busy.count(q)) to = q; }
            if (to < 0 || !out.insert(edge(at, to)).second) break;
            from = at; at = to;
        }
    }
    return out;
}
inline std::set<Edge> loopOf(const Mesh& m, Edge e) { return loopOf(m, Web(m), e); }
/** As que estão em linha com qualquer uma destas. Quem está ao lado de quem conta-se uma vez para todas, e uma linha que já se seguiu não se torna a seguir. */
inline std::set<Edge> loopsOf(const Mesh& m, const std::set<Edge>& lines) {
    const Web web(m);
    std::set<Edge> out;
    for (const Edge& e : lines) if (!out.count(e)) { const std::set<Edge> l = loopOf(m, web, e); out.insert(l.begin(), l.end()); }
    return out;
}

// ---------- o que se vê ----------
/** A outra metade, ao espelho no eixo [axis] (0 x, 1 y, 2 z); o que toca no meio fica unido. */
inline Mesh mirrored(const Mesh& m, int axis) {
    Mesh o = m;
    const auto part = [axis](Vec& v) -> float& { return axis == 0 ? v.x : axis == 1 ? v.y : v.z; };
    std::set<int> all;
    for (int i = 0; i < static_cast<int>(m.at.size()); ++i) all.insert(i);
    const float near = std::max(1e-5f, span(m, all) * 1e-4f);
    std::vector<int> twin;
    for (size_t i = 0; i < m.at.size(); ++i) {
        Vec v = m.at[i];
        if (std::fabs(part(v)) <= near) { part(o.at[i]) = 0; twin.push_back(static_cast<int>(i)); continue; }
        part(v) = -part(v);
        twin.push_back(o.add(v));
    }
    std::vector<Face> both;
    for (const Face& f : m.faces) {
        if (std::all_of(f.v.begin(), f.v.end(), [&](int i) { return twin[static_cast<size_t>(i)] == i; })) continue;  // uma face no próprio espelho ficava lá dentro
        Face g = f;
        for (int& i : g.v) i = twin[static_cast<size_t>(i)];
        std::reverse(g.v.begin(), g.v.end());
        both.push_back(f);
        both.push_back(std::move(g));
    }
    o.faces = std::move(both);
    return o;
}
/**
 * A superfície lisa que passa por uma forma (Catmull-Clark), uma vez. Quem está ao lado de quem conta-se uma só vez: enquanto se arrastam pontos, as faces são as
 * mesmas e só se refazem os sítios. [flat]: parte as faces e deixa a forma como está.
 */
class Sleek {
public:
    explicit Sleek(const Mesh& m, bool flat = false) : of_(m.faces), points_(m.at.size()), web_(m), flat_(flat) {
        const int half = static_cast<int>(points_), mids = half + static_cast<int>(web_.sides.size());  // o meio da aresta k é o ponto half + k; o da face f, mids + f
        size_t corners = 0;
        for (const Face& f : of_.all()) corners += f.v.size();
        std::vector<Face> out;
        out.reserve(corners);
        std::vector<int> mean;
        int c = mids;
        for (const Face& s : of_.all()) {
            const size_t n = s.v.size();
            mean.resize(n);
            for (size_t i = 0; i < n; ++i) mean[i] = half + web_.find(edge(s.v[i], s.v[(i + 1) % n]))->id;
            for (size_t i = 0; i < n; ++i) out.push_back({{s.v[i], mean[i], c, mean[(i + n - 1) % n]}, s.paint});
            ++c;
        }
        faces_ = Faces(std::move(out));
    }
    bool fits(const Mesh& m) const { return m.at.size() == points_ && of_.same(m.faces); }
    Mesh operator()(const Mesh& m) const {
        const Faces& in = of_;
        const size_t half = points_;
        Mesh o;
        o.faces = faces_;
        o.at.resize(half + web_.sides.size() + in.size());
        Vec* const mid = o.at.data() + half + web_.sides.size();
        for (size_t f = 0; f < in.size(); ++f) mid[f] = middle(m, in[f]);
        std::vector<Vec> sum(half), rimSum(half);
        std::vector<int> many(half), rims(half);
        for (const auto& e : web_.sides) {
            const size_t a = static_cast<size_t>(e.first.first), b = static_cast<size_t>(e.first.second);
            const Vec c = (m.at[a] + m.at[b]) * 0.5f;
            const bool open = flat_ || e.second.size() != 2;
            o.at[half + static_cast<size_t>(e.id)] = open ? c : (c * 2.f + mid[static_cast<size_t>(e.second[0])] + mid[static_cast<size_t>(e.second[1])]) * 0.25f;
            for (const size_t i : {a, b}) { sum[i] = sum[i] + c; ++many[i]; if (open) { rimSum[i] = rimSum[i] + c; ++rims[i]; } }
        }
        for (size_t i = 0; i < half; ++i) {
            if (flat_) { o.at[i] = m.at[i]; continue; }
            if (rims[i]) { o.at[i] = rims[i] == 2 ? rimSum[i] * 0.25f + m.at[i] * 0.5f : m.at[i]; continue; }
            const float n = static_cast<float>(many[i]);
            if (n < 3) { o.at[i] = m.at[i]; continue; }
            Vec q;
            for (const int f : web_.round[i]) q = q + mid[static_cast<size_t>(f)];
            o.at[i] = (q * (1.f / static_cast<float>(web_.round[i].size())) + sum[i] * (2.f / n) + m.at[i] * (n - 3.f)) * (1.f / n);
        }
        return o;
    }

private:
    Faces of_, faces_;
    size_t points_;
    Web web_;
    bool flat_;
};
inline Mesh smoothed(const Mesh& m, bool flat = false) { return Sleek(m, flat)(m); }

/** A partir de que ângulo uma esquina é viva (uns 44 graus, em cosseno): a luz não passa, e a forma não se arredonda. */
constexpr float kSharp = 0.72f;
/**
 * A forma redonda que a luz já fazia parecer: parte cada face e leva os pontos novos para a curva que passa pelas normais. Uma bola de poucas faces fica
 * uma bola; as esquinas vivas ficam vivas, e a beira de um cilindro fica um círculo.
 */
inline Mesh rounded(const Mesh& m) {
    const Web web(m);
    std::vector<Vec> n(m.faces.size());
    std::vector<float> area(m.faces.size());
    for (size_t f = 0; f < m.faces.size(); ++f) n[f] = normal(m, m.faces[f], &area[f]);
    // a normal deste canto, só com as faces que fazem curva com esta
    const auto corner = [&](size_t f, int i) { Vec w; for (const int g : web.round[static_cast<size_t>(i)]) if (dot(n[static_cast<size_t>(g)], n[f]) > kSharp) w = w + n[static_cast<size_t>(g)] * area[static_cast<size_t>(g)]; return way(w); };
    const int half = static_cast<int>(m.at.size());
    std::vector<Vec> bulge(web.sides.size());
    Mesh o;
    o.at = m.at;
    o.at.resize(m.at.size() + web.sides.size());
    std::vector<Vec> mid(m.faces.size());
    for (size_t f = 0; f < m.faces.size(); ++f) {
        const std::vector<int>& v = m.faces[f].v;
        std::vector<Vec> own;
        for (const int i : v) own.push_back(corner(f, i));
        Vec sum;
        for (size_t i = 0; i < v.size(); ++i) {
            const size_t j = (i + 1) % v.size();
            const Vec d = m.p(v[j]) - m.p(v[i]), b = (own[j] * dot(d, own[j]) - own[i] * dot(d, own[i])) * 0.125f;
            sum = sum + b;
            Vec& most = bulge[static_cast<size_t>(web.find(edge(v[i], v[j]))->id)];
            if (dot(b, b) > dot(most, most)) most = b;
        }
        mid[f] = middle(m, m.faces[f]) + sum * ((v.size() == 3 ? 4.f / 3.f : 2.f) / static_cast<float>(v.size()));
    }
    for (const auto& e : web.sides) o.p(half + e.id) = (m.p(e.first.first) + m.p(e.first.second)) * 0.5f + bulge[static_cast<size_t>(e.id)];
    for (size_t f = 0; f < m.faces.size(); ++f) {
        const std::vector<int>& v = m.faces[f].v;
        const size_t k = v.size();
        const int c = o.add(mid[f]);
        for (size_t i = 0; i < k; ++i) o.faces.push_back({{v[i], half + web.find(edge(v[i], v[(i + 1) % k]))->id, c, half + web.find(edge(v[(i + k - 1) % k], v[i]))->id}, m.faces[f].paint});
    }
    return o;
}

/** Os triângulos de uma face, mesmo que tenha reentrâncias. */
inline void triangles(const Mesh& m, const Face& f, std::vector<std::array<int, 3>>* out) {
    if (f.v.size() == 3) { out->push_back({f.v[0], f.v[1], f.v[2]}); return; }
    const Vec n = normal(m, f);
    const auto turn = [&](int a, int b, int c) { return dot(n, cross(m.p(b) - m.p(a), m.p(c) - m.p(b))); };
    if (f.v.size() == 4) {
        const std::vector<int>& v = f.v;
        const bool other = turn(v[0], v[1], v[2]) <= 0 || turn(v[2], v[3], v[0]) <= 0;
        if (other) { out->push_back({v[1], v[2], v[3]}); out->push_back({v[1], v[3], v[0]}); } else { out->push_back({v[0], v[1], v[2]}); out->push_back({v[0], v[2], v[3]}); }
        return;
    }
    // corta-se um canto de cada vez, o que fizer o triângulo menos fino. Só os dois ao lado do que saiu mudam de nota: uma face com centenas de cantos não pode parar a app
    std::vector<int> v = f.v;
    std::vector<float> mark(v.size());
    const auto judge = [&](size_t i) {
        const size_t k = v.size();
        const int a = v[(i + k - 1) % k], b = v[i], c = v[(i + 1) % k];
        const float t = turn(a, b, c);
        if (t <= 0) return -1.f;
        for (const int q : v) if (q != a && q != b && q != c && turn(a, b, q) >= 0 && turn(b, c, q) >= 0 && turn(c, a, q) >= 0) return -1.f;
        return t / std::max(1e-20f, dot(m.p(a) - m.p(c), m.p(a) - m.p(c)));
    };
    const auto all = [&] { for (size_t i = 0; i < v.size(); ++i) mark[i] = judge(i); };
    all();
    for (bool fresh = true; v.size() > 3;) {
        const size_t k = v.size();
        size_t best = static_cast<size_t>(std::max_element(mark.begin(), mark.end()) - mark.begin());
        if (mark[best] < 0) {  // o que tapava os outros pode já ter saído
            if (!fresh) { all(); fresh = true; continue; }
            best = 0;
        }
        out->push_back({v[(best + k - 1) % k], v[best], v[(best + 1) % k]});
        v.erase(v.begin() + static_cast<std::ptrdiff_t>(best));
        mark.erase(mark.begin() + static_cast<std::ptrdiff_t>(best));
        const size_t n = v.size(), next = best % n, last = (best + n - 1) % n;
        mark[next] = judge(next); mark[last] = judge(last);
        fresh = false;
    }
    out->push_back({v[0], v[1], v[2]});
}

}  // namespace studio::solid
