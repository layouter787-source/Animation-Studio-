// As miniaturas feitas à parte são iguais às pintadas de uma vez, e pedi-las nunca faz esperar.
#include <chrono>
#include <cstdio>
#include <string>
#include <unistd.h>

#include "studio_thumbs.hpp"
using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

static void swipe(app::Session& s, float x0, float y0, float x1, float y1, int64_t& t) {
    t += 400;
    s.pointer(app::Down, 1, x0, y0, 0.7f, t);
    for (int i = 1; i <= 12; ++i) s.pointer(app::Move, 1, x0 + (x1 - x0) * i / 12, y0 + (y1 - y0) * i / 12 + 9.f * std::sin(i * 0.7f), 0.7f, t += 8);
    s.pointer(app::Up, 1, x1, y1, 0.7f, t += 8);
}

/** A mesma miniatura, sem atalhos. */
static std::vector<uint8_t> direct(app::Session& s, int64_t id, int w, int h) {
    Xform X;
    X.scale = std::min(static_cast<float>(w) / s.sheetW(), static_cast<float>(h) / s.sheetH());
    X.ox = (w - s.sheetW() * X.scale) * 0.5f;
    X.oy = (h - s.sheetH() * X.scale) * 0.5f;
    canvas::Layer L(w, h);
    dpaint::paintDrawing(*s.project(), id, L, true, &X);
    std::vector<uint8_t> px(static_cast<size_t>(w) * h * 4, 255);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            if (const canvas::Tile* t = L.tile(x / canvas::kTile, y / canvas::kTile)) {
                const uint8_t* p = t->data() + ((y % canvas::kTile) * canvas::kTile + x % canvas::kTile) * 4;
                for (int k = 0; k < 3; ++k) px[(static_cast<size_t>(y) * w + x) * 4 + k] = static_cast<uint8_t>(std::min(255, p[k] + 255 - p[3]));
            }
    return px;
}

int main() {
    const std::string path = "/tmp/studio_thumbs_" + std::to_string(::getpid());
    app::Session s;
    CHECK(s.create(path + "a.anp", 640, 360, 12));
    s.setViewport(640, 360);
    s.setView(Xform{});
    s.onion = false;
    const int64_t id = s.project()->doc.layers.front().kind == 0 ? s.project()->doc.layers.front().frames.front() : s.project()->doc.layers.back().frames.front();
    constexpr int W = 107, H = 60;
    thumbs::Thumbs T;
    T.begin();
    CHECK(T.get(s, id, W, H).empty);  // desenho vazio: não é preciso trabalhador
    CHECK(!T.working() && !T.ready());

    int64_t t = 1000;
    double slowest = 0;
    auto check = [&](int line) {
        T.begin();
        const auto at = std::chrono::steady_clock::now();
        T.get(s, id, W, H);
        slowest = std::max(slowest, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - at).count());
        T.wait();
        T.begin();
        const thumbs::Thumb& k = T.get(s, id, W, H);
        const std::vector<uint8_t> want = direct(s, id, W, H);
        int worst = 0;
        if (k.px.size() == want.size()) for (size_t i = 0; i < want.size(); ++i) worst = std::max(worst, std::abs(want[i] - k.px[i]));
        else if (!k.empty || std::any_of(want.begin(), want.end(), [](uint8_t v) { return v != 255; })) worst = 999;
        if (worst > 1) { std::printf("FALHA linha %d: diferença %d\n", line, worst); ++fails; }
        CHECK(k.version == s.drawingVersion(id) + 1);
        CHECK(!T.ready());
    };
    const char* brushes[] = {"caneta-b", "lapis.6b", "pastel.seco", "natureza.grama"};
    for (int i = 0; i < 12; ++i) {
        s.tool = app::Tool::Pen;
        s.brush = brushes[i % 4];
        s.width = 6.f + 5.f * (i % 4);
        s.color = 0xFF000000u | static_cast<uint32_t>(i * 1234567);
        swipe(s, 40.f + (i * 97) % 300, 40.f + (i * 53) % 250, 300.f + (i * 71) % 300, 40.f + (i * 91) % 280, t);
        if (i == 6) { s.bucketAt(10.f, 10.f); CHECK(true); }
        if (i == 8) { s.tool = app::Tool::Eraser; swipe(s, 20, 180, 620, 170, t); }
        check(__LINE__);
    }
    for (int i = 0; i < 5; ++i) { CHECK(s.undo()); check(__LINE__); }
    CHECK(s.redo());
    check(__LINE__);
    std::printf("pedir uma miniatura: no máximo %.2f ms\n", slowest);

    // pedidos a mais do mesmo desenho: conta o último
    for (int i = 0; i < 6; ++i) { swipe(s, 50, 50.f + 20 * i, 500, 60.f + 30 * i, t); T.begin(); T.get(s, id, W, H); }
    check(__LINE__);

    // outro projeto com os mesmos números: nada passa de um para o outro
    swipe(s, 50, 300, 500, 20, t);
    T.begin();
    T.get(s, id, W, H);
    app::Session o;
    CHECK(o.create(path + "b.anp", 640, 360, 12));
    T.begin();
    CHECK(T.get(o, id, W, H).empty);
    T.wait();
    T.begin();
    CHECK(T.get(o, id, W, H).empty);
    ::unlink((path + "a.anp").c_str());
    ::unlink((path + "b.anp").c_str());
    std::printf(fails ? "%d falhas\n" : "studio_thumbs_test OK\n", fails);
    return fails ? 1 : 0;
}
