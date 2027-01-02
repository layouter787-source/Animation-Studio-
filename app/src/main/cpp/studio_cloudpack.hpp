// Um projeto em pedaços, para a nuvem e de volta. Cada pedaço chama-se pelo que tem dentro (sha256): o que não mudou não se volta a enviar, e um
// pedaço estragado ou trocado nota-se logo. A lista dos pedaços de um projeto é o manifesto, e também ele é um pedaço.
//  - O ficheiro do projeto só cresce (studio_pfile.hpp), e o que lá está não serve para comparar. Envia-se só o que está vivo, sempre pela mesma ordem:
//    o mesmo desenho dá os mesmos bytes em qualquer telemóvel. Lê-se de lado, sem nunca lhe mexer, mesmo com ele aberto.
//  - Corta-se onde o conteúdo manda e não de tantos em tantos bytes: mudar um desenho muda o pedaço dele, não os que vêm depois.
//  - O que vem da nuvem não é de confiança: nomes, tamanhos e somas conferem-se, monta-se à parte e abre-se para ver, antes de chegar à estante.
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include "studio_clip.hpp"
#include "studio_deflate.hpp"
#include "studio_maker.hpp"
#include "studio_pfile.hpp"
#include "studio_png.hpp"
#include "studio_pstore.hpp"
#include "studio_safety.hpp"
#include "studio_seal.hpp"

namespace studio::cloud {

constexpr uint32_t kRaw = 1u << 22;        // o maior pedaço, por comprimir
constexpr uint32_t kSize = 4300000;        // e como se guarda
constexpr size_t kParts = 24000;           // pedaços num projeto
constexpr size_t kFiles = 400;
constexpr uint64_t kWhole = 20000000000;   // bytes num projeto
constexpr uint32_t kLeast = 48u << 10, kMost = 1u << 20, kMask = (1u << 17) - 1;  // onde se corta o que muda: 176 KB em média

using Bytes = std::vector<uint8_t>;
inline std::string nameOf(const Bytes& b) { const auto h = seal::sha256(b.data(), b.size()); return seal::hex(h.data(), h.size()); }
inline bool isHash(const std::string& s) { return s.size() == 64 && s.find_first_not_of("0123456789abcdef") == std::string::npos; }
/** O id de um projeto, tal como a estante os faz (studio_shelf.hpp). */
inline bool isId(const std::string& s) {
    const size_t d = s.find('-');
    return s.size() >= 7 && s.size() <= 22 && s[0] == 'p' && d != std::string::npos && d >= 2 && d <= 17 && s.size() == d + 5 &&
           s.substr(1, d - 1).find_first_not_of("0123456789abcdef") == std::string::npos && s.substr(d + 1).find_first_not_of("0123456789abcdef") == std::string::npos;
}
/** Os ficheiros de um projeto que vão para a nuvem. Mais nenhum vai, e mais nenhum se aceita de lá. */
inline bool known(const std::string& n) { return n == "projeto.studio" || n == "cena.3d" || n == "referencia.img" || n == "capa.img" || clip::numberOf(n) >= 0; }

struct Piece { std::string hash; uint32_t size = 0, raw = 0; };  // como se guarda e por comprimir
struct File { std::string name; uint64_t size = 0; std::vector<Piece> parts; };
struct Manifest {
    std::map<std::string, std::string> info;  // a ficha (pstore::Project::kInfoKeys, menos o id) e o nome da pasta ("folder")
    std::vector<File> files;

