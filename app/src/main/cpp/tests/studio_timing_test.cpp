// O tempo de cada camada (normal, loop, livre) e as operações com vários frames seguidos: no documento, no disco, na sessão e na exportação.
#include <cstdio>
#include <set>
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
    {   // nenhuma camada espera por outra
        pdoc::Doc d;
        d.layers = {layer(1, {90}, 0, 1, 0, 1), layer(2, {10, 11, 12}, pdoc::TimeLoop, 2), layer(3, {20, 21}), layer(4, {30, 31}, pdoc::TimeFree, 1, 4)};
        d.layers[3].tail = pdoc::TailEmpty;
        CHECK(d.length() == 6);
        CHECK(seen(d, 0, 6) == (Ids{90, 90, 90, 90, 90, 90}));               // o cenário vê-se desde o primeiro
        CHECK(seen(d, 1, 7) == (Ids{10, 11, 12, 10, 11, 12, -1}));
        CHECK(seen(d, 2, 4) == (Ids{20, 21, 21, 21}));                       // com um loop ao lado, começa na mesma no primeiro
        CHECK(seen(d, 3, 7) == (Ids{-1, -1, -1, -1, 30, 31, -1}));
        const Ids before = seen(d, 2, 40);
        d.layers[1].frames.push_back(13);                                    // o ciclo cresceu, as repetições também: as outras ficam iguais
        d.layers[1].repeats = 9;
        CHECK(d.length() == 36 && seen(d, 2, 40) == before && d.startOf(d.layers[2]) == 0 && d.startOf(d.layers[3]) == 4);
        d.layers[1].repeats = 0;                                             // até ao fim não estica a animação
        CHECK(d.length() == 6 && d.drawingAt(d.layers[1], 5) == 11 && seen(d, 2, 40) == before);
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
        CHECK(ghosts(0, 2) == (Ids{21}) && ghosts(1, 2) == (Ids{20}));
        d.layers[0].frames = {10};
        CHECK(ghosts(0, 1).empty());
    }

    {   // "Manter": como apagar uma palavra aos bocados. Cada frame continua do anterior, e mexer num não toca nos de trás
        const std::string file = tmp("k");
        app::Session k;
        CHECK(k.create(file, 400, 300, 12));
        k.setViewport(500, 400);
        k.render();
        int64_t at = 1000;
        const auto lay = [&](int i) -> const pdoc::Layer& { return k.document().layers[static_cast<size_t>(i)]; };
        const auto ink = [&](int l, int f) { const auto d = k.document().drawings.find(k.document().drawingAt(lay(l), f)); return d == k.document().drawings.end() ? size_t{0} : d->second.strokes.size(); };
        const auto inks = [&](int l, int n) { std::vector<size_t> o; for (int f = 0; f < n; ++f) o.push_back(ink(l, f)); return o; };
        using Counts = std::vector<size_t>;
        const auto rub = [&](float x) { k.tool = app::Tool::Eraser; k.eraserWidth = 20.f; k.pointer(app::Down, 1, x, 60, 0.7f, at); for (int i = 1; i <= 8; ++i) k.pointer(app::Move, 1, x, 60 + 20.f * static_cast<float>(i), 0.7f, at += 8); k.pointer(app::Up, 1, x, 220, 0.7f, at += 8); at += 600; k.tool = app::Tool::Pen; };
        const int word = k.layer();
        line(k, 100, at); line(k, 120, at); line(k, 140, at);
        // desligado, um frame novo nasce em branco, como sempre
        CHECK(k.addFrame() && ink(word, 1) == 0 && k.undo());
        CHECK(!k.keeps() && k.keepDrawing(word, true) && !k.keepDrawing(word, true) && k.keeps());
        for (int f = 1; f <= 4; ++f) {
            CHECK(k.addFrame() && k.frame() == f && ink(word, f) == 3u + static_cast<size_t>(f - 1));  // já lá está o que se via
            rub(150.f + 30.f * static_cast<float>(f));
        }
        CHECK(inks(word, 5) == (Counts{3, 4, 5, 6, 7}) && std::set<int64_t>(lay(word).frames.begin(), lay(word).frames.end()).size() == 5);
        // o que se apagou vê-se na casca: o de trás ainda o tem
        bool behind = false;
        for (const auto& g : dcomp::Compositor::onionGhosts(k.document(), 4, 1, 0)) behind = behind || g.drawing == lay(word).frames[3];
        CHECK(behind);
        CHECK(k.undo() && inks(word, 5) == (Counts{3, 4, 5, 6, 6}) && k.redo());
        // sem botão nenhum: noutra camada mais comprida vai-se para a frente, e a palavra muda daí em diante
        CHECK(k.addLayer());
        const int eye = k.layer();
        k.setFrame(0);
        for (int f = 1; f < 9; ++f) CHECK(k.addFrame());
        CHECK(!k.keeps() && inks(eye, 9) == Counts(9, 0) && k.length() == 9);
        k.setLayer(word); k.setFrame(6);
        const Ids own = lay(word).frames;
        const uint64_t steps = k.revision();
        k.pointer(app::Down, 1, 200, 60, 0.7f, at); k.pointer(app::Move, 1, 200, 80, 0.7f, at += 8);  // pousa um dedo e logo outro: era para mexer a vista
        k.pointer(app::Down, 2, 300, 60, 0.7f, at += 8);
        CHECK(!k.strokeActive() && lay(word).frames == own && k.document().drawings.size() == 1 + 5 + 9 && k.revision() >= steps);
        k.pointer(app::Up, 2, 300, 60, 0.7f, at += 8); k.pointer(app::Up, 1, 200, 80, 0.7f, at += 8); at += 600;
        rub(260);
        CHECK(inks(word, 9) == (Counts{3, 4, 5, 6, 7, 7, 8, 8, 8}) && lay(word).frames.size() == 7 && k.length() == 9 && k.frame() == 6);
        CHECK(k.undo() && lay(word).frames == own && k.redo() && ink(word, 8) == 8);  // a cópia e o traço são um só passo
        k.setLayer(word);
        // no meio de um desenho que dura: os de trás ficam, os da frente mudam
        k.setFrame(0);
        CHECK(k.holdStep(1) && k.holdStep(1) && k.holdStep(1) && inks(word, 6) == (Counts{3, 3, 3, 3, 4, 5}));
        k.setFrame(2);
        line(k, 180, at);
        CHECK(inks(word, 6) == (Counts{3, 3, 4, 4, 4, 5}) && lay(word).frames[2] == lay(word).frames[3] && lay(word).frames[0] == lay(word).frames[1]);
        k.setFrame(3);
        CHECK(k.bucketAt(330, 200) && inks(word, 6) == (Counts{3, 3, 4, 5, 4, 5}) && k.undo() && inks(word, 6) == (Counts{3, 3, 4, 4, 4, 5}) && lay(word).frames[2] == lay(word).frames[3]);
        // o laço também mexe só no deste frame
        k.setLayer(word); k.setFrame(3);
        CHECK(k.pickAll() && k.picked() && k.mirrorPicked() && k.picked() && lay(word).frames[2] != lay(word).frames[3] && k.document().drawings.at(lay(word).frames[2]).strokes[0].place.identity() && !k.document().drawings.at(lay(word).frames[3]).strokes[0].place.identity());
        CHECK(k.undo() && lay(word).frames[2] == lay(word).frames[3]);
        k.setLayer(word); k.setFrame(3);
        CHECK(k.pickAll() && k.erasePicked() && ink(word, 3) == 0 && ink(word, 2) == 4 && k.undo() && ink(word, 3) == 4);
        k.setLayer(word); k.setFrame(3);
        CHECK(k.pickAll());
        {   // arrastar o que se escolheu, e desistir a meio com outro dedo
            const Ids was = lay(word).frames;
            const auto hold = [&](bool give) {
                k.pointer(app::Down, 1, 240, 125, 0.7f, at += 600);
                for (int i = 1; i <= 6; ++i) k.pointer(app::Move, 1, 240.f + 6.f * static_cast<float>(i), 125, 0.7f, at += 8);
                k.render();
                if (give) { k.pointer(app::Cancel, 1, 276, 125, 0.7f, at += 8); at += 600; } else k.pointer(app::Up, 1, 276, 125, 0.7f, at += 8);
            };
            hold(true);
            CHECK(lay(word).frames == was && k.picked());
            hold(false);
            CHECK(lay(word).frames != was && lay(word).frames[2] == was[2] && k.picked() && k.undo() && lay(word).frames == was);
        }
        k.tool = app::Tool::Pen;
        // "Novo" à esquerda e à direita, no painel, também continuam; antes do primeiro não há de onde
        k.setLayer(word); k.setFrame(0);
        CHECK(k.newFrame(0) && ink(word, 0) == 0 && k.undo() && k.newFrame(4) && ink(word, 4) == 4 && k.undo());
        // num loop, continua dentro do ciclo
        k.setLayer(word);
        CHECK(k.timeLayer(word, pdoc::TimeLoop, 0, 0));
        // guarda-se com o projeto; desligar não muda nada do que está feito
        const Ids all = lay(word).frames;
        CHECK(k.save(true));
        k.close();
        CHECK(k.open(file) && lay(word).keep && !lay(eye).keep && lay(word).frames == all && lay(word).timing == pdoc::TimeLoop);
        CHECK(k.keepDrawing(word, false) && lay(word).frames == all && k.undo() && k.keeps(word));
        // no cenário também
        CHECK(k.keepDrawing(0, true) && lay(0).kind == 1);
        k.setLayer(0); k.setFrame(0); line(k, 220, at);
        k.setFrame(4); line(k, 240, at);
        CHECK(inks(0, 6) == (Counts{1, 1, 1, 1, 2, 2}));
        k.close();
        ::unlink(file.c_str());
        pdoc::Layer l = layer(5, {1}), back = l;
        const size_t plain = pdoc::encodeLayer(l).size();
        l.keep = true;
        CHECK(pdoc::encodeLayer(l).size() > plain && pdoc::decodeLayer(pdoc::encodeLayer(l), &back) && back.keep && pdoc::decodeLayer(pdoc::encodeLayer(layer(5, {1})), &back) && !back.keep);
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
        CHECK(s.timeLayer(loop, pdoc::TimeLoop, 2, 0) && s.length() == 6);
        s.setFrame(0);
        CHECK(s.localFrame() == 0 && s.document().drawingAt(lay(ink), 0) == before[0]);  // o loop não a empurra
        // desenhar numa repetição muda o frame do ciclo, sem criar nenhum
        s.setLayer(loop);
        s.setFrame(4);
        CHECK(!s.holdable() && s.document().drawingAt(lay(s.layer()), s.frame()) == lay(loop).frames[1]);
        line(s, 150, t);
        CHECK(strokes(loop, 1) == 1 && lay(loop).frames.size() == 3 && s.document().drawingAt(lay(loop), 1) == s.document().drawingAt(lay(s.layer()), s.frame()));
        // um frame novo numa repetição entra no ciclo; as outras esperam mais
        CHECK(s.addFrame() && lay(loop).frames.size() == 4 && s.frame() == 6 && s.localFrame() == 2 && lay(ink).frames == before);
        CHECK(s.removeFrame() && s.frame() == 5 && s.length() == 6 && s.undo() && s.redo());
        CHECK(s.timeLayer(ink, pdoc::TimeFree, 1, 8));
        s.setFrame(6);
        line(s, 170, t);
        CHECK(s.takeRefused() && s.refusal() == "O loop acaba no frame 6");
        s.setLayer(ink);  // uma camada livre ainda não começou: não se desenha nem se acrescenta, e diz-se porquê
        const uint64_t was = s.revision();
        line(s, 120, t);
        CHECK(s.takeRefused() && s.refusal() == "A camada começa no frame 9" && s.revision() == was && !s.addFrame() && s.takeRefused() && lay(ink).frames == before);
        s.setLayer(loop);
        CHECK(s.undo());
        // exportar vê o mesmo que o ecrã
        const auto takes = out::takesOf(s.document());
        int all = 0;
        for (const auto& k : takes) all += k.hold;
        CHECK(all == s.length() && cover::shownAt(s.document(), 1, lay(loop)) == lay(loop).frames[1] && cover::shownAt(s.document(), 4, lay(loop)) == lay(loop).frames[1] && cover::shownAt(s.document(), 6, lay(loop)) < 0);
        // livre: começa onde se quer, e mexer nela não mexe nas outras
        CHECK(s.timeLayer(ink, pdoc::TimeFree, 1, 2) && s.document().startOf(lay(ink)) == 2);
        s.setLayer(ink); s.setFrame(2);
        const Ids others = lay(loop).frames;
        CHECK(s.addFrame() && s.frame() == 3 && lay(loop).frames == others);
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
        // numa camada livre o frame acompanha o sítio dela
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
