// A voz gravada por cima da animação: fica certa com a imagem, tenha o microfone demorado o que demorar a ligar-se.
#include <cmath>
#include <cstdio>
#include <unistd.h>

#include "studio_app.hpp"
#include "studio_voice.hpp"
using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

struct Mic : sound::Microphone {
    std::function<void(const float*, int, double)> in;
    bool gone = false;
    void start(std::function<void(const float*, int, double)> to) override { in = std::move(to); }
    void stop() override { in = nullptr; }
    bool lost() override { return gone; }
};

int main() {
    constexpr int kRate = sound::kRate;
    sound::Recorder r;
    CHECK(!r.able());
    r.start();
    CHECK(!r.on());
    auto own = std::make_unique<Mic>();
    Mic* const mic = own.get();
    r.microphone(std::move(own));
    CHECK(r.able());
    // um estalo às 1500 ms; o microfone começou a ouvir às 1000 e a animação às 1130
    r.start();
    CHECK(r.on() && r.count() == 0);
    std::vector<float> s(static_cast<size_t>(kRate / 50));
    for (int k = 0; k < 100; ++k) {
        std::fill(s.begin(), s.end(), 0.f);
        const double at = 1000. + k * 20.;
        if (k == 25) s[0] = 0.1f;
        mic->in(s.data(), static_cast<int>(s.size()), at + (k == 0 ? 7. : 0.));  // a primeira hora vem errada
    }
    CHECK(r.count() == 2 * kRate);
    const std::vector<float> w = r.wave(1000);
    CHECK(w.size() == 50 && w[12] > 0.09f && w[0] == 0.f && r.wave(3).size() == 3);
    std::vector<int16_t> v = r.take(1130);
    CHECK(!r.on() && r.count() == 0);
    CHECK(v.size() == static_cast<size_t>(kRate * 187 / 100));
    size_t click = 0;
    for (size_t i = 0; i < v.size(); ++i) if (v[i] > 1000) { click = i; break; }
    CHECK(std::abs(static_cast<int>(click) - kRate * 37 / 100) <= 1);
    // baixinha sobe, no máximo 4 vezes; alta não mexe
    const int was = v[click];
    sound::lift(v);
    CHECK(std::abs(v[click] - was * 4) <= 2);
    std::vector<int16_t> loud{30000, -200}, quiet{0, 0};
    sound::lift(loud); sound::lift(quiet);
    CHECK(loud[0] == 30000 && loud[1] == -200 && quiet[0] == 0);
    // desistir não deixa nada; um valor estragado não passa
    r.start();
    const float bad[3] = {NAN, 9.f, -9.f};
    mic->in(bad, 3, 0.);
    CHECK(r.count() == 3);
    r.drop();
    CHECK(!r.on() && r.count() == 0);
    mic->gone = true;
    CHECK(!r.lost());
    r.start();
    CHECK(r.lost());
    r.drop();
    // o ficheiro abre-se como outro som qualquer, na faixa, no sítio certo
    app::Session S;
    const std::string path = "/tmp/studio_voice_" + std::to_string(::getpid()) + ".anp";
    CHECK(S.create(path, 64, 48, 10));
    S.sound().folder() = "/tmp";
    S.setViewport(64, 48);
    for (int i = 0; i < 9; ++i) S.addFrame();
    S.setFrame(4);
    S.dub(true, 5000);
    CHECK(S.playing() && S.frame() == 4);
    S.tick(5250);
    CHECK(S.frame() == 6);
    S.tick(9000);
    CHECK(S.frame() == 9);  // chega ao fim e fica: não volta ao princípio
    S.dub(false, 9100);
    CHECK(!S.playing() && S.frame() == 4);
    S.dub(true, 9200);
    S.play(false, 9300);
    S.tick(9900);
    CHECK(!S.playing() && S.frame() == 4);
    sound::Heard h;
    h.name = "Voz 1";
    CHECK(h.open("/tmp", [&](std::vector<uint8_t>* f) { *f = sound::wav(v); return true; }));
    CHECK(std::llabs(h.pcm->ready() - static_cast<int64_t>(v.size())) <= 2);
    const int64_t id = S.addSound(h, sound::atFrame(S.frame(), S.fps()));
    CHECK(id >= 0 && S.tracks().size() == 1 && S.tracks()[0].clips[0].start == sound::atFrame(4, 10));
    CHECK(S.undo() && S.tracks().empty());
    ::unlink(path.c_str());
    std::printf(fails ? "%d falhas\n" : "studio_voice_test OK\n", fails);
    return fails ? 1 : 0;
}