    std::string text() const {
        std::string s = "ANSTNUVEM 1\n";
        for (const auto& [k, v] : info) {
            s += "i " + k + "=";
            for (const char c : v) s += static_cast<unsigned char>(c) < ' ' ? ' ' : c;
            s += "\n";
        }
        for (const File& f : files) {
            s += "f " + f.name + " " + std::to_string(f.size) + "\n";
            for (const Piece& p : f.parts) s += "p " + p.hash + " " + std::to_string(p.size) + " " + std::to_string(p.raw) + "\n";
        }
        return s;
    }
    /** O nome do que a pessoa fez, sem contar com a capa: abrir um projeto e sair volta a pintá-la, e isso não é mudá-lo. */
    std::string core() const {
        Manifest m;
        m.info = info;
        for (const File& f : files) if (f.name != "capa.img") m.files.push_back(f);
        const std::string s = m.text();
        const auto h = seal::sha256(reinterpret_cast<const uint8_t*>(s.data()), s.size());
        return seal::hex(h.data(), h.size());
    }
    /** Lê um manifesto que veio de fora. false = há nele alguma coisa que não devia haver. */
    bool read(const std::string& s) {
        info.clear(); files.clear();
        size_t at = s.find('\n'), parts = 0;
        uint64_t whole = 0;
        if (at == std::string::npos || s.compare(0, at, "ANSTNUVEM 1") != 0 || s.back() != '\n') return false;
        std::set<std::string> seen;
        for (++at; at < s.size();) {
            const size_t e = s.find('\n', at);
            const std::string l = s.substr(at, e - at);
            at = e + 1;
            if (l.size() < 4 || l.size() > 1200 || l[1] != ' ') return false;
            if (l[0] == 'i') {
                const size_t q = l.find('=');
                if (q == std::string::npos || !files.empty() || info.size() > 40) return false;
                const std::string k = l.substr(2, q - 2);
                if (k == "folder" || std::any_of(std::begin(pstore::Project::kInfoKeys), std::end(pstore::Project::kInfoKeys), [&](const char* n) { return k == n && k != "id"; })) info[k] = l.substr(q + 1, 1000);
            } else if (l[0] == 'f') {
                const size_t q = l.rfind(' ');
                File f;
                f.name = l.substr(2, q > 2 ? q - 2 : 0);
                if (q <= 2 || !number(l.substr(q + 1), kWhole, &f.size) || !known(f.name) || !seen.insert(f.name).second || files.size() >= kFiles || !closed()) return false;
                whole += f.size;
                files.push_back(std::move(f));
            } else if (l[0] == 'p') {
                const size_t q = l.find(' ', 67);
                uint64_t a = 0, b = 0;
                if (files.empty() || ++parts > kParts || l.size() < 70 || l[66] != ' ' || q == std::string::npos || !isHash(l.substr(2, 64)) || !number(l.substr(67, q - 67), kSize, &a) || !number(l.substr(q + 1), kRaw, &b) || !a || !b) return false;
                files.back().parts.push_back({l.substr(2, 64), static_cast<uint32_t>(a), static_cast<uint32_t>(b)});
            } else return false;
        }
        return closed() && whole <= kWhole && seen.count("projeto.studio") + seen.count("cena.3d") == 1;
    }
    uint64_t bytes() const { uint64_t n = 0; for (const File& f : files) n += f.size; return n; }
    const File* find(const std::string& name) const { for (const File& f : files) if (f.name == name) return &f; return nullptr; }

private:
    bool closed() const {  // os pedaços do último ficheiro dão o tamanho dele
        if (files.empty()) return true;
        uint64_t n = 0;
        for (const Piece& p : files.back().parts) n += p.raw;
        return n == files.back().size;
    }
    static bool number(const std::string& s, uint64_t most, uint64_t* out) {
        if (s.empty() || s.size() > 11 || s.find_first_not_of("0123456789") != std::string::npos) return false;
        *out = std::strtoull(s.c_str(), nullptr, 10);
        return *out <= most;
    }
};

// ---------- um pedaço ----------
/** Como se guarda: um byte (0 = tal e qual, 1 = comprimido) e o resto. */
inline Bytes wrap(const uint8_t* p, size_t n, bool squeeze) {
    Bytes out;
    if (squeeze) {
        out.reserve(n / 2 + 64);
        out.push_back(1);
        deflate::Packer().pack(p, n, &out);
        if (out.size() < n - n / 20) return out;
    }
    out.assign(1, 0);
    out.insert(out.end(), p, p + n);
    return out;
}
/** O contrário; só se sair exatamente do tamanho [raw]. */
inline bool unwrap(const Bytes& b, uint32_t raw, Bytes* out) {
    out->clear();
    if (b.empty() || raw > kRaw) return false;
    if (b[0] == 0) { out->assign(b.begin() + 1, b.end()); return out->size() == raw; }
    if (b[0] != 1) return false;
    out->reserve(raw);
    return png::detail::inflate(b.data() + 1, b.size() - 1, *out, raw) && out->size() == raw;
}
/** Onde cortar [n] bytes que começam em [p]: pelo conteúdo. */
inline size_t cutAt(const uint8_t* p, size_t n) {
    static const std::array<uint32_t, 256> gear = [] {
        std::array<uint32_t, 256> g{};
        uint32_t x = 0x9E3779B9u;
        for (uint32_t& v : g) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; v = x; }
        return g;
    }();
    if (n <= kLeast) return n;
    const size_t end = std::min<size_t>(n, kMost);
    uint32_t h = 0;
    for (size_t i = kLeast - 64; i < end; ++i) {
        h = (h << 1) + gear[p[i]];
        if (i >= kLeast && !((h >> 13) & kMask)) return i + 1;
    }
    return end;
}

