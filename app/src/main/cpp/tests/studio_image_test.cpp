#include <cmath>
#include <cstdio>
#include <vector>
#include "studio_image.hpp"
using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)
static std::vector<uint8_t> solid(int w, int h, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    std::vector<uint8_t> v(static_cast<size_t>(w) * h * 4);
    for (size_t i = 0; i < v.size(); i += 4) { v[i] = r; v[i + 1] = g; v[i + 2] = b; v[i + 3] = a; }
    return v;
}
int main() {
    // Identidade: cada píxel cai no sítio, cor reta, fora da imagem fica vazio.
    {
        canvas::Layer L(64, 64);
        auto im = solid(10, 8, 200, 100, 50, 255);
        image::Affine m; m.tx = 20; m.ty = 30;
        const canvas::Rect r = image::draw(L, im.data(), 10, 8, m);
        CHECK(!r.empty());
        uint8_t p[4];
        L.pixel(24, 33, p); CHECK(p[0] == 200 && p[1] == 100 && p[2] == 50 && p[3] == 255);
        L.pixel(19, 33, p); CHECK(p[3] == 0);
        L.pixel(30, 33, p); CHECK(p[3] == 0);
        L.pixel(24, 38, p); CHECK(p[3] == 0);
    }
    // Opacidade do grupo + imagem semitransparente; tinge mantém o alfa.
    {
        canvas::Layer L(32, 32);
        auto im = solid(8, 8, 255, 255, 255, 128);
        image::Affine m; m.tx = 4; m.ty = 4;
        const uint8_t tint[3] = {10, 200, 30};
        image::draw(L, im.data(), 8, 8, m, 0.5f, canvas::Layer::OVER, tint);
        uint8_t p[4]; L.pixel(7, 7, p);
        CHECK(std::abs(p[3] - 64) <= 2);               // 0,5 * 128/255
        CHECK(std::abs(p[1] - static_cast<int>(200 * 64 / 255.f + 0.5f)) <= 2 && p[0] < p[1]);  // premultiplicado, cor tingida
    }
    // Rodar 90° e ampliar 2x: o canto muda de sítio; inversa singular não pinta.
    {
        canvas::Layer L(80, 80);
        std::vector<uint8_t> im(4 * 4 * 4, 0);
        for (int i = 0; i < 4; ++i) { im[i * 4] = 255; im[i * 4 + 3] = 255; }   // linha de cima vermelha
        for (int y = 1; y < 4; ++y) for (int x = 0; x < 4; ++x) { im[(y * 4 + x) * 4 + 2] = 255; im[(y * 4 + x) * 4 + 3] = 255; }
        image::Affine m; m.a = 0; m.b = 2; m.c = -2; m.d = 0; m.tx = 50; m.ty = 10;  // rodar 90° (x' = -2y+50, y' = 2x+10)
        image::draw(L, im.data(), 4, 4, m);
        uint8_t p[4];
        L.pixel(49, 14, p); CHECK(p[0] > 100 && p[2] < 10 && p[3] > 100);   // a linha vermelha vai para a direita (borda com meio píxel suave)
        L.pixel(44, 14, p); CHECK(p[2] > 200 && p[0] < 50 && p[3] == 255);
        image::Affine z; z.a = 0; z.d = 0;
        CHECK(image::draw(L, im.data(), 4, 4, z).empty());
    }
    // Reduzir: um xadrez fino vira cinzento médio (sem serrilhado) e não escurece nem clareia o total.
    {
        const int N = 64;
        std::vector<uint8_t> im(static_cast<size_t>(N) * N * 4);
        for (int y = 0; y < N; ++y) for (int x = 0; x < N; ++x) { const uint8_t v = ((x + y) & 1) ? 255 : 0; uint8_t* o = &im[(static_cast<size_t>(y) * N + x) * 4]; o[0] = o[1] = o[2] = v; o[3] = 255; }
        canvas::Layer L(32, 32);
        image::Affine m; m.a = 0.25f; m.d = 0.25f; m.tx = 4; m.ty = 4;
        image::draw(L, im.data(), N, N, m);
        uint8_t p[4]; double sum = 0; int n = 0;
        for (int y = 6; y < 18; ++y) for (int x = 6; x < 18; ++x) { L.pixel(x, y, p); sum += p[0]; ++n; CHECK(p[3] == 255); }
        CHECK(std::fabs(sum / n - 127.5) < 12.0);
    }
    // Desfazer: com beginStroke/endStroke a colocação desfaz-se.
    {
        canvas::Layer L(32, 32);
        L.beginStroke();
        auto im = solid(8, 8, 1, 2, 3, 255);
        image::Affine m;
        image::draw(L, im.data(), 8, 8, m);
        canvas::Layer::UndoStep u = L.endStroke();
        L.apply(std::move(u));
        uint8_t p[4]; L.pixel(3, 3, p); CHECK(p[3] == 0);
    }
    // Entradas inválidas.
    { canvas::Layer L(8, 8); image::Affine m; CHECK(image::draw(L, nullptr, 4, 4, m).empty()); auto im = solid(4, 4, 0, 0, 0, 255); CHECK(image::draw(L, im.data(), 0, 4, m).empty()); m.tx = 100; CHECK(image::draw(L, im.data(), 4, 4, m).empty()); }
    std::printf(fails ? "FALHOU (%d)\n" : "studio_image_test OK\n", fails);
    return fails ? 1 : 0;
}
