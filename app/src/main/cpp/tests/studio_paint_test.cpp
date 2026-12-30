// Pintar muito: todos os pincéis, do mais fino ao maior, riscos curtos e muito compridos, camadas e camadas de tinta na mesma folha, balde e borracha por cima.
// O risco tem de acompanhar o dedo mesmo com a folha cheia, desfazer é logo, e tudo se grava e volta a abrir igual.
// Sem nada é a volta curta, para correr sempre. TUDO=1: todos os pincéis em cinco tamanhos, riscos de 12000 pontos e 1500 traços na mesma folha
// (meia hora). <pincel> [tamanho] mede só esse.
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>

#include "studio_app.hpp"
#include "studio_library.hpp"

using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)
template <class F> static double took(F f) {
    const auto a = std::chrono::steady_clock::now();
    f();
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count();
}
static long memory() {
    long kb = 0; char line[200];
    if (std::FILE* f = std::fopen("/proc/self/status", "r")) { while (std::fgets(line, sizeof line, f)) std::sscanf(line, "VmRSS: %ld", &kb); std::fclose(f); }
    return kb / 1024;
}

struct Times { double move = 0, all = 0, up = 0; int n = 0; };
static int64_t t = 1000;
/** Um risco às voltas pela folha, com [n] pontos; o ecrã pinta-se a cada quatro, como no telemóvel a 60 imagens com o dedo a 240. */
static Times scribble(app::Session& S, std::mt19937& r, int n, float wide = 1.f) {
    Times q;
    const float cx = 400.f + static_cast<float>(r() % 800), cy = 200.f + static_cast<float>(r() % 300), a = static_cast<float>(r() % 628) * 0.01f;
    const auto at = [&](int i, float* x, float* y) {
        const float u = static_cast<float>(i) * 0.045f;
        *x = cx + wide * 330.f * std::sin(u + a) * std::cos(u * 0.37f); *y = cy + wide * 170.f * std::sin(u * 1.3f + a);
    };
    float x, y;
    at(0, &x, &y);
    S.pointer(app::Down, 1, x, y, 0.5f, t += 400);
    for (int i = 1; i < n; ++i) {
        at(i, &x, &y);
        S.pointer(app::Move, 1, x, y, 0.5f + 0.4f * std::sin(static_cast<float>(i) * 0.1f), t += 4);
        if (i % 4 == 0) { const double d = took([&] { S.tick(t); S.render(); }); q.move = std::max(q.move, d); q.all += d; ++q.n; }
    }
    q.up = took([&] { S.pointer(app::Up, 1, x, y, 0.5f, t += 4); S.render(); });
    return q;
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const std::string path = "/tmp/studio_paint_test_" + std::to_string(::getpid()) + ".studio";
    const auto clean = [&] { for (const char* e : {"", ".bak", ".info", ".copia", ".compact", ".novo"}) std::remove((path + e).c_str()); };
    clean();
    app::Session S;
    S.setViewport(1640, 720);
    CHECK(S.create(path, 1920, 1080, 12));
    std::mt19937 r(7);
    const bool all = std::getenv("TUDO");
    const int only = argc > 1 ? std::atoi(argv[1]) : -1;

    // 1. cada pincel, em vários tamanhos
    struct Slow { double ms; std::string what; };
    std::vector<Slow> slow;
    double worst = 0;
    for (int b = 0; b < library::kCount; ++b) {
        if (only >= 0 ? b != only : !all && b % 6 != 0) continue;
        const library::Brush& B = library::kBrushes[b];
        const bool er = B.preset.kind == 1;
        S.tool = er ? app::Tool::Eraser : app::Tool::Pen;
        (er ? S.eraserBrush : S.brush) = B.preset.id;
        for (const float size : {0.3f, 2.f, 12.f, 45.f, 100.f}) {
            if (argc > 2 && std::fabs(std::atof(argv[2]) - size) > 0.01) continue;
            (er ? S.eraserWidth : S.width) = size;
            S.color = 0xFF000000u | (r() & 0xFFFFFFu);
            if (!all && only < 0 && size != 2.f && size != 100.f) continue;
            const Times q = scribble(S, r, all || only >= 0 ? 240 : 60);
            const double mean = q.all / q.n;
            if (all || only >= 0) std::printf("%3d %-28s %5.1f: %.1f ms por imagem, a pior %.1f, largar %.1f\n", b, B.name, size, mean, q.move, q.up);
            slow.push_back({mean, std::string(B.name) + " " + std::to_string(size)});
            worst = std::max(worst, q.move);
        }
        if (only < 0) { S.addFrame(); }
    }
    std::sort(slow.begin(), slow.end(), [](const Slow& a, const Slow& b) { return a.ms > b.ms; });
    for (size_t i = 0; i < slow.size() && i < 12; ++i) std::printf("  mais lento: %s, %.1f ms por imagem\n", slow[i].what.c_str(), slow[i].ms);
    std::printf("cada pincel: a pior imagem %.1f ms, memória %ld MB\n", worst, memory());
    if (only >= 0) { S.close(); clean(); return 0; }

    // 2. um risco que não acaba: a última imagem custa o mesmo que a primeira
    S.tool = app::Tool::Pen;
    for (const char* id : {"", "forma.confete"}) for (const float size : {4.f, 60.f}) {
        S.addFrame();
        S.brush = id; S.width = size;
        const Times q = scribble(S, r, all ? 12000 : 2000);
        std::printf("risco muito comprido, '%s' %.0f: %.1f ms por imagem, a pior %.1f, largar %.1f\n", id, size, q.all / q.n, q.move, q.up);
        CHECK(q.all / q.n < 250 && q.up < 3000);
    }

    // 3. a folha cheia: mil e quinhentos traços uns por cima dos outros, com tudo misturado
    S.addFrame();
    const int sheet = S.frame();
    double early = 0, late = 0, up = 0;
    const int many = all ? 1500 : 250;
    for (int k = 0; k < many; ++k) {
        const library::Brush& B = library::kBrushes[r() % library::kCount];
        const bool er = B.preset.kind == 1;
        S.tool = er ? app::Tool::Eraser : app::Tool::Pen;
        (er ? S.eraserBrush : S.brush) = B.preset.id;
        (er ? S.eraserWidth : S.width) = std::pow(10.f, static_cast<float>(r() % 1000) * 0.0025f - 0.5f);
        S.opacity = 0.2f + static_cast<float>(r() % 80) * 0.01f;
        S.color = 0xFF000000u | (r() & 0xFFFFFFu);
        const Times q = scribble(S, r, 40, 0.3f + static_cast<float>(r() % 70) * 0.01f);
        if (k < 100) early += q.all / q.n / 100; else if (k >= many - 100) late += q.all / q.n / 100;
        up = std::max(up, q.up);
    }
    S.opacity = 1.f;
    std::printf("folha cheia: %.1f ms por imagem no princípio, %.1f no fim; largar no máximo %.1f; memória %ld MB\n", early, late, up, memory());
    CHECK(late < early * 3 + 40);
    // o balde por cima, muitas vezes
    double pour = 0;
    S.tool = app::Tool::Bucket;
    for (int k = 0; k < 40; ++k) {
        S.color = 0xFF000000u | (r() & 0xFFFFFFu);
        const float x = 300.f + static_cast<float>(r() % 1000), y = 120.f + static_cast<float>(r() % 480);
        pour = std::max(pour, took([&] { S.pointer(app::Down, 1, x, y, 1.f, t += 400); S.pointer(app::Up, 1, x, y, 1.f, t += 30); for (int i = 0; i < 4; ++i) S.tick(t += 100); S.render(); }));
    }
    const double undo = took([&] { for (int k = 0; k < 60; ++k) S.undo(); S.render(); }) / 60, redo = took([&] { for (int k = 0; k < 60; ++k) S.redo(); S.render(); }) / 60;
    const double leave = took([&] { S.setFrame(0); S.render(); }), back = took([&] { S.setFrame(sheet); S.render(); });
    std::printf("folha cheia: balde %.1f ms, desfazer %.1f, refazer %.1f, sair do frame %.1f, voltar a ele %.1f\n", pour, undo, redo, leave, back);
    double zoom = 0;
    S.beginNavigation(1, 600, 300, 2, 900, 400, t += 100);
    for (int k = 0; k < 30; ++k) zoom = std::max(zoom, took([&] { S.pointer(app::Move, 1, 600.f - 8.f * k, 300.f - 4.f * k, 1.f, t += 16); S.pointer(app::Move, 2, 900.f + 8.f * k, 400.f + 4.f * k, 1.f, t); S.render(); }));
    S.pointer(app::Up, 1, 0, 0, 1.f, t += 16); S.pointer(app::Up, 2, 0, 0, 1.f, t);
    const double sharp = took([&] { S.tick(t += 500); S.render(); });
    std::printf("folha cheia: zoom, a pior imagem %.1f ms, ao largar %.1f\n", zoom, sharp);

    // 4. grava-se e abre-se igual
    const auto strokes = [&] { size_t n = 0; for (const auto& d : S.document().drawings) n += d.second.strokes.size(); return n; };
    const size_t had = strokes();
    const double save = took([&] { CHECK(S.save()); });
    S.close();
    const double open = took([&] { CHECK(S.open(path)); });
    const double first = took([&] { S.setFrame(sheet); S.render(); });
    std::printf("%zu traços: gravar %.1f ms, abrir %.1f, a primeira imagem %.1f; memória %ld MB\n", had, save, open, first, memory());
    CHECK(!S.rescued().ok && strokes() == had);
    S.close();
    clean();
    std::printf(fails ? "studio_paint_test: %d falhas\n" : "studio_paint_test OK\n", fails);
    return fails ? 1 : 0;
}