namespace detail {
inline std::string line(const std::string& path) {
    std::string s;
    if (std::FILE* f = std::fopen(path.c_str(), "r")) { char t[256]; s.assign(t, std::fread(t, 1, sizeof t, f)); std::fclose(f); }
    return s.substr(0, s.find('\n'));
}
inline std::vector<std::string> names(const std::string& dir) {
    std::vector<std::string> out;
    if (DIR* d = ::opendir(dir.c_str())) { while (const dirent* e = ::readdir(d)) if (e->d_name[0] != '.') out.push_back(e->d_name); ::closedir(d); }
    std::sort(out.begin(), out.end());
    return out;
}
inline bool there(const std::string& p) { struct stat st{}; return ::stat(p.c_str(), &st) == 0; }
/** Escreve ao lado, confirma no disco e troca. */
inline bool write(const std::string& path, const void* p, size_t n, bool sure = true) {
    const std::string fresh = path + ".novo";
    std::FILE* f = std::fopen(fresh.c_str(), "wb");
    if (!f) return false;
    bool ok = (n == 0 || std::fwrite(p, 1, n, f) == n) && std::fflush(f) == 0 && (!sure || ::fsync(::fileno(f)) == 0);
    ok = std::fclose(f) == 0 && ok;
    if (ok && std::rename(fresh.c_str(), path.c_str()) == 0) return true;
    std::remove(fresh.c_str());
    return false;
}
inline bool read(const std::string& path, Bytes* out, size_t most) {
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    out->resize(most + 1);
    const size_t n = std::fread(out->data(), 1, out->size(), f);
    std::fclose(f);
    out->resize(n);
    return n <= most;
}
}  // namespace detail

/**
 * O que está vivo num ficheiro de projeto, escrito em [to] sempre da mesma maneira. Só lê [from]: pode estar aberto e a ser gravado (vale até à última
 * confirmação). false = não se lê inteiro; um projeto estragado nunca passa por cima da cópia boa que está na nuvem.
 */
inline bool distil(const std::string& from, const std::string& to) {
    struct Close { std::FILE* f; ~Close() { if (f) std::fclose(f); } } in{std::fopen(from.c_str(), "rb")};
    if (!in.f) return false;
    const pfile::FileSource src(in.f);
    const pfile::Index ix = pfile::scan(src);
    if (ix.badHeader || ix.corrupt || ix.commits == 0 || ix.live.empty()) return false;
    Close out{std::fopen(to.c_str(), "wb")};
    if (!out.f) return false;
    uint8_t h[pfile::kFileHeader], r[pfile::kRecHeader];
    pfile::fileHeader(h, 0);  // sem linhagem: quem o abrir dá-lhe uma
    bool ok = std::fwrite(h, 1, sizeof h, out.f) == sizeof h;
    uint64_t pos = pfile::kFileHeader;
    Bytes data;
    const auto put = [&](uint32_t type, uint64_t key, const uint8_t* p, size_t n) {
        pfile::wr32(r, type); pfile::wr64(r + 4, key); pfile::wr32(r + 12, static_cast<uint32_t>(n));
        pfile::wr32(r + 16, pfile::crc32(pfile::crc32(0, r, 16), p, n));
        pos += sizeof r + n;
        return std::fwrite(r, 1, sizeof r, out.f) == sizeof r && (n == 0 || std::fwrite(p, 1, n, out.f) == n);
    };
    for (const auto& [key, e] : ix.live) {
        data.resize(e.len);
        if (!(ok = ok && src.read(e.off, data.data(), e.len) && put(key.first, key.second, data.data(), e.len))) break;
    }
    uint8_t cp[pfile::kCommitPayload];
    pfile::wr64(cp, 1); pfile::wr64(cp + 8, pos + pfile::kRecHeader + sizeof cp); pfile::wr32(cp + 16, static_cast<uint32_t>(ix.live.size()));
    ok = ok && put(pfile::Commit, 1, cp, sizeof cp) && std::fflush(out.f) == 0;
    return ok;
}

