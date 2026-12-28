// Ficheiro de projeto binário (formato v2): um DIÁRIO de registos só de acrescentar, com somas de verificação e "commits".
//
// Porquê: o formato antigo era um JSON gigante reescrito de uma vez a cada gravação; a gravação ficava lenta com projetos
// grandes e, se a app morresse a meio, o ficheiro ficava inválido. Aqui:
//  - cada gravação acrescenta só o que mudou (registos novos) e termina com um registo COMMIT; o custo da gravação
//    é proporcional à alteração, não ao projeto;
//  - cada registo tem CRC32; ao abrir, vale o último COMMIT completo e tudo o que vem depois (escrita interrompida) é ignorado;
//    um byte estragado nunca produz dados errados: o estado volta ao último commit anterior ao estrago;
//  - o ficheiro nunca é reescrito no sítio: a compactação escreve um ficheiro novo e troca-o por renomeação (com cópia .bak).
//
// Disposição:  cabeçalho (16 bytes: "ANSTPRJ1", versão u32, linhagem u32) e depois registos
//   registo = tipo u32 | chave u64 | tamanho u32 | crc u32 | dados     (tudo little-endian; o crc cobre tipo, chave, tamanho e dados)
//   O bit 31 do tipo marca "apagar" (lápide). Tipo 0x7F = COMMIT (dados: seq u64, fim do registo u64, nº de registos u32).
// Linhagem: um número ao acaso por ficheiro criado ou compactado. Dois ficheiros com o mesmo número têm os mesmos bytes nos mesmos
// sítios (a cópia de segurança e o original); 0 = ficheiro antigo, ganha um número ao abrir.
// Um registo com o mesmo (tipo, chave) substitui o anterior. Só C++ padrão e POSIX (fseeko, fsync, ftruncate, rename).
#pragma once
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include <fcntl.h>
#include <unistd.h>

