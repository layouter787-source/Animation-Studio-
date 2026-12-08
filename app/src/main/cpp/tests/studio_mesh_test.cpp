#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdio>
#include "../studio_mesh.hpp"
using namespace studio::mesh;

static std::vector<uint8_t> disc(int w, int h, float cx, float cy, float r) {
    std::vector<uint8_t> a(static_cast<size_t>(w) * h, 0);
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) if (std::hypot(x - cx, y - cy) <= r) a[static_cast<size_t>(y) * w + x] = 255;
    return a;
}
static float area(const Mesh& m) {
    float s = 0;
    for (const Tri& t : m.tris) s += std::fabs(cross(m.rest[t.a], m.rest[t.b], m.rest[t.c])) / 2;
    return s;
}

int main() {
    // Generate Mesh: disco r=40, cobertura ~ área do disco; espaçamento maior = menos pontos
    auto a = disc(120, 120, 60, 60, 40);
    Mesh fine, coarse;
    const int nf = fine.fromMask(a.data(), 120, 120, 6.f), nc = coarse.fromMask(a.data(), 120, 120, 16.f);
    assert(nf > nc && nc >= 4);
    const float disk = 3.14159f * 40 * 40;
    std::printf("pontos fino=%d grosso=%d, área fino=%.0f / disco %.0f\n", nf, nc, area(fine), disk);
    assert(area(fine) > disk * 0.85f && area(fine) < disk * 1.05f);
    assert(!fine.tris.empty());
    // nenhum triângulo fora do desenho
    for (const Tri& t : fine.tris) {
        const float cx = (fine.rest[t.a].x + fine.rest[t.b].x + fine.rest[t.c].x) / 3, cy = (fine.rest[t.a].y + fine.rest[t.b].y + fine.rest[t.c].y) / 3;
        assert(std::hypot(cx - 60, cy - 60) < 41.f);
    }
    // Draw Mesh: quadrado 100x100 à mão
    Mesh sq;
    const int ns = sq.fromOutline({{10, 10}, {110, 10}, {110, 110}, {10, 110}}, 20.f);
    assert(ns > 16 && area(sq) > 9500.f && area(sq) < 10100.f);
    // espaçamento absurdo/entradas inválidas não rebentam
    Mesh bad; assert(bad.fromOutline({{0, 0}, {1, 1}}, 10) == 0 && bad.fromMask(nullptr, 0, 0, 10) == 0 && bad.fromMask(a.data(), 120, 120, 0.5f) == 0);
    // Smudge: só mexe nos pontos do círculo, com queda suave
    Mesh s = sq;
    const int moved = s.smudge(60, 60, 30, 1.f, 10, 0);
    assert(moved > 0 && moved < static_cast<int>(s.cur.size()));
    int far = 0;
    for (size_t i = 0; i < s.cur.size(); ++i) { const bool near = std::hypot(s.rest[i].x - 60, s.rest[i].y - 60) < 30; if (!near) { assert(s.cur[i].x == s.rest[i].x); ++far; } }
    assert(far > 0);
    float maxd = 0; for (size_t i = 0; i < s.cur.size(); ++i) maxd = std::max(maxd, s.cur[i].x - s.rest[i].x);
    assert(maxd > 5.f && maxd <= 10.f);
    s.reset(); assert(s.cur[0].x == s.rest[0].x);
    // Cut: corta uma tira; área diminui e o segmento fora da malha não corta nada
    Mesh c = sq;
    const size_t before = c.tris.size();
    assert(c.cut(60, 0, 60, 120) > 0 && c.tris.size() < before);
    assert(sq.cut(300, 300, 400, 400) == 0);
    // Warp: deslocar todos os pontos 10 px move a imagem 10 px
    const int W = 130, H = 130;
    std::vector<uint32_t> src(static_cast<size_t>(W) * H, 0), dst(src.size());
    for (int y = 10; y < 110; ++y) for (int x = 10; x < 110; ++x) src[static_cast<size_t>(y) * W + x] = 0xFFFF0000u;
    src[static_cast<size_t>(125) * W + 60] = 0xFF0000FFu;   // fora da malha: tem de ficar
    Mesh w = sq;
    w.smudge(60, 60, 500, 1.f, 10, 0);   // raio enorme: quase tudo se move
    for (auto& p : w.cur) p.x = w.rest[&p - &w.cur[0]].x + 10;  // translação exata
    w.warp(src.data(), W, H, dst.data());
    assert(dst[static_cast<size_t>(50) * W + 80] == 0xFFFF0000u);   // interior
    assert(dst[static_cast<size_t>(50) * W + 5] == 0u);             // à esquerda ficou vazio
    assert(dst[static_cast<size_t>(50) * W + 125] == 0u);           // além do deslocamento
    assert(dst[static_cast<size_t>(125) * W + 60] == 0xFF0000FFu);  // o que está fora da malha não desaparece
    // keyframes de malha interpolados
    LayerMesh lm; lm.mesh = sq;
    assert(lm.setKey(0));
    lm.mesh.smudge(60, 60, 500, 1.f, 20, 0);
    assert(lm.setKey(10));
    lm.poseAt(5);
    const float x5 = lm.mesh.cur[0].x - lm.mesh.rest[0].x;
    lm.poseAt(0); const float x0 = lm.mesh.cur[0].x - lm.mesh.rest[0].x;
    lm.poseAt(10); const float x10 = lm.mesh.cur[0].x - lm.mesh.rest[0].x;
    assert(std::fabs(x0) < 1e-3f && x10 > 10.f && std::fabs(x5 - x10 / 2) < 1e-3f);
    int fa, fb; assert(lm.span(&fa, &fb) && fa == 0 && fb == 10);
    // persistência
    const std::string t = lm.toText();
    LayerMesh r; assert(r.fromText(t) && r.toText() == t);
    LayerMesh x; assert(!x.fromText("lixo") && !x.fromText("MSH1\nV 1\n0 0\nT 1\n0 5 7\n") && x.mesh.empty());
    // desempenho: malha fina de 400x400 (UI usa spacing ~8-20)
    auto big = disc(400, 400, 200, 200, 180);
    Mesh bm;
    const auto t0 = std::chrono::steady_clock::now();
    const int nb = bm.fromMask(big.data(), 400, 400, 14.f);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::printf("generate 400x400 spacing 14: %d pontos, %.1f ms\n", nb, ms);
    assert(nb > 100);
    const auto t1 = std::chrono::steady_clock::now();
    for (int i = 0; i < 200; ++i) bm.smudge(200, 200, 60, .5f, 1, 0);
    const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t1).count() / 200;
    std::printf("smudge: %.1f us por toque\n", us);
    assert(us < 500.0);
    std::puts("mesh ok");
}
