// O tempo de cada camada (normal, loop, independente) e as operações com vários frames seguidos: no documento, no disco, na sessão e na exportação.
#include <cstdio>
#include <string>
#include <unistd.h>
#include <vector>
#include "studio_cover.hpp"
#include "studio_dcomp.hpp"
#include "studio_export.hpp"
using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)
using Ids = std::vector<int64_t>;

static pdoc::Layer layer(int64_t id, Ids frames, int32_t timing = 0, int32_t repeats = 1, int32_t start = 0, int32_t kind = 0) {
    pdoc::Layer l;
    l.id = id; l.name = "L"; l.kind = kind; l.frames = frames; l.drawingIds = frames; l.timing = timing; l.repeats = repeats; l.start = start;
    return l;
}
static Ids seen(const pdoc::Doc& d, size_t l, int n) { Ids o; for (int t = 0; t < n; ++t) o.push_back(d.drawingAt(d.layers[l], t)); return o; }
static std::string tmp(const char* n) { return std::string("/tmp/studio_timing_") + n + "_" + std::to_string(::getpid()) + ".anp"; }
static void line(app::Session& s, float y, int64_t& t) {
    s.pointer(app::Down, 1, 150, y, 0.7f, t);
    for (int i = 1; i <= 12; ++i) s.pointer(app::Move, 1, 150 + 15.f * i, y, 0.7f, t += 8);
    s.pointer(app::Up, 1, 330, y, 0.7f, t += 8);
    t += 600;
}

