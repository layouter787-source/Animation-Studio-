#include <cstdio>
#include "../studio_session.hpp"
using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main() {
    canvas::Layer L(400, 300);
    session::View v; v.scale = 2.f; v.tx = 20.f; v.ty = 10.f;   // folha (x,y) -> ecrã (2x+20, 2y+10)
    session::Brush b; b.width = 10.f; b.hardness = 1.f; b.rope = 0.f; b.rgb[0] = 255;
    b.nib.minSize = 0.2f; b.nib.minAlpha = 0.3f;
    session::Session s;
    canvas::Layer::UndoStep undo;
    s.begin(&L, v, b, 20 + 2 * 50, 10 + 2 * 50, 1.f, 0.f);       // folha (50,50)
    for (int i = 1; i <= 40; ++i) s.move(20 + 2 * (50 + 4 * i), 10 + 2 * (50 + 2 * i), 1.f, i * 8.f);
    canvas::Rect r = s.end(20 + 2 * 210, 10 + 2 * 130, 1.f, &undo);
    (void)r;
    uint8_t p[4];
    L.pixel(130, 90, p);  CHECK(p[3] > 200 && p[0] > 200);        // meio do traço (folha 130,90)
    L.pixel(300, 250, p); CHECK(p[3] == 0);
    L.pixel(50, 50, p);   CHECK(p[3] < 255);                      // ponta natural: o início é suave/fino
    L.apply(std::move(undo));                                     // desfazer limpa tudo
    L.pixel(130, 90, p);  CHECK(p[3] == 0);
    // estabilizador: o traço com corda continua a acabar no dedo
    b.rope = 1.f;
    s.begin(&L, v, b, 20 + 2 * 50, 10 + 2 * 50, 1.f, 0.f);
    for (int i = 1; i <= 20; ++i) s.move(20 + 2 * (50 + 5 * i), 10 + 2 * 50 + (i % 2 ? 3 : -3), 1.f, i * 8.f);
    s.end(20 + 2 * 150, 10 + 2 * 50, 1.f, &undo);
    L.pixel(150, 50, p); CHECK(p[3] > 0);
    std::printf(fails ? "session: %d falhas\n" : "session: tudo OK\n", fails);
    return fails != 0;
}
