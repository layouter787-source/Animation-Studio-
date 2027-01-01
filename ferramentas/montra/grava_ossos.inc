// Ossos, no modo Boneco: cada parte do corpo na sua camada e um esqueleto para todas. Puxa-se a mão (IK) e o braço vai atrás;
// noutro frame espelha-se a pose; e vê-se a andar.
static void ossos(Recorder& R) {
    if (R.skip("ossos")) return;
    auto& S = R.S;
    using P = learn::Spot;
    R.fresh(1280, 720, 24, true);
    R.paper(0xFFFFF1DC);
    const float x0 = 568, y0 = 58, x1 = 712, y1 = 604, h = y1 - y0;
    const bones::Rig r = learn::dummy(x0, y0, x1, y1);
    const auto along = [&](std::initializer_list<int> bs, bool back = false) {
        Way w;
        for (const int i : bs) for (int u = 0; u <= 10; ++u) { const float k = (back ? 10 - u : u) / 10.f; w.push_back({mix(r[i].x0, r[i].x1, k), mix(r[i].y0, r[i].y1, k)}); }
        return w;
    };
    const uint32_t kNavy = 0xFF2F3A56u, kCoral = 0xFFFF6F61u, kDeep = 0xFFE2554Bu, kSkin = 0xFFF4C7A1u, kDark = 0xFF1B2140u, kShoe = 0xFF3B2A28u;
    const auto arm = [&](int a, uint32_t sleeve) { R.ink(along({a}), sleeve, h * 0.055f); R.ink(along({a + 1}), kSkin, h * 0.042f); R.ink(along({a + 2}), kSkin, h * 0.055f); };
    const auto leg = [&](int a) { R.ink(along({a, a + 1}), kNavy, h * 0.065f); R.ink(along({a + 2}), kShoe, h * 0.055f); };
    // de trás para a frente: um braço, as pernas, o corpo, a cabeça, o outro braço
    arm(4, kDeep);
    S.addLayer(); leg(10);
    S.addLayer(); leg(13);
    S.addLayer();
    {  // a camisola: uma forma fechada, cheia
        const float cx = r[0].x0, top = r[2].y1 + h * 0.012f, low = r[0].y0 + h * 0.03f, sw = h * 0.105f, hw = h * 0.085f;
        Way w;
        for (int i = 0; i <= 12; ++i) { const float u = i / 12.f; w.push_back({cx - mix(sw, hw, u) - h * 0.012f * std::sin(u * PI), mix(top, low, u)}); }
        for (int i = 0; i <= 8; ++i) { const float u = i / 8.f; w.push_back({mix(cx - hw, cx + hw, u), low + h * 0.012f * std::sin(u * PI)}); }
        for (int i = 0; i <= 12; ++i) { const float u = 1 - i / 12.f; w.push_back({cx + mix(sw, hw, u) + h * 0.012f * std::sin(u * PI), mix(top, low, u)}); }
        for (int i = 0; i <= 8; ++i) { const float u = i / 8.f; w.push_back({mix(cx + sw, cx - sw, u), top - h * 0.03f * std::sin(u * PI)}); }
        R.ink(w, kDeep, 4);
        R.pour(cx, (top + low) * 0.5f, kCoral);
        R.ink(line({{cx - h * 0.03f, top - h * 0.01f}, {cx, top + h * 0.03f}, {cx + h * 0.03f, top - h * 0.01f}}, 6), kDeep, 4);
    }
    R.ink(line({{r[0].x0 - h * 0.06f, r[0].y0 + h * 0.015f}, {r[0].x0 + h * 0.06f, r[0].y0 + h * 0.015f}}), kNavy, h * 0.055f);
    S.addLayer();
    const float hx = r[3].x1, hy = (r[3].y0 + r[3].y1) * 0.5f - h * 0.03f, hr = h * 0.085f;
    R.ink(line({{r[3].x0, r[3].y0}, {hx, hy}}), kSkin, h * 0.04f);
    R.ink(ring(hx, hy, hr, hr * 1.05f), kDark, 5);
    R.pour(hx, hy, kSkin);
    R.ink(ring(hx, hy - hr * 0.28f, hr * 1.04f, hr * 0.86f, 30, PI * 1.0f, PI * 2.0f), kDark, hr * 0.6f);
    for (const float s : {-1.f, 1.f}) R.ink(line({{hx + s * hr * 0.38f, hy + hr * 0.08f}, {hx + s * hr * 0.38f, hy + hr * 0.16f}}, 3), kDark, hr * 0.2f);
    R.ink(ring(hx, hy + hr * 0.32f, hr * 0.34f, hr * 0.22f, 20, PI * 0.12f, PI * 0.88f), kDark, hr * 0.11f);
    for (const float s : {-1.f, 1.f}) R.ink(line({{hx + s * hr * 0.66f, hy + hr * 0.36f}, {hx + s * hr * 0.70f, hy + hr * 0.36f}}, 2), 0xFFFF9C8Au, hr * 0.26f);
    S.addLayer(); arm(7, kCoral);
    R.tick(400);
    // o esqueleto: pô-lo à mão está na lição; aqui já vem posto, e cada parte liga-se aos ossos que tem em cima
    R.spot(P::RigGo, 1);
    S.rigging = app::Session::Rigging::IK;
    S.adopt(r);
    R.spot(P::RigTie, 1); R.spot(P::RigAuto, 1); R.spot(P::MoveFade, 1);
    R.off(); R.tick(4000);
    if (!R.begin("ossos", ui::Box{170, 52, 1300, 650})) return;
    R.wait(10);
    const auto end = [&](int b) { return std::array<float, 2>{r[b].x1, r[b].y1}; };
    // frame 1: a mão da frente sobe a acenar, a de trás vai à cintura
    auto a = end(9);
    R.sheet(a[0], a[1], a[0] + 130, a[1] - 280, 22, 6); R.wait(4);
    auto b = end(6);
    R.sheet(b[0], b[1], b[0] + 26, b[1] - 60, 14, 4); R.wait(6);
    // outro frame: a mesma pose, espelhada
    { const ui::Box z = R.box(P::MoveKey); R.drag(z.x + 10, z.y + z.h / 2, z.x + z.w * 0.45f, z.y + z.h / 2, 18); } R.wait(6);
    R.spot(P::RigMirror); R.wait(14);
    R.spot(P::MovePlay); R.off(); R.wait(84);
    if (S.playing()) S.play(false, t);
    R.wait(4);
    R.end();
}