namespace studio::pfile {

constexpr char kMagic[8] = {'A', 'N', 'S', 'T', 'P', 'R', 'J', '1'};
constexpr uint32_t kVersion = 1;
constexpr uint32_t kTombstone = 0x80000000u;
constexpr size_t kFileHeader = 16;
constexpr size_t kRecHeader = 20;
constexpr size_t kCommitPayload = 20;

enum Type : uint32_t { Meta = 1, Frames = 2, LayerRec = 3, DrawingRec = 4, Blob = 5, Thumb = 6, Extra = 7, Commit = 0x7F };

using Key = std::pair<uint32_t, uint64_t>;  // (tipo, chave)

inline uint32_t crc32(uint32_t crc, const void* data, size_t n) {
    static const std::vector<uint32_t> table = [] {
        std::vector<uint32_t> t(256);
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1u) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    const uint8_t* p = static_cast<const uint8_t*>(data);
    crc = ~crc;
    for (size_t i = 0; i < n; ++i) crc = table[(crc ^ p[i]) & 0xFFu] ^ (crc >> 8);
    return ~crc;
}

inline void wr32(uint8_t* p, uint32_t v) { for (int i = 0; i < 4; ++i) p[i] = static_cast<uint8_t>(v >> (8 * i)); }
inline void wr64(uint8_t* p, uint64_t v) { for (int i = 0; i < 8; ++i) p[i] = static_cast<uint8_t>(v >> (8 * i)); }
inline uint32_t rd32(const uint8_t* p) { uint32_t v = 0; for (int i = 3; i >= 0; --i) v = (v << 8) | p[i]; return v; }
inline uint64_t rd64(const uint8_t* p) { uint64_t v = 0; for (int i = 7; i >= 0; --i) v = (v << 8) | p[i]; return v; }

/** Um número novo de linhagem (nunca 0). */
inline uint32_t freshLineage() {
    static std::atomic<uint32_t> turn{0};
    const uint64_t t = static_cast<uint64_t>(std::chrono::system_clock::now().time_since_epoch().count());
    uint64_t h = (t ^ (static_cast<uint64_t>(::getpid()) << 40)) + ++turn * 0x9E3779B97F4A7C15ull;
    h = (h ^ (h >> 30)) * 0xBF58476D1CE4E5B9ull;
    h = (h ^ (h >> 27)) * 0x94D049BB133111EBull;
    h ^= h >> 31;
    return static_cast<uint32_t>(h) ? static_cast<uint32_t>(h) : 1u;
}
inline void fileHeader(uint8_t h[kFileHeader], uint32_t lineage) {
    std::memcpy(h, kMagic, 8);
    wr32(h + 8, kVersion);
    wr32(h + 12, lineage);
}
/** Força para o disco o que mudou numa pasta (ficheiros criados ou com outro nome). */
inline void syncFolderOf(const std::string& path) {
    const size_t cut = path.rfind('/');
    const int fd = ::open(cut == std::string::npos ? "." : path.substr(0, cut + 1).c_str(), O_RDONLY);
    if (fd < 0) return;
    ::fsync(fd);
    ::close(fd);
}

/** Origem de bytes (memória ou ficheiro) para a leitura/verificação. */
struct Source {
    virtual ~Source() = default;
    virtual uint64_t size() const = 0;
    virtual bool read(uint64_t off, void* dst, size_t n) const = 0;
};

struct MemSource : Source {
    const uint8_t* p;
    size_t n;
    MemSource(const uint8_t* data, size_t len) : p(data), n(len) {}
    uint64_t size() const override { return n; }
    bool read(uint64_t off, void* dst, size_t len) const override {
        if (off + len > n) return false;
        if (len) std::memcpy(dst, p + off, len);
        return true;
    }
};

struct FileSource : Source {
    FILE* f;
    uint64_t sz = 0;
    explicit FileSource(FILE* file) : f(file) {
        if (f && fseeko(f, 0, SEEK_END) == 0) { const off_t e = ftello(f); sz = e < 0 ? 0 : static_cast<uint64_t>(e); }
    }
    uint64_t size() const override { return sz; }
    bool read(uint64_t off, void* dst, size_t len) const override {
        if (!f || off + len > sz) return false;
        if (len == 0) return true;
        flockfile(f);  // ir ao sítio e ler são um só passo: vários fios podem ler ao mesmo tempo
        const bool ok = fseeko(f, static_cast<off_t>(off), SEEK_SET) == 0 && std::fread(dst, 1, len, f) == len;
        funlockfile(f);
        return ok;
    }
};

struct Entry {
    uint64_t off = 0;  // posição dos dados no ficheiro
    uint32_t len = 0;
};

/** Estado confirmado de um ficheiro: o que vale depois do último COMMIT completo. */
struct Index {
    std::map<Key, Entry> live;
    uint64_t committedEnd = kFileHeader;
    uint64_t fileSize = 0;
    uint64_t seq = 0;
    uint32_t commits = 0;
    uint32_t lineage = 0;
    bool badHeader = false;      // não é um ficheiro v2 (ou versão desconhecida)
    bool corrupt = false;        // registo estragado com gravações confirmadas depois dele (não é só uma cauda interrompida)
    bool tailDiscarded = false;  // havia bytes depois do último commit (escrita interrompida ou lixo)
    uint64_t liveBytes() const {
        uint64_t s = 0;
        for (const auto& kv : live) s += kv.second.len + kRecHeader;
        return s;
    }
};

/** Há um COMMIT inteiro depois de [pos]? Se há, o que está ilegível em [pos] é um estrago, não uma gravação interrompida. */
inline bool commitAfter(const Source& src, uint64_t pos) {
    constexpr size_t kWhole = kRecHeader + kCommitPayload;
    std::vector<uint8_t> buf(1u << 16);
    for (uint64_t at = pos; at + kWhole <= src.size(); at += buf.size() - kWhole + 1) {
        const size_t n = static_cast<size_t>(std::min<uint64_t>(buf.size(), src.size() - at));
        if (!src.read(at, buf.data(), n)) return false;
        for (size_t i = 0; i + kWhole <= n; ++i) {
            const uint8_t* r = &buf[i];
            if (r[0] != Commit || rd32(r) != Commit || rd32(r + 12) != kCommitPayload || rd64(r + kRecHeader + 8) != at + i + kWhole) continue;
            if (crc32(crc32(0, r, 16), r + kRecHeader, kCommitPayload) == rd32(r + 16)) return true;
        }
    }
    return false;
}

/** Percorre o ficheiro, valida os CRC e devolve o estado do último commit completo. */
inline Index scan(const Source& src) {
    Index ix;
    ix.fileSize = src.size();
    uint8_t h[kFileHeader];
    if (ix.fileSize < kFileHeader || !src.read(0, h, kFileHeader) || std::memcmp(h, kMagic, 8) != 0 || rd32(h + 8) != kVersion) {
        ix.badHeader = true;
        return ix;
    }
    ix.lineage = rd32(h + 12);
    struct Pending { Key k; Entry e; bool tomb; };
    std::vector<Pending> pend;
    std::vector<uint8_t> buf(1u << 16);
    uint64_t pos = kFileHeader;
    while (pos + kRecHeader <= ix.fileSize) {
        uint8_t r[kRecHeader];
        if (!src.read(pos, r, kRecHeader)) break;
        const uint32_t type = rd32(r), len = rd32(r + 12), crc = rd32(r + 16);
        const uint64_t key = rd64(r + 4);
        const uint64_t end = pos + kRecHeader + len;
        if (end > ix.fileSize) { ix.corrupt = commitAfter(src, pos + 1); break; }  // cauda por acabar, ou um tamanho estragado
        uint32_t c = crc32(0, r, 16);
        uint64_t at = pos + kRecHeader, left = len;
        bool readOk = true;
        while (left > 0) {
            const size_t n = static_cast<size_t>(std::min<uint64_t>(left, buf.size()));
            if (!src.read(at, buf.data(), n)) { readOk = false; break; }
            c = crc32(c, buf.data(), n);
            at += n;
            left -= n;
        }
        if (!readOk) break;
        if (c != crc) {
            ix.corrupt = commitAfter(src, pos + 1);
            break;
        }
        if ((type & ~kTombstone) == Commit && (type & kTombstone) == 0) {
            uint8_t cp[kCommitPayload];
            if (len != kCommitPayload || !src.read(pos + kRecHeader, cp, kCommitPayload) || rd64(cp + 8) != end) { ix.corrupt = true; break; }
            for (const Pending& p : pend) {
                if (p.tomb) ix.live.erase(p.k); else ix.live[p.k] = p.e;
            }
            pend.clear();
            ix.committedEnd = end;
            ix.seq = rd64(cp);
            ++ix.commits;
        } else {
            Entry e;
            e.off = pos + kRecHeader;
            e.len = len;
            pend.push_back({Key{type & ~kTombstone, key}, e, (type & kTombstone) != 0});
        }
        pos = end;
    }
    ix.tailDiscarded = ix.fileSize > ix.committedEnd;
    return ix;
}

/** Diário em disco. Não é seguro entre threads: quem o usa deve serializar as chamadas. */
class Journal {
public:
    Journal() = default;
    Journal(const Journal&) = delete;
    Journal& operator=(const Journal&) = delete;
    ~Journal() { close(); }

