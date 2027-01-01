// Câmara com profundidade: uma paisagem com cada coisa na sua camada, cada camada à sua distância. Grava-se a viagem com o dedo, e o
// que está longe anda menos do que o que está perto.
static void camara(Recorder& R) {
    if (R.skip("camara")) return;
    auto& S = R.S;
    using P = learn::Spot;
    // a folha de animação: maior do que o quadro, para a câmara ter por onde andar
    R.fresh(1920, 1080, 12, false, {{"paper", "2"}, {"fx", "320"}, {"fy", "180"}, {"fw", "1280"}, {"fh", "720"}, {"guides", "0"}});
    constexpr float oy = 180;
    // o céu e o sol, no cenário
    S.setLayer(0);
    R.pour(960, 540, 0xFFA8DBFFu);
    R.ink(ring(1250, 190 + oy, 66, 66), 0xFFFFE58Au, 8); R.pour(1250, 190 + oy, 0xFFFFF2B8u);
    const auto band = [&](float y, float amp, float waves, float phase, uint32_t c, float sharp) {
        Way w;
        for (int i = 0; i <= 80; ++i) {
            const float u = i / 80.f, s = std::sin(u * waves * 2 * PI + phase);
            w.push_back({mix(-8.f, 1928.f, u), oy + y - amp * (sharp > 0 ? (1 - std::fabs(s)) * sharp + s * (1 - sharp) : s)});
        }
        R.ink(w, c, 6);
        R.pour(960, 1072, c);
    };
    S.setLayer(1); band(360, 120, 4.8f, 0.6f, 0xFF8A8FD6u, 1.f);           // montanhas ao longe
    for (const float x : {170.f, 560.f, 960.f}) {}
    S.addLayer(); band(470, 40, 2.4f, 2.f, 0xFF79C98Au, 0.f);             // colinas
    S.addLayer();                                                           // pinheiros
    for (int i = 0; i < 13; ++i) {
        const float x = 70.f + 150.f * i + (i % 2) * 30.f, y = oy + 470.f - 40.f * std::sin((x + 8) / 1936.f * 2.4f * 2 * PI + 2.f) + 18.f, s = 0.8f + 0.35f * ((i * 37) % 5) / 4.f;
        R.ink(line({{x, y + 10}, {x, y - 20}}, 3), 0xFF7A4E33u, 12 * s);
        R.ink(line({{x - 44 * s, y - 10}, {x, y - 150 * s}, {x + 44 * s, y - 10}, {x - 44 * s, y - 10}}, 12), 0xFF2E7D5Bu, 6);
        R.pour(x, y - 50 * s, 0xFF2E7D5Bu);
    }
    S.addLayer(); band(640, 22, 3.6f, 1.f, 0xFF3E9E55u, 0.f);             // a relva à frente, com arbustos
    for (const float x : {170.f, 640.f, 1020.f, 1400.f, 1760.f}) for (int k = 0; k < 3; ++k) { const float cx = x + 38.f * k, cy = oy + 625.f - 18.f * (k == 1); R.ink(ring(cx, cy, 34, 30, 30), 0xFF2C7A43u, 40); }
    for (int k = 0; k < 47; ++k) S.holdStep(1);
    R.tick(400);
    // o Studio, com a câmara do filme; e cada camada à sua distância (o botão da distância está na lição)
    R.spot(P::Studio, 1); R.tick(800);
    const auto& ls = S.document().layers;
    const int64_t mountains = ls[1].id, hills = ls[2].id, trees = ls[3].id, grass = ls[4].id, sky = ls[0].id;
    R.spot(P::FilmAdd, 1); R.spot(P::FilmCamera, 1);
    R.U.studio().reel().edit(S, [&](film::Film& f) {
        for (auto& l : f.lanes) for (auto& p : l.pieces) if (p.kind == film::Animation) { p.depths[sky] = 100; p.depths[mountains] = 70; p.depths[hills] = 40; p.depths[trees] = 12; p.depths[grass] = -25; }
        return true;
    });
    R.off(); R.tick(4500);
    const Xform v = R.U.studio().view(S);
    const auto film = [&](float u, float w) { float x, y; v.apply(u * 1280.f, w * 720.f, &x, &y); return std::array<float, 2>{x, y}; };
    { auto a = film(0, 0), b = film(1, 1); std::printf("filme %g,%g a %g,%g\n", a[0], a[1], b[0], b[1]); }
    if (!R.begin("camara", ui::Box{380, 0, 900, 450})) return;
    R.wait(8);
    R.spot(P::FilmRecord, 10); R.wait(4);
    R.path({film(0.6f, 0.55f), film(0.54f, 0.5f), film(0.49f, 0.56f), film(0.44f, 0.5f)}, 70, 2);
    R.wait(6);
    R.spot(P::FilmDone, 10); R.wait(4);
    R.spot(P::FilmPlay, 10); R.off(); R.wait(60);
    R.end();
}
