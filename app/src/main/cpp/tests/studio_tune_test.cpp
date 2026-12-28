// A afinação dos pincéis: nos valores de base não muda nada, cada controlo mexe mesmo no traço, e grava-se com ele.
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../studio_brushspec.hpp"
#include "../studio_library.hpp"
#include "../studio_pdoc.hpp"
using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

static std::vector<stroke::Pt> hand(float len = 400.f) {  // depressa ao meio, com a força a subir
    std::vector<stroke::Pt> p;
    float t = 0.f;
    for (int i = 0; i <= 60; ++i) {
        const float u = static_cast<float>(i) / 60.f;
        p.push_back({40.f + len * u, 100.f + 25.f * std::sin(u * 6.28f), 0.2f + 0.8f * u, t});
        t += 3.f + 25.f * std::fabs(u - 0.5f);
    }
    return p;
}
static raster::Mask paint(const library::Brush& b, const tune::Ref& t, const std::vector<stroke::Pt>& pts) {
    brushspec::StrokeInfo s;
    s.brush = b.preset.id; s.hardness = b.preset.hardness; s.width = 24.f;
    s.taper = brushspec::taperOf(t, b.preset.taper); s.tune = t;
    stroke::Spec S;
    return brushspec::make(s, pts, true, false, &S) ? stroke::prepare(S, pts, 480, 200) : raster::Mask{};
}
static bool same(const raster::Mask& a, const raster::Mask& b) { return a.x0 == b.x0 && a.y0 == b.y0 && a.w == b.w && a.h == b.h && a.cov == b.cov; }
/** A tinta numa coluna da folha. */
static int column(const raster::Mask& m, int x) {
    int sum = 0;
    if (x >= m.x0 && x < m.x0 + m.w) for (int y = 0; y < m.h; ++y) sum += m.cov[static_cast<size_t>(y) * m.w + (x - m.x0)];
    return sum;
}

