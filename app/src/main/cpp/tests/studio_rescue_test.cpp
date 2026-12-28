// Estraga projetos de todas as maneiras e confirma que voltam: inteiros quando há cópia, e o mais possível quando não há.
#include <cstdio>
#include <fstream>
#include <iterator>
#include <random>
#include <string>

#include <dirent.h>

#include "studio_app.hpp"
#include "studio_reel.hpp"
using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

using Bytes = std::vector<uint8_t>;
static Bytes load(const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    return Bytes(std::istreambuf_iterator<char>(f), {});
}
static void store(const std::string& p, const Bytes& b) {
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    f.write(reinterpret_cast<const char*>(b.data()), static_cast<std::streamsize>(b.size()));
}
static void wipe(const std::string& dir) {
    if (DIR* d = ::opendir(dir.c_str())) {
        while (const dirent* e = ::readdir(d)) if (e->d_name[0] != '.') std::remove((dir + "/" + e->d_name).c_str());
        ::closedir(d);
    }
}
static int count(const std::string& dir, const std::string& part) {
    int n = 0;
    if (DIR* d = ::opendir(dir.c_str())) {
        while (const dirent* e = ::readdir(d)) n += std::string(e->d_name).find(part) != std::string::npos;
        ::closedir(d);
    }
    return n;
}
static void swipe(app::Session& s, float x0, float y0, float x1, float y1, int64_t& t) {
    t += 400;
    s.pointer(app::Down, 1, x0, y0, 0.7f, t);
    for (int i = 1; i <= 10; ++i) s.pointer(app::Move, 1, x0 + (x1 - x0) * i / 10, y0 + (y1 - y0) * i / 10, 0.7f, t += 8);
    s.pointer(app::Up, 1, x1, y1, 0.7f, t += 8);
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const std::string dir = "/tmp/studio_rescue_" + std::to_string(::getpid()), path = dir + "/projeto.studio", copy = safety::copyOf(path);
    ::mkdir(dir.c_str(), 0700);
    std::mt19937 rnd(5);

    // ---- um projeto com várias gravações, camadas, frames e baldes ----
    Bytes whole, doc;
    std::vector<size_t> ends;  // o fim de cada gravação
    {
        app::Session s;
        CHECK(s.create(path, 320, 200, 12, {{"id", "p1"}, {"name", "Olá"}}));
        s.setViewport(320, 200);
        s.setView(Xform{});
        s.tool = app::Tool::Pen;
        int64_t t = 1000;
        for (int k = 0; k < 6; ++k) {
            if (k) s.addFrame();
            for (int i = 0; i < 4; ++i) { s.color = 0xFF000000u | static_cast<uint32_t>(k * 40 + i); swipe(s, 20.f + i * 30, 20, 60.f + i * 30, 180, t); }
            if (k % 2) s.bucketAt(5, 5);
            CHECK(s.save(false));
            safety::keeper().settle(path);
            CHECK(load(path) == load(copy));
            ends.push_back(load(path).size());
        }
        s.close();
        safety::keeper().settle(path);
        whole = load(path);
        CHECK(whole == load(copy));
        CHECK(pfile::rd32(whole.data() + 12) != 0);
    }
    auto canon = [&](app::Session& s) { return pdoc::canonical(s.project()->doc); };
    {
        app::Session s;
        CHECK(s.open(path));
        CHECK(!s.rescued().ok);
        doc = canon(s);
        s.close();
        safety::keeper().settle(path);
        whole = load(path);
    }
    auto reset = [&](const Bytes& main, const Bytes& other) {
        safety::keeper().settle(path);
        wipe(dir);
        if (!main.empty()) store(path, main);
        if (!other.empty()) store(copy, other);
    };
    auto spoil = [&](Bytes b, size_t at, size_t n) { for (size_t i = at; i < std::min(b.size(), at + n); ++i) b[i] = static_cast<uint8_t>(rnd()); return b; };

    // ---- com cópia: qualquer estrago num dos ficheiros recupera-se inteiro ----
    for (int k = 0; k < 60; ++k) {
        const size_t at = rnd() % whole.size(), n = k % 3 == 0 ? 1 : k % 3 == 1 ? 64 : 3000;
        reset(spoil(whole, at, n), whole);
        app::Session s;
        CHECK(s.open(path));
        CHECK(canon(s) == doc);
        if (s.rescued().ok) { CHECK(s.rescued().lost == 0 && s.rescued().older == 0); CHECK(count(dir, ".danificado-") == 1); }
        s.close();
        safety::keeper().settle(path);
        CHECK(load(path) == load(copy));  // e a cópia nova já acompanha o ficheiro novo
    }
    {   // estragos nos dois, em sítios diferentes
        reset(spoil(spoil(whole, 100, 40), whole.size() - 500, 30), spoil(whole, whole.size() / 2, 50));
        app::Session s;
        CHECK(s.open(path));
        CHECK(s.rescued().ok && s.rescued().whole && s.rescued().healed > 0);
        CHECK(canon(s) == doc);
    }
    // o original desapareceu, ficou vazio, cheio de zeros, ou perdeu o fim
    for (int k = 0; k < 4; ++k) {
        reset(k == 0 ? Bytes{} : k == 1 ? Bytes{0} : k == 2 ? Bytes(whole.size(), 0) : Bytes(whole.begin(), whole.begin() + static_cast<std::ptrdiff_t>(ends[3])), whole);
        app::Session s;
        CHECK(s.open(path));
        if (!s.isOpen()) { std::printf("%d: %s\n", k, s.rescued().err.c_str()); continue; }
        CHECK(s.rescued().ok);
        CHECK(canon(s) == doc);
    }
    {   // só a cópia está estragada: o original serve e a cópia refaz-se
        reset(whole, spoil(whole, 300, 200));
        app::Session s;
        CHECK(s.open(path));
        CHECK(!s.rescued().ok && canon(s) == doc);
        safety::keeper().settle(path);
        CHECK(load(copy) == load(path));
    }

    // ---- sem cópia: perde-se só o que estava estragado ----
    int exact = 0;
    for (int k = 0; k < 60; ++k) {
        const size_t at = 16 + rnd() % (whole.size() - 16);
        reset(spoil(whole, at, 24), {});
        app::Session s;
        CHECK(s.open(path));
        const rescue::Report r = s.rescued();
        if (!s.isOpen()) { std::printf("estrago em %zu de %zu: %s / %s\n", at, whole.size(), r.err.c_str(), s.error().c_str()); continue; }
        CHECK(!r.whole);
        exact += canon(s) == doc;
        CHECK(s.sheetW() == 320 && s.sheetH() == 200 && s.length() >= 5);
        size_t strokes = 0;
        for (const auto& d : s.project()->doc.drawings) strokes += d.second.strokes.size();
        CHECK(strokes >= 16);  // eram 27: no pior caso falta um desenho
        CHECK(s.project()->missingDrawings() == 0);
        s.close();
        app::Session again;  // à segunda já abre sem precisar de nada
        CHECK(again.open(path) && !again.rescued().ok);
    }
    std::printf("sem cópia: %d de 60 ficaram exatamente iguais\n", exact);
    {   // a cena e a folha perderam-se: os dados da lista servem, os desenhos voltam
        Bytes b(whole.begin(), whole.end());
        size_t at = pfile::kFileHeader;
        const pfile::MemSource src(whole.data(), whole.size());
        while (at + pfile::kRecHeader <= b.size()) {
            const uint32_t type = pfile::rd32(&whole[at]), len = pfile::rd32(&whole[at + 12]);
            if (type == pfile::Frames || type == pfile::Meta || type == pfile::LayerRec) for (size_t i = 0; i < 6; ++i) b[at + pfile::kRecHeader + i] ^= 0x5A;
            at += pfile::kRecHeader + len;
        }
        reset(b, {});
        app::Session s;
        CHECK(s.open(path, {{"w", "320"}, {"h", "200"}, {"name", "Olá"}}));
        CHECK(s.rescued().ok && s.rescued().returned == 6);
        CHECK(s.sheetW() == 320 && s.length() == 6);
    }
    {   // lixo, ou nada: não inventa um projeto, e não toca no ficheiro
        reset(Bytes(5000, 7), {});
        app::Session s;
        CHECK(!s.open(path) && !s.isOpen());
        CHECK(load(path) == Bytes(5000, 7));
        reset({}, {});
        CHECK(!s.open(path));
        CHECK(!rescue::possible(path));
    }
    {   // a compactação foi interrompida entre as duas trocas de nome
        reset({}, {});
        store(path + ".bak", Bytes(whole.begin(), whole.begin() + static_cast<std::ptrdiff_t>(ends[2])));
        store(path, whole);
        { pfile::Journal j; CHECK(j.open(path, false) && j.compactTo(path + ".compact")); }
        std::remove(path.c_str());
        app::Session s;
        CHECK(s.open(path));
        CHECK(s.rescued().ok && canon(s) == doc);
    }
    {   // compactar troca a linhagem: a cópia refaz-se inteira
        reset(whole, whole);
        pstore::Project p;
        CHECK(p.open(path));
        p.compactMinBytes = 1; p.compactFactor = 0;
        p.protect();
        p.doc.meta["name"] = "Outro";
        const pstore::CommitStats st = p.commit(false);
        CHECK(st.ok && st.compacted);
        safety::keeper().settle(path);
        CHECK(load(copy) == load(path));
        CHECK(pfile::rd32(load(path).data() + 12) != pfile::rd32(whole.data() + 12));
        CHECK(!safety::keeper().failing(path));
    }
    {   // um projeto de antes, de uma só animação, continua a ser isso mesmo
        reset(whole, {});
        app::Session s;
        CHECK(s.open(path) && s.document().parked.empty() && s.document().film.empty() && s.document().number == 0);
    }

    // ---- várias animações e um filme: sem cópia, os desenhos de todas voltam ----
    Bytes many, manyDoc;
    {
        reset({}, {});
        app::Session s;
        CHECK(s.create(path, 320, 200, 12, {{"name", "Filme"}}));
        s.setViewport(320, 200);
        s.setView(Xform{});
        int64_t t = 1000;
        film::Reel reel;
        reel.open(s);
        for (int k = 0; k < 4; ++k) {
            if (k) { const int64_t n = s.newAnimation(); CHECK(n > 0 && s.openAnimation(n)); }
            for (int i = 0; i < 3; ++i) { if (i) s.addFrame(); s.color = 0xFF000000u | static_cast<uint32_t>(k * 40 + i); swipe(s, 20.f + i * 30, 20, 60.f + i * 30, 180, t); }
            if (k) CHECK(reel.add(s, s.document().number));
            CHECK(s.save(false));
        }
        sound::Heard h;
        h.name = "Som"; h.file.assign(4000, 9);
        const std::vector<int16_t> wave(96000, 500);
        CHECK(h.pcm->begin(dir) && h.pcm->add(wave.data(), 48000));
        h.pcm->end(true);
        CHECK(reel.add(s, h));
        // compactar guarda o som do filme e os desenhos das animações que não estão abertas
        s.project()->compactMinBytes = 1; s.project()->compactFactor = 0;
        CHECK(s.save(false));
        manyDoc = canon(s);
        CHECK(s.document().parked.size() == 3);
        s.close();
        safety::keeper().settle(path);
        many = load(path);
    }
    {
        reset(many, {});
        app::Session s;
        CHECK(s.open(path) && !s.rescued().ok && canon(s) == manyDoc);
        std::vector<uint8_t> blob;
        CHECK(!s.document().filmBlobs.empty() && [&] { pfile::Journal j; return j.open(path, false) && j.read(pfile::Blob, static_cast<uint64_t>(s.document().filmBlobs[0]), &blob); }() && blob == std::vector<uint8_t>(4000, 9));
    }
    // acabado de compactar há uma só confirmação: estragada em qualquer sítio, não se perde nada
    for (size_t at = many.size() - pfile::kRecHeader - pfile::kCommitPayload; at < many.size(); ++at) {
        reset(spoil(many, at, 24), {});
        app::Session s;
        CHECK(s.open(path) && canon(s) == manyDoc);
    }
    int fine = 0;
    for (int k = 0; k < 60; ++k) {
        reset(spoil(many, 16 + rnd() % (many.size() - 16), 24), {});
        app::Session s;
        CHECK(s.open(path));
        if (!s.isOpen()) continue;
        fine += canon(s) == manyDoc;
        size_t strokes = 0;
        for (const auto& d : s.document().drawings) strokes += d.second.strokes.size();
        // no pior caso o estrago apanha o fim de um desenho e o princípio do seguinte
        if (strokes < 10 || s.project()->missingDrawings()) { std::printf("estrago %d: ficaram %zu traços de 12\n", k, strokes); ++fails; }
        film::Reel reel;
        reel.open(s);
        CHECK(!reel.film().lanes.empty());
        // apanhando os índices de duas animações vizinhas, elas juntam-se, mas os traços têm de voltar todos
        const size_t kept = s.document().parked.size() + 1;
        if (kept < 2 || (kept < 3 && strokes < 12)) { std::printf("estrago %d: %zu animações\n", k, s.document().parked.size() + 1); ++fails; }
        s.close();
        app::Session again;
        CHECK(again.open(path) && !again.rescued().ok);
    }
    std::printf("várias animações, sem cópia: %d de 60 ficaram exatamente iguais\n", fine);
    wipe(dir);
    ::rmdir(dir.c_str());
    std::printf(fails ? "%d falhas\n" : "studio_rescue_test OK\n", fails);
    return fails ? 1 : 0;
}