    /** Abre um ficheiro existente (ou cria um novo, se [create]). Em ficheiros v2 com cauda interrompida, apara a cauda. */
    bool open(const std::string& path, bool create, std::string* err = nullptr) {
        close();
        f_ = std::fopen(path.c_str(), "r+b");
        if (!f_ && create) {
            f_ = std::fopen(path.c_str(), "w+b");
            if (f_) {
                uint8_t h[kFileHeader];
                fileHeader(h, freshLineage());
                if (std::fwrite(h, 1, kFileHeader, f_) != kFileHeader || std::fflush(f_) != 0 || ::fsync(::fileno(f_)) != 0) {
                    fail(err, "não foi possível escrever o cabeçalho");
                    close();
                    return false;
                }
            }
        }
        if (!f_) return fail(err, "não foi possível abrir o ficheiro");
        path_ = path;
        FileSource src(f_);
        if (src.size() == 0 && create) {  // ficheiro vazio já existente: começa de novo
            uint8_t h[kFileHeader];
            fileHeader(h, freshLineage());
            if (fseeko(f_, 0, SEEK_SET) != 0 || std::fwrite(h, 1, kFileHeader, f_) != kFileHeader || std::fflush(f_) != 0) {
                close();
                return fail(err, "não foi possível escrever o cabeçalho");
            }
        }
        ix_ = scan(FileSource(f_));
        // sem nenhuma confirmação inteira não se apara: o que lá está pode ser o projeto todo, com a única confirmação estragada
        if (!ix_.badHeader && !ix_.corrupt && ix_.tailDiscarded && ix_.commits > 0) {
            if (::ftruncate(::fileno(f_), static_cast<off_t>(ix_.committedEnd)) == 0) ix_.fileSize = ix_.committedEnd;
        }
        if (!ix_.badHeader && !ix_.corrupt && ix_.lineage == 0) {
            uint8_t id[4];
            const uint32_t n = freshLineage();
            wr32(id, n);
            if (fseeko(f_, 12, SEEK_SET) == 0 && std::fwrite(id, 1, 4, f_) == 4 && std::fflush(f_) == 0) ix_.lineage = n;
        }
        return true;
    }

