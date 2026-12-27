// O laço separa exatamente pelo risco: o que está dentro sai todo e só ele, o que está fora não muda, e nada perde nitidez.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <unistd.h>
#include "studio_dlasso.hpp"
using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

constexpr int W = 360, H = 200;
using Pixels = std::vector<uint8_t>;

static pdoc::Stroke line(float x0, float y0, float x1, float y1, const char* brush = "", float width = 14.f, uint32_t color = 0xFF204060u) {
    pdoc::Stroke s;
    s.color = color; s.width = width; s.taper = 0.f; s.brush = brush;
    for (int i = 0; i <= 30; ++i) s.pts.push_back({x0 + (x1 - x0) * i / 30.f, y0 + (y1 - y0) * i / 30.f, 1.f, i * 8.f});
    return s;
}
struct Sheet {
    pstore::Project P;
    std::unique_ptr<dedit::Editor> ed;
    std::string path;
    int64_t d = -1;
    Sheet() : path("/tmp/studio_cut_" + std::to_string(::getpid()) + ".anp") {
        std::remove(path.c_str());
        CHECK(P.create(path));
        ed = std::make_unique<dedit::Editor>(&P);
        ed->addLayer(0, "L", 0);
        d = P.doc.layers[0].frames[0];
    }
    ~Sheet() { P.close(); std::remove(path.c_str()); std::remove((path + ".info").c_str()); }
    std::vector<pdoc::Stroke>& strokes() { return P.doc.drawings[d].strokes; }
};
static Pixels shot(pstore::Project& P, int64_t d, const Xform* X = nullptr) {
    canvas::Layer L(W, H);
    dpaint::paintDrawing(P, d, L, true, X);
    Pixels o(static_cast<size_t>(W) * H * 4);
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) L.pixel(x, y, &o[(static_cast<size_t>(y) * W + x) * 4]);
    return o;
}
static int worst(const Pixels& a, const Pixels& b) {
    int m = 0;
    for (size_t i = 0; i < a.size(); ++i) m = std::max(m, std::abs(a[i] - b[i]));
    return m;
}
static int alpha(const Pixels& p, int x, int y) { return p[(static_cast<size_t>(y) * W + x) * 4 + 3]; }

// um risco torto, com lados que cortam a meio dos píxeis
static const std::vector<float> kLoop = {20.3f, 10.7f, 101.4f, 14.2f, 93.8f, 60.1f, 108.6f, 120.9f, 22.2f, 131.3f};

/** Pior diferença entre [now] e o que devia ser: [was] sem o que está no risco, e isso mesmo [dx] píxeis à direita. */
static int offBy(const Pixels& was, const Pixels& now, int dx, bool edges = true) {
    const std::vector<uint8_t> in = cut::shown(cut::trim(pdoc::Region{false, {{false, kLoop}}}, true, Xform{}, W, H), 0, 0, W, H);
    int m = 0;
    const auto half = [&](int x, int y) { const int a = x < 0 ? 0 : in[static_cast<size_t>(y) * W + x]; return a > 0 && a < 255; };
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x)
            for (int k = 0; k < 4; ++k) {
                if (!edges && (half(x, y) || half(x - dx, y))) continue;
                const size_t at = static_cast<size_t>(y) * W + x;
                const int stay = (was[at * 4 + k] * (255 - in[at]) + 127) / 255;
                const int came = x >= dx ? (was[(at - dx) * 4 + k] * in[at - dx] + 127) / 255 : 0;
                m = std::max(m, std::abs(now[at * 4 + k] - std::min(255, stay + came)));
            }
    return m;
}
static dlasso::Picked grab(Sheet& s, dlasso::Box* box = nullptr) { return dlasso::select(s.P, s.d, kLoop.data(), kLoop.size() / 2, {}, dlasso::Join::New, false, box); }

