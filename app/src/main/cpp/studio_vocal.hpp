// O tratamento de uma voz: tirar o ruído, igualar, e as vozes de brincar. Só contas, sem ecrã nem Android.
//
// O ficheiro que se gravou nunca muda: uma receita ([Recipe]) diz o que se quer, e daqui sai outro som, inteiro e do mesmo tamanho. É esse que se
// ouve e que vai para o vídeo, por isso não podem sair diferentes.
//
// Faz-se em duas passagens. A primeira ouve tudo ([Study]): que ruído há por trás em cada momento, o tom da voz e quão alta está. A segunda passa o som
// por uma fila de passos ([Chain]). No fim um limitador que olha para a frente garante que nunca passa do máximo: por mais que se peça, não distorce.
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <complex>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "studio_recipe.hpp"
#include "studio_sound.hpp"

namespace studio::vocal {

using sound::kRate;
constexpr float kPi = 3.14159265358979f;

// ---------- contas de base ----------
using Cx = std::complex<float>;
constexpr int kSpan = 1024, kHop = kSpan / 4, kBins = kSpan / 2 + 1;
/** A transformada de Fourier de [kSpan] pontos, no mesmo sítio; [back]: de volta (sem dividir). */
inline void fourier(Cx* a, bool back) {
    static const auto T = [] { struct { std::array<Cx, kSpan / 2> w; std::array<uint16_t, kSpan> to; } t{}; for (int i = 0; i < kSpan / 2; ++i) t.w[static_cast<size_t>(i)] = std::polar(1.f, -2.f * kPi * static_cast<float>(i) / kSpan); for (int i = 0; i < kSpan; ++i) { int r = 0; for (int b = 1, k = i; b < kSpan; b <<= 1, k >>= 1) r = r << 1 | (k & 1); t.to[static_cast<size_t>(i)] = static_cast<uint16_t>(r); } return t; }();
    for (int i = 0; i < kSpan; ++i) if (const int j = T.to[static_cast<size_t>(i)]; j > i) std::swap(a[i], a[j]);
    for (int half = 1, step = kSpan / 2; half < kSpan; half *= 2, step /= 2)
        for (int at = 0; at < kSpan; at += half * 2)
            for (int k = 0; k < half; ++k) {
                const Cx w = T.w[static_cast<size_t>(k * step)];
                const float wi = back ? -w.imag() : w.imag(), br = a[at + k + half].real(), bi = a[at + k + half].imag();
                const Cx t(br * w.real() - bi * wi, br * wi + bi * w.real());
                a[at + k + half] = a[at + k] - t;
                a[at + k] += t;
            }
}
/** A janela com que se entra e se sai: as duas juntas, com o passo de um quarto, somam sempre dois. */
inline const std::array<float, kSpan>& window() { static const auto w = [] { std::array<float, kSpan> v{}; for (int i = 0; i < kSpan; ++i) v[static_cast<size_t>(i)] = std::sin(kPi * (static_cast<float>(i) + 0.5f) / kSpan); return v; }(); return w; }
inline float decibels(float g) { return 20.f * std::log10(std::max(1e-7f, g)); }
inline float gainOf(float db) { return std::pow(10.f, db / 20.f); }
/** Quanto fica do valor anterior em cada amostra para andar 63% em [ms]. */
inline float slow(float ms) { return std::exp(-1.f / (std::max(0.01f, ms) * 0.001f * kRate)); }

/** Um filtro de segunda ordem, em dois canais. */
struct Filter {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z[2][2] = {};
    enum Kind { Low, High, Peak, LowShelf, HighShelf, Band };
    static Filter make(Kind kind, double hz, double q, double db = 0) {
        const double A = std::pow(10., db / 40.), w = 2. * M_PI * std::min(hz, kRate * 0.48) / kRate, c = std::cos(w), al = std::sin(w) / (2. * q), s = 2. * std::sqrt(A) * al;
        double b[3], a[3];
        switch (kind) {
            case Low: b[0] = b[2] = (1 - c) / 2; b[1] = 1 - c; a[0] = 1 + al; a[1] = -2 * c; a[2] = 1 - al; break;
            case High: b[0] = b[2] = (1 + c) / 2; b[1] = -1 - c; a[0] = 1 + al; a[1] = -2 * c; a[2] = 1 - al; break;
            case Peak: b[0] = 1 + al * A; b[1] = -2 * c; b[2] = 1 - al * A; a[0] = 1 + al / A; a[1] = -2 * c; a[2] = 1 - al / A; break;
            case LowShelf: b[0] = A * (A + 1 - (A - 1) * c + s); b[1] = 2 * A * (A - 1 - (A + 1) * c); b[2] = A * (A + 1 - (A - 1) * c - s); a[0] = A + 1 + (A - 1) * c + s; a[1] = -2 * (A - 1 + (A + 1) * c); a[2] = A + 1 + (A - 1) * c - s; break;
            case HighShelf: b[0] = A * (A + 1 + (A - 1) * c + s); b[1] = -2 * A * (A - 1 + (A + 1) * c); b[2] = A * (A + 1 + (A - 1) * c - s); a[0] = A + 1 - (A - 1) * c + s; a[1] = 2 * (A - 1 - (A + 1) * c); a[2] = A + 1 - (A - 1) * c - s; break;
            default: b[0] = al; b[1] = 0; b[2] = -al; a[0] = 1 + al; a[1] = -2 * c; a[2] = 1 - al; break;
        }
        Filter f;
        f.b0 = b[0] / a[0]; f.b1 = b[1] / a[0]; f.b2 = b[2] / a[0]; f.a1 = a[1] / a[0]; f.a2 = a[2] / a[0];
        return f;
    }
    float operator()(int ch, float x) {
        const double y = b0 * x + z[ch][0];
        z[ch][0] = b1 * x - a1 * y + z[ch][1];
        z[ch][1] = b2 * x - a2 * y + 1e-18;
        return static_cast<float>(y);
    }
};

/** Quão alto se ouve um som, como o medem a rádio e as plataformas de vídeo (BS.1770): o silêncio não conta. */
class Loudness {
public:
    void put(const float* x, size_t n) {
        for (size_t i = 0; i < n; ++i) {
            for (int c = 0; c < 2; ++c) { const float y = high_(c, shelf_(c, x[i * 2 + static_cast<size_t>(c)])); sum_ += static_cast<double>(y) * y; }
            if (++have_ == kRate / 10) { parts_.push_back(sum_ / have_); sum_ = 0; have_ = 0; }
        }
    }
    /** Em decibéis; -100 = não há voz nenhuma. */
    float value() const {
        std::vector<double> blocks;
        for (size_t i = 0; i + 3 < parts_.size(); ++i) blocks.push_back((parts_[i] + parts_[i + 1] + parts_[i + 2] + parts_[i + 3]) / 4);
        if (blocks.empty()) for (const double p : parts_) blocks.push_back(p);
        const auto mean = [&](double least) { double s = 0; size_t n = 0; for (const double b : blocks) if (b > least) { s += b; ++n; } return n ? s / static_cast<double>(n) : 0.; };
        const double first = mean(std::pow(10., (-70. + 0.691) / 10.));
        if (first <= 0.) return -100.f;
        return static_cast<float>(-0.691 + 10. * std::log10(mean(first * 0.1)));
    }

private:
    Filter shelf_ = Filter::make(Filter::HighShelf, 1682., 0.7072, 4.), high_ = Filter::make(Filter::High, 38., 0.5);
    double sum_ = 0;
    int have_ = 0;
    std::vector<double> parts_;
};

// ---------- ouvir tudo primeiro ----------
/** Dá [n] amostras (dois canais, -1 a 1) a partir de [at]. */
using Read = std::function<void(int64_t at, int n, float* out)>;

/** O que se fica a saber do som inteiro. */
struct Study {
    static constexpr int kStep = kRate / 100;         // um tom por centésimo de segundo
    static constexpr int kBlock = 18;                 // quantos passos tem cada bocado de ruído (uns 0,2 s)
    static constexpr int kPace = kSpan / 2;
    int64_t length = -1;
    bool noted = false, sung = false;                 // já se ouviu o ruído; já se achou o tom
    float loud = -100.f;
    float rest = 0.f;                                 // até onde chega o som nas pausas
    std::vector<std::array<float, kBins>> quiet;      // o ruído em cada bocado
    std::vector<float> period;                        // quantas amostras dura cada volta da voz; 0 = não é voz com tom
    std::vector<std::pair<int64_t, int32_t>> marks;   // onde bate cada volta, e quanto dura (negativo: sem tom)

