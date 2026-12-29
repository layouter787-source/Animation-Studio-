// A boca que fala: o que se ouve em cada som, uma boca por frame sem tremer, e a camada que fica (bocas partilhadas, correções, desfazer, gravar).
#include <cmath>
#include <cstdio>
#include <set>
#include <unistd.h>

#include "studio_app.hpp"
#include "studio_voice.hpp"
using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

/** Uma voz a fingir: um zumbido com os ecos da boca ([f1], [f2], [f3]); [loud] = 0 é silêncio. */
struct Say { float ms, f1, f2, f3, loud; };
static std::vector<float> voice(const std::vector<Say>& all, float pitch, int rate) {
    std::vector<float> out;
    float a1[3] = {}, a2[3] = {}, now[4] = {300, 1000, 2200, 0}, turn = 0, flow = 0;
    for (const Say& s : all) for (int i = 0; i < static_cast<int>(s.ms * static_cast<float>(rate) / 1000.f); ++i) {
        const float to[4] = {s.f1, s.f2, s.f3, s.loud};
        for (int k = 0; k < 4; ++k) now[k] += (to[k] - now[k]) * 57.6f / static_cast<float>(rate);
        turn += pitch / static_cast<float>(rate);
        if (turn >= 1.f) turn -= 1.f;
        const float push = turn < 0.6f ? turn * turn * (0.6f - turn) * 20.f : 0.f;
        float x = push - flow;
        flow = push;
        for (int k = 0; k < 3; ++k) {
            const float r = std::exp(-3.14159265f * (60.f + 40.f * static_cast<float>(k)) / static_cast<float>(rate)), c = 2.f * r * std::cos(6.2831853f * now[k] / static_cast<float>(rate));
            const float y = (1.f - c + r * r) * x + c * a1[k] - r * r * a2[k];
            a2[k] = a1[k]; a1[k] = y; x = y;
        }
        out.push_back(x * now[3]);
    }
    float most = 1e-6f;
    for (const float v : out) most = std::max(most, std::fabs(v));
    for (float& v : out) v *= 0.7f / most;
    return out;
}