int main() {
    // ---- cada tipo de pincel, a tinta do balde, e tudo junto ----
    for (const char* brush : {"", "pencil_hb", "oil", "airbrush", "lapis.6b", "natureza.grama", "luz.fogo", "ceu.nuvens", "balde"}) {
        Sheet s;
        if (std::string(brush) == "balde") {
            const float box[] = {40, 30, 170, 30, 170, 110, 40, 110};
            CHECK(dlasso::fillInside(*s.ed, s.P, s.d, W, H, box, 4, 0xFF20A040u));
            s.ed->addStroke(s.d, line(40, 30, 170, 110));
        } else s.ed->addStroke(s.d, line(30, 60, 170, 80, brush, 24.f));
        s.ed->clearHistory();
        const Pixels before = shot(s.P, s.d);
        dlasso::Box box;
        dlasso::Picked p = grab(s, &box);
        CHECK(!p.seen.empty() && p.split());
        CHECK(box.x0 > 15.f && box.x1 < 110.f && box.y0 >= 10.f && box.y1 < 133.f);  // a caixa é a do que se leva, não a do traço todo
        CHECK(worst(before, shot(s.P, s.d)) == 0 && s.ed->undoCount() == 0);  // escolher não mexe em nada
        CHECK(dlasso::transform(*s.ed, s.P, s.d, &p, Xform::shift(180.f, 0.f)));
        CHECK(s.ed->undoCount() == 1);
        const Pixels after = shot(s.P, s.d);
        const int off = offBy(before, after, 180);
        std::printf("%-16s pior %d\n", brush[0] ? brush : "caneta", off);
        // com linha por cima de tinta, no píxel meio cortado cada uma tapa a sua metade: só aí a conta não é a mesma
        CHECK(std::string(brush) == "balde" ? offBy(before, after, 180, false) <= 1 && off < 70 : off <= 4);
        // gravar e abrir: igual
        CHECK(s.P.commit().ok);
        {
            pstore::Project Q;
            CHECK(Q.open(s.path));
            CHECK(worst(after, shot(Q, s.d)) == 0);
            Q.close();
        }
        // mil voltas depois está como no primeiro dia
        std::vector<Xform> did;
        for (int i = 0; i < 40; ++i) {
            did.push_back(Xform::around(250.f + i, 70.f, i % 2 ? 1.3f : 0.75f, 0.3f * static_cast<float>(i % 5) - 0.5f, i % 7 == 0));
            CHECK(dlasso::transform(*s.ed, s.P, s.d, &p, did.back()));
        }
        for (size_t i = did.size(); i-- > 0;) CHECK(dlasso::transform(*s.ed, s.P, s.d, &p, did[i].inverse()));
        CHECK(worst(after, shot(s.P, s.d)) <= 8);
        while (s.ed->canUndo()) CHECK(s.ed->undo());
        CHECK(worst(before, shot(s.P, s.d)) == 0);
    }

    // ---- de perto o corte é uma linha, não uma escada: a mesma conta com a folha a 8x ----
    {
        Sheet s;
        s.ed->addStroke(s.d, line(30, 60, 170, 60, "", 40.f));
        dlasso::Picked p = grab(s);
        CHECK(dlasso::transform(*s.ed, s.P, s.d, &p, Xform::shift(180.f, 0.f)));
        Xform X;
        X.scale = 8.f; X.ox = -8.f * 80.f; X.oy = -8.f * 48.f;
        const Pixels near = shot(s.P, s.d, &X);
        int soft = 0;
        for (int y = 0; y < H; ++y) {
            int row = 0;
            for (int x = 0; x < W; ++x) { const int a = alpha(near, x, y); row += a > 8 && a < 247; }
            soft = std::max(soft, row);
        }
        CHECK(alpha(near, 10, 100) == 0 && alpha(near, W - 1, 100) == 255);
        CHECK(soft <= 2);  // um ou dois píxeis de borda, com qualquer zoom
    }

    // ---- inteiro, cortado e de fora no mesmo gesto; ordem, outra vez cortado, apagar, copiar ----
    {
        Sheet s;
        s.ed->addStroke(s.d, line(40, 30, 80, 30));     // 0: dentro
        s.ed->addStroke(s.d, line(40, 60, 170, 60));    // 1: atravessa
        s.ed->addStroke(s.d, line(140, 100, 180, 100)); // 2: fora
        s.ed->clearHistory();
        const Pixels before = shot(s.P, s.d);
        dlasso::Picked p = grab(s);
        CHECK((p.seen == std::vector<size_t>{0, 1}) && !p.part[0] && p.part[1]);
        // apagar leva só o de dentro
        CHECK(dlasso::erase(*s.ed, s.P, s.d, p));
        Pixels now = shot(s.P, s.d);
        CHECK(s.strokes().size() == 2 && alpha(now, 60, 30) == 0 && alpha(now, 60, 60) == 0 && alpha(now, 130, 60) == 255 && alpha(now, 160, 100) == 255);
        CHECK(s.ed->undoCount() == 1 && s.ed->undo() && worst(before, shot(s.P, s.d)) == 0);
        // copiar não mexe no original
        dlasso::Loose clip = dlasso::loosen(s.P, s.d, p, 1);
        CHECK(clip.strokes.size() == 2 && worst(before, shot(s.P, s.d)) == 0);
        dlasso::Picked c;
        CHECK(dlasso::paste(*s.ed, s.P, s.d, clip, Xform::shift(0.f, 100.f), &c));
        now = shot(s.P, s.d);
        CHECK(alpha(now, 60, 60) == 255 && alpha(now, 60, 130) == 255 && alpha(now, 60, 160) == 255 && alpha(now, 130, 160) == 0);
        CHECK(s.ed->undo());
        // mexer no pedaço e cortá-lo outra vez
        CHECK(dlasso::transform(*s.ed, s.P, s.d, &p, Xform::shift(180.f, 0.f)));
        CHECK(!p.split() && p.seen.size() == 2);
        const std::vector<float> again = {230, 40, 250, 40, 250, 80, 230, 80};
        dlasso::Picked q = dlasso::select(s.P, s.d, again.data(), 4);
        CHECK(q.seen.size() == 1 && q.split());
        CHECK(dlasso::transform(*s.ed, s.P, s.d, &q, Xform::shift(0.f, 80.f)));
        now = shot(s.P, s.d);
        CHECK(alpha(now, 240, 60) == 0 && alpha(now, 225, 60) == 255 && alpha(now, 255, 60) == 255 && alpha(now, 240, 140) == 255 && alpha(now, 225, 140) == 0);
        // o que está escondido não se apanha: nem com o laço, nem com um toque, nem com a borracha de traços
        const std::vector<float> hole = {45, 50, 85, 50, 85, 70, 45, 70};
        CHECK(dlasso::select(s.P, s.d, hole.data(), 4).seen.empty());
        CHECK(dlasso::selectAt(s.P, s.d, 60, 60, 6.f).empty() && !dlasso::selectAt(s.P, s.d, 130, 60, 6.f).empty());
        const float at[2] = {60, 60}, on[2] = {130, 60};
        CHECK(derase::hit(s.P, s.d, at, 1, 4.f).empty() && derase::hit(s.P, s.d, on, 1, 4.f).size() == 1);
        while (s.ed->canUndo()) CHECK(s.ed->undo());
    }

    // ---- borrachas: o apagado continua apagado nos dois lados ----
    {
        Sheet s;
        s.ed->addStroke(s.d, line(30, 60, 170, 60, "", 30.f));
        pdoc::Stroke rub = line(30, 60, 170, 60, "", 8.f);
        rub.erase = true;
        s.ed->addStroke(s.d, rub);
        const Pixels before = shot(s.P, s.d);
        dlasso::Picked p = grab(s);
        CHECK(p.seen.size() == 1 && p.split());
        CHECK(dlasso::transform(*s.ed, s.P, s.d, &p, Xform::shift(180.f, 0.f)));
        const int off = offBy(before, shot(s.P, s.d), 180);
        CHECK(off <= 4);
        // só a parte apagada: não há lá nada para apanhar
        const std::vector<float> gap = {120, 58, 150, 58, 150, 62, 120, 62};
        CHECK(dlasso::select(s.P, s.d, gap.data(), 4).seen.empty());
    }

    // ---- juntar, tirar, e traços inteiros ----
    {
        Sheet s;
        s.ed->addStroke(s.d, line(20, 60, 340, 60));
        s.ed->clearHistory();
        const std::vector<float> a = {40, 40, 100, 40, 100, 80, 40, 80}, b = {80, 40, 160, 40, 160, 80, 80, 80}, c = {60, 40, 70, 40, 70, 80, 60, 80};
        dlasso::Picked p = dlasso::select(s.P, s.d, a.data(), 4);
        dlasso::Box box;
        p = dlasso::select(s.P, s.d, b.data(), 4, p, dlasso::Join::Add, false, &box);
        CHECK(p.seen.size() == 1 && std::fabs(box.x0 - 40.f) < 1.f && std::fabs(box.x1 - 160.f) < 1.f);
        p = dlasso::select(s.P, s.d, c.data(), 4, p, dlasso::Join::Take);
        CHECK(p.seen.size() == 1);
        CHECK(dlasso::transform(*s.ed, s.P, s.d, &p, Xform::shift(0.f, 80.f)));
        Pixels now = shot(s.P, s.d);
        for (const int x : {45, 55, 75, 90, 105, 155}) CHECK(alpha(now, x, 60) == 0 && alpha(now, x, 140) == 255);
        for (const int x : {30, 65, 170, 300}) CHECK(alpha(now, x, 60) == 255 && alpha(now, x, 140) == 0);
        CHECK(s.ed->undoCount() == 1 && s.ed->undo());
        // tirar a um traço escolhido por inteiro
        dlasso::Picked whole;
        dlasso::tap(&whole, 0, true);
        whole = dlasso::select(s.P, s.d, a.data(), 4, whole, dlasso::Join::Take);
        CHECK(whole.seen.size() == 1 && whole.split());
        CHECK(dlasso::transform(*s.ed, s.P, s.d, &whole, Xform::shift(0.f, 80.f)));
        now = shot(s.P, s.d);
        CHECK(alpha(now, 70, 60) == 255 && alpha(now, 70, 140) == 0 && alpha(now, 200, 60) == 0 && alpha(now, 200, 140) == 255);
        CHECK(s.ed->undo());
        // traços inteiros: só com metade dentro
        CHECK(dlasso::select(s.P, s.d, a.data(), 4, {}, dlasso::Join::New, true).seen.empty());
        const std::vector<float> most = {10, 40, 250, 40, 250, 80, 10, 80};
        p = dlasso::select(s.P, s.d, most.data(), 4, {}, dlasso::Join::New, true);
        CHECK(p.seen.size() == 1 && !p.split());
        CHECK(dlasso::select(s.P, s.d, most.data(), 4, p, dlasso::Join::Take, true).seen.empty());
    }

    // ---- o balde não vaza por uma linha cortada que ficou no sítio, e a parede vai com o pedaço que saiu ----
    {
        Sheet s;
        for (const pdoc::Stroke& e : {line(130, 40, 230, 40, "", 0.3f), line(230, 40, 230, 160, "", 0.3f), line(230, 160, 130, 160, "", 0.3f), line(130, 160, 130, 40, "", 0.3f)}) s.ed->addStroke(s.d, e);
        const auto area = [&]() {
            const std::vector<uint8_t> m = dfill::region(dfill::flatten(s.P, s.d, W, H), W, H, 180, 100, FillParams{});
            return std::count(m.begin(), m.end(), uint8_t{1});
        };
        const auto closed = area();
        CHECK(closed > 8000 && closed < 14000);
        const std::vector<float> side = {220, 80, 240, 80, 240, 120, 220, 120};
        dlasso::Picked p = dlasso::select(s.P, s.d, side.data(), 4);
        CHECK(p.seen.size() == 1 && p.split() && dlasso::split(*s.ed, s.P, s.d, &p));
        const auto cut = area();
        CHECK(std::abs(static_cast<long>(cut - closed)) < 40);  // cortada mas no sítio
        CHECK(dlasso::transform(*s.ed, s.P, s.d, &p, Xform::shift(60.f, 0.f)));
        const std::vector<uint32_t> walls = dfill::flatten(s.P, s.d, W, H);
        const auto wall = [&](int x, int y) { return walls[static_cast<size_t>(y) * W + x] != 0 || walls[static_cast<size_t>(y) * W + x - 1] != 0; };
        CHECK(wall(230, 60) && !wall(230, 100) && wall(290, 100) && !wall(290, 60) && wall(230, 140));
    }

    // ---- a linha do dedo: passa pelos pontos, guarda os cantos e arredonda as curvas ----
    {
        const std::vector<float> box = {0, 0, 50, 0, 100, 0, 100, 50, 100, 100, 0, 100};
        CHECK(cut::smooth(box, 0.1f) == box);
        std::vector<float> ring;
        for (int i = 0; i < 12; ++i) { ring.push_back(100.f + 80.f * std::cos(i * 0.5f)); ring.push_back(100.f + 80.f * std::sin(i * 0.5f)); }
        const std::vector<float> round = cut::smooth(ring, 0.05f);
        CHECK(round.size() > ring.size() * 2);
        float far = 0.f;
        for (size_t i = 0; i < round.size(); i += 2) far = std::max(far, std::fabs(std::hypot(round[i] - 100.f, round[i + 1] - 100.f) - 80.f));
        CHECK(far < 1.5f);  // com retas afastava-se 2,5
    }
    if (!fails) std::printf("studio_cut_test OK\n");
    return fails ? 1 : 0;
}
