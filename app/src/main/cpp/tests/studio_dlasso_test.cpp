#include <algorithm>
#include <memory>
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

using Pixels = std::vector<uint8_t>;
struct Sheet {
    pstore::Project P;
    std::unique_ptr<dedit::Editor> ed;
    std::string path;
    int64_t d = -1;
    int w, h;
    Sheet(const char* name, int W, int H) : path("/tmp/studio_dlasso_" + std::string(name) + "_" + std::to_string(::getpid()) + ".anp"), w(W), h(H) {
        CHECK(P.create(path));
        ed = std::make_unique<dedit::Editor>(&P);
        ed->addLayer(0, "L", 0);
        ed->clearHistory();
        d = P.doc.layers[0].frames[0];
    }
    ~Sheet() { P.close(); std::remove(path.c_str()); std::remove((path + ".info").c_str()); }
    std::vector<pdoc::Stroke>& strokes() { return P.doc.drawings[d].strokes; }
    Pixels shot(int64_t id = -1) {
        canvas::Layer L(w, h);
        dpaint::paintDrawing(P, id < 0 ? d : id, L);
        Pixels o(static_cast<size_t>(w) * h * 4);
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) L.pixel(x, y, &o[(static_cast<size_t>(y) * w + x) * 4]);
        return o;
    }
};
static int worst(const Pixels& a, const Pixels& b) {
    int m = 0;
    for (size_t i = 0; i < a.size(); ++i) m = std::max(m, std::abs(a[i] - b[i]));
    return m;
}
/** A imagem de [a] deslocada de (dx, dy) píxeis inteiros. */
static Pixels shifted(const Pixels& a, int w, int h, int dx, int dy) {
    Pixels o(a.size(), 0);
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        const int sx = x - dx, sy = y - dy;
        if (sx >= 0 && sy >= 0 && sx < w && sy < h) std::copy_n(&a[(static_cast<size_t>(sy) * w + sx) * 4], 4, &o[(static_cast<size_t>(y) * w + x) * 4]);
    }
    return o;
}
/** Tudo o que se vê no desenho. */
static dlasso::Picked everything(Sheet& s) {
    dlasso::Picked p;
    for (size_t i = 0; i < s.strokes().size(); ++i) if (dlasso::pickable(s.strokes()[i])) p.seen.push_back(i);
    return p;
}

