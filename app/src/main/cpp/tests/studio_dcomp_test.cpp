// Testes da composição de documento (studio_dcomp.hpp): camadas independentes com "depois do fim", cache, retângulo sujo.
#include <cstdio>
#include <cstdlib>
#include <map>

#include "studio_dcomp.hpp"

using namespace studio;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHOU %s:%d: %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static const int W = 256, H = 192;

struct Fake {
    // desenho -> (retângulo, cor)
    struct Spec { canvas::Rect box; uint8_t rgb[3]; };
    std::map<int64_t, Spec> specs;
    int calls = 0;
    void add(int64_t id, int x0, int y0, int x1, int y1, uint8_t r, uint8_t g, uint8_t b) { specs[id] = Spec{{x0, y0, x1, y1}, {r, g, b}}; }
    dcomp::Painter painter() {
        return [this](int64_t id, canvas::Layer& L) {
            ++calls;
            auto it = specs.find(id);
            if (it == specs.end()) return false;
            const auto& s = it->second;
            const int w = s.box.x1 - s.box.x0, h = s.box.y1 - s.box.y0;
            std::vector<uint8_t> cov(static_cast<size_t>(w) * h, 255);
            L.blendCoverage(s.box.x0, s.box.y0, w, h, cov.data(), s.rgb, 1.f, canvas::Layer::OVER);
            return true;
        };
    }
};

static pdoc::Layer layer(int64_t id, std::vector<int64_t> frames, pdoc::Tail tail, int opacity = 100, bool visible = true) {
    pdoc::Layer l;
    l.id = id; l.frames = std::move(frames); l.tail = tail; l.opacity = opacity; l.visible = visible;
    return l;
}

static void px(const dcomp::Compositor& c, int x, int y, int out[3]) {
    const uint8_t* p = c.pixels().data() + (static_cast<size_t>(y) * c.width() + x) * 4;
    out[0] = p[0]; out[1] = p[1]; out[2] = p[2];
}
static bool is(const dcomp::Compositor& c, int x, int y, int r, int g, int b) {
    int p[3];
    px(c, x, y, p);
    return std::abs(p[0] - r) <= 1 && std::abs(p[1] - g) <= 1 && std::abs(p[2] - b) <= 1;
}

