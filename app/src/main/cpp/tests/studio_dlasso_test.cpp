#include <cmath>
#include <cstdio>
#include <string>
#include <unistd.h>
#include "studio_dlasso.hpp"
using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

static pdoc::Stroke dot(float x0, float y0, float x1, float y1) {
    pdoc::Stroke s; s.color = 0xFF000000u; s.width = 6.f; s.taper = 0.f;
    for (int i = 0; i <= 20; ++i) s.pts.push_back({x0 + (x1 - x0) * i / 20.f, y0 + (y1 - y0) * i / 20.f, 1.f, i * 8.f});
    return s;
}
static bool black(canvas::Layer& L, int x, int y) { uint8_t p[4]; L.pixel(x, y, p); return p[3] > 200 && p[0] < 60; }
static bool clear(canvas::Layer& L, int x, int y) { uint8_t p[4]; L.pixel(x, y, p); return p[3] == 0; }

int main() {
    const int W = 200, H = 120;
    const std::string path = "/tmp/studio_dlasso_test_" + std::to_string(::getpid()) + ".anp";
    pstore::Project P;
    CHECK(P.create(path));
    dedit::Editor ed(&P);
    ed.addLayer(0, "L", 0);
    const int64_t d = P.doc.layers[0].frames[0];
    ed.addStroke(d, dot(20, 20, 60, 20));     // 0: dentro do laço
    ed.addStroke(d, dot(20, 80, 60, 80));     // 1: fora
    ed.addStroke(d, dot(40, 10, 140, 10));    // 2: só uma ponta dentro (menos de metade)
    ed.clearHistory();

    const float lasso[] = {5, 5, 80, 5, 80, 50, 5, 50};
    CHECK(dlasso::inside(lasso, 4, 20, 20) && !dlasso::inside(lasso, 4, 20, 80));
    const std::vector<size_t> sel = dlasso::select(P, d, lasso, 4);
    CHECK(sel.size() == 1 && sel[0] == 0);
    // um laço que se cruza em oito deixa buraco (par-ímpar)
    const float bow[] = {0, 0, 100, 100, 100, 0, 0, 100};
    CHECK(dlasso::inside(bow, 4, 10, 50) && dlasso::inside(bow, 4, 90, 50) && !dlasso::inside(bow, 4, 50, 10));
    CHECK(dlasso::select(P, d, lasso, 2).empty());  // menos de 3 pontos: nada

    float b[4];
    CHECK(dlasso::bounds(P, d, sel, b));
    CHECK(std::fabs(b[0] - 17.f) < 0.01f && std::fabs(b[2] - 63.f) < 0.01f && std::fabs(b[1] - 17.f) < 0.01f);

    // mover: um só passo, mantém a posição na ordem
    CHECK(dlasso::transform(ed, P, d, sel, dlasso::Xf::translate(100.f, 30.f)));
    CHECK(ed.undoCount() == 1);
    CHECK(P.doc.drawings[d].strokes.size() == 3);
    CHECK(std::fabs(P.doc.drawings[d].strokes[0].pts[0].x - 120.f) < 0.01f && std::fabs(P.doc.drawings[d].strokes[0].pts[0].y - 50.f) < 0.01f);
    {
        canvas::Layer L(W, H);
        dpaint::paintDrawing(P, d, L);
        CHECK(black(L, 140, 50));
        CHECK(clear(L, 40, 20));  // saiu do sítio antigo
    }
    CHECK(ed.undo());
    {
        canvas::Layer L(W, H);
        dpaint::paintDrawing(P, d, L);
        CHECK(black(L, 40, 20) && clear(L, 140, 50));
    }
    CHECK(ed.redo());

    // escalar a 2x à volta do centro: a largura dobra; rodar 90 graus: horizontal passa a vertical
    CHECK(dlasso::transform(ed, P, d, sel, dlasso::Xf::scale(2.f, 2.f, 140.f, 50.f)));
    CHECK(std::fabs(P.doc.drawings[d].strokes[0].width - 12.f) < 0.01f);
    CHECK(dlasso::transform(ed, P, d, sel, dlasso::Xf::rotate(static_cast<float>(M_PI) / 2.f, 140.f, 50.f)));
    {
        const auto& pts = P.doc.drawings[d].strokes[0].pts;
        CHECK(std::fabs(pts.front().x - pts.back().x) < 0.05f && std::fabs(pts.front().y - pts.back().y) > 70.f);
    }
    CHECK(ed.undo());
    CHECK(ed.undo());
    CHECK(std::fabs(P.doc.drawings[d].strokes[0].width - 6.f) < 0.01f);

    // apagar a seleção e desfazer
    CHECK(ed.removeStrokes(d, sel));
    CHECK(P.doc.drawings[d].strokes.size() == 2);
    CHECK(ed.undo());
    CHECK(P.doc.drawings[d].strokes.size() == 3);

    // preencher o interior do laço
    const float tri[] = {100, 70, 180, 70, 140, 110};
    const std::vector<uint8_t> m = dlasso::rasterize(tri, 3, W, H);
    CHECK(m[static_cast<size_t>(80) * W + 140] == 1 && m[static_cast<size_t>(80) * W + 105] == 0 && m[static_cast<size_t>(100) * W + 140] == 1);
    CHECK(dlasso::fillInside(ed, P, d, W, H, tri, 3, 0xFF2288FFu));
    {
        canvas::Layer L(W, H);
        dpaint::paintDrawing(P, d, L);
        uint8_t p[4];
        L.pixel(140, 85, p);
        CHECK(p[3] > 250 && p[2] > 240 && p[0] < 60);
        L.pixel(105, 80, p);
        CHECK(p[3] == 0);
    }
    CHECK(ed.undo());
    CHECK(!dlasso::fillInside(ed, P, d, W, H, tri, 2, 0xFF2288FFu));
    CHECK(!dlasso::fillInside(ed, P, 999, W, H, tri, 3, 0xFF2288FFu));

    // gravar e reabrir: o movimento fica
    CHECK(dlasso::transform(ed, P, d, sel, dlasso::Xf::translate(0.f, 40.f)));
    CHECK(P.commit().ok);
    P.close();
    pstore::Project Q;
    CHECK(Q.open(path));
    CHECK(std::fabs(Q.doc.drawings[Q.doc.layers[0].frames[0]].strokes[0].pts[0].y - 90.f) < 0.01f);
    Q.close();
    std::remove(path.c_str()); std::remove((path + ".info").c_str());
    if (fails) { std::printf("%d falhas\n", fails); return 1; }
    std::printf("studio_dlasso_test OK\n");
    return 0;
}
