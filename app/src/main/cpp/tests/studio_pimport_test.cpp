#include <cstdio>
#include <string>
#include <unistd.h>
#include "studio_pimport.hpp"
using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

// Ficheiro como o Kotlin o escrevia; a 2.ª camada tem as chaves fora de ordem (como os ficheiros do org.json).
static const char* kSample =
    R"({"v":1,"id":"p1","name":"Anima\u00e7\u00e3o \"x\"","fps":12,"w":1920,"h":1080,"created":1700000000000,"modified":1700000100000,)"
    R"("type":"RIGGED","nextId":30,"currentFrame":1,"frameIds":[1,2,3],"layers":[)"
    R"({"id":5,"name":"Camada 1","kind":"DRAWING","opacity":80,"visible":true,"drawings":[)"
    R"({"id":10,"strokes":[)"
    R"({"c":-16777216,"w":4.5,"e":false,"t":0.6,"k":1.0,"p":[1.0,2.0,3.5,4.5],"q":[0.5,1.0],"tm":[0.0,16.5]},)"
    R"({"c":-65536,"w":8,"e":true,"t":0.3,"k":0.5,"b":"oil","m":1,"p":[0,0,1,1],"f":{"x":3,"y":4,"w":5,"h":6,"u":2.0,"r":[1,2,3]}})"
    R"(]},{"id":11,"strokes":[]}],"cels":[[1,10],[2,10],[3,11]]},)"
    R"({"cels":[[1,20]],"visible":false,"kind":"SCENERY","name":"Fundo","opacity":100,"id":6,"drawings":[)"
    R"({"strokes":[{"c":255,"w":2,"e":false,"t":0.6,"k":1,"p":[5,5],"i":{"w":1,"h":1,"png":"iVBORw0KGgo=","m":[1,0,0,1,10,20]}}],"id":20}]}]})";

static std::string slurpStr(const std::string& p) { (void)p; return {}; }

