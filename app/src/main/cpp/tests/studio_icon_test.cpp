// Teste dos ícones: caminho SVG -> traço -> máscara. Escreve /tmp/icons.pgm se pedido (argv[1]) para ver à mão.
#include <cstdio>
#include <cstdlib>
#include <string>
#include "../studio_icon.hpp"

using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

int main(int argc, char** argv) {
    // geometria básica: uma linha horizontal de traço 2 a escala 1 cobre ~2 px de altura
    {
        auto pl = icon::parse("M4 12h16");
        CHECK(pl.size() == 1 && pl[0].xy.size() == 4);
        raster::Mask m = icon::rasterize({pl}, 0, 0, 1.f, 2.f, 64, 64);
        float sum = 0;
        for (uint8_t v : m.cov) sum += v / 255.f;
        CHECK(std::fabs(sum - (16 * 2 + 3.14159f)) < 1.5f);  // rectângulo + 2 meios discos
    }
    // arco: círculo completo por dois arcos tem área ~ pi r^2 (preenchido? não: só traço) -> anel
    {
        auto pl = icon::parse("M3 12a9 9 0 1 0 18 0a9 9 0 1 0-18 0");
        raster::Mask m = icon::rasterize({pl}, 0, 0, 1.f, 2.f, 64, 64);
        float sum = 0;
        for (uint8_t v : m.cov) sum += v / 255.f;
        const float ring = 3.14159f * (10 * 10 - 8 * 8);
        CHECK(std::fabs(sum - ring) < ring * 0.03f);
    }
    // sobreposições do traço não se anulam (todos os polígonos com a mesma orientação): cruz tem cobertura plena no centro
    {
        auto pl = icon::parse("M2 12h20 M12 2v20");
        raster::Mask m = icon::rasterize({pl}, 0, 0, 1.f, 2.f, 32, 32);
        CHECK(m.cov[(12 - m.y0) * m.w + (12 - m.x0)] == 255);
        CHECK(m.cov[(11 - m.y0) * m.w + (11 - m.x0)] == 255);
    }
    // todos os ícones geram máscara não vazia e dentro da caixa (com a margem do traço)
    for (int i = 0; i < icon::Count; ++i) {
        raster::Mask m = icon::render(static_cast<icon::Id>(i), 0, 0, 96.f, 2.f);
        CHECK(!m.empty());
        long on = 0;
        for (uint8_t v : m.cov) on += v > 127;
        CHECK(on > 200);
        CHECK(m.x0 >= 0 && m.y0 >= 0 && m.x0 + m.w <= 100 && m.y0 + m.h <= 100);
    }
    if (argc > 1) {  // folha de contacto: 8 colunas, 96 px cada
        const int cols = 8, cell = 120, rows = (icon::Count + cols - 1) / cols;
        const int W = cols * cell, H = rows * cell;
        std::vector<uint8_t> img(static_cast<size_t>(W) * H, 255);
        for (int i = 0; i < icon::Count; ++i) {
            raster::Mask m = icon::render(static_cast<icon::Id>(i), (i % cols) * cell + 12, (i / cols) * cell + 12, 96.f, 2.f, W, H);
            for (int y = 0; y < m.h; ++y)
                for (int x = 0; x < m.w; ++x) {
                    const int a = m.cov[static_cast<size_t>(y) * m.w + x];
                    uint8_t& p = img[static_cast<size_t>(m.y0 + y) * W + m.x0 + x];
                    p = static_cast<uint8_t>(p - (p * a) / 255 * 0 - a * (255 - 30) / 255);
                }
        }
        std::FILE* f = std::fopen(argv[1], "wb");
        std::fprintf(f, "P5\n%d %d\n255\n", W, H);
        std::fwrite(img.data(), 1, img.size(), f);
        std::fclose(f);
    }
    std::printf(fails ? "%d falhas\n" : "studio_icon_test OK\n", fails);
    return fails ? 1 : 0;
}
