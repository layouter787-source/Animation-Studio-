// Pintura em paralelo (faixas de tiles pela equipa de threads): dá exatamente os mesmos píxeis que pintar traço a traço numa só
// thread, e todos os desenhos entram na cache.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <unistd.h>
#include "studio_dedit.hpp"
#include "studio_dpaint.hpp"
using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

static pdoc::Stroke wave(int seed, const char* brush, float w) {
    pdoc::Stroke s; s.color = 0xFF204080u; s.width = w; s.taper = 0.5f; s.brush = brush;
    const float x0 = 20.f + (seed * 37) % 200, y0 = 30.f + (seed * 53) % 200;
    for (int i = 0; i < 60; ++i) s.pts.push_back({x0 + i * 3.f, y0 + std::sin(i * 0.3f + seed) * 20.f, 0.3f + 0.7f * std::fabs(std::sin(i * 0.1f)), i * 8.f});
    return s;
}

/** O traço a traço numa só thread: a referência que a pintura em faixas tem de igualar. */
static void serial(canvas::Layer& L, const std::vector<dpaint::Item>& items, const Xform* X) {
    bool anyFill = false;
    for (const auto& it : items) if (!it.isImage && render::isFill(it.el)) anyFill = true;
    if (!anyFill) { for (const auto& it : items) dpaint::paintItem(L, it, X); return; }
    canvas::Layer fills(L.width(), L.height()), ink(L.width(), L.height());
    for (const auto& it : items) if (!it.isImage && (render::isFill(it.el) || render::isErase(it.el))) dpaint::paintItem(fills, it, X);
    for (const auto& it : items) if (it.isImage || !render::isFill(it.el)) dpaint::paintItem(ink, it, X);
    L.compositeOver(fills);
    L.compositeOver(ink);
}

static long differences(const canvas::Layer& a, const canvas::Layer& b) {
    long n = 0;
    for (int y = 0; y < a.height(); ++y)
        for (int x = 0; x < a.width(); ++x) {
            uint8_t p[4], q[4];
            a.pixel(x, y, p);
            b.pixel(x, y, q);
            if (std::memcmp(p, q, 4) != 0) ++n;
        }
    return n;
}

/** Tudo o que um desenho pode ter (pincéis lisos e com textura, borrachas, balde, imagem), com e sem zoom e rotação. */
static void bandsMatchSerial() {
    const int W = 520, H = 400;
    const char* brushes[] = {"", "pencil_hb", "charcoal_comp", "marker", "ink_sumi", "flat", "eraser_texture", ""};
    std::vector<dpaint::Item> items;
    for (int i = 0; i < 130; ++i) {
        pdoc::Stroke s = wave(i, brushes[i % 8], 5.f + (i % 6) * 5.f);
        if (i % 17 == 16) { s.erase = true; s.brush = ""; }
        if (i % 11 == 10) s.color = 0x80C03050u;
        dpaint::Item it;
        if (dpaint::inkItem(s, true, &it)) items.push_back(std::move(it));
    }
    CHECK(items.size() > 100);
    std::vector<dpaint::Item> mixed = items;
    dpaint::Item fill;
    fill.el.kind = render::Element::FILL;
    fill.el.fill.x = 60; fill.el.fill.y = 50; fill.el.fill.w = 500; fill.el.fill.h = 420; fill.el.fill.unit = 0.5f;
    for (int y = 0; y < 420; ++y) { fill.el.fill.runs.push_back(y % 90); fill.el.fill.runs.push_back(500 - y % 90); }
    fill.el.rgb[0] = 20; fill.el.rgb[1] = 180; fill.el.rgb[2] = 90; fill.el.alpha = 0.8f;
    mixed.insert(mixed.begin() + 40, fill);
    dpaint::Item pic;
    pic.isImage = true;
    pic.img.w = 64; pic.img.h = 48;
    pic.img.rgba.resize(64 * 48 * 4);
    for (size_t i = 0; i < pic.img.rgba.size(); ++i) pic.img.rgba[i] = static_cast<uint8_t>((i * 7) % 251);
    pic.m.a = 3.f; pic.m.d = 3.5f; pic.m.b = 0.4f; pic.m.tx = 90.f; pic.m.ty = 110.f;
    mixed.insert(mixed.begin() + 80, pic);

    const float views[][4] = {{1.f, 0.f, 0.f, 0.f}, {2.3f, 0.f, -211.3f, -90.7f}, {0.4f, 0.f, 90.5f, 70.25f}, {1.7f, 0.6f, 120.f, -90.f}};
    for (const auto* set : {&items, &mixed}) {
        for (const auto& v : views) {
            Xform X;
            X.scale = v[0]; X.angle = v[1]; X.ox = v[2]; X.oy = v[3];
            canvas::Layer a(W, H), b(W, H);
            serial(a, *set, &X);
            dpaint::paintLoaded(b, *set, &X);
            CHECK(a.tileCount() > 0);
            CHECK(differences(a, b) == 0);
        }
        canvas::Layer a(W, H), b(W, H);  // à resolução da folha (miniaturas, exportação)
        serial(a, *set, nullptr);
        dpaint::paintLoaded(b, *set);
        CHECK(differences(a, b) == 0);
    }
}

/** A equipa de threads faz cada fatia exatamente uma vez, muitas vezes seguidas e com pedidos de dentro de um trabalho. */
static void poolRunsEveryPiece() {
    pool::Pool team(3);
    for (int round = 0; round < 300; ++round) {
        std::vector<int> hits(97, 0), inner(97, 0);
        team.run(hits.size(), [&](size_t i) {
            ++hits[i];
            team.run(3, [&](size_t) { ++inner[i]; });
        });
        for (size_t i = 0; i < hits.size(); ++i) { CHECK(hits[i] == 1); CHECK(inner[i] == 3); }
        if (fails) return;
    }
}

int main() {
    bandsMatchSerial();
    poolRunsEveryPiece();
    const int W = 420, H = 320;
    const std::string path = "/tmp/studio_dthreads_test_" + std::to_string(::getpid()) + ".anp";
    pstore::Project P;
    CHECK(P.create(path));
    dedit::Editor ed(&P);
    const char* brushes[] = {"", "pencil_hb", "charcoal_comp", "marker", "ink_sumi", "flat", "eraser_texture", ""};
    for (int i = 0; i < 8; ++i) {
        ed.addLayer(i, "L" + std::to_string(i), 0);
        for (int k = 0; k < 3; ++k) ed.addStroke(P.doc.layers[static_cast<size_t>(i)].frames[0], wave(i * 5 + k, brushes[(i + k) % 8], 8.f + 3.f * k));
    }
    dpaint::DocRenderer seq(&P, W, H), par(&P, W, H);
    seq.compositor().threads = 1;
    par.compositor().threads = 4;
    seq.render(0);
    par.render(0);
    CHECK(seq.pixels().size() == par.pixels().size());
    CHECK(std::memcmp(seq.pixels().data(), par.pixels().data(), seq.pixels().size()) == 0);
    CHECK(par.compositor().cache.painted() == 8);
    CHECK(par.compositor().cache.count() == 8);
    // segunda composição: tudo em cache, nada repintado
    par.compositor().invalidateAll();
    par.render(0);
    CHECK(par.compositor().cache.painted() == 8);
    CHECK(std::memcmp(seq.pixels().data(), par.pixels().data(), seq.pixels().size()) == 0);
    std::remove(path.c_str());
    if (fails) { std::printf("%d falhas\n", fails); return 1; }
    std::printf("studio_dthreads_test OK\n");
    return 0;
}
