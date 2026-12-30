// O movimento por keyframes: um motor só, para as camadas e para a câmara (e, depois, os ossos).
//
// Cada keyframe guarda onde a coisa está nesse frame da animação: deslocamento, tamanho, rotação e transparência. Entre dois
// keyframes calcula-se o resto. Antes do primeiro e depois do último a coisa fica como eles a deixaram.
//
// "Suave", o que se usa sem escolher nada, arranca e trava devagar nas pontas e passa pelos keyframes do meio sem parar, numa curva;
// e nunca vai além do que se marcou (inclinações limitadas à maneira de Fritsch e Carlson). As outras descrevem o troço que SAI do
// keyframe, em linha reta. A escala mistura-se por razões (do dobro para metade passa por 1), e o ângulo dá as voltas que se deram.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "studio_camera.hpp"
#include "studio_xform.hpp"

namespace studio::motion {

enum Ease : int32_t { Smooth = 0, Linear, SpeedUp, SlowDown, Cut, Overshoot, kEases };
constexpr const char* kEaseNames[kEases] = {"Suave", "Constante", "Acelera", "Trava", "Salta", "Ressalto"};

/** Andar por dentro de um cenário 3D: quanto se saiu do sítio (em tamanhos do cenário) e para onde se olha a partir daí. */
struct Walk {
    float x = 0.f, y = 0.f, z = 0.f, yaw = 0.f, pitch = 0.f;
    bool operator==(const Walk& o) const { return x == o.x && y == o.y && z == o.z && yaw == o.yaw && pitch == o.pitch; }
    bool operator!=(const Walk& o) const { return !(*this == o); }
    bool still() const { return *this == Walk{}; }
    Walk operator+(const Walk& o) const { return {x + o.x, y + o.y, z + o.z, yaw + o.yaw, pitch + o.pitch}; }
};
constexpr float kMostWalk = 50.f;
inline Walk sane(Walk w) {
    const auto in = [](float v, float most) { return std::isfinite(v) ? std::max(-most, std::min(most, v)) : 0.f; };
    return {in(w.x, kMostWalk), in(w.y, kMostWalk), in(w.z, kMostWalk), in(w.yaw, 1e4f), in(w.pitch, 4.f)};
}

struct Pose {
    float dx = 0.f, dy = 0.f, scale = 1.f, angle = 0.f, alpha = 1.f;
    float turn = 0.f, tilt = 0.f;  // num cenário 3D, quanto se andou à volta dele e por cima; nas folhas é sempre zero
    Walk walk = {};                // e quanto se andou por dentro dele
    bool operator==(const Pose& o) const { return dx == o.dx && dy == o.dy && scale == o.scale && angle == o.angle && alpha == o.alpha && turn == o.turn && tilt == o.tilt && walk == o.walk; }
    bool operator!=(const Pose& o) const { return !(*this == o); }
    bool still() const { return dx == 0.f && dy == 0.f && scale == 1.f && angle == 0.f; }
};
constexpr float kLeastScale = 0.01f, kMostScale = 100.f, kFar = 1e6f;
constexpr int32_t kLastFrame = 99999;

struct Key {
    int32_t at = 0;      // o frame da animação
    Pose pose;
    int32_t ease = Smooth;
    bool operator==(const Key& o) const { return at == o.at && pose == o.pose && ease == o.ease; }
};

/** O movimento de uma coisa: os keyframes, por ordem e um por frame, e o ponto à volta do qual ela roda e cresce. */
struct Motion {
    std::vector<Key> keys;
    float px = 0.f, py = 0.f;
    bool operator==(const Motion& o) const { return keys == o.keys && px == o.px && py == o.py; }
    bool operator!=(const Motion& o) const { return !(*this == o); }
    bool empty() const { return keys.empty(); }
    /** O índice do keyframe que está no frame [at]; -1 = não há. */
    int find(int32_t at) const {
        const auto it = std::lower_bound(keys.begin(), keys.end(), at, [](const Key& k, int32_t v) { return k.at < v; });
        return it != keys.end() && it->at == at ? static_cast<int>(it - keys.begin()) : -1;
    }
    /** O keyframe de onde sai o troço que passa em [at] (depois do último, o troço anterior); -1 = não há troços. */
    int segment(int32_t at) const {
        if (keys.size() < 2) return -1;
        const auto it = std::upper_bound(keys.begin(), keys.end(), at, [](int32_t v, const Key& k) { return v < k.at; });
        return static_cast<int>(std::max<std::ptrdiff_t>(0, std::min<std::ptrdiff_t>(it - keys.begin() - 1, static_cast<std::ptrdiff_t>(keys.size()) - 2)));
    }
};

inline Pose sane(Pose p) {
    const auto in = [](float v, float lo, float hi, float other) { return std::isfinite(v) ? std::max(lo, std::min(hi, v)) : other; };
    p.dx = in(p.dx, -kFar, kFar, 0.f); p.dy = in(p.dy, -kFar, kFar, 0.f);
    p.scale = in(p.scale, kLeastScale, kMostScale, 1.f);
    p.angle = in(p.angle, -1e4f, 1e4f, 0.f);
    p.alpha = in(p.alpha, 0.f, 1.f, 1.f);
    p.turn = in(p.turn, -1e4f, 1e4f, 0.f); p.tilt = in(p.tilt, -4.f, 4.f, 0.f);
    p.walk = sane(p.walk);
    return p;
}

/** A inclinação num keyframe entre dois troços de [h0] e [h1] frames, que sobem [s0] e [s1] por frame: zero onde o movimento volta para trás. */
inline float slope(float s0, float s1, float h0, float h1) {
    if (s0 * s1 <= 0.f) return 0.f;
    const float w0 = 2.f * h1 + h0, w1 = h1 + 2.f * h0;
    return (w0 + w1) / (w0 / s0 + w1 / s1);
}
/** Quanto do caminho está feito a [u] do troço, nos ritmos que não são o suave. */
inline float glide(int32_t ease, float u) {
    return ease == Cut ? 0.f : ease == SpeedUp ? camera::bezierEase(0.5f, 0.f, 1.f, 1.f, u) : ease == SlowDown ? camera::bezierEase(0.f, 0.f, 0.5f, 1.f, u) :
           ease == Overshoot ? camera::bezierEase(0.34f, 1.56f, 0.64f, 1.f, u) : u;
}

namespace detail {
constexpr int kParts = 12;
inline void split(const Pose& p, float v[kParts]) { v[0] = p.dx; v[1] = p.dy; v[2] = std::log(p.scale); v[3] = p.angle; v[4] = p.alpha; v[5] = p.turn; v[6] = p.tilt; v[7] = p.walk.x; v[8] = p.walk.y; v[9] = p.walk.z; v[10] = p.walk.yaw; v[11] = p.walk.pitch; }
inline Pose join(const float v[kParts]) { return sane({v[0], v[1], std::exp(v[2]), v[3], v[4], v[5], v[6], {v[7], v[8], v[9], v[10], v[11]}}); }
/** A inclinação (por frame) da parte [c] no keyframe [i]: zero nas pontas e onde o movimento volta para trás. */
inline float slope(const std::vector<Key>& K, size_t i, int c) {
    if (i == 0 || i + 1 >= K.size() || K[i - 1].ease == Cut || K[i].ease == Cut) return 0.f;
    float a[kParts], b[kParts], d[kParts];
    split(K[i - 1].pose, a); split(K[i].pose, b); split(K[i + 1].pose, d);
    const float h0 = static_cast<float>(K[i].at - K[i - 1].at), h1 = static_cast<float>(K[i + 1].at - K[i].at);
    return motion::slope((b[c] - a[c]) / h0, (d[c] - b[c]) / h1, h0, h1);
}
}  // namespace detail

/** Onde a coisa está no frame [t]. */
inline Pose at(const Motion& m, float t) {
    const std::vector<Key>& K = m.keys;
    if (K.empty()) return {};
    if (t <= static_cast<float>(K.front().at)) return K.front().pose;
    if (t >= static_cast<float>(K.back().at)) return K.back().pose;
    size_t i = 0;
    while (i + 2 < K.size() && t >= static_cast<float>(K[i + 1].at)) ++i;
    const Key &a = K[i], &b = K[i + 1];
    if (t == static_cast<float>(a.at)) return a.pose;
    const float h = static_cast<float>(b.at - a.at), u = (t - static_cast<float>(a.at)) / h;
    float x[detail::kParts], y[detail::kParts], v[detail::kParts];
    detail::split(a.pose, x); detail::split(b.pose, y);
    if (a.ease == Smooth) {
        const float u2 = u * u, u3 = u2 * u;
        for (int c = 0; c < detail::kParts; ++c)
            v[c] = x[c] == y[c] ? x[c] : (2 * u3 - 3 * u2 + 1) * x[c] + (u3 - 2 * u2 + u) * h * detail::slope(K, i, c) + (3 * u2 - 2 * u3) * y[c] + (u3 - u2) * h * detail::slope(K, i + 1, c);
    } else {
        const float k = glide(a.ease, u);
        for (int c = 0; c < detail::kParts; ++c) v[c] = x[c] + (y[c] - x[c]) * k;
    }
    return detail::join(v);
}

/** Entre duas poses, em linha reta. */
inline Pose between(const Pose& a, const Pose& b, float u) {
    float x[detail::kParts], y[detail::kParts];
    detail::split(a, x); detail::split(b, y);
    for (int c = 0; c < detail::kParts; ++c) x[c] += (y[c] - x[c]) * u;
    return detail::join(x);
}

/** Uma pose como transformação: roda e cresce à volta de (px, py) e depois anda. */
inline Xform xform(const Pose& p, float px, float py) {
    if (p.still()) return {};
    Xform x = Xform::around(px, py, p.scale, std::remainder(p.angle, 6.2831853f));
    x.ox += p.dx; x.oy += p.dy;
    return x;
}
inline Xform xformAt(const Motion& m, int64_t frame) { return m.empty() ? Xform{} : xform(at(m, static_cast<float>(frame)), m.px, m.py); }

/** A pose que dá [x]; [turned]: o ângulo com as voltas todas. */
inline Pose poseOf(const Xform& x, float px, float py, float turned, float alpha) {
    float qx, qy;
    x.apply(px, py, &qx, &qy);
    return sane({qx - px, qy - py, x.scale, turned, alpha, 0.f, 0.f, {}});
}

/** Marca [pose] no frame [at]: muda o keyframe que lá está ou põe um novo, que continua como o troço em que entrou. */
inline void put(Motion& m, int32_t at, const Pose& pose) {
    at = std::max(0, std::min(kLastFrame, at));
    const int i = m.find(at);
    if (i >= 0) { m.keys[static_cast<size_t>(i)].pose = sane(pose); return; }
    const auto it = std::upper_bound(m.keys.begin(), m.keys.end(), at, [](int32_t v, const Key& k) { return v < k.at; });
    Key k;
    k.at = at;
    k.pose = sane(pose);
    if (it != m.keys.begin()) k.ease = (it - 1)->ease;
    m.keys.insert(it, k);
}
inline bool remove(Motion& m, int32_t at) {
    const int i = m.find(at);
    if (i < 0) return false;
    m.keys.erase(m.keys.begin() + i);
    return true;
}
/** Leva o keyframe [i] para o frame [to], sem passar pelos vizinhos. Devolve onde ficou. */
inline int32_t slide(Motion& m, int i, int32_t to) {
    const size_t k = static_cast<size_t>(i);
    const int32_t lo = i > 0 ? m.keys[k - 1].at + 1 : 0, hi = k + 1 < m.keys.size() ? m.keys[k + 1].at - 1 : kLastFrame;
    return m.keys[k].at = std::max(lo, std::min(std::max(lo, hi), to));
}
/** Tudo [by] frames mais à frente. */
inline void shift(Motion& m, int32_t by) { for (Key& k : m.keys) k.at = std::max(-kLastFrame, std::min(kLastFrame, k.at + by)); }
/** Muda o ponto à volta do qual roda, sem que nada saia do sítio em nenhum keyframe. */
inline void repivot(Motion& m, float px, float py) {
    for (Key& k : m.keys) {
        const Pose was = k.pose;
        k.pose = poseOf(xform(was, m.px, m.py), px, py, was.angle, was.alpha);
        k.pose.turn = was.turn; k.pose.tilt = was.tilt; k.pose.walk = was.walk;
    }
    m.px = px; m.py = py;
}
/** Os frames que é preciso haver para se chegar ao último keyframe. */
inline int64_t length(const Motion& m) { return m.empty() ? 0 : static_cast<int64_t>(m.keys.back().at) + 1; }

/** O que veio de um ficheiro, posto em ordem. */
inline void tidy(Motion& m) {
    for (Key& k : m.keys) {
        k.pose = sane(k.pose);
        k.at = std::max(-kLastFrame, std::min(kLastFrame, k.at));
        if (k.ease < 0 || k.ease >= kEases) k.ease = Smooth;
    }
    std::stable_sort(m.keys.begin(), m.keys.end(), [](const Key& a, const Key& b) { return a.at < b.at; });
    m.keys.erase(std::unique(m.keys.begin(), m.keys.end(), [](const Key& a, const Key& b) { return a.at == b.at; }), m.keys.end());
    if (!std::isfinite(m.px) || !std::isfinite(m.py)) m.px = m.py = 0.f;
}

}  // namespace studio::motion
