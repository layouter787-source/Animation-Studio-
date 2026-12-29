// Que boca faz a voz em cada instante. Ouve-se o som de 10 em 10 ms, vê-se a forma dele (as bandas graves e agudas, como o ouvido) e uma
// rede pequena, ensinada por nós com vozes de muita gente a ler (studio_mouthdata.hpp), diz quanto se parece com cada boca. Depois escolhe-se
// uma boca por frame, sem tremer: fechar os lábios num M, B ou P vê-se sempre; as outras só mudam se valer a pena.
//
// Não sabe palavras nem línguas: só a forma do som. É tudo no telemóvel.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include "studio_mouthdata.hpp"

namespace studio::mouth {

/** As bocas que se desenham. */
enum Shape : int { Closed, A, E, O, U, F, S, kShapes };
/** O que a rede distingue: o silêncio e os lábios fechados (M, B, P) dão a mesma boca. */
enum Sound : int { Silence, Lips = kShapes, kSounds };

constexpr int kRate = 16000, kHop = 160, kWindow = 400, kFft = 512, kBands = 24, kShapeNums = 13, kFeatures = kShapeNums + 1;
constexpr int kAround[] = {-9, -6, -4, -2, -1, 0, 1, 2, 4, 6, 9};  // os instantes à volta que ajudam a decidir
constexpr int kInputs = kFeatures * static_cast<int>(sizeof(kAround) / sizeof(kAround[0]));
constexpr int kHidden = 40;
static_assert(sizeof(data::kWeights) == static_cast<size_t>((kInputs + 1) * kHidden + (kHidden + 1) * kSounds));  // os pesos são desta rede

using Feature = std::array<float, kFeatures>;

/** De [rate] para 16 kHz, um canal, com um filtro para os agudos não se dobrarem. [take](i): a amostra i. */
template <class Take> std::vector<float> resample(int64_t n, int rate, Take&& take) {
    const double step = static_cast<double>(rate) / kRate;
    const int half = static_cast<int>(std::ceil(step * 6.));
    std::vector<float> out(static_cast<size_t>(static_cast<double>(n) / step));
    const int phases = 32;
    std::vector<float> kernel(static_cast<size_t>(phases * (2 * half + 1)));
    for (int p = 0; p < phases; ++p) {
        double sum = 0;
        for (int k = -half; k <= half; ++k) {
            const double x = (k - static_cast<double>(p) / phases) / step, w = std::fabs(x) < 6. ? 0.5 + 0.5 * std::cos(M_PI * x / 6.) : 0.;
            sum += kernel[static_cast<size_t>(p * (2 * half + 1) + k + half)] = static_cast<float>(w * (x == 0. ? 1. : std::sin(M_PI * x) / (M_PI * x)));
        }
        for (int k = 0; k <= 2 * half; ++k) kernel[static_cast<size_t>(p * (2 * half + 1) + k)] /= static_cast<float>(sum);
    }
    for (size_t i = 0; i < out.size(); ++i) {
        const double at = static_cast<double>(i) * step;
        const int64_t c = static_cast<int64_t>(at);
        const float* const row = &kernel[static_cast<size_t>(static_cast<int>((at - static_cast<double>(c)) * phases) * (2 * half + 1))];
        float v = 0;
        for (int k = -half; k <= half; ++k) if (c + k >= 0 && c + k < n) v += row[k + half] * take(c + k);
        out[i] = v;
    }
    return out;
}

/** A forma do som de 10 em 10 ms, já descontado o jeito da voz e do microfone. */
inline std::vector<Feature> listen(const std::vector<float>& s) {
    static const struct Tables {
        float window[kWindow], cos[kFft / 2], sin[kFft / 2], dct[kShapeNums][kBands], up[kFft / 2 + 1];
        int band[kFft / 2 + 1], rev[kFft];
        Tables() {
            for (int i = 0; i < kWindow; ++i) window[i] = static_cast<float>(0.54 - 0.46 * std::cos(2 * M_PI * i / (kWindow - 1)));
            for (int i = 0; i < kFft / 2; ++i) { cos[i] = static_cast<float>(std::cos(2 * M_PI * i / kFft)); sin[i] = static_cast<float>(-std::sin(2 * M_PI * i / kFft)); }
            for (int i = 0; i < kFft; ++i) { rev[i] = 0; for (int b = 1, r = kFft / 2; b < kFft; b <<= 1, r >>= 1) if (i & b) rev[i] |= r; }
            const auto mel = [](double hz) { return 1127. * std::log(1. + hz / 700.); };
            const double low = mel(100), high = mel(7200);
            for (int i = 0; i <= kFft / 2; ++i) {  // entre que bandas cai cada frequência, e quanto dela é da de cima
                const double x = (mel(static_cast<double>(i) * kRate / kFft) - low) / (high - low) * (kBands + 1);
                band[i] = static_cast<int>(std::floor(x)) - 1;
                up[i] = static_cast<float>(x - std::floor(x));
            }
            for (int k = 0; k < kShapeNums; ++k) for (int b = 0; b < kBands; ++b) dct[k][b] = static_cast<float>(std::cos(M_PI * k * (b + 0.5) / kBands) * std::sqrt(2. / kBands));
        }
    } T;
    const int n = s.size() < static_cast<size_t>(kWindow) ? 0 : static_cast<int>((s.size() - kWindow) / kHop) + 1;
    std::vector<Feature> out(static_cast<size_t>(n));
    std::vector<float> loud(static_cast<size_t>(n));
    float re[kFft], im[kFft];
    for (int f = 0; f < n; ++f) {
        const float* const x = &s[static_cast<size_t>(f) * kHop];
        float energy = 1e-7f;
        for (int i = 0; i < kFft; ++i) re[i] = im[i] = 0.f;
        for (int i = 0; i < kWindow; ++i) {
            energy += x[i] * x[i] / kWindow;
            re[T.rev[i]] = T.window[i] * (x[i] - 0.97f * (i ? x[i - 1] : x[0]));  // os agudos, mais fracos, puxados para cima
        }
        for (int len = 2; len <= kFft; len <<= 1)
            for (int a = 0; a < kFft; a += len)
                for (int k = 0; k < len / 2; ++k) {
                    const int i = a + k, j = i + len / 2, w = k * (kFft / len);
                    const float r = re[j] * T.cos[w] - im[j] * T.sin[w], m = re[j] * T.sin[w] + im[j] * T.cos[w];
                    re[j] = re[i] - r; im[j] = im[i] - m;
                    re[i] += r; im[i] += m;
                }
        float bands[kBands] = {};
        for (int i = 0; i <= kFft / 2; ++i) {
            const float p = re[i] * re[i] + im[i] * im[i];
            if (T.band[i] >= 0 && T.band[i] < kBands) bands[T.band[i]] += p * (1.f - T.up[i]);
            if (T.band[i] + 1 >= 0 && T.band[i] + 1 < kBands) bands[T.band[i] + 1] += p * T.up[i];
        }
        for (float& b : bands) b = std::log(b + 1e-6f);
        for (int k = 0; k < kShapeNums; ++k) { float v = 0; for (int b = 0; b < kBands; ++b) v += T.dct[k][b] * bands[b]; out[static_cast<size_t>(f)][static_cast<size_t>(k)] = v; }
        loud[static_cast<size_t>(f)] = out[static_cast<size_t>(f)][kShapeNums] = 10.f * std::log10(energy);
    }
    if (!n) return out;
    // o normal desta voz tira-se só de onde ela se ouve
    std::vector<float> sorted = loud;
    const size_t top = sorted.size() * 95 / 100;
    std::nth_element(sorted.begin(), sorted.begin() + static_cast<std::ptrdiff_t>(top), sorted.end());
    const float peak = sorted[top];
    if (peak < -58.f) {  // ninguém falou: só o ruído do microfone
        for (Feature& f : out) { f.fill(0.f); f[0] = f[kShapeNums] = -4.f; }
        return out;
    }
    Feature mean{}, spread{};
    float count = 0;
    for (size_t f = 0; f < out.size(); ++f) if (loud[f] > peak - 25.f) { ++count; for (size_t k = 0; k < kShapeNums; ++k) { mean[k] += out[f][k]; spread[k] += out[f][k] * out[f][k]; } }
    for (size_t k = 0; k < kShapeNums; ++k) { mean[k] /= std::max(1.f, count); spread[k] = std::sqrt(std::max(1e-2f, spread[k] / std::max(1.f, count) - mean[k] * mean[k])); }
    for (Feature& f : out) {
        for (size_t k = 0; k < kShapeNums; ++k) f[k] = std::max(-4.f, std::min(4.f, (f[k] - mean[k]) / spread[k]));
        f[kShapeNums] = std::max(-4.f, std::min(1.f, (f[kShapeNums] - peak) / 12.f + 1.f));
    }
    return out;
}

using Guess = std::array<float, kSounds>;  // quanto se parece com cada um (somam 1)

inline std::vector<Guess> guess(const std::vector<Feature>& in) {
    std::vector<Guess> out(in.size());
    const int8_t* const w1 = data::kWeights;
    const int8_t* const w2 = w1 + (kInputs + 1) * kHidden;
    const int last = static_cast<int>(in.size()) - 1;
    for (int f = 0; f <= last; ++f) {
        float hidden[kHidden];
        for (int h = 0; h < kHidden; ++h) {
            const int8_t* w = w1 + h * (kInputs + 1);
            float v = static_cast<float>(w[kInputs]) * data::kBias1;
            for (const int d : kAround) for (const float x : in[static_cast<size_t>(std::max(0, std::min(last, f + d)))]) v += x * static_cast<float>(*w++) * data::kScale1;
            hidden[h] = std::max(0.f, v);
        }
        Guess& g = out[static_cast<size_t>(f)];
        float most = -1e9f, sum = 0;
        for (int k = 0; k < kSounds; ++k) {
            const int8_t* const w = w2 + k * (kHidden + 1);
            float v = static_cast<float>(w[kHidden]) * data::kBias2;
            for (int h = 0; h < kHidden; ++h) v += hidden[h] * static_cast<float>(w[h]) * data::kScale2;
            most = std::max(most, g[static_cast<size_t>(k)] = v);
        }
        for (float& v : g) sum += v = std::exp(v - most);
        for (float& v : g) v /= sum;
    }
    return out;
}

/** A boca de cada frame da animação, a [fps]. [begin]: a que segundos do som começa o primeiro. */
inline std::vector<int> shapes(const std::vector<Guess>& g, int fps, int frames, double begin = 0.) {
    std::vector<int> out(static_cast<size_t>(std::max(0, frames)), Closed);
    if (g.empty() || frames <= 0) return out;
    // a boca chega um bocadinho antes do som: é assim que se fala, e é assim que parece certo
    constexpr double kLead = 0.03;
    std::vector<std::array<float, kShapes>> score(out.size());
    for (size_t f = 0; f < out.size(); ++f) {
        const double t0 = begin + static_cast<double>(f) / fps + kLead - 0.0125, t1 = t0 + 1. / fps;
        const int a = static_cast<int>(std::floor(t0 * 100.)), b = std::max(a + 1, static_cast<int>(std::floor(t1 * 100.)));
        std::array<float, kShapes> sum{};
        float lips = 0, n = 0;
        for (int i = a; i < b; ++i) {
            ++n;
            if (i < 0 || i >= static_cast<int>(g.size())) { sum[Closed] += 1.f; continue; }
            const Guess& q = g[static_cast<size_t>(i)];
            for (size_t k = 0; k < kShapes; ++k) sum[k] += q[k];
            lips = std::max(lips, q[Lips]);
        }
        for (float& v : sum) v /= n;
        sum[Closed] = std::max(sum[Closed], lips);  // os lábios fecham-se num instante, e nota-se quando faltam
        for (size_t k = 0; k < kShapes; ++k) score[f][k] = std::log(sum[k] + 0.02f);
    }
    // o melhor caminho: mudar custa, para a boca não tremer
    const float change = 0.75f * static_cast<float>(std::max(8, std::min(60, fps))) / 24.f;
    std::vector<std::array<int8_t, kShapes>> from(out.size());
    std::array<float, kShapes> best = score[0];
    for (size_t f = 1; f < out.size(); ++f) {
        const int top = static_cast<int>(std::max_element(best.begin(), best.end()) - best.begin());
        std::array<float, kShapes> next;
        for (size_t k = 0; k < kShapes; ++k) {
            const float jump = best[static_cast<size_t>(top)] - change;
            const bool stay = best[k] >= jump;
            from[f][k] = static_cast<int8_t>(stay ? static_cast<int>(k) : top);
            next[k] = (stay ? best[k] : jump) + score[f][k];
        }
        best = next;
    }
    int k = static_cast<int>(std::max_element(best.begin(), best.end()) - best.begin());
    for (size_t f = out.size(); f-- > 0;) { out[f] = k; if (f) k = from[f][static_cast<size_t>(k)]; }
    return out;
}

}  // namespace studio::mouth
