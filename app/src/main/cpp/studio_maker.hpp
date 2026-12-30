// Uma cena 3D que se está a fazer: os objetos (cada um uma peça de studio_solid.hpp no seu lugar), os materiais, a vista, o desfazer e o ficheiro. Sem
// ecrã. Uma cópia da cena é barata, porque as peças são partilhadas até alguém mexer nelas: é assim que se desfaz.
#pragma once
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "studio_fabric.hpp"
#include "studio_light.hpp"
#include "studio_print.hpp"
#include "studio_key3d.hpp"
#include "studio_scenery.hpp"
#include "studio_solid.hpp"
#include "studio_world.hpp"

namespace studio::maker {

using solid::Mesh;
using world::Mat;
using world::Place;
using world::Vec;

/** De que é feita uma face. */
struct Paint {
    uint32_t color = 0xC9CCD6;                       // 0xRRGGBB, cor de ecrã
    int metal = 0, rough = 55, glow = 0, clear = 0;  // 0 a 100
    int skin = 0, size = 50;                         // a textura (studio_fabric.hpp) e o tamanho dela
    print::Print print;                              // ou uma imagem do telemóvel, no lugar da textura
    bool operator==(const Paint& o) const { return print == o.print && color == o.color && metal == o.metal && rough == o.rough && glow == o.glow && clear == o.clear && skin == o.skin && size == o.size; }
    bool operator!=(const Paint& o) const { return !(*this == o); }
};
struct Thing {
    int64_t id = 0;
    std::string name;
    Place place;
    std::shared_ptr<const Mesh> mesh;
    int soft = 0;        // quantas vezes se alisa ao mostrar (0 a 3): a peça que se mexe continua a simples
    int mirror = 0;      // os eixos com espelho, um por bit (1 x, 2 y, 4 z)
    bool round = false;  // luz contínua por cima das faces
    bool hidden = false;
    std::shared_ptr<const std::vector<uint8_t>> mask;  // o que está protegido ao esculpir, por ponto; só vale se forem tantos como os da peça
    key3d::Keys keys;    // a animação dele; com keyframes, [place] é onde está no instante que se vê
    int64_t parent = 0;  // a quem está preso: vai com ele. 0 = a ninguém
    Place local;         // preso: onde está em relação a ele; e é disso que falam os keyframes
};
/**
 * De um lugar contado a partir de [p] para o mundo, e o contrário. Quem está preso anda, roda e cresce com o outro. Se o outro só estica para um
 * lado, quem lhe está preso acompanha a ponta mas não se deforma: conta a medida do meio das três, que esticar um eixo não muda.
 */
inline float bulk(const Place& p) { const float a = std::fabs(p.size.x), b = std::fabs(p.size.y), c = std::fabs(p.size.z); return std::max(1e-6f, std::max(std::min(a, b), std::min(std::max(a, b), c))); }
inline Place compose(const Place& p, const Place& l) { return {p.at + key3d::way(p.turn, {l.at.x * p.size.x, l.at.y * p.size.y, l.at.z * p.size.z}), key3d::times(p.turn, l.turn), l.size * bulk(p)}; }
inline world::Turn turned(world::Turn q) { return {-q.x, -q.y, -q.z, q.w}; }
inline Place relative(const Place& p, const Place& w) {
    const Vec d = key3d::way(turned(p.turn), w.at - p.at);
    const auto by = [](float v, float k) { return std::fabs(k) < 1e-6f ? 0.f : v / k; };
    return {{by(d.x, p.size.x), by(d.y, p.size.y), by(d.z, p.size.z)}, key3d::times(turned(p.turn), w.turn), w.size * (1.f / bulk(p))};
}
constexpr int kSoftest = 3;
/** De onde se olha: à volta de um ponto. */
struct Eye {
    Vec to{0, 0.35f, 0};
    float turn = -0.6f, tilt = 0.45f, far = 4.5f;  // de um lado onde o sol faz diferença entre as faces
    bool flat = false;  // sem perspetiva
};
struct Scene {
    std::vector<Thing> things;
    std::vector<Paint> paints{Paint{}};
    int64_t next = 1;
    key3d::Sights sights;           // a câmara do filme
    int fps = 24, length = 120;     // quanto dura, em frames
    int mood = 0;                   // o ambiente de luz
    bool sky = false, cinema = false;
    bool animated() const { return !sights.empty() || std::any_of(things.begin(), things.end(), [](const Thing& t) { return !t.keys.empty(); }); }
    /** O último frame marcado. */
    int last() const { int n = sights.empty() ? 0 : sights.back().at; for (const Thing& t : things) if (!t.keys.empty()) n = std::max(n, t.keys.back().at); return n; }
    /** Leva cada objeto para onde está no frame [t]. */
    void pose(float t) {
        for (Thing& i : things) if (!i.keys.empty()) (i.parent ? i.local : i.place) = key3d::at(i.keys, t);
        follow();
    }
    /** Os que estão presos vão para onde lhes toca, com aqueles a quem estão presos. */
    void follow() {
        std::set<int64_t> done;
        const std::function<void(Thing&)> sit = [&](Thing& t) {
            if (!t.parent || !done.insert(t.id).second) return;
            if (Thing* p = find(t.parent)) { sit(*p); t.place = compose(p->place, t.local); }
        };
        for (Thing& t : things) sit(t);
    }
    /** O lugar de [t] no mundo foi mudado à mão: acerta-se o que ele guarda. */
    void sit(Thing* t) const { if (const Thing* p = t->parent ? find(t->parent) : nullptr) t->local = relative(p->place, t->place); }
    /** Onde [t] está no frame [f], sem mexer em nada. */
    Place where(const Thing& t, float f) const {
        const Place l = !t.keys.empty() ? key3d::at(t.keys, f) : t.parent ? t.local : t.place;
        const Thing* p = t.parent ? find(t.parent) : nullptr;
        return p ? compose(where(*p, f), l) : l;
    }
    bool under(const Thing& t, int64_t who) const { for (const Thing* p = &t; p && p->parent; p = find(p->parent)) if (p->parent == who) return true; return false; }
    bool under(const Thing& t, const std::set<int64_t>& who) const { for (const Thing* p = &t; p && p->parent; p = find(p->parent)) if (who.count(p->parent)) return true; return false; }
    /** Mexe-se, ou por si ou com aquele a quem está preso? */
    bool moves(const Thing& t) const { for (const Thing* p = &t; p; p = p->parent ? find(p->parent) : nullptr) if (!p->keys.empty()) return true; return false; }
    /** Prende [who] a [to] (0 = solta-o), sem que ele mude de sítio em nenhum keyframe. false = não pode ser. */
    bool attach(int64_t who, int64_t to) {
        Thing* t = find(who);
        const Thing* p = to ? find(to) : nullptr;
        if (!t || who == to || t->parent == to || (to && (!p || under(*p, who)))) return false;
        key3d::Keys keys = t->keys;
        for (key3d::Key& k : keys) {
            const float f = static_cast<float>(k.at);
            const Place w = where(*t, f);
            if (const Thing* old = t->parent ? find(t->parent) : nullptr) k.axis = world::unit(key3d::way(where(*old, f).turn, k.axis));
            const Place at = p ? where(*p, f) : Place{};
            k.place = p ? relative(at, w) : w;
            if (p) k.axis = world::unit(key3d::way(turned(at.turn), k.axis));
        }
        t->keys = std::move(keys);
        t->parent = to;
        if (p) t->local = relative(p->place, t->place);
        return true;
    }
    /** Muda [t] no mundo com [f], e a animação dele toda com ele. [spin]: quanto isso o roda. */
    template <class F> void rework(Thing* t, F&& f, world::Turn spin = {}) {
        const Thing* p = t->parent ? find(t->parent) : nullptr;
        const Place base = p ? p->place : Place{};
        f(t->place);
        if (p) t->local = relative(base, t->place);
        for (key3d::Key& k : t->keys) {
            Place w = p ? compose(base, k.place) : k.place;
            f(w);
            k.place = p ? relative(base, w) : w;
            const world::Turn way = p ? key3d::times(turned(base.turn), key3d::times(spin, base.turn)) : spin;
            k.axis = world::unit(key3d::way(way, k.axis));
        }
    }
    /** Tira estes objetos; quem lhes estava preso fica onde está, preso ao que sobra acima. */
    void erase(const std::set<int64_t>& gone) {
        for (Thing& t : things) while (!gone.count(t.id) && t.parent && gone.count(t.parent)) attach(t.id, find(t.parent)->parent);
        things.erase(std::remove_if(things.begin(), things.end(), [&](const Thing& t) { return gone.count(t.id) != 0; }), things.end());
    }
    Thing* find(int64_t id) { for (Thing& t : things) if (t.id == id) return &t; return nullptr; }
    const Thing* find(int64_t id) const { return const_cast<Scene*>(this)->find(id); }
    /** O número deste material; se ainda não há, faz-se. */
    int paint(const Paint& p) {
        const auto it = std::find(paints.begin(), paints.end(), p);
        if (it != paints.end()) return static_cast<int>(it - paints.begin());
        paints.push_back(p);
        return static_cast<int>(paints.size()) - 1;
    }
    Paint of(int i) const { return i >= 0 && static_cast<size_t>(i) < paints.size() ? paints[static_cast<size_t>(i)] : Paint{}; }
};
constexpr int kFastest = 60, kSlowest = 1;
/** Muda as imagens por segundo sem mudar o tempo de nada. */
inline void pace(Scene* scene, int fps) {
    Scene& s = *scene;
    const float by = static_cast<float>(fps) / static_cast<float>(s.fps);
    for (Thing& t : s.things) key3d::stretch(t.keys, by);
    key3d::stretch(s.sights, by);
    s.length = std::max(s.last(), std::max(1, std::min(key3d::kLongest, static_cast<int>(std::lround(static_cast<float>(s.length) * by)))));
    s.fps = fps;
}
/** Deita fora os materiais que já ninguém usa. */
inline void tidy(Scene& s) {
    std::set<int> used;
    for (const Thing& t : s.things) { int last = -1; for (const solid::Face& f : t.mesh->faces) if (f.paint != last) used.insert(last = f.paint); }
    if (used.size() == s.paints.size() || used.empty()) return;
    std::map<int, int> to;
    std::vector<Paint> now;
    for (const int i : used) { to[i] = static_cast<int>(now.size()); now.push_back(s.of(i)); }
    for (Thing& t : s.things) {
        if (std::all_of(t.mesh->faces.begin(), t.mesh->faces.end(), [&](const solid::Face& f) { return to[f.paint] == f.paint; })) continue;
        Mesh m = *t.mesh;
        for (solid::Face& f : m.faces) f.paint = to[f.paint];
        t.mesh = std::make_shared<const Mesh>(std::move(m));
    }
    s.paints = std::move(now);
}

// ---------- o que se vê ----------
constexpr size_t kSleekest = 100000;  // até quantas faces se alisa: cada vez são quatro vezes mais
using Steps = std::vector<std::shared_ptr<const solid::Sleek>>;
/** A peça com os espelhos e já alisada. [steps]: as contas da última vez, que servem enquanto as faces forem as mesmas. */
inline Mesh shown(const Thing& t, Steps* steps = nullptr) {
    Mesh m = *t.mesh;
    for (int a = 0; a < 3; ++a) if (t.mirror >> a & 1) m = solid::mirrored(m, a);
    size_t k = 0;
    for (; k < static_cast<size_t>(t.soft) && m.faces.size() * 4 <= kSleekest; ++k) {
        if (!steps) { m = solid::smoothed(m); continue; }
        if (k == steps->size()) steps->push_back(nullptr);
        std::shared_ptr<const solid::Sleek>& s = (*steps)[k];
        if (!s || !s->fits(m)) s = std::make_shared<const solid::Sleek>(m);
        m = (*s)(m);
    }
    if (steps) steps->resize(k);
    return m;
}
/** Quantas vezes ainda se pode alisar esta peça. */
inline int softest(const Thing& t) {
    size_t n = t.mesh->faces.size();
    for (int a = 0; a < 3; ++a) if (t.mirror >> a & 1) n *= 2;
    int k = 0;
    while (k < 8 && n * 4 <= kSleekest) { n *= 4; ++k; }
    return k;
}
/** O espelho e o alisar deixam de ser um efeito: passam a fazer parte da peça. */
inline void bake(Thing* t) {
    if (!t->mirror && !t->soft) return;
    t->mesh = std::make_shared<const Mesh>(shown(*t));
    t->round = t->round || t->soft > 0;
    t->mirror = t->soft = 0;
    t->mask.reset();
}
/** Pousa o objeto no chão, sem o rodar. */
inline void ground(Scene* s, Thing* t) {
    const Mesh m = shown(*t);
    const Mat to = t->place.matrix();
    float low = 1e30f;
    for (const Vec& p : m.at) low = std::min(low, to.point(p).y);
    if (!m.at.empty()) s->rework(t, [&](Place& p) { p.at.y -= low; });
}
/**
 * Muda o ponto de apoio de [t] (por onde ele roda e estica) para [at], no mundo. A forma não sai do sítio: anda ela dentro do objeto ao contrário.
 */
inline void pivot(Scene* s, Thing* t, Vec at) {
    const Vec by = world::inverse(t->place.matrix()).point(at);
    if (dot(by, by) < 1e-12f) return;
    if (t->mirror) bake(t);  // o espelho é pelo ponto de apoio: passa a ser a forma que já se via
    Mesh m = *t->mesh;
    for (Vec& p : m.at) p = p - by;
    t->mesh = std::make_shared<const Mesh>(std::move(m));
    const Thing* over = t->parent ? s->find(t->parent) : nullptr;
    t->place.at = t->place.matrix().point(by);
    s->sit(t);
    for (key3d::Key& k : t->keys) {
        if (!over) { k.place.at = k.place.matrix().point(by); continue; }
        const Place base = s->where(*over, static_cast<float>(k.at));  // o tamanho dele nesse instante, que pode não ser o de agora
        Place w = compose(base, k.place);
        w.at = w.matrix().point(by);
        k.place = relative(base, w);
    }
    for (Thing& o : s->things) if (o.parent == t->id) { o.local.at = o.local.at - by; for (key3d::Key& k : o.keys) k.place.at = k.place.at - by; }
}
/** Junta estes objetos no primeiro deles; o ponto de apoio é o dele. Devolve quem ficou, ou 0. */
inline int64_t unite(Scene* s, const std::set<int64_t>& on) {
    Thing* one = nullptr;
    Mesh all;
    Mat back;
    bool round = false;
    std::set<int64_t> gone;
    for (Thing& t : s->things) {
        if (!on.count(t.id)) continue;
        bake(&t);
        round = round || t.round;
        if (!one) { one = &t; all = *t.mesh; back = world::inverse(t.place.matrix()); continue; }
        solid::add(all, *t.mesh, back * t.place.matrix());
        gone.insert(t.id);
    }
    if (gone.empty() || !solid::sound(all)) return 0;
    one->mesh = std::make_shared<const Mesh>(std::move(all));
    one->round = round;
    one->mask.reset();
    const int64_t id = one->id;
    s->attach(id, 0);
    for (Thing& t : s->things) if (!gone.count(t.id) && gone.count(t.parent)) s->attach(t.id, id);
    s->erase(gone);
    return id;
}
/** A partir de quantas faces uma peça é de esculpir: a luz faz-se por ponto, sem procurar esquinas, e não se mostram as linhas todas. */
constexpr size_t kFine = 6000;
/** O mesmo que [drawn] para uma peça fina e lisa: cada ponto vai uma vez só. */
inline world::Mesh fine(const Mesh& m) {
    std::vector<Vec> n(m.at.size());
    for (const solid::Face& f : m.faces) {
        Vec w;
        for (size_t i = 0; i < f.v.size(); ++i) w = w + cross(m.p(f.v[i]), m.p(f.v[(i + 1) % f.v.size()]));
        for (const int i : f.v) n[static_cast<size_t>(i)] = n[static_cast<size_t>(i)] + w;
    }
    for (Vec& v : n) v = world::unit(v);
    struct Made { world::Part part; std::vector<int> at; };
    std::map<int, Made> parts;
    std::vector<std::array<int, 3>> tri;
    for (const solid::Face& f : m.faces) {
        Made& p = parts[f.paint];
        if (p.at.empty()) { p.at.assign(m.at.size(), -1); p.part.material = f.paint; }
        tri.clear();
        solid::triangles(m, f, &tri);
        for (const auto& t : tri) for (const int i : t) {
            int& k = p.at[static_cast<size_t>(i)];
            if (k < 0) { k = static_cast<int>(p.part.at.size()); p.part.at.push_back(m.p(i)); p.part.normal.push_back(n[static_cast<size_t>(i)]); }
            p.part.index.push_back(static_cast<uint32_t>(k));
        }
    }
    world::Mesh o;
    for (auto& p : parts) o.parts.push_back(std::move(p.second.part));
    return o;
}
/** Em triângulos, uma parte por material. [round]: a luz passa de face em face, menos nas esquinas vivas. */
inline world::Mesh drawn(const Mesh& m, bool round) {
    if (round && m.faces.size() >= kFine) return fine(m);
    std::vector<Vec> n(m.faces.size());
    std::vector<float> area(m.faces.size());
    std::vector<std::vector<int>> by(round ? m.at.size() : 0);
    for (size_t f = 0; f < m.faces.size(); ++f) {
        n[f] = solid::normal(m, m.faces[f], &area[f]);
        if (round) for (const int i : m.faces[f].v) by[static_cast<size_t>(i)].push_back(static_cast<int>(f));
    }
    std::map<int, world::Part> parts;
    std::vector<std::array<int, 3>> tri;
    std::map<int, uint32_t> corner;
    for (size_t f = 0; f < m.faces.size(); ++f) {
        world::Part& p = parts[m.faces[f].paint];
        p.material = m.faces[f].paint;
        corner.clear();
        for (const int i : m.faces[f].v) {
            Vec w = n[f];
            if (round) { w = {}; for (const int g : by[static_cast<size_t>(i)]) if (dot(n[static_cast<size_t>(g)], n[f]) > solid::kSharp) w = w + n[static_cast<size_t>(g)] * area[static_cast<size_t>(g)]; w = world::unit(w); }
            corner[i] = static_cast<uint32_t>(p.at.size());
            p.at.push_back(m.p(i));
            p.normal.push_back(w);
        }
        tri.clear();
        solid::triangles(m, m.faces[f], &tri);
        for (const auto& t : tri) for (const int i : t) p.index.push_back(corner[i]);
    }
    world::Mesh o;
    for (auto& p : parts) if (!p.second.index.empty()) o.parts.push_back(std::move(p.second));
    return o;
}
inline world::Material material(const Paint& p) {
    world::Material m;
    for (size_t k = 0; k < 3; ++k) m.color[k] = world::light(static_cast<float>(p.color >> (16 - 8 * k) & 255) / 255.f);
    m.metal = static_cast<float>(p.metal) / 100.f; m.rough = static_cast<float>(p.rough) / 100.f;
    for (size_t k = 0; k < 3; ++k) m.glow[k] = m.color[k] * static_cast<float>(p.glow) / 100.f;
    m.color[3] = 1.f - 0.92f * static_cast<float>(p.clear) / 100.f;
    m.smoke = p.skin == fabric::Smoke;
    m.glass = p.clear > 0 || m.smoke;
    m.bothSides = true;  // uma folha vê-se dos dois lados
    if (p.print.art) {  // a cor da peça já vai na imagem, por baixo do que nela é transparente
        for (size_t k = 0; k < 3; ++k) { m.color[k] = 1.f; m.glow[k] = static_cast<float>(p.glow) / 100.f; }
        m.smoke = false; m.glass = p.clear > 0;
        m.bumpy = static_cast<float>(p.print.deep) / 40.f;
    } else if (p.skin > 0) m.wrap = fabric::span(p.size);
    return m;
}
/** Põe em cada face com imagem o sítio dela onde essa face cai. Um ponto que caia em dois sítios passa a dois pontos. [size]: o da peça no mundo. */
inline void unfold(world::Mesh* m, const Scene& s, Vec size) {
    if (std::none_of(m->parts.begin(), m->parts.end(), [&](const world::Part& p) { return s.of(p.material).print.art; })) return;
    size = {std::max(1e-5f, std::fabs(size.x)), std::max(1e-5f, std::fabs(size.y)), std::max(1e-5f, std::fabs(size.z))};
    const auto big = [&](Vec v) { return Vec{v.x * size.x, v.y * size.y, v.z * size.z}; };
    Vec low{1e30f, 1e30f, 1e30f}, high{-1e30f, -1e30f, -1e30f};
    for (const world::Part& p : m->parts) for (const Vec& v : p.at) { const Vec q = big(v); low = {std::min(low.x, q.x), std::min(low.y, q.y), std::min(low.z, q.z)}; high = {std::max(high.x, q.x), std::max(high.y, q.y), std::max(high.z, q.z)}; }
    for (world::Part& p : m->parts) {
        const Paint paint = s.of(p.material);
        if (!paint.print.art) continue;
        const print::Caster cast(paint.print, low, high);
        const size_t was = p.at.size();
        std::vector<int> next(was, -2);  // -2: ainda não tem sítio; -1: tem, e é o último dos iguais a ele
        p.uv.assign(was, {0, 0});
        for (size_t i = 0; i + 2 < p.index.size(); i += 3) {
            const Vec a = big(p.at[p.index[i]]), b = big(p.at[p.index[i + 1]]), c = big(p.at[p.index[i + 2]]), n = cross(b - a, c - a), mid = (a + b + c) * (1.f / 3.f);
            const Vec own[3] = {a, b, c};
            for (size_t k = 0; k < 3; ++k) {
                const std::array<float, 2> to = cast.at(own[k], mid, n);
                int v = static_cast<int>(p.index[i + k]);
                if (next[static_cast<size_t>(v)] == -2) { next[static_cast<size_t>(v)] = -1; p.uv[static_cast<size_t>(v)] = to; continue; }
                while (p.uv[static_cast<size_t>(v)] != to && next[static_cast<size_t>(v)] >= 0) v = next[static_cast<size_t>(v)];
                if (p.uv[static_cast<size_t>(v)] != to) {
                    const int fresh = static_cast<int>(p.at.size());
                    p.at.push_back(p.at[static_cast<size_t>(v)]); p.normal.push_back(p.normal[static_cast<size_t>(v)]); p.uv.push_back(to);
                    next[static_cast<size_t>(v)] = fresh; next.push_back(-1);
                    v = fresh;
                }
                p.index[i + k] = static_cast<uint32_t>(v);
            }
        }
    }
}
/** Faz de uma cena o que se pinta, e guarda as peças que não mudaram desde a última vez. */
class Builder {
public:
    /** [live]: o objeto que se está a esculpir; o lugar dele fica marcado, sem pontos e sem tamanho, para quem o tem na mão. [at]: que nó é; [low], [high]: a caixa dele. */
    std::shared_ptr<const scenery::Ready> make(const Scene& s, int64_t live = 0, int* at = nullptr, Vec low = {}, Vec high = {}) {
        auto r = std::make_shared<scenery::Ready>();
        world::World& w = r->world;
        w.mood = s.mood; w.sky = s.sky; w.cinema = s.cinema; w.lamps = true;
        std::map<Wear, Worn> worn;
        std::map<std::shared_ptr<const png::Image>, int> laid;
        std::map<int, int> first;  // cada textura vai uma vez só, mesmo em várias cores
        for (const Paint& p : s.paints) {
            world::Material m = material(p);
            if (p.print.art) {
                const Wear key{p.print.art, p.print.edge, p.print.art->clear || p.print.edge == print::Once ? p.color & 0xFFFFFF : 0};
                Worn& o = worn[key];
                if (!o.color) { if (const auto it = worn_.find(key); it != worn_.end()) o = it->second; else { o.color = print::baked(*p.print.art, p.print.edge, p.color); o.mean = print::mean(*o.color); } }
                if (p.print.deep && !o.bump) o.bump = print::raised(*o.color);
                const auto lay = [&](const std::shared_ptr<const png::Image>& i, bool plain) {
                    const auto it = laid.emplace(i, static_cast<int>(r->images.size()));
                    if (it.second) { r->images.push_back(i); w.pictures.emplace_back(); w.pictures.back().plain = plain; w.pictures.back().repeatX = w.pictures.back().repeatY = p.print.edge != print::Once; }
                    return it.first->second;
                };
                m.picture = lay(o.color, false);
                if (p.glow) m.lamp = m.picture;
                if (p.print.deep) m.bump = lay(o.bump, true);
                for (size_t k = 0; k < 3; ++k) m.body[k] = world::light(static_cast<float>(o.mean >> (16 - 8 * k) & 255) / 255.f);
            } else if (const fabric::Set& f = fabric::of(p.skin); f.color) {
                const auto it = first.emplace(p.skin, static_cast<int>(r->images.size()));
                if (it.second) for (const auto& i : {f.color, f.finish, f.bump}) { r->images.push_back(i); w.pictures.emplace_back(); w.pictures.back().plain = i != f.color; }
                m.picture = it.first->second; m.finish = m.picture + 1; m.bump = m.picture + 2;
            }
            w.materials.push_back(std::move(m));
        }
        worn_ = std::move(worn);
        std::map<int64_t, Held> now;
        who_.clear();
        world::World::Box roam;  // por onde andam os que se mexem: a luz e a sombra têm de chegar lá
        for (const Thing& t : s.things) {
            if (t.hidden) continue;
            if (t.id == live) {
                who_.push_back(t.id);
                world::Node n;
                n.name = t.name; n.mesh = static_cast<int>(w.meshes.size()); n.place = t.place; n.place.size = {1, 1, 1};
                w.meshes.push_back(std::make_shared<const world::Mesh>());
                if (at) *at = static_cast<int>(w.nodes.size());
                w.nodes.push_back(std::move(n));
                continue;
            }
            Held h;
            if (const auto it = held_.find(t.id); it != held_.end() && it->second.from == t.mesh && it->second.soft == t.soft && it->second.mirror == t.mirror && it->second.round == t.round && it->second.is->name == t.name && it->second.same(s, t)) h = it->second;
            else {
                Steps steps = it != held_.end() ? it->second.steps : Steps{};
                world::Mesh m = drawn(shown(t, &steps), t.round || t.soft > 0);
                m.name = t.name;
                const Vec size = s.where(t, 0).size;
                unfold(&m, s, size);
                world::World::Box b;
                for (const world::Part& p : m.parts) for (const Vec& v : p.at) grow(&b, v);
                h = {t.mesh, t.soft, t.mirror, t.round, nullptr, b, {}, size, {}};
                h.steps = std::move(steps);
                for (const world::Part& p : m.parts) h.prints.push_back(s.of(p.material).print);
                h.is = std::make_shared<const world::Mesh>(std::move(m));
            }
            now[t.id] = h;
            if (h.is->parts.empty()) continue;
            world::Node n;
            n.name = t.name; n.mesh = static_cast<int>(w.meshes.size()); n.place = t.place;
            w.meshes.push_back(h.is);
            w.nodes.push_back(std::move(n));
            who_.push_back(t.id);
            if (s.moves(t)) for (int k = 0, n = std::min(s.length, 96); k <= n; ++k) {
                const Mat to = s.where(t, static_cast<float>(s.length) * static_cast<float>(k) / static_cast<float>(n)).matrix();
                for (int i = 0; i < 8; ++i) grow(&roam, to.point({i & 1 ? h.box.high.x : h.box.low.x, i & 2 ? h.box.high.y : h.box.low.y, i & 4 ? h.box.high.z : h.box.low.z}));
            }
        }
        held_ = std::move(now);
        const std::vector<Mat> pose = w.pose(0);
        world::World::Box b = w.box(pose);
        if (at && *at >= 0) for (int i = 0; i < 8; ++i) {
            const Vec p = pose[static_cast<size_t>(*at)].point({i & 1 ? high.x : low.x, i & 2 ? high.y : low.y, i & 4 ? high.z : low.z});
            b.low = {std::min(b.low.x, p.x), std::min(b.low.y, p.y), std::min(b.low.z, p.z)}; b.high = {std::max(b.high.x, p.x), std::max(b.high.y, p.y), std::max(b.high.z, p.z)};
        }
        if (!roam.empty()) { grow(&b, roam.low); grow(&b, roam.high); }
        scenery::ignite(*r);
        if (!b.empty()) { r->middle = (b.low + b.high) * 0.5f; r->reach = std::max(1e-3f, solid::length(b.high - r->middle)); }
        return r;
    }

