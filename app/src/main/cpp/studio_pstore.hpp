// Projeto aberto em disco: diário binário (studio_pfile.hpp) + documento em memória (studio_pdoc.hpp) + gravação incremental.
//
// Quem edita entrega só o que mudou (um desenho, uma camada, a cena); a gravação
// acrescenta ao ficheiro apenas os registos cujo conteúdo mudou, com checksum e confirmação (commit) no fim.
//
// Preenchimentos e imagens guardam-se como blobs endereçados pelo conteúdo (hash de 63 bits): a mesma imagem usada
// por vários traços, ou regravada, ocupa o ficheiro uma única vez. Os blobs que já ninguém usa saem na compactação.
// Quando o ficheiro cresce muito acima do que está vivo, é reescrito (compactação) e o anterior fica em <ficheiro>.bak
// (num projeto protegido não: já há a cópia de segurança, studio_safety.hpp).
// Ao lado vai <ficheiro>.info (texto pequeno) com a identidade do projeto, para listar os projetos sem abrir os ficheiros.
#pragma once
#include <cstdint>
#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "studio_pdoc.hpp"
#include "studio_pfile.hpp"
#include "studio_pimport.hpp"
#include "studio_safety.hpp"

namespace studio::pstore {

inline uint64_t hash64(const std::vector<uint8_t>& v) {
    uint64_t h = 1469598103934665603ULL;
    for (uint8_t b : v) { h ^= b; h *= 1099511628211ULL; }
    h ^= static_cast<uint64_t>(v.size()) * 0x9E3779B97F4A7C15ULL;
    return h & 0x7FFFFFFFFFFFFFFFULL;  // 63 bits: cabe no id (com sinal) do traço
}

/** Um traço a entregar ao documento (os ponteiros só precisam de valer durante a chamada). */
struct StrokeIn {
    uint32_t color = 0xFF000000u;
    float width = 4.f, taper = 0.6f, hardness = 1.f;
    bool erase = false;
    int32_t mode = 0;
    std::string brush;
    const float* xy = nullptr;           // 2*n
    const float* pressure = nullptr;     // n ou nulo (= 1)
    const float* time = nullptr;         // n ou nulo (= 0)
    size_t n = 0;
    const int32_t* fill = nullptr;       // x, y, w, h, bits(unit), corridas...
    size_t fillLen = 0;
    const uint8_t* png = nullptr;
    size_t pngLen = 0;
    const float* img = nullptr;          // w, h, a, b, c, d, tx, ty
};

/** Um traço lido do documento. */
struct StrokeOut {
    pdoc::Stroke s;
    bool hasFill = false, hasImage = false;
    pimport::FillBlob fill;
    pimport::ImageBlob image;
};

struct CommitStats {
    bool ok = false;
    size_t records = 0;
    uint64_t bytes = 0;
    uint64_t fileSize = 0;
    bool compacted = false;
    std::string err;
};

class Project {
public:
    pdoc::Doc doc;
    std::string err;
    uint64_t compactMinBytes = 8ull << 20;  // só compacta ficheiros maiores do que isto...
    uint32_t compactFactor = 3;             // ...e que ocupem mais de N vezes o que está vivo

    const std::string& path() const { return path_; }
    pfile::Journal& journal() { return j_; }
    pimport::Result* importReport() { return report_.get(); }

    /** Cria um projeto novo (apaga o que lá estivesse). */
    bool create(const std::string& path) {
        std::remove(path.c_str());
        path_ = path;
        doc = pdoc::Doc{};
        sv_ = pdoc::Saver{};
        if (!j_.open(path, true, &err)) return false;
        sv_.markAll();
        return true;
    }

    /** Abre um projeto existente. Recusa (sem tocar no ficheiro) o que não for um diário íntegro. */
    bool open(const std::string& path) {
        path_ = path;
        if (!j_.open(path, false, &err)) return false;
        const pfile::Index& ix = j_.index();
        if (ix.badHeader) { err = "o ficheiro não é um projeto"; j_.close(); return false; }
        if (ix.corrupt) { err = "o ficheiro está estragado a meio"; j_.close(); return false; }
        const pdoc::LoadReport r = pdoc::load(j_, &doc, &sv_);
        if (!r.ok) { err = r.err; j_.close(); return false; }
        badRecords_ = r.badRecords;
        missingDrawings_ = r.missingDrawings;
        return true;
    }
    int badRecords() const { return badRecords_; }
    int missingDrawings() const { return missingDrawings_; }

