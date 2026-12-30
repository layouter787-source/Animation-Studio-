// A passagem entre os sítios da app: qual é para cada ida, o tempo, e que nunca salta nem fica presa.
#include <cstdio>
#include <cstdlib>
#include "studio_passage.hpp"
using namespace studio::passage;
#define OK(x) do { if (!(x)) { std::printf("falhou na linha %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main() {
    const Place motion{Place::Home, 0, 0}, solid{Place::Home, 1, 0}, learn{Place::Home, 0, 3}, bench{Place::Bench}, sheet{Place::Sheet}, film{Place::Film};
    OK(between(motion, motion) == Kind::None && between(motion, solid) == Kind::Sweep && between(motion, learn) == Kind::Melt);
    OK(between(solid, bench) == Kind::Grow && between(motion, sheet) == Kind::Grow && between(bench, solid) == Kind::Shrink && between(film, motion) == Kind::Shrink);
    OK(between(sheet, film) == Kind::Melt && between(film, sheet) == Kind::Melt && between(sheet, sheet) == Kind::None);
    const Rect seat{100, 80, 300, 170};
    for (const Kind k : {Kind::Sweep, Kind::Grow, Kind::Shrink, Kind::Melt}) {
        Passage p;
        OK(!p.on() && p.part() == 1.f);
        p.begin(k);
        p.step(5000);
        OK(p.on() && p.part() == 0.f);  // o primeiro ecrã é o princípio
        const Rect a = p.frame(seat, 1640, 720);
        if (k == Kind::Grow) OK(a.w == seat.w && a.x == seat.x);
        if (k == Kind::Shrink) OK(a.w == 1640 && a.x == 0);
        p.step(9000);
        OK(p.on() && p.part() < 0.14f);  // um engasgo de 4 segundos não a faz saltar
        float was = p.part(), wide = p.frame(seat, 1640, 720).w;
        int64_t t = 9000;
        int n = 0;
        while (p.on()) {
            p.step(t += 16);
            OK(++n < 60 && p.part() >= was);
            was = p.part();
            const float now = p.frame(seat, 1640, 720).w;
            if (p.on()) OK(k == Kind::Grow ? now >= wide : k == Kind::Shrink ? now <= wide : now == 1640);
            wide = now;
        }
        OK(static_cast<float>(n) * 16.f < lasts(k) + 20.f && lasts(k) < 600.f);  // curta: nunca se está à espera dela
        OK(p.part() == 1.f && p.frame(seat, 1640, 720).w == 1640);
    }
    OK(land(0) == 0 && land(1) == 1 && glide(0) == 0 && glide(1) == 1 && land(0.3f) > glide(0.3f));
    std::puts("studio_passage_test OK");
}