    void close() {
        if (f_) std::fclose(f_);
        f_ = nullptr;
        staged_.clear();
        ix_ = Index{};
    }

    bool isOpen() const { return f_ != nullptr; }
    const Index& index() const { return ix_; }
    const std::string& path() const { return path_; }
    /** Pode acrescentar registos (formato válido e sem estrago a meio). */
    bool writable() const { return f_ && !ix_.badHeader && !ix_.corrupt; }

    bool has(uint32_t type, uint64_t key) const { return ix_.live.count(Key{type, key}) != 0; }
    /** Todas as chaves de um tipo, por ordem. */
    std::vector<uint64_t> keys(uint32_t type) const {
        std::vector<uint64_t> out;
        for (auto it = ix_.live.lower_bound(Key{type, 0}); it != ix_.live.end() && it->first.first == type; ++it) out.push_back(it->first.second);
        return out;
    }

    bool read(uint32_t type, uint64_t key, std::vector<uint8_t>* out) const {
        auto it = ix_.live.find(Key{type, key});
        if (it == ix_.live.end() || !f_) return false;
        out->assign(it->second.len, 0);
        return FileSource(f_).read(it->second.off, out->data(), it->second.len);
    }

    void put(uint32_t type, uint64_t key, const void* data, size_t n) {
        Staged s;
        s.type = type;
        s.key = key;
        s.data.assign(static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + n);
        staged_.push_back(std::move(s));
    }
    void put(uint32_t type, uint64_t key, const std::vector<uint8_t>& v) { put(type, key, v.data(), v.size()); }
    void remove(uint32_t type, uint64_t key) {
        Staged s;
        s.type = type | kTombstone;
        s.key = key;
        staged_.push_back(std::move(s));
    }
    bool hasStaged() const { return !staged_.empty(); }
    void discardStaged() { staged_.clear(); }

    /**
     * Escreve os registos em espera e o COMMIT. Se falhar, o ficheiro volta ao último commit. Com [sync] força já para o disco;
     * sem ele, quem chama trata disso noutro fio (safety::Keeper): se a app cair não se perde nada, só uma falha de energia conta.
     */
    bool commit(std::string* err = nullptr, bool sync = true) {
        if (!writable()) return fail(err, "ficheiro não gravável");
        if (staged_.empty()) return true;
        const uint64_t base = ix_.committedEnd;
        if (fseeko(f_, static_cast<off_t>(base), SEEK_SET) != 0) return fail(err, "posicionamento falhou");
        struct Done { Key k; Entry e; bool tomb; };
        std::vector<Done> done;
        uint64_t pos = base;
        bool ok = true;
        for (const Staged& s : staged_) {
            ok = writeRecord(s.type, s.key, s.data.data(), s.data.size());
            if (!ok) break;
            Entry e;
            e.off = pos + kRecHeader;
            e.len = static_cast<uint32_t>(s.data.size());
            done.push_back({Key{s.type & ~kTombstone, s.key}, e, (s.type & kTombstone) != 0});
            pos += kRecHeader + s.data.size();
        }
        const uint64_t seq = ix_.seq + 1;
        if (ok) {
            uint8_t cp[kCommitPayload];
            wr64(cp, seq);
            wr64(cp + 8, pos + kRecHeader + kCommitPayload);
            wr32(cp + 16, static_cast<uint32_t>(done.size()));
            ok = writeRecord(Commit, seq, cp, kCommitPayload);
            pos += kRecHeader + kCommitPayload;
        }
        if (ok) ok = std::fflush(f_) == 0 && (!sync || ::fsync(::fileno(f_)) == 0);
        if (!ok) {
            std::fflush(f_);
            if (::ftruncate(::fileno(f_), static_cast<off_t>(base)) != 0) { /* sem mais nada a fazer */ }
            return fail(err, "escrita falhou (o ficheiro ficou no último estado confirmado)");
        }
        for (const Done& d : done) {
            if (d.tomb) ix_.live.erase(d.k); else ix_.live[d.k] = d.e;
        }
        ix_.committedEnd = pos;
        ix_.fileSize = pos;
        ix_.seq = seq;
        ++ix_.commits;
        ix_.tailDiscarded = false;
        staged_.clear();
        return true;
    }

