#include <cstdio>
#include "studio_gesture.hpp"
using namespace studio::gesture;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

int main() {
    {   // dois dedos, toque curto = desfazer; o 2.º dedo manda cancelar o traço
        Recognizer g;
        CHECK(!g.down(1, 100, 100, 0).cancelStroke);
        CHECK(g.down(2, 200, 100, 30).cancelStroke);
        CHECK(g.pending());
        CHECK(g.up(1, 120).action == None);
        CHECK(g.up(2, 130).action == Undo);
        CHECK(!g.pending());
    }
    {   // três dedos = refazer
        Recognizer g;
        g.down(1, 0, 0, 0); g.down(2, 50, 0, 20); g.down(3, 100, 0, 60);
        g.up(2, 100); g.up(3, 110);
        CHECK(g.up(1, 120).action == Redo);
    }
    {   // um só dedo nunca faz nada
        Recognizer g;
        g.down(1, 0, 0, 0);
        CHECK(g.up(1, 100).action == None);
    }
    {   // o 2.º dedo chega tarde (já era um traço ou zoom): não é toque, e não cancela o traço
        Recognizer g;
        g.down(1, 0, 0, 0);
        CHECK(!g.down(2, 50, 0, 400).cancelStroke);
        g.up(2, 450);
        CHECK(g.up(1, 460).action == None);
    }
    {   // afastar os dedos (pinça) cancela o toque
        Recognizer g;
        g.down(1, 100, 100, 0); g.down(2, 200, 100, 20);
        g.move(2, 260, 100, 60);
        g.up(1, 100);
        CHECK(g.up(2, 110).action == None);
    }
    {   // pequeno tremor dentro do limite não estraga o toque
        Recognizer g;
        g.down(1, 100, 100, 0); g.down(2, 200, 100, 20);
        g.move(1, 104, 103, 50);
        g.up(1, 100);
        CHECK(g.up(2, 110).action == Undo);
    }
    {   // demasiado lento não é toque
        Recognizer g;
        g.down(1, 100, 100, 0); g.down(2, 200, 100, 20);
        g.up(1, 400);
        CHECK(g.up(2, 410).action == None);
    }
    {   // quatro dedos: nada
        Recognizer g;
        g.down(1, 0, 0, 0); g.down(2, 10, 0, 10); g.down(3, 20, 0, 20); g.down(4, 30, 0, 30);
        g.up(1, 60); g.up(2, 61); g.up(3, 62);
        CHECK(g.up(4, 63).action == None);
    }
    {   // manter pousado repete (e levantar depois já não faz mais um)
        Recognizer g;
        g.down(1, 100, 100, 0); g.down(2, 200, 100, 10);
        CHECK(g.tick(200).action == None);
        CHECK(g.tick(460).action == Undo);
        CHECK(g.tick(500).action == None);       // ainda dentro do intervalo
        CHECK(g.tick(560).action == Undo);
        g.up(1, 600);
        CHECK(g.up(2, 610).action == None);
    }
    {   // repetição com 3 dedos refaz; se um dedo sai, pára
        Recognizer g;
        g.down(1, 0, 0, 0); g.down(2, 50, 0, 10); g.down(3, 100, 0, 20);
        CHECK(g.tick(470).action == Redo);
        g.up(3, 480);
        CHECK(g.tick(700).action == None);
    }
    {   // depois de um toque a sessão recomeça limpa
        Recognizer g;
        g.down(1, 0, 0, 0); g.down(2, 50, 0, 10); g.up(1, 50); g.up(2, 60);
        g.down(1, 0, 0, 1000); g.down(2, 50, 0, 1010);
        g.up(1, 1050);
        CHECK(g.up(2, 1060).action == Undo);
    }
    {   // cancelar do sistema
        Recognizer g;
        g.down(1, 0, 0, 0); g.down(2, 50, 0, 10);
        g.reset();
        CHECK(!g.pending());
        CHECK(g.up(1, 50).action == None);
    }
    if (fails) { std::printf("studio_gesture_test: %d falhas\n", fails); return 1; }
    std::printf("studio_gesture_test OK\n");
    return 0;
}
