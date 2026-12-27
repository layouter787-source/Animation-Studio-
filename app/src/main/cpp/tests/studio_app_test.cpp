// Sessão da app: desenhar com traço ao vivo igual ao final, gestos de 2/3 dedos, zoom/pan/rotação, balde, borracha, frames, gravar e reabrir.
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <unistd.h>
#include "studio_app.hpp"
using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

static std::string tmp(const char* n) { return std::string("/tmp/studio_app_") + n + "_" + std::to_string(::getpid()) + ".anp"; }

static int strokesOf(app::Session& s) {
    auto* P = s.project();
    const int64_t d = P->doc.layers[static_cast<size_t>(s.layer())].frames[static_cast<size_t>(s.frame())];
    return static_cast<int>(P->doc.drawings[d].strokes.size());
}
static void px(app::Session& s, int x, int y, uint8_t out[3]) {
    const uint8_t* p = &s.screen()[(static_cast<size_t>(y) * s.viewportW() + x) * 4];
    out[0] = p[0]; out[1] = p[1]; out[2] = p[2];
}
static void draw(app::Session& s, float x0, float y0, float x1, float y1, int64_t& t, int steps = 20, bool lift = true) {
    s.pointer(app::Down, 1, x0, y0, 0.7f, t);
    for (int i = 1; i <= steps; ++i) { t += 8; s.pointer(app::Move, 1, x0 + (x1 - x0) * i / steps, y0 + (y1 - y0) * i / steps, 0.7f, t); s.render(); }
    if (lift) { t += 8; s.pointer(app::Up, 1, x1, y1, 0.7f, t); }
}

