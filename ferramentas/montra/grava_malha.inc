// Malha: uma cara feita de uma só peça. A malha segue a forma sozinha; puxa-se, empurra-se, incha-se um olho; e vê-se a mexer.
static void malha(Recorder& R) {
    if (R.skip("malha")) return;
    auto& S = R.S;
    using P = learn::Spot;
    R.fresh(1280, 720, 24);
    R.paper(0xFFE6F4FF);
    const float cx = 640, cy = 380, rx = 230, ry = 205;
    const uint32_t kDark = 0xFF1B2140u, kSkin = 0xFFFFB347u, kBelly = 0xFFFFD58Au, kPink = 0xFFFF8FA3u;
    // a cabeça, com duas orelhas
    for (const float s : {-1.f, 1.f}) {
        R.ink(line({{cx + s * 112, cy - 179}, {cx + s * 205, cy - 300}, {cx + s * 203, cy - 97}}, 12), kDark, 9);
    }
    R.ink(ring(cx, cy, rx, ry, 90), kDark, 9);
    for (const float s : {-1.f, 1.f}) R.pour(cx + s * 178, cy - 190, kSkin);
    R.pour(cx, cy - 120, kSkin);
    R.ink(ring(cx, cy + 75, 120, 90, 60), kSkin, 4);
    R.pour(cx, cy + 90, kBelly);
    // olhos, nariz, boca, bochechas
    for (const float s : {-1.f, 1.f}) {
        R.ink(ring(cx + s * 88, cy - 40, 46, 52), kDark, 7);
        R.pour(cx + s * 88, cy - 40, 0xFFFFFFFFu);
        R.ink(ring(cx + s * 80, cy - 30, 9, 11, 20), kDark, 26);
        R.ink(ring(cx + s * 72, cy - 44, 2, 2, 8), 0xFFFFFFFFu, 12);
        R.ink(line({{cx + s * 158, cy + 40}, {cx + s * 166, cy + 40}}, 2), kPink, 36);
    }
    R.ink(line({{cx - 12, cy + 30}, {cx + 12, cy + 30}}, 3), kDark, 22);
    R.ink(ring(cx, cy + 60, 56, 40, 30, PI * 0.1f, PI * 0.9f), kDark, 9);
    R.tick(400);
    R.spot(P::Layer, 1); R.spot(P::Mesh, 1);
    R.off(); R.tick(3000);
    if (!R.begin("malha", ui::Box{170, 52, 1300, 650})) return;
    R.wait(8);
    R.spot(P::NetAuto, 10); R.wait(14);
    R.spot(P::NetReady, 10); R.wait(6);
    R.sheet(cx, cy - ry, cx + 20, cy - ry - 70, 18, 6); R.wait(4);   // estica a cabeça para cima
    R.spot(P::NetSmudge, 10);
    { const ui::Box z = R.box(P::MoveKey); R.drag(z.x + 10, z.y + z.h / 2, z.x + z.w * 0.4f, z.y + z.h / 2, 16); } R.wait(4);
    R.sheet(cx + 150, cy + 60, cx + 215, cy + 30, 16, 4); R.wait(4);  // a bochecha para o lado
    R.spot(P::NetBloat, 10);
    { auto e = R.scr(cx - 88, cy - 40); R.glide(e[0], e[1], 10); R.press = 1; R.feed(app::Down, e[0], e[1]); for (int i = 0; i < 26; ++i) { t += 16; R.feed(app::Move, e[0] + (i % 2), e[1]); R.wait(1); } t += 16; R.feed(app::Up, e[0], e[1]); R.press = 0; R.wait(6); }
    R.spot(P::MovePlay); R.off(); R.wait(84);
    if (S.playing()) S.play(false, t);
    R.wait(4);
    R.end();
}
