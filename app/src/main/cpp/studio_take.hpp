// Gravar o gesto: o que os dedos fizeram enquanto o filme corria (uma pose por instante) passa a movimento com poucos keyframes, para se
// poder corrigir à mão. Junta-se um keyframe onde a curva mais se afasta do gesto, até a diferença não se ver.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

#include "studio_motion.hpp"

namespace studio::motion {

/** Troca o que havia entre o primeiro e o último instante de [take] por ele. O resto do movimento fica. */
inline void replace(Motion& m, const std::vector<Key>& take) {
    if (take.empty()) return;
    const auto from = std::lower_bound(m.keys.begin(), m.keys.end(), take.front().at, [](const Key& k, int32_t v) { return k.at < v; });
    const auto to = std::upper_bound(from, m.keys.end(), take.back().at, [](int32_t v, const Key& k) { return v < k.at; });
    m.keys.insert(m.keys.erase(from, to), take.begin(), take.end());
}

/** O gesto sem os tremores: cada instante é a média dos que tem à volta, até [reach] para cada lado. As pontas não saem do sítio. */
inline std::vector<Key> steady(const std::vector<Key>& take, float reach) {
    std::vector<Key> out = take;
    if (reach < 1.f) return out;
    const size_t n = take.size();
    std::vector<float> v(n * detail::kParts);
    for (size_t i = 0; i < n; ++i) detail::split(take[i].pose, &v[i * detail::kParts]);
    // cada amostra vale o tempo que durou: com imagens a horas incertas a média não puxa para onde há mais
    const auto span = [&](size_t i) { return static_cast<float>(take[std::min(n - 1, i + 1)].at - take[i > 0 ? i - 1 : 0].at); };
    for (size_t i = 1; i + 1 < n; ++i) {
        const float c = static_cast<float>(take[i].at), r = std::min({reach, c - static_cast<float>(take.front().at), static_cast<float>(take.back().at) - c});
        float sum = 0.f, s[detail::kParts] = {};
        const auto add = [&](size_t j) {
            const float d = (static_cast<float>(take[j].at) - c) / (r + 1.f);
            if (std::fabs(d) >= 1.f) return false;
            const float w = (1.f - d * d) * (1.f - d * d) * span(j);
            sum += w;
            for (int k = 0; k < detail::kParts; ++k) s[k] += w * v[j * detail::kParts + static_cast<size_t>(k)];
            return true;
        };
        add(i);
        for (size_t j = i; j-- > 0 && add(j);) {}
        for (size_t j = i + 1; j < n && add(j); ++j) {}
        if (sum > 0.f) { for (float& x : s) x /= sum; out[i].pose = detail::join(s); }
    }
    return out;
}

/**
 * Põe o gesto [take] em [m] com os keyframes que forem precisos. [size]: a que distância do ponto de rodar está a beira do que se mexe;
 * [slack]: quanto se pode afastar do gesto, na mesma medida; [smooth], de 0 a 1: quanto se alisa; [reach]: até que distância, no máximo.
 */
inline void record(Motion& m, const std::vector<Key>& take, float smooth, float size, float slack, float reach = 30.f) {
    if (take.size() < 2) return;
    smooth = std::max(0.f, std::min(1.f, smooth));
    const std::vector<Key> want = steady(take, smooth * reach);
    slack = std::max(1e-3f, slack * (1.f + 3.f * smooth));
    const auto away = [&](const Pose& a, const Pose& b) {
        return (std::hypot(a.dx - b.dx, a.dy - b.dy) + size * (std::fabs(std::log(a.scale / b.scale)) + std::fabs(a.angle - b.angle) + std::fabs(a.turn - b.turn) + std::fabs(a.tilt - b.tilt) + std::fabs(a.walk.yaw - b.walk.yaw) + std::fabs(a.walk.pitch - b.walk.pitch) + 2.f * std::hypot(a.walk.x - b.walk.x, std::hypot(a.walk.y - b.walk.y, a.walk.z - b.walk.z)))) / slack + std::fabs(a.alpha - b.alpha) * 60.f;
    };
    const auto knot = [&](size_t i) { Key k = want[i]; k.ease = Smooth; return k; };
    replace(m, {knot(0), knot(want.size() - 1)});
    const size_t first = static_cast<size_t>(m.find(want.front().at));
    struct Span { size_t a, b, worst; float gap; };  // de que instante a que instante; onde a curva mais se afasta, e quanto
    // um troço só depende dos keyframes das pontas dele e dos vizinhos desses. Vai em curva; se uma reta chega e a curva não, em reta
    // (a curva sai parada das pontas, e o dedo já ia lançado)
    const auto measure = [&](Span& s, size_t i) {
        Motion near;
        const size_t k = first + i, lo = k > 0 ? k - 1 : 0;
        near.keys.assign(m.keys.begin() + static_cast<std::ptrdiff_t>(lo), m.keys.begin() + static_cast<std::ptrdiff_t>(std::min(m.keys.size(), k + 3)));
        for (const int32_t ease : {Smooth, Linear}) {
            near.keys[k - lo].ease = ease;
            float gap = 0.f;
            size_t worst = s.a;
            for (size_t j = s.a + 1; j < s.b; ++j) if (const float d = away(at(near, static_cast<float>(want[j].at)), want[j].pose); d > gap) { gap = d; worst = j; }
            if (ease != Smooth && gap > 1.f) break;
            s.gap = gap; s.worst = worst;
            m.keys[k].ease = ease;
            if (gap <= 1.f) break;
        }
    };
    std::vector<Span> spans = {{0, want.size() - 1, 0, 0.f}};
    measure(spans[0], 0);
    for (;;) {
        const size_t i = static_cast<size_t>(std::max_element(spans.begin(), spans.end(), [](const Span& a, const Span& b) { return a.gap < b.gap; }) - spans.begin());
        const Span s = spans[i];
        if (s.gap <= 1.f) break;
        m.keys.insert(m.keys.begin() + static_cast<std::ptrdiff_t>(first + i + 1), knot(s.worst));
        spans[i].b = s.worst;
        spans.insert(spans.begin() + static_cast<std::ptrdiff_t>(i + 1), Span{s.worst, s.b, 0, 0.f});
        for (size_t j = i > 0 ? i - 1 : 0; j < std::min(spans.size(), i + 3); ++j) measure(spans[j], j);
    }
    // os que ficaram a mais: tira-se cada um que não faz falta
    for (size_t i = 1; i < spans.size();) {
        const size_t lo = i > 1 ? i - 2 : 0, hi = std::min(spans.size(), i + 2);  // o que pode mudar
        const std::vector<Key> keys(m.keys.begin() + static_cast<std::ptrdiff_t>(first + lo), m.keys.begin() + static_cast<std::ptrdiff_t>(first + hi));
        const std::vector<Span> had(spans.begin() + static_cast<std::ptrdiff_t>(lo), spans.begin() + static_cast<std::ptrdiff_t>(hi));
        const Key gone = m.keys[first + i];
        const Span cut = spans[i];
        m.keys.erase(m.keys.begin() + static_cast<std::ptrdiff_t>(first + i));
        spans[i - 1].b = spans[i].b;
        spans.erase(spans.begin() + static_cast<std::ptrdiff_t>(i));
        bool fits = true;
        for (size_t j = lo; j + 1 < hi && fits; ++j) { measure(spans[j], j); fits = spans[j].gap <= 1.f; }
        if (fits) continue;
        m.keys.insert(m.keys.begin() + static_cast<std::ptrdiff_t>(first + i), gone);
        spans.insert(spans.begin() + static_cast<std::ptrdiff_t>(i), cut);
        std::copy(keys.begin(), keys.end(), m.keys.begin() + static_cast<std::ptrdiff_t>(first + lo));
        std::copy(had.begin(), had.end(), spans.begin() + static_cast<std::ptrdiff_t>(lo));
        ++i;
    }
}

}  // namespace studio::motion
