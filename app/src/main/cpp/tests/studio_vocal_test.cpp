// O tratamento da voz, medido: quanto ruído sai, se a voz fica igual, se o tom muda para o que se pediu sem mudar a duração, se nunca passa do máximo.
// Com três argumentos trata um ficheiro verdadeiro, para se ouvir: <entrada.wav> <saida.wav> <número da voz pronta>.
#include <chrono>
#include <cstdio>
#include <fstream>
#include <random>

#include "studio_vocal.hpp"
#include "studio_voice.hpp"

using namespace studio;
using namespace studio::vocal;
static int bad = 0;
#define CHECK(x) do { if (!(x)) { std::printf("FALHA linha %d: %s\n", __LINE__, #x); ++bad; } } while (0)

using Sound = std::vector<float>;  // um canal
static constexpr int R = kRate;

/** Uma voz a fingir: um tom com harmónicas e duas ressonâncias, em sílabas com pausas. */
static Sound voice(float hz, float seconds, float gain) {
    Sound s(static_cast<size_t>(seconds * R), 0.f);
    double phase = 0;
    auto f1 = Filter::make(Filter::Peak, 650, 4, 18), f2 = Filter::make(Filter::Peak, 1500, 5, 16);
    for (size_t i = 0; i < s.size(); ++i) {
        const float t = static_cast<float>(i) / R, in = std::fmod(t, 0.9f);
        phase += hz * (1. + 0.02 * std::sin(2 * M_PI * 1.3 * t)) / R;
        double v = 0;
        for (int h = 1; h < 24 && h * hz < 9000; ++h) v += std::sin(2 * M_PI * h * phase) / h;
        const float env = in < 0.55f ? std::min({1.f, in / 0.03f, (0.55f - in) / 0.05f}) : 0.f;
        s[i] = f2(0, f1(0, static_cast<float>(v) * env)) * gain * 0.08f;
    }
    return s;
}
static Sound hiss(size_t n, float gain, unsigned seed = 1) { std::mt19937 r(seed); std::normal_distribution<float> d(0.f, gain); Sound s(n); for (float& v : s) v = d(r); return s; }
static Sound sum(Sound a, const Sound& b) { for (size_t i = 0; i < a.size(); ++i) a[i] += b[i]; return a; }
static Read from(const Sound& s) { return [&s](int64_t at, int n, float* out) { for (int i = 0; i < n; ++i) out[i * 2] = out[i * 2 + 1] = at + i < static_cast<int64_t>(s.size()) ? s[static_cast<size_t>(at + i)] : 0.f; }; }
static Sound work(const Sound& s, const Recipe& r, Sound* right = nullptr) {
    Sound out;
    const bool ok = treat(from(s), static_cast<int64_t>(s.size()), r, [&](const float* x, size_t n) { for (size_t i = 0; i < n; ++i) { out.push_back(x[i * 2]); if (right) right->push_back(x[i * 2 + 1]); } return true; }, [] { return false; });
    CHECK(ok);
    return out;
}
static float level(const Sound& s, float a, float b) { double e = 0; const size_t i0 = static_cast<size_t>(a * R), i1 = std::min(s.size(), static_cast<size_t>(b * R)); for (size_t i = i0; i < i1; ++i) e += s[i] * s[i]; return 10.f * std::log10(static_cast<float>(e / static_cast<double>(std::max<size_t>(1, i1 - i0))) + 1e-12f); }
static float top(const Sound& s) { float m = 0; for (const float v : s) m = std::max(m, std::fabs(v)); return m; }
static float loud(const Sound& s) { Loudness l; Sound two; for (const float v : s) { two.push_back(v); two.push_back(v); } l.put(two.data(), s.size()); return l.value(); }
/** O tom entre [a] e [b] segundos, por comparação consigo próprio. */
static float tone(const Sound& s, float a, float b) {
    Study st;
    Sound part(s.begin() + static_cast<std::ptrdiff_t>(a * R), s.begin() + static_cast<std::ptrdiff_t>(b * R));
    st.listen(from(part), static_cast<int64_t>(part.size()), false, true, [] { return false; });
    std::vector<float> p;
    for (const float v : st.period) if (v > 0) p.push_back(v);
    if (p.empty()) return 0;
    std::sort(p.begin(), p.end());
    return R / p[p.size() / 2];
}
/** Quanto há à volta da frequência [hz], em dB. */
static float band(const Sound& s, float hz) { auto f = Filter::make(Filter::Band, hz, 2.); double e = 0; for (const float v : s) { const float y = f(0, v); e += y * y; } return 10.f * std::log10(static_cast<float>(e / static_cast<double>(s.size())) + 1e-12f); }

