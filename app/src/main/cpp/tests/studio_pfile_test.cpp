#include <cstdio>
#include <map>
#include <string>
#include <unistd.h>
#include <vector>
#include "studio_pfile.hpp"
using namespace studio::pfile;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

using State = std::map<Key, std::vector<uint8_t>>;

static State materialize(const Index& ix, const Source& src) {
    State s;
    for (const auto& kv : ix.live) {
        std::vector<uint8_t> d(kv.second.len);
        CHECK(src.read(kv.second.off, d.data(), d.size()));
        s[kv.first] = d;
    }
    return s;
}
static std::vector<uint8_t> pattern(size_t n, int seed) {
    std::vector<uint8_t> v(n);
    for (size_t i = 0; i < n; ++i) v[i] = static_cast<uint8_t>((i * 31 + seed * 17) & 0xFF);
    return v;
}
static std::vector<uint8_t> slurp(const std::string& p) {
    std::vector<uint8_t> out;
    FILE* f = std::fopen(p.c_str(), "rb");
    if (!f) return out;
    uint8_t b[4096];
    size_t n;
    while ((n = std::fread(b, 1, sizeof b, f)) > 0) out.insert(out.end(), b, b + n);
    std::fclose(f);
    return out;
}
static void spit(const std::string& p, const std::vector<uint8_t>& d) {
    FILE* f = std::fopen(p.c_str(), "wb");
    if (!f) return;
    if (!d.empty()) std::fwrite(d.data(), 1, d.size(), f);
    std::fclose(f);
}