/** Mexer muitas vezes e voltar ao princípio: a mesma imagem. É a promessa do laço. */
static void quality() {
    for (const char* brush : {"", "pencil_hb", "oil", "airbrush", "lapis.6b", "aquarela.redondo", "natureza.grama", "luz.fogo", "ceu.nuvens", "ceu.lua-real"}) {
        Sheet s("q", 320, 240);
        pdoc::Stroke line = dot(60, 90, 200, 120);
        line.brush = brush; line.width = 30.f; line.color = 0xE0305090u;
        s.ed->addStroke(s.d, line);
        const Pixels before = s.shot();
        const size_t bytes = pdoc::encodeDrawing(s.P.doc.drawings[s.d]).size();
        dlasso::Picked p = everything(s);
        // sessenta mexidas seguidas, com os mesmos números do dedo (nunca certinhos)
        std::vector<Xform> did;
        for (int i = 0; i < 60; ++i) {
            const float a = 0.37f * static_cast<float>(i % 7) - 0.9f, k = i % 2 ? 1.31f : 0.77f;
            Xform m = Xform::around(120.3f + i, 90.7f, k, a, i % 9 == 0);
            m.ox += 3.3f * static_cast<float>(i % 5); m.oy -= 1.7f * static_cast<float>(i % 3);
            did.push_back(m);
            CHECK(dlasso::transform(*s.ed, s.P, s.d, &p, m));
        }
        for (size_t i = did.size(); i-- > 0;) CHECK(dlasso::transform(*s.ed, s.P, s.d, &p, did[i].inverse()));
        const int back = worst(before, s.shot());
        if (back > 3) std::printf("%-18s depois de 120 mexidas: pior %d\n", brush, back);
        {
            const Xform& q = s.strokes()[0].place;
            float ex, ey;
            q.apply(200.f, 120.f, &ex, &ey);
            CHECK(std::hypot(ex - 200.f, ey - 120.f) < 0.02f);
        }
        CHECK(back <= 6);
        CHECK(pdoc::encodeDrawing(s.P.doc.drawings[s.d]).size() <= bytes + 40);  // e o ficheiro não cresce
        // desfazer tudo devolve exatamente o mesmo
        while (s.ed->undoCount() > 1) CHECK(s.ed->undo());
        CHECK(worst(before, s.shot()) == 0);
        // andar um número inteiro de píxeis: a mesma imagem ao lado, com a textura agarrada ao traço
        p = everything(s);
        CHECK(dlasso::transform(*s.ed, s.P, s.d, &p, Xform::shift(37.f, 21.f)));
        const int slid = worst(shifted(before, s.w, s.h, 37, 21), s.shot());
        if (slid > 3) std::printf("%-18s deslocado: pior %d\n", brush, slid);
        CHECK(slid <= 6);
        // aumentar com o laço é tão nítido como o zoom: a mesma conta, píxel a píxel
        CHECK(s.ed->undo());
        const Xform twice{2.f, 0.4f, -60.f, -110.f};
        canvas::Layer zoom(s.w, s.h);
        dpaint::paintDrawing(s.P, s.d, zoom, true, &twice);
        p = everything(s);
        CHECK(dlasso::transform(*s.ed, s.P, s.d, &p, twice));
        const Pixels big = s.shot();
        int off = 0;
        for (int y = 0; y < s.h; ++y) for (int x = 0; x < s.w; ++x) {
            uint8_t q[4];
            zoom.pixel(x, y, q);
            for (int c = 0; c < 4; ++c) off = std::max(off, std::abs(q[c] - big[(static_cast<size_t>(y) * s.w + x) * 4 + static_cast<size_t>(c)]));
        }
        CHECK(off == 0);
    }
    {  // a tinta do balde também: borda nítida depois de muitas voltas
        Sheet s("f", 240, 200);
        const float tri[6] = {60, 40, 150, 60, 90, 140};
        CHECK(dlasso::fillInside(*s.ed, s.P, s.d, s.w, s.h, tri, 3, 0xFF2288FFu));
        dlasso::Picked p = everything(s);
        CHECK(dlasso::transform(*s.ed, s.P, s.d, &p, Xform::shift(0.25f, 0.25f)));
        const Pixels before = s.shot();
        for (int i = 0; i < 50; ++i) CHECK(dlasso::transform(*s.ed, s.P, s.d, &p, Xform::around(100.f, 80.f, i % 2 ? 1.25f : 0.8f, 0.7f)));
        CHECK(dlasso::transform(*s.ed, s.P, s.d, &p, Xform::around(100.f, 80.f, 1.f, -35.f)));
        CHECK(worst(before, s.shot()) <= 3);
        // aumentada 3 vezes: entre a tinta cheia e o papel só há uma borda de um a dois píxeis
        CHECK(dlasso::transform(*s.ed, s.P, s.d, &p, Xform::around(100.f, 80.f, 3.f, 0.f)));
        const Pixels big = s.shot();
        int soft = 0, run = 0;
        for (int x = 0; x < s.w; ++x) {
            const uint8_t a = big[(static_cast<size_t>(80) * s.w + x) * 4 + 3];
            run = a > 0 && a < 255 ? run + 1 : 0;
            soft = std::max(soft, run);
        }
        CHECK(soft <= 2);
    }
}

