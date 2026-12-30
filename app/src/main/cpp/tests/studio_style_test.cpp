// O aspeto das camadas: as fórmulas, a máscara de corte, os quadradinhos, o brilho, a transparência bloqueada; gravar, desfazer e o painel.
#include <cstdio>
#include <fstream>

#include "studio_cover.hpp"
#include "studio_ui.hpp"

using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static void line(app::Session& S, float x0, float y0, float x1, float y1, int64_t& t) {
    t += 1000;
    S.pointer(app::Down, 1, x0, y0, 1.f, t);
    for (int i = 1; i <= 20; ++i) S.pointer(app::Move, 1, x0 + (x1 - x0) * static_cast<float>(i) / 20.f, y0 + (y1 - y0) * static_cast<float>(i) / 20.f, 1.f, t += 16);
    S.pointer(app::Up, 1, x1, y1, 1.f, t += 16);
}
struct Rgb { int r, g, b; bool operator==(const Rgb& o) const { return std::abs(r - o.r) <= 2 && std::abs(g - o.g) <= 2 && std::abs(b - o.b) <= 2; } };
static cover::Picture look(app::Session& S) { return cover::paint(cover::sceneAt(S, S.frame(), Xform{}, 480, 320)); }
static Rgb at(const cover::Picture& p, int x, int y) { const uint8_t* c = &p.rgba[(static_cast<size_t>(y) * static_cast<size_t>(p.w) + static_cast<size_t>(x)) * 4]; return {c[0], c[1], c[2]}; }

