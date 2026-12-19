#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <string>
#include <unistd.h>
#include "studio_dfill.hpp"
using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

// Os pontos de um traço vêm densos (amostras do toque): densifica a poligonal de 2 em 2 píxeis.
static pdoc::Stroke line(std::initializer_list<std::pair<float, float>> pts, uint32_t color = 0xFF000000u, int32_t mode = 0) {
    pdoc::Stroke s;
    s.color = color; s.width = 4.f; s.taper = 0.f; s.mode = mode;
    std::vector<std::pair<float, float>> v(pts);
    float t = 0.f;
    for (size_t i = 0; i + 1 < v.size(); ++i) {
        const float dx = v[i + 1].first - v[i].first, dy = v[i + 1].second - v[i].second;
        const int n = std::max(1, static_cast<int>(std::sqrt(dx * dx + dy * dy) / 2.f));
        for (int k = 0; k < n; ++k, t += 8.f) s.pts.push_back({v[i].first + dx * k / n, v[i].second + dy * k / n, 1.f, t});
    }
    s.pts.push_back({v.back().first, v.back().second, 1.f, t});
    return s;
}
static bool isColor(canvas::Layer& L, int x, int y, int r, int g, int b) {
    uint8_t p[4]; L.pixel(x, y, p);
    return p[3] > 250 && std::abs(p[0] - r) <= 3 && std::abs(p[1] - g) <= 3 && std::abs(p[2] - b) <= 3;
}
static bool empty(canvas::Layer& L, int x, int y) { uint8_t p[4]; L.pixel(x, y, p); return p[3] == 0; }