static int listen(char** a) {
    std::ifstream f(a[1], std::ios::binary | std::ios::ate);
    const int64_t size = f.tellg();
    f.close();
    sound::Pcm in, out;
    const std::atomic<bool> quit{false};
    sound::openInto(sound::Raw(::open(a[1], O_RDONLY), 0, size), "/tmp", &in, quit);
    const auto t0 = std::chrono::steady_clock::now();
    treatInto(in, recipeOf(std::atoi(a[3])), "/tmp", &out, quit);
    const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::vector<int16_t> one;
    for (int64_t i = 0; i < out.ready(); ++i) one.push_back(out.at(i)[0]);
    const auto w = sound::wav(one);
    std::ofstream(a[2], std::ios::binary).write(reinterpret_cast<const char*>(w.data()), static_cast<std::streamsize>(w.size()));
    std::printf("%s: %.1f s em %.2f s\n", ready()[static_cast<size_t>(std::atoi(a[3]))].name, static_cast<double>(in.ready()) / R, took);
    return 0;
}

int main(int argc, char** argv) {
    if (argc > 3) return listen(argv);
    // a transformada: ida e volta
    {
        std::vector<Cx> z(kSpan), w;
        std::mt19937 r(3);
        for (Cx& c : z) c = Cx(static_cast<float>(r() % 1000) / 1000.f, static_cast<float>(r() % 1000) / 1000.f);
        w = z;
        fourier(z.data(), false); fourier(z.data(), true);
        float worst = 0;
        for (size_t i = 0; i < z.size(); ++i) worst = std::max(worst, std::abs(z[i] / static_cast<float>(kSpan) - w[i]));
        CHECK(worst < 1e-4f);
    }
    // o medidor: um tom puro de 997 Hz a -20 dB nos dois canais ouve-se a -20 + 3 - 3 = -20 LUFS (BS.1770)
    { Sound s(R * 3); for (size_t i = 0; i < s.size(); ++i) s[i] = 0.1f * static_cast<float>(std::sin(2 * M_PI * 997 * static_cast<double>(i) / R)); CHECK(std::fabs(loud(s) + 20.f) < 0.3f); }

    const Sound clean = voice(140, 8, 0.5f), noise = hiss(clean.size(), 0.012f), dirty = sum(clean, noise);
    // 1. nada pedido: nada muda, nem um instante de atraso
    { const Sound o = work(clean, Recipe{}); CHECK(o.size() == clean.size()); float d = 0; for (size_t i = 0; i < std::min(o.size(), clean.size()); ++i) d = std::max(d, std::fabs(o[i] - clean[i])); CHECK(d < 1e-3f); CHECK(!Recipe{}.any()); }
    // 2. tirar ruído: nas pausas quase não fica nada; a voz é a mesma, no mesmo sítio
    {
        Recipe r; r[Clean] = 85;
        const Sound o = work(dirty, r);
        CHECK(o.size() == dirty.size());
        float before = -200, after = -200;
        for (int k = 1; k < 8; ++k) { before = std::max(before, level(dirty, 0.9f * static_cast<float>(k) + 0.65f, 0.9f * static_cast<float>(k) + 0.85f)); after = std::max(after, level(o, 0.9f * static_cast<float>(k) + 0.65f, 0.9f * static_cast<float>(k) + 0.85f)); }
        Sound err(o.size()), was(o.size());
        for (size_t i = 0; i < o.size(); ++i) { err[i] = o[i] - clean[i]; was[i] = dirty[i] - clean[i]; }
        const float voiced = level(o, 1.0f, 1.4f) - level(clean, 1.0f, 1.4f);
        std::printf("ruído nas pausas %.1f -> %.1f dB; na voz %.1f -> %.1f dB; a voz mudou %.2f dB\n", before, after, level(was, 1.0f, 1.4f), level(err, 1.0f, 1.4f), voiced);
        CHECK(after < before - 20.f);
        CHECK(level(err, 1.0f, 1.4f) < level(was, 1.0f, 1.4f) - 3.f);
        CHECK(std::fabs(voiced) < 1.f);
    }
    // 3. o ruído que aparece a meio (uma ventoinha que se liga) também sai
    {
        Sound s = clean;
        const Sound n = hiss(s.size(), 0.004f, 5), m = hiss(s.size(), 0.008f, 6);
        for (size_t i = 0; i < s.size(); ++i) s[i] += n[i] + (i > s.size() / 2 ? m[i] : 0.f);
        Recipe r; r[Clean] = 85;
        const Sound o = work(s, r);
        CHECK(level(o, 6.95f, 7.15f) < level(s, 6.95f, 7.15f) - 14.f);
    }
    // 4. silêncio, um som minúsculo, um vazio: nada rebenta nem aparece do nada
    for (int i = 0; i < static_cast<int>(ready().size()); ++i) {
        const Sound none(R, 0.f);
        const Sound o = work(none, recipeOf(i));
        CHECK(o.size() == none.size() && top(o) < 0.002f);
        const Sound tiny(37, 0.3f);
        CHECK(work(tiny, recipeOf(i)).size() == tiny.size());
        CHECK(work(Sound{}, recipeOf(i)).empty());
    }
    // 5. todas as vozes prontas: a mesma duração, nunca acima do máximo, números certos, e altas o bastante para se ouvirem
    for (int i = 1; i < static_cast<int>(ready().size()); ++i) {
        Sound right;
        const auto t0 = std::chrono::steady_clock::now();
        const Sound o = work(dirty, recipeOf(i), &right);
        const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        CHECK(o.size() == dirty.size());
        CHECK(top(o) <= Limit::kTop + 1e-4f && top(right) <= Limit::kTop + 1e-4f);
        bool fine = true;
        for (const float v : o) fine = fine && std::isfinite(v);
        CHECK(fine);
        const float l = loud(o);
        std::printf("  %-16s %.1f LUFS, 8 s em %.2f s\n", ready()[static_cast<size_t>(i)].name, l, took);
        CHECK(std::fabs(l - kTarget) < 2.f);
        CHECK(took < 4.);
    }
    // 6. demasiado alto, já cortado ou aos gritos: não passa do máximo e não ganha arestas
    { Sound s = voice(180, 3, 6.f); Recipe r; r[Level] = 1; r[Squeeze] = 100; r[Bass] = 100; r[Presence] = 100; CHECK(top(work(s, r)) <= Limit::kTop + 1e-4f); }
    // 7. o tom muda para o que se pediu e a duração não; a garganta muda a cor e não o tom
    for (const int p : {-120, -60, 40, 120}) {
        Recipe r; r[Pitch] = static_cast<int16_t>(p);
        const Sound o = work(clean, r);
        const float want = 140.f * std::exp2(static_cast<float>(p) / 120.f), got = tone(o, 0.95f, 1.4f);
        std::printf("tom %+d: %.0f Hz (queria-se %.0f)\n", p, got, want);
        CHECK(std::fabs(got / want - 1.f) < 0.04f);
        CHECK(level(o, 1.62f, 1.75f) < -60.f && std::fabs(level(o, 0.95f, 1.4f) - level(clean, 0.95f, 1.4f)) < 3.5f);
    }
    {
        Recipe r; r[Throat] = 80;
        const Sound o = work(clean, r);
        CHECK(std::fabs(tone(o, 0.95f, 1.4f) / 140.f - 1.f) < 0.04f);
        CHECK(band(o, 2100) - band(o, 650) > band(clean, 2100) - band(clean, 650) + 4.f);  // as ressonâncias subiram
    }
    // 8. robô: o tom fica sempre o mesmo, seja qual for a voz
    { Recipe r; r[Robot] = 100; const float a = tone(work(voice(120, 3, 0.5f), r), 0.95f, 1.4f), b = tone(work(voice(210, 3, 0.5f), r), 0.95f, 1.4f); std::printf("robô: %.0f e %.0f Hz\n", a, b); CHECK(std::fabs(a / 108.f - 1.f) < 0.05f && std::fabs(b / 108.f - 1.f) < 0.05f); }
    // 9. cada botão faz o que diz
    {
        const Sound white = hiss(R * 3, 0.05f, 9);
        const auto one = [&](int k, int v, const Sound& s) { Recipe r; r[k] = static_cast<int16_t>(v); return work(s, r); };
        const auto pure = [&](int k, float hz) { Sound s(R); for (size_t i = 0; i < s.size(); ++i) s[i] = 0.1f * static_cast<float>(std::sin(2 * M_PI * hz * static_cast<double>(i) / R)); return level(one(k, 100, s), 0.5f, 0.9f) - level(s, 0.5f, 0.9f); };
        CHECK(pure(Rumble, 50) < -25.f && pure(Rumble, 400) > -1.f);
        CHECK(std::fabs(band(one(Rumble, 100, white), 1000) - band(white, 1000)) < 1.f);
        CHECK(band(one(Bass, 100, white), 80) > band(white, 80) + 8.f); CHECK(band(one(Air, -100, white), 14000) < band(white, 14000) - 8.f); CHECK(band(one(Middle, 100, white), 1100) > band(white, 1100) + 8.f);
        CHECK(pure(Narrow, 150) < -20.f && pure(Narrow, 8000) < -20.f && pure(Narrow, 1200) > -2.f);
        // igualar: a diferença entre o alto e o baixo encolhe
        Sound s = voice(140, 3.6f, 0.5f);
        for (size_t i = 0; i < s.size(); ++i) if (i < s.size() / 2) s[i] *= 0.12f;
        const Sound q = one(Squeeze, 100, s);
        CHECK(level(q, 2.8f, 3.2f) - level(q, 1.0f, 1.4f) < level(s, 2.8f, 3.2f) - level(s, 1.0f, 1.4f) - 7.f);
        // calar pausas; e os S baixam sem tocar no resto
        CHECK(level(one(Gate, 80, dirty), 1.68f, 1.78f) < level(dirty, 1.68f, 1.78f) - 20.f && std::fabs(level(one(Gate, 80, dirty), 1.0f, 1.4f) - level(dirty, 1.0f, 1.4f)) < 1.f);
        Sound ss = voice(140, 1.8f, 0.5f);
        const Sound hs = hiss(ss.size(), 0.15f, 11);
        auto up = Filter::make(Filter::High, 6500, 0.7);
        for (size_t i = 0; i < ss.size(); ++i) { const float t = static_cast<float>(i) / R; const float x = up(0, hs[i]); if (t > 0.6f && t < 0.75f) ss[i] += x; }
        const Sound de = one(DeEss, 100, ss);
        CHECK(level(de, 0.62f, 0.74f) < level(ss, 0.62f, 0.74f) - 5.f && std::fabs(level(de, 1.0f, 1.4f) - level(ss, 1.0f, 1.4f)) < 1.f);
        // eco e sala: depois da palavra ainda se ouve
        Sound tick(R * 2, 0.f);
        for (size_t i = 0; i < 480; ++i) tick[i] = 0.5f * std::sin(static_cast<float>(i) * 0.13f);
        CHECK(level(one(Echo, 80, tick), 0.1f, 1.5f) > level(tick, 0.1f, 1.5f) + 30.f);
        CHECK(level(one(Reverb, 80, tick), 0.1f, 0.4f) > level(tick, 0.1f, 0.4f) + 30.f);
    }
    // 10. onde se fala
    {
        sound::Pcm p;
        CHECK(p.begin("/tmp"));
        const Sound s = dirty;
        std::vector<int16_t> two;
        for (const float v : s) { two.push_back(static_cast<int16_t>(v * 32767.f)); two.push_back(static_cast<int16_t>(v * 32767.f)); }
        p.add(two.data(), static_cast<int64_t>(s.size())); p.end(true);
        const auto w = spoken(p, 0, p.ready(), R / 4, R / 25);
        CHECK(w.size() == 9);
        for (size_t i = 0; i < w.size(); ++i) { const double a = static_cast<double>(w[i].first) / R - 0.9 * static_cast<double>(i), b = static_cast<double>(w[i].second) / R - 0.9 * static_cast<double>(i); CHECK(a > -0.08 && a < 0.03 && b < 0.68); if (i + 1 < w.size()) CHECK(b > 0.5); }
        // e de um som aberto para outro, tal como a app faz
        sound::Pcm out;
        std::atomic<bool> quit{false};
        treatInto(p, recipeOf(2), "/tmp", &out, quit);
        CHECK(out.state() == sound::Pcm::Open && out.ready() == p.ready());
        sound::Pcm stop;
        quit = true;
        treatInto(p, recipeOf(2), "/tmp", &stop, quit);
        CHECK(stop.state() == sound::Pcm::Broken);
    }
    // 11. receitas fora do sítio voltam ao sítio
    { Recipe r; r[Pitch] = 3000; r[Clean] = -5; r.tame(); CHECK(r[Pitch] == 120 && r[Clean] == 0); }
    std::printf(bad ? "studio_vocal_test: %d falhas\n" : "studio_vocal_test OK\n", bad);
    return bad != 0;
}
