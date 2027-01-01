// Editor de vídeo: um pôr do sol com um barco a passar. Escolhe-se o pedaço, dá-se-lhe um filtro, junta-se um título, e vê-se.
static void video(Recorder& R) {
    if (R.skip("video")) return;
    auto& S = R.S;
    using P = learn::Spot;
    R.fresh(1280, 720, 12, false, {{"sector", "video"}});
    S.setLayer(0);
    R.pour(640, 360, 0xFFFFB37Au);
    // o céu às riscas, o sol, o mar
    const uint32_t bands[] = {0xFF5B3B8Cu, 0xFF8E4C9Eu, 0xFFD9608Au, 0xFFF4845Fu};
    for (int i = 0; i < 4; ++i) R.ink(line({{-20.f, 40.f + 78.f * i}, {1300.f, 40.f + 78.f * i}}, 20), bands[i], 92);
    R.ink(ring(640, 420, 120, 120, 80), 0xFFFFD27Au, 10); R.pour(640, 400, 0xFFFFE3A0u);
    R.ink(line({{-20.f, 440.f}, {1300.f, 440.f}}, 30), 0xFF2B3F73u, 8); R.pour(640, 600, 0xFF2B3F73u);
    for (int i = 0; i < 9; ++i) { const float y = 470.f + 26.f * i, w = 220.f - 18.f * i; R.ink(line({{640 - w * 0.5f, y}, {640 + w * 0.5f, y}}, 6), 0xFFFFC27Au, 7 - i * 0.5f); }
    // o barco, a passar de frame em frame
    S.setLayer(1);
    for (int f = 0; f < 24; ++f) {
        if (f) S.addFrame();
        const float x = 250.f + 32.f * f, y = 470.f + 4.f * std::sin(f * 0.8f);
        R.ink(line({{x - 70, y}, {x + 70, y}, {x + 48, y + 30}, {x - 48, y + 30}, {x - 70, y}}, 8), 0xFF1E1A2Eu, 5); R.pour(x, y + 15, 0xFF1E1A2Eu);
        R.ink(line({{x, y - 4}, {x, y - 120}}, 6), 0xFF1E1A2Eu, 5);
        R.ink(line({{x + 4, y - 116}, {x + 62, y - 14}, {x + 4, y - 14}, {x + 4, y - 116}}, 8), 0xFF1E1A2Eu, 4); R.pour(x + 20, y - 40, 0xFFFFF1E0u);
    }
    S.setFrame(0);
    R.tick(400);
    R.U.openStudio(S, t, true);
    R.U.studio().reel().edit(S, [&](film::Film& f) { return film::Reel::enter(f, film::Reel::pieceFor(S, 0, 0), false); });
    R.U.studio().reel().anew(); R.U.studio().reel().chosen = 0; R.U.studio().reel().seek(0);
    R.off(); R.tick(3000);
    if (!R.begin("video", ui::Box{170, 40, 1300, 650})) return;
    R.wait(8);
    auto& studio = R.U.studio();
    const auto pick = [&](int i) { R.tapBox(studio.boxOf(S, ui::suite::Act::Pick, i)); };
    R.spot(P::FilmPiece); R.wait(6);
    R.reach(P::FilmFilter); R.wait(8);
    pick(8); R.wait(16);
    R.spot(P::FilmDone); R.wait(6);
    R.spot(P::FilmRuler); R.wait(3);
    studio.reel().seek(0); R.wait(3);
    R.spot(P::FilmWords); R.wait(10);
    const std::string word = "Verão";
    for (const size_t n : {1u, 2u, 3u, 4u, 6u}) { R.U.typed(S, word.substr(0, n), n, false); R.wait(3); }
    R.wait(6);
    R.tapAt(W * 0.86f, H * 0.08f); R.wait(8);
    R.reach(P::FilmStyle); R.wait(10);
    R.spot(P::FilmNeon); R.wait(14);
    R.spot(P::FilmDone); R.wait(4);
    R.spot(P::FilmRuler); R.wait(2);
    studio.reel().seek(0);
    R.spot(P::FilmPlay); R.off(); R.wait(66);
    R.end();
}