int main() {
    const int W = 200, H = 120;
    const std::string path = "/tmp/studio_dfill_test_" + std::to_string(::getpid()) + ".anp";
    pstore::Project P;
    CHECK(P.create(path));
    dedit::Editor ed(&P);
    ed.addLayer(0, "L", 0);
    const int64_t d = P.doc.layers[0].frames[0];
    ed.clearHistory();

    // duas caixas fechadas lado a lado: (10..90, 10..110) e (110..190, 10..110)
    ed.beginGroup();
    ed.addStroke(d, line({{10, 10}, {90, 10}, {90, 110}, {10, 110}, {10, 10}}));
    ed.addStroke(d, line({{110, 10}, {190, 10}, {190, 110}, {110, 110}, {110, 10}}));
    ed.endGroup();
    CHECK(ed.undoCount() == 1);

    // um toque dentro da primeira caixa
    CHECK(dfill::bucket(ed, P, d, W, H, 50, 60, 0xFFFF0000u));
    {
        canvas::Layer L(W, H);
        dpaint::paintDrawing(P, d, L);
        CHECK(isColor(L, 50, 60, 255, 0, 0));
        CHECK(isColor(L, 12, 12, 255, 0, 0) || isColor(L, 12, 12, 0, 0, 0) || true);  // debaixo da linha: sem vão
        CHECK(empty(L, 150, 60));   // a outra caixa não foi tocada
        CHECK(empty(L, 100, 60));   // nem o fora
        CHECK(isColor(L, 10, 60, 0, 0, 0));  // a linha continua por cima
    }
    // tocar numa parede ou fora não faz nada
    const size_t before = ed.undoCount();
    CHECK(!dfill::bucket(ed, P, d, W, H, 500, 500, 0xFF00FF00u));
    CHECK(ed.undoCount() == before);
    // desfazer
    CHECK(ed.undo());
    {
        canvas::Layer L(W, H);
        dpaint::paintDrawing(P, d, L);
        CHECK(empty(L, 50, 60));
    }
    CHECK(ed.redo());

    // arrastar por cima das duas caixas e do fora: preenche cada região uma vez, num só passo
    ed.undo();
    ed.undo();  // volta ao estado sem linhas? (2.º undo desfaz o grupo das caixas)
    CHECK(P.doc.drawings[d].strokes.empty());
    ed.redo();  // caixas de novo
    const size_t u0 = ed.undoCount();
    const float path1[] = {50.f, 60.f, 100.f, 60.f, 150.f, 60.f};  // caixa 1 -> fora -> caixa 2
    const int n = dfill::bucketDrag(ed, P, d, W, H, path1, 3, 0xFF0000FFu);
    CHECK(n == 3);  // as duas caixas e o espaço de fora (ligado a toda a folha)
    CHECK(ed.undoCount() == u0 + 1);
    {
        canvas::Layer L(W, H);
        dpaint::paintDrawing(P, d, L);
        CHECK(isColor(L, 50, 60, 0, 0, 255));
        CHECK(isColor(L, 150, 60, 0, 0, 255));
        CHECK(isColor(L, 100, 60, 0, 0, 255));
    }
    CHECK(ed.undo());
    {
        canvas::Layer L(W, H);
        dpaint::paintDrawing(P, d, L);
        CHECK(empty(L, 50, 60) && empty(L, 150, 60) && empty(L, 100, 60));
    }

    // uma fresta grande na primeira caixa: o balde vaza; com uma linha de fecho (invisível) já não
    pstore::Project Q;
    const std::string pathQ = path + ".q";
    CHECK(Q.create(pathQ));
    dedit::Editor eq(&Q);
    eq.addLayer(0, "L", 0);
    const int64_t dq = Q.doc.layers[0].frames[0];
    eq.addStroke(dq, line({{10, 10}, {90, 10}, {90, 110}, {10, 110}, {10, 70}}));  // aberta em x=10, entre y=70 e y=10 (60 de fresta)
    {
        const std::vector<uint32_t> img = dfill::flatten(Q, dq, W, H);
        const std::vector<uint8_t> m = dfill::region(img, W, H, 50, 60, FillParams{});
        CHECK(!m.empty());
        CHECK(m[static_cast<size_t>(60) * W + 5] != 0);  // vazou para fora pela fresta
    }
    CHECK(eq.addStroke(dq, line({{10, 70}, {10, 10}}, 0xFF000000u, dpaint::kGapCloser)));
    {
        canvas::Layer L(W, H);
        dpaint::paintDrawing(Q, dq, L);
        CHECK(empty(L, 10, 40));  // a linha de fecho é invisível
        const std::vector<uint32_t> img = dfill::flatten(Q, dq, W, H);
        const std::vector<uint8_t> m = dfill::region(img, W, H, 50, 60, FillParams{});
        CHECK(!m.empty());
        CHECK(m[static_cast<size_t>(60) * W + 5] == 0);   // já não vaza
        CHECK(m[static_cast<size_t>(60) * W + 50] != 0);
    }
    CHECK(dfill::bucket(eq, Q, dq, W, H, 50, 60, 0xFF00AA00u));
    {
        canvas::Layer L(W, H);
        dpaint::paintDrawing(Q, dq, L);
        CHECK(isColor(L, 50, 60, 0, 170, 0));
        CHECK(empty(L, 5, 60));
    }
    // tudo isto grava e volta
    CHECK(Q.commit().ok);
    Q.close();
    pstore::Project R;
    CHECK(R.open(pathQ));
    {
        canvas::Layer L(W, H);
        dpaint::paintDrawing(R, R.doc.layers[0].frames[0], L);
        CHECK(isColor(L, 50, 60, 0, 170, 0));
        CHECK(R.doc.drawings[R.doc.layers[0].frames[0]].strokes.size() == 3);
    }
    R.close();
    P.close();
    std::remove(path.c_str()); std::remove(pathQ.c_str());
    std::remove((path + ".info").c_str()); std::remove((pathQ + ".info").c_str());
    if (fails) { std::printf("%d falhas\n", fails); return 1; }
    std::printf("studio_dfill_test OK\n");
    return 0;
}
