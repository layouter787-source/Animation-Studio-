// A folha de animação: o quadro dentro dela, as guias, e o que sai no vídeo, na capa e nos projetos guardados.
#include <unistd.h>

#include <cstdio>

#include "../studio_app.hpp"
#include "../studio_cover.hpp"
#include "../studio_export.hpp"
#include "../studio_field.hpp"
using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

int main() {
    for (const auto& size : {std::pair<int, int>{1920, 1080}, {1080, 1920}, {1080, 1080}, {64, 64}, {300, 4000}})
        for (int p = 0; p < field::kPapers; ++p) {
            const field::Field f = field::make(size.first, size.second, p);
            CHECK(f.fw == size.first && f.fh == size.second && f.fx >= 0 && f.fy >= 0 && f.fx + f.fw <= f.w && f.fy + f.fh <= f.h);
            CHECK((p == field::Animation) == (f.w > f.fw && f.fy > f.fx));
            const field::Field g = field::fromMeta(field::toMeta(f), f.w, f.h);
            CHECK(g.paper == f.paper && g.fx == f.fx && g.fy == f.fy && g.fw == f.fw && g.fh == f.fh && g.shown == f.shown);
            std::vector<field::Rule> lines;
            std::vector<field::Hole> holes;
            field::rules(f, &lines, &holes);
            for (const field::Rule& l : lines) for (const float v : {l.x0, l.x1}) CHECK(v >= 0 && v <= f.w && l.y0 >= 0 && l.y1 <= f.h);
            for (const field::Hole& o : holes) CHECK(o.x0 - o.r > 0 && o.x1 + o.r < f.w && o.y - o.r > 0 && o.y + o.r < f.fy);
            CHECK(holes.size() == (p == field::Animation ? 3u : 0u));
        }
    // um ficheiro estragado nunca põe o quadro fora da folha
    const field::Field odd = field::fromMeta({{"paper", "2"}, {"fx", "900"}, {"fy", "10"}, {"fw", "200"}, {"fh", "2147483647"}}, 1000, 500);
    CHECK(odd.paper == field::Plain && odd.fw == 1000 && odd.fh == 500);

    const std::string path = "/tmp/studio_field_" + std::to_string(::getpid()) + ".as";
    const field::Field f = field::make(320, 180, field::Animation);
    {
        app::Session S;
        CHECK(S.create(path, f.w, f.h, 12, field::toMeta(f)));
        S.setViewport(800, 600);
        S.fitView();
        CHECK(S.field().fw == 320 && S.sheetW() == f.w && !S.marks().empty());
        // um traço grosso só fora do quadro e outro no canto de cima à esquerda, dentro
        const auto stroke = [&](float x0, float y0, float x1, float y1, int64_t t) {
            float a, b, c, d;
            S.view().apply(x0, y0, &a, &b); S.view().apply(x1, y1, &c, &d);
            S.pointer(app::Down, 1, a, b, 1.f, t);
            for (int i = 1; i <= 10; ++i) S.pointer(app::Move, 1, a + (c - a) * i / 10, b + (d - b) * i / 10, 1.f, t + i * 9);
            S.pointer(app::Up, 1, c, d, 1.f, t + 100);
        };
        S.width = 8.f; S.stabilizer = 0.f;
        stroke(20.f, 12.f, 300.f, 12.f, 1000);
        const cover::Picture off = cover::paint(cover::sceneOf(S));
        CHECK(std::abs(off.w * 180 - off.h * 320) <= 320);  // a capa tem as proporções do quadro
        size_t ink = 0;
        for (size_t i = 0; i < off.rgba.size(); i += 4) ink += off.rgba[i] < 200;
        CHECK(ink == 0);
        stroke(static_cast<float>(f.fx) + 10.f, static_cast<float>(f.fy) + 10.f, static_cast<float>(f.fx) + 60.f, static_cast<float>(f.fy) + 10.f, 3000);
        const cover::Picture in = cover::paint(cover::sceneOf(S));
        const float k = static_cast<float>(in.w) / 320.f;
        const auto at = [&](float x, float y) { return in.rgba[(static_cast<size_t>(y * k) * in.w + static_cast<size_t>(x * k)) * 4]; };
        CHECK(at(35, 10) < 120 && at(35, 60) > 200 && at(200, 10) > 200);
        const out::Frame size = out::frameFor(S.field().fw, S.field().fh, 720);
        const Xform v = field::onFrame(size.view, S.field());
        float x, y;
        v.apply(static_cast<float>(f.fx + 320), static_cast<float>(f.fy + 180), &x, &y);
        CHECK(size.w == 1280 && size.h == 720 && std::fabs(x - 1280) < 1 && std::fabs(y - 720) < 1);
        S.showGuides(false);
        CHECK(S.marks().empty() && S.save());
    }
    {
        app::Session S;
        CHECK(S.open(path) && S.field().paper == field::Animation && S.field().fy == f.fy && !S.field().shown);
        S.close();
    }
    ::unlink(path.c_str());
    if (!fails) std::printf("studio_field_test OK\n");
    return fails ? 1 : 0;
}
