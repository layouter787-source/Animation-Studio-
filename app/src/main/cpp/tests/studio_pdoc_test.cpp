#include <cstdio>
#include <string>
#include <unistd.h>
#include "studio_pdoc.hpp"
using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

static pdoc::Stroke stroke(int n, int seed, const char* brush = "") {
    pdoc::Stroke s;
    s.color = 0xFF000000u | static_cast<uint32_t>(seed * 977);
    s.width = 3.f + seed % 5; s.taper = 0.6f; s.hardness = 0.9f; s.erase = (seed % 7) == 0; s.mode = seed % 3;
    s.brush = brush;
    s.fillBlob = seed % 4 == 0 ? seed : -1;
    for (int i = 0; i < n; ++i) s.pts.push_back({i * 1.5f + seed, i * 0.7f - seed, 0.25f + (i % 4) * 0.25f, i * 8.f});
    return s;
}

static pdoc::Doc sample() {
    pdoc::Doc d;
    d.meta["name"] = "Minha animação";
    d.meta["fps"] = "12";
    d.meta["size"] = "1920x1080";
    d.sceneLength = 6;
    d.currentFrame = 1;
    d.nextId = 20;
    pdoc::Layer a; a.id = 1; a.name = "Cenário 1"; a.kind = 1;
    pdoc::Layer b; b.id = 2; b.name = "Camada 1"; b.opacity = 70; b.visible = false;
    pdoc::Layer c; c.id = 9; c.name = "Camada com ação"; c.opacity = 100;
    pdoc::Drawing d10; d10.id = 10; d10.strokes = {stroke(40, 1), stroke(10, 2, "oil")};
    pdoc::Drawing d11; d11.id = 11; d11.strokes = {stroke(5000, 3)};
    pdoc::Drawing d12; d12.id = 12; d12.strokes = {stroke(8, 4, "p_smoke")};
    a.frames = {10, 10, 10}; a.drawingIds = {10};
    b.frames = {11, -1, 12, 12}; b.drawingIds = {11, 12}; b.tail = pdoc::TailLoop;
    c.drawingIds = {};
    d.layers = {a, b, c};  // a ordem da pilha não é a ordem dos ids
    d.drawings[10] = d10; d.drawings[11] = d11; d.drawings[12] = d12;
    return d;
}

static uint64_t fsize(const std::string& p) {
    FILE* f = std::fopen(p.c_str(), "rb");
    if (!f) return 0;
    fseeko(f, 0, SEEK_END);
    const uint64_t n = static_cast<uint64_t>(ftello(f));
    std::fclose(f);
    return n;
}
static std::vector<uint8_t> slurp(const std::string& p) {
    std::vector<uint8_t> out;
    FILE* f = std::fopen(p.c_str(), "rb");
    if (!f) return out;
    uint8_t b[4096]; size_t n;
    while ((n = std::fread(b, 1, sizeof b, f)) > 0) out.insert(out.end(), b, b + n);
    std::fclose(f);
    return out;
}
static void spit(const std::string& p, const uint8_t* d, size_t n) {
    FILE* f = std::fopen(p.c_str(), "wb");
    if (!f) return;
    if (n) std::fwrite(d, 1, n, f);
    std::fclose(f);
}

