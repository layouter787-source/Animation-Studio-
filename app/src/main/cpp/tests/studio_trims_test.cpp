// Recortar, máscaras, curvas, misturar, camada de ajuste e congelar, sem ecrã.
#include <cstdio>

#include "studio_cover.hpp"
using namespace studio;
static int fails = 0;
#define CHECK(x) do { if (!(x)) { std::printf("FALHA linha %d: %s\n", __LINE__, #x); ++fails; } } while (0)

static film::Part flat(uint32_t rgb) { film::Part p; p.plain = true; p.rgb = rgb; return p; }
static std::vector<uint8_t> paint(film::Scene c, int w, int h) {
    c.w = static_cast<float>(w); c.h = static_cast<float>(h);
    cover::Shot s;
    s.scene = std::move(c);
    std::vector<uint8_t> px(static_cast<size_t>(w * h * 4), 255);
    cover::paintFilm(s, px.data(), w * 4, w, h);
    return px;
}

int main() {
    // a curva passa pelos pontos, não faz barriga e a direito não muda nada
    {
        const grade::Bend b = grade::tidy(grade::Bend{{255, 255}, {128, 200}, {0, 0}, {128, 10}});
        CHECK(b.size() == 3 && b[1].x == 128);
        for (const grade::Dot& d : b) CHECK(std::fabs(grade::bent(b, d.x / 255.f) - d.y / 255.f) < 1e-4f);
        float last = -1.f;
        for (int i = 0; i <= 100; ++i) { const float y = grade::bent(grade::Bend{{0, 0}, {60, 10}, {70, 240}, {255, 255}}, i / 100.f); CHECK(y >= last - 1e-5f); last = y; }
        CHECK(grade::tidy(grade::Bend{{0, 0}, {100, 100}, {255, 255}}).empty());
        grade::Grade g;
        CHECK(g.still());
        g.curves[0] = {{0, 255}, {255, 0}};
        CHECK(!g.still() && g.curved());
        float c[3] = {1.f, 0.25f, 0.f};
        grade::Colours of(g);
        of(c);
        CHECK(std::fabs(c[0]) < 1e-3f && std::fabs(c[1] - 0.75f) < 1e-3f && std::fabs(c[2] - 1.f) < 1e-3f);
    }
    // cada forma deixa ver o meio e tapa o canto; ao contrário, o contrário
    for (int m = 1; m < film::kMasks; ++m) for (const bool out : {false, true}) {
        constexpr int W = 120, H = 80;
        std::vector<float> px(W * H * 4, 1.f);
        fx::Live l;
        l.kind = fx::kMasking; l.force = 1.f; l.time = static_cast<float>(m); l.size = out ? 1.f : 0.f;
        l.more = {0.f, 0.1f, 0.3f, 0.3f, 0.f, 0.f};
        fx::Where at;
        at.in.w = at.in.iw = W; at.in.h = at.in.ih = H;
        fx::apply({l}, at, px, 0, 0, W, H);
        const float mid = px[(38 * W + 60) * 4 + 3], low = px[(78 * W + 4) * 4 + 3];
        if (m != 4) CHECK(mid == (out ? 0.f : 1.f));
        CHECK(low == (out ? 1.f : 0.f));
        if (m == 4) CHECK(px[(3 * W + 4) * 4 + 3] == (out ? 0.f : 1.f));
    }
    // recortar tira só o que se pediu
    {
        std::vector<float> px(100 * 100 * 4, 1.f);
        fx::Live l;
        l.kind = fx::kCropping; l.force = 1.f; l.more = {0.1f, 0.2f, 0.3f, 0.4f};
        fx::Where at;
        at.in.w = at.in.iw = at.in.h = at.in.ih = 100;
        fx::apply({l}, at, px, 0, 0, 100, 100);
        float all = 0.f;
        for (size_t i = 3; i < px.size(); i += 4) all += px[i];
        CHECK(std::fabs(all - 60 * 40) < 2.f);
        const film::Crop c = film::tidy(film::Crop{0.9f, -1.f, 0.9f, 0.5f});
        CHECK(c.l + c.r <= 0.951f && c.t == 0.f && c.b == 0.5f);
    }
    // uma camada de ajuste muda tudo o que está por baixo e nada do que está por cima
    {
        film::Scene c;
        film::Part coat;
        coat.coat = true; coat.grade.curves[0] = {{0, 255}, {255, 0}};
        c.parts = {flat(0x204060), coat};
        std::vector<uint8_t> px = paint(c, 40, 30);
        CHECK(std::abs(px[0] - (255 - 0x20)) <= 1 && std::abs(px[1] - (255 - 0x40)) <= 1 && std::abs(px[2] - (255 - 0x60)) <= 1 && px[3] == 255);
        c.parts[1].opacity = 0.5f;
        px = paint(c, 40, 30);
        CHECK(std::abs(px[0] - 127) <= 2);
        c.parts.push_back(flat(0x102030));
        px = paint(c, 40, 30);
        CHECK(px[0] == 0x10 && px[1] == 0x20 && px[2] == 0x30);
    }
    // congelar: o resto fica para depois, a imagem parada não anda e guarda-se tudo
    {
        film::Film f;
        f.lanes.resize(3);
        film::Piece v;
        v.id = 1; v.kind = film::Video; v.source = 7; v.length = v.total = film::kRate * 4; v.speed = 2000; v.length = film::kRate * 2; v.video.voice = 3; v.video.spoken = v.total;
        motion::put(v.move, 0, {0, 0, 1, 0, 1}); motion::put(v.move, 240, {100, 0, 1, 0, 0.5f});
        v.effects = {fx::fresh(0)};
        CHECK(film::insert(f, 0, v));
        CHECK(film::freeze(f, 1, film::kRate, film::kRate * 3, 2, 3, 320, 180));
        const auto& P = f.lanes[0].pieces;
        CHECK(P.size() == 3 && P[0].id == 1 && P[1].id == 2 && P[2].id == 3 && f.length() == film::kRate * 5);
        CHECK(P[1].still == film::kRate * 2 && P[1].video.voice < 0 && P[1].move.empty() && std::fabs(P[1].base.dx - 50.f) < 1.f && P[1].opacity == 75);
        CHECK(film::shownAt(P[1], P[1].start) == film::shownAt(P[1], P[1].end() - 1) && P[2].from == film::kRate * 2);
        CHECK(!film::freeze(f, 2, P[1].start + 5, film::kRate, 8, 9, 0, 0));
        CHECK(film::freeze(f, 1, 0, film::kRate, 10, 11, 320, 180) && f.lanes[0].pieces[0].id == 10 && f.lanes[0].pieces.size() == 4);
        film::Piece coat;
        coat.id = 20; coat.kind = film::Coat; coat.length = film::kRate;
        CHECK(!film::insert(f, 0, coat) && film::insert(f, 1, coat) && !film::move(f, 20, 0, 0) && film::pieceOf(f, 20));
        film::Piece* p = film::pieceOf(f, 3);
        p->crop = {0.1f, 0, 0, 0.2f}; p->mask.shape = 3; p->mask.soft = 40; p->mask.out = true; p->mask.angle = 0.4f; p->mode = style::Screen; p->grade.curves[2] = {{0, 9}, {255, 200}};
        film::Film g;
        const std::vector<uint8_t> all = film::encode(f);
        CHECK(film::decode(all, &g) && film::encode(g) == all);
        const film::Piece* q = film::pieceOf(g, 3);
        CHECK(q && q->crop == p->crop && q->mask == p->mask && q->mode == p->mode && q->grade == p->grade && film::pieceOf(g, 2)->still == film::kRate * 2);
        // cortado a meio não rebenta
        for (size_t n = 0; n < all.size(); n += 7) film::decode(std::vector<uint8_t>(all.begin(), all.begin() + static_cast<std::ptrdiff_t>(n)), &g);
        film::Film plain;
        plain.lanes.resize(1);
        CHECK(film::encode(plain)[0] == 1);  // o que não usa nada disto grava-se como dantes
    }
    if (!fails) std::printf("studio_trims_test OK\n");
    return fails ? 1 : 0;
}
