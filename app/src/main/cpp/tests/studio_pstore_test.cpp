#include <cstdio>
#include <cstring>
#include <string>
#include <unistd.h>
#include "studio_pstore.hpp"
using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

static uint64_t fsize(const std::string& p) {
    FILE* f = std::fopen(p.c_str(), "rb");
    if (!f) return 0;
    fseeko(f, 0, SEEK_END);
    const uint64_t n = static_cast<uint64_t>(ftello(f));
    std::fclose(f);
    return n;
}
static bool exists(const std::string& p) { FILE* f = std::fopen(p.c_str(), "rb"); if (f) std::fclose(f); return f != nullptr; }
static std::vector<uint8_t> slurp(const std::string& p) {
    std::vector<uint8_t> out;
    FILE* f = std::fopen(p.c_str(), "rb");
    if (!f) return out;
    uint8_t b[4096]; size_t n;
    while ((n = std::fread(b, 1, sizeof b, f)) > 0) out.insert(out.end(), b, b + n);
    std::fclose(f);
    return out;
}

static void addPlain(pstore::Project& p, int n, float seed) {
    std::vector<float> xy(2 * n), pr(n), tm(n);
    for (int i = 0; i < n; ++i) { xy[2 * i] = i + seed; xy[2 * i + 1] = i * 0.5f - seed; pr[i] = 0.3f + (i % 3) * 0.3f; tm[i] = i * 8.f; }
    pstore::StrokeIn s;
    s.color = 0xFF112233u; s.width = 5.f; s.brush = "oil";
    s.xy = xy.data(); s.pressure = pr.data(); s.time = tm.data(); s.n = static_cast<size_t>(n);
    CHECK(p.addStroke(s));
}