    /** O ruído no instante [at]. */
    const std::array<float, kBins>* noise(int64_t at) const { return quiet.empty() ? nullptr : &quiet[static_cast<size_t>(std::max<int64_t>(0, std::min<int64_t>(static_cast<int64_t>(quiet.size()) - 1, at / (int64_t{kBlock} * kPace))))]; }

    /** Ouve o que ainda não se sabe. false = desistiu-se. */
    bool listen(const Read& read, int64_t n, bool noise, bool tone, const std::function<bool()>& quit) {
        if (length != n) *this = {};
        noise = noise && !noted; tone = tone && !sung;
        if (length == n && !noise && !tone) return true;
        length = -1;
        Loudness meter;
        std::vector<std::array<float, kBins>> least;
        std::array<float, kBins> soft{};
        std::vector<float> in(kSpan * 2, 0.f), tops, low;   // [low]: um canal, seis vezes mais devagar, para achar o tom
        Filter smooth = Filter::make(Filter::Low, 900., 0.7), deep = Filter::make(Filter::High, 60., 0.7);
        std::vector<Cx> z(kSpan);
        float hold = 0.f;
        int held = 0;
        const auto& w = window();
        size_t frame = 0;
        for (int64_t at = 0; at < n; at += kPace, ++frame) {
            if ((frame & 63) == 0 && quit()) return false;
            std::copy(in.begin() + kPace * 2, in.end(), in.begin());
            const int k = static_cast<int>(std::min<int64_t>(kPace, n - at));
            std::fill(in.begin() + (kSpan - kPace) * 2, in.end(), 0.f);
            float* fresh = &in[static_cast<size_t>(kSpan - kPace) * 2];
            read(at, k, fresh);
            meter.put(fresh, static_cast<size_t>(k));
            float most = 0.f;
            for (int i = 0; i < k * 2; ++i) most = std::max(most, std::fabs(fresh[i]));
            if (most > 1e-5f) tops.push_back(most);
            if (tone) for (int i = 0; i < kPace; ++i) { hold += deep(0, smooth(0, (fresh[i * 2] + fresh[i * 2 + 1]) * 0.5f)); if (++held == 6) { low.push_back(hold / 6.f); hold = 0.f; held = 0; } }
            if (!noise || k < kPace) continue;
            for (int i = 0; i < kSpan; ++i) z[static_cast<size_t>(i)] = Cx(in[static_cast<size_t>(i) * 2], in[static_cast<size_t>(i) * 2 + 1]) * w[static_cast<size_t>(i)];
            fourier(z.data(), false);
            if (frame == 0) continue;
            if ((frame - 1) % kBlock == 0) { least.emplace_back(); least.back().fill(1e30f); }
            for (int b = 0; b < kBins; ++b) {
                const float p = (std::norm(z[static_cast<size_t>(b)]) + std::norm(z[static_cast<size_t>((kSpan - b) % kSpan)])) * 0.5f;
                float& s = soft[static_cast<size_t>(b)];
                s = frame == 1 ? p : s * 0.8f + p * 0.2f;
                float& m = least.back()[static_cast<size_t>(b)];
                m = std::min(m, s);
            }
        }
        loud = meter.value();
        if (!tops.empty()) { const auto at = tops.begin() + static_cast<std::ptrdiff_t>(tops.size() / 8); std::nth_element(tops.begin(), at, tops.end()); rest = *at; }
        length = n;
        if (noise) { settle(least); noted = true; }
        if (tone) { marks.clear(); pitches(low); beats(read); sung = true; }
        return !quit();
    }

private:
    /** Do mais baixo de cada bocado ao ruído: o menor à volta (uma vogal comprida não é ruído) e nunca muito acima do que há no som inteiro. */
    void settle(const std::vector<std::array<float, kBins>>& least) {
        const int n = static_cast<int>(least.size());
        quiet.assign(least.size(), {});
        std::vector<float> all;
        for (size_t b = 0; b < kBins; ++b) {
            all.clear();
            for (const auto& l : least) if (l[b] > 1e-12f) all.push_back(l[b]);
            if (all.empty()) continue;
            std::nth_element(all.begin(), all.begin() + static_cast<std::ptrdiff_t>(all.size() / 5), all.end());
            const float top = all[all.size() / 5] * 4.f;
            for (int i = 0; i < n; ++i) {
                float m = 1e30f;
                for (int j = std::max(0, i - 4); j <= std::min(n - 1, i + 4); ++j) if (least[static_cast<size_t>(j)][b] > 1e-12f) m = std::min(m, least[static_cast<size_t>(j)][b]);
                quiet[static_cast<size_t>(i)][b] = m > 1e29f ? 0.f : std::min(m, top) * kBias;
            }
        }
        for (auto& q : quiet) {  // os vizinhos concordam: um risco solto não abre um buraco
            std::array<float, kBins> s = q;
            for (size_t b = 1; b + 1 < kBins; ++b) s[b] = (q[b - 1] + 2.f * q[b] + q[b + 1]) * 0.25f;
            q = s;
        }
    }
    static constexpr float kBias = 2.6f;              // o menor de vários fica abaixo da média: medido com ruído branco no teste