int main(int argc, char** argv) {
    // 1. fórmulas
    const float want[style::kModes] = {0.8f, 0.4f, 0.32f, 0.25f, 0.8f, 1.f, 0.64f, 0.f, 0.76f, 0.4f, 0.56f, 0.88f, 1.f, 0.f};
    for (int m = 0; m < style::kModes; ++m) if (m != style::SoftLight) CHECK(std::fabs(style::blend(m, 0.4f, 0.8f) - want[m]) < 1e-4f);
    CHECK(std::fabs(style::blend(style::SoftLight, 0.4f, 0.8f) - (0.4f + 0.6f * (std::sqrt(0.4f) - 0.4f))) < 1e-4f);
    for (int m = 0; m < style::kModes; ++m) for (float b = 0.f; b <= 1.f; b += 0.125f) for (float s = 0.f; s <= 1.f; s += 0.125f) { const float v = style::blend(m, b, s); CHECK(v >= -1e-5f && v <= 1.00001f); }
    {
        const float s[4] = {0.2f, 0.1f, 0.f, 0.5f};
        float none[4] = {0, 0, 0, 0};
        style::over(none, s, style::Multiply, false);  // sobre nada, fica ela
        CHECK(std::fabs(none[0] - 0.2f) < 1e-6f && std::fabs(none[3] - 0.5f) < 1e-6f);
        float in[4] = {0, 0, 0, 0};
        style::over(in, s, 0, true);  // presa a nada, não se vê
        CHECK(in[3] == 0.f && in[0] == 0.f);
    }

    const std::string file = "/tmp/style_test_" + std::to_string(::getpid()) + ".studio";
    app::Session S;
    S.setViewport(480, 320);
    CHECK(S.create(file, 480, 320, 12, {{"name", "a"}}));
    S.setView({});
    if (S.layerCount() > 1) S.setLayer(S.layerCount() - 1);

    int64_t t = 1000;
    // o ecrã tem a medida da folha: um para um
    S.brush = "caneta-b"; S.width = 60; S.taper = 0; S.color = 0xFFFF8000u;
    line(S, 60, 160, 300, 160, t);
    CHECK(S.addLayer());
    S.color = 0xFF4080FFu;
    line(S, 200, 60, 200, 260, t);
    const int top = S.layer(), low = top - 1;
    const auto& layers = S.document().layers;
    const std::vector<uint8_t> plain = pdoc::encodeLayer(layers[static_cast<size_t>(top)]);
    cover::Picture p = look(S);
    CHECK((at(p, 200, 160) == Rgb{64, 128, 255}) && (at(p, 200, 80) == Rgb{64, 128, 255}));
    // 2. multiplicar: onde se cruzam muda, sozinha fica igual
    style::Style y;
    y.mode = style::Multiply;
    S.styleLayer(top, y);
    p = look(S);
    CHECK((at(p, 200, 160) == Rgb{64, 64, 0}) && (at(p, 200, 80) == Rgb{64, 128, 255}) && (at(p, 100, 160) == Rgb{255, 128, 0}));
    CHECK(S.undo() && layers[static_cast<size_t>(top)].style.plain() && S.redo() && layers[static_cast<size_t>(top)].style.mode == style::Multiply);
    // 3. máscara de corte
    y = {}; y.clip = true;
    S.styleLayer(top, y);
    p = look(S);
    CHECK((at(p, 200, 160) == Rgb{64, 128, 255}) && (at(p, 200, 80) == Rgb{255, 255, 255}));
    // o contorno da máscara não deixa um fio da cor de baixo: na borda há só papel e azul
    for (int k = 120; k < 140; ++k) { const Rgb c = at(p, 200, k); CHECK(c.b >= 253); }
    S.showLayer(low, false);
    CHECK((at(look(S), 200, 160) == Rgb{255, 255, 255}));  // a de baixo escondida leva-a com ela
    S.showLayer(low, true);
    {
        S.styleLayer(low, y);
        CHECK((at(look(S), 100, 160) == Rgb{255, 128, 0}));  // a primeira não tem a que se prender
        S.styleLayer(low, {});
    }
    // 4. quadradinhos: cada um de uma só cor, alinhados com a folha
    y = {}; y.pixel = 16;
    S.styleLayer(top, y);
    p = look(S);
    int mixed = 0;
    for (int cy = 0; cy < 20; ++cy) for (int cx = 0; cx < 30; ++cx) { const Rgb c = at(p, cx * 16 + 8, cy * 16 + 8); for (int j = 1; j < 15; ++j) for (int i = 1; i < 15; ++i) if (cx * 16 + i > 160 && cx * 16 + i < 240 && cy != 7 && cy != 8 && cy != 9 && cy != 10 && cy != 11 && cy != 12 && !(at(p, cx * 16 + i, cy * 16 + j) == c)) ++mixed; }
    CHECK(mixed == 0);
    // 5. brilho: à volta, a cair com a distância, e nada por cima da tinta
    y = {}; y.glow = true; y.size = 20; y.color = 0xFFFF0000u; y.alpha = 100;
    S.styleLayer(top, y);
    p = look(S);
    const int d1 = at(p, 235, 80).g, d2 = at(p, 245, 80).g, d3 = at(p, 290, 80).g;
    CHECK(d1 < d2 && d2 < d3 && d3 == 255 && (at(p, 200, 80) == Rgb{64, 128, 255}));
    y.solid = 90; S.styleLayer(top, y);
    CHECK(at(look(S), 235, 80).g < d1);
    // 6. Bloquear Alpha: pinta-se só onde há tinta, e a borracha não apaga
    y = {}; y.lock = true;
    S.styleLayer(top, y);
    CHECK(S.alphaLocked());
    S.color = 0xFF00C040u;
    line(S, 60, 80, 400, 80, t);
    p = look(S);
    CHECK((at(p, 200, 80) == Rgb{0, 192, 64}) && (at(p, 100, 80) == Rgb{255, 255, 255}));
    S.tool = app::Tool::Eraser; S.eraserWidth = 40;
    const std::vector<uint8_t> kept = p.rgba;
    line(S, 60, 200, 400, 200, t);
    CHECK(look(S).rgba == kept && S.takeRefused() && S.refusal().find("Alpha") != std::string::npos);
    y.lock = false;
    S.styleLayer(top, y);
    line(S, 60, 200, 400, 200, t);
    CHECK((at(look(S), 200, 200) == Rgb{255, 255, 255}));
    S.tool = app::Tool::Pen;
    // 7. grava-se; numa camada normal o registo não muda
    CHECK(S.undo() && S.undo() && S.undo());
    S.styleLayer(top, {});
    { pdoc::Layer l = layers[static_cast<size_t>(top)]; CHECK(pdoc::encodeLayer(l) == plain); }
    y = {}; y.mode = style::Exclusion; y.clip = true; y.lock = true; y.pixel = 7; y.glow = true; y.size = 51; y.solid = 3; y.alpha = 44; y.color = 0xFF102030u;
    S.styleLayer(top, y);
    S.duplicateLayer(top, false);
    CHECK(layers[static_cast<size_t>(top) + 1].style == y);
    CHECK(S.save());
    S.close();
    CHECK(S.open(file) && S.document().layers[static_cast<size_t>(top)].style == y);
    {   // um registo estragado não faz nada de estranho
        pdoc::Layer l; l.style.mode = 99; l.style.pixel = -4; l.style.size = 1 << 30;
        pdoc::Layer m;
        CHECK(pdoc::decodeLayer(pdoc::encodeLayer(l), &m) && m.style.mode == 0 && m.style.pixel == 1 && m.style.size == style::kMostGlow);
    }

    // 8. o painel
    ui::Ui U;
    U.density = 2.f;
    if (argc > 1) U.loadFont(argv[1]);
    S.setViewport(1640, 720);
    U.layout(1640, 720);
    U.enter(S);
    std::vector<uint8_t> px(1640 * 720 * 4);
    const auto shot = [&](const char* name) {
        std::fill(px.begin(), px.end(), 90); U.draw(px.data(), 1640 * 4, S);
        if (argc > 2) { std::ofstream f(std::string(argv[2]) + "/" + name + ".ppm", std::ios::binary); f << "P6 1640 720 255\n"; for (size_t i = 0; i < px.size(); i += 4) f.write(reinterpret_cast<const char*>(&px[i]), 3); }
    };
    const auto tap = [&](ui::Btn b, int layer = -1, int frame = -1, float at = 0.5f) {
        const ui::Box z = U.boxOf(S, b, layer, frame);
        if (z.w <= 0) return false;
        t += 800;
        const float x = z.x + z.w * at, v = z.y + z.h * 0.5f;
        U.touch(S, app::Down, 0, x, v, t); U.touch(S, app::Up, 0, x, v, t += 30);
        U.tick(S, t);
        return true;
    };
    S.setLayer(top);
    S.styleLayer(top, {});
    const auto& now = [&]() -> const style::Style& { return S.document().layers[static_cast<size_t>(S.layer())].style; };
    CHECK(tap(ui::Btn::Layer, S.layer()) && U.popup() == ui::Popup::LayerProps);
    shot("camada");
    CHECK(tap(ui::Btn::Item, -1, 6) && U.popup() == ui::Popup::LayerStyle);
    shot("efeitos");
    CHECK(tap(ui::Btn::StyleRow, -1, 0) && U.popup() == ui::Popup::LayerMode);
    shot("modos");
    CHECK(tap(ui::Btn::StyleMode, -1, style::Overlay) && now().mode == style::Overlay && U.popup() == ui::Popup::LayerStyle);
    CHECK(tap(ui::Btn::StyleRow, -1, 1) && now().lock && tap(ui::Btn::StyleRow, -1, 2) && now().clip && tap(ui::Btn::StyleRow, -1, 4) && now().glow);
    CHECK(tap(ui::Btn::Slider, 20, -1, 0.6f) && now().pixel > 10 && tap(ui::Btn::Slider, 21, -1, 0.05f) && now().size == 1 && tap(ui::Btn::Slider, 23, -1, 0.97f) && now().alpha == 100);
    CHECK(tap(ui::Btn::Slider, 22, -1, 0.5f) && now().solid == 50);
    CHECK(S.undo() && now().solid == 20);  // arrastar é um passo só
    // a cor: escolhe-se no painel das cores e a do pincel não muda
    S.color = 0xFF123456u;
    const uint32_t was = now().color;
    CHECK(tap(ui::Btn::StyleRow, -1, 5) && U.popup() == ui::Popup::Colors && S.color == was);
    S.color = 0xFF00FF00u;
    t += 500;
    U.touch(S, app::Down, 0, 5, 300, t); U.touch(S, app::Up, 0, 5, 300, t += 30);
    CHECK(now().color == 0xFF00FF00u && S.color == 0xFF123456u && U.popup() == ui::Popup::LayerStyle);
    shot("efeitos_brilho");
    // com balde: a tinta "só dentro" pega no balde e nas linhas, a "por trás" fica atrás dos dois; e o traço largado é igual ao que se viu
    {
        app::Session B;
        const std::string other = file + "b";
        B.setViewport(480, 320);
        CHECK(B.create(other, 480, 320, 12, {{"name", "b"}}));
        B.setView({});
        if (B.layerCount() > 1) B.setLayer(B.layerCount() - 1);
        B.brush = "caneta-b"; B.taper = 0; B.smoothing = 0; B.width = 12; B.color = 0xFF000000u;
        line(B, 100, 60, 380, 60, t); line(B, 380, 60, 380, 260, t); line(B, 380, 260, 100, 260, t); line(B, 100, 260, 100, 60, t);
        B.color = 0xFF20C080u;
        CHECK(B.bucketAt(240, 160));
        B.width = 30;
        const auto drag = [&](float y, int mode, uint32_t color) {  // devolve o que se via antes de largar
            B.drawMode = mode; B.color = color;
            B.pointer(app::Down, 1, 20, y, 1.f, t += 1000);
            for (int i = 1; i <= 20; ++i) B.pointer(app::Move, 1, 20.f + 22.f * static_cast<float>(i), y, 1.f, t += 16);
            B.render();
            const auto& px = B.screen();
            cover::Picture was;
            was.w = 480; was.h = 320; was.rgba.assign(px.begin(), px.end());
            B.pointer(app::Up, 1, 460, y, 1.f, t += 16);
            B.render();
            return was;
        };
        const auto screen = [&] { cover::Picture q; q.w = 480; q.h = 320; q.rgba.assign(B.screen().begin(), B.screen().end()); return q; };
        cover::Picture was = drag(120, 1, 0xFFFF0000u), now = screen();
        CHECK((at(was, 240, 120) == Rgb{255, 0, 0}) && (at(now, 240, 120) == Rgb{255, 0, 0}) && (at(now, 100, 120) == Rgb{255, 0, 0}) && (at(now, 40, 120) == at(was, 40, 120)));
        CHECK((at(look(B), 240, 120) == Rgb{255, 0, 0}));
        was = drag(180, 2, 0xFF0000FFu); now = screen();
        CHECK((at(was, 240, 180) == Rgb{32, 192, 128}) && (at(now, 240, 180) == Rgb{32, 192, 128}) && (at(now, 40, 180) == Rgb{0, 0, 255}));
        int worst = 0;  // sem a ponta, que assenta ao largar
        for (size_t i = 0; i < was.rgba.size(); ++i) if (i / 4 % 480 < 430) worst = std::max(worst, std::abs(int(was.rgba[i]) - int(now.rgba[i])));
        CHECK(worst <= 2);
        // meio transparente: pinta-se uma vez, não duas
        was = drag(220, 1, 0x80FF0000u); now = screen();
        CHECK(at(was, 240, 220) == at(now, 240, 220));
        std::remove(other.c_str());
    }
    std::remove(file.c_str());
    if (!fails) std::printf("studio_style_test OK\n");
    return fails ? 1 : 0;
}
