// GIF e fundo transparente: o broto dos vídeos do canal a saltar. Exportar, GIF, sem fundo; e o que sai: o salto sem o papel.
struct DollPose { float x, y, sx, sy, leaf, blink; };   // pé, esticar, folha a baloiçar, olhos
// 12 poses: em pé, encolhe, encolhe mais, salta esticado, sobe, topo, topo, desce, desce esticado, esborracha, volta, assenta
static const DollPose kPoses[12] = {
    {0, 0, 1.f, 1.f, 0, 0},        {0, 0, 1.10f, .88f, .15f, 0},  {0, 0, 1.24f, .70f, .3f, 1},  {0, -.07f, .84f, 1.26f, -.5f, 0},
    {0, -.22f, .88f, 1.18f, -.6f, 0}, {0, -.31f, .97f, 1.04f, -.3f, 0}, {0, -.33f, 1.03f, .97f, .1f, 2}, {0, -.28f, 1.f, 1.02f, .5f, 2},
    {0, -.12f, .88f, 1.18f, .7f, 0},  {0, 0, 1.30f, .64f, .2f, 1},   {0, 0, .93f, 1.10f, -.35f, 0}, {0, 0, 1.03f, .97f, .15f, 0}};
// tudo na folha 1920x1080; a personagem tem o pé em (960, 850)
struct Doll {
    DollPose p;
    std::array<float, 2> at(float x, float y) const { return {960 + (p.x * 1080 + x * p.sx), 850 + p.y * 1080 + y * p.sy}; }
    Way body() const {
        Way w;
        for (int i = 0; i <= 90; ++i) {
            const float a = PI * 0.5f + 2 * PI * static_cast<float>(i) / 90.f, c = std::cos(a), s = std::sin(a);
            float x = 190 * (c >= 0 ? 1 : -1) * std::pow(std::fabs(c), s > 0 ? 0.62f : 0.95f), y = s > 0 ? -120 + 120 * std::pow(s, 0.75f) : -120 + 205 * s;
            w.push_back(at(x, y));
        }
        return w;
    }
    Way stem() const { Way w; for (int i = 0; i <= 16; ++i) { const float u = i / 16.f; auto q = at(0, -325); w.push_back({q[0] + p.leaf * 46 * u * u, q[1] - 62 * u}); } return w; }
    Way leaf(int side) const {
        Way w; auto b = stem().back();
        for (int i = 0; i <= 30; ++i) { const float u = i / 30.f, a = 2 * PI * u; float lx = 44 * (1 - std::cos(a)), ly = 20 * std::sin(a) * (1 - 0.35f * u); const float r = (side > 0 ? -0.5f : -2.64f) + p.leaf * 0.7f; const float yy = side > 0 ? ly : -ly; w.push_back({b[0] + lx * std::cos(r) - yy * std::sin(r), b[1] + lx * std::sin(r) + yy * std::cos(r)}); }
        return w;
    }
    Way eye(int side) const {
        Way w; auto c = at(side * 68.f, -178);
        if (p.blink == 1) { for (int i = 0; i <= 14; ++i) { const float u = i / 14.f * 2 - 1; w.push_back({c[0] + 24 * u, c[1] + 12 * (1 - u * u) - 6}); } return w; }
        if (p.blink == 2) { for (int i = 0; i <= 14; ++i) { const float u = i / 14.f * 2 - 1; w.push_back({c[0] + 24 * u, c[1] - 16 * (1 - u * u) + 6}); } return w; }
        for (int i = 0; i <= 10; ++i) w.push_back({c[0], c[1] - 12 + 24 * i / 10.f}); return w;
    }
    Way mouth() const { Way w; auto c = at(0, -140); const float o = p.blink == 2 ? 24 : 15; for (int i = 0; i <= 16; ++i) { const float u = i / 16.f * 2 - 1; w.push_back({c[0] + 30 * u, c[1] + o * (1 - u * u)}); } return w; }
    Way cheek(int side) const { Way w; auto c = at(side * 122.f, -132); for (int i = 0; i <= 6; ++i) w.push_back({c[0] - 9 + 3.f * i, c[1]}); return w; }
    Way shine() const { Way w; for (int i = 0; i <= 14; ++i) { const float a = PI * (1.10f + 0.24f * i / 14.f); w.push_back(at(150 * std::cos(a), -128 + 160 * std::sin(a))); } return w; }
    std::array<float, 2> belly() const { return at(0, -60); }
};

