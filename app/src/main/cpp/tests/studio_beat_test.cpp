// As batidas: músicas feitas por contas, com o passo que se sabe, e o que se ouve nelas.
#include <cstdio>
#include <cstdlib>
#include <random>

#include "studio_beat.hpp"

using namespace studio;
#define CHECK(x) do { if (!(x)) { std::printf("FALHOU %s:%d %s\n", __FILE__, __LINE__, #x); std::exit(1); } } while (0)

namespace {
constexpr int R = sound::kRate;
/** [bpm] batidas por minuto a partir de [first] segundos: bombo em cada uma, prato a meio, um acorde por baixo e ruído. */
std::shared_ptr<sound::Pcm> song(double bpm, double first, double secs, double noise, bool hats = true) {
    std::mt19937 rnd(7);
    std::uniform_real_distribution<double> any(-1., 1.);
    std::vector<int16_t> px(static_cast<size_t>(secs * R) * 2);
    for (size_t i = 0; i < px.size() / 2; ++i) {
        const double t = static_cast<double>(i) / R, u = t - first, step = 60. / bpm;
        double v = noise * any(rnd);
        if (u >= 0. && t < secs - 1.) {
            const double b = std::fmod(u, step), h = std::fmod(u, step * 0.5);
            v += 0.6 * std::sin(6.2832 * 60. * b) * std::exp(-b * 18.);
            if (hats) v += 0.15 * any(rnd) * std::exp(-h * 60.);
            v += 0.08 * std::sin(6.2832 * 220. * t) + 0.06 * std::sin(6.2832 * 277. * t);
        }
        px[i * 2] = px[i * 2 + 1] = static_cast<int16_t>(std::max(-1., std::min(1., v)) * 32000.);
    }
    auto p = std::make_shared<sound::Pcm>();
    CHECK(p->begin("/tmp") && p->add(px.data(), static_cast<int64_t>(px.size() / 2)));
    p->end(true);
    return p;
}
}  // namespace

int main() {
    for (const double bpm : {74., 93., 120., 128.5, 150.}) for (const double noise : {0., 0.05}) {
        const auto p = song(bpm, 1.3, 40., noise);
        const std::vector<int64_t> got = beat::find(*p);
        const double step = 60. / bpm;
        int good = 0;
        double worst = 0.;
        for (const int64_t g : got) { const double u = (static_cast<double>(g) / R - 1.3) / step, off = std::fabs(u - std::round(u)) * step; if (off < 0.03) ++good; worst = std::max(worst, off); }
        const int want = static_cast<int>((39. - 1.3) / step) + 1;
        std::printf("%.1f por minuto, ruído %.2f: %zu batidas (há %d), %d no sítio, a pior a %.0f ms\n", bpm, noise, got.size(), want, good, worst * 1000.);
        CHECK(std::abs(static_cast<int>(got.size()) - want) <= 2 && good >= want - 2);
        CHECK(static_cast<double>(got.front()) / R > 1.2);  // antes de começar não há
    }
    {   // a música das lições: dois segundos, quatro notas em cada um
        constexpr double kNotes[8] = {261.63, 329.63, 392.0, 523.25, 440.0, 392.0, 329.63, 293.66};
        std::vector<int16_t> px(static_cast<size_t>(R) * 4);
        for (size_t i = 0; i < px.size() / 2; ++i) { const double k = static_cast<double>(i % (R / 4)) / R, f = kNotes[i / (R / 4)]; px[i * 2] = px[i * 2 + 1] = static_cast<int16_t>(15000. * std::min(1., k * 160.) * std::exp(-k * 5.) * (std::sin(6.2832 * f * k) + 0.3 * std::sin(12.5664 * f * k))); }
        sound::Pcm p;
        CHECK(p.begin("/tmp") && p.add(px.data(), R * 2));
        p.end(true);
        const auto got = beat::find(p);
        std::printf("curta: %zu\n", got.size());
        CHECK(got.size() >= 3);
        for (const int64_t g : got) { const double u = static_cast<double>(g) / R * 4.; CHECK(std::fabs(u - std::round(u)) < 0.15); }
    }
    CHECK(beat::find(*song(120., 100., 10., 0.)).empty());  // silêncio
    sound::Pcm none;
    CHECK(beat::find(none).empty());
    std::printf("studio_beat_test OK\n");
}