    /** O tom em cada centésimo: com que atraso o som mais se parece consigo próprio. */
    void pitches(const std::vector<float>& low) {
        constexpr int kLow = kRate / 6, kNear = kLow / 480, kFar = kLow / 62, kWide = 256;
        const int n = static_cast<int>(length / kStep) + 1;
        period.assign(static_cast<size_t>(n), 0.f);
        const int size = static_cast<int>(low.size());
        float last = 0.f;
        std::array<float, kFar + 2> like{};
        for (int i = 0; i < n; ++i) {
            const int from = i * (kLow / 100) - (kWide + kFar) / 2;
            if (from < 0 || from + kWide + kFar + 2 >= size) { last = 0.f; continue; }
            const float* s = &low[static_cast<size_t>(from)];
            float e0 = 1e-9f, e1 = 1e-9f;
            for (int k = 0; k < kWide; ++k) e0 += s[k] * s[k];
            if (e0 < 1e-6f * kWide) { last = 0.f; continue; }
            for (int k = 0; k < kWide; ++k) e1 += s[k + kNear - 1] * s[k + kNear - 1];
            float best = 0.f;
            int at = 0;
            for (int lag = kNear - 1; lag <= kFar + 1; ++lag) {
                float c = 0.f;
                for (int k = 0; k < kWide; ++k) c += s[k] * s[k + lag];
                like[static_cast<size_t>(lag)] = c / std::sqrt(e0 * e1);
                e1 += s[lag + kWide] * s[lag + kWide] - s[lag] * s[lag];
                e1 = std::max(1e-9f, e1);
            }
            for (int lag = kNear; lag <= kFar; ++lag) {
                const float c = like[static_cast<size_t>(lag)];
                if (c < like[static_cast<size_t>(lag - 1)] || c < like[static_cast<size_t>(lag + 1)]) continue;
                const float v = c - 0.08f * static_cast<float>(lag) / kFar - (last > 0.f ? 0.12f * std::min(1.f, std::fabs(std::log2(static_cast<float>(lag) / last))) : 0.f);  // prefere o mais curto, e o que continua o de antes
                if (v > best) { best = v; at = lag; }
            }
            if (!at || like[static_cast<size_t>(at)] < 0.55f) { last = 0.f; continue; }
            const float a = like[static_cast<size_t>(at - 1)], b = like[static_cast<size_t>(at)], c = like[static_cast<size_t>(at + 1)], d = a - 2.f * b + c;
            last = static_cast<float>(at) + (std::fabs(d) > 1e-6f ? std::max(-0.5f, std::min(0.5f, 0.5f * (a - c) / d)) : 0.f);
            period[static_cast<size_t>(i)] = last * 6.f;
        }
        for (int i = 1; i + 1 < n; ++i) {  // um centésimo sozinho engana-se: fica como os do lado
            float &p = period[static_cast<size_t>(i)];
            const float a = period[static_cast<size_t>(i - 1)], b = period[static_cast<size_t>(i + 1)];
            if (a > 0.f && b > 0.f && std::fabs(a - b) < 0.2f * a) { if (std::fabs(p - (a + b) * 0.5f) > 0.25f * a) p = (a + b) * 0.5f; }
            else if (a <= 0.f && b <= 0.f) p = 0.f;
        }
    }
    float periodAt(int64_t at) const { return period.empty() ? 0.f : period[static_cast<size_t>(std::max<int64_t>(0, std::min<int64_t>(static_cast<int64_t>(period.size()) - 1, at / kStep)))]; }
    /** Onde bate cada volta da voz: no ponto mais alto, uma volta depois do anterior. */
    void beats(const Read& read) {
        constexpr int kRoom = 1 << 15;
        std::vector<float> two(kRoom * 2), one;
        int64_t base = -1;
        const auto peak = [&](int64_t a, int64_t b) {
            if (base < 0 || a < base || b > base + kRoom) { base = std::max<int64_t>(0, a - 64); std::fill(two.begin(), two.end(), 0.f); read(base, static_cast<int>(std::min<int64_t>(kRoom, length - base)), two.data()); one.resize(kRoom); float s = 0.f; for (int i = 0; i < kRoom; ++i) { s += 0.12f * ((two[static_cast<size_t>(i) * 2] + two[static_cast<size_t>(i) * 2 + 1]) * 0.5f - s); one[static_cast<size_t>(i)] = s; } }
            int64_t at = a;
            for (int64_t i = a; i < b; ++i) if (one[static_cast<size_t>(i - base)] > one[static_cast<size_t>(at - base)]) at = i;
            return at;
        };
        bool on = false;
        for (int64_t at = 0; at < length;) {
            const float p = periodAt(at);
            if (p <= 0.f) { marks.push_back({at, -kGrain}); at += kGrain; on = false; continue; }
            const int32_t P = static_cast<int32_t>(std::lround(p));
            const int64_t half = on ? P / 6 : P / 2, a = std::max<int64_t>(marks.empty() ? 0 : marks.back().first + 1, at - half), b = std::min(length, at + half + 1);
            if (b > a) at = peak(a, b);
            marks.push_back({at, P});
            at += P;
            on = true;
        }
    }
public:
    static constexpr int32_t kGrain = kRate / 200;    // sem tom: de 5 em 5 ms
};

// ---------- os passos ----------
/** Um passo da fila: entra um bocado (dois canais) e sai o que já está pronto. No fim saiu tanto como entrou. */
struct Stage {
    virtual ~Stage() = default;
    virtual void run(std::vector<float>& x) = 0;
    /** Acabou: junta a [x] o que ainda faltava. */
    virtual void finish(std::vector<float>& x) { run(x); }
};

/** Tira o ruído: em cada frequência, deixa passar o que é mais do que o ruído que lá costuma estar (Ephraim e Malah, 1985). */
class Denoise final : public Stage {
public:
    Denoise(const Study& s, float amount) : study_(s), floor_(gainOf(-8.f - 34.f * amount)), over_(0.8f + 0.7f * amount), old_(kSpan * 2, 0.f), sum_(kSpan * 2, 0.f) { was_.fill(1.f); }
    void run(std::vector<float>& x) override {
        in_.insert(in_.end(), x.begin(), x.end());
        got_ += static_cast<int64_t>(x.size() / 2);
        x.clear();
        size_t at = 0;
        for (; at + kHop * 2 <= in_.size(); at += kHop * 2) step(&in_[at], x);
        in_.erase(in_.begin(), in_.begin() + static_cast<std::ptrdiff_t>(at));
    }
    void finish(std::vector<float>& x) override {
        run(x);
        const int64_t total = got_;
        std::vector<float> none(kSpan * 2 + kHop * 2, 0.f);
        std::vector<float> rest = std::move(none);
        run(rest);
        x.insert(x.end(), rest.begin(), rest.end());
        const int64_t before = given_ - static_cast<int64_t>(x.size() / 2);  // o que já tinha saído
        x.resize(static_cast<size_t>(std::max<int64_t>(0, total - before)) * 2);
    }

private:
    void step(const float* fresh, std::vector<float>& out) {
        const auto& w = window();
        std::copy(old_.begin() + kHop * 2, old_.end(), old_.begin());
        std::copy(fresh, fresh + kHop * 2, old_.end() - kHop * 2);
        std::array<Cx, kSpan> z;
        for (size_t i = 0; i < kSpan; ++i) z[i] = Cx(old_[i * 2], old_[i * 2 + 1]) * w[i];
        fourier(z.data(), false);
        const int64_t middle = (++frame_) * kHop - kSpan / 2;
        if (const auto* noise = study_.noise(middle)) {
            std::array<float, kBins> g, voice;
            for (size_t b = 0; b < kBins; ++b) {
                const float n = (*noise)[b] * over_;
                if (n <= 1e-14f) { g[b] = 1.f; was_[b] = 1.f; voice[b] = 1.f; continue; }
                const float p = (std::norm(z[b]) + std::norm(z[(kSpan - b) % kSpan])) * 0.5f, post = std::min(1000.f, p / n);
                const float prior = std::max(0.0032f, 0.97f * was_[b] + 0.03f * std::max(0.f, post - 1.f)), v = prior * post / (1.f + prior);
                const float k = std::min(1.f, prior / (1.f + prior) * std::exp(0.5f * tail(std::max(1e-4f, v))));
                was_[b] = k * k * post;
                voice[b] = prior;
                g[b] = std::max(floor_, k);
            }
            // onde nem ali nem à volta há sinal de voz, baixa-se até ao fundo (Cohen, 2002): o que sobra é liso, e não às bolhas
            for (size_t b = 2; b + 2 < kBins; ++b) {
                const float near = (voice[b - 2] + voice[b - 1] + voice[b] + voice[b + 1] + voice[b + 2]) * 0.2f, p = std::max(0.f, std::min(1.f, std::log(near / 0.03f) / 2.f));
                if (p < 1.f) g[b] = floor_ * std::pow(g[b] / floor_, p);
            }
            for (size_t b = 0; b < kBins; ++b) {  // um pouco dos vizinhos: sem isto ouvem-se gotinhas
                const float k = b && b + 1 < kBins ? (g[b - 1] + 2.f * g[b] + g[b + 1]) * 0.25f : g[b];
                z[b] *= k;
                if (b && b < kSpan / 2) z[kSpan - b] *= k;
            }
        }
        fourier(z.data(), true);
        for (size_t i = 0; i < kSpan; ++i) { const float k = w[i] / (2.f * kSpan); sum_[i * 2] += z[i].real() * k; sum_[i * 2 + 1] += z[i].imag() * k; }
        // os primeiros três quartos são de antes de começar
        if (frame_ * kHop > kSpan - kHop) { out.insert(out.end(), sum_.begin(), sum_.begin() + kHop * 2); given_ += kHop; }
        std::copy(sum_.begin() + kHop * 2, sum_.end(), sum_.begin());
        std::fill(sum_.end() - kHop * 2, sum_.end(), 0.f);
    }
    /** O integral exponencial E1. */
    static float tail(float v) {
        if (v < 1.f) return -std::log(v) - 0.57721566f + v * (0.99999193f + v * (-0.24991055f + v * (0.05519968f + v * (-0.00976004f + v * 0.00107857f))));
        const float a = v * v + 2.334733f * v + 0.250621f, b = v * v + 3.330657f * v + 1.681534f;
        return std::exp(-v) / v * a / b;
    }
    const Study& study_;
    float floor_, over_;
    std::vector<float> in_, old_, sum_;
    std::array<float, kBins> was_;
    int64_t frame_ = 0, got_ = 0, given_ = 0;
};

/** Um passo que trata as amostras uma a uma, sem atraso. */
template <class F> class Each final : public Stage {
public:
    explicit Each(F f) : f_(std::move(f)) {}
    void run(std::vector<float>& x) override { for (size_t i = 0; i + 1 < x.size(); i += 2) f_(x[i], x[i + 1]); }
private:
    F f_;
};
template <class F> std::unique_ptr<Stage> each(F f) { return std::make_unique<Each<F>>(std::move(f)); }

/** Muda o tom e a garganta sem mudar a duração: corta a voz volta a volta e volta a pousá-las mais juntas ou mais longe (PSOLA). */
class Turns final : public Stage {
public:
    /** [tone]: vezes o tom; [throat]: vezes o tamanho da boca ao contrário (mais = mais pequena); [robot]: 0 a 1; [flat]: a volta certa do robô. */
    Turns(const Study& s, float tone, float throat, float robot, float flat) : study_(s), tone_(tone), throat_(throat), robot_(robot), flat_(flat) {}
    void run(std::vector<float>& x) override { in_.insert(in_.end(), x.begin(), x.end()); x.clear(); pour(x, false); }
    void finish(std::vector<float>& x) override { run(x); pour(x, true); }

private:
    static constexpr int64_t kReach = 4096;  // nada do que se pousa vai mais longe
    void pour(std::vector<float>& out, bool last) {
        const int64_t have = base_ + static_cast<int64_t>(in_.size() / 2);
        const int64_t most = last ? have : have - kReach;
        while (at_ < static_cast<double>(most) && !study_.marks.empty()) {
            const auto& m = study_.marks;
            while (near_ + 1 < m.size() && std::llabs(m[near_ + 1].first - static_cast<int64_t>(at_)) <= std::llabs(m[near_].first - static_cast<int64_t>(at_))) ++near_;
            const auto [where, turn] = m[near_];
            const bool sung = turn > 0;
            const float P = static_cast<float>(std::abs(turn));
            float next = sung ? P / tone_ : P;
            if (robot_ > 0.f) next += (flat_ - next) * robot_;
            const float wide = std::min(1500.f, sung ? P / throat_ : std::max(P, next));  // meia largura do que se pousa
            next = std::max(24.f, next);
            lay(at_, where, wide, next / wide);
            at_ += next;
        }
        const int64_t done = last ? have : std::min(have, static_cast<int64_t>(at_)) - 1600;
        for (; out_ < done; ++out_) {
            const size_t i = static_cast<size_t>(out_ - sumBase_);
            if (i * 3 + 2 >= sum_.size()) { out.push_back(0.f); out.push_back(0.f); continue; }
            const float k = 1.f / std::max(1.f, sum_[i * 3 + 2]);
            out.push_back(sum_[i * 3] * k); out.push_back(sum_[i * 3 + 1] * k);
        }
        if (const int64_t gone = std::min<int64_t>(out_ - sumBase_, static_cast<int64_t>(sum_.size() / 3)); gone > 8192) { sum_.erase(sum_.begin(), sum_.begin() + gone * 3); sumBase_ += gone; }
        if (const int64_t gone = std::min(out_ - kReach * 2 - base_, static_cast<int64_t>(in_.size() / 2)); gone > 8192) { in_.erase(in_.begin(), in_.begin() + gone * 2); base_ += gone; }
    }
    /** Pousa em [to] o bocado de som à volta de [from]. [share]: que parte dele é nova; com mais voltas por segundo cada uma vai mais baixa, e a voz fica com a mesma força. */
    void lay(double to, int64_t from, float wide, float share) {
        const float loud = std::sqrt(share);
        const int64_t a = std::max(out_, static_cast<int64_t>(std::ceil(to - wide))), b = static_cast<int64_t>(std::floor(to + wide));
        const size_t need = static_cast<size_t>(std::max<int64_t>(0, b + 1 - sumBase_)) * 3;
        if (sum_.size() < need) sum_.resize(need, 0.f);
        const int64_t have = static_cast<int64_t>(in_.size() / 2);
        for (int64_t i = a; i <= b; ++i) {
            const float d = static_cast<float>(static_cast<double>(i) - to), w = 0.5f + 0.5f * std::cos(kPi * d / wide);
            const double src = static_cast<double>(from - base_) + static_cast<double>(d * throat_);
            const int64_t j = static_cast<int64_t>(std::floor(src));
            float* s = &sum_[static_cast<size_t>(i - sumBase_) * 3];
            s[2] += w * std::min(1.f, share);
            if (j < 1 || j + 2 >= have) continue;
            const float u = static_cast<float>(src - static_cast<double>(j));
            for (size_t c = 0; c < 2; ++c) {
                const float *q = &in_[static_cast<size_t>(j) * 2 + c], p0 = q[-2], p1 = q[0], p2 = q[2], p3 = q[4];
                s[c] += w * loud * (p1 + 0.5f * u * (p2 - p0 + u * (2.f * p0 - 5.f * p1 + 4.f * p2 - p3 + u * (3.f * (p1 - p2) + p3 - p0))));
            }
        }
    }
    const Study& study_;
    float tone_, throat_, robot_, flat_;
    std::vector<float> in_, sum_;   // [sum_]: os dois canais e quanto lá se pousou
    int64_t base_ = 0, sumBase_ = 0, out_ = 0;
    double at_ = 0;
    size_t near_ = 0;
};

/** Uma sala: oito caminhos de comprimentos diferentes que se misturam uns nos outros, cada volta mais fraca e mais escura. */
class Hall {
public:
    explicit Hall(float size, float wet) : wet_(wet) {
        static constexpr int kPath[8] = {1423, 1777, 2137, 2473, 2857, 3203, 3631, 4021};
        const float k = 0.28f + 1.1f * size, seconds = 0.35f + 5.f * size * size;
        for (size_t i = 0; i < 8; ++i) {
            line_[i].assign(static_cast<size_t>(static_cast<float>(kPath[i]) * k) | 1u, 0.f);
            keep_[i] = std::pow(10.f, -3.f * static_cast<float>(line_[i].size()) / (seconds * kRate));
        }
        dark_ = 0.25f + 0.3f * size;
        before_.assign(static_cast<size_t>(kRate * (0.004f + 0.03f * size)), 0.f);
    }
    void operator()(float& l, float& r) {
        float mono = (l + r) * 0.5f;
        std::swap(mono, before_[ahead_]);
        ahead_ = (ahead_ + 1) % before_.size();
        std::array<float, 8> v;
        float sum = 0.f;
        for (size_t i = 0; i < 8; ++i) { v[i] = line_[i][at_[i]]; low_[i] += (v[i] - low_[i]) * (1.f - dark_); sum += low_[i]; }
        for (size_t i = 0; i < 8; ++i) { line_[i][at_[i]] = (low_[i] - sum * 0.25f) * keep_[i] + (i & 1 ? -mono : mono) + 1e-15f; at_[i] = at_[i] + 1 == line_[i].size() ? 0 : at_[i] + 1; }
        const float a = (v[0] - v[2] + v[4] - v[6]) * 0.38f, b = (v[1] - v[3] + v[5] - v[7]) * 0.38f, dry = 1.f - 0.55f * wet_;
        l = l * dry + a * wet_; r = r * dry + b * wet_;
    }
private:
    std::array<std::vector<float>, 8> line_;
    std::array<size_t, 8> at_{};
    std::array<float, 8> keep_{}, low_{};
    std::vector<float> before_;
    size_t ahead_ = 0;
    float wet_, dark_;
};

/** Um atraso que se lê entre duas amostras. */
struct Delay {
    std::vector<float> line;
    size_t at = 0;
    explicit Delay(size_t n) : line(n, 0.f) {}
    void put(float v) { line[at] = v; at = at + 1 == line.size() ? 0 : at + 1; }
    float back(float d) const {
        const float p = static_cast<float>(at) - 1.f - d + static_cast<float>(line.size()) * (d + 1.f > static_cast<float>(at) ? 1.f : 0.f), f = std::floor(p), u = p - f;
        const size_t n = line.size(), i = static_cast<size_t>(f) % n;
        return line[i] * (1.f - u) + line[(i + 1) % n] * u;
    }
};

/** O último passo: vê o que aí vem (3 ms) e baixa-se antes de lá chegar. Nada passa de [kTop]. */
class Limit final : public Stage {
public:
    static constexpr float kTop = 0.891f;             // -1 dB
    explicit Limit(float gain) : gain_(gain) {}
    void run(std::vector<float>& x) override { go(x); }
    void finish(std::vector<float>& x) override {
        std::vector<float> rest(static_cast<size_t>(kAhead) * 2, 0.f);
        go(x);
        go(rest);
        x.insert(x.end(), rest.begin(), rest.end());
    }
private:
    static constexpr int kAhead = kRate * 3 / 1000;
    void go(std::vector<float>& x) {
        std::vector<float> out;
        out.reserve(x.size());
        for (size_t i = 0; i + 1 < x.size(); i += 2) {
            const float l = x[i] * gain_, r = x[i + 1] * gain_, top = std::max(std::fabs(l), std::fabs(r)), want = top > kTop ? kTop / top : 1.f;
            const size_t k = static_cast<size_t>(n_ % kAhead);
            // o menor ganho dos próximos 3 ms, alisado por uma média do mesmo tamanho: chega lá mesmo a tempo
            while (!line_.empty() && line_.back().second >= want) line_.pop_back();
            line_.push_back({n_, want});
            while (line_.front().first <= n_ - kAhead) line_.erase(line_.begin());
            const float least = line_.front().second;
            soft_ = least < soft_ ? least : soft_ + (least - soft_) * kUp;
            mean_ += soft_ - past_[k];
            past_[k] = soft_;
            const float g = std::min(1.f, static_cast<float>(mean_ / kAhead));
            if (n_ >= kAhead) { out.push_back(clip(held_[k * 2] * g)); out.push_back(clip(held_[k * 2 + 1] * g)); }
            held_[k * 2] = l; held_[k * 2 + 1] = r;
            ++n_;
        }
        x = std::move(out);
    }
    static float clip(float v) { return std::max(-kTop, std::min(kTop, v)); }  // o que o arredondamento das contas deixe passar
    static constexpr float kUp = 0.00035f;            // e volta a subir devagar, para não se ouvir a respirar
    float gain_, soft_ = 1.f;
    std::vector<std::pair<int64_t, float>> line_;
    std::array<float, kAhead * 2> held_{};
    std::array<float, kAhead> past_ = [] { std::array<float, kAhead> a{}; a.fill(1.f); return a; }();
    double mean_ = kAhead;
    int64_t n_ = 0;
};

// ---------- a fila ----------
constexpr float kTarget = -16.f;                      // quão alta fica uma voz (LUFS): a altura a que as plataformas de vídeo a querem
class Chain {
public:
    /** [gain]: o que falta no fim para ficar com o volume certo. */
    Chain(const Recipe& r, const Study& s, float gain) {
        const float lift = s.loud > -99.f ? gainOf(std::max(-20.f, std::min(36.f, kTarget - 4.f - s.loud))) : 1.f;  // cá dentro a voz anda sempre à mesma altura
        if (r[Clean]) add(std::make_unique<Denoise>(s, r.part(Clean)));
        add(each([lift](float& a, float& b) { a *= lift; b *= lift; }));
        if (r[Rumble]) { const double hz = 45. + 95. * r.part(Rumble); auto a = Filter::make(Filter::High, hz, 0.541), b = Filter::make(Filter::High, hz, 1.307); add(each([a, b](float& l, float& q) mutable { l = b(0, a(0, l)); q = b(1, a(1, q)); })); }
        if (r[Gate]) gate(r.part(Gate), s.rest * lift * (r[Clean] ? gainOf(-6.f - 12.f * r.part(Clean)) : 1.f));
        if (r[DeEss]) deEss(r.part(DeEss));
        for (const auto& [k, kind, hz, q] : {std::tuple{Bass, Filter::LowShelf, 140., 0.7}, {Body, Filter::Peak, 320., 0.9}, {Middle, Filter::Peak, 1100., 0.9}, {Presence, Filter::Peak, 3600., 0.8}, {Air, Filter::HighShelf, 9000., 0.7}})
            if (r[k]) { auto f = Filter::make(kind, hz, q, 12. * r.part(k)); add(each([f](float& l, float& b) mutable { l = f(0, l); b = f(1, b); })); }
        if (r[Squeeze]) squeeze(r.part(Squeeze));
        if (r[Pitch] || r[Throat] || r[Robot]) {
            const float up = std::exp2(static_cast<float>(r[Pitch]) / 120.f);
            add(std::make_unique<Turns>(s, up, std::exp2(r.part(Throat) * 0.55f), r.part(Robot), kRate / (108.f * up)));
        }
        if (r[Drive]) { const float d = 1.f + 14.f * r.part(Drive) * r.part(Drive), back = 1.f / (0.35f + 0.65f * std::tanh(d * 0.35f) / 0.35f); auto low = Filter::make(Filter::Low, 9500., 0.7); float was[2] = {}; add(each([d, back, low, was](float& l, float& q) mutable {
            for (int c = 0; c < 2; ++c) { float& x = c ? q : l; const float a = std::tanh(d * (x + was[c]) * 0.5f + 0.08f), b = std::tanh(d * x + 0.08f); was[c] = x; x = low(c, (a + b) * 0.5f - 0.0798f) * back; } })); }
        if (r[Narrow]) {
            const double k = r.part(Narrow), lo = 120. + 260. * k, hi = 9000. * std::pow(3100. / 9000., k);
            std::array<Filter, 4> f = {Filter::make(Filter::High, lo, 0.7), Filter::make(Filter::High, lo, 0.7), Filter::make(Filter::Low, hi, 0.7), Filter::make(Filter::Low, hi, 0.7)};
            add(each([f](float& l, float& q) mutable { for (Filter& x : f) { l = x(0, l); q = x(1, q); } const float m = (l + q) * 0.5f; l = q = m; }));
        }
        if (r[Ring]) { const float k = r.part(Ring), step = 2.f * kPi * (35.f + 60.f * k) / kRate; float a = 0.f; add(each([k, step, a](float& l, float& q) mutable { const float g = 1.f - k + k * 1.4f * std::sin(a); a += step; if (a > 2.f * kPi) a -= 2.f * kPi; l *= g; q *= g; })); }
        if (r[Flanger]) sweep(r.part(Flanger));
        if (r[Chorus]) many(r.part(Chorus));
        if (r[Echo]) echo(r.part(Echo), r.part(EchoTime));
        if (r[Reverb]) add(each(Hall(r.part(Room), r.part(Reverb))));
        add(std::make_unique<Limit>(r[Level] ? gain : gain / lift));
    }
    void run(std::vector<float>& x) { for (auto& s : all_) s->run(x); }
    void finish(std::vector<float>& x) {
        x.clear();
        for (auto& s : all_) s->finish(x);
    }
    /** Sem o limitador, para medir. */
    void loosen() { all_.pop_back(); }

private:
    void add(std::unique_ptr<Stage> s) { all_.push_back(std::move(s)); }
    /** Nas pausas baixa até quase nada; abre depressa e fecha devagar, com folga para não comer o fim das palavras. [rest]: até onde chega o barulho das pausas. */
    void gate(float k, float rest) {
        const float open = std::max(gainOf(-52.f + 18.f * k), std::min(rest * 2.3f, gainOf(-15.f))), shut = open * 0.8f, floor = gainOf(-12.f - 38.f * k), up = 1.f - slow(3.f), down = 1.f - slow(45.f), fall = slow(20.f);
        float env = 0.f, g = 1.f;
        int hold = 0;
        bool on = false;
        add(each([=](float& l, float& r) mutable {
            env = std::max(std::max(std::fabs(l), std::fabs(r)), env * fall);
            if (env > (on ? shut : open)) { on = true; hold = kRate / 8; } else if (hold > 0) --hold; else on = false;
            const float want = on ? 1.f : floor;
            g += (want - g) * (want > g ? up : down);
            l *= g; r *= g;
        }));
    }
    /** Os S que picam: só os agudos, e só quando passam do que é normal na voz. */
    void deEss(float k) {
        auto split = Filter::make(Filter::Low, 5200., 0.6);
        const float fast = slow(1.5f), fall = slow(45.f), most = 0.55f - 0.4f * k, floor = gainOf(-4.f - 12.f * k);
        float hot = 0.f, all = 0.f, g = 1.f;
        add(each([=](float& l, float& r) mutable {
            const float a = split(0, l), b = split(1, r), x = l - a, y = r - b, h = std::max(std::fabs(x), std::fabs(y)), w = std::max(std::fabs(l), std::fabs(r));
            hot = h > hot ? h + (hot - h) * fast : hot * fall + h * (1.f - fall);
            all = w > all ? w + (all - w) * fast : all * slowly() + w * (1.f - slowly());
            const float top = std::max(0.02f, all * most), want = hot > top ? std::max(floor, top / hot) : 1.f;
            g = want < g ? want + (g - want) * fast : want + (g - want) * fall;
            l = a + x * g; r = b + y * g;
        }));
    }
    static float slowly() { static const float k = slow(220.f); return k; }
    /** Aproxima o baixo do alto: a voz ouve-se toda por igual. */
    void squeeze(float k) {
        const float from = -22.f - 8.f * k, ratio = 1.f + 5.f * k, knee = 10.f, up = 1.f - slow(6.f), down = 1.f - slow(140.f), lift = (1.f - 1.f / ratio) * (-14.f - from) * 0.8f, mean = 1.f - slow(8.f);
        float env = 0.f, cut = 0.f;
        add(each([=](float& l, float& r) mutable {
            env += (std::max(l * l, r * r) - env) * mean;
            const float db = 10.f * std::log10(env + 1e-9f), over = db - from, x = over <= -knee / 2 ? 0.f : over >= knee / 2 ? over : (over + knee / 2) * (over + knee / 2) / (2.f * knee), want = x * (1.f - 1.f / ratio);
            cut += (want - cut) * (want > cut ? up : down);
            const float g = std::pow(10.f, (lift - cut) * 0.05f);
            l *= g; r *= g;
        }));
    }
    void sweep(float k) {
        Delay a(kRate / 50), b(kRate / 50);
        float t = 0.f, x = 0.f, y = 0.f;
        const float step = 2.f * kPi * 0.27f / kRate, back = 0.35f + 0.4f * k;
        add(each([=](float& l, float& r) mutable {
            const float s = 0.5f - 0.5f * std::cos(t), q = 0.5f - 0.5f * std::cos(t + 0.8f);
            t += step; if (t > 2.f * kPi) t -= 2.f * kPi;
            a.put(l + x * back); b.put(r + y * back);
            x = a.back(24.f + 300.f * s); y = b.back(24.f + 300.f * q);
            l = (l + x * k * 0.9f) / (1.f + 0.45f * k); r = (r + y * k * 0.9f) / (1.f + 0.45f * k);
        }));
    }
    void many(float k) {
        Delay a(kRate / 15), b(kRate / 15);
        float t = 0.f;
        const float step = 2.f * kPi / kRate;
        add(each([=](float& l, float& r) mutable {
            a.put(l); b.put(r);
            t += step; if (t > 2.f * kPi * 100.f) t -= 2.f * kPi * 100.f;
            float x = 0.f, y = 0.f;
            for (int i = 0; i < 4; ++i) {
                const float f = 0.31f + 0.13f * static_cast<float>(i), base = 620.f + 330.f * static_cast<float>(i);
                (i & 1 ? x : y) += (i & 1 ? a : b).back(base + 95.f * std::sin(t * f + static_cast<float>(i) * 1.7f));
                (i & 1 ? y : x) += 0.45f * (i & 1 ? b : a).back(base + 90.f + 95.f * std::sin(t * f + static_cast<float>(i) * 1.7f + 2.f));
            }
            l = l * (1.f - 0.3f * k) + x * 0.55f * k; r = r * (1.f - 0.3f * k) + y * 0.55f * k;
        }));
    }
    void echo(float k, float time) {
        const float wait = kRate * (0.07f + 0.63f * time * time + 0.12f * time);
        Delay a(static_cast<size_t>(wait) + 8), b(static_cast<size_t>(wait) + 8);
        auto dark = Filter::make(Filter::Low, 4200., 0.6), thin = Filter::make(Filter::High, 180., 0.6);
        const float back = 0.18f + 0.5f * k, wet = 0.85f * k;
        add(each([=](float& l, float& r) mutable {
            const float x = a.back(wait), y = b.back(wait);
            a.put(l + thin(0, dark(0, y)) * back); b.put(r + thin(1, dark(1, x)) * back);
            l += x * wet; r += y * wet;
        }));
    }
    std::vector<std::unique_ptr<Stage>> all_;
};

/** Faz o som [n] amostras de [read] com a receita [r], e dá-o por ordem a [write]. [kept]: o que já se sabe deste som, para não o ouvir outra vez. false = desistiu-se. */
inline bool treat(const Read& read, int64_t n, const Recipe& r, const std::function<bool(const float*, size_t)>& write, const std::function<bool()>& quit, Study* kept = nullptr) {
    constexpr int kPart = 8192;
    Study own, &s = kept ? *kept : own;
    if (!s.listen(read, n, r[Clean] != 0, r[Pitch] || r[Throat] || r[Robot], quit)) return false;
    std::vector<float> x;
    float gain = 1.f;
    if (r[Level] && s.loud > -99.f) {  // ouve-se o princípio já tratado, para saber quanto falta
        Chain c(r, s, 1.f);
        c.loosen();
        Loudness meter;
        for (int64_t at = 0; at < std::min<int64_t>(n, int64_t{kRate} * 90); at += kPart) {
            if (quit()) return false;
            x.assign(static_cast<size_t>(std::min<int64_t>(kPart, n - at)) * 2, 0.f);
            read(at, static_cast<int>(x.size() / 2), x.data());
            c.run(x);
            meter.put(x.data(), x.size() / 2);
        }
        if (const float l = meter.value(); l > -99.f) gain = gainOf(std::max(-30.f, std::min(24.f, kTarget - l)));
    }
    Chain c(r, s, gain);
    for (int64_t at = 0; at < n; at += kPart) {
        if (quit()) return false;
        x.assign(static_cast<size_t>(std::min<int64_t>(kPart, n - at)) * 2, 0.f);
        read(at, static_cast<int>(x.size() / 2), x.data());
        c.run(x);
        if (!x.empty() && !write(x.data(), x.size() / 2)) return !quit();
    }
    c.finish(x);
    return x.empty() || write(x.data(), x.size() / 2) || !quit();
}

/** O mesmo, de um som aberto para outro. Demora: corre noutro fio. */
inline void treatInto(const sound::Pcm& in, const Recipe& r, const std::string& folder, sound::Pcm* out, const std::atomic<bool>& quit, Study* kept = nullptr) {
    while (in.state() == sound::Pcm::Opening) { if (quit) { out->end(false); return; } std::this_thread::sleep_for(std::chrono::milliseconds(15)); }
    if (in.state() != sound::Pcm::Open || !out->begin(folder)) { out->end(false); return; }
    const int64_t n = in.ready();
    std::vector<int16_t> put;
    const bool ok = treat([&](int64_t at, int k, float* to) {
        for (int i = 0; i < k;) {
            const int64_t src = at + i;
            const int run = static_cast<int>(std::min<int64_t>(k - i, sound::Pcm::kChunk - src % sound::Pcm::kChunk));
            const int16_t* s = in.at(src);
            for (int j = 0; j < run * 2; ++j) to[i * 2 + j] = static_cast<float>(s[j]) / 32768.f;
            i += run;
        }
    }, n, r, [&](const float* x, size_t k) {
        put.resize(k * 2);
        for (size_t i = 0; i < put.size(); ++i) put[i] = static_cast<int16_t>(std::lround(x[i] * 32767.f));
        return out->add(put.data(), static_cast<int64_t>(k)) && !quit;
    }, [&] { return quit.load(); }, kept);
    out->end(ok && !quit);
}

/** Onde se fala, em amostras: o resto são pausas com mais de [pause]. Fica [air] de folga de cada lado. */
inline std::vector<std::pair<int64_t, int64_t>> spoken(const sound::Pcm& p, int64_t from, int64_t to, int64_t pause = kRate * 4 / 10, int64_t air = kRate / 10) {
    std::vector<std::pair<int64_t, int64_t>> out;
    constexpr int64_t kPart = kRate / 50;
    to = std::min(to, p.ready());
    std::vector<float> power;
    for (int64_t at = std::max<int64_t>(0, from); at < to; at += kPart) {
        double s = 0;
        const int64_t e = std::min(to, at + kPart);
        for (int64_t i = at; i < e; ++i) { const int16_t* q = p.at(i); const double v = (q[0] + q[1]) * 0.5 / 32768.; s += v * v; }
        power.push_back(10.f * std::log10(static_cast<float>(s / static_cast<double>(e - at)) + 1e-9f));
    }
    if (power.empty()) return out;
    std::vector<float> order = power;
    std::sort(order.begin(), order.end());
    const float low = order[order.size() / 10], high = order[order.size() * 19 / 20];
    if (high - low < 10.f) { out.push_back({from, to}); return out; }  // não há pausas: ou é tudo igual, ou é música
    const float line = std::max(low + 5.f, std::min(low + (high - low) * 0.32f, high - 22.f));
    for (size_t i = 0; i < power.size(); ++i) {
        if (power[i] < line) continue;
        const int64_t a = std::max(from, from + static_cast<int64_t>(i) * kPart - air), b = std::min(to, from + static_cast<int64_t>(i + 1) * kPart + air);
        if (!out.empty() && a - out.back().second < pause - 2 * air) out.back().second = std::max(out.back().second, b); else out.push_back({a, b});
    }
    for (size_t i = 0; i < out.size();) if (out[i].second - out[i].first < 2 * air + kRate * 6 / 100 && out.size() > 1) out.erase(out.begin() + static_cast<std::ptrdiff_t>(i)); else ++i;  // um estalo não é fala
    return out;
}

/** As vozes tratadas do projeto aberto. Fazem-se noutro fio, uma de cada vez, e enquanto se faz uma ouve-se a que lá estava. */
class Kitchen {
public:
    ~Kitchen() { clear(); }
    void clear() {
        { std::lock_guard<std::mutex> g(m_); line_.clear(); if (now_) now_->quit = true; }
        if (worker_.joinable()) worker_.join();
        all_.clear(); known_.clear();
    }
    /** O som [blob] ([raw], tal como veio) com a receita [r]; na primeira vez manda-o fazer. */
    std::shared_ptr<const sound::Pcm> get(int64_t blob, const Recipe& r, std::shared_ptr<const sound::Pcm> raw, const std::string& folder) {
        std::shared_ptr<Job>& j = all_[{blob, r}];
        if (j) return j->out;
        j = std::make_shared<Job>();
        j->blob = blob; j->recipe = r; j->raw = std::move(raw); j->folder = folder; j->turn = ++turns_;
        auto& k = known_[blob];
        if (!k) k = std::make_shared<Study>();
        j->study = k;
        std::lock_guard<std::mutex> g(m_);
        line_.push_back(j);
        if (!running_) {
            if (worker_.joinable()) worker_.join();
            running_ = true;
            worker_ = std::thread([this] { work(); });
        }
        return j->out;
    }
    std::shared_ptr<const sound::Pcm> peek(int64_t blob, const Recipe& r) const { const auto it = all_.find({blob, r}); return it == all_.end() ? nullptr : it->second->out; }
    /** A última deste som que ficou pronta: é a que se ouve enquanto não chega a nova. */
    std::shared_ptr<const sound::Pcm> last(int64_t blob) const {
        const Job* best = nullptr;
        for (const auto& [k, j] : all_) if (k.first == blob && j->out->state() == sound::Pcm::Open && (!best || j->turn > best->turn)) best = j.get();
        return best ? best->out : nullptr;
    }
    /** Só estas interessam: as outras param ou deitam-se fora, menos a última pronta de cada som. */
    void keep(const std::set<std::pair<int64_t, Recipe>>& used) {
        std::map<int64_t, std::shared_ptr<const sound::Pcm>> ends;
        for (const auto& u : used) ends[u.first] = last(u.first);
        std::lock_guard<std::mutex> g(m_);
        for (auto it = all_.begin(); it != all_.end();) {
            const auto e = ends.find(it->first.first);
            if (used.count(it->first) || (e != ends.end() && e->second == it->second->out)) { ++it; continue; }
            it->second->quit = true;
            line_.erase(std::remove(line_.begin(), line_.end(), it->second), line_.end());
            it = all_.erase(it);
        }
        for (auto it = known_.begin(); it != known_.end();) if (ends.count(it->first)) ++it; else it = known_.erase(it);
    }
    bool working() const { std::lock_guard<std::mutex> g(m_); return running_; }

private:
    struct Job {
        int64_t blob = 0;
        Recipe recipe;
        std::shared_ptr<const sound::Pcm> raw;
        std::shared_ptr<sound::Pcm> out = std::make_shared<sound::Pcm>();
        std::shared_ptr<Study> study;               // só o fio lhe mexe
        std::string folder;
        std::atomic<bool> quit{false};
        uint64_t turn = 0;
    };
    void work() {
        for (;;) {
            std::shared_ptr<Job> j;
            {
                std::lock_guard<std::mutex> g(m_);
                now_.reset();
                if (line_.empty()) { running_ = false; return; }
                now_ = j = line_.front();
                line_.pop_front();
            }
            treatInto(*j->raw, j->recipe, j->folder, j->out.get(), j->quit, j->study.get());
        }
    }
    std::map<std::pair<int64_t, Recipe>, std::shared_ptr<Job>> all_;   // só do fio principal
    std::map<int64_t, std::shared_ptr<Study>> known_;
    uint64_t turns_ = 0;
    mutable std::mutex m_;
    std::deque<std::shared_ptr<Job>> line_;
    std::shared_ptr<Job> now_;
    std::thread worker_;
    bool running_ = false;
};

}  // namespace studio::vocal