int main() {
    // CRC32 conhecido ("123456789" -> CBF43926)
    CHECK(crc32(0, "123456789", 9) == 0xCBF43926u);
    CHECK(crc32(crc32(0, "1234", 4), "56789", 5) == 0xCBF43926u);

    const std::string path = "/tmp/studio_pfile_test_" + std::to_string(::getpid()) + ".bin";
    std::remove(path.c_str());

    // ---- três commits: S1, S2, S3 ----
    std::vector<State> snaps;
    std::vector<uint64_t> ends;
    snaps.push_back(State{});  // S0: ficheiro só com cabeçalho
    ends.push_back(kFileHeader);
    {
        Journal j;
        std::string err;
        CHECK(j.open(path, true, &err));
        CHECK(j.writable() && j.index().commits == 0 && j.index().live.empty());
        j.put(Meta, 0, "ola", 3);
        j.put(DrawingRec, 1, pattern(100, 1));
        CHECK(j.commit());
        ends.push_back(j.index().committedEnd);

        j.put(DrawingRec, 1, pattern(130, 2));   // substitui
        j.put(DrawingRec, 2, pattern(50, 3));
        CHECK(j.commit());
        ends.push_back(j.index().committedEnd);

        j.remove(DrawingRec, 2);                 // lápide
        j.put(Blob, 9, pattern(5000, 4));
        CHECK(j.commit());
        ends.push_back(j.index().committedEnd);
        CHECK(j.index().commits == 3 && j.index().seq == 3);
        CHECK(j.has(Meta, 0) && j.has(DrawingRec, 1) && !j.has(DrawingRec, 2) && j.has(Blob, 9));
        std::vector<uint8_t> d;
        CHECK(j.read(DrawingRec, 1, &d) && d == pattern(130, 2));
        CHECK(j.keys(DrawingRec) == std::vector<uint64_t>{1});
        CHECK(j.commit());  // sem nada em espera: ok
    }
    const std::vector<uint8_t> file = slurp(path);
    CHECK(file.size() == ends.back());
    // estados esperados em cada commit (calculados sobre o ficheiro inteiro, lendo até ao fim de cada commit)
    snaps.clear();
    snaps.push_back(State{});
    for (size_t k = 1; k < ends.size(); ++k) {
        MemSource ms(file.data(), static_cast<size_t>(ends[k]));
        Index ix = scan(ms);
        CHECK(!ix.badHeader && !ix.corrupt && ix.commits == k && ix.committedEnd == ends[k]);
        snaps.push_back(materialize(ix, ms));
    }
    CHECK(snaps[1].size() == 2 && snaps[2].size() == 3 && snaps[3].size() == 3);
    CHECK(snaps[3].count(Key{DrawingRec, 2}) == 0 && snaps[3].count(Key{Blob, 9}) == 1);

    // ---- escrita interrompida em QUALQUER ponto: vale sempre o último commit completo ----
    for (size_t len = 0; len <= file.size(); ++len) {
        MemSource ms(file.data(), len);
        Index ix = scan(ms);
        if (len < kFileHeader) { CHECK(ix.badHeader); continue; }
        CHECK(!ix.badHeader && !ix.corrupt);
        size_t k = 0;
        for (size_t i = 1; i < ends.size(); ++i) if (ends[i] <= len) k = i;
        CHECK(ix.committedEnd == ends[k]);
        CHECK(materialize(ix, ms) == snaps[k]);
        CHECK(ix.tailDiscarded == (len > ends[k]));
    }

    // ---- um byte estragado nunca dá dados errados: o estado é sempre o de um commit anterior ----
    {
        std::vector<uint8_t> bad = file;
        int wrongStates = 0, notEarlier = 0;
        for (size_t pos = kFileHeader; pos < bad.size(); ++pos) {
            for (uint8_t mask : {uint8_t(0x01), uint8_t(0x80)}) {
                bad[pos] ^= mask;
                MemSource ms(bad.data(), bad.size());
                Index ix = scan(ms);
                bool match = false;
                for (const State& s : snaps) if (materialize(ix, ms) == s) match = true;
                if (!match) ++wrongStates;
                if (ix.commits >= 3) ++notEarlier;  // o estrago estava dentro do ficheiro confirmado: não pode contar como intacto
                bad[pos] ^= mask;
            }
        }
        CHECK(wrongStates == 0);
        CHECK(notEarlier == 0);
    }

    // ---- reabrir e acrescentar; cauda com lixo é aparada ----
    {
        std::vector<uint8_t> g = file;
        for (int i = 0; i < 37; ++i) g.push_back(static_cast<uint8_t>(0xA5 + i));
        spit(path, g);
        Journal j;
        CHECK(j.open(path, false));
        CHECK(j.index().tailDiscarded == true && j.writable());
        CHECK(slurp(path).size() == file.size());  // aparado
        j.put(Meta, 0, "novo", 4);
        CHECK(j.commit());
        CHECK(j.index().commits == 4);
        j.close();
        Journal k;
        CHECK(k.open(path, false));
        std::vector<uint8_t> d;
        CHECK(k.read(Meta, 0, &d) && std::string(d.begin(), d.end()) == "novo");
        CHECK(k.index().commits == 4 && !k.index().tailDiscarded);

        // compactar: só os registos vivos, mesmo conteúdo, ficheiro menor
        const std::string c = path + ".compact";
        CHECK(k.compactTo(c));
        const std::vector<uint8_t> cf = slurp(c);
        CHECK(cf.size() < slurp(path).size());
        MemSource cms(cf.data(), cf.size());
        Index cix = scan(cms);
        CHECK(!cix.badHeader && !cix.corrupt && cix.commits == 1);
        State a = materialize(cix, cms);
        State b;
        for (const auto& kv : k.index().live) { std::vector<uint8_t> v; k.read(kv.first.first, kv.first.second, &v); b[kv.first] = v; }
        CHECK(a == b && a.size() == 3);
        // troca com cópia de segurança
        CHECK(Journal::replaceFile(c, path, path + ".bak"));
        CHECK(slurp(path) == cf);
        CHECK(!slurp(path + ".bak").empty());
        std::remove((path + ".bak").c_str());
    }

    // ---- estrago a meio: não é gravável (mas lê o último estado bom); formato desconhecido: BadHeader ----
    {
        std::vector<uint8_t> g = file;
        g[ends[1] + kRecHeader + 5] ^= 0x55;  // dentro de um registo do 2º commit, com 3º commit depois
        spit(path, g);
        Journal j;
        CHECK(j.open(path, false));
        CHECK(j.index().corrupt && !j.writable() && j.index().commits == 1);
        CHECK(slurp(path).size() == file.size());  // não mexeu no ficheiro
        j.close();
        const std::string json = "{\"name\":\"projeto\",\"frames\":[]}";
        spit(path, std::vector<uint8_t>(json.begin(), json.end()));
        Journal k;
        CHECK(k.open(path, false) && k.index().badHeader && !k.writable());
        std::vector<uint8_t> after = slurp(path);
        CHECK(std::string(after.begin(), after.end()) == json);  // o ficheiro antigo fica intacto
        k.close();
        CHECK(!Journal().open("/tmp/nao_existe_pasta_xyz/p.bin", false));
    }
    std::remove(path.c_str());
    if (fails) { std::printf("%d falhas\n", fails); return 1; }
    std::printf("studio_pfile_test OK\n");
    return 0;
}
