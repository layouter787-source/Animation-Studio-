#include <chrono>
#include <cstdio>
#include <memory>
#include <string>
#include <unistd.h>
#include "studio_wand.hpp"
using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)
using Pixels = std::vector<uint8_t>;

static pdoc::Stroke line(float x0, float y0, float x1, float y1, uint32_t color, float width, const char* brush = "") {
    pdoc::Stroke s;
    s.color = color; s.width = width; s.taper = 0.f; s.brush = brush;
    for (int i = 0; i <= 30; ++i) s.pts.push_back({x0 + (x1 - x0) * static_cast<float>(i) / 30.f, y0 + (y1 - y0) * static_cast<float>(i) / 30.f, 1.f, static_cast<float>(i) * 8.f});
    return s;
}
struct Page {
    pstore::Project P;
    std::unique_ptr<dedit::Editor> ed;
    std::string path;
    int64_t d = -1;
    int w, h;
    Page(int W, int H) : path("/tmp/studio_wand_" + std::to_string(::getpid()) + ".anp"), w(W), h(H) {
        std::remove(path.c_str());
        CHECK(P.create(path));
        ed = std::make_unique<dedit::Editor>(&P);
        ed->addLayer(0, "L", 0);
        ed->clearHistory();
        d = P.doc.layers[0].frames[0];
    }
    ~Page() { P.close(); std::remove(path.c_str()); std::remove((path + ".info").c_str()); }
    Pixels shot() {
        canvas::Layer L(w, h);
        dpaint::paintDrawing(P, d, L);
        Pixels o(static_cast<size_t>(w) * static_cast<size_t>(h) * 4);
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) L.pixel(x, y, &o[(static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4]);
        return o;
    }
    dlasso::Picked tap(float x, float y, float loose = 0.12f, const dlasso::Picked& had = {}, dlasso::Join join = dlasso::Join::New, dlasso::Box* box = nullptr) {
        const wand::Sheet s = wand::read(P, d, w, h);
        return wand::select(P, d, s, wand::grow(s, x, y, 6.f), loose, had, join, false, box);
    }
};
static const uint8_t* at(const Pixels& p, int w, int x, int y) { return &p[(static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4]; }

int main() {
    using Seen = std::vector<size_t>;
    constexpr uint32_t kRed = 0xFFC03020u, kBlue = 0xFF2040C0u, kBlack = 0xFF101010u;
    {   // cores que se tocam: cada uma vai inteira, sem corte nem halo
        Page p(400, 300);
        p.ed->addStroke(p.d, line(40, 100, 200, 100, kRed, 40));
        p.ed->addStroke(p.d, line(200, 100, 360, 100, kBlue, 40));
        dlasso::Box box;
        const auto red = p.tap(100, 100, 0.12f, {}, dlasso::Join::New, &box);
        CHECK(red.seen == Seen{0} && !red.split());
        CHECK(std::abs(box.x0 - 20.f) < 2.f && std::abs(box.y0 - 80.f) < 2.f);
        const auto both = p.tap(300, 100, 0.12f, red, dlasso::Join::Add);
        CHECK((both.seen == Seen{0, 1}) && !both.split());
        CHECK(p.tap(300, 100, 0.12f, both, dlasso::Join::Take).seen == Seen{0});
        CHECK((p.tap(100, 100, 1.f).seen == Seen{0, 1}));    // aceita tudo o que toca
        CHECK(p.tap(100, 250).seen.empty());                 // no vazio não há nada
        CHECK(p.tap(100, 123).seen == Seen{0});              // o dedo ao lado apanha a mais perto
        const wand::Sheet s = wand::read(p.P, p.d, p.w, p.h);
        const wand::Field f = wand::grow(s, 100, 100, 6.f);
        CHECK(wand::has(s, f, red) && !wand::has(s, wand::grow(s, 300, 100, 6.f), red));
        const auto show = wand::outline(s, f, 0.12f);
        CHECK(show.size() == 1 && !show[0].off && show[0].xy.size() < 400);
    }
    {   // uma área: o vazio fechado por linhas, e o que se faz só ali
        Page p(400, 300);
        for (const auto& l : {line(100, 60, 300, 60, kBlack, 6), line(300, 60, 300, 240, kBlack, 6), line(300, 240, 100, 240, kBlack, 6), line(100, 240, 100, 60, kBlack, 6)}) p.ed->addStroke(p.d, l);
        const wand::Sheet s = wand::read(p.P, p.d, p.w, p.h);
        const wand::Field room = wand::growBlank(p.P, p.d, s, p.w, p.h, 200, 150);
        const wand::Area in = wand::area(s, room, 0.12f);
        CHECK(in.has(200, 150) && in.has(106, 66) && !in.has(100, 150) && !in.has(50, 150) && !in.has(200, 30));
        CHECK(wand::inside(p.P, p.d, in, nullptr).seen.empty());       // as linhas à volta não são de dentro
        const Pixels before = p.shot();
        const auto cut = [](const std::shared_ptr<const pdoc::Region>& r) { return std::make_shared<const pdoc::Cut>(pdoc::Cut{true, *r}); };
        CHECK(wand::fill(*p.ed, p.P, p.d, cut(in.under), p.w, p.h, kRed));
        const Pixels full = p.shot();
        int gaps = 0, leaks = 0;
        for (int y = 0; y < p.h; ++y) for (int x = 0; x < p.w; ++x) {
            const bool room_ = x > 100 && x < 300 && y > 60 && y < 240;
            if (room_ && at(full, p.w, x, y)[3] < 250) ++gaps;               // nem um fio de papel junto à linha
            if ((x < 95 || x > 305 || y < 55 || y > 245) && at(full, p.w, x, y)[3]) ++leaks;
        }
        CHECK(!gaps && !leaks && at(full, p.w, 200, 150)[0] > 150 && at(full, p.w, 100, 150)[0] < 60);
        CHECK(p.ed->undo() && p.shot() == before);
        // pintar com a área marcada só pinta lá dentro
        pdoc::Stroke k = line(20, 150, 380, 150, kBlue, 30);
        k.cuts = {cut(in.seen)};
        p.ed->addStroke(p.d, k);
        const Pixels drawn = p.shot();
        CHECK(at(drawn, p.w, 200, 150)[2] > 150 && !at(drawn, p.w, 50, 150)[3] && !at(drawn, p.w, 350, 150)[3]);
        CHECK(p.ed->undo());
        // juntar o de fora, tirar o de dentro, inverter
        const wand::Field out = wand::growBlank(p.P, p.d, s, p.w, p.h, 20, 20);
        const wand::Area both = wand::area(s, out, 0.12f, in, dlasso::Join::Add);
        CHECK(both.has(200, 150) && both.has(20, 20) && !both.has(100, 150));
        const wand::Area rest = wand::area(s, room, 0.12f, both, dlasso::Join::Take);
        CHECK(!rest.has(200, 150) && rest.has(20, 20));
        const wand::Area other = wand::inverse(in, p.w, p.h);
        CHECK(!other.has(200, 150) && other.has(100, 150) && other.has(20, 20) && wand::inside(p.P, p.d, other, nullptr).seen.size() == 4);
        const wand::Area same = wand::inverse(other, p.w, p.h);
        CHECK(same.has(200, 150) && !same.has(20, 20));
        Xform go; go.ox = 50;
        CHECK(wand::moved(in, go).has(330, 150) && !wand::moved(in, go).has(120, 150));
        // sem desenho nenhum: a folha toda
        const wand::Sheet none = wand::read(p.P, -1, p.w, p.h);
        const wand::Area all = wand::area(none, wand::growBlank(p.P, -1, none, p.w, p.h, 5, 5), 0.12f);
        CHECK(all.has(1, 1) && all.has(399, 299));
    }
    {   // a tinta falhada de um lápis ou de uma aguarela é uma só mancha
        for (const char* brush : {"pencil_hb", "oil", "airbrush", "lapis.6b", "aquarela.redondo", "luz.fogo", "ceu.nuvens"}) {
            Page p(400, 300);
            p.ed->addStroke(p.d, line(60, 60, 340, 240, 0xE0305090u, 40, brush));
            const auto got = p.tap(200, 150, 0.3f);
            if (got.seen != Seen{0} || got.split()) std::printf("%s: %zu, cortado %d\n", brush, got.seen.size(), got.split());
            CHECK(got.seen == Seen{0} && !got.split());
        }
    }
    {   // uma linha preta por cima de um traço vermelho: só a parte tocada, cortada por baixo da linha; o preto não vai
        Page p(400, 300);
        p.ed->addStroke(p.d, line(40, 150, 360, 150, kRed, 60));
        p.ed->addStroke(p.d, line(200, 40, 200, 260, kBlack, 20));
        const Pixels before = p.shot();
        auto left = p.tap(100, 150);
        CHECK(left.seen == Seen{0} && left.split());
        CHECK(wand::has(left, 0, 100, 150) && !wand::has(left, 0, 300, 150) && wand::has(left, 0, 194, 150) && !wand::has(left, 0, 206, 150));
        auto all = p.tap(300, 150, 0.12f, left, dlasso::Join::Add);
        CHECK(all.seen == Seen{0} && !all.split());  // as duas partes fazem o traço inteiro
        const auto back = p.tap(300, 150, 0.12f, all, dlasso::Join::Take);
        CHECK(back.split() && wand::has(back, 0, 100, 150) && !wand::has(back, 0, 300, 150));
        // escolher não muda nada; mexer para baixo deixa o preto e a outra parte como estavam
        CHECK(p.shot() == before);
        CHECK(dlasso::transform(*p.ed, p.P, p.d, &left, Xform::shift(0, 90)));
        const Pixels after = p.shot();
        CHECK(at(after, 400, 100, 150)[3] == 0 && at(after, 400, 100, 240)[0] > 150 && at(after, 400, 200, 150)[0] < 40);
        for (int y = 0; y < 200; ++y) for (int x = 212; x < 400; ++x) if (!std::equal(at(after, 400, x, y), at(after, 400, x, y) + 4, at(before, 400, x, y))) { CHECK(false); y = 200; break; }
    }
    {   // o que está tapado fica: por baixo do azul há uma linha que não se vê
        Page p(400, 300);
        p.ed->addStroke(p.d, line(150, 150, 250, 150, kBlack, 10));
        p.ed->addStroke(p.d, line(100, 150, 300, 150, kBlue, 80));
        CHECK(p.tap(200, 150).seen == Seen{1});
    }
    {   // um buraco: o anel vermelho à volta de um azul, desenhado como traço por cima
        Page p(400, 300);
        p.ed->addStroke(p.d, line(150, 150, 250, 150, kRed, 160));
        p.ed->addStroke(p.d, line(200, 150, 202, 150, kBlue, 40));
        const auto ring = p.tap(120, 150);
        CHECK(ring.seen == Seen{0} && !ring.split());  // o que o azul tapa vai com ele: não fica nenhum buraco
    }
    {   // depressa num desenho cheio
        Page p(1920, 1080);
        for (int i = 0; i < 200; ++i) p.ed->addStroke(p.d, line(static_cast<float>(i * 9), 50, static_cast<float>(1900 - i * 9), 1000, i % 2 ? kRed : kBlue, 12));
        const auto t0 = std::chrono::steady_clock::now();
        const wand::Sheet s = wand::read(p.P, p.d, p.w, p.h);
        const auto t1 = std::chrono::steady_clock::now();
        const wand::Field f = wand::grow(s, 100, 100, 6.f);
        const auto t2 = std::chrono::steady_clock::now();
        const auto o = wand::outline(s, f, 0.12f);
        const auto t3 = std::chrono::steady_clock::now();
        const auto got = wand::select(p.P, p.d, s, f, 0.12f);
        const auto t4 = std::chrono::steady_clock::now();
        const auto ms = [](auto a, auto b) { return std::chrono::duration<double, std::milli>(b - a).count(); };
        std::printf("ler %.0f ms, procurar %.0f, contorno %.0f, escolher %.0f (%zu traços)\n", ms(t0, t1), ms(t1, t2), ms(t2, t3), ms(t3, t4), got.seen.size());
        CHECK(!got.seen.empty() && !o.empty());
    }
    std::printf(fails ? "%d falhas\n" : "studio_wand_test OK\n", fails);
    return fails ? 1 : 0;
}