/** O estado de uma pasta de projeto, sem a ler: muda quando muda alguma coisa que vai para a nuvem. Vazio = não há lá projeto. */
inline std::string stampOf(const std::string& folder) {
    std::string s;
    bool real = false;
    for (const std::string& n : detail::names(folder)) {
        struct stat st{};
        if ((!known(n) && n != "pasta" && n != "projeto.studio.info") || ::stat((folder + "/" + n).c_str(), &st) != 0) continue;
        real = real || n == "projeto.studio" || n == "cena.3d";
        s += n + " " + std::to_string(static_cast<long long>(st.st_size)) + " " + std::to_string(static_cast<long long>(st.st_mtim.tv_sec)) + "." + std::to_string(static_cast<long>(st.st_mtim.tv_nsec)) + "\n";
    }
    return real ? seal::sha256hex(s).substr(0, 32) : std::string();
}

/** Um projeto do telemóvel pronto a enviar. [room]: uma pasta só para isto, onde fica uma fotografia dos ficheiros enquanto se envia. */
class Pack {
public:
    Manifest manifest;
    std::string err;

    /** [groups]: onde estão os nomes das pastas da estante. [stop]: deixa-se a meio se devolver verdadeiro. */
    bool build(const std::string& folder, const std::string& room, const std::string& groups, const std::function<bool()>& stop = {}) {
        manifest = {};
        where_.clear();
        room_ = room;
        ::mkdir(room.c_str(), 0700);
        for (const std::string& n : detail::names(room)) ::unlink((room + "/" + n).c_str());
        std::map<std::string, std::string> info;
        pstore::Project::readInfo(folder + "/projeto.studio", &info);
        info.erase("id");
        if (const std::string g = detail::line(folder + "/pasta"); !g.empty() && g.find_first_of("/.") == std::string::npos) if (const std::string n = detail::line(groups + "/" + g); !n.empty()) info["folder"] = n;
        for (auto& [k, v] : info) v = v.substr(0, 400);
        manifest.info = std::move(info);
        const bool drawn = detail::there(folder + "/projeto.studio");
        for (const std::string& n : detail::names(folder)) {
            if (!known(n) || (drawn && n == "cena.3d")) continue;
            const std::string at = room + "/" + n;
            // o resto troca-se sempre por inteiro (rename): uma ligação ao ficheiro é uma fotografia dele, e não ocupa nada
            const bool held = n == "projeto.studio" ? distil(folder + "/" + n, at) : ::link((folder + "/" + n).c_str(), at.c_str()) == 0 || safety::copyFile(folder + "/" + n, at);
            if (!held) { err = n; if (n == "capa.img" || n == "referencia.img") continue; return false; }
            if (!slice(n, at, stop)) { err = n; return false; }
        }
        if (!drawn && !manifest.find("cena.3d")) { err = "cena.3d"; return false; }
        text_ = manifest.text();
        const Bytes m = wrap(reinterpret_cast<const uint8_t*>(text_.data()), text_.size(), true);
        self_ = {nameOf(m), static_cast<uint32_t>(m.size()), static_cast<uint32_t>(text_.size())};
        return text_.size() <= kRaw && where_.size() <= kParts;
    }
    /** O manifesto, que também é um pedaço. */
    const Piece& self() const { return self_; }
    /** Todos os pedaços diferentes, com o do manifesto no fim. */
    std::vector<Piece> all() const {
        std::vector<Piece> out;
        std::set<std::string> seen;
        for (const File& f : manifest.files) for (const Piece& p : f.parts) if (seen.insert(p.hash).second) out.push_back(p);
        out.push_back(self_);
        return out;
    }
    /** Os bytes de um pedaço, como se guardam. Falha se o ficheiro entretanto deixou de ser o que era. */
    bool bytes(const std::string& hash, Bytes* out) const {
        if (hash == self_.hash) { *out = wrap(reinterpret_cast<const uint8_t*>(text_.data()), text_.size(), true); return true; }
        const auto it = where_.find(hash);
        if (it == where_.end()) return false;
        std::FILE* f = std::fopen((room_ + "/" + it->second.file).c_str(), "rb");
        if (!f) return false;
        Bytes raw(it->second.raw);
        const bool ok = fseeko(f, static_cast<off_t>(it->second.at), SEEK_SET) == 0 && std::fread(raw.data(), 1, raw.size(), f) == raw.size();
        std::fclose(f);
        if (!ok) return false;
        *out = wrap(raw.data(), raw.size(), it->second.squeeze);
        return nameOf(*out) == hash;
    }

private:
    struct Where { std::string file; uint64_t at = 0; uint32_t raw = 0; bool squeeze = false; };
    bool slice(const std::string& name, const std::string& path, const std::function<bool()>& stop) {
        std::FILE* f = std::fopen(path.c_str(), "rb");
        if (!f) return false;
        const bool media = clip::numberOf(name) >= 0 || name == "referencia.img";  // já vem comprimido e nunca muda por dentro
        File out;
        out.name = name;
        Bytes buf;
        uint64_t at = 0;
        bool ok = true, end = false;
        while (ok) {
            if (stop && stop()) { ok = false; break; }
            const size_t want = media ? kRaw : kMost, had = buf.size();
            if (!end && had < want) {
                buf.resize(want);
                const size_t n = std::fread(buf.data() + had, 1, want - had, f);
                buf.resize(had + n);
                end = n < want - had;
                if (end && std::ferror(f)) { ok = false; break; }
            }
            if (buf.empty()) break;
            const size_t n = media ? buf.size() : cutAt(buf.data(), buf.size());
            const Bytes b = wrap(buf.data(), n, !media);
            const Piece p{nameOf(b), static_cast<uint32_t>(b.size()), static_cast<uint32_t>(n)};
            where_.insert({p.hash, {name, at, p.raw, !media}});
            out.parts.push_back(p);
            at += n;
            buf.erase(buf.begin(), buf.begin() + static_cast<std::ptrdiff_t>(n));
        }
        std::fclose(f);
        out.size = at;
        if (ok) manifest.files.push_back(std::move(out));
        return ok;
    }
    std::map<std::string, Where> where_;
    std::string room_, text_;
    Piece self_;
};