int main() {
    const std::string path = tmp("a");
    app::Session s;
    CHECK(s.create(path, 400, 300, 12));
    s.setViewport(500, 400);
    s.render();
    CHECK(s.view().scale > 1.f);  // a folha cabe no ecrã e ocupa-o
    // a folha está em branco no centro e o fundo é a cor de fora nos cantos
    uint8_t c[3];
    px(s, 250, 200, c);
    CHECK(c[0] == 255 && c[1] == 255 && c[2] == 255);
    px(s, 2, 2, c);
    CHECK(c[0] == s.outside[0]);

    // ---- desenhar: traço ao vivo igual ao final longe da ponta ----
    s.tool = app::Tool::Pen;
    s.color = 0xFF000000u;
    s.width = 10.f;
    s.brush = "";
    int64_t t = 1000;
    draw(s, 100, 200, 400, 200, t, 30, false);  // sem levantar
    CHECK(s.strokeActive());
    CHECK(strokesOf(s) == 0);
    px(s, 250, 200, c);
    CHECK(c[0] < 80);  // já se vê a tinta ao vivo
    std::vector<uint8_t> live(s.screen());
    s.pointer(app::Up, 1, 400, 200, 0.7f, t + 8);
    s.render();
    CHECK(!s.strokeActive());
    CHECK(strokesOf(s) == 1);
    CHECK(s.canUndo());
    int diff = 0;
    for (int y = 190; y < 210; ++y)
        for (int x = 130; x < 290; ++x) {  // longe das pontas
            const size_t i = (static_cast<size_t>(y) * 500 + x) * 4;
            { const int d = std::abs(static_cast<int>(live[i]) - static_cast<int>(s.screen()[i])); if (d > diff) { diff = d; std::printf("dif em x=%d y=%d live=%d fin=%d\n", x, y,live[i],s.screen()[i]); } }
        }
    std::printf("diff vivo/final = %d\n", diff);
    CHECK(diff <= 3);

    // ---- desfazer e refazer com toques de 2 e 3 dedos ----
    t += 1000;
    s.pointer(app::Down, 1, 100, 100, 0.5f, t); s.pointer(app::Down, 2, 140, 100, 0.5f, t + 10);
    s.pointer(app::Up, 1, 100, 100, 0.f, t + 60); s.pointer(app::Up, 2, 140, 100, 0.f, t + 70);
    CHECK(strokesOf(s) == 0);
    t += 1000;
    s.pointer(app::Down, 1, 100, 100, 0.5f, t); s.pointer(app::Down, 2, 140, 100, 0.5f, t + 10); s.pointer(app::Down, 3, 180, 100, 0.5f, t + 20);
    s.pointer(app::Up, 1, 100, 100, 0.f, t + 60); s.pointer(app::Up, 2, 140, 100, 0.f, t + 65); s.pointer(app::Up, 3, 180, 100, 0.f, t + 70);
    CHECK(strokesOf(s) == 1);
    s.render();
    px(s, 250, 200, c);
    CHECK(c[0] < 80);

    // ---- o 2.º dedo a pousar a tempo deita fora o traço do 1.º ----
    t += 1000;
    s.pointer(app::Down, 1, 50, 50, 0.5f, t);
    s.pointer(app::Move, 1, 80, 60, 0.5f, t + 8);
    s.pointer(app::Down, 2, 300, 300, 0.5f, t + 20);
    s.pointer(app::Up, 2, 300, 300, 0.f, t + 5000);
    s.pointer(app::Up, 1, 80, 60, 0.f, t + 5010);
    CHECK(strokesOf(s) == 1);

    // ---- zoom, pan e rotação com 2 dedos ----
    const app::ViewState v0 = s.view();
    t += 2000;
    s.pointer(app::Down, 1, 200, 200, 0.5f, t); s.pointer(app::Down, 2, 300, 200, 0.5f, t + 300);  // tarde: navegação
    for (int i = 1; i <= 10; ++i) {
        s.pointer(app::Move, 1, 200 - 4 * i, 200, 0.5f, t + 300 + 10 * i);
        s.pointer(app::Move, 2, 300 + 4 * i, 200, 0.5f, t + 300 + 10 * i);
    }
    s.pointer(app::Up, 2, 340, 200, 0.f, t + 500); s.pointer(app::Up, 1, 160, 200, 0.f, t + 510);
    CHECK(s.view().scale > v0.scale * 1.5f);
    CHECK(strokesOf(s) == 1);
    // o ponto da folha que estava sob o centro dos dedos continua sob ele
    float sx0, sy0, sx1, sy1;
    app::Session::screenToSheet(v0, 250, 200, &sx0, &sy0);
    s.screenToSheet(250, 200, &sx1, &sy1);
    CHECK(std::fabs(sx0 - sx1) < 0.5f && std::fabs(sy0 - sy1) < 0.5f);
    // rodar
    const float a0 = s.view().angle;
    t += 2000;
    s.pointer(app::Down, 1, 200, 200, 0.5f, t); s.pointer(app::Down, 2, 300, 200, 0.5f, t + 300);
    for (int i = 1; i <= 10; ++i) s.pointer(app::Move, 2, 300 - 2 * i, 200 + 9 * i, 0.5f, t + 300 + 10 * i);
    s.pointer(app::Up, 2, 280, 290, 0.f, t + 500); s.pointer(app::Up, 1, 200, 200, 0.f, t + 510);
    CHECK(std::fabs(s.view().angle - a0) > 0.3f);
    s.fitView();
    {  // o encaixe na vertical não dá saltos: rodar devagar muda o ângulo aos poucos, e perto de zero fica direito
        t += 2000;
        s.pointer(app::Down, 1, 200, 200, 0.5f, t); s.pointer(app::Down, 2, 400, 200, 0.5f, t + 300);
        float last = 0.f, jump = 0.f;
        for (int i = 1; i <= 60; ++i) {
            const float a = 0.003f * i;
            s.pointer(app::Move, 2, 200 + 200 * std::cos(a), 200 + 200 * std::sin(a), 0.5f, t + 300 + 10 * i);
            if (i == 5) CHECK(s.view().angle == 0.f);
            jump = std::max(jump, std::fabs(s.view().angle - last));
            last = s.view().angle;
        }
        CHECK(jump < 0.0065f && std::fabs(last - 0.18f) < 0.002f);
        s.pointer(app::Up, 2, 400, 236, 0.f, t + 1000); s.pointer(app::Up, 1, 200, 200, 0.f, t + 1010);
        s.fitView();
    }
    CHECK(s.view().angle == 0.f);
    s.render();

    // ---- balde: um círculo fino e um toque dentro ----
    {
        s.tool = app::Tool::Pen; s.width = 2.f;
        const float cx = 250, cy = 200, r = 60;
        t += 1000;
        s.pointer(app::Down, 1, cx + r, cy, 0.7f, t);
        for (int i = 1; i <= 90; ++i) { const float a = 6.2831853f * i / 90; t += 8; s.pointer(app::Move, 1, cx + r * std::cos(a), cy + r * std::sin(a), 0.7f, t); }
        t += 8; s.pointer(app::Up, 1, cx + r, cy, 0.7f, t);
        CHECK(strokesOf(s) == 2);
        s.tool = app::Tool::Bucket; s.color = 0xFFFF0000u;
        t += 500; s.pointer(app::Down, 1, cx, cy + 30, 0.5f, t); t += 40; s.pointer(app::Up, 1, cx, cy + 30, 0.5f, t);
        CHECK(strokesOf(s) == 3);
        s.render();
        px(s, static_cast<int>(cx), static_cast<int>(cy) + 30, c);
        CHECK(c[0] > 200 && c[1] < 40);
        px(s, 60, 60, c);
        CHECK(c[1] > 200);  // fora do círculo continua branco
        // desfazer o balde
        CHECK(s.undo());
        CHECK(strokesOf(s) == 2);
    }

    // ---- borracha de traço inteiro ----
    s.tool = app::Tool::EraseStroke; s.width = 12.f;
    t += 500; s.pointer(app::Down, 1, 250, 140, 0.5f, t); t += 20; s.pointer(app::Up, 1, 250, 140, 0.5f, t);
    CHECK(strokesOf(s) == 1);
    CHECK(s.undo());
    CHECK(strokesOf(s) == 2);

    // ---- frames independentes por camada ----
    s.tool = app::Tool::Pen; s.color = 0xFF0000FFu; s.width = 8.f;
    CHECK(s.addFrame());
    CHECK(s.frame() == 1 && s.length() == 2);
    CHECK(strokesOf(s) == 0);
    t += 1000;
    draw(s, 100, 100, 200, 120, t, 10);
    CHECK(strokesOf(s) == 1);
    s.setFrame(0);
    s.render();
    CHECK(strokesOf(s) == 2);
    // ---- onion skin: anterior a vermelho, seguinte a verde; só no ecrã e nunca na reprodução ----
    CHECK(s.onion && s.onionBefore == 1 && s.onionAfter == 1);
    s.setFrame(1);
    s.render();
    px(s, 250, 200, c);  // o traço do frame 0
    CHECK(c[0] > 240 && c[1] < 220 && c[1] > 150);
    {
        const std::vector<uint8_t>& sheet = s.sheetPixels();  // o que se exporta não leva onion
        float cx, cy;
        s.screenToSheet(250, 200, &cx, &cy);
        CHECK(sheet[(static_cast<size_t>(cy) * s.sheetW() + static_cast<size_t>(cx)) * 4 + 1] == 255);
    }
    s.onion = false;
    s.render();
    px(s, 250, 200, c);
    CHECK(c[0] == 255 && c[1] == 255 && c[2] == 255);
    s.onion = true;
    s.setFrame(0);
    s.render();
    px(s, 150, 110, c);  // o traço do frame 1
    CHECK(c[1] > c[0] + 30);
    s.play(true, t);
    s.render();
    px(s, 150, 110, c);
    CHECK(c[0] == 255 && c[1] == 255 && c[2] == 255);
    s.play(false, t);
    // frame prolongado: o vizinho é o desenho diferente mais próximo, não o próprio
    s.setFrame(1);
    CHECK(s.holdStep(1) && s.length() == 3);
    s.setFrame(2);
    s.render();
    px(s, 250, 200, c);
    CHECK(c[0] > 240 && c[1] < 220);
    CHECK(s.holdStep(-1) && s.length() == 2);
    s.setFrame(0);
    s.render();

    CHECK(s.addLayer());
    CHECK(s.layerCount() == 3);  // Cenário 1, Camada 1 e a nova
    CHECK(s.length() == 2);  // a camada nova não alonga a animação

    // ---- gravar e reabrir ----
    CHECK(s.save());
    const int before = static_cast<int>(s.project()->doc.drawings.size());
    s.close();
    app::Session r;
    CHECK(r.open(path));
    r.setViewport(500, 400);
    r.render();
    CHECK(r.sheetW() == 400 && r.sheetH() == 300 && r.fps() == 12);
    CHECK(static_cast<int>(r.project()->doc.drawings.size()) == before);
    CHECK(r.length() == 2);
    px(r, 250, 200, c);
    // ---- com a GPU: a sessão não compõe na CPU, só diz o que mudou e qual é o traço em curso ----
    {
        app::Session g;
        const std::string p = tmp("gpu");
        CHECK(g.create(p, 400, 300, 12));
        g.setViewport(500, 400);
        g.render();
        g.setGpu(true);
        CHECK(!g.render().empty());
        CHECK(g.render().empty() && g.screen().empty() && !g.liveItem());
        int64_t tg = 1000;
        g.width = 10.f;
        draw(g, 100, 200, 400, 200, tg, 20, false);
        CHECK(g.liveItem() && g.strokeActive() && strokesOf(g) == 0);
        const uint64_t serial = g.liveSerial();
        g.pointer(app::Move, 1, 420, 230, 0.7f, tg + 8);
        CHECK(!g.render().empty() && g.liveSerial() != serial);
        const uint64_t rev = g.revision();
        g.pointer(app::Up, 1, 420, 230, 0.7f, tg + 16);
        CHECK(!g.liveItem() && strokesOf(g) == 1 && g.revision() != rev);
        const int64_t d = g.liveDrawing();
        const uint32_t again = g.rewriteCount(d);
        CHECK(g.undo() && g.rewriteCount(d) != again && !g.render().empty());  // desfazer obriga a repintar o desenho
        CHECK(g.redo());
        g.setGpu(false);
        CHECK(!g.render().empty() && g.screen().size() == 500u * 400u * 4u);
        uint8_t q[3];
        px(g, 250, 200, q);
        CHECK(q[0] < 80);  // de volta à CPU, o desenho está lá
        g.close();
        std::remove(p.c_str());
    }
    std::remove(path.c_str());
    {  // a caneta natural marca os traços novos; a borracha não; um traço acabado devagar guarda o fim como lento
        const std::string p = tmp("pen");
        app::Session k;
        CHECK(k.create(p, 400, 300, 12));
        k.setViewport(500, 400);
        k.tool = app::Tool::Pen;
        k.brush = "";
        auto last = [&] {
            auto* P = k.project();
            const int64_t d = P->doc.layers[static_cast<size_t>(k.layer())].frames[static_cast<size_t>(k.frame())];
            return P->doc.drawings[d].strokes.back();
        };
        int64_t t = 1000;
        k.pointer(app::Down, 1, 100, 200, 0.7f, t);
        for (int i = 1; i <= 60; ++i) k.pointer(app::Move, 1, 100 + 3.f * i, 200, 0.7f, t += 30);  // 0,1 px/ms
        k.pointer(app::Up, 1, 280, 200, 0.7f, t += 30);
        const pdoc::Stroke s1 = last();
        CHECK(s1.brush == brushspec::kPen && s1.pts.size() > 10);
        // os últimos pontos (o fim da corda) não aparecem todos no mesmo instante
        CHECK(s1.pts.back().t - s1.pts[s1.pts.size() - 4].t > 40.f);
        k.tool = app::Tool::Eraser;
        t += 1000;
        draw(k, 100, 200, 280, 200, t);
        CHECK(last().brush.empty() && last().erase);
        k.close();
        ::unlink(p.c_str());
    }
    {  // desenhar e segurar: o círculo da mão fica certo, arrastar muda-o, levantar grava-o; sem parar nada muda
        const std::string p = tmp("snap");
        app::Session k;
        CHECK(k.create(p, 400, 300, 12));
        k.setViewport(800, 600);
        k.setView(Xform{2.f, 0.f, 0.f, 0.f});
        k.tool = app::Tool::Pen;
        k.brush = "";
        auto strokes = [&]() -> std::vector<pdoc::Stroke>& {
            auto* P = k.project();
            return P->doc.drawings[P->doc.layers[static_cast<size_t>(k.layer())].frames[static_cast<size_t>(k.frame())]].strokes;
        };
        int64_t t = 1000;
        float x = 0, y = 0;
        auto circle = [&] {
            for (int i = 0; i <= 60; ++i) {
                const float a = 6.2f * i / 60;
                x = 400 + 200 * std::cos(a) + 5 * std::sin(i * 0.4f); y = 300 + 190 * std::sin(a);
                k.pointer(i ? app::Move : app::Down, 1, x, y, 0.7f, t += 10);
                k.tick(t);
            }
        };
        auto spread = [&](const pdoc::Stroke& s) {
            float lo = 1e9f, hi = 0;
            for (const auto& q : s.pts) { const float r = std::hypot(q.x - 200.f, q.y - 150.f); lo = std::min(lo, r); hi = std::max(hi, r); }
            return std::pair<float, float>{lo, hi};
        };
        circle();
        k.pointer(app::Up, 1, x, y, 0.7f, t += 10);
        CHECK(strokes().size() == 1);
        k.undo();
        t += 1000;
        circle();
        k.pointer(app::Move, 1, x + 2, y - 1, 0.7f, t += 300);
        k.tick(t);
        CHECK(!k.render().empty());
        k.tick(t += 400);  // parado, sem mais toques do sistema
        CHECK(!k.render().empty());
        k.pointer(app::Up, 1, x + 2, y - 1, 0.7f, t += 10);
        CHECK(strokes().size() == 1);
        const auto [lo, hi] = spread(strokes().back());
        CHECK(hi - lo < 4.f && lo > 92.f && hi < 102.f && strokes().back().taper == 0.f);
        k.undo();
        t += 1000;
        circle();
        k.tick(t += 600);
        for (int i = 1; i <= 20; ++i) k.pointer(app::Move, 1, x + 5.f * i, y, 0.7f, t += 10);
        k.pointer(app::Up, 1, x + 100, y, 0.7f, t += 10);
        CHECK(spread(strokes().back()).first > 130.f);  // cresceu com o dedo
        k.undo();
        t += 1000;
        k.snapShapes = false;
        circle();
        k.tick(t += 2000);
        k.pointer(app::Up, 1, x, y, 0.7f, t += 10);
        CHECK(strokes().back().taper > 0.f);
        k.close();
        ::unlink(p.c_str());
    }
    // camadas: ordenar, duplicar, esconder, opacidade e apagar
    {
        const std::string p = "/tmp/studio_app_layers.studio";
        ::unlink(p.c_str());
        app::Session k;
        CHECK(k.create(p, 200, 100, 12));
        k.setViewport(200, 100);
        k.setView(Xform{});
        k.onion = false; k.stabilizer = 0.f; k.taper = 0.f; k.width = 40.f;
        int64_t t = 1000;
        auto draw = [&](uint32_t color) {
            k.color = color;
            t += 1000;
            k.pointer(app::Down, 1, 40, 50, 1.f, t);
            for (int i = 1; i <= 10; ++i) k.pointer(app::Move, 1, 40 + 12.f * i, 50, 1.f, t += 10);
            k.pointer(app::Up, 1, 160, 50, 1.f, t += 10);
        };
        auto pixel = [&]() { k.render(); const uint8_t* q = &k.screen()[(50 * 200 + 100) * 4]; return std::array<int, 3>{q[0], q[1], q[2]}; };
        auto name = [&](int l) { return k.project()->doc.layers[static_cast<size_t>(l)].name; };
        using A = std::array<int, 3>;
        draw(0xFFFF0000u);
        CHECK(k.addLayer() && name(2) == "Camada 2");
        draw(0xFF0000FFu);
        CHECK((pixel() == A{0, 0, 255}));
        // a azul (ativa) passa para baixo da vermelha: vê-se a vermelha, e continua ativa a azul
        const int64_t blue = k.layerId();
        CHECK(k.moveLayer(2, 1) && k.layerId() == blue && k.layer() == 1 && (pixel() == A{255, 0, 0}));
        CHECK(k.undo() && k.layerId() == blue && k.layer() == 2 && (pixel() == A{0, 0, 255}));
        CHECK(k.redo() && k.layerId() == blue && (pixel() == A{255, 0, 0}) && k.undo());
        CHECK(!k.moveLayer(2, 2) && !k.moveLayer(2, 3) && !k.moveLayer(-1, 0));
        // opacidade: um arrasto inteiro é um só passo; cancelado, volta ao que era
        for (int v = 99; v >= 50; --v) k.previewOpacity(2, v);
        const A half = pixel();
        CHECK(std::abs(half[0] - 127) <= 2 && std::abs(half[2] - 127) <= 2);
        k.endOpacity(false);
        CHECK((pixel() == A{0, 0, 255}));
        for (int v = 99; v >= 50; --v) k.previewOpacity(2, v);
        k.endOpacity(true);
        CHECK(pixel() == half && k.undo() && (pixel() == A{0, 0, 255}) && k.layerCount() == 3);
        // duplicar por cima; vazia por baixo; desfazer volta à de onde veio
        CHECK(k.duplicateLayer(2, false) && k.layer() == 3 && name(3) == "Camada 3" && k.layerId() != blue);
        CHECK(k.undo() && k.layerId() == blue);
        CHECK(k.duplicateLayer(2, true) && k.layer() == 2 && name(2) == "Camada 3" && k.indexOfLayer(blue) == 3);
        draw(0xFF00FF00u);  // pinta por baixo da azul
        CHECK((pixel() == A{0, 0, 255}));
        CHECK(k.undo() && k.undo() && k.layerId() == blue && k.layerCount() == 3);
        // escondida: não se vê nem se desenha às cegas; dois dedos não contam como desenhar
        CHECK(k.showLayer(2, false) && (pixel() == A{255, 0, 0}));
        const auto strokes = [&]() { return k.project()->doc.drawings[k.project()->doc.layers[2].frames[0]].strokes.size(); };
        const size_t before = strokes();
        draw(0xFF00FF00u);
        CHECK(strokes() == before && k.takeRefused() && !k.takeRefused());
        CHECK(!k.bucketAt(100, 50) && k.takeRefused());
        t += 1000;
        k.pointer(app::Down, 1, 40, 50, 1.f, t);
        k.pointer(app::Down, 2, 90, 50, 1.f, t + 10);
        k.pointer(app::Move, 2, 95, 58, 1.f, t + 400);
        k.pointer(app::Up, 1, 40, 50, 1.f, t + 500);
        k.pointer(app::Up, 2, 95, 58, 1.f, t + 510);
        k.setView(Xform{});
        CHECK(!k.takeRefused());
        CHECK(k.showLayer(2, true) && !k.showLayer(2, true));
        // nome, apagar e voltar
        CHECK(k.renameLayer(2, "Cor") && name(2) == "Cor" && !k.renameLayer(2, "") && !k.renameLayer(2, "Cor"));
        CHECK(k.duplicateLayer(2, false) && name(3) == "Cor 2" && k.removeLayer(3) && k.layerId() == blue);
        CHECK(k.removeLayer(2) && k.layer() == 1 && (pixel() == A{255, 0, 0}));
        CHECK(k.undo() && k.layerId() == blue && (pixel() == A{0, 0, 255}));
        CHECK(k.moveLayer(2, 0) && k.duplicateLayer(0, false));
        std::vector<std::string> names;
        for (int l = 0; l < k.layerCount(); ++l) names.push_back(name(l));
        CHECK(k.save());
        k.close();
        CHECK(k.open(p) && k.layerCount() == static_cast<int>(names.size()));
        for (int l = 0; l < k.layerCount(); ++l) CHECK(name(l) == names[static_cast<size_t>(l)]);
        CHECK((pixel() == A{255, 0, 0}));
        while (k.layerCount() > 1) CHECK(k.removeLayer(0));
        CHECK(!k.removeLayer(0) && k.layerCount() == 1);
        k.close();
        ::unlink(p.c_str());
    }
    if (fails) { std::printf("%d falhas\n", fails); return 1; }
    std::printf("studio_app_test OK\n");
    return 0;
}