int main() {
    const std::string path = "/tmp/studio_pdoc_test_" + std::to_string(::getpid()) + ".bin";
    std::remove(path.c_str());
    const pdoc::Doc doc = sample();

    // ---- ida e volta: tudo igual (traços com pressão e tempo, ordem das camadas, partilha de desenhos) ----
    {
        pfile::Journal j;
        CHECK(j.open(path, true));
        pdoc::Saver sv;
        pdoc::SaveResult r = sv.save(j, doc);
        CHECK(r.ok && r.records == 2 + 3 + 3);
        j.close();
        pfile::Journal k;
        CHECK(k.open(path, false));
        pdoc::Doc back;
        pdoc::LoadReport lr = pdoc::load(k, &back);
        CHECK(lr.ok && lr.badRecords == 0 && lr.missingDrawings == 0);
        CHECK(pdoc::canonical(back) == pdoc::canonical(doc));
        CHECK(back.layers.size() == 3 && back.layers[0].id == 1 && back.layers[1].id == 2 && back.layers[2].id == 9);
        CHECK(back.drawings.at(11).strokes[0].pts.size() == 5000 && back.drawings.at(11).strokes[0].pts[3].p == doc.drawings.at(11).strokes[0].pts[3].p);
        CHECK(back.meta.at("name") == "Minha animação" && back.currentFrame == 1 && back.nextId == 20);
    }

    // ---- gravação incremental: só o que mudou ----
    {
        pfile::Journal j;
        CHECK(j.open(path, false));
        pdoc::Saver sv;
        pdoc::Doc d;
        CHECK(pdoc::load(j, &d, &sv).ok);
        const uint64_t base = fsize(path);
        pdoc::SaveResult r = sv.save(j, d);                 // nada mudou
        CHECK(r.ok && r.records == 0 && fsize(path) == base);
        d.drawings[10].strokes.push_back(stroke(30, 6));    // mexe no desenho pequeno
        sv.markDrawing(10);
        r = sv.save(j, d);
        CHECK(r.ok && r.records == 1);
        CHECK(fsize(path) - base < 3000);                   // longe de reescrever o desenho grande (5000 pontos = 80 KB)
        d.sceneLength = 9; d.currentFrame = 3;              // cena: só o registo da cena
        r = sv.save(j, d);
        CHECK(r.ok && r.records == 1);
        std::swap(d.layers[0], d.layers[2]);                // reordenar camadas: só o registo dos quadros
        r = sv.save(j, d);
        CHECK(r.ok && r.records == 1);
        d.layers[1].name = "Renomeada";                     // uma camada
        r = sv.save(j, d);
        CHECK(r.ok && r.records == 1);
        // um desenho que o editor não marcou não é recodificado, mesmo que o chamador mude o conteúdo por engano
        d.drawings[11].strokes.clear();
        r = sv.save(j, d);
        CHECK(r.ok && r.records == 0);
        sv.markAll();
        r = sv.save(j, d);
        CHECK(r.ok && r.records == 1);                      // agora sim
        // apagar camada e desenho: lápides
        d.drawings.erase(12);
        d.layers.erase(d.layers.begin());
        r = sv.save(j, d);
        CHECK(r.ok && r.records >= 3);
        j.close();
        pfile::Journal k;
        CHECK(k.open(path, false));
        pdoc::Doc back;
        CHECK(pdoc::load(k, &back).ok);
        CHECK(back.drawings.size() == 2 && back.layers.size() == 2 && back.drawings.count(12) == 0);
        CHECK(pdoc::canonical(back) == pdoc::canonical(d));

        // compactar mantém o mesmo documento num ficheiro menor
        const std::string c = path + ".c";
        CHECK(k.compactTo(c));
        CHECK(fsize(c) < fsize(path));
        pfile::Journal m;
        CHECK(m.open(c, false));
        pdoc::Doc back2;
        CHECK(pdoc::load(m, &back2).ok && pdoc::canonical(back2) == pdoc::canonical(d));
        std::remove(c.c_str());
    }

    // ---- interrupção a meio de uma série de gravações: abre sempre, e é sempre um dos estados gravados ----
    {
        std::remove(path.c_str());
        std::vector<pdoc::Doc> states;
        std::vector<uint64_t> ends;
        pfile::Journal j;
        CHECK(j.open(path, true));
        pdoc::Saver sv;
        pdoc::Doc d = sample();
        for (int step = 0; step < 4; ++step) {
            if (step == 1) { d.drawings[10].strokes.push_back(stroke(12, 8)); sv.markDrawing(10); }
            if (step == 2) { d.sceneLength = 9; d.meta["fps"] = "24"; }
            if (step == 3) { d.drawings.erase(12); d.layers[1].drawingIds = {11}; d.layers[1].frames = {11, -1}; }
            CHECK(sv.save(j, d).ok);
            states.push_back(d);
            ends.push_back(j.index().committedEnd);
        }
        j.close();
        const std::vector<uint8_t> bytes = slurp(path);
        const std::string cut = path + ".cut";
        for (size_t len = 0; len <= bytes.size(); len += 1 + (len % 3)) {
            spit(cut, bytes.data(), len);
            pfile::Journal k;
            k.open(cut, false);
            pdoc::Doc back;
            const pdoc::LoadReport lr = pdoc::load(k, &back);
            size_t want = 0;
            bool any = false;
            for (size_t i = 0; i < ends.size(); ++i) if (ends[i] <= len) { want = i; any = true; }
            if (!any) { CHECK(!lr.ok); continue; }
            CHECK(lr.ok && lr.badRecords == 0 && lr.missingDrawings == 0);
            CHECK(pdoc::canonical(back) == pdoc::canonical(states[want]));
        }
        std::remove(cut.c_str());
    }

    // ---- camadas independentes: um frame novo numa camada não toca nas outras ----
    {
        pdoc::Doc d = sample();
        const int32_t before = d.length();
        CHECK(before == 6);
        pfile::Journal j;
        const std::string p2 = path + ".ind";
        std::remove(p2.c_str());
        CHECK(j.open(p2, true));
        pdoc::Saver sv;
        CHECK(sv.save(j, d).ok);
        d.layers[0].frames.push_back(-1);                   // só a camada 0 ganha um frame
        pdoc::SaveResult r = sv.save(j, d);
        CHECK(r.ok && r.records == 1);
        CHECK(d.layers[0].frames.size() == 4 && d.layers[1].frames.size() == 4 && d.layers[2].frames.empty());
        d.layers[2].frames.push_back(-1);
        r = sv.save(j, d);
        CHECK(r.ok && r.records == 1 && d.layers[0].frames.size() == 4);
        // o que cada camada mostra depois do seu fim
        pdoc::Layer l;
        l.frames = {7, 8};
        l.tail = pdoc::TailHold;  CHECK(l.drawingAt(0) == 7 && l.drawingAt(1) == 8 && l.drawingAt(5) == 8 && l.drawingAt(-1) == -1);
        l.tail = pdoc::TailEmpty; CHECK(l.drawingAt(1) == 8 && l.drawingAt(2) == -1);
        l.tail = pdoc::TailLoop;  CHECK(l.drawingAt(2) == 7 && l.drawingAt(3) == 8 && l.drawingAt(4) == 7);
        pdoc::Layer none;         CHECK(none.drawingAt(0) == -1);
        pdoc::Doc e;              CHECK(e.length() == 1);
        j.close();
        std::remove(p2.c_str());
    }

    // ---- registos ilegíveis nunca rebentam: conteúdo cortado é recusado ----
    {
        pdoc::Drawing out;
        std::vector<uint8_t> enc = pdoc::encodeDrawing(sample().drawings.at(10));
        CHECK(pdoc::decodeDrawing(enc, &out));
        for (size_t n = 0; n < enc.size(); ++n) {
            std::vector<uint8_t> part(enc.begin(), enc.begin() + static_cast<std::ptrdiff_t>(n));
            pdoc::Drawing t;
            CHECK(!pdoc::decodeDrawing(part, &t));
        }
        std::vector<uint8_t> huge = enc;
        huge[8] = 0xFF; huge[9] = 0xFF; huge[10] = 0xFF; huge[11] = 0x7F;  // número de traços absurdo
        pdoc::Drawing t;
        CHECK(!pdoc::decodeDrawing(huge, &t));
    }
    // esticado e em perspetiva: volta igual, e a conta de ida e volta fecha
    {
        pdoc::Drawing d = sample().drawings.at(10);
        const float from[8] = {10, 10, 110, 10, 110, 60, 10, 60}, to[8] = {10, 10, 150, 30, 120, 70, 0, 90};
        const Xform turned = Xform::around(20.f, 30.f, 1.7f, 0.6f), lean = Xform::corners(from, to), wide = Xform::stretch(20.f, 5.f, 2.f, 0.5f);
        d.strokes[0].place = wide.after(turned).after(lean);
        pdoc::Drawing back;
        CHECK(pdoc::decodeDrawing(pdoc::encodeDrawing(d), &back) && back.strokes[0].place == d.strokes[0].place);
        for (int i = 0; i < 4; ++i) { float x, y; lean.apply(from[2 * i], from[2 * i + 1], &x, &y); CHECK(std::fabs(x - to[2 * i]) < 0.01f && std::fabs(y - to[2 * i + 1]) < 0.01f); }
        const Xform& all = d.strokes[0].place;
        for (float x = 0; x <= 100; x += 25) {
            float a, b, c, e;
            lean.apply(x, 40.f, &a, &b); turned.apply(a, b, &a, &b); wide.apply(a, b, &a, &b);
            all.apply(x, 40.f, &c, &e);
            CHECK(std::fabs(a - c) < 0.02f && std::fabs(b - e) < 0.02f);
            all.invert(c, e, &a, &b);
            CHECK(std::fabs(a - x) < 0.02f && std::fabs(b - 40.f) < 0.02f);
            all.inverse().apply(c, e, &a, &b);
            CHECK(std::fabs(a - x) < 0.02f && std::fabs(b - 40.f) < 0.02f);
        }
        pdoc::Stroke s;
        s.width = 10.f; s.place = Xform::stretch(0.f, 0.f, 3.f, 1.f); s.pts = {{0, 0}, {50, 0}, {50, 50}, {50, 100}};
        CHECK(std::fabs(pdoc::widthAt(s, s.pts, 0) - 10.f) < 0.01f && std::fabs(pdoc::widthAt(s, s.pts, 3) - 30.f) < 0.01f && std::fabs(pdoc::widestOf(s) - 30.f) < 0.05f);
    }
    // semente do aspeto: bloco opcional no fim do registo do desenho
    {
        pdoc::Drawing d = sample().drawings.at(10);
        const std::vector<uint8_t> old = pdoc::encodeDrawing(d);       // sem sementes: formato antigo, sem bloco
        pdoc::Drawing back;
        CHECK(pdoc::decodeDrawing(old, &back) && !back.strokes[0].hasSeed);
        d.strokes[0].hasSeed = true;
        d.strokes[0].seed = -12345;
        const std::vector<uint8_t> enc = pdoc::encodeDrawing(d);
        CHECK(enc.size() == old.size() + 4 + 4 + 8);
        CHECK(std::equal(old.begin(), old.end(), enc.begin()));         // o início é idêntico: versões antigas leem igual e ignoram o resto
        pdoc::Drawing t;
        CHECK(pdoc::decodeDrawing(enc, &t));
        CHECK(t.strokes[0].hasSeed && t.strokes[0].seed == -12345);
        for (size_t i = 1; i < t.strokes.size(); ++i) CHECK(!t.strokes[i].hasSeed);
        CHECK(pdoc::encodeDrawing(t) == enc);
        // bloco cortado a meio ou com índice fora: não rebenta e não inventa sementes
        for (size_t cut = old.size() + 1; cut < enc.size(); ++cut) {
            std::vector<uint8_t> part(enc.begin(), enc.begin() + static_cast<std::ptrdiff_t>(cut));
            pdoc::Drawing u;
            pdoc::decodeDrawing(part, &u);
        }
        std::vector<uint8_t> bad = enc;
        bad[old.size() + 8] = 0xFF;  // índice do traço absurdo
        pdoc::Drawing u;
        CHECK(pdoc::decodeDrawing(bad, &u));
        for (const auto& s : u.strokes) CHECK(!s.hasSeed);
    }
    std::remove(path.c_str());
    if (fails) { std::printf("%d falhas\n", fails); return 1; }
    std::printf("studio_pdoc_test OK\n");
    return 0;
}