int main() {
    (void)slurpStr;
    const std::string sample = kSample;
    const pimport::Result r = pimport::importJson(sample.data(), sample.size());
    CHECK(r.ok && !r.recovered);
    CHECK(r.doc.frameIds == (std::vector<int64_t>{1, 2, 3}));
    CHECK(r.doc.currentFrame == 1 && r.doc.nextId == 30);
    CHECK(r.doc.meta.at("name") == "Animação \"x\"" && r.doc.meta.at("fps") == "12" && r.doc.meta.at("type") == "RIGGED");
    CHECK(r.doc.meta.at("created") == "1700000000000" && r.doc.meta.at("importedFrom") == "json1");
    CHECK(r.doc.layers.size() == 2 && r.doc.layers[0].id == 5 && r.doc.layers[1].id == 6);
    CHECK(r.doc.layers[0].opacity == 80 && r.doc.layers[0].kind == 0 && r.doc.layers[0].visible);
    CHECK(r.doc.layers[1].kind == 1 && !r.doc.layers[1].visible && r.doc.layers[1].name == "Fundo");
    CHECK(r.doc.layers[0].cels.size() == 3 && r.doc.layers[0].cels[2].drawingId == 11);
    CHECK(r.doc.layers[1].cels.size() == 1 && r.doc.layers[1].cels[0].drawingId == 20);
    const pdoc::Drawing& d10 = r.doc.drawings.at(10);
    CHECK(d10.strokes.size() == 2);
    const pdoc::Stroke& s0 = d10.strokes[0];
    CHECK(s0.color == 0xFF000000u && s0.width == 4.5f && s0.pts.size() == 2);
    CHECK(s0.pts[0].x == 1.f && s0.pts[0].y == 2.f && s0.pts[1].x == 3.5f && s0.pts[1].y == 4.5f);
    CHECK(s0.pts[0].p == 0.5f && s0.pts[1].p == 1.f && s0.pts[0].t == 0.f && s0.pts[1].t == 16.5f);
    const pdoc::Stroke& s1 = d10.strokes[1];
    CHECK(s1.color == 0xFFFF0000u && s1.erase && s1.mode == 1 && s1.brush == "oil" && s1.hardness == 0.5f);
    CHECK(s1.pts[1].p == 1.f && s1.pts[1].t == 0.f);  // sem "q"/"tm": pressão 1, tempo 0
    CHECK(s1.fillBlob > 0 && s1.imageBlob == -1);
    pimport::FillBlob fb;
    CHECK(pimport::decodeFill(r.blobs.at(s1.fillBlob), &fb) && fb.x == 3 && fb.y == 4 && fb.w == 5 && fb.h == 6 && fb.unit == 2.f);
    CHECK(fb.runs == (std::vector<int32_t>{1, 2, 3}));
    const pdoc::Stroke& si = r.doc.drawings.at(20).strokes[0];
    CHECK(si.imageBlob > 0);
    pimport::ImageBlob ib;
    CHECK(pimport::decodeImage(r.blobs.at(si.imageBlob), &ib) && ib.w == 1 && ib.h == 1 && ib.m[4] == 10.f && ib.m[5] == 20.f);
    CHECK(ib.png == (std::vector<uint8_t>{0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A}));
    CHECK(r.droppedImages == 0 && r.strokes == 3);

    // ---- vai para o diário e volta igual ----
    {
        const std::string path = "/tmp/studio_pimport_test_" + std::to_string(::getpid()) + ".bin";
        std::remove(path.c_str());
        pfile::Journal j;
        CHECK(j.open(path, true));
        pdoc::Saver sv;
        std::string err;
        CHECK(pimport::writeToJournal(r, j, sv, &err));
        j.close();
        pfile::Journal k;
        CHECK(k.open(path, false));
        pdoc::Doc back;
        const pdoc::LoadReport lr = pdoc::load(k, &back);
        CHECK(lr.ok && lr.badRecords == 0 && lr.missingDrawings == 0);
        CHECK(pdoc::canonical(back) == pdoc::canonical(r.doc));
        std::vector<uint8_t> v;
        CHECK(k.read(pfile::Blob, static_cast<uint64_t>(si.imageBlob), &v) && v == r.blobs.at(si.imageBlob));
        std::remove(path.c_str());
    }

    // ---- ficheiro cortado em todos os comprimentos: nunca rebenta; o que devolve é coerente ----
    size_t secondLayerAt = sample.find(",{\"cels\"");
    CHECK(secondLayerAt != std::string::npos);
    for (size_t len = 0; len <= sample.size(); ++len) {
        const pimport::Result t = pimport::importJson(sample.data(), len);
        if (!t.ok) continue;
        CHECK(!t.doc.frameIds.empty() && !t.doc.layers.empty());
        for (const pdoc::Layer& l : t.doc.layers) {
            for (int64_t id : l.drawingIds) CHECK(t.doc.drawings.count(id) == 1);
            for (const pdoc::Cel& c : l.cels) CHECK(t.doc.drawings.count(c.drawingId) == 1);
        }
        for (const auto& kv : t.doc.drawings)
            for (const pdoc::Stroke& s : kv.second.strokes) {
                CHECK(s.fillBlob < 0 || t.blobs.count(s.fillBlob) == 1);
                CHECK(s.imageBlob < 0 || t.blobs.count(s.imageBlob) == 1);
            }
        CHECK(t.doc.currentFrame >= 0 && t.doc.currentFrame < static_cast<int32_t>(t.doc.frameIds.size()));
        if (len < sample.size()) CHECK(t.recovered || len + 1 >= sample.size());
    }
    {
        const pimport::Result t = pimport::importJson(sample.data(), secondLayerAt);  // cortado entre as duas camadas
        CHECK(t.ok && t.recovered && t.doc.layers.size() == 1 && t.doc.layers[0].id == 5);
        CHECK(t.doc.layers[0].drawingIds.size() == 2 && t.doc.drawings.at(10).strokes.size() == 2 && t.doc.layers[0].cels.size() == 3);
        CHECK(t.doc.frameIds.size() == 3 && t.doc.meta.at("name") == "Animação \"x\"");
    }
    {   // sem a lista de quadros e sem cels (cortado cedo): reconstruídos pela ordem dos desenhos
        const std::string cut =
            R"({"v":1,"id":"a","layers":[{"id":1,"name":"L","kind":"DRAWING","drawings":[{"id":4,"strokes":[]},{"id":5,"strokes":[{"c":1,"w":2,"p":[1,2)";
        const pimport::Result t = pimport::importJson(cut.data(), cut.size());
        CHECK(t.ok && t.recovered);
        CHECK(t.doc.frameIds == (std::vector<int64_t>{1, 2}));
        CHECK(t.doc.layers[0].cels.size() == 2 && t.doc.layers[0].cels[0].drawingId == 4 && t.doc.layers[0].cels[1].drawingId == 5);
    }
    {   // ids de desenho repetidos entre camadas: cada camada fica com o seu
        const std::string dup =
            R"({"v":1,"id":"a","nextId":8,"currentFrame":0,"frameIds":[1],"layers":[)"
            R"({"id":1,"name":"A","kind":"DRAWING","drawings":[{"id":7,"strokes":[{"c":1,"w":1,"p":[1,1]}]}],"cels":[[1,7]]},)"
            R"({"id":2,"name":"B","kind":"DRAWING","drawings":[{"id":7,"strokes":[{"c":2,"w":1,"p":[2,2]},{"c":3,"w":1,"p":[3,3]}]}],"cels":[[1,7]]}]})";
        const pimport::Result t = pimport::importJson(dup.data(), dup.size());
        CHECK(t.ok && !t.recovered && t.doc.drawings.size() == 2);
        const int64_t a = t.doc.layers[0].cels[0].drawingId, b = t.doc.layers[1].cels[0].drawingId;
        CHECK(a != b && t.doc.drawings.at(a).strokes.size() == 1 && t.doc.drawings.at(b).strokes.size() == 2);
        CHECK(t.doc.nextId > a && t.doc.nextId > b);
    }
    {   // base64 estragado: a imagem não entra, o resto sim
        const std::string bad =
            R"({"v":1,"id":"a","nextId":3,"currentFrame":0,"frameIds":[1],"layers":[{"id":1,"name":"A","kind":"DRAWING",)"
            R"("drawings":[{"id":2,"strokes":[{"c":1,"w":1,"p":[1,1],"i":{"w":1,"h":1,"png":"@@@@","m":[1,0,0,1,0,0]}}]}],"cels":[[1,2]]}]})";
        const pimport::Result t = pimport::importJson(bad.data(), bad.size());
        CHECK(t.ok && t.droppedImages == 1 && t.doc.drawings.at(2).strokes.size() == 1 && t.doc.drawings.at(2).strokes[0].imageBlob == -1);
    }
    {   // o que não é projeto é recusado sem estragar nada
        const char* junk[] = {"", "nada", "{}", "[1,2", "{\"v\":2,\"frameIds\":[1],\"layers\":[]}", "{\"v\":1}", "{\"v\":1,\"frameIds\":[1],\"layers\":[]}"};
        for (const char* s : junk) CHECK(!pimport::importJson(s, std::strlen(s)).ok);
        std::string deep(5000, '[');
        const std::string d2 = "{\"x\":" + deep;
        CHECK(!pimport::importJson(d2.data(), d2.size()).ok);
    }
    {   // fallback preenche o cabeçalho perdido
        const std::string cut = R"({"layers":[{"id":1,"name":"L","kind":"DRAWING","drawings":[{"id":4,"strokes":[]}],"cels":[[1,4]]}],"frameIds":[1])";
        const pimport::Result t = pimport::importJson(cut.data(), cut.size(), {{"name", "Salvo"}, {"fps", "24"}});
        CHECK(t.ok && t.recovered && t.doc.meta.at("name") == "Salvo" && t.doc.meta.at("fps") == "24");
    }
    if (fails) { std::printf("%d falhas\n", fails); return 1; }
    std::printf("studio_pimport_test OK\n");
    return 0;
}
