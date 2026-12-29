// Recuperação de projetos: quando um ficheiro não abre, ou abre com falhas, junta-se tudo o que se consegue ler dele, da cópia de
// segurança (studio_safety.hpp) e do que houver ao lado (.compact, .bak), e escreve-se um ficheiro novo.
//  - O original e a cópia têm os mesmos bytes nos mesmos sítios: um registo estragado num lê-se no outro, e fica tudo como estava.
//  - Um registo estragado nos dois vale pela versão anterior desse desenho, se houver, e o resto segue.
//  - Nada se apaga: o ficheiro que não abria fica ao lado com o nome .danificado-<hora>.
//  - Diz-se com franqueza o que aconteceu (Report): inteiro, ou o que ficou para trás.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include "studio_lang.hpp"
#include "studio_pdoc.hpp"
#include "studio_pfile.hpp"
#include "studio_safety.hpp"

namespace studio::rescue {

struct Report {
    bool ok = false;     // há um ficheiro novo que abre
    bool whole = false;  // e tem tudo o que o projeto tinha
    int healed = 0;      // registos estragados num ficheiro e lidos no outro
    int damaged = 0;     // sítios que não se conseguiram ler em lado nenhum
    int older = 0;       // desenhos de uma versão anterior, porque a última se perdeu
    int lost = 0;        // desenhos (ou tintas e imagens) de que nada restou
    int returned = 0;    // desenhos sem camada, postos numa camada "Recuperado"
    std::string err;

