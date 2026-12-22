// Teste da interface: toques nos botões mudam a sessão; a área central fica livre. argv[1] grava uma imagem PPM.
#include <cstdio>
#include <string>
#include <vector>
#include "../studio_ui.hpp"

using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

static bool tap(ui::Ui& U, app::Session& S, float x, float y, int64_t& t) {
    t += 500;
    const bool a = U.touch(S, app::Down, 1, x, y, t);
    const bool b = U.touch(S, app::Up, 1, x, y, t + 30);
    return a && b;
}

int main(int argc, char** argv) {
    const int W = 1080, H = 2200;
    const std::string path = "/tmp/studio_ui_test.studio";
    std::remove(path.c_str());
    app::Session S;
    CHECK(S.create(path, 1080, 1920, 12));
    S.setViewport(W, H);
    ui::Ui U;
    U.density = 2.625f;
    U.layout(W, H);
    const float d = U.density;
    int64_t t = 1000;

    // o centro (área de desenho) não é consumido pela interface
    CHECK(!U.touch(S, app::Down, 1, W / 2.f, H / 2.f, t));
    // desenhar um traço directamente na sessão
    S.width = 14.f; S.color = 0xFF3E63DDu;
    S.pointer(app::Down, 1, 300, 700, 0.7f, t);
    for (int i = 1; i <= 40; ++i) S.pointer(app::Move, 1, 300 + 12 * i, 700 + 180 * std::sin(i * 0.16f), 0.7f, t + 8 * i);
    S.pointer(app::Up, 1, 780, 700, 0.7f, t + 400);
    CHECK(S.canUndo());

    const float m = 10 * d, s = 44 * d;
    CHECK(tap(U, S, m + s / 2, m + s / 2, t));  // desfazer
    CHECK(!S.canUndo() && S.canRedo());
    CHECK(tap(U, S, m + s + 4 * d + s / 2, m + s / 2, t));  // refazer
    CHECK(S.canUndo());

    const float ty = std::max(m + s + 12 * d, (H - 4 * s) * 0.5f);
    CHECK(tap(U, S, m + s / 2, ty + s * 1.5f, t));
    CHECK(S.tool == app::Tool::Eraser);
    CHECK(tap(U, S, m + s / 2, ty + s * 0.5f, t));
    CHECK(S.tool == app::Tool::Pen);

    CHECK(tap(U, S, W - m - s / 2, m + s / 2, t));  // abre a cor
    CHECK(U.popoverOpen());

    // linha do tempo: "+" (célula 6) acrescenta um frame
    const float bw = std::min(W - 2 * m, 12.f * s + 20 * d), bh = s + 8 * d, cell = (bw - 8 * d) / 11.f;
    const float tx = (W - bw) * 0.5f + 4 * d, tyy = H - m - bh + 4 * d + s / 2;
    CHECK(tap(U, S, tx + 6.5f * cell, tyy, t));
    CHECK(S.length() == 2 && S.frame() == 1);
    CHECK(tap(U, S, tx + 1.5f * cell, tyy, t));  // anterior
    CHECK(S.frame() == 0);

    S.render();
    std::vector<uint8_t> out(S.screen());
    U.draw(out.data(), W * 4, S);
    // o centro fica igual ao da folha (nada por cima)
    const size_t c = (static_cast<size_t>(H / 2) * W + W / 2) * 4;
    CHECK(out[c] == S.screen()[c]);

    if (argc > 1) {
        std::FILE* f = std::fopen(argv[1], "wb");
        std::fprintf(f, "P6\n%d %d\n255\n", W, H);
        for (size_t i = 0; i < out.size(); i += 4) std::fwrite(&out[i], 1, 3, f);
        std::fclose(f);
    }
    std::remove(path.c_str());
    std::printf(fails ? "%d falhas\n" : "studio_ui_test OK\n", fails);
    return fails ? 1 : 0;
}