int main() {
    const std::vector<stroke::Pt> pts = hand();
    bool moved[tune::kCount] = {};
    int tunable = 0;
    for (const library::Brush& b : library::kBrushes) {
        const brushspec::Knobs k = brushspec::knobsOf(b.preset.id, b.preset.taper, b.preset.hardness);
        if (!k.can) continue;
        ++tunable;
        const raster::Mask plain = paint(b, nullptr, pts);
        const raster::Mask base = paint(b, std::make_shared<tune::Tune>(k.natural), pts);
        if (!same(plain, base)) { std::printf("%s muda nos valores de base\n", b.name); ++fails; }
        if (tunable % 9 && b.preset.tip.count < 2) continue;  // uma amostra de todos os tipos chega para o resto
        for (int f = 0; f < tune::kCount; ++f) {
            const tune::Info& i = tune::kFields[f];
            if (!(i.from & k.can)) continue;
            bool any = false;
            for (const float v : {i.low, i.high, (i.low + i.high) * 0.5f}) {
                tune::Tune t = k.natural;
                if (f == tune::In || f == tune::Out || f == tune::InLength || f == tune::OutLength || f == tune::Sharp) { t[tune::Tapered] = 1.f; if (t[tune::In] >= 1.f) t[tune::In] = t[tune::Out] = 0.f; }
                if (f == tune::InAlpha || f == tune::OutAlpha) t[tune::Tapered] = 1.f;
                const raster::Mask was = paint(b, std::make_shared<tune::Tune>(t), pts);
                t.set(f, v);
                any = any || !same(was, paint(b, std::make_shared<tune::Tune>(t), pts));
            }
            moved[f] = moved[f] || any;
        }
    }
    CHECK(tunable > 100);
    for (int f = 0; f < tune::kCount; ++f) if (!moved[f]) { std::printf("%s não mexe em nada\n", tune::kFields[f].name); ++fails; }

    // cada um faz o que diz: na tinta lisa e num pincel de toques
    const library::Brush *ink = nullptr, *dab = nullptr;
    for (const library::Brush& b : library::kBrushes) {
        const int can = brushspec::knobsOf(b.preset.id, b.preset.taper, b.preset.hardness).can;
        if (!ink && (can & tune::Ink) && b.preset.taper > 0.f) ink = &b;
        if (!dab && (can & tune::Touch) && !(can & tune::Spray) && b.preset.tip.bristle <= 0.f && b.preset.grain <= 0.f) dab = &b;
    }
    CHECK(ink && dab);
    for (const library::Brush* b : {ink, dab}) {
        const auto with = [&](std::initializer_list<std::pair<tune::Field, float>> set) {
            tune::Tune t = brushspec::knobsOf(b->preset.id, b->preset.taper, b->preset.hardness).natural;
            t[tune::FastThin] = 0.f;
            t[tune::Tapered] = 0.f;
            for (const auto& s : set) t.set(s.first, s.second);
            return paint(*b, std::make_shared<tune::Tune>(t), pts);
        };
        const raster::Mask even = with({});
        const raster::Mask begin = with({{tune::Tapered, 1.f}, {tune::In, 0.f}, {tune::Out, 1.f}, {tune::InLength, 3.f}});
        CHECK(column(begin, 48) < column(even, 48) * 0.7 && column(begin, 430) > column(even, 430) * 0.9);
        if (std::getenv("VER")) std::printf("%s even %d %d begin %d %d\n", b->name, column(even, 48), column(even, 430), column(begin, 48), column(begin, 430));
        const raster::Mask end = with({{tune::Tapered, 1.f}, {tune::In, 1.f}, {tune::Out, 0.f}, {tune::OutLength, 3.f}});
        CHECK(column(end, 48) > column(even, 48) * 0.9 && column(end, 432) < column(even, 432) * 0.7);
        const raster::Mask fast = with({{tune::FastThin, 0.8f}}), slow = with({{tune::FastThin, -0.8f}});
        CHECK(column(fast, 240) < column(fast, 80) * 0.8 && column(slow, 240) > column(slow, 80) * 1.2);
        const raster::Mask press = with({{tune::PressWide, 1.f}});
        CHECK(column(press, 80) < column(press, 400) * 0.6);
    }
    {   // a opacidade também segue a mão
        tune::Tune t = brushspec::knobsOf(dab->preset.id, dab->preset.taper, dab->preset.hardness).natural;
        t[tune::PressDark] = 1.f;
        const raster::Mask m = paint(*dab, std::make_shared<tune::Tune>(t), pts);
        CHECK(column(m, 80) < column(m, 400) * 0.7);
    }
    {   // o que já está desenhado não mexe enquanto o traço cresce (longe da ponta)
        tune::Tune t = brushspec::knobsOf(ink->preset.id, ink->preset.taper, ink->preset.hardness).natural;
        t[tune::Shake] = 1.f; t[tune::SizeVary] = 1.f; t[tune::PressWide] = 0.7f;
        const auto ref = std::make_shared<tune::Tune>(t);
        std::vector<stroke::Pt> part(pts.begin(), pts.begin() + 40);
        brushspec::StrokeInfo s;
        s.brush = ink->preset.id; s.width = 24.f; s.taper = ink->preset.taper; s.hardness = ink->preset.hardness; s.tune = ref;
        stroke::Spec S;
        CHECK(brushspec::make(s, part, true, true, &S));
        const raster::Mask live = stroke::prepare(S, part, 480, 200), done = paint(*ink, ref, pts);
        int worst = 0;
        for (int x = 40; x < 200; ++x) worst = std::max(worst, std::abs(column(live, x) - column(done, x)));
        CHECK(worst < 60);
    }
    {   // grava-se com o traço, uma vez por afinação; os traços sem ela não ocupam mais nada
        pdoc::Drawing d;
        d.id = 7;
        for (int i = 0; i < 4; ++i) { pdoc::Stroke s; s.pts = {{1, 2, 1, 0}, {5, 6, 1, 9}}; d.strokes.push_back(s); }
        const size_t bare = pdoc::encodeDrawing(d).size();
        auto t = std::make_shared<tune::Tune>();
        t->set(tune::Angle, 33.f); t->set(tune::Tapered, 0.f);
        d.strokes[1].tune = d.strokes[3].tune = t;
        std::vector<uint8_t> v = pdoc::encodeDrawing(d);
        CHECK(v.size() == bare + 16 + 4 * tune::kCount + 16);
        pdoc::Drawing back;
        CHECK(pdoc::decodeDrawing(v, &back) && back.strokes.size() == 4 && !back.strokes[0].tune && !back.strokes[2].tune);
        CHECK(back.strokes[1].tune && *back.strokes[1].tune == *t && back.strokes[3].tune == back.strokes[1].tune);
        for (size_t cut = bare; cut < v.size(); ++cut) { pdoc::Drawing x; pdoc::decodeDrawing(std::vector<uint8_t>(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(cut)), &x); }
        tune::Tune odd;
        odd.set(tune::Angle, 1e9f); odd.set(tune::Round, NAN); odd.set(99, 1.f);
        CHECK(odd[tune::Angle] == 90.f && odd[tune::Round] == 0.f);
    }
    if (!fails) std::printf("studio_tune_test OK\n");
    return fails ? 1 : 0;
}