static void transparent(Recorder& R) {
    if (R.skip("gif")) return;
    auto& S = R.S;
    using P = learn::Spot;
    constexpr uint32_t kInk = 0xFF1B2140, kBody = 0xFF35D0A5, kLeaf = 0xFFFFD23F, kPink = 0xFFFF7A9A, kShine = 0xFFD8FFF1;
    R.fresh(1920, 1080, 12);
    const auto doll = [&](const Doll& d) {
        R.ink(d.stem(), kInk, 11); R.ink(d.leaf(1), kInk, 9); R.ink(d.leaf(-1), kInk, 9); R.ink(d.body(), kInk, 13);
        R.ink(d.eye(-1), kInk, d.p.blink ? 11 : 25); R.ink(d.eye(1), kInk, d.p.blink ? 11 : 25); R.ink(d.mouth(), kInk, 10);
        R.pour(d.belly()[0], d.belly()[1], kBody);
        for (int s : {-1, 1}) { const Way l = d.leaf(s); float mx = 0, my = 0; for (auto& q : l) { mx += q[0]; my += q[1]; } R.pour(mx / l.size(), my / l.size(), kLeaf); }
        R.ink(d.cheek(-1), kPink, 26); R.ink(d.cheek(1), kPink, 26); R.ink(d.shine(), kShine, 13);
    };
    S.setLayer(1);
    for (int i = 0; i < 12; ++i) { if (i) S.addFrame(); doll(Doll{kPoses[i]}); }
    S.setFrame(0);
    R.off(); R.tick(1500);
    const ui::Box crop{170, 0, 1300, 650};
    if (!R.begin("gif", crop)) return;
    R.wait(6);
    R.spot(P::Play); R.off(); R.wait(36);
    if (S.playing()) S.play(false, t);
    R.spot(P::Menu); R.wait(8);
    R.spot(P::Export); R.wait(10);
    R.spot(P::ExportGif); R.wait(10);
    R.spot(P::ExportClear); R.wait(16);
    R.off();
    // o que sai: os mesmos desenhos, pintados como no ficheiro (sem papel), em cima do xadrez que mostra a transparência
    const float cw = 900, ch = cw * 9.f / 16.f, cx = crop.x + (crop.w - cw) * 0.5f, cy = crop.y + (crop.h - ch) * 0.5f;
    std::vector<cover::Picture> frames;
    for (int f = 0; f < 12; ++f) { Xform v; v.scale = cw / 1920.f; frames.push_back(cover::paint(cover::sceneAt(S, f, v, static_cast<int>(cw), static_cast<int>(ch)), true)); }
    for (int i = 0; i < 72; ++i) {
        ui::Painter g(R.px.data(), W * 4, W, H, &R.masks);
        g.rect(crop, ui::theme::kBack);
        const cover::Picture& p = frames[static_cast<size_t>((i * 12 / 30) % 12)];
        for (int y = 0; y < p.h; ++y) for (int x = 0; x < p.w; ++x) {
            const uint8_t* s = &p.rgba[(static_cast<size_t>(y) * p.w + x) * 4];
            const int check = ((x / 24) + (y / 24)) % 2 ? 0xCF : 0xF4;
            uint8_t* d = &R.px[(static_cast<size_t>(cy + y) * W + static_cast<size_t>(cx + x)) * 4];
            for (int k = 0; k < 3; ++k) d[k] = static_cast<uint8_t>(std::min(255, s[k] + check * (255 - s[3]) / 255));
            d[3] = 255;
        }
        if (R.pipe) std::fwrite(R.px.data(), 1, R.px.size(), R.pipe);
    }
    R.end();
}
