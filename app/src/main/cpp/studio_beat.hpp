// As batidas de uma música: onde o ouvido bate o pé. Mede quanto o som salta em cada centésimo de segundo (os graves contam mais), descobre de
// quanto em quanto tempo isso se repete, e escolhe o caminho de saltos que melhor segue esse passo. Só contas; quem o chama fá-lo fora do ecrã.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "studio_sound.hpp"

namespace studio::beat {

constexpr int kHop = sound::kRate / 100;       // amostras por ponto
constexpr int kSlowest = 100, kFastest = 32;   // pontos entre batidas: de 60 a quase 190 por minuto

/** Quanto o som salta em cada ponto; o desvio fica a valer 1. */
inline std::vector<float> jumps(const sound::Pcm& pcm) {
    const int64_t n = pcm.ready() / kHop;
    std::vector<float> out(static_cast<size_t>(std::max<int64_t>(0, n)), 0.f);
    const float soft = 1.f - std::exp(-2.f * 3.14159265f * 160.f / static_cast<float>(sound::kRate));
    float low = 0.f, wasLow = 0.f, wasRest = 0.f;
    for (int64_t i = 0; i < n; ++i) {
        float a = 0.f, b = 0.f;
        for (int k = 0; k < kHop; ++k) {
            const int16_t* s = pcm.at(i * kHop + k);
            const float v = static_cast<float>(s[0] + s[1]) / 65536.f;
            low += (v - low) * soft;
            a += low * low; b += (v - low) * (v - low);
        }
        const float la = std::log(1.f + 3000.f * a / static_cast<float>(kHop)), lb = std::log(1.f + 3000.f * b / static_cast<float>(kHop));
        out[static_cast<size_t>(i)] = 1.6f * std::max(0.f, la - wasLow) + std::max(0.f, lb - wasRest);
        wasLow = la; wasRest = lb;
    }
    double sum = 0., all = 0.;
    for (const float v : out) { sum += static_cast<double>(v); all += static_cast<double>(v) * static_cast<double>(v); }
    const double m = out.empty() ? 0. : sum / static_cast<double>(out.size()), dev = out.empty() ? 0. : std::sqrt(std::max(0., all / static_cast<double>(out.size()) - m * m));
    if (dev < 1e-3) return {};  // silêncio, ou um som sempre igual
    for (float& v : out) v = static_cast<float>((static_cast<double>(v) - m) / dev);
    return out;
}
/** De quantos em quantos pontos o som se repete. */
inline float pace(const std::vector<float>& e) {
    const int n = static_cast<int>(std::min<size_t>(e.size(), 100 * 90));  // minuto e meio chega
    const auto same = [&](int lag) { double s = 0.; for (int i = lag; i < n; ++i) s += static_cast<double>(e[static_cast<size_t>(i)] * (e[static_cast<size_t>(i - lag)] + 0.5f * (e[static_cast<size_t>(std::max(0, i - lag - 1))] + e[static_cast<size_t>(i - lag + 1)]))); return s / std::max(1, n - lag); };
    double best = -1e30;
    int at = 50;
    for (int lag = kFastest; lag <= kSlowest; ++lag) {
        const double off = std::log2(lag / 50.), v = (same(lag) + 0.5 * same(lag * 2)) * std::exp(-0.5 * off * off / 0.8);  // na dúvida, perto de 120 por minuto
        if (v > best) { best = v; at = lag; }
    }
    // entre dois pontos: vê-se bem mais longe, onde o erro já se juntou
    double top = -1e30;
    float fine = static_cast<float>(at);
    for (int k = -10; k <= 10; ++k) {
        const float p = static_cast<float>(at) + static_cast<float>(k) * 0.1f;
        double s = 0.;
        for (int m = 1; m <= 8; ++m) if (const int lag = static_cast<int>(std::lround(p * static_cast<float>(m))); lag < n / 2) s += same(lag);
        if (s > top) { top = s; fine = p; }
    }
    return fine;
}
/** Os instantes das batidas, em amostras. Vazio se não se ouve ritmo nenhum. */
inline std::vector<int64_t> find(const sound::Pcm& pcm) {
    const std::vector<float> e = jumps(pcm);
    const int n = static_cast<int>(e.size());
    if (n < kSlowest * 2) return {};
    const float p = pace(e);
    std::vector<float> score(static_cast<size_t>(n));
    std::vector<int> from(static_cast<size_t>(n), -1);
    const int lo = std::max(1, static_cast<int>(p * 0.6f)), hi = static_cast<int>(p * 1.6f) + 1;
    std::vector<float> cost(static_cast<size_t>(hi + 1));
    for (int d = lo; d <= hi; ++d) { const float l = std::log(static_cast<float>(d) / p); cost[static_cast<size_t>(d)] = 120.f * l * l; }
    for (int i = 0; i < n; ++i) {
        float best = 0.f;
        for (int d = lo; d <= hi && d <= i; ++d) if (const float v = score[static_cast<size_t>(i - d)] - cost[static_cast<size_t>(d)]; v > best) { best = v; from[static_cast<size_t>(i)] = i - d; }
        score[static_cast<size_t>(i)] = e[static_cast<size_t>(i)] + best;
    }
    int at = n - 1;
    for (int i = std::max(0, n - hi); i < n; ++i) if (score[static_cast<size_t>(i)] > score[static_cast<size_t>(at)]) at = i;
    std::vector<int> v;
    for (; at >= 0; at = from[static_cast<size_t>(at)]) v.push_back(at);
    std::reverse(v.begin(), v.end());
    // antes de a música começar e depois de acabar não há batidas
    const auto heard = [&](int i) { float m = -1e9f; for (int k = std::max(0, i - 3); k <= std::min(n - 1, i + 3); ++k) m = std::max(m, e[static_cast<size_t>(k)]); return m > 0.5f; };
    while (!v.empty() && !heard(v.back())) v.pop_back();
    size_t skip = 0;
    while (skip < v.size() && !heard(v[skip])) ++skip;
    std::vector<int64_t> out;
    for (size_t i = skip; i < v.size(); ++i) out.push_back(static_cast<int64_t>(v[i]) * kHop);
    if (out.size() < 3) out.clear();
    return out;
}

}  // namespace studio::beat