int main() {
    // o som passa bem para 16 kHz: um tom fica igual, e o que lá não cabe desaparece
    for (const int rate : {48000, 44100}) {
        const auto tone = [&](double hz) {
            const auto v = mouth::resample(rate, rate, [&](int64_t i) { return static_cast<float>(std::sin(2 * M_PI * hz * static_cast<double>(i) / rate)); });
            double e = 0;
            for (size_t i = 1000; i < 15000; ++i) e += v[i] * v[i] / 14000.;
            return std::sqrt(2 * e);
        };
        CHECK(std::fabs(tone(1000) - 1.) < 0.02 && tone(11000) < 0.02);
    }
    // silêncio, coisa nenhuma e um instante: a boca fica fechada e nada rebenta
    CHECK(mouth::listen({}).empty() && mouth::guess({}).empty());
    CHECK(mouth::shapes({}, 24, 3) == std::vector<int>(3, mouth::Closed));
    CHECK(mouth::shapes({}, 24, 0).empty());
    for (const int k : mouth::shapes(mouth::guess(mouth::listen(std::vector<float>(16000, 0.f))), 24, 24)) CHECK(k == mouth::Closed);

    // "a (mm) ó (mm) i (mm) u", com uma voz grossa e uma fina
    const std::vector<Say> words = {{300, 300, 1000, 2200, 0}, {300, 760, 1280, 2500, 1}, {120, 280, 1000, 2200, .1f}, {300, 480, 850, 2400, 1}, {120, 280, 1000, 2200, .1f},
                                    {300, 310, 2250, 2950, .8f}, {120, 280, 1000, 2200, .1f}, {300, 330, 760, 2300, .9f}, {300, 300, 1000, 2200, 0}};
    for (const float pitch : {120.f, 205.f}) {
        const auto g = mouth::guess(mouth::listen(voice(words, pitch, 16000)));
        for (const auto& one : g) { float sum = 0; for (const float v : one) sum += v; CHECK(std::fabs(sum - 1.f) < 1e-3f); }
        const auto s = mouth::shapes(g, 24, 52);
        const auto at = [&](double ms) { return s[static_cast<size_t>(ms * 24 / 1000)]; };
        CHECK(at(60) == mouth::Closed && at(2100) == mouth::Closed);
        CHECK(at(450) == mouth::A);
        CHECK(at(870) == mouth::O || at(870) == mouth::U);
        CHECK(at(1290) == mouth::E);
        CHECK(at(1710) == mouth::U || at(1710) == mouth::O);
        int turns = 0;
        for (size_t i = 1; i < s.size(); ++i) turns += s[i] != s[i - 1];
        CHECK(turns >= 6 && turns <= 16);
        for (const int k : s) std::printf("%c", "-AEOUFS"[k]);
        std::printf("\n");
    }

    // os lábios fechados num instante veem-se; uma dúvida de um frame não faz tremer
    std::vector<mouth::Guess> g(100, mouth::Guess{});
    for (auto& q : g) q[mouth::A] = 1.f;
    for (size_t i = 50; i < 56; ++i) { g[i] = {}; g[i][mouth::Lips] = 1.f; }
    for (size_t i = 20; i < 24; ++i) { g[i] = {}; g[i][mouth::A] = 0.45f; g[i][mouth::E] = 0.55f; }
    const auto s = mouth::shapes(g, 24, 24);
    CHECK(std::count(s.begin(), s.end(), static_cast<int>(mouth::Closed)) >= 1);
    CHECK(s.front() == mouth::A && s.back() == mouth::A);
    CHECK(std::count(s.begin(), s.end(), static_cast<int>(mouth::E)) == 0);

    // na app: a voz começa no frame 6
    const std::string path = "/tmp/studio_mouth_" + std::to_string(::getpid()) + ".anp";
    app::Session S;
    CHECK(S.create(path, 320, 200, 12));
    S.sound().folder() = "/tmp";
    S.setViewport(320, 200);
    std::vector<int16_t> pcm;
    for (const float v : voice(words, 130.f, static_cast<int>(sound::kRate))) pcm.push_back(static_cast<int16_t>(v * 32000.f));
    sound::Heard h;
    h.name = "Voz 1";
    CHECK(h.open("/tmp", [&](std::vector<uint8_t>* f) { *f = sound::wav(pcm); return true; }));
    const int64_t clip = S.addSound(h, sound::atFrame(6, 12));
    CHECK(clip >= 0 && S.speaker() < 0 && S.mouthNow() < 0 && !S.setMouth(1));
    CHECK(S.voiceParts(12345).empty());
    const auto parts = S.voiceParts(clip);
    CHECK(parts.size() == 1);
    lips::Listener ear;
    std::vector<lips::Said> said;
    CHECK(!ear.poll(&said));
    ear.start(parts, 12);
    while (!ear.poll(&said)) ::usleep(2000);
    CHECK(!ear.busy() && said.size() == 1 && said[0].first == 6 && said[0].shapes.size() == 26);
    const int layers = S.layerCount();
    CHECK(!S.speak({}) && !S.speak({{0, {0, 0, 0}}}) && S.layerCount() == layers);  // sem voz não se faz nada
    CHECK(S.speak(said));
    CHECK(S.layerCount() == layers + 1 && S.speaker() == S.layer());
    const auto me = [&]() -> const pdoc::Layer& { return S.document().layers[static_cast<size_t>(S.speaker())]; };
    CHECK(me().mouths.size() == mouth::kShapes && me().drawingIds.size() == mouth::kShapes);
    for (int i = 0; i < 6; ++i) CHECK(me().frames[static_cast<size_t>(i)] == me().mouths[mouth::Closed]);
    CHECK(me().frames[11] == me().mouths[mouth::A]);
    CHECK(me().frames.back() == me().mouths[mouth::Closed]);
    for (const int64_t id : me().mouths) CHECK(!S.document().drawings.at(id).strokes.empty());
    // trocar à mão: daí até onde a boca durava, e mais nada
    S.setFrame(11);
    CHECK(S.mouthNow() == mouth::A);
    const auto was = me().frames;
    size_t end = 11;
    while (was[end + 1] == was[11]) ++end;
    CHECK(S.setMouth(mouth::U) && S.mouthNow() == mouth::U && !S.setMouth(mouth::U));
    for (size_t i = 0; i < was.size(); ++i) CHECK(me().frames[i] == (i >= 11 && i <= end ? me().mouths[mouth::U] : was[i]));
    CHECK(S.undo() && me().frames == was);
    // ouvir outra vez usa a mesma camada
    CHECK(S.redo() && S.speak(said) && S.layerCount() == layers + 1 && me().frames == was);
    // uma cópia da camada fala com as bocas dela
    CHECK(S.duplicateLayer(S.layer(), false));
    std::set<int64_t> ids;
    for (const pdoc::Layer& l : S.document().layers) for (const int64_t id : l.mouths) { CHECK(S.document().drawings.count(id)); ids.insert(id); }
    CHECK(ids.size() == 2 * mouth::kShapes);
    CHECK(S.undo());
    // grava-se e volta igual
    pdoc::Layer back;
    CHECK(pdoc::decodeLayer(pdoc::encodeLayer(me()), &back) && back.mouths == me().mouths && back.frames == me().frames);
    // tudo se desfaz num passo
    while (S.speaker() >= 0 && S.undo()) {}
    CHECK(S.layerCount() == layers && S.tracks().size() == 1);
    ::unlink(path.c_str());
    std::printf(fails ? "%d falhas\n" : "studio_mouth_test OK\n", fails);
    return fails ? 1 : 0;
}
