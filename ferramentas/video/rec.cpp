// Grava a app de verdade: o ecrã dela, com um dedo desenhado por cima, imagem a imagem.
#include <cstdio>
#include <filesystem>
#include <functional>
#include <string>
#include <thread>
#include "studio_desk.hpp"
using namespace studio;
static int W = 1920, H = 1080;
static int64_t t = 1000;
constexpr float PI = 3.14159265f;
using Way = std::vector<std::array<float, 2>>;

struct Pose { float x, y, sx, sy, leaf, blink; };   // pé, esticar, folha a baloiçar, olhos
static float mix(float a, float b, float u) { return a + (b - a) * u; }
// 12 poses: em pé, encolhe, encolhe mais, salta esticado, sobe, topo, topo, desce, desce esticado, esborracha, volta, assenta
static const Pose kPoses[12] = {
    {0, 0, 1.f, 1.f, 0, 0},        {0, 0, 1.10f, .88f, .15f, 0},  {0, 0, 1.24f, .70f, .3f, 1},  {0, -.07f, .84f, 1.26f, -.5f, 0},
    {0, -.22f, .88f, 1.18f, -.6f, 0}, {0, -.31f, .97f, 1.04f, -.3f, 0}, {0, -.33f, 1.03f, .97f, .1f, 2}, {0, -.28f, 1.f, 1.02f, .5f, 2},
    {0, -.12f, .88f, 1.18f, .7f, 0},  {0, 0, 1.30f, .64f, .2f, 1},   {0, 0, .93f, 1.10f, -.35f, 0}, {0, 0, 1.03f, .97f, .15f, 0}};