int main() {
    // --- camadas independentes e "depois do fim" ---
    {
        Fake f;
        f.add(1, 0, 0, 64, 64, 255, 0, 0);  f.add(2, 0, 0, 64, 64, 0, 255, 0);
        f.add(3, 0, 0, 64, 64, 0, 0, 255);  f.add(4, 0, 0, 64, 64, 255, 255, 0);
        f.add(10, 128, 128, 192, 192, 0, 0, 0);
        pdoc::Doc d;
        d.layers.push_back(layer(100, {10}, pdoc::TailHold));                   // fundo de 1 frame que segura
        d.layers.push_back(layer(101, {1, 2, 3, 4}, pdoc::TailEmpty));          // 4 frames, depois some
        CHECK(d.length() == 4);
        dcomp::Compositor c(W, H);
        c.compose(d, 0, f.painter());
        CHECK(is(c, 10, 10, 255, 0, 0));
        CHECK(is(c, 150, 150, 0, 0, 0));                                        // o fundo está no frame 0
        CHECK(is(c, 250, 10, 255, 255, 255));                                   // fora de tudo: branco
        c.compose(d, 3, f.painter());
        CHECK(is(c, 10, 10, 255, 255, 0));
        CHECK(is(c, 150, 150, 0, 0, 0));                                        // o fundo continua (segura)
        c.compose(d, 4, f.painter());                                           // depois do fim da camada 101
        CHECK(is(c, 10, 10, 255, 255, 255));
        CHECK(is(c, 150, 150, 0, 0, 0));
        d.layers[1].tail = pdoc::TailLoop;
        c.invalidateAll();
        c.compose(d, 5, f.painter());                                           // 5 % 4 = 1 -> desenho 2 (verde)
        CHECK(is(c, 10, 10, 0, 255, 0));
        d.layers[1].tail = pdoc::TailHold;
        c.invalidateAll();
        c.compose(d, 9, f.painter());
        CHECK(is(c, 10, 10, 255, 255, 0));
        CHECK(f.calls == 4);                                                    // só se pinta o que se mostrou, uma vez cada (1, 4, 2 e 10)
    }
    // --- só se refaz o que mudou ---
    {
        Fake f;
        f.add(1, 0, 0, 64, 64, 255, 0, 0);  f.add(2, 64, 0, 128, 64, 0, 255, 0);
        f.add(10, 128, 128, 192, 192, 0, 0, 0);
        pdoc::Doc d;
        d.layers.push_back(layer(100, {10}, pdoc::TailHold));
        d.layers.push_back(layer(101, {1, 2}, pdoc::TailEmpty));
        dcomp::Compositor c(W, H);
        canvas::Rect r = c.compose(d, 0, f.painter());
        CHECK(r.x0 == 0 && r.y0 == 0 && r.x1 == W && r.y1 == H);               // primeira vez: tudo
        r = c.compose(d, 0, f.painter());
        CHECK(r.empty());                                                       // nada mudou
        r = c.compose(d, 1, f.painter());                                       // só a camada de cima muda
        CHECK(!r.empty() && r.x0 == 0 && r.y0 == 0 && r.x1 == 128 && r.y1 == 64);
        CHECK(is(c, 10, 10, 255, 255, 255) && is(c, 70, 10, 0, 255, 0) && is(c, 150, 150, 0, 0, 0));
        // editar um desenho: refaz só a zona dele
        f.add(2, 64, 0, 128, 128, 0, 0, 255);
        c.invalidateDrawing(2);
        r = c.compose(d, 1, f.painter());
        CHECK(r.x0 == 64 && r.y0 == 0 && r.x1 == 128 && r.y1 == 128);
        CHECK(is(c, 70, 100, 0, 0, 255));
        // opacidade da camada: 50% de vermelho sobre branco
        d.layers[1].frames = {1, 2};
        d.layers[1].opacity = 50;
        c.compose(d, 0, f.painter());
        CHECK(is(c, 10, 10, 255, 128, 128));
        // camada escondida
        d.layers[1].visible = false;
        c.compose(d, 0, f.painter());
        CHECK(is(c, 10, 10, 255, 255, 255));
        // cor de fundo
        c.background[0] = 0; c.background[1] = 0; c.background[2] = 0;
        r = c.compose(d, 0, f.painter());
        CHECK(r.x1 == W && r.y1 == H && is(c, 250, 10, 0, 0, 0));
        // camada nova: refaz tudo
        d.layers.push_back(layer(102, {10}, pdoc::TailHold));
        r = c.compose(d, 0, f.painter());
        CHECK(r.x1 == W && r.y1 == H);
    }
    // --- orçamento da cache ---
    {
        Fake f;
        for (int i = 1; i <= 6; ++i) f.add(i, 0, 0, 64, 64, 10 * i, 0, 0);
        pdoc::Doc d;
        d.layers.push_back(layer(100, {1, 2, 3, 4, 5, 6}, pdoc::TailEmpty));
        dcomp::Compositor c(W, H, sizeof(canvas::Tile) * 2);                    // cabem dois desenhos de 1 tile
        for (int t = 0; t < 6; ++t) c.compose(d, t, f.painter());
        CHECK(f.calls == 6);
        CHECK(c.cache.count() <= 3);                                            // o que está no ecrã nunca sai; o resto sim
        CHECK(c.cache.bytes() <= sizeof(canvas::Tile) * 3);
        c.compose(d, 0, f.painter());                                           // o 1 já saiu: pinta-se outra vez
        CHECK(f.calls == 7);
        CHECK(is(c, 10, 10, 10, 0, 0));
    }
    // --- desenho que não existe ---
    {
        Fake f;
        pdoc::Doc d;
        d.layers.push_back(layer(100, {99}, pdoc::TailHold));
        dcomp::Compositor c(W, H);
        c.compose(d, 0, f.painter());
        CHECK(is(c, 10, 10, 255, 255, 255));
    }
    if (failures) { std::printf("studio_dcomp_test: %d falhas\n", failures); return 1; }
    std::printf("studio_dcomp_test OK\n");
    return 0;
}
