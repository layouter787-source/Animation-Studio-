#include <cstdio>
#include <string>
#include <unistd.h>
#include "studio_dedit.hpp"
using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

static pdoc::Stroke mk(float x, uint32_t color = 0xFF112233u) {
    pdoc::Stroke s;
    s.color = color;
    s.pts = {{x, 0, 1, 0}, {x + 5, 5, 0.5f, 8}};
    return s;
}
static size_t strokesOf(pstore::Project& p, int64_t id) { auto it = p.doc.drawings.find(id); return it == p.doc.drawings.end() ? 9999 : it->second.strokes.size(); }

int main() {
    const std::string path = "/tmp/studio_dedit_test_" + std::to_string(::getpid()) + ".anp";
    pstore::Project p;
    CHECK(p.create(path));
    dedit::Editor ed(&p);
    std::vector<int64_t> changed;
    ed.onDrawingChanged = [&](int64_t id) { changed.push_back(id); };

    // camadas independentes
    const int64_t l1 = ed.addLayer(0, "Camada 1");
    CHECK(l1 > 0);
    CHECK(p.doc.layers.size() == 1 && p.doc.layers[0].frames.size() == 1);
    for (int i = 0; i < 3; ++i) CHECK(ed.insertFrame(0, p.doc.layers[0].frames.size()) > 0);
    CHECK(p.doc.layers[0].frames.size() == 4);
    CHECK(p.doc.length() == 4);
    const int64_t l2 = ed.addLayer(1, "Camada 2");
    CHECK(l2 > 0 && p.doc.layers.size() == 2);
    CHECK(p.doc.layers[1].frames.size() == 1);  // nasce com 1 frame
    CHECK(p.doc.layers[0].frames.size() == 4);
    CHECK(p.doc.layers[1].tail == pdoc::TailHold);
    CHECK(ed.insertFrame(1, 1) > 0);
    CHECK(p.doc.layers[1].frames.size() == 2);
    CHECK(p.doc.layers[0].frames.size() == 4);  // a camada 1 não mexeu
    CHECK(p.doc.length() == 4);

    // desfazer/refazer uma operação de estrutura
    CHECK(ed.undo());
    CHECK(p.doc.layers[1].frames.size() == 1 && p.doc.layers[0].frames.size() == 4);
    CHECK(ed.redo());
    CHECK(p.doc.layers[1].frames.size() == 2);
    CHECK(ed.undo());

    // traços
    const int64_t d0 = p.doc.layers[0].frames[0];
    ed.clearHistory();
    CHECK(!ed.canUndo() && !ed.canRedo());
    CHECK(ed.addStroke(d0, mk(1)));
    CHECK(ed.addStroke(d0, mk(2)));
    CHECK(ed.addStroke(d0, mk(3)));
    CHECK(strokesOf(p, d0) == 3);
    CHECK(ed.removeStrokes(d0, {0, 2}));
    CHECK(strokesOf(p, d0) == 1 && p.doc.drawings[d0].strokes[0].pts[0].x == 2);
    CHECK(ed.undo());
    CHECK(strokesOf(p, d0) == 3 && p.doc.drawings[d0].strokes[0].pts[0].x == 1 && p.doc.drawings[d0].strokes[2].pts[0].x == 3);
    CHECK(ed.undo());
    CHECK(strokesOf(p, d0) == 2);
    CHECK(ed.redo());
    CHECK(strokesOf(p, d0) == 3);
    // ação nova limpa o refazer
    CHECK(ed.undo());
    CHECK(ed.canRedo());
    CHECK(ed.addStroke(d0, mk(9)));
    CHECK(!ed.canRedo());
    CHECK(!ed.addStroke(424242, mk(1)));
    CHECK(!ed.removeStrokes(d0, {77}));

    // grupos: um só passo
    const size_t before = ed.undoCount();
    ed.beginGroup();
    ed.addStroke(d0, mk(20));
    ed.addStroke(d0, mk(21));
    ed.beginGroup();
    ed.addStroke(d0, mk(22));
    ed.endGroup();
    CHECK(ed.undoCount() == before);
    ed.endGroup();
    CHECK(ed.undoCount() == before + 1);
    const size_t n = strokesOf(p, d0);
    CHECK(ed.undo());
    CHECK(strokesOf(p, d0) == n - 3);
    CHECK(ed.redo());
    CHECK(strokesOf(p, d0) == n);

    // duplicar, expor, apagar e mover frames
    const size_t f0 = p.doc.layers[0].frames.size();
    const int64_t dup = ed.duplicateFrame(0, 0);
    CHECK(dup > 0 && p.doc.layers[0].frames.size() == f0 + 1 && p.doc.layers[0].frames[1] == dup);
    CHECK(strokesOf(p, dup) == strokesOf(p, d0));
    CHECK(ed.addStroke(dup, mk(50)));  // independente do original
    CHECK(strokesOf(p, dup) == strokesOf(p, d0) + 1);
    CHECK(ed.exposeFrame(0, 0));
    CHECK(p.doc.layers[0].frames[1] == d0 && p.doc.layers[0].frames[0] == d0);
    CHECK(ed.removeFrame(0, 1));  // ainda há outra exposição de d0: o desenho fica
    CHECK(p.doc.drawings.count(d0) == 1);
    CHECK(ed.removeFrame(0, 1));  // duplicado: desaparece
    CHECK(p.doc.drawings.count(dup) == 0);
    CHECK(ed.undo());
    CHECK(p.doc.drawings.count(dup) == 1 && strokesOf(p, dup) == strokesOf(p, d0) + 1);
    CHECK(ed.redo());
    CHECK(p.doc.drawings.count(dup) == 0);
    CHECK(ed.moveFrame(0, 0, 2));
    CHECK(ed.undo());
    CHECK(p.doc.layers[0].frames[0] == d0);
    CHECK(!ed.removeFrame(1, 5));
    CHECK(ed.insertFrame(9, 0) == -1);

    // propriedades da camada
    const std::string nm = "Fundo";
    const int32_t op = 150, tl = 2;
    const bool vis = false;
    dedit::Editor::Props pr;
    pr.name = &nm; pr.opacity = &op; pr.visible = &vis; pr.tail = &tl;
    CHECK(ed.setLayerProps(1, pr));
    CHECK(p.doc.layers[1].name == "Fundo" && p.doc.layers[1].opacity == 100 && !p.doc.layers[1].visible && p.doc.layers[1].tail == pdoc::TailLoop);
    CHECK(ed.undo());
    CHECK(p.doc.layers[1].name == "Camada 2" && p.doc.layers[1].visible && p.doc.layers[1].tail == pdoc::TailHold);
    CHECK(ed.redo());

    // camadas: mover, apagar e voltar
    CHECK(ed.moveLayer(1, 0));
    CHECK(p.doc.layers[0].id == l2);
    CHECK(ed.undo());
    CHECK(p.doc.layers[0].id == l1);
    const int64_t gone = p.doc.layers[1].frames[0];
    CHECK(ed.addStroke(gone, mk(7)));
    CHECK(ed.removeLayer(1));
    CHECK(p.doc.layers.size() == 1 && p.doc.drawings.count(gone) == 0);
    CHECK(ed.undo());
    CHECK(p.doc.layers.size() == 2 && strokesOf(p, gone) == 1);
    CHECK(!ed.removeLayer(5));

    // duplicar: cópia por cima, ou só os tempos por baixo; os frames que partilham desenho continuam a partilhar
    {
        const pdoc::Doc was = p.doc;
        CHECK(ed.exposeFrame(1, 0));
        const std::vector<int64_t> f = p.doc.layers[1].frames;
        const int64_t copy = ed.duplicateLayer(1, "Cópia", false);
        CHECK(p.doc.layers.size() == 3 && p.doc.layers[2].id == copy && p.doc.layers[2].name == "Cópia");
        const std::vector<int64_t> g = p.doc.layers[2].frames;
        CHECK(g.size() == f.size() && g[0] == g[1] && g[0] != f[0]);
        CHECK(strokesOf(p, g[0]) == strokesOf(p, f[0]) && strokesOf(p, g[0]) > 0);
        CHECK(p.doc.layers[2].visible == p.doc.layers[1].visible && p.doc.layers[2].tail == p.doc.layers[1].tail);
        CHECK(ed.addStroke(g[0], mk(9)) && strokesOf(p, f[0]) + 1 == strokesOf(p, g[0]));  // independente
        CHECK(ed.undo());
        const int64_t blank = ed.duplicateLayer(1, "Cor", true);
        CHECK(p.doc.layers.size() == 4 && p.doc.layers[1].id == blank && p.doc.layers[2].frames == f);
        const std::vector<int64_t> b = p.doc.layers[1].frames;
        CHECK(b.size() == f.size() && b[0] == b[1] && strokesOf(p, b[0]) == 0);
        const size_t all = p.doc.drawings.size();
        CHECK(ed.undo() && p.doc.layers.size() == 3 && p.doc.drawings.count(b[0]) == 0);
        CHECK(ed.redo() && p.doc.drawings.size() == all && p.doc.layers[1].id == blank);
        CHECK(ed.undo() && ed.undo() && ed.undo());
        CHECK(p.doc.layers.size() == was.layers.size() && p.doc.drawings.size() == was.drawings.size() && p.doc.layers[1].frames == was.layers[1].frames);
        CHECK(ed.duplicateLayer(9, "", false) == -1);
    }

    // ids nunca se reutilizam
    const int64_t nid1 = ed.insertFrame(0, 0);
    CHECK(ed.undo());
    const int64_t nid2 = ed.insertFrame(0, 0);
    CHECK(nid2 > nid1);

    // tudo o que o editor fez é gravado e volta igual
    CHECK(!changed.empty());
    pdoc::Doc snapDoc = p.doc;
    pstore::CommitStats st = p.commit();
    CHECK(st.ok);
    p.close();
    pstore::Project q;
    CHECK(q.open(path));
    CHECK(q.doc.layers.size() == snapDoc.layers.size());
    for (size_t i = 0; i < snapDoc.layers.size(); ++i) {
        CHECK(q.doc.layers[i].frames == snapDoc.layers[i].frames);
        CHECK(q.doc.layers[i].name == snapDoc.layers[i].name);
    }
    CHECK(q.doc.drawings.size() == snapDoc.drawings.size());
    for (const auto& kv : snapDoc.drawings) {
        auto it = q.doc.drawings.find(kv.first);
        CHECK(it != q.doc.drawings.end());
        if (it != q.doc.drawings.end()) CHECK(it->second.strokes.size() == kv.second.strokes.size());
    }

    // depois de abrir, apagar um desenho e gravar não deixa o antigo
    dedit::Editor e2(&q);
    const int64_t victim = q.doc.layers[0].frames.size() > 1 ? q.doc.layers[0].frames.back() : -1;
    if (victim >= 0) {
        CHECK(e2.removeFrame(0, q.doc.layers[0].frames.size() - 1));
        CHECK(q.commit().ok);
        q.close();
        pstore::Project r;
        CHECK(r.open(path));
        CHECK(r.doc.drawings.count(victim) == 0);
        r.close();
    } else q.close();

    // limite de passos
    pstore::Project z;
    const std::string pz = path + ".z";
    CHECK(z.create(pz));
    dedit::Editor ez(&z, 5);
    ez.addLayer(0, "a");
    const int64_t dz = z.doc.layers[0].frames[0];
    for (int i = 0; i < 20; ++i) ez.addStroke(dz, mk(static_cast<float>(i)));
    CHECK(ez.undoCount() == 5);
    for (int i = 0; i < 5; ++i) CHECK(ez.undo());
    CHECK(!ez.undo());
    CHECK(strokesOf(z, dz) == 15);
    z.close();
    std::remove(path.c_str()); std::remove(pz.c_str());
    std::remove((path + ".info").c_str()); std::remove((pz + ".info").c_str());

    if (fails) { std::printf("%d falhas\n", fails); return 1; }
    std::printf("studio_dedit_test OK\n");
    return 0;
}
