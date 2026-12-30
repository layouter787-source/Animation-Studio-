// Os keyframes de uma cena 3D: onde está cada objeto, e de onde se olha, ao longo do tempo. Só contas, sem ecrã nem ficheiros. O tempo conta-se em frames.
// Uma rotação guarda também quantas voltas inteiras se deram: entre duas orientações iguais pode haver uma volta completa, e é isso que se tem de ver.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include "studio_motion.hpp"
#include "studio_world.hpp"

namespace studio::key3d {

using world::Place;
using world::Turn;
using world::Vec;

constexpr float kWhole = 6.2831853f;
constexpr int kLongest = 14400;  // o último frame que uma cena pode ter

inline Turn times(Turn a, Turn b) {
    return world::unit(Turn{a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z});
}
inline Turn about(Vec axis, float a) { const float s = std::sin(a * 0.5f); return {axis.x * s, axis.y * s, axis.z * s, std::cos(a * 0.5f)}; }
inline Vec way(Turn q, Vec v) { Place p; p.turn = q; return p.matrix().way(v); }
/** Quanto se roda à volta de [axis] para ir de [a] a [b], pelo lado mais curto. */
inline float angle(Turn a, Turn b, Vec axis) {
    const Turn d = times(b, {-a.x, -a.y, -a.z, a.w});
    return std::remainder(2.f * std::atan2(d.x * axis.x + d.y * axis.y + d.z * axis.z, d.w), kWhole);
}

/** Onde está um objeto no frame [at]. [ease] conta daqui até ao seguinte; [rounds]: as voltas inteiras, à volta de [axis], dadas para chegar aqui. */
struct Key { int at = 0; Place place; int ease = motion::Smooth; Vec axis{0, 1, 0}; int rounds = 0; };
using Keys = std::vector<Key>;
/** De onde se olha no frame [at]: à volta de [to]. */
struct Sight { int at = 0; Vec to; float turn = 0, tilt = 0, far = 1; int ease = motion::Smooth; };
using Sights = std::vector<Sight>;

// ---------- a lista ----------
template <class K> int find(const std::vector<K>& keys, int at) { for (size_t i = 0; i < keys.size(); ++i) if (keys[i].at == at) return static_cast<int>(i); return -1; }
/** O último antes de [t], ou nele; -1 = nenhum. */
template <class K> int before(const std::vector<K>& keys, float t) { int n = -1; for (const K& k : keys) if (static_cast<float>(k.at) <= t) ++n; return n; }
/** Põe [k] no seu sítio; se já lá havia um, troca-o. */
template <class K> void put(std::vector<K>& keys, K k) {
    const auto it = std::lower_bound(keys.begin(), keys.end(), k.at, [](const K& a, int at) { return a.at < at; });
    if (it != keys.end() && it->at == k.at) *it = std::move(k); else keys.insert(it, std::move(k));
}
template <class K> bool take(std::vector<K>& keys, int at) { const int i = find(keys, at); if (i < 0) return false; keys.erase(keys.begin() + i); return true; }
/** Leva o keyframe de [from] para [to], e fica no lugar do que lá estiver. */
template <class K> bool carry(std::vector<K>& keys, int from, int to) {
    const int i = find(keys, from);
    if (i < 0 || to < 0 || to > kLongest) return false;
    K k = keys[static_cast<size_t>(i)];
    keys.erase(keys.begin() + i);
    k.at = to;
    put(keys, std::move(k));
    return true;
}
/** O tempo passa a contar-se com outras imagens por segundo: cada um fica no mesmo instante. */
template <class K> void stretch(std::vector<K>& keys, float by) {
    std::vector<K> now;
    for (K k : keys) { k.at = std::min(kLongest, static_cast<int>(std::lround(static_cast<float>(k.at) * by))); put(now, k); }
    keys = std::move(now);
}

// ---------- a meio caminho ----------
inline float soft(float u) { return u * u * (3.f - 2.f * u); }
/** Quanto já se andou do troço, em proporção. */
inline float part(int ease, float u) { return ease == motion::Smooth ? soft(u) : motion::glide(ease, u); }
/** [n] números entre os keyframes [i] e [i]+1; em Suave a velocidade continua de um troço para o outro, e nunca se passa do valor marcado. */
template <size_t N, class K, class F> std::array<float, N> flow(const std::vector<K>& keys, size_t i, float u, F&& of) {
    const K &a = keys[i], &b = keys[i + 1];
    const std::array<float, N> x = of(i), y = of(i + 1);
    std::array<float, N> v{};
    if (a.ease != motion::Smooth) { const float k = motion::glide(a.ease, u); for (size_t c = 0; c < N; ++c) v[c] = x[c] + (y[c] - x[c]) * k; return v; }
    const float h = static_cast<float>(b.at - a.at);
    std::array<float, N> in{}, out{};
    if (i > 0 && keys[i - 1].ease != motion::Cut) { const std::array<float, N> w = of(i - 1); const float g = static_cast<float>(a.at - keys[i - 1].at); for (size_t c = 0; c < N; ++c) in[c] = motion::slope((x[c] - w[c]) / g, (y[c] - x[c]) / h, g, h); }
    if (i + 2 < keys.size() && b.ease != motion::Cut) { const std::array<float, N> w = of(i + 2); const float g = static_cast<float>(keys[i + 2].at - b.at); for (size_t c = 0; c < N; ++c) out[c] = motion::slope((y[c] - x[c]) / h, (w[c] - y[c]) / g, h, g); }
    const float u2 = u * u, u3 = u2 * u;
    for (size_t c = 0; c < N; ++c) v[c] = (2 * u3 - 3 * u2 + 1) * x[c] + (u3 - 2 * u2 + u) * h * in[c] + (3 * u2 - 2 * u3) * y[c] + (u3 - u2) * h * out[c];
    return v;
}
/** A rotação entre [i] e [i]+1. Em Suave, sem voltas inteiras, também não para nos keyframes do meio. */
inline Turn spun(const Keys& keys, size_t i, float u) {
    const Key &a = keys[i], &b = keys[i + 1];
    if (b.rounds) { const float k = part(a.ease, u); return times(about(b.axis, kWhole * static_cast<float>(b.rounds) * k), world::mix(a.place.turn, b.place.turn, k)); }
    if (a.ease != motion::Smooth) return world::mix(a.place.turn, b.place.turn, motion::glide(a.ease, u));
    const auto side = [](Turn q, Turn to) { return q.x * to.x + q.y * to.y + q.z * to.z + q.w * to.w < 0 ? Turn{-q.x, -q.y, -q.z, -q.w} : q; };
    const auto list = [](Turn q) { return std::array<float, 4>{q.x, q.y, q.z, q.w}; };
    const Turn p = a.place.turn, q = side(b.place.turn, p);
    const std::array<float, 4> x = list(p), y = list(q);
    std::array<float, 4> in{}, out{}, v{};
    const float h = static_cast<float>(b.at - a.at);
    const auto same = [](const std::array<float, 4>& m, const std::array<float, 4>& n) { float d = 0; for (size_t c = 0; c < 4; ++c) d += std::fabs(m[c] - n[c]); return d < 1e-5f; };
    if (same(x, y)) return p;
    if (i > 0 && keys[i - 1].ease != motion::Cut && !a.rounds) { const auto w = list(side(keys[i - 1].place.turn, p)); if (!same(w, x)) for (size_t c = 0; c < 4; ++c) in[c] = (y[c] - w[c]) / (h + static_cast<float>(a.at - keys[i - 1].at)); }
    if (i + 2 < keys.size() && b.ease != motion::Cut && !keys[i + 2].rounds) { const auto w = list(side(keys[i + 2].place.turn, q)); if (!same(w, y)) for (size_t c = 0; c < 4; ++c) out[c] = (w[c] - x[c]) / (h + static_cast<float>(keys[i + 2].at - b.at)); }
    const float u2 = u * u, u3 = u2 * u;
    for (size_t c = 0; c < 4; ++c) v[c] = (2 * u3 - 3 * u2 + 1) * x[c] + (u3 - 2 * u2 + u) * h * in[c] + (3 * u2 - 2 * u3) * y[c] + (u3 - u2) * h * out[c];
    return world::unit(Turn{v[0], v[1], v[2], v[3]});
}
/** Onde o objeto está em [t]. [keys] não pode estar vazia. */
inline Place at(const Keys& keys, float t) {
    const int k = before(keys, t);
    if (k < 0) return keys.front().place;
    const size_t i = static_cast<size_t>(k);
    if (i + 1 >= keys.size() || t == static_cast<float>(keys[i].at)) return keys[i].place;
    const float u = (t - static_cast<float>(keys[i].at)) / static_cast<float>(keys[i + 1].at - keys[i].at);
    const auto v = flow<6>(keys, i, u, [&](size_t n) { const Place& p = keys[n].place; return std::array<float, 6>{p.at.x, p.at.y, p.at.z, p.size.x, p.size.y, p.size.z}; });
    Place p;
    p.at = {v[0], v[1], v[2]}; p.size = {v[3], v[4], v[5]}; p.turn = spun(keys, i, u);
    return p;
}
/** De onde se olha em [t]. O ângulo vai pelo lado mais curto. */
inline Sight at(const Sights& keys, float t) {
    const int k = before(keys, t);
    if (k < 0) return keys.front();
    const size_t i = static_cast<size_t>(k);
    if (i + 1 >= keys.size() || t == static_cast<float>(keys[i].at)) return keys[i];
    const float u = (t - static_cast<float>(keys[i].at)) / static_cast<float>(keys[i + 1].at - keys[i].at), here = keys[i].turn;
    const auto v = flow<6>(keys, i, u, [&](size_t n) {
        const Sight& s = keys[n];
        float turn = here;  // desenrola-se a partir do keyframe de agora, um passo de cada vez
        if (n < i) turn = here - std::remainder(here - s.turn, kWhole);
        for (size_t j = i + 1; j <= n; ++j) turn += std::remainder(keys[j].turn - keys[j - 1].turn, kWhole);
        return std::array<float, 6>{s.to.x, s.to.y, s.to.z, turn, s.tilt, std::log(std::max(1e-3f, s.far))};
    });
    Sight s = keys[i];
    s.to = {v[0], v[1], v[2]}; s.turn = std::remainder(v[3], kWhole); s.tilt = v[4]; s.far = std::exp(v[5]);
    return s;
}

// ---------- marcar ----------
/**
 * Marca [place] em [now]. [moved]: quanto o dedo rodou à volta de [axis] desde o que lá se via; as voltas que ele deu ficam guardadas.
 * Um keyframe novo continua com o ritmo do troço em que entrou, e as voltas desse troço repartem-se pelos dois lados.
 */
inline void mark(Keys& keys, int now, const Place& place, Vec axis = {0, 1, 0}, float moved = 0.f) {
    now = std::max(0, std::min(kLongest, now));
    const int i = before(keys, static_cast<float>(now));
    Key k;
    k.at = now; k.place = place; k.axis = axis;
    const bool here = i >= 0 && keys[static_cast<size_t>(i)].at == now;
    const int from = here ? i - 1 : i;
    float total = moved;
    const auto path = [&](const Key& a, const Key& b, Vec w) { return angle(a.place.turn, b.place.turn, w) + kWhole * static_cast<float>(b.rounds); };
    if (here) {
        const Key& was = keys[static_cast<size_t>(i)];
        k.ease = was.ease;
        if (from >= 0) {
            const float along = was.rounds ? world::dot(was.axis, axis) : 1.f;
            if (std::fabs(along) > 0.999f) { Key b = was; if (along < 0) b.rounds = -b.rounds; total += path(keys[static_cast<size_t>(from)], b, axis); }
            else { k.axis = was.axis; k.rounds = was.rounds; total = 0; }  // rodou-se noutro eixo: as voltas que havia ficam
        }
    } else if (i >= 0) {
        k.ease = keys[static_cast<size_t>(i)].ease;
        if (static_cast<size_t>(i) + 1 < keys.size() && keys[static_cast<size_t>(i) + 1].rounds) {
            Key& b = keys[static_cast<size_t>(i) + 1];
            const Key& a = keys[static_cast<size_t>(i)];
            const float all = path(a, b, b.axis), u = static_cast<float>(now - a.at) / static_cast<float>(b.at - a.at), left = all * part(a.ease, u);
            const Turn mid = at(keys, static_cast<float>(now)).turn;
            const auto rounds = [](float want, float seen) { return static_cast<int>(std::lround((want - seen) / kWhole)); };
            const int one = rounds(left, angle(a.place.turn, mid, b.axis)), two = rounds(all - left, angle(mid, b.place.turn, b.axis));
            if (moved == 0.f || std::fabs(world::dot(b.axis, axis)) < 0.999f) { k.axis = b.axis; k.rounds = one; total = 0; }
            else total = left * (world::dot(b.axis, axis) < 0 ? -1.f : 1.f) + moved;
            b.rounds = two;
        }
    }
    if (from >= 0 && std::fabs(total) > 1e-6f) k.rounds = static_cast<int>(std::lround((total - angle(keys[static_cast<size_t>(from)].place.turn, place.turn, axis)) / kWhole));
    if (from < 0) k.rounds = 0;
    put(keys, k);
}
/** O mesmo gesto em todo o movimento: o objeto muda de sítio, e a animação vai com ele. */
template <class F> void all(Keys& keys, F&& f) { for (Key& k : keys) f(k.place); }

}  // namespace studio::key3d