    /** Projeto vindo de fora: um diário (copiado e verificado) ou JSON v1 (convertido). Cria [dest]. */
    static std::unique_ptr<Project> importBytes(const std::vector<uint8_t>& bytes, const std::string& dest,
                                                const std::map<std::string, std::string>& fallback, std::string* err) {
        auto p = std::make_unique<Project>();
        const bool isJournal = bytes.size() >= 8 && std::memcmp(bytes.data(), "ANSTPRJ1", 8) == 0;
        if (isJournal) {
            const std::string tmp = dest + ".import";
            FILE* f = std::fopen(tmp.c_str(), "wb");
            if (!f) { *err = "não foi possível criar o ficheiro"; return nullptr; }
            const bool wrote = std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size() && std::fflush(f) == 0;
            std::fclose(f);
            if (!wrote) { std::remove(tmp.c_str()); *err = "não foi possível escrever o ficheiro"; return nullptr; }
            std::remove(dest.c_str());
            if (std::rename(tmp.c_str(), dest.c_str()) != 0) { std::remove(tmp.c_str()); *err = "não foi possível guardar o ficheiro"; return nullptr; }
            if (!p->open(dest)) { *err = p->err; std::remove(dest.c_str()); return nullptr; }
            return p;
        }
        pimport::Result r = pimport::importJson(reinterpret_cast<const char*>(bytes.data()), bytes.size(), fallback);
        if (!r.ok) { *err = r.err; return nullptr; }
        if (!p->create(dest)) { *err = p->err; return nullptr; }
        p->doc = r.doc;
        p->report_ = std::make_unique<pimport::Result>();
        p->report_->recovered = r.recovered;
        p->report_->strokes = r.strokes;
        p->report_->droppedImages = r.droppedImages;
        p->report_->ok = true;
        for (const auto& kv : r.blobs) p->j_.put(pfile::Blob, static_cast<uint64_t>(kv.first), kv.second);
        CommitStats st = p->commit();
        if (!st.ok) { *err = st.err; std::remove(dest.c_str()); return nullptr; }
        return p;
    }

    /** Ao limpar o ficheiro, junta os blobs que já não estão em nenhum desenho mas ainda fazem falta (histórico, área de transferência). */
    std::function<void(std::set<uint64_t>&)> keepBlobs;

    // ---------- entrega do que mudou ----------

    void setMeta(const std::string& k, const std::string& v) { doc.meta[k] = v; }
    void setScene(int32_t currentFrame, int32_t sceneLength, int64_t nextId) {
        doc.currentFrame = currentFrame;
        doc.sceneLength = sceneLength;
        doc.nextId = nextId;
    }
    void setLayer(size_t index, const pdoc::Layer& l) {
        if (index >= doc.layers.size()) doc.layers.resize(index + 1);
        doc.layers[index] = l;
    }
    void trimLayers(size_t n) { if (doc.layers.size() > n) doc.layers.resize(n); }

    void beginDrawing(int64_t id) {
        building_ = pdoc::Drawing{};
        building_.id = id;
        inDrawing_ = true;
    }
    bool addStroke(const StrokeIn& in) {
        if (!inDrawing_) return false;
        pdoc::Stroke s;
        makeStroke(in, &s);
        building_.strokes.push_back(std::move(s));
        return true;
    }
    /** Converte um traço de fora no formato do documento (preenchimentos e imagens vão para blobs). Não toca no documento. */
    void makeStroke(const StrokeIn& in, pdoc::Stroke* out) {
        pdoc::Stroke& s = *out;
        s = pdoc::Stroke{};
        s.color = in.color; s.width = in.width; s.taper = in.taper; s.hardness = in.hardness;
        s.erase = in.erase; s.mode = in.mode; s.brush = in.brush;
        s.pts.resize(in.n);
        for (size_t k = 0; k < in.n; ++k) {
            s.pts[k].x = in.xy[2 * k];
            s.pts[k].y = in.xy[2 * k + 1];
            s.pts[k].p = in.pressure ? in.pressure[k] : 1.f;
            s.pts[k].t = in.time ? in.time[k] : 0.f;
        }
        if (in.fill && in.fillLen >= 5) {
            pimport::FillBlob f;
            f.x = in.fill[0]; f.y = in.fill[1]; f.w = in.fill[2]; f.h = in.fill[3];
            std::memcpy(&f.unit, &in.fill[4], 4);
            f.runs.assign(in.fill + 5, in.fill + in.fillLen);
            s.fillBlob = static_cast<int64_t>(stageBlob(pimport::encodeFill(f)));
        }
        if (in.png && in.pngLen > 0 && in.img) {
            pimport::ImageBlob im;
            im.w = static_cast<int32_t>(in.img[0]); im.h = static_cast<int32_t>(in.img[1]);
            for (int i = 0; i < 6; ++i) im.m[i] = in.img[2 + i];
            im.png.assign(in.png, in.png + in.pngLen);
            s.imageBlob = static_cast<int64_t>(stageBlob(pimport::encodeImage(im)));
        }
    }
    void endDrawing() {
        if (!inDrawing_) return;
        sv_.markDrawing(building_.id);
        doc.drawings[building_.id] = std::move(building_);
        building_ = pdoc::Drawing{};
        inDrawing_ = false;
    }
    /** O desenho foi alterado diretamente em [doc] (pelo editor de histórico): a próxima gravação volta a codificá-lo. */
    void touchDrawing(int64_t id) { sv_.markDrawing(id); }
    /** Mantém só estes desenhos (os outros foram apagados pelo editor). */
    void keepDrawings(const std::vector<int64_t>& ids) {
        const std::set<int64_t> keep(ids.begin(), ids.end());
        for (auto it = doc.drawings.begin(); it != doc.drawings.end();) {
            if (keep.count(it->first)) ++it; else it = doc.drawings.erase(it);
        }
    }