/** Um projeto que se montou abre-se mesmo? Vê-se aqui, longe da estante. */
inline bool sound(const std::string& folder) {
    const std::string path = folder + "/projeto.studio";
    if (detail::there(path)) {
        pstore::Project p;
        const bool ok = p.open(path) && p.badRecords() == 0 && p.missingDrawings() == 0;
        p.close();
        return ok;
    }
    maker::Scene s;
    maker::Eye e;
    return maker::load(folder + "/cena.3d", &s, &e);
}

/** Monta em [folder] (nova) o projeto que o manifesto diz, com os pedaços que estão em [pieces], um ficheiro por pedaço com o nome dele. */
inline bool rebuild(const Manifest& m, const std::string& pieces, const std::string& folder, std::string* err) {
    safety::clear(folder);
    if (::mkdir(folder.c_str(), 0700) != 0) { *err = "pasta"; return false; }
    Bytes b, raw;
    for (const File& f : m.files) {
        std::FILE* out = std::fopen((folder + "/" + f.name).c_str(), "wb");
        if (!out) { *err = "disco"; return false; }
        bool ok = true;
        for (const Piece& p : f.parts) {
            if (!detail::read(pieces + "/" + p.hash, &b, kSize) || b.size() != p.size || nameOf(b) != p.hash || !unwrap(b, p.raw, &raw)) { ok = false; *err = "parte"; ::unlink((pieces + "/" + p.hash).c_str()); break; }
            if (std::fwrite(raw.data(), 1, raw.size(), out) != raw.size()) { ok = false; *err = "disco"; break; }
        }
        if (ok && (std::fflush(out) != 0 || ::fsync(::fileno(out)) != 0)) { ok = false; *err = "disco"; }
        std::fclose(out);
        if (!ok) return false;
    }
    if (!sound(folder)) { *err = "estragado"; return false; }
    return true;
}

}  // namespace studio::cloud