int main() {
    const std::string dir = "/tmp/studio_pstore_test_" + std::to_string(::getpid());
    CHECK(::system(("mkdir -p " + dir).c_str()) == 0);
    const std::string path = dir + "/p.anp";

    // ---- criar, entregar, gravar ----
    std::vector<uint8_t> png(300000);
    for (size_t i = 0; i < png.size(); ++i) png[i] = static_cast<uint8_t>(i * 31 + 7);
    {
        pstore::Project p;
        CHECK(p.create(path));
        p.setMeta("id", "abc"); p.setMeta("name", "Teste\nlinha"); p.setMeta("fps", "12"); p.setMeta("w", "1280"); p.setMeta("h", "720");
        p.setMeta("created", "1"); p.setMeta("modified", "2"); p.setMeta("type", "TRADITIONAL");
        p.setScene(0, 3, 40);
        pdoc::Layer a; a.id = 1; a.name = "A"; a.frames = {10, 11, 10}; a.drawingIds = {10, 11}; a.tail = pdoc::TailEmpty;
        pdoc::Layer b; b.id = 2; b.name = "B"; b.frames = {12}; b.drawingIds = {12};
        p.setLayer(0, a); p.setLayer(1, b);
        p.beginDrawing(10); addPlain(p, 50, 1.f);
        {   // traço com preenchimento e imagem
            std::vector<float> xy = {1, 2};
            const int32_t fill[] = {3, 4, 5, 6, 0x40000000, 1, 2, 3};  // unit = 2.0f
            const float img[] = {1, 1, 1, 0, 0, 1, 10, 20};
            pstore::StrokeIn s; s.xy = xy.data(); s.n = 1;
            s.fill = fill; s.fillLen = 8;
            s.png = png.data(); s.pngLen = png.size(); s.img = img;
            CHECK(p.addStroke(s));
        }
        p.endDrawing();
        p.beginDrawing(11); addPlain(p, 5, 2.f); p.endDrawing();
        p.beginDrawing(12); p.endDrawing();
        pstore::CommitStats st = p.commit();
        CHECK(st.ok && st.records >= 7 && !st.compacted);
        std::map<std::string, std::string> info;
        CHECK(pstore::Project::readInfo(path, &info) && info["id"] == "abc" && info["name"] == "Teste linha" && info["fps"] == "12");
        p.close();
    }
    uint64_t base = 0;
    {
        pstore::Project p;
        CHECK(p.open(path) && p.badRecords() == 0 && p.missingDrawings() == 0);
        CHECK(p.doc.layers.size() == 2 && p.doc.layers[0].frames == (std::vector<int64_t>{10, 11, 10}) && p.doc.length() == 3);
        CHECK(p.doc.nextId == 40 && p.doc.drawings.size() == 3);
        pstore::StrokeOut so;
        CHECK(p.strokeAt(10, 0, &so) && so.s.pts.size() == 50 && so.s.pts[4].t == 32.f && so.s.brush == "oil" && so.s.pts[1].p == 0.6f);
        CHECK(p.strokeAt(10, 1, &so) && so.hasFill && so.hasImage);
        CHECK(so.fill.x == 3 && so.fill.w == 5 && so.fill.unit == 2.f && so.fill.runs == (std::vector<int32_t>{1, 2, 3}));
        CHECK(so.image.png == png && so.image.m[4] == 10.f && so.image.m[5] == 20.f && so.image.w == 1);
        CHECK(!p.strokeAt(10, 2, &so) && !p.strokeAt(99, 0, &so));
        base = fsize(path);

        // ---- gravação incremental: um desenho pequeno novo não regrava a imagem ----
        p.beginDrawing(11); addPlain(p, 5, 3.f); addPlain(p, 5, 4.f); p.endDrawing();
        pstore::CommitStats st = p.commit();
        CHECK(st.ok && st.records == 1 && fsize(path) - base < 2000);
        // ...e reentregar o desenho com a imagem não regrava a imagem (blob por conteúdo)
        {
            p.beginDrawing(10);
            addPlain(p, 50, 1.f);
            std::vector<float> xy = {1, 2};
            const int32_t fill[] = {3, 4, 5, 6, 0x40000000, 1, 2, 3};
            const float img[] = {1, 1, 1, 0, 0, 1, 10, 20};
            pstore::StrokeIn s; s.xy = xy.data(); s.n = 1; s.fill = fill; s.fillLen = 8;
            s.png = png.data(); s.pngLen = png.size(); s.img = img;
            CHECK(p.addStroke(s));
            p.endDrawing();
            const uint64_t before = fsize(path);
            st = p.commit();
            CHECK(st.ok && fsize(path) - before < 5000);
        }
        // apagar um desenho
        p.keepDrawings({10, 11});
        p.setLayer(1, [] { pdoc::Layer b; b.id = 2; b.name = "B2"; b.frames = {-1}; return b; }());
        st = p.commit();
        CHECK(st.ok);
        p.close();
    }
    {
        pstore::Project p;
        CHECK(p.open(path) && p.doc.drawings.size() == 2 && p.doc.layers[1].name == "B2" && p.missingDrawings() == 0);
        pstore::StrokeOut so;
        CHECK(p.strokeAt(10, 1, &so) && so.hasImage && so.image.png == png);
    }

    // ---- compactação (limiares baixos) ----
    {
        pstore::Project p;
        CHECK(p.open(path));
        p.compactMinBytes = 1000;
        p.compactFactor = 1;
        for (int i = 0; i < 40; ++i) { p.beginDrawing(11); addPlain(p, 200, static_cast<float>(i)); p.endDrawing(); p.commit(); }
        const uint64_t big = fsize(path);
        CHECK(exists(path + ".bak"));  // houve pelo menos uma compactação
        p.close();
        pstore::Project q;
        CHECK(q.open(path) && q.doc.drawings.size() == 2 && q.missingDrawings() == 0);
        pstore::StrokeOut so;
        CHECK(q.strokeAt(11, 0, &so) && so.s.pts.size() == 200 && so.s.pts[0].x == 39.f);
        CHECK(q.strokeAt(10, 1, &so) && so.hasImage);  // a imagem em uso sobrevive ao descarte de blobs
        CHECK(big <= q.journal().index().liveBytes() * 11 / 10 + 8192);  // ficou do tamanho do que está vivo, sem as 40 versões
    }

    // ---- importar JSON v1 e diário ----
    {
        const std::string json =
            R"({"v":1,"id":"old","name":"Velho","fps":24,"w":640,"h":360,"created":5,"modified":6,"type":"TRADITIONAL","nextId":9,"currentFrame":0,)"
            R"("frameIds":[1,2],"layers":[{"id":3,"name":"L","kind":"DRAWING","opacity":100,"visible":true,"drawings":[{"id":4,"strokes":[{"c":-1,"w":2,"p":[1,2,3,4]}]}],"cels":[[1,4],[2,4]]}]})";
        const std::string dest = dir + "/imp.anp";
        std::string err;
        std::vector<uint8_t> bytes(json.begin(), json.end());
        auto p = pstore::Project::importBytes(bytes, dest, {}, &err);
        CHECK(p && p->doc.meta.at("name") == "Velho" && p->doc.length() == 2 && p->doc.layers[0].frames == (std::vector<int64_t>{4, 4}));
        p->close();
        pstore::Project q;
        CHECK(q.open(dest) && q.doc.drawings.at(4).strokes[0].pts.size() == 2 && q.doc.drawings.at(4).strokes[0].color == 0xFFFFFFFFu);
        q.close();
        // um diário de fora (copiado) abre; lixo não
        const std::string dest2 = dir + "/imp2.anp";
        auto r = pstore::Project::importBytes(slurp(dest), dest2, {}, &err);
        CHECK(r && r->doc.meta.at("id") == "old");
        r->close();
        auto bad = pstore::Project::importBytes(std::vector<uint8_t>{'n', 'a', 'd', 'a'}, dir + "/imp3.anp", {}, &err);
        CHECK(!bad && !err.empty() && !exists(dir + "/imp3.anp"));
        std::vector<uint8_t> broken = slurp(dest);
        broken.resize(broken.size() / 2);
        auto cut = pstore::Project::importBytes(broken, dir + "/imp4.anp", {}, &err);
        CHECK(!cut || cut->doc.drawings.size() <= 1);  // cortado: abre no último estado completo ou recusa; nunca rebenta
    }

    // ---- ficheiro estragado a meio não é tocado ----
    {
        std::vector<uint8_t> b = slurp(path);
        b[b.size() / 2] ^= 0x55;
        const std::string bad = dir + "/bad.anp";
        FILE* f = std::fopen(bad.c_str(), "wb");
        std::fwrite(b.data(), 1, b.size(), f);
        std::fclose(f);
        pstore::Project p;
        const bool opened = p.open(bad);
        CHECK(!opened || p.doc.layers.size() >= 1);
        CHECK(slurp(bad) == b || opened);  // se recusou, o ficheiro ficou como estava
    }
    CHECK(::system(("rm -rf " + dir).c_str()) == 0);
    if (fails) { std::printf("%d falhas\n", fails); return 1; }
    std::printf("studio_pstore_test OK\n");
    return 0;
}
