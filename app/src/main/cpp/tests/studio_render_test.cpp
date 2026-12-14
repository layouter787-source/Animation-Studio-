#include <cstdio>
#include <cstdlib>
#include "studio_render.hpp"
using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHOU %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static render::Element fillEl(int x, int y, int w, int h, float unit, std::vector<int> runs, uint8_t r, uint8_t g, uint8_t b, float a = 1.f) {
    render::Element e;
    e.kind = render::Element::FILL;
    e.fill = {x, y, w, h, unit, std::move(runs)};
    e.rgb[0] = r; e.rgb[1] = g; e.rgb[2] = b; e.alpha = a;
    return e;
}
static render::Element inkEl(float x0, float y0, float x1, float y1, float w, bool erase = false, int mode = 0) {
    render::Element e;
    e.spec.kind = stroke::SOLID; e.spec.width = w; e.spec.erase = erase; e.spec.mode = mode;
    e.spec.rgb[0] = 255; e.spec.rgb[1] = 0; e.spec.rgb[2] = 0;
    e.pts = {{x0, y0, 1, 0}, {x1, y1, 1, 10}};
    return e;
}
static void px(const canvas::Layer& L, int x, int y, uint8_t o[4]) { L.pixel(x, y, o); }

int main() {
    // preenchimento 4x4 células de 4 unidades, só as 2 primeiras linhas ligadas: runs = 0 desligadas, 8 ligadas, 8 desligadas
    {
        canvas::Layer L(32, 32);
        std::vector<render::Element> els = {fillEl(1, 1, 4, 4, 4.f, {0, 8, 8}, 0, 0, 255)};
        render::renderElements(L, els);
        uint8_t p[4];
        px(L, 6, 6, p);  CHECK(p[2] == 255 && p[3] == 255);   // dentro da 1ª linha de células (4..8)
        px(L, 6, 13, p); CHECK(p[3] == 0);                     // 3ª linha desligada
        px(L, 2, 6, p);  CHECK(p[3] == 0);                     // antes da origem
        px(L, 19, 6, p); CHECK(p[3] == 255);                   // última coluna (16..20)
        px(L, 20, 6, p); CHECK(p[3] == 0);
    }
    // opacidade do preenchimento e rejeição de runs absurdas
    {
        canvas::Layer L(16, 16);
        render::renderElements(L, {fillEl(0, 0, 4, 4, 4.f, {0, 16}, 255, 255, 255, 0.5f)});
        uint8_t p[4]; px(L, 5, 5, p);
        CHECK(p[3] >= 126 && p[3] <= 129);
        canvas::Layer M(16, 16);
        render::renderElements(M, {fillEl(0, 0, 4, 4, 4.f, {-5, 1000000}, 255, 0, 0)});
        px(M, 5, 5, p); CHECK(p[3] == 255);                    // corridas negativas contam 0; excesso limitado à grelha
    }
    // ordem: borracha ANTES do preenchimento não o apaga; DEPOIS apaga
    {
        canvas::Layer A(40, 40), B(40, 40);
        auto f = fillEl(0, 0, 10, 10, 4.f, {0, 100}, 0, 255, 0);
        auto er = inkEl(5, 20, 35, 20, 10, true);
        render::renderElements(A, {er, f});
        render::renderElements(B, {f, er});
        uint8_t p[4];
        px(A, 20, 20, p); CHECK(p[3] == 255);
        px(B, 20, 20, p); CHECK(p[3] == 0);
    }
    // a tinta fica por cima do preenchimento mesmo feita antes; a borracha de tinta não apaga o preenchimento
    {
        canvas::Layer L(40, 40);
        auto f = fillEl(0, 0, 10, 10, 4.f, {0, 100}, 0, 255, 0);
        auto ink = inkEl(5, 20, 35, 20, 10);
        auto er = inkEl(5, 20, 35, 20, 10, true);
        render::renderElements(L, {ink, f, er});   // tinta, preenchimento, borracha: a borracha atinge a tinta e o preenchimento
        uint8_t p[4]; px(L, 20, 20, p); CHECK(p[3] == 0);
        canvas::Layer M(40, 40);
        render::renderElements(M, {ink, f});
        px(M, 20, 20, p); CHECK(p[0] == 255 && p[1] == 0 && p[3] == 255);  // vermelho por cima do verde
        px(M, 20, 4, p);  CHECK(p[1] == 255 && p[0] == 0);                   // só verde
    }
    // modo "dentro": o preenchimento só pinta onde já há tinta (no seu grupo, não há: nada)
    {
        canvas::Layer L(40, 40);
        auto f = fillEl(0, 0, 10, 10, 4.f, {0, 100}, 0, 255, 0);
        f.mode = 1;
        render::renderElements(L, {f});
        uint8_t p[4]; px(L, 20, 20, p); CHECK(p[3] == 0);
    }
    // sem preenchimentos mantém a ordem simples
    {
        canvas::Layer L(40, 40);
        render::renderElements(L, {inkEl(5, 20, 35, 20, 10), inkEl(5, 20, 35, 20, 10, true)});
        uint8_t p[4]; px(L, 20, 20, p); CHECK(p[3] == 0);
    }
    if (fails) { std::printf("%d falhas\n", fails); return 1; }
    std::printf("studio_render_test OK\n");
    return 0;
}