    // ---------- leitura ----------

    bool strokeAt(int64_t drawingId, size_t i, StrokeOut* out) {
        auto it = doc.drawings.find(drawingId);
        if (it == doc.drawings.end() || i >= it->second.strokes.size()) return false;
        out->s = it->second.strokes[i];
        out->hasFill = out->hasImage = false;
        std::vector<uint8_t> v;
        if (out->s.fillBlob >= 0 && readBlob(static_cast<uint64_t>(out->s.fillBlob), &v) && pimport::decodeFill(v, &out->fill)) out->hasFill = true;
        if (out->s.imageBlob >= 0 && readBlob(static_cast<uint64_t>(out->s.imageBlob), &v) && pimport::decodeImage(v, &out->image)) out->hasImage = true;
        return true;
    }

    /** Guarda um ficheiro (um som) e devolve o número por que se pede. */
    /** Um ficheiro que se guardou com [keepFile]. */
    bool openFile(int64_t file, std::vector<uint8_t>* out) { return file >= 0 && readBlob(static_cast<uint64_t>(file), out); }
    int64_t keepFile(std::vector<uint8_t> bytes) { return static_cast<int64_t>(stageBlob(std::move(bytes))); }
    /** Onde está no ficheiro do projeto, para outro fio o ler; ou, se ainda não se gravou, os próprios bytes. */
    bool whereIs(int64_t blob, uint64_t* off, uint32_t* len, const std::vector<uint8_t>** staged) const {
        const uint64_t key = static_cast<uint64_t>(blob);
        const auto s = staged_.find(key);
        *staged = s != staged_.end() ? &s->second : nullptr;
        if (*staged) return true;
        const auto& live = j_.index().live;
        const auto it = live.find(pfile::Key{pfile::Blob, key});
        if (it == live.end()) return false;
        *off = it->second.off;
        *len = it->second.len;
        return true;
    }

    // ---------- gravação ----------

    /** A partir daqui mantém-se a cópia de segurança (<ficheiro>.copia) sempre igual ao ficheiro. */
    void protect() {
        guarded_ = true;
        safety::keeper().follow(path_, j_.index().committedEnd, j_.index().lineage);
    }

    /** [sync] = só volta com tudo no disco; senão, num projeto protegido, isso faz-se noutro fio e ninguém espera. */
    CommitStats commit(bool sync = true) {
        CommitStats st;
        if (!j_.writable()) { st.err = "ficheiro não gravável"; return st; }
        for (const auto& kv : staged_) if (!j_.has(pfile::Blob, kv.first)) j_.put(pfile::Blob, kv.first, kv.second);
        pdoc::SaveResult r = sv_.save(j_, doc, sync || !guarded_);
        if (!r.ok) { st.err = r.err; return st; }
        staged_.clear();
        st.ok = true;
        st.records = r.records;
        st.bytes = r.bytes;
        writeInfo();
        st.compacted = maybeCompact();
        st.fileSize = j_.index().fileSize;
        if (guarded_) safety::keeper().follow(path_, j_.index().committedEnd, j_.index().lineage);
        return st;
    }

    void close() { j_.close(); }
    /** Gravado, sem histórico e a fechar: o que já ninguém usa sai do ficheiro, noutro fio, se fizer diferença. */
    void lighten() {
        if (!guarded_ || !j_.writable()) return;
        std::set<uint64_t> used;
        pdoc::blobsOf(doc, &used);
        const pfile::Index& ix = j_.index();
        std::vector<uint64_t> unused;
        uint64_t live = ix.liveBytes();
        for (const uint64_t k : j_.keys(pfile::Blob)) if (!used.count(k)) { unused.push_back(k); live -= ix.live.at({pfile::Blob, k}).len; }
        const uint64_t waste = ix.fileSize - std::min(ix.fileSize, live);
        if (waste < slimBytes || (waste < slimBytes * 8 && waste * 4 < live)) return;
        close();
        safety::keeper().slim(path_, std::move(unused));
    }
    uint64_t slimBytes = 4ull << 20;  // menos do que isto a mais não vale uma escrita