    /** Escreve um ficheiro novo só com os registos vivos (e um commit). O original não é tocado. */
    bool compactTo(const std::string& outPath, std::string* err = nullptr) const {
        if (!f_ || ix_.badHeader) return fail(err, "nada para compactar");
        FILE* o = std::fopen(outPath.c_str(), "wb");
        if (!o) return fail(err, "não foi possível criar o ficheiro novo");
        bool ok = true;
        uint8_t h[kFileHeader];
        fileHeader(h, freshLineage());
        ok = std::fwrite(h, 1, kFileHeader, o) == kFileHeader;
        uint64_t pos = kFileHeader;
        uint32_t count = 0;
        std::vector<uint8_t> data;
        for (const auto& kv : ix_.live) {
            if (!ok) break;
            data.assign(kv.second.len, 0);
            if (!FileSource(f_).read(kv.second.off, data.data(), kv.second.len)) { ok = false; break; }
            ok = writeRecordTo(o, kv.first.first, kv.first.second, data.data(), data.size());
            pos += kRecHeader + data.size();
            ++count;
        }
        if (ok) {
            uint8_t cp[kCommitPayload];
            const uint64_t seq = ix_.seq + 1;  // continua a contagem: o número maior é sempre o mais recente
            wr64(cp, seq);
            wr64(cp + 8, pos + kRecHeader + kCommitPayload);
            wr32(cp + 16, count);
            ok = writeRecordTo(o, Commit, seq, cp, kCommitPayload);
        }
        if (ok) ok = std::fflush(o) == 0 && ::fsync(::fileno(o)) == 0;
        std::fclose(o);
        if (!ok) {
            std::remove(outPath.c_str());
            return fail(err, "a compactação falhou");
        }
        return true;
    }

    /** Troca [dest] por [tmp] de forma atómica; guarda o anterior em [bak] (se não vazio). */
    static bool replaceFile(const std::string& tmp, const std::string& dest, const std::string& bak) {
        FILE* t = std::fopen(dest.c_str(), "rb");
        const bool had = t != nullptr;
        if (t) std::fclose(t);
        if (had && !bak.empty()) {
            std::remove(bak.c_str());
            if (std::rename(dest.c_str(), bak.c_str()) != 0) return false;
        }
        if (std::rename(tmp.c_str(), dest.c_str()) != 0) {
            if (had && !bak.empty()) std::rename(bak.c_str(), dest.c_str());
            return false;
        }
        syncFolderOf(dest);
        return true;
    }

private:
    struct Staged {
        uint32_t type = 0;
        uint64_t key = 0;
        std::vector<uint8_t> data;
    };

    static bool writeRecordTo(FILE* f, uint32_t type, uint64_t key, const void* data, size_t n) {
        uint8_t r[kRecHeader];
        wr32(r, type);
        wr64(r + 4, key);
        wr32(r + 12, static_cast<uint32_t>(n));
        uint32_t c = crc32(0, r, 16);
        c = crc32(c, data, n);
        wr32(r + 16, c);
        if (std::fwrite(r, 1, kRecHeader, f) != kRecHeader) return false;
        return n == 0 || std::fwrite(data, 1, n, f) == n;
    }
    bool writeRecord(uint32_t type, uint64_t key, const void* data, size_t n) { return writeRecordTo(f_, type, key, data, n); }
    static bool fail(std::string* err, const char* msg) {
        if (err) *err = msg;
        return false;
    }

    FILE* f_ = nullptr;
    std::string path_;
    Index ix_;
    std::vector<Staged> staged_;
};

}  // namespace studio::pfile
