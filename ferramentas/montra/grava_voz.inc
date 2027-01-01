// Voz e boca: uma voz na fita (feita aqui, como na folha de treino da lição) e uma cara sem boca. A app ouve a voz e põe a boca
// de cada frame; e vê-se a falar.
/** A voz das folhas de treino (studio_ui.hpp, Ui::said): vogais e pausas, feitas por contas. */
static bool said(app::Session& S, sound::Heard* to, bool slow = false) {
    struct Say { float ms, f1, f2, f3, loud; };
    static constexpr Say kSay[] = {{200, 300, 1000, 2200, 0.f}, {110, 280, 1000, 2200, .12f}, {230, 750, 1250, 2500, 1.f}, {90, 280, 1000, 2200, .12f}, {230, 780, 1300, 2500, 1.f}, {260, 300, 1000, 2200, 0.f},
                                   {240, 480, 850, 2400, 1.f}, {90, 280, 900, 2200, .12f}, {240, 330, 2250, 2950, .8f}, {110, 280, 1000, 2200, .12f}, {260, 330, 760, 2300, .9f}, {240, 300, 1000, 2200, 0.f}};
    std::vector<int16_t> wave;
    float a1[3] = {}, a2[3] = {}, now[4] = {300, 1000, 2200, 0.f}, turn = 0.f, flow = 0.f;
    for (const Say& s : kSay) for (int i = 0; i < static_cast<int>(s.ms * (slow && s.loud == 0.f ? 4.f : 1.f) * sound::kRate / 1000.f); ++i) {
        const float to[4] = {s.f1, s.f2, s.f3, s.loud};
        for (int k = 0; k < 4; ++k) now[k] += (to[k] - now[k]) * 0.0012f;  // a boca não salta de uma vogal para a outra
        turn += (125.f + 12.f * std::sin(static_cast<float>(wave.size()) * 0.00006f)) / sound::kRate;
        if (turn >= 1.f) turn -= 1.f;
        const float push = turn < 0.6f ? turn * turn * (0.6f - turn) * 20.f : 0.f;
        float x = push - flow;
        flow = push;
        for (int k = 0; k < 3; ++k) {
            const float r = std::exp(-3.14159265f * (60.f + 40.f * static_cast<float>(k)) / sound::kRate), c = 2.f * r * std::cos(6.2831853f * now[k] / sound::kRate);
            const float y = (1.f - c + r * r) * x + c * a1[k] - r * r * a2[k];
            a2[k] = a1[k]; a1[k] = y; x = y;
        }
        wave.push_back(static_cast<int16_t>(std::lround(std::max(-1.f, std::min(1.f, x * now[3] * 9.f)) * 32000.f)));
    }
    sound::lift(wave);
    to->name = tr("Voz");
    return to->open(S.sound().folder(), [&](std::vector<uint8_t>* f) { *f = sound::wav(wave); return true; });
}

static void voz(Recorder& R) {
    if (R.skip("voz")) return;
    auto& S = R.S;
    using P = learn::Spot;
    R.fresh(1280, 720, 12);
    R.paper(0xFFFFE8EEu);
    const uint32_t kDark = 0xFF2A1F3Du, kSkin = 0xFFFFD2B0u, kHair = 0xFF6B3FA0u;
    const float cx = 640, cy = 330, r = 165;
    R.ink(ring(cx, cy, r, r * 1.08f, 90), kDark, 9);
    R.pour(cx, cy + 40, kSkin);
    // o cabelo: uma franja grossa por cima
    { Way w; for (int i = 0; i <= 40; ++i) { const float a = PI * (1.05f + 0.9f * i / 40.f); w.push_back({cx + r * 1.02f * std::cos(a), cy - r * 0.1f + r * 1.1f * std::sin(a)}); }
      for (int i = 0; i <= 12; ++i) { const float u = i / 12.f; w.push_back({mix(cx + r * 0.98f, cx - r * 0.98f, u), cy - r * 0.35f + 30.f * std::fabs(std::sin(u * PI * 3))}); }
      R.ink(w, kDark, 8); R.pour(cx, cy - r * 0.8f, kHair); }
    for (const float s : {-1.f, 1.f}) {
        R.ink(ring(cx + s * 64, cy - 22, 28, 33), kDark, 6); R.pour(cx + s * 64, cy - 22, 0xFFFFFFFFu);
        R.ink(ring(cx + s * 59, cy - 15, 6, 7, 20), kDark, 20);
        R.ink(line({{cx + s * 112, cy + 28}, {cx + s * 116, cy + 28}}, 2), 0xFFFF8FA8u, 34);
    }
    R.tick(200);
    if (sound::Heard h; said(S, &h)) S.addSound(h, 0);
    R.tick(800);
    R.off(); R.tick(1500);
    if (!R.begin("voz", ui::Box{170, 0, 1300, 650})) return;
    R.wait(8);
    R.spot(P::SoundClip); R.wait(6);
    R.spot(P::SoundClip); R.wait(10);
    R.spot(P::SoundMouth); R.off();
    for (int i = 0; i < 40; ++i) { R.wait(1); std::this_thread::sleep_for(std::chrono::milliseconds(30)); }
    S.setFrame(0); R.wait(4);
    R.spot(P::Play); R.off(); R.wait(84);
    if (S.playing()) S.play(false, t);
    R.wait(4);
    R.end();
}