int main() {
    {   // quem espera por quem
        pdoc::Doc d;
        d.layers = {layer(1, {90}, 0, 1, 0, 1), layer(2, {10, 11, 12}, pdoc::TimeLoop, 2), layer(3, {20, 21}), layer(4, {30, 31}, pdoc::TimeFree, 1, 4)};
        d.layers[3].tail = pdoc::TailEmpty;
        CHECK(d.delay() == 6 && d.length() == 8);
        CHECK(seen(d, 0, 8) == (Ids{90, 90, 90, 90, 90, 90, 90, 90}));       // o cenário vê-se desde o primeiro
        CHECK(seen(d, 1, 8) == (Ids{10, 11, 12, 10, 11, 12, -1, -1}));
        CHECK(seen(d, 2, 8) == (Ids{-1, -1, -1, -1, -1, -1, 20, 21}));
        CHECK(seen(d, 3, 8) == (Ids{-1, -1, -1, -1, 30, 31, -1, -1}));
        d.layers[1].frames.push_back(13);                                    // o ciclo cresceu: o atraso também
        CHECK(d.delay() == 8 && d.length() == 10 && d.startOf(d.layers[3]) == 4);
        d.layers.push_back(layer(5, {40, 41, 42}, pdoc::TimeLoop, 5));       // vale o maior; os loops não esperam uns pelos outros
        CHECK(d.delay() == 15 && d.drawingAt(d.layers[4], 0) == 40 && d.drawingAt(d.layers[1], 0) == 10);
        d.layers[1].repeats = d.layers[4].repeats = 0;                       // até ao fim: ninguém espera
        CHECK(d.delay() == 0 && d.length() == 6 && d.drawingAt(d.layers[2], 0) == 20 && d.drawingAt(d.layers[4], 5) == 42);
        d.layers[4].visible = false; d.layers[4].repeats = 2;                // esconder um loop não muda o tempo dos outros
        CHECK(d.delay() == 6);
        d.sceneLength = 40;
        CHECK(d.length() == 40 && d.drawingAt(d.layers[1], 39) == 13);
        CHECK(d.drawingAt(d.layers[1], -1) == -1);
    }
    {   // no disco: uma camada normal grava-se tal como antes, e as antigas abrem como normais
        const pdoc::Layer plain = layer(7, {1, 2}), loop = layer(8, {1, 2}, pdoc::TimeLoop, 0), free = layer(9, {1}, pdoc::TimeFree, 1, 11);
        const auto old = pdoc::encodeLayer(plain);
        CHECK(old.size() == 8 + 4 + 1 + 4 + 4 + 1 + 4 + 4 + 16 + 4 + 16);
        pdoc::Layer l = loop;
        CHECK(pdoc::decodeLayer(old, &l) && l.timing == 0 && l.repeats == 1 && l.start == 0 && l.frames == plain.frames);
        CHECK(pdoc::decodeLayer(pdoc::encodeLayer(loop), &l) && l.timing == pdoc::TimeLoop && l.repeats == 0);
        CHECK(pdoc::decodeLayer(pdoc::encodeLayer(free), &l) && l.timing == pdoc::TimeFree && l.start == 11);
        pdoc::Layer wild = loop; wild.timing = 77; wild.repeats = 1 << 30; wild.start = -5;
        CHECK(pdoc::decodeLayer(pdoc::encodeLayer(wild), &l) && l.timing == 0 && l.repeats == pdoc::kMostRepeats && l.start == 0);
    }
    {   // a casca dá a volta dentro do ciclo, e só nele
        pdoc::Doc d;
        d.layers = {layer(1, {10, 11, 12}, pdoc::TimeLoop, 2), layer(2, {20, 21})};
        const auto ghosts = [&](int64_t t, int64_t of) { Ids o; for (const auto& g : dcomp::Compositor::onionGhosts(d, t, 1, 1)) if (g.layerId == of) o.push_back(g.drawing); return o; };
        CHECK(ghosts(0, 1) == (Ids{12, 11}) && ghosts(2, 1) == (Ids{11, 10}) && ghosts(3, 1) == (Ids{12, 11}));
        CHECK(ghosts(6, 2) == (Ids{21}) && ghosts(7, 2) == (Ids{20}));
        d.layers[0].frames = {10};
        CHECK(ghosts(0, 1).empty());
    }

    const std::string path = tmp("a");
    app::Session s;
    CHECK(s.create(path, 400, 300, 12));
    s.setViewport(500, 400);
    s.render();
    int64_t t = 1000;
    const auto lay = [&](int i) -> const pdoc::Layer& { return s.document().layers[static_cast<size_t>(i)]; };
    const auto strokes = [&](int l, int f) { return s.document().drawings.at(lay(l).frames[static_cast<size_t>(f)]).strokes.size(); };
    {   // uma camada de loop com 3 frames e outra normal por cima
        const int loop = s.layer();
        CHECK(s.addFrame() && s.addFrame() && lay(loop).frames.size() == 3);
        CHECK(s.addLayer());
        const int ink = s.layer();
        line(s, 100, t);
        CHECK(strokes(ink, 0) == 0 || s.frame() == 2);
        s.setFrame(0);
        const Ids before = lay(ink).frames;
        CHECK(s.timeLayer(loop, pdoc::TimeLoop, 2, 0) && s.length() == 6 + static_cast<int>(before.size()));
        // antes de começar não se desenha nem se acrescenta: diz-se porquê
        s.setFrame(1);
        const uint64_t was = s.revision();
        line(s, 120, t);
        CHECK(s.takeRefused() && s.refusal() == "A camada começa no frame 7" && s.revision() == was && !s.addFrame() && s.takeRefused() && lay(ink).frames == before);
        s.setFrame(6);
        CHECK(s.localFrame() == 0 && s.document().drawingAt(lay(s.layer()), s.frame()) == before[0]);
        // desenhar numa repetição muda o frame do ciclo, sem criar nenhum
        s.setLayer(loop);
        s.setFrame(4);
        CHECK(!s.holdable() && s.document().drawingAt(lay(s.layer()), s.frame()) == lay(loop).frames[1]);
        line(s, 150, t);
        CHECK(strokes(loop, 1) == 1 && lay(loop).frames.size() == 3 && s.document().drawingAt(lay(loop), 1) == s.document().drawingAt(lay(s.layer()), s.frame()));
        // um frame novo numa repetição entra no ciclo; as outras esperam mais
        CHECK(s.addFrame() && lay(loop).frames.size() == 4 && s.document().delay() == 8 && s.frame() == 6 && s.localFrame() == 2);
        CHECK(s.removeFrame() && s.frame() == 5 && s.document().delay() == 6 && s.undo() && s.redo());
        s.setFrame(6);
        line(s, 170, t);
        CHECK(s.takeRefused() && s.refusal() == "O loop acaba no frame 6");
        // exportar vê o mesmo que o ecrã
        const auto takes = out::takesOf(s.document());
        int all = 0;
        for (const auto& k : takes) all += k.hold;
        CHECK(all == s.length() && cover::shownAt(s.document(), 1, lay(loop)) == lay(loop).frames[1] && cover::shownAt(s.document(), 4, lay(loop)) == lay(loop).frames[1] && cover::shownAt(s.document(), 6, lay(loop)) < 0);
        // independente: começa onde se quer, e mexer nela não mexe nas outras
        CHECK(s.timeLayer(ink, pdoc::TimeFree, 1, 2) && s.document().startOf(lay(ink)) == 2);
        s.setLayer(ink); s.setFrame(2);
        const Ids others = lay(loop).frames;
        CHECK(s.addFrame() && s.frame() == 3 && lay(loop).frames == others && s.document().delay() == 6);
        CHECK(s.undo() && s.undo() && lay(ink).timing == pdoc::TimeNormal && s.redo() && lay(ink).start == 2 && lay(ink).timing == pdoc::TimeFree);
        CHECK(!s.timeLayer(0, pdoc::TimeLoop, 1, 0) || lay(0).kind == 0);  // o cenário não muda de tempo
        CHECK(s.save(true));
        app::Session again;
        const std::string twin = tmp("b");
        (void)twin;
        s.close();
        CHECK(again.open(path) && again.document().layers[static_cast<size_t>(loop)].repeats == 2 && again.document().layers[static_cast<size_t>(ink)].start == 2);
        again.close();
    }
    ::unlink(path.c_str());

    const std::string other = tmp("c");
    {   // vários frames de uma vez
        app::Session k;
        CHECK(k.create(other, 400, 300, 12));
        k.setViewport(500, 400);
        const int me = k.layer();
        const auto mine = [&]() -> const pdoc::Layer& { return k.document().layers[static_cast<size_t>(me)]; };
        const auto count = [&](size_t f) { return k.document().drawings.at(mine().frames[f]).strokes.size(); };
        for (int i = 0; i < 4; ++i) CHECK(k.addFrame());
        for (int f = 0; f < 5; ++f) { k.setFrame(f); for (int n = 0; n <= f; ++n) line(k, 90.f + 12.f * static_cast<float>(n), t); }  // o frame f tem f + 1 traços
        std::vector<Ids> rest;
        for (int i = 0; i < k.layerCount(); ++i) rest.push_back(k.document().layers[static_cast<size_t>(i)].frames);
        const auto alone = [&] { for (int i = 0; i < k.layerCount(); ++i) if (i != me && k.document().layers[static_cast<size_t>(i)].frames != rest[static_cast<size_t>(i)]) return false; return true; };
        const Ids was = mine().frames;
        const size_t drawings = k.document().drawings.size();
        // 5 frames, copiam-se os 5 para o fim: 10
        CHECK(k.copyFrames(0, 4, 5) && mine().frames.size() == 10 && k.frame() == 5 && alone());
        for (size_t f = 0; f < 5; ++f) CHECK(mine().frames[f] == was[f] && mine().frames[f + 5] != was[f] && count(f + 5) == f + 1);
        line(k, 200, t);
        CHECK(count(5) == 2 && count(0) == 1);  // a cópia é independente
        CHECK(k.undo() && k.undo() && mine().frames == was && k.document().drawings.size() == drawings && k.redo() && mine().frames.size() == 10 && count(9) == 5 && k.undo());
        // no meio insere e empurra
        CHECK(k.copyFrames(3, 4, 1) && mine().frames.size() == 7 && mine().frames[0] == was[0] && count(1) == 4 && count(2) == 5 && mine().frames[3] == was[1] && k.undo());
        // um desenho seguro por vários frames continua um só na cópia
        k.setFrame(1);
        CHECK(k.holdStep(1) && k.holdStep(1) && k.copyFrames(0, 4, 6));
        const Ids held = mine().frames;
        CHECK(held[7] == held[8] && held[8] == held[9] && held[7] != held[1] && held[6] != held[7] && held[10] != held[9] && k.undo());
        CHECK(k.undo() && k.undo() && mine().frames == was);
        // levar para a frente e para trás
        CHECK(k.moveFrames(0, 1, 4) && mine().frames == (Ids{was[2], was[3], was[0], was[1], was[4]}) && k.frame() == 2 && k.undo() && mine().frames == was);
        CHECK(k.moveFrames(3, 4, 0) && mine().frames == (Ids{was[3], was[4], was[0], was[1], was[2]}) && k.frame() == 0 && k.undo());
        CHECK(!k.moveFrames(1, 2, 1) && !k.moveFrames(1, 2, 3) && !k.copyFrames(1, 9, 0) && !k.copyFrames(0, 1, 6) && !k.removeFrames(4, 5) && !k.removeFrames(-1, 2) && mine().frames == was);
        // apagar alguns, e apagar todos
        CHECK(k.removeFrames(1, 3) && mine().frames == (Ids{was[0], was[4]}) && mine().drawingIds.size() == 2 && k.document().drawings.size() == drawings - 3 && k.undo() && mine().frames == was && count(3) == 4);
        CHECK(k.removeFrames(0, 4) && mine().frames.size() == 1 && count(0) == 0 && k.undo() && mine().frames == was && k.redo() && mine().frames.size() == 1 && k.undo() && count(4) == 5 && alone());
        // numa camada independente o frame acompanha o sítio dela
        CHECK(k.timeLayer(me, pdoc::TimeFree, 1, 7) && k.copyFrames(0, 1, 5) && k.frame() == 12 && k.localFrame() == 5);
        CHECK(k.save(true));
        const Ids kept = mine().frames;
        k.close();
        CHECK(k.open(other) && mine().frames == kept && count(6) == 2);
        k.close();
    }
    ::unlink(other.c_str());
    if (fails) { std::printf("%d falhas\n", fails); return 1; }
    std::printf("studio_timing_test OK\n");
    return 0;
}