// tudo na folha 1920x1080; a personagem tem o pé em (960, 850)
struct Doll {
    Pose p;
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
constexpr uint32_t kInk = 0xFF1B2140, kBody = 0xFF35D0A5, kLeaf = 0xFFFFD23F, kPink = 0xFFFF7A9A, kShine = 0xFFD8FFF1;

int main(int argc, char** argv) {
    const std::string out = argv[1], font = argv[2], only = argc > 3 ? argv[3] : "";
    const std::string root = "/tmp/studio_video_" + std::to_string(::getpid());
    std::filesystem::create_directories(root);
    lang::state().chosen = 0;
    {
        app::Session S; ui::Ui U;
        U.loadFont(font.c_str());
        U.density = 2.5f; S.dp = 2.5f;
        S.setViewport(W, H); U.layout(W, H);
        desk::Desk desk(root, S, U);
        const std::string file = root + "/f.anp";
        S.create(file, 1920, 1080, 12);
        S.snapShapes = false; S.smoothing = 0.3f; S.taper = 0.f;
        std::vector<uint8_t> px(static_cast<size_t>(W) * H * 4);
        FILE* pipe = nullptr; ui::MaskCache masks;
        float fx = -99, fy = -99, press = 0, f2x = -99, f2y = -99;  // o segundo dedo, só na câmara
        const auto begin = [&](const std::string& n) { if (!only.empty() && n[0] != only[0]) return; pipe = popen(("ffmpeg -loglevel error -y -f rawvideo -pix_fmt rgba -s " + std::to_string(W) + "x" + std::to_string(H) + " -r 30 -i - -c:v libx264 -preset veryfast -crf 12 -pix_fmt yuv420p " + out + "/" + n + ".mp4").c_str(), "w"); };
        const auto end = [&] { if (pipe) pclose(pipe); pipe = nullptr; };
        desk::Desk* atHome = nullptr;  // enquanto se está na página inicial
        // o desenho no ecrã sem GPU não tem os efeitos das camadas: pinta-se a folha como sai no filme
        std::string looksOf; cover::Picture looksAt;
        const auto looks = [&] {
            const auto& ls = S.document().layers;
            if (std::all_of(ls.begin(), ls.end(), [](const auto& l) { return l.style.plain(); })) return;
            std::string key = std::to_string(S.frame()) + "/" + std::to_string(S.editor()->undoCount());
            for (const auto& l : ls) { const style::Style& s = l.style; for (const long v : {(long)s.mode, (long)s.clip, (long)s.pixel, (long)s.glow, (long)s.size, (long)s.solid, (long)s.alpha, (long)s.color}) key += "," + std::to_string(v); }
            const Xform v = S.view();
            float x0, y0, x1, y1; v.apply(0, 0, &x0, &y0); v.apply(1920, 1080, &x1, &y1);
            if (key != looksOf) { looksOf = key; looksAt = cover::paint(cover::sceneAt(S, S.frame(), v, W, H)); }
            for (int y = std::max(0, (int)std::ceil(y0)); y < std::min(H, (int)y1); ++y) std::copy_n(&looksAt.rgba[(static_cast<size_t>(y) * W + (int)std::ceil(x0)) * 4], ((int)x1 - (int)std::ceil(x0)) * 4, &px[(static_cast<size_t>(y) * W + (int)std::ceil(x0)) * 4]);
        };
        const auto shot = [&] {
            if (!pipe) return;
            if (atHome) atHome->home().draw(px.data(), W * 4);
            else { S.render(); std::copy(S.screen().begin(), S.screen().end(), px.begin()); if (!S.strokeActive()) looks(); U.draw(px.data(), W * 4, S); }
            if (fx > -50) {
                ui::Painter g(px.data(), W * 4, W, H, &masks);
                g.circle(fx, fy, 30 - 5 * press, 0x505B86FF); g.circle(fx, fy, 17 - 2 * press, press > 0 ? 0xE05B86FF : 0x905B86FF);
                g.border(ui::Box{fx - 18, fy - 18, 36, 36}, 18, 3, 0xFFFFFFFF);
            }
            if (f2x > -50) { ui::Painter g(px.data(), W * 4, W, H, &masks); g.circle(f2x, f2y, 25, 0x505B86FF); g.circle(f2x, f2y, 15, 0xE05B86FF); g.border(ui::Box{f2x - 18, f2y - 18, 36, 36}, 18, 3, 0xFFFFFFFF); }
            std::fwrite(px.data(), 1, px.size(), pipe);
        };
        const auto tick = [&](int ms) { t += ms; if (atHome) { atHome->tick(t); return; } S.tick(t); U.tick(S, t); if (S.isOpen() && U.coach().on()) desk.tick(t); };
        const auto wait = [&](int frames) { for (int i = 0; i < frames; ++i) { tick(33); if (pipe) shot(); } };
        const auto feed = [&](int a, float x, float y) {
            if (atHome) { atHome->home().touch(a, 1, x, y, t); return; }
            if ((!S.strokeActive() || U.holding()) && U.touch(S, a, 1, x, y, t)) return;
            if (!U.holding()) S.pointer(a, 1, x, y, 1.f, t);
        };
        const auto glide = [&](float x, float y, int frames) { const float a = fx < -50 ? x : fx, b = fy < -50 ? y + 200 : fy; for (int i = 1; i <= frames; ++i) { const float u = i / float(frames), e = u * u * (3 - 2 * u); fx = mix(a, x, e); fy = mix(b, y, e); wait(1); } };
        const auto press_ = [&](ui::Btn b, int l = -1, int f = -1, int go = 9) { const ui::Box z = U.boxOf(S, b, l, f); if (z.w <= 0) { std::printf("sem botao %d %d %d\n", (int)b, l, f); return; } const float x = z.x + z.w / 2, y = z.y + z.h / 2; glide(x, y, go); press = 1; feed(app::Down, x, y); wait(2); feed(app::Up, x, y); press = 0; wait(1); };
        const auto drag = [&](float x1, float y1, float x2, float y2, int n) { glide(x1, y1, 10); press = 1; feed(app::Down, fx, fy); for (int i = 1; i <= n; ++i) { const float u = i / float(n), e = u * u * (3 - 2 * u); fx = mix(x1, x2, e); fy = mix(y1, y2, e); feed(app::Move, fx, fy); wait(1); } wait(5); feed(app::Up, fx, fy); press = 0; };
        const auto scr = [&](std::array<float, 2> p) { float x, y; S.view().apply(p[0], p[1], &x, &y); return std::array<float, 2>{x, y}; };
        // um risco: visível em [frames] imagens, ou sem se ver (0)
        const auto draw = [&](const Way& w, uint32_t c, float width, const char* brush, int frames) {
            S.tool = app::Tool::Pen; S.color = c; S.width = width; S.brush = brush;
            auto a = scr(w[0]);
            if (frames) glide(a[0], a[1], 4);
            t += 400; press = 1;
            S.pointer(app::Down, 1, a[0], a[1], 1.f, t);
            for (size_t i = 1; i < w.size(); ++i) { auto q = scr(w[i]); t += frames ? 33 * frames / (int)w.size() : 8; S.pointer(app::Move, 1, q[0], q[1], 1.f, t); if (frames) { fx = q[0]; fy = q[1]; if ((int)(i * frames / w.size()) != (int)((i - 1) * frames / w.size())) { S.tick(t); U.tick(S, t); shot(); } } }
            auto z = scr(w.back()); t += 8;
            S.pointer(app::Up, 1, z[0], z[1], 1.f, t); press = 0;
            if (frames) wait(1);
        };
        const auto doll = [&](const Doll& d, bool lines, bool colours) {
            if (lines) {
                draw(d.stem(), kInk, 11, "", 0); draw(d.leaf(1), kInk, 9, "", 0); draw(d.leaf(-1), kInk, 9, "", 0); draw(d.body(), kInk, 13, "", 0);
                draw(d.eye(-1), kInk, d.p.blink ? 11 : 25, "", 0); draw(d.eye(1), kInk, d.p.blink ? 11 : 25, "", 0); draw(d.mouth(), kInk, 10, "", 0);
            }
            if (colours) {
                S.color = kBody; auto b = scr(d.belly()); S.bucketAt(b[0], b[1]);
                S.color = kLeaf; for (int s : {-1, 1}) { const Way l = d.leaf(s); float mx = 0, my = 0; for (auto& q : l) { mx += q[0]; my += q[1]; } auto m = scr({mx / l.size(), my / l.size()}); S.bucketAt(m[0], m[1]); }
                draw(d.cheek(-1), kPink, 26, "", 0); draw(d.cheek(1), kPink, 26, "", 0); draw(d.shine(), kShine, 13, "", 0);
            }
        };
        const auto off = [&] { fx = fy = -99; };
        const auto fit = [&] { U.fit(S); };
        fit(); wait(0); tick(33); fit();

        // 1. desenhar a personagem, à vista
        const Doll d0{kPoses[0]};
        begin("1desenha");
        wait(4);
        draw(d0.body(), kInk, 13, "", 34); draw(d0.stem(), kInk, 11, "", 8); draw(d0.leaf(1), kInk, 9, "", 12); draw(d0.leaf(-1), kInk, 9, "", 12);
        draw(d0.eye(-1), kInk, 25, "", 4); draw(d0.eye(1), kInk, 25, "", 4); draw(d0.mouth(), kInk, 10, "", 9);
        wait(12); end(); off();

        // 2. frames: os outros desenhos, com a sombra do anterior
        begin("2frames");
        wait(4);
        for (int i = 1; i < 12; ++i) {
            if (i < 3) press_(ui::Btn::AddFrame); else { S.addFrame(); }
            S.width = 13; const Doll d{kPoses[i]};
            if (i == 1) { draw(d.body(), kInk, 13, "", 16); draw(d.stem(), kInk, 11, "", 4); draw(d.leaf(1), kInk, 9, "", 5); draw(d.leaf(-1), kInk, 9, "", 5); draw(d.eye(-1), kInk, 25, "", 2); draw(d.eye(1), kInk, 25, "", 2); draw(d.mouth(), kInk, 10, "", 4); }
            else if (i == 2) { draw(d.body(), kInk, 13, "", 10); doll(d, true, false); }
            else { off(); doll(d, true, false); wait(4); }
        }
        wait(8); end();

        // 3. cor: arrasta-se a cor para dentro e enche
        S.setFrame(0); S.color = kBody; tick(33);
        begin("3cor");
        wait(6);
        { const ui::Box z = U.boxOf(S, ui::Btn::Swatch); glide(z.x + z.w / 2, z.y + z.h / 2, 10); press = 1; feed(app::Down, fx, fy); auto b = scr(d0.belly()); const float x0 = fx, y0 = fy; for (int i = 1; i <= 18; ++i) { const float u = i / 18.f, e = u * u * (3 - 2 * u); fx = mix(x0, b[0], e); fy = mix(y0, b[1], e); t += 16; feed(app::Move, fx, fy); wait(1); } feed(app::Up, fx, fy); press = 0; wait(10); }
        off();
        S.undo(); 
        for (int i = 0; i < 12; ++i) { S.setFrame(i); doll(Doll{kPoses[i]}, false, true); wait(4); }
        wait(6); end();

        // 4. cenário e pincéis
        S.setFrame(0); S.setLayer(0); tick(33);
        const auto sky = [&](bool show) {
            const auto s = [&](int n) { return show ? n : 0; };
            // o céu e o chão
            { Way w; for (int i = 0; i <= 40; ++i) w.push_back({-60.f + 2040.f * i / 40, 846.f + 10 * std::sin(i * 0.5f)}); draw(w, 0xFF234E57, 16, "", s(12)); }
            S.color = 0xFF3D55B8; auto a = scr({300, 200}); S.bucketAt(a[0], a[1]);
            S.color = 0xFF234E57; a = scr({960, 980}); S.bucketAt(a[0], a[1]);
            if (show) wait(4);
        };
        begin("4cenario");
        wait(4); sky(true);
        const auto dab = [&](float x, float y, uint32_t c, float w, const char* b, int frames) { Way q; for (int i = 0; i <= 8; ++i) q.push_back({x + i * 0.6f, y}); draw(q, c, w, b, frames); };
        const auto exists = [&](const char* b) { if (!library::find(b)) std::printf("sem pincel %s\n", b); };
        const char *kMoon = "ceu.lua-real", *kGrass = "natureza.grama", *kCloud = "ceu.farrapos", *kGlow = "luz.cintilar";
        for (const char* b : {kMoon, kGrass, kCloud, kGlow}) exists(b);
        dab(1560, 240, 0xFFFFF3D0, 250, kMoon, 5); wait(5);
        { Way w; for (int i = 0; i <= 40; ++i) w.push_back({120.f + 560.f * i / 40, 330.f + 30 * std::sin(i * 0.25f)}); draw(w, 0xFFC9D6FF, 110, kCloud, 24); }
        { Way w; for (int i = 0; i <= 60; ++i) w.push_back({-20.f + 1960.f * i / 60, 872.f + 14 * std::sin(i * 0.6f)}); draw(w, 0xFF3FA37C, 80, kGrass, 34); }
        for (int i = 0; i < 9; ++i) { static const float q[9][2] = {{180, 130}, {420, 90}, {640, 190}, {860, 80}, {1060, 160}, {1260, 90}, {1330, 330}, {1780, 420}, {90, 470}}; dab(q[i][0], q[i][1], 0xFFFFF0BE, 46, kGlow, 2); }
        wait(10); end(); off();

        // ajudas para as gravações por grupos
        using ui::moves::Act;
        const auto bird = [&](int k, int show) {   // 4 desenhos: a asa sobe e desce
            const float x = 400, y = 560, bob = k == 0 ? 8.f : k == 2 ? -10.f : 0.f;
            const auto s = [&](int n) { return show ? std::max(1, n * show / 10) : 0; };
            const auto oval = [&](float cx, float cy, float a, float b) { Way w; for (int i = 0; i <= 50; ++i) { const float q = 2 * PI * i / 50.f - PI * .5f; w.push_back({cx + a * std::cos(q), cy + b * std::sin(q)}); } return w; };
            draw(oval(x, y + bob, 92, 66), kInk, 12, "", s(12));
            draw({{x - 84, y + bob - 20}, {x - 150, y + bob - 44}, {x - 140, y + bob - 6}, {x - 152, y + bob + 26}, {x - 82, y + bob + 26}}, kInk, 12, "", s(5));
            draw({{x + 93, y + bob - 15}, {x + 134, y + bob + 2}, {x + 92, y + bob + 19}}, kInk, 11, "", s(4));
            draw({{x + 52, y + bob - 22}, {x + 53, y + bob - 20}}, kInk, 20, "", s(2));
            const auto pour = [&](float px_, float py_, uint32_t c) { S.color = c; auto q = scr({px_, py_}); S.bucketAt(q[0], q[1]); };
            pour(x + 74, y + bob + 10, 0xFFFF8A5B); pour(x - 122, y + bob - 8, 0xFFFF8A5B); pour(x + 102, y + bob, kLeaf);
            // a asa por cima de tudo: um traço grosso escuro e outro claro lá dentro
            const float ax = x - 4, ay = y + bob - 4, bx = x - (k % 2 ? 84.f : 50.f), by = ay + (k == 0 ? -92.f : k == 2 ? 78.f : k == 1 ? -26.f : -14.f);
            Way w; for (int i = 0; i <= 20; ++i) { const float u = i / 20.f; w.push_back({mix(ax, bx, u) + 20 * std::sin(PI * u), mix(ay, by, u)}); }
            draw(w, kInk, 82, "", s(5)); draw(w, 0xFFFFE3CF, 57, "", s(4));
        };
        const auto mid = [&](ui::Btn b, int l, int f) { const ui::Box z = U.boxOf(S, b, l, f); if (z.w <= 0) std::printf("sem caixa %d %d %d\n", (int)b, l, f); return std::array<float, 2>{z.x + z.w / 2, z.y + z.h / 2}; };
        const auto away = [&] { glide(W * .86f, H * .86f, 6); press = 1; feed(app::Down, fx, fy); wait(1); feed(app::Up, fx, fy); press = 0; wait(2); };
        const auto play = [&](int n) { S.setFrame(0); press_(ui::Btn::Play, -1, -1, 9); const float a = fx, b = fy; off(); wait(n); if (S.playing()) S.play(false, t); fx = a; fy = b; };
        const auto bar = [&](Act a, int i, int go) { const ui::Box z = U.moves().boxOf(a, i); if (z.w <= 0) std::printf("sem barra %d\n", (int)a); glide(z.x + z.w / 2, z.y + z.h / 2, go); press = 1; feed(app::Down, fx, fy); wait(2); feed(app::Up, fx, fy); press = 0; wait(2); };
        const auto hand = [&](std::array<float, 2> a, std::array<float, 2> b, int n) { auto p = scr(a), q = scr(b); drag(p[0], p[1], q[0], q[1], n); };

        if (only.empty()) {
        // 5. a reproduzir, dentro da app
        S.setLayer(S.layerCount() - 1); S.setFrame(0); tick(33);
        begin("5play");
        wait(4); press_(ui::Btn::Play, -1, -1, 10); off(); wait(76); end();
        if (S.playing()) S.play(false, t);

        // 6. o filme limpo, 12 imagens por segundo
        for (int f = 0; f < 12; ++f) { S.setFrame(f); Xform v; v.scale = 2; const cover::Picture p = cover::paint(cover::sceneAt(S, f, v, 3840, 2160)); FILE* o = std::fopen((out + "/filme" + std::to_string(f) + ".ppm").c_str(), "wb"); std::fprintf(o, "P6 3840 2160 255\n"); for (size_t i = 0; i < p.rgba.size(); i += 4) std::fwrite(&p.rgba[i], 1, 3, o); std::fclose(o); }

        }
        if (only.empty() || only == "7") {
        // 7. conta-gotas e varinha (para o tutorial)
        S.setFrame(0); S.color = 0xFFFFFFFF; tick(33);
        begin("7contagotas");
        wait(10); { auto b = scr(d0.belly()); glide(b[0], b[1], 14); press = 1; feed(app::Down, fx, fy); for (int i = 0; i < 40; ++i) { wait(1); if (i > 5) std::this_thread::sleep_for(std::chrono::milliseconds(15)); } auto l = scr(d0.leaf(1)[15]); const float x0 = fx, y0 = fy; { float mx = 0, my = 0; const Way q = d0.leaf(1); for (auto& p : q) { mx += p[0]; my += p[1]; } l = scr({mx / q.size(), my / q.size()}); } for (int i = 1; i <= 24; ++i) { const float e = i / 24.f; fx = mix(x0, l[0], e); fy = mix(y0, l[1], e); feed(app::Move, fx, fy); wait(1); } wait(14); feed(app::Up, fx, fy); press = 0; wait(16); }
        end();
        S.color = 0xFFFF8A3D;
        begin("8varinha");
        wait(8); press_(ui::Btn::Lasso); wait(5); press_(ui::Btn::Picked, -1, 7); wait(5);
        { auto b = scr(d0.belly()); glide(b[0], b[1], 12); press = 1; feed(app::Down, fx, fy); wait(2); feed(app::Up, fx, fy); press = 0; wait(16); }
        press_(ui::Btn::Picked, -1, 8, 12); wait(24); end();
        // 9. a biblioteca de pincéis
        S.unpick(); S.tool = app::Tool::Pen; tick(33);
        begin("9pinceis"); wait(6); press_(ui::Btn::Brush); wait(14);
        for (int i = 0; i < 3; ++i) { drag(W * 0.62f, H * 0.72f, W * 0.62f, H * 0.38f, 14); wait(14); }
        wait(10); end(); off();
        // 10. virar: um olho direito que passa a esquerdo
        S.setFrame(11); S.addFrame(); S.onion = false; tick(400); for (int i = 0; i < 12; ++i) tick(33); press_(ui::Btn::Fit); off();
        begin("10virar"); wait(4);
        { const float ex = 1230, ey = 520; const auto arc = [&](float r1, float r2, float a, float b, int n, float dy = 0) { Way w; for (int i = 0; i <= n; ++i) { const float q = a + (b - a) * i / n; w.push_back({ex + r1 * std::cos(q), ey + dy + r2 * std::sin(q)}); } return w; };
          draw(arc(150, 120, PI, 2.12f * PI, 30), kInk, 26, "", 12); draw({{ex + 140, ey - 40}, {ex + 190, ey - 80}, {ex + 215, ey - 125}}, kInk, 20, "", 3); draw({{ex + 95, ey - 92}, {ex + 135, ey - 140}, {ex + 150, ey - 185}}, kInk, 18, "", 3);
          draw(arc(66, 92, -PI * .5f, 1.52f * PI, 40, 8), kInk, 14, "", 10); S.color = 0xFF3B7BFF; auto m = scr({ex, ey + 40}); S.bucketAt(m[0], m[1]); wait(3);
          draw({{ex, ey - 10}, {ex, ey + 26}}, kInk, 44, "", 2); draw({{ex + 24, ey - 38}, {ex + 26, ey - 36}}, 0xFFFFFFFF, 34, "", 2); draw(arc(170, 60, 1.15f * PI, 1.85f * PI, 20, -190), kInk, 20, "", 7); wait(6);
          press_(ui::Btn::Lasso); wait(4); press_(ui::Btn::Picked, -1, 4); wait(8); press_(ui::Btn::Picked, -1, 2); wait(3); press_(ui::Btn::Picked, -1, 3); wait(6); press_(ui::Btn::Picked, -1, 11); wait(12);
          auto a = scr({ex + 60, ey + 60}), b = scr({ex - 480, ey + 28}); drag(a[0], a[1], b[0], b[1], 20); wait(4); glide(W * .8f, H * .93f, 8); wait(22); }
        end(); off();
        // 11. o modo Studio
        S.unpick(); S.undo(); S.setFrame(0); S.tool = app::Tool::Pen; tick(33);
        begin("11studio"); wait(6); press_(ui::Btn::Studio); off(); wait(60); end();
        }
if (only.empty() || only == "u") {
#include "rec_unicas.inc"
        }
#include "rec_mais.inc"
        S.close();
    }
    std::filesystem::remove_all(root);
}