    /** O que dizer a quem o abriu. */
    std::string text() const {
        if (!ok) return tr("Não foi possível recuperar este projeto");
        if (whole) return tr("O ficheiro estava estragado: o projeto foi recuperado inteiro");
        if (lost) return lang::with(lost == 1 ? tr("Projeto recuperado, mas % parte perdeu-se") : tr("Projeto recuperado, mas % partes perderam-se"), lost);
        if (older || returned) return tr("Projeto recuperado: confirma os últimos desenhos");
        return tr("Projeto recuperado: a última alteração pode faltar");
    }
};

namespace detail {

/** Um ficheiro inteiro à vista, só para ler. */
class View {
public:
    explicit View(const std::string& path) {
        const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
        if (fd < 0) return;
        struct stat st{};
        if (::fstat(fd, &st) == 0 && st.st_size > 0) {
            void* m = ::mmap(nullptr, static_cast<size_t>(st.st_size), PROT_READ, MAP_PRIVATE, fd, 0);
            if (m != MAP_FAILED) { p_ = static_cast<const uint8_t*>(m); n_ = static_cast<size_t>(st.st_size); }
        }
        ::close(fd);
    }
    ~View() { if (p_) ::munmap(const_cast<uint8_t*>(p_), n_); }
    View(const View&) = delete;
    View& operator=(const View&) = delete;
    const uint8_t* data() const { return p_; }
    size_t size() const { return n_; }
    bool headed() const { return n_ >= pfile::kFileHeader && std::memcmp(p_, pfile::kMagic, 8) == 0 && pfile::rd32(p_ + 8) == pfile::kVersion; }
    uint32_t lineage() const { return headed() ? pfile::rd32(p_ + 12) : 0; }

private:
    const uint8_t* p_ = nullptr;
    size_t n_ = 0;
};

struct Rec {
    uint32_t type = 0;  // sem a marca de apagar
    bool tomb = false;
    uint64_t key = 0;
    size_t at = 0;      // onde começam os dados
    uint32_t len = 0;
    size_t end = 0;
};

/** O cabeçalho em [pos] faz sentido? (ainda sem conferir os dados) */
inline bool plausible(const View& v, size_t pos, Rec* r) {
    if (pos + pfile::kRecHeader > v.size()) return false;
    const uint8_t* h = v.data() + pos;
    const uint32_t raw = pfile::rd32(h);
    r->type = raw & ~pfile::kTombstone;
    r->tomb = (raw & pfile::kTombstone) != 0;
    r->key = pfile::rd64(h + 4);
    r->len = pfile::rd32(h + 12);
    r->at = pos + pfile::kRecHeader;
    if (!((r->type >= pfile::Meta && r->type <= pfile::Extra) || r->type == pfile::Commit)) return false;
    if (r->type == pfile::Meta && r->key != 0) return false;
    if ((r->type == pfile::Frames || r->type == pfile::LayerRec || r->type == pfile::DrawingRec) && r->key >> 48) return false;
    if (r->type == pfile::Commit && (r->tomb || r->len != pfile::kCommitPayload)) return false;
    if (r->tomb && r->len != 0) return false;
    if (r->len > v.size() - r->at) return false;
    r->end = r->at + r->len;
    return true;
}
inline bool valid(const View& v, size_t pos, Rec* r) {
    if (!plausible(v, pos, r)) return false;
    const uint8_t* h = v.data() + pos;
    if (pfile::crc32(pfile::crc32(0, h, 16), v.data() + r->at, r->len) != pfile::rd32(h + 16)) return false;
    return r->type != pfile::Commit || pfile::rd64(v.data() + r->at + 8) == r->end;
}

struct Piece { const uint8_t* p = nullptr; uint32_t n = 0; };
using State = std::map<pfile::Key, Piece>;

/** O que se leu de um ficheiro (ou de um ficheiro e da sua cópia, lidos em conjunto). */
struct Story {
    State confirmed, all;         // até ao último COMMIT; e com o que vem depois dele
    std::set<pfile::Key> stale;   // chaves cuja última versão se perdeu
    uint64_t seq = 0;
    int healed = 0, damaged = 0;
    bool tail = false;            // há registos por confirmar no fim
};

/** Percorre [a] e, se for a sua cópia, [b] ao mesmo tempo. */
inline Story read(const View& a, const View* b) {
    Story s;
    const View* v[2] = {&a, b};
    const size_t end = std::max(a.size(), b ? b->size() : 0);
    size_t pos = pfile::kFileHeader;
    while (pos + pfile::kRecHeader <= end) {
        Rec r;
        int from = -1;
        for (int i = 0; i < 2 && from < 0; ++i) if (v[i] && valid(*v[i], pos, &r)) from = i;
        if (from < 0) {
            // estragado nos dois: o que diz o cabeçalho ainda pode servir para saltar até ao registo seguinte
            ++s.damaged;
            size_t next = 0;
            for (int i = 0; i < 2 && !next; ++i) {
                Rec t, u;
                if (!v[i] || !plausible(*v[i], pos, &t)) continue;
                if (t.type != pfile::Commit) s.stale.insert({t.type, t.key});
                for (int k = 0; k < 2 && !next; ++k) if (v[k] && valid(*v[k], t.end, &u)) next = t.end;
            }
            for (size_t q = pos + 1; !next && q + pfile::kRecHeader <= end; ++q)
                for (int i = 0; i < 2 && !next; ++i) if (v[i] && valid(*v[i], q, &r)) next = q;
            if (!next) { if (pos == end) --s.damaged; break; }
            pos = next;
            continue;
        }
        if (from == 1 && pos < a.size()) ++s.healed;
        if (r.type == pfile::Commit) {
            s.confirmed = s.all;
            s.seq = std::max(s.seq, pfile::rd64(v[from]->data() + r.at));
            s.tail = false;
        } else {
            const pfile::Key k{r.type, r.key};
            if (r.tomb) s.all.erase(k); else s.all[k] = Piece{v[from]->data() + r.at, r.len};
            s.stale.erase(k);
            s.tail = true;
        }
        pos = r.end;
    }
    return s;
}

inline std::vector<uint8_t> bytes(const Piece& p) { return {p.p, p.p + p.n}; }

/** Os desenhos de que as camadas precisam e que não estão lá. */
inline std::set<int64_t> missing(const pdoc::Doc& d) {
    std::set<int64_t> out;
    d.every([&](const pdoc::Animation& a) {
        for (const pdoc::Layer& l : a.layers) {
            for (int64_t id : l.drawingIds) if (!d.drawings.count(id)) out.insert(id);
            for (int64_t id : l.frames) if (id >= 0 && !d.drawings.count(id)) out.insert(id);
        }
    });
    return out;
}

/** Monta o documento. Devolve quantas camadas ou desenhos não se conseguiram ler. */
inline int assemble(const State& s, pdoc::Doc* d, bool* scene) {
    int bad = 0;
    *d = pdoc::Doc{};
    const auto m = s.find({pfile::Meta, 0});
    if (m != s.end() && !pdoc::decodeMeta(bytes(m->second), d)) d->meta.clear();
    std::map<int64_t, pdoc::Layer> layers;
    for (auto it = s.lower_bound({pfile::LayerRec, 0}); it != s.end() && it->first.first == pfile::LayerRec; ++it) {
        pdoc::Layer l;
        if (pdoc::decodeLayer(bytes(it->second), &l)) layers[l.id] = std::move(l); else ++bad;
    }
    for (auto it = s.lower_bound({pfile::DrawingRec, 0}); it != s.end() && it->first.first == pfile::DrawingRec; ++it) {
        pdoc::Drawing dr;
        if (pdoc::decodeDrawing(bytes(it->second), &dr)) d->drawings[dr.id] = std::move(dr); else ++bad;
    }
    std::vector<uint64_t> numbers;
    for (auto it = s.lower_bound({pfile::Frames, 0}); it != s.end() && it->first.first == pfile::Frames; ++it) numbers.push_back(it->first.second);
    std::set<int64_t> placed;
    const auto get = [&](uint32_t type, uint64_t key, std::vector<uint8_t>* v) {
        const auto it = s.find({type, key});
        return it != s.end() && (*v = bytes(it->second), true);
    };
    const auto layer = [&](int64_t id, pdoc::Layer* l) {
        const auto it = layers.find(id);
        return it != layers.end() && (*l = it->second, placed.insert(id), true);
    };
    *scene = pdoc::readAnimation(get, layer, 0, d, &d->nextId, &bad);
    pdoc::readOthers(get, layer, numbers, d, &bad);
    if (!*scene)  // sem a cena: as camadas pela ordem em que nasceram, os cenários por baixo
        for (const int kind : {1, 0}) for (const auto& kv : layers) if (!placed.count(kv.first) && (kv.second.kind == 1) == (kind == 1)) (d->number == 0 ? static_cast<pdoc::Animation*>(d) : &*std::find_if(d->parked.begin(), d->parked.end(), [](const pdoc::Animation& a) { return a.number == 0; }))->layers.push_back(kv.second);
    return bad;
}

inline int64_t modified(const std::string& path) {
    struct stat st{};
    return ::stat(path.c_str(), &st) == 0 ? static_cast<int64_t>(st.st_mtime) : -1;
}

}  // namespace detail

/** A cópia tem mais do que o original? (o disco perdeu o fim do ficheiro: uma falha de energia, por exemplo) */
inline bool copyIsAhead(const std::string& path, const pfile::Index& ix) {
    struct stat st{};
    if (::stat(safety::copyOf(path).c_str(), &st) != 0 || static_cast<uint64_t>(st.st_size) <= ix.committedEnd) return false;
    const detail::View c(safety::copyOf(path));
    return c.headed() && c.lineage() == ix.lineage && ix.lineage != 0;
}

/** Há alguma coisa de onde recuperar [path]? */
inline bool possible(const std::string& path) {
    for (const std::string& p : {path, safety::copyOf(path), path + ".compact", path + ".bak"}) if (detail::modified(p) >= 0) return true;
    return false;
}

/**
 * Recupera o projeto [path]: no fim há um ficheiro novo e são em [path]. Se não conseguir, fica tudo como estava.
 * [known]: o que se sabe dele por outro lado (a lista de projetos: nome, folha), se isso se tiver perdido.
 */
inline Report recover(const std::string& path, const std::map<std::string, std::string>& known = {}) {
    using namespace detail;
    Report rep;
    safety::keeper().settle(path);
    const View main(path), copy(safety::copyOf(path)), fresh(path + ".compact"), old(path + ".bak");
    // a cópia é a do original? (sem cabeçalho não se sabe: só deixa de o ser no instante depois de uma compactação)
    const bool twins = main.size() && copy.size() && copy.headed() && (!main.headed() || main.lineage() == copy.lineage());
    std::vector<Story> stories;
    if (twins) stories.push_back(read(main, &copy));
    else {
        if (main.size()) stories.push_back(read(main, nullptr));
        if (copy.size()) stories.push_back(read(copy, nullptr));
    }
    if (fresh.size()) stories.push_back(read(fresh, nullptr));
    if (old.size()) stories.push_back(read(old, nullptr));
    // a mais recente primeiro; as outras só tapam buracos
    std::stable_sort(stories.begin(), stories.end(), [](const Story& a, const Story& b) { return a.seq > b.seq; });
    while (!stories.empty() && stories.front().all.empty()) stories.erase(stories.begin());
    if (stories.empty()) { rep.err = tr("não há nada legível"); return rep; }
    Story& best = stories.front();
    rep.healed = best.healed;
    rep.damaged = best.damaged;

    // O que vem depois do último COMMIT só conta se a confirmação se perdeu com o estrago e se não piora nada.
    pdoc::Doc doc;
    bool scene = false;
    int bad = assemble(best.confirmed, &doc, &scene);
    State state = best.confirmed;
    if (best.tail && (best.damaged || best.confirmed.empty())) {
        pdoc::Doc more;
        bool s2 = false;
        const int b2 = assemble(best.all, &more, &s2);
        if (b2 <= bad && s2 >= scene && missing(more).size() <= missing(doc).size()) { doc = std::move(more); bad = b2; scene = s2; state = best.all; }
    }

    // buracos: outra história mais antiga pode ter a folha, a cena, uma camada, um desenho
    auto elsewhere = [&](const pfile::Key& k) -> Piece {
        for (size_t i = 1; i < stories.size(); ++i) {
            const auto it = stories[i].all.find(k);
            if (it != stories[i].all.end()) return it->second;
        }
        return {};
    };
    bool patched = false;
    const auto patch = [&](const pfile::Key& k) { if (!state.count(k)) if (const Piece p = elsewhere(k); p.p) { state[k] = p; patched = true; ++rep.older; } };
    for (const pfile::Key& k : {pfile::Key{pfile::Meta, 0}, pfile::Key{pfile::Extra, pdoc::kFilmKey}}) patch(k);
    std::set<int64_t> numbers{0};
    if (const auto r = state.find({pfile::Extra, pdoc::kFilmKey}); r != state.end()) {
        pdoc::Doc t;
        pdoc::Titles names;
        if (pdoc::decodeFilm(bytes(r->second), &t, &names)) for (const auto& kv : names.of) numbers.insert(kv.first);
    }
    for (const int64_t n : numbers) {
        const pfile::Key frames{pfile::Frames, static_cast<uint64_t>(n)};
        for (const pfile::Key& k : {frames, pfile::Key{pfile::Extra, pdoc::extraKey(n, pdoc::kSoundKey)}, pfile::Key{pfile::Extra, pdoc::extraKey(n, pdoc::kCameraKey)}, pfile::Key{pfile::Extra, pdoc::extraKey(n, pdoc::kPuppetKey)}}) patch(k);
        const auto f = state.find(frames);
        pdoc::Animation t;
        int64_t next = 0;
        std::vector<int64_t> order;
        if (f != state.end() && pdoc::decodeFrames(bytes(f->second), &t, &next, &order)) for (const int64_t id : order) patch({pfile::LayerRec, static_cast<uint64_t>(id)});
    }
    if (patched) bad = assemble(state, &doc, &scene);
    for (int64_t id : missing(doc)) {
        const pfile::Key k{pfile::DrawingRec, static_cast<uint64_t>(id)};
        const Piece p = elsewhere(k);
        pdoc::Drawing dr;
        if (p.p && pdoc::decodeDrawing(bytes(p), &dr)) { state[k] = p; ++rep.older; }
        else { dr = pdoc::Drawing{}; ++rep.lost; }  // fica em branco no seu sítio: os tempos da animação não mudam
        dr.id = id;
        doc.drawings[id] = std::move(dr);
    }
    rep.lost += bad;
    for (const pfile::Key& k : best.stale) if (state.count(k) && k.first != pfile::Blob) ++rep.older;

    // desenhos que nenhuma camada tem (a camada perdeu-se): numa camada própria, um por frame
    std::set<int64_t> used;
    doc.every([&](const pdoc::Animation& a) { for (const pdoc::Layer& l : a.layers) { used.insert(l.drawingIds.begin(), l.drawingIds.end()); used.insert(l.frames.begin(), l.frames.end()); } });
    pdoc::Layer extra;
    int64_t top = 0;
    doc.every([&](const pdoc::Animation& a) {
        top = std::max(top, a.number);
        for (const pdoc::Layer& l : a.layers) top = std::max(top, l.id);
        for (const pdoc::Track& t : a.tracks) { top = std::max(top, t.id); for (const pdoc::Clip& c : t.clips) top = std::max(top, c.id); }
    });
    for (const auto& kv : doc.drawings) {
        top = std::max(top, kv.first);
        if (!used.count(kv.first) && !kv.second.strokes.empty()) { extra.frames.push_back(kv.first); extra.drawingIds.push_back(kv.first); }
    }
    if (!extra.frames.empty() && (bad || !scene || doc.layers.empty())) {
        extra.id = ++top;
        extra.name = tr("Recuperado");
        rep.returned = static_cast<int>(extra.frames.size());
        doc.layers.push_back(extra);
    }
    doc.nextId = std::max(doc.nextId, top + 1);
    if (doc.drawings.empty() && doc.layers.empty() && doc.meta.empty()) { rep.err = tr("não há nada legível"); return rep; }
    for (const auto& kv : known) if (!doc.meta.count(kv.first)) doc.meta[kv.first] = kv.second;

    // o ficheiro novo, conferido antes de tomar o lugar do outro
    const std::string tmp = path + ".novo";
    std::remove(tmp.c_str());
    {
        pfile::Journal j;
        if (!j.open(tmp, true, &rep.err)) return rep;
        std::set<uint64_t> blobs;
        pdoc::blobsOf(doc, &blobs);
        for (uint64_t b : blobs) {
            const pfile::Key k{pfile::Blob, b};
            const auto it = state.find(k);
            const Piece p = it != state.end() ? it->second : elsewhere(k);
            if (p.p) j.put(pfile::Blob, b, p.p, p.n); else ++rep.lost;
        }
        pdoc::Saver saver;
        const pdoc::SaveResult r = saver.save(j, doc);
        if (!r.ok) { rep.err = r.err; j.close(); std::remove(tmp.c_str()); return rep; }
    }
    {
        pfile::Journal j;
        pdoc::Doc back;
        const bool fine = j.open(tmp, false, &rep.err) && j.writable() && pdoc::load(j, &back).ok && pdoc::canonical(back) == pdoc::canonical(doc);
        if (!fine) { j.close(); std::remove(tmp.c_str()); if (rep.err.empty()) rep.err = "o ficheiro novo não ficou bem"; return rep; }
    }
    if (detail::modified(path) >= 0) {
        std::string aside = path + ".danificado-" + std::to_string(static_cast<long long>(std::time(nullptr)));
        while (detail::modified(aside) >= 0) aside += "b";
        if (std::rename(path.c_str(), aside.c_str()) != 0) { rep.err = "não foi possível guardar o ficheiro estragado"; std::remove(tmp.c_str()); return rep; }
        if (std::rename(tmp.c_str(), path.c_str()) != 0) { std::rename(aside.c_str(), path.c_str()); std::remove(tmp.c_str()); rep.err = "não foi possível trocar o ficheiro"; return rep; }
    } else if (std::rename(tmp.c_str(), path.c_str()) != 0) {
        std::remove(tmp.c_str());
        rep.err = "não foi possível trocar o ficheiro";
        return rep;
    }
    pfile::syncFolderOf(path);
    std::remove((path + ".compact").c_str());
    rep.ok = true;
    rep.whole = rep.damaged == 0 && rep.older == 0 && rep.lost == 0 && rep.returned == 0 && twins && scene;  // só com os dois ficheiros se pode dizer que não falta nada
    return rep;
}

}  // namespace studio::rescue