    // ---------- identidade (lista de projetos) ----------

    static constexpr const char* kInfoKeys[] = {"id", "name", "fps", "w", "h", "created", "modified", "type", "frames", "paper", "fx", "fy", "fw", "fh", "guides", "sector"};
    static std::string infoPath(const std::string& path) { return path + ".info"; }
    static bool readInfo(const std::string& path, std::map<std::string, std::string>* out) {
        FILE* f = std::fopen(infoPath(path).c_str(), "rb");
        if (!f) return false;
        std::string text;
        char buf[1024];
        size_t n;
        while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) text.append(buf, n);
        std::fclose(f);
        out->clear();
        size_t pos = 0;
        while (pos < text.size()) {
            size_t e = text.find('\n', pos);
            if (e == std::string::npos) e = text.size();
            const size_t q = text.find('=', pos);
            if (q != std::string::npos && q < e) (*out)[text.substr(pos, q - pos)] = text.substr(q + 1, e - q - 1);
            pos = e + 1;
        }
        return out->count("id") != 0;
    }
    /** Escreve a ficha ao lado do ficheiro [path] (trocada de uma vez: nunca fica a meio). */
    static bool saveInfo(const std::string& path, const std::map<std::string, std::string>& m) {
        std::string text;
        for (const char* k : kInfoKeys) {
            const auto it = m.find(k);
            if (it == m.end()) continue;
            std::string v = it->second;
            for (char& c : v) if (c == '\n' || c == '\r') c = ' ';
            text += std::string(k) + "=" + v + "\n";
        }
        const std::string tmp = infoPath(path) + ".tmp";
        FILE* f = std::fopen(tmp.c_str(), "wb");
        if (!f) return false;
        const bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size() && std::fflush(f) == 0;
        std::fclose(f);
        if (ok && std::rename(tmp.c_str(), infoPath(path).c_str()) == 0) return true;
        std::remove(tmp.c_str());
        return false;
    }

private:
    uint64_t stageBlob(std::vector<uint8_t> bytes) {
        const uint64_t key = hash64(bytes);
        if (!staged_.count(key) && !j_.has(pfile::Blob, key)) staged_[key] = std::move(bytes);
        return key;
    }
    bool readBlob(uint64_t key, std::vector<uint8_t>* v) {
        auto it = staged_.find(key);
        if (it != staged_.end()) { *v = it->second; return true; }
        return j_.read(pfile::Blob, key, v);
    }

    void writeInfo() {
        std::map<std::string, std::string> m;
        for (const char* k : kInfoKeys) if (const auto it = doc.meta.find(k); it != doc.meta.end()) m[k] = it->second;
        m["frames"] = std::to_string(doc.length());
        if (m == info_) return;
        if (saveInfo(path_, m)) info_ = m;
    }

    /** O ficheiro só cresce; quando ocupa muito mais do que o que está vivo, reescreve-se (o anterior fica em .bak). */
    bool maybeCompact() {
        const pfile::Index& ix = j_.index();
        const uint64_t live = ix.liveBytes();
        if (ix.fileSize < compactMinBytes || ix.fileSize < live * compactFactor) return false;
        // Blobs que já nenhum traço usa.
        std::set<uint64_t> used;
        pdoc::blobsOf(doc, &used);
        if (keepBlobs) keepBlobs(used);
        for (uint64_t k : j_.keys(pfile::Blob)) if (!used.count(k)) j_.remove(pfile::Blob, k);
        std::string e;
        if (j_.hasStaged() && !j_.commit(&e)) return false;
        const std::string tmp = path_ + ".compact";
        if (!j_.compactTo(tmp, &e)) return false;
        j_.close();
        const bool swapped = pfile::Journal::replaceFile(tmp, path_, guarded_ ? "" : path_ + ".bak");
        if (!swapped) std::remove(tmp.c_str());
        std::string e2;
        if (!j_.open(path_, false, &e2)) return false;
        sv_.adopt(j_);
        return swapped;
    }

    std::string path_;
    std::map<std::string, std::string> info_;  // a ficha como está escrita
    pfile::Journal j_;
    pdoc::Saver sv_;
    pdoc::Drawing building_;
    bool inDrawing_ = false, guarded_ = false;
    std::map<uint64_t, std::vector<uint8_t>> staged_;
    std::unique_ptr<pimport::Result> report_;
    int badRecords_ = 0, missingDrawings_ = 0;
};

}  // namespace studio::pstore