/** O que a borracha apagou continua apagado, viaja com o desenho e não corta mais nada. */
static void erasers() {
    Sheet s("e", 300, 200);
    s.ed->addStroke(s.d, dot(20, 50, 120, 50));   // 0: a linha
    s.ed->addStroke(s.d, dot(20, 90, 120, 90));   // 1: outra, que não se escolhe
    pdoc::Stroke rub = dot(70, 40, 70, 100);      // 2: apaga um bocado das duas
    rub.erase = true; rub.width = 20.f;
    s.ed->addStroke(s.d, rub);
    s.ed->addStroke(s.d, dot(20, 130, 120, 130)); // 3: por cima da borracha
    const Pixels before = s.shot();
    auto alpha = [&](const Pixels& p, int x, int y) { return p[(static_cast<size_t>(y) * s.w + x) * 4 + 3]; };
    CHECK(alpha(before, 40, 50) == 255 && alpha(before, 70, 50) == 0 && alpha(before, 70, 90) == 0);
    dlasso::Picked p{{0}, {}};
    const size_t steps = s.ed->undoCount();
    CHECK(dlasso::lift(*s.ed, s.P, s.d, &p));
    CHECK(worst(before, s.shot()) <= 1);  // só por se pegar nela, nada muda
    CHECK(s.ed->undo());
    CHECK(worst(before, s.shot()) == 0);
    p = {{0}, {}};
    CHECK(dlasso::transform(*s.ed, s.P, s.d, &p, Xform::shift(30.f, 0.f)));
    CHECK(s.ed->undoCount() == steps + 1);
    CHECK(p.seen.size() == 1 && p.all.size() == 2);
    Pixels now = s.shot();
    CHECK(alpha(now, 100, 50) == 0 && alpha(now, 70, 50) == 255 && alpha(now, 140, 50) == 255);  // o buraco andou com a linha, e a borracha antiga já não a corta
    CHECK(alpha(now, 70, 90) == 0 && alpha(now, 40, 90) == 255);  // a outra ficou como estava
    // por cima da linha 3: o buraco não a corta
    CHECK(dlasso::transform(*s.ed, s.P, s.d, &p, Xform::shift(-20.f, 80.f)));
    now = s.shot();
    CHECK(alpha(now, 80, 130) == 255);
    // gravar e reabrir dá o mesmo
    CHECK(s.P.commit().ok);
    {
        pstore::Project Q;
        CHECK(Q.open(s.path));
        canvas::Layer L(s.w, s.h);
        dpaint::paintDrawing(Q, Q.doc.layers[0].frames[0], L);
        int off = 0;
        for (int y = 0; y < s.h; ++y) for (int x = 0; x < s.w; ++x) { uint8_t q[4]; L.pixel(x, y, q); off = std::max(off, std::abs(q[3] - alpha(now, x, y))); }
        CHECK(off == 0);
    }
    // uma borracha nova apaga o que foi mexido, como tudo o resto; e outra mexida leva também esse buraco
    pdoc::Stroke again = dot(50, 120, 50, 140);
    again.erase = true; again.width = 10.f;
    s.ed->addStroke(s.d, again);
    CHECK(alpha(s.shot(), 50, 130) == 0);
    CHECK(dlasso::transform(*s.ed, s.P, s.d, &p, Xform::shift(0.f, -100.f)));
    now = s.shot();
    CHECK(alpha(now, 50, 30) == 0 && alpha(now, 80, 30) == 0 && alpha(now, 40, 30) == 255);
    // cópia num frame com desenho: não estraga o que lá está, e o buraco vai
    const int64_t other = s.ed->insertFrame(0, 1);
    s.ed->addStroke(other, dot(20, 30, 220, 30));
    const dlasso::Loose clip = dlasso::loosen(s.P, s.d, p, 1);
    dlasso::Picked c;
    CHECK(dlasso::paste(*s.ed, s.P, other, clip, Xform{}, &c));
    now = s.shot(other);
    CHECK(alpha(now, 50, 30) == 255 && alpha(now, 80, 30) == 255);
    CHECK(dlasso::transform(*s.ed, s.P, other, &c, Xform::shift(0.f, 60.f)));
    now = s.shot(other);
    CHECK(alpha(now, 50, 90) == 0 && alpha(now, 80, 90) == 0 && alpha(now, 40, 90) == 255 && alpha(now, 50, 30) == 255);
    // apagar o que se escolheu leva as borrachas do conjunto
    CHECK(dlasso::erase(*s.ed, s.P, other, c));
    CHECK(s.P.doc.drawings[other].strokes.size() == 1);
    CHECK(s.ed->undo());
    // debaixo do dedo
    CHECK(dlasso::selectAt(s.P, s.d, 40, 90, 6.f).size() == 1 && dlasso::selectAt(s.P, s.d, 250, 180, 6.f).empty());
    // desistir a meio: como se nada fosse
    const Pixels was = s.shot();
    const size_t n = s.ed->undoCount();
    s.ed->addStroke(s.d, rub);
    s.ed->undo();
    CHECK(s.ed->canRedo());
    s.ed->beginGroup();
    dlasso::Picked q{dlasso::selectAt(s.P, s.d, 40, 90, 6.f), {}};
    CHECK(dlasso::lift(*s.ed, s.P, s.d, &q));
    s.ed->cancelGroup();
    CHECK(s.ed->undoCount() == n && s.ed->canRedo() && worst(was, s.shot()) == 0);
}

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
    dlasso::Box box;
    const std::vector<size_t> sel = dlasso::select(P, d, lasso, 4, {}, dlasso::Join::New, /*whole=*/true, &box).seen;
    CHECK(sel.size() == 1 && sel[0] == 0);
    // um risco que se cruza em oito apanha as duas partes
    const float bow[] = {0, 0, 100, 100, 100, 0, 0, 100};
    CHECK(dlasso::inside(bow, 4, 10, 50) && dlasso::inside(bow, 4, 90, 50) && !dlasso::inside(bow, 4, 50, 10));
    CHECK(dlasso::select(P, d, lasso, 2).seen.empty());  // menos de 3 pontos: nada
    {   // um risco todo direito, com os pontos à mesma distância, não tem lado nenhum: não pode ficar às voltas
        for (const auto& [dx, dy] : {std::pair{29.f, 0.f}, {0.f, 15.f}, {7.f, 15.f}, {0.f, 0.f}}) for (int n = 3; n <= 17; ++n) {
            std::vector<float> line;
            for (int k = 0; k < n; ++k) { line.push_back(10.f + dx * static_cast<float>(k)); line.push_back(20.f + dy * static_cast<float>(k)); }
            for (const bool whole : {false, true}) dlasso::select(P, d, line.data(), static_cast<size_t>(n), {}, dlasso::Join::New, whole, nullptr, true);
        }
    }

    CHECK(std::fabs(box.x0 - 17.f) < 0.01f && std::fabs(box.x1 - 63.f) < 0.01f && std::fabs(box.y0 - 17.f) < 0.01f);

    // mover: um só passo, mantém a posição na ordem, e o original não muda
    dlasso::Picked pick{sel, {}, {}};
    CHECK(dlasso::transform(ed, P, d, &pick, Xform::shift(100.f, 30.f)));
    CHECK(ed.undoCount() == 1 && pick.seen == sel && pick.all == sel);
    CHECK(P.doc.drawings[d].strokes.size() == 3);
    CHECK(P.doc.drawings[d].strokes[0].pts[0].x == 20.f && std::fabs(pdoc::pointsOf(P.doc.drawings[d].strokes[0])[0].x - 120.f) < 0.01f);
    {
        canvas::Layer L(W, H);
        dpaint::paintDrawing(P, d, L);
        CHECK(black(L, 140, 50));
        CHECK(clear(L, 40, 20));  // saiu do sítio antigo
    }
    const uint64_t moved = ed.state();
    CHECK(ed.undo());
    CHECK(ed.state() != moved);
    {
        canvas::Layer L(W, H);
        dpaint::paintDrawing(P, d, L);
        CHECK(black(L, 40, 20) && clear(L, 140, 50));
    }
    CHECK(ed.redo());
    CHECK(ed.state() == moved);

    // escalar a 2x à volta do centro: a largura dobra; rodar 90 graus: horizontal passa a vertical
    CHECK(dlasso::transform(ed, P, d, &pick, Xform::around(140.f, 50.f, 2.f, 0.f)));
    CHECK(std::fabs(pdoc::widthOf(P.doc.drawings[d].strokes[0]) - 12.f) < 0.01f);
    CHECK(dlasso::transform(ed, P, d, &pick, Xform::around(140.f, 50.f, 1.f, static_cast<float>(M_PI) / 2.f)));
    {
        const auto pts = pdoc::pointsOf(P.doc.drawings[d].strokes[0]);
        CHECK(std::fabs(pts.front().x - pts.back().x) < 0.05f && std::fabs(pts.front().y - pts.back().y) > 70.f);
    }
    CHECK(ed.undo());
    CHECK(ed.undo());
    CHECK(std::fabs(pdoc::widthOf(P.doc.drawings[d].strokes[0]) - 6.f) < 0.01f);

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

    quality();
    erasers();

    // gravar e reabrir: o movimento fica
    pick = {sel, {}, {}};
    CHECK(dlasso::transform(ed, P, d, &pick, Xform::shift(0.f, 40.f)));
    CHECK(P.commit().ok);
    P.close();
    pstore::Project Q;
    CHECK(Q.open(path));
    CHECK(std::fabs(pdoc::pointsOf(Q.doc.drawings[Q.doc.layers[0].frames[0]].strokes[0])[0].y - 90.f) < 0.01f);
    Q.close();
    std::remove(path.c_str()); std::remove((path + ".info").c_str());
    if (fails) { std::printf("%d falhas\n", fails); return 1; }
    std::printf("studio_dlasso_test OK\n");
    return 0;
}