    /** De que objeto é cada nó do último [make]. */
    const std::vector<int64_t>& who() const { return who_; }

private:
    static void grow(world::World::Box* b, Vec v) {
        b->low = {std::min(b->low.x, v.x), std::min(b->low.y, v.y), std::min(b->low.z, v.z)};
        b->high = {std::max(b->high.x, v.x), std::max(b->high.y, v.y), std::max(b->high.z, v.z)};
    }
    struct Held { std::shared_ptr<const Mesh> from; int soft = 0, mirror = 0; bool round = false; std::shared_ptr<const world::Mesh> is; world::World::Box box;
        std::vector<print::Print> prints; Vec size;  // as imagens de cada parte, e o tamanho com que lá foram postas
        Steps steps;                                 // as contas de alisar
        /** As imagens caem onde caíam? */
        bool same(const Scene& s, const Thing& t) const {
            bool any = false;
            for (size_t i = 0; i < prints.size(); ++i) { const Paint p = s.of(is->parts[i].material); if (!p.print.sits(prints[i])) return false; any = any || p.print.art; }
            return !any || dot(s.where(t, 0).size - size, s.where(t, 0).size - size) < 1e-10f;
        }
    };
    /** Uma imagem já feita para a peça: depende dela, do que há para lá da beira e, se se vir, da cor por baixo. */
    using Wear = std::tuple<std::shared_ptr<const print::Art>, int, uint32_t>;
    struct Worn { std::shared_ptr<const png::Image> color, bump; uint32_t mean = 0; };
    std::map<Wear, Worn> worn_;
    std::map<int64_t, Held> held_;
    std::vector<int64_t> who_;
};

/** O lugar de uma câmara que olha para [to] de [far], à volta dele. */
inline Mat seat(Vec to, float turn, float tilt, float far) { return scenery::move(to) * scenery::spin({0, 1, 0}, turn) * scenery::spin({1, 0, 0}, -tilt) * scenery::move({0, 0, far}); }
constexpr float kFov = 0.75f;  // a abertura da lente, de cima a baixo
/**
 * Junta a [w], feito de [s], a animação e a câmara, para sair num ficheiro. Vai uma medida por frame, que é como todas as apps a leem igual, com as curvas e as
 * voltas tal como aqui se veem. [who]: de que objeto é cada nó.
 */
inline void animate(const Scene& s, const std::vector<int64_t>& who, world::World* w) {
    if (!s.animated()) return;
    world::Clip c;
    c.name = "Animation Studio";
    c.length = static_cast<float>(s.length) / static_cast<float>(s.fps);
    const auto cuts = [](const auto& keys, std::set<int>* to) { for (size_t i = 0; i + 1 < keys.size(); ++i) if (keys[i].ease == motion::Cut) to->insert(keys[i + 1].at); };
    const auto add = [&](int node, const std::set<int>& jumps, auto&& of) {
        world::Track t[3];
        for (int k = 0; k < 3; ++k) { t[k].node = node; t[k].what = static_cast<world::Track::What>(k); }
        const auto put = [&](float f, const Place& p) {
            for (auto& k : t) k.times.push_back(f / static_cast<float>(s.fps));
            t[0].values.push_back({p.at.x, p.at.y, p.at.z, 0}); t[1].values.push_back({p.turn.x, p.turn.y, p.turn.z, p.turn.w}); t[2].values.push_back({p.size.x, p.size.y, p.size.z, 0});
        };
        for (int f = 0; f <= s.length; ++f) {
            if (jumps.count(f)) put(static_cast<float>(f) - 0.01f, of(static_cast<float>(f) - 0.01f));  // salta: não vai a meio caminho no frame de antes
            put(static_cast<float>(f), of(static_cast<float>(f)));
        }
        for (auto& k : t) c.tracks.push_back(std::move(k));
    };
    for (size_t i = 0; i < who.size() && i < w->nodes.size(); ++i) if (const Thing* t = s.find(who[i]); t && s.moves(*t)) {
        std::set<int> jumps;
        for (const Thing* p = t; p; p = p->parent ? s.find(p->parent) : nullptr) cuts(p->keys, &jumps);
        add(static_cast<int>(i), jumps, [&](float f) { return s.where(*t, f); });
    }
    if (!s.sights.empty()) {
        const auto of = [&](float f) { const key3d::Sight e = key3d::at(s.sights, f); Place p = world::placeOf(seat(e.to, e.turn, e.tilt, e.far)); p.size = {1, 1, 1}; return p; };
        world::Node n;
        n.name = "Camera"; n.lens = static_cast<int>(w->lenses.size()); n.place = of(0);
        world::Lens l;
        l.yfov = kFov; l.near = 0.05f; l.far = 1000.f;
        w->lenses.push_back(l);
        w->nodes.push_back(n);
        std::set<int> jumps;
        cuts(s.sights, &jumps);
        add(static_cast<int>(w->nodes.size()) - 1, jumps, of);
    }
    w->clips.push_back(std::move(c));
}

// ---------- o ficheiro ----------
namespace detail {
struct Out {
    std::vector<uint8_t> v;
    void raw(const void* p, size_t n) { const uint8_t* b = static_cast<const uint8_t*>(p); v.insert(v.end(), b, b + n); }
    void u32(uint32_t x) { for (int i = 0; i < 4; ++i) v.push_back(static_cast<uint8_t>(x >> (8 * i))); }
    void i32(int32_t x) { u32(static_cast<uint32_t>(x)); }
    void i64(int64_t x) { u32(static_cast<uint32_t>(x)); u32(static_cast<uint32_t>(static_cast<uint64_t>(x) >> 32)); }
    void f32(float x) { uint32_t u; std::memcpy(&u, &x, 4); u32(u); }
    void vec(Vec p) { f32(p.x); f32(p.y); f32(p.z); }
    void str(const std::string& s) { u32(static_cast<uint32_t>(s.size())); raw(s.data(), s.size()); }
};
struct In {
    const uint8_t* p;
    size_t n, at = 0;
    bool ok = true;
    bool has(size_t k) { if (!ok || n - at < k) ok = false; return ok; }
    uint32_t u32() { if (!has(4)) return 0; uint32_t x = 0; for (int i = 0; i < 4; ++i) x |= static_cast<uint32_t>(p[at++]) << (8 * i); return x; }
    int32_t i32() { return static_cast<int32_t>(u32()); }
    int64_t i64() { const uint64_t a = u32(), b = u32(); return static_cast<int64_t>(a | b << 32); }
    float f32() { const uint32_t u = u32(); float x; std::memcpy(&x, &u, 4); if (!std::isfinite(x)) ok = false; return x; }
    Vec vec() { const float x = f32(), y = f32(), z = f32(); return {x, y, z}; }
    std::string str() { const uint32_t k = u32(); if (!has(k)) return {}; std::string s(reinterpret_cast<const char*>(p + at), k); at += k; return s; }
    /** Quantos vêm a seguir, com [each] bytes cada um pelo menos. */
    size_t many(size_t each) { const uint32_t k = u32(); if (ok && static_cast<uint64_t>(k) * each > n - at) ok = false; return ok ? k : 0; }
};
inline uint32_t mark(const uint8_t* p, size_t n) { uint32_t h = 2166136261u; for (size_t i = 0; i < n; ++i) h = (h ^ p[i]) * 16777619u; return h; }
}  // namespace detail

constexpr char kMark[8] = {'S', 'T', 'U', 'D', 'I', 'O', '3', 'D'};
/** O ficheiro inteiro: a marca, a versão, quanto ocupa, a soma, e o que há. Cada objeto diz quantos bytes ocupa, para um dia poder trazer mais. */
inline std::vector<uint8_t> encode(const Scene& s, const Eye& eye) {
    detail::Out o;
    o.u32(static_cast<uint32_t>(s.paints.size()));
    for (const Paint& p : s.paints) { o.u32(p.color); o.i32(p.metal); o.i32(p.rough); o.i32(p.glow); o.i32(p.clear); }
    o.u32(static_cast<uint32_t>(s.things.size()));
    for (const Thing& t : s.things) {
        detail::Out q;
        q.i64(t.id); q.str(t.name);
        q.vec(t.place.at); q.f32(t.place.turn.x); q.f32(t.place.turn.y); q.f32(t.place.turn.z); q.f32(t.place.turn.w); q.vec(t.place.size);
        q.i32(t.soft); q.i32(t.mirror); q.u32((t.round ? 1u : 0u) | (t.hidden ? 2u : 0u));
        q.u32(static_cast<uint32_t>(t.mesh->at.size()));
        for (const Vec& p : t.mesh->at) q.vec(p);
        q.u32(static_cast<uint32_t>(t.mesh->faces.size()));
        for (const solid::Face& f : t.mesh->faces) { q.i32(f.paint); q.u32(static_cast<uint32_t>(f.v.size())); for (const int i : f.v) q.i32(i); }
        const bool masked = t.mask && t.mask->size() == t.mesh->at.size();
        q.u32(masked ? 1 : 0);
        if (masked) q.raw(t.mask->data(), t.mask->size());
        q.u32(static_cast<uint32_t>(t.keys.size()));
        for (const key3d::Key& k : t.keys) { q.i32(k.at); q.i32(k.ease); q.i32(k.rounds); q.vec(k.axis); q.vec(k.place.at); q.f32(k.place.turn.x); q.f32(k.place.turn.y); q.f32(k.place.turn.z); q.f32(k.place.turn.w); q.vec(k.place.size); }
        q.i64(t.parent); q.vec(t.local.at); q.f32(t.local.turn.x); q.f32(t.local.turn.y); q.f32(t.local.turn.z); q.f32(t.local.turn.w); q.vec(t.local.size);
        o.u32(static_cast<uint32_t>(q.v.size()));
        o.raw(q.v.data(), q.v.size());
    }
    o.i64(s.next);
    o.vec(eye.to); o.f32(eye.turn); o.f32(eye.tilt); o.f32(eye.far); o.u32(eye.flat);
    o.i32(s.fps); o.i32(s.length);
    o.u32(static_cast<uint32_t>(s.sights.size()));
    for (const key3d::Sight& k : s.sights) { o.i32(k.at); o.i32(k.ease); o.vec(k.to); o.f32(k.turn); o.f32(k.tilt); o.f32(k.far); }
    for (const Paint& p : s.paints) { o.i32(p.skin); o.i32(p.size); }
    o.i32(s.mood); o.u32((s.sky ? 1u : 0u) | (s.cinema ? 2u : 0u));
    std::vector<std::shared_ptr<const print::Art>> arts;  // cada imagem uma vez só
    for (const Paint& p : s.paints) if (p.print.art && std::find(arts.begin(), arts.end(), p.print.art) == arts.end()) arts.push_back(p.print.art);
    o.u32(static_cast<uint32_t>(arts.size()));
    for (const auto& a : arts) { o.u32(static_cast<uint32_t>(a->file.size())); o.raw(a->file.data(), a->file.size()); }
    if (!arts.empty()) for (const Paint& p : s.paints) {
        const print::Print& q = p.print;
        o.i32(q.art ? static_cast<int32_t>(std::find(arts.begin(), arts.end(), q.art) - arts.begin()) : -1);
        for (const int v : {q.way, q.edge, q.size, q.turn, q.x, q.y, q.deep}) o.i32(v);
    }
    detail::Out all;
    all.raw(kMark, 8);
    all.u32(1); all.u32(static_cast<uint32_t>(o.v.size())); all.u32(detail::mark(o.v.data(), o.v.size()));
    all.raw(o.v.data(), o.v.size());
    return std::move(all.v);
}
inline bool decode(const std::vector<uint8_t>& file, Scene* out, Eye* eye) {
    if (file.size() < 20 || std::memcmp(file.data(), kMark, 8) != 0) return false;
    detail::In h{file.data() + 8, file.size() - 8};
    if (h.u32() != 1) return false;
    const uint32_t size = h.u32(), sum = h.u32();
    if (size != file.size() - 20 || detail::mark(file.data() + 20, size) != sum) return false;
    detail::In i{file.data() + 20, size};
    Scene s;
    s.paints.clear();
    const auto part = [](int v) { return std::max(0, std::min(100, v)); };
    for (size_t k = i.many(20); k-- > 0;) { Paint p; p.color = i.u32() & 0xFFFFFF; p.metal = part(i.i32()); p.rough = part(i.i32()); p.glow = part(i.i32()); p.clear = part(i.i32()); s.paints.push_back(p); }
    if (s.paints.empty()) s.paints.push_back({});
    for (size_t k = i.many(4); k-- > 0 && i.ok;) {
        const uint32_t bytes = i.u32();
        if (!i.has(bytes)) return false;
        detail::In q{i.p + i.at, bytes};
        i.at += bytes;
        Thing t;
        t.id = q.i64(); t.name = q.str();
        t.place.at = q.vec();
        t.place.turn.x = q.f32(); t.place.turn.y = q.f32(); t.place.turn.z = q.f32(); t.place.turn.w = q.f32();
        t.place.turn = world::unit(t.place.turn);
        t.place.size = q.vec();
        t.soft = std::max(0, std::min(kSoftest, q.i32())); t.mirror = q.i32() & 7;
        const uint32_t how = q.u32();
        t.round = how & 1; t.hidden = how & 2;
        Mesh m;
        for (size_t n = q.many(12); n-- > 0;) m.at.push_back(q.vec());
        for (size_t n = q.many(8); n-- > 0 && q.ok;) {
            solid::Face f;
            f.paint = q.i32();
            if (f.paint < 0 || static_cast<size_t>(f.paint) >= s.paints.size()) f.paint = 0;
            for (size_t c = q.many(4); c-- > 0;) f.v.push_back(q.i32());
            m.faces.push_back(std::move(f));
        }
        if (q.ok && q.n - q.at >= 4 && q.u32() == 1 && q.has(m.at.size())) t.mask = std::make_shared<const std::vector<uint8_t>>(q.p + q.at, q.p + q.at + m.at.size());  // as cenas antigas acabam aqui
        const auto ease = [](int v) { return v < 0 || v >= motion::kEases ? 0 : v; };
        if (q.ok && q.n - q.at >= 4) for (size_t n = q.many(64); n-- > 0 && q.ok;) {
            key3d::Key k;
            k.at = q.i32(); k.ease = ease(q.i32()); k.rounds = std::max(-1000, std::min(1000, q.i32()));
            k.axis = world::unit(q.vec()); k.place.at = q.vec();
            k.place.turn.x = q.f32(); k.place.turn.y = q.f32(); k.place.turn.z = q.f32(); k.place.turn.w = q.f32();
            k.place.turn = world::unit(k.place.turn); k.place.size = q.vec();
            if (q.ok && k.at >= 0 && k.at <= key3d::kLongest) key3d::put(t.keys, k);
        }
        if (q.ok && q.n - q.at >= 48) {
            t.parent = q.i64(); t.local.at = q.vec();
            t.local.turn.x = q.f32(); t.local.turn.y = q.f32(); t.local.turn.z = q.f32(); t.local.turn.w = q.f32();
            t.local.turn = world::unit(t.local.turn); t.local.size = q.vec();
        }
        if (!q.ok || t.id <= 0 || s.find(t.id) || !solid::sound(m)) return false;
        s.next = std::max(s.next, t.id + 1);
        t.mesh = std::make_shared<const Mesh>(std::move(m));
        s.things.push_back(std::move(t));
    }
    s.next = std::max(s.next, i.i64());
    Eye e;
    e.to = i.vec(); e.turn = i.f32(); e.tilt = i.f32(); e.far = std::max(1e-3f, i.f32()); e.flat = i.u32() != 0;
    if (!i.ok) return false;
    if (i.n - i.at >= 12) {  // as cenas antigas não traziam animação
        s.fps = std::max(kSlowest, std::min(kFastest, i.i32())); s.length = i.i32();
        for (size_t n = i.many(32); n-- > 0 && i.ok;) {
            key3d::Sight k;
            k.at = i.i32(); k.ease = i.i32(); if (k.ease < 0 || k.ease >= motion::kEases) k.ease = 0;
            k.to = i.vec(); k.turn = i.f32(); k.tilt = i.f32(); k.far = std::max(1e-3f, i.f32());
            if (i.ok && k.at >= 0 && k.at <= key3d::kLongest) key3d::put(s.sights, k);
        }
        if (!i.ok) return false;
        s.length = std::max(std::max(1, s.last()), std::min(key3d::kLongest, s.length));
        if (i.n - i.at >= s.paints.size() * 8 + 8) {  // nem texturas nem ambiente
            for (Paint& p : s.paints) { p.skin = i.i32(); if (p.skin < 0 || p.skin >= fabric::kKinds) p.skin = 0; p.size = part(i.i32()); }
            s.mood = std::max(0, std::min(light::kMoods - 1, i.i32()));
            const uint32_t how = i.u32();
            s.sky = how & 1; s.cinema = how & 2;
            if (i.n - i.at >= 4) {  // nem imagens
                std::vector<std::shared_ptr<const print::Art>> arts;
                for (size_t n = i.many(4); n-- > 0 && i.ok;) { const uint32_t k = i.u32(); if (!i.has(k)) return false; arts.push_back(print::open({i.p + i.at, i.p + i.at + k})); i.at += k; }
                if (i.ok && !arts.empty() && i.n - i.at >= s.paints.size() * 32) for (Paint& p : s.paints) {
                    const int32_t which = i.i32();
                    print::Print q;
                    for (int* v : {&q.way, &q.edge, &q.size, &q.turn, &q.x, &q.y, &q.deep}) *v = i.i32();
                    if (which >= 0 && static_cast<size_t>(which) < arts.size() && arts[static_cast<size_t>(which)]) { q.art = arts[static_cast<size_t>(which)]; p.print = print::sane(q); }
                }
                if (!i.ok) return false;
            }
        }
    }
    for (Thing& t : s.things) {  // preso a quem não existe, ou em roda: solta-se
        std::set<int64_t> seen{t.id};
        for (const Thing* p = &t; p && p->parent; p = s.find(p->parent)) if (!s.find(p->parent) || !seen.insert(p->parent).second) { t.parent = 0; break; }
    }
    s.pose(0);
    *out = std::move(s);
    if (eye) *eye = e;
    return true;
}

inline std::vector<uint8_t> readAll(const std::string& path) {
    std::vector<uint8_t> v;
    if (std::FILE* f = std::fopen(path.c_str(), "rb")) {
        uint8_t b[1 << 16];
        while (const size_t n = std::fread(b, 1, sizeof b, f)) v.insert(v.end(), b, b + n);
        std::fclose(f);
    }
    return v;
}
/** Escreve ao lado, confirma no disco, e só então troca; a versão anterior fica guardada. Um corte de energia nunca deixa a cena estragada. */
inline bool writeSafe(const std::string& path, const std::vector<uint8_t>& v) {
    const std::string fresh = path + ".novo", old = path + ".antes";
    std::FILE* f = std::fopen(fresh.c_str(), "wb");
    if (!f) return false;
    const bool ok = std::fwrite(v.data(), 1, v.size(), f) == v.size() && std::fflush(f) == 0 && ::fsync(::fileno(f)) == 0;
    if (std::fclose(f) != 0 || !ok) { std::remove(fresh.c_str()); return false; }
    std::remove(old.c_str());
    if (::link(path.c_str(), old.c_str()) != 0) { /* a primeira vez, ou um disco que não o faz: a troca continua a ser de uma vez */ }
    if (std::rename(fresh.c_str(), path.c_str()) != 0) return false;
    if (const int d = ::open(path.substr(0, path.rfind('/')).c_str(), O_RDONLY); d >= 0) { ::fsync(d); ::close(d); }
    return true;
}
/** Lê a cena; se o ficheiro estiver estragado, a versão anterior. */
inline bool load(const std::string& path, Scene* s, Eye* eye) { return decode(readAll(path), s, eye) || decode(readAll(path + ".antes"), s, eye); }

// ---------- a cena aberta ----------
/** A cena com o desfazer. Cada gesto é preview … end, sempre a partir de como estava: um só passo. */
class Bench {
public:
    const Scene& scene() const { return now_; }
    uint64_t revision() const { return revision_; }
    void open(Scene s) { now_ = std::move(s); undo_.clear(); redo_.clear(); held_ = false; ++revision_; }
    /** Anda no tempo: não é uma mudança, nem se desfaz. */
    void pose(float t) { now_.pose(t); }
    const Scene& before() const { return held_ ? was_ : now_; }
    bool holding() const { return held_; }
    /** Muda a partir de como estava antes do gesto. [f] devolve falso se não há nada a mudar. */
    template <class F> bool preview(F&& f) {
        if (!held_) { was_ = now_; held_ = true; }
        Scene s = was_;
        if (!f(s)) return false;
        now_ = std::move(s);
        ++revision_;
        return true;
    }
    void end(bool keep) {
        if (!held_) return;
        held_ = false;
        if (!keep) { now_ = std::move(was_); ++revision_; return; }
        tidy(now_);
        undo_.push_back(std::move(was_));
        size_t all = 0;
        // os passos mais antigos saem quando são muitos, ou quando já pesam: uma peça esculpida guarda os pontos todos em cada traço
        for (size_t i = undo_.size(); i-- > 0;) {
            all += weight(undo_[i], i + 1 < undo_.size() ? undo_[i + 1] : now_);
            if (undo_.size() - i > kSteps || (all > kMost && i + 1 < undo_.size())) { undo_.erase(undo_.begin(), undo_.begin() + static_cast<std::ptrdiff_t>(i) + 1); break; }
        }
        redo_.clear();
        ++revision_;
    }
    template <class F> bool edit(F&& f) { if (held_) end(true); const bool ok = preview(f); end(ok); return ok; }
    bool canUndo() const { return !undo_.empty() || held_; }
    bool canRedo() const { return !redo_.empty(); }
    bool undo() {
        if (held_) { end(false); return true; }
        if (undo_.empty()) return false;
        redo_.push_back(std::move(now_));
        now_ = std::move(undo_.back());
        undo_.pop_back();
        ++revision_;
        return true;
    }
    bool redo() {
        if (held_ || redo_.empty()) return false;
        undo_.push_back(std::move(now_));
        now_ = std::move(redo_.back());
        redo_.pop_back();
        ++revision_;
        return true;
    }

private:
    static constexpr size_t kSteps = 200, kMost = 64u << 20;
    /** Quanto ocupa [a] que não esteja também em [b]. */
    static size_t weight(const Scene& a, const Scene& b) {
        size_t n = 0;
        for (const Thing& t : a.things) {
            const Thing* o = b.find(t.id);
            if (o && o->mesh == t.mesh) continue;
            n += t.mesh->at.size() * sizeof(Vec);
            if (!o || !o->mesh->faces.same(t.mesh->faces)) n += t.mesh->faces.size() * 80;
        }
        return n;
    }
    Scene now_, was_;
    std::deque<Scene> undo_, redo_;
    bool held_ = false;
    uint64_t revision_ = 1;
};

}  // namespace studio::maker
