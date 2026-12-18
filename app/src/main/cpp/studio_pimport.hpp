// Importação dos projetos antigos (JSON v1, escritos pelo Kotlin) para o documento em C++ (studio_pdoc.hpp).
//
// Os projetos que já existem no telemóvel continuam a abrir: este leitor percorre o JSON, aceita as chaves por qualquer ordem
// (os ficheiros antigos foram escritos com a ordem do org.json) e devolve o Doc + os blobs (preenchimentos e imagens, que
// deixam de ir em base64 dentro do texto e passam a registos binários próprios).
//
// Recuperação: um ficheiro cortado a meio (falha de energia, duas gravações ao mesmo tempo) devolve tudo o que foi lido até
// ao ponto do corte, com `recovered = true`. Nunca devolve um projeto vazio por engano: sem quadros nem desenhos falha.
#pragma once
#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "studio_pdoc.hpp"

namespace studio::pimport {

// ---------- blobs ----------

struct FillBlob {
    int32_t x = 0, y = 0, w = 0, h = 0;
    float unit = 1.f;
    std::vector<int32_t> runs;
};
struct ImageBlob {
    int32_t w = 0, h = 0;
    float m[6] = {1, 0, 0, 1, 0, 0};  // a b c d tx ty
    std::vector<uint8_t> png;
};

inline std::vector<uint8_t> encodeFill(const FillBlob& f) {
    pdoc::Out o;
    o.i32(f.x); o.i32(f.y); o.i32(f.w); o.i32(f.h); o.f32(f.unit);
    o.u32(static_cast<uint32_t>(f.runs.size()));
    for (int32_t r : f.runs) o.i32(r);
    return o.b;
}
inline bool decodeFill(const std::vector<uint8_t>& v, FillBlob* f) {
    pdoc::In in(v.data(), v.size());
    f->x = in.i32(); f->y = in.i32(); f->w = in.i32(); f->h = in.i32(); f->unit = in.f32();
    const uint32_t n = in.count(4);
    f->runs.clear();
    f->runs.reserve(n);
    for (uint32_t i = 0; i < n && in.ok(); ++i) f->runs.push_back(in.i32());
    return in.ok();
}
inline std::vector<uint8_t> encodeImage(const ImageBlob& im) {
    pdoc::Out o;
    o.i32(im.w); o.i32(im.h);
    for (float v : im.m) o.f32(v);
    o.u32(static_cast<uint32_t>(im.png.size()));
    o.b.insert(o.b.end(), im.png.begin(), im.png.end());
    return o.b;
}
inline bool decodeImage(const std::vector<uint8_t>& v, ImageBlob* im) {
    pdoc::In in(v.data(), v.size());
    im->w = in.i32(); im->h = in.i32();
    for (float& x : im->m) x = in.f32();
    const uint32_t n = in.count(1);
    im->png.clear();
    im->png.reserve(n);
    for (uint32_t i = 0; i < n && in.ok(); ++i) im->png.push_back(in.u8());
    return in.ok();
}

// ---------- leitor de JSON ----------

class Reader {
public:
    Reader(const char* b, size_t n) : p_(b), e_(b + n) {}
    bool ok() const { return ok_; }
    const std::string& err() const { return err_; }
    bool fail(const char* m) {
        if (ok_) { ok_ = false; err_ = m; }
        return false;
    }

    int peek() {
        ws();
        return p_ < e_ ? static_cast<unsigned char>(*p_) : -1;
    }
    bool expect(char c) {
        if (!ok_) return false;
        if (peek() != static_cast<unsigned char>(c)) return fail("JSON inválido");
        ++p_;
        return true;
    }
    bool beginObject() { return expect('{'); }
    bool endObject() { return expect('}'); }
    bool beginArray() { return expect('['); }
    bool endArray() { return expect(']'); }

    /** Há mais um elemento no objeto/lista atual (consome a vírgula que o separa do anterior). */
    bool hasNext() {
        if (!ok_) return false;
        int c = peek();
        if (c == ',') { ++p_; c = peek(); }
        return c != '}' && c != ']' && c != -1;
    }
    bool name(std::string* out) { return str(out) && expect(':'); }

    bool str(std::string* out) {
        if (!expect('"')) return false;
        out->clear();
        while (true) {
            if (p_ >= e_) return fail("texto por fechar");
            const char c = *p_++;
            if (c == '"') return true;
            if (c != '\\') { out->push_back(c); continue; }
            if (p_ >= e_) return fail("texto por fechar");
            const char x = *p_++;
            switch (x) {
                case 'n': out->push_back('\n'); break;
                case 'r': out->push_back('\r'); break;
                case 't': out->push_back('\t'); break;
                case 'b': out->push_back('\b'); break;
                case 'f': out->push_back('\f'); break;
                case 'u': {
                    unsigned cp = 0;
                    if (!hex4(&cp)) return false;
                    if (cp >= 0xD800 && cp < 0xDC00 && p_ + 1 < e_ && p_[0] == '\\' && p_[1] == 'u') {
                        p_ += 2;
                        unsigned lo = 0;
                        if (!hex4(&lo)) return false;
                        if (lo >= 0xDC00 && lo < 0xE000) cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                        else { utf8(out, cp); cp = lo; }
                    }
                    utf8(out, cp);
                    break;
                }
                default: out->push_back(x); break;  // \" \\ \/
            }
        }
    }

    bool i64(int64_t* out) {
        char b[72];
        size_t n = 0;
        if (!token(b, sizeof b, &n)) return false;
        bool integral = true;
        for (size_t i = 0; i < n; ++i) if (!((b[i] >= '0' && b[i] <= '9') || (i == 0 && b[i] == '-'))) { integral = false; break; }
        if (integral) {
            errno = 0;
            char* end = nullptr;
            const long long v = std::strtoll(b, &end, 10);
            if (end == b + n && errno == 0) { *out = static_cast<int64_t>(v); return true; }
        }
        double d = 0;
        if (!toDouble(b, n, &d)) return false;
        if (d > 9.2e18) d = 9.2e18;
        if (d < -9.2e18) d = -9.2e18;
        *out = static_cast<int64_t>(d);
        return true;
    }
    bool f64(double* out) {
        char b[72];
        size_t n = 0;
        return token(b, sizeof b, &n) && toDouble(b, n, out);
    }
    bool f32(float* out) {
        double d = 0;
        if (!f64(&d)) return false;
        *out = static_cast<float>(d);
        return true;
    }
    bool boolean(bool* out) {
        char b[16];
        size_t n = 0;
        if (!token(b, sizeof b, &n)) return false;
        if (std::strcmp(b, "true") == 0) { *out = true; return true; }
        if (std::strcmp(b, "false") == 0) { *out = false; return true; }
        return fail("booleano inválido");
    }
    bool floats(std::vector<float>* out) {
        out->clear();
        if (!beginArray()) return false;
        while (hasNext()) { float v = 0; if (!f32(&v)) return false; out->push_back(v); }
        return endArray();
    }
    bool ints(std::vector<int32_t>* out) {
        out->clear();
        if (!beginArray()) return false;
        while (hasNext()) { int64_t v = 0; if (!i64(&v)) return false; out->push_back(static_cast<int32_t>(v)); }
        return endArray();
    }
    /** Texto base64 descodificado diretamente (sem criar a string). [valid] diz se o conteúdo era base64 correto. */
    bool b64(std::vector<uint8_t>* out, bool* valid) {
        out->clear();
        *valid = true;
        if (!expect('"')) return false;
        uint32_t acc = 0;
        int bits = 0;
        while (true) {
            if (p_ >= e_) return fail("texto por fechar");
            const unsigned char c = static_cast<unsigned char>(*p_++);
            if (c == '"') break;
            int v = -1;
            if (c >= 'A' && c <= 'Z') v = c - 'A';
            else if (c >= 'a' && c <= 'z') v = c - 'a' + 26;
            else if (c >= '0' && c <= '9') v = c - '0' + 52;
            else if (c == '+' || c == '-') v = 62;
            else if (c == '/' || c == '_') v = 63;
            else if (c == '=' || c == '\n' || c == '\r' || c == ' ') continue;
            else { *valid = false; continue; }
            acc = (acc << 6) | static_cast<uint32_t>(v);
            bits += 6;
            if (bits >= 8) { bits -= 8; out->push_back(static_cast<uint8_t>((acc >> bits) & 0xFF)); }
        }
        return true;
    }
    bool skipString() {
        if (!expect('"')) return false;
        while (true) {
            if (p_ >= e_) return fail("texto por fechar");
            const char c = *p_++;
            if (c == '"') return true;
            if (c == '\\') { if (p_ >= e_) return fail("texto por fechar"); ++p_; }
        }
    }
    bool skipValue(int depth = 0) {
        if (depth > 64) return fail("JSON demasiado fundo");
        switch (peek()) {
            case '{': {
                if (!beginObject()) return false;
                while (hasNext()) { if (!skipString() || !expect(':') || !skipValue(depth + 1)) return false; }
                return endObject();
            }
            case '[': {
                if (!beginArray()) return false;
                while (hasNext()) { if (!skipValue(depth + 1)) return false; }
                return endArray();
            }
            case '"': return skipString();
            default: { char b[72]; size_t n = 0; return token(b, sizeof b, &n); }
        }
    }

private:
    void ws() { while (p_ < e_ && (*p_ == ' ' || *p_ == '\n' || *p_ == '\r' || *p_ == '\t')) ++p_; }
    bool token(char* buf, size_t cap, size_t* n) {
        if (!ok_) return false;
        if (peek() == ',') { ++p_; ws(); }
        size_t k = 0;
        while (p_ < e_) {
            const char ch = *p_;
            if (ch == ',' || ch == '}' || ch == ']' || ch == ' ' || ch == '\n' || ch == '\r' || ch == '\t' || ch == ':') break;
            if (k + 1 >= cap) return fail("valor demasiado longo");
            buf[k++] = ch;
            ++p_;
        }
        buf[k] = 0;
        if (k == 0) return fail("valor em falta");
        *n = k;
        return true;
    }
    bool toDouble(const char* b, size_t n, double* out) {
        char* end = nullptr;
        const double d = std::strtod(b, &end);
        if (end != b + n) return fail("número inválido");
        *out = d;
        return true;
    }
    bool hex4(unsigned* out) {
        unsigned v = 0;
        for (int i = 0; i < 4; ++i) {
            if (p_ >= e_) return fail("texto por fechar");
            const char c = *p_++;
            int d = -1;
            if (c >= '0' && c <= '9') d = c - '0';
            else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
            else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
            if (d < 0) return fail("JSON inválido: \\u");
            v = v * 16 + static_cast<unsigned>(d);
        }
        *out = v;
        return true;
    }
    static void utf8(std::string* s, unsigned cp) {
        if (cp < 0x80) s->push_back(static_cast<char>(cp));
        else if (cp < 0x800) { s->push_back(static_cast<char>(0xC0 | (cp >> 6))); s->push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
        else if (cp < 0x10000) {
            s->push_back(static_cast<char>(0xE0 | (cp >> 12)));
            s->push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            s->push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            s->push_back(static_cast<char>(0xF0 | (cp >> 18)));
            s->push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            s->push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            s->push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }

    const char* p_;
    const char* e_;
    bool ok_ = true;
    std::string err_;
};

// ---------- importação ----------

struct Result {
    bool ok = false;
    bool recovered = false;   // o ficheiro estava cortado/estragado: devolve-se o que se salvou
    std::string err;
    pdoc::Doc doc;
    std::map<int64_t, std::vector<uint8_t>> blobs;  // id -> bytes (FillBlob/ImageBlob codificados)
    int strokes = 0;
    int droppedImages = 0;    // imagens com base64 inválido, não importadas
};

namespace detail {

struct LayerAcc {
    int64_t id = -1;
    std::string name;
    bool hasName = false;
    int32_t kind = 0;
    int32_t opacity = 100;
    bool visible = true;
    std::vector<std::pair<int64_t, pdoc::Drawing>> drawings;
    std::map<int64_t, int64_t> cels;
};

class Importer {
public:
    Importer(const char* data, size_t n, Result* res) : r_(data, n), res_(res) {}

    void run() {
        std::string key;
        bool parsed = false;
        if (r_.beginObject()) {
            parsed = true;
            while (r_.hasNext()) {
                if (!r_.name(&key)) { parsed = false; break; }
                if (!topLevel(key)) { parsed = false; break; }
            }
            if (parsed) parsed = r_.endObject();
        }
        parsedOk_ = parsed && r_.ok();
        finish();
    }

private:
    bool topLevel(const std::string& k) {
        int64_t v = 0;
        std::string s;
        if (k == "v") { if (!r_.i64(&v)) return false; version_ = v; return true; }
        if (k == "id" || k == "name" || k == "type") { if (!r_.str(&s)) return false; meta_[k] = s; return true; }
        if (k == "fps" || k == "w" || k == "h" || k == "created" || k == "modified") {
            if (!r_.i64(&v)) return false;
            meta_[k] = std::to_string(v);
            return true;
        }
        if (k == "nextId") { if (!r_.i64(&v)) return false; nextId_ = v; return true; }
        if (k == "currentFrame") { if (!r_.i64(&v)) return false; currentFrame_ = static_cast<int32_t>(v); return true; }
        if (k == "frameIds") {
            haveFrameIds_ = true;
            frameIds_.clear();
            if (!r_.beginArray()) return false;
            while (r_.hasNext()) { if (!r_.i64(&v)) return false; frameIds_.push_back(v); }
            return r_.endArray();
        }
        if (k == "layers") {
            if (!r_.beginArray()) return false;
            while (r_.hasNext()) {
                layers_.emplace_back();
                if (!readLayer(&layers_.back())) return false;
            }
            return r_.endArray();
        }
        return r_.skipValue();
    }

    bool readLayer(LayerAcc* a) {
        if (!r_.beginObject()) return false;
        std::string key, s;
        int64_t v = 0;
        while (r_.hasNext()) {
            if (!r_.name(&key)) return false;
            if (key == "id") { if (!r_.i64(&v)) return false; a->id = v; }
            else if (key == "name") { if (!r_.str(&s)) return false; a->name = s; a->hasName = true; }
            else if (key == "kind") { if (!r_.str(&s)) return false; a->kind = (s == "DRAWING") ? 0 : 1; }
            else if (key == "opacity") { if (!r_.i64(&v)) return false; a->opacity = static_cast<int32_t>(v); }
            else if (key == "visible") { bool b = true; if (!r_.boolean(&b)) return false; a->visible = b; }
            else if (key == "drawings") {
                if (!r_.beginArray()) return false;
                while (r_.hasNext()) { if (!readDrawing(a)) return false; }
                if (!r_.endArray()) return false;
            } else if (key == "cels") {
                if (!r_.beginArray()) return false;
                while (r_.hasNext()) {
                    int64_t f = 0, d = 0;
                    if (!r_.beginArray() || !r_.i64(&f) || !r_.i64(&d) || !r_.endArray()) return false;
                    a->cels[f] = d;
                }
                if (!r_.endArray()) return false;
            } else if (!r_.skipValue()) return false;
        }
        return r_.endObject();
    }

    bool readDrawing(LayerAcc* a) {
        int64_t id = -1;
        std::vector<pdoc::Stroke> strokes;
        bool good = r_.beginObject();
        std::string key;
        while (good && r_.hasNext()) {
            if (!r_.name(&key)) { good = false; break; }
            if (key == "id") { good = r_.i64(&id); }
            else if (key == "strokes") {
                good = r_.beginArray();
                while (good && r_.hasNext()) {
                    pdoc::Stroke st;
                    if (!readStroke(&st)) { good = false; break; }
                    strokes.push_back(std::move(st));
                }
                if (good) good = r_.endArray();
            } else good = r_.skipValue();
        }
        if (good) good = r_.endObject();
        // Um desenho cortado a meio aproveita-se com os traços já lidos (se se sabe o id).
        if (id >= 0) {
            pdoc::Drawing d;
            d.id = id;
            d.strokes = std::move(strokes);
            res_->strokes += static_cast<int>(d.strokes.size());
            a->drawings.emplace_back(id, std::move(d));
        }
        return good;
    }

    bool readStroke(pdoc::Stroke* s) {
        if (!r_.beginObject()) return false;
        std::string key, str;
        int64_t v = 0;
        std::vector<float> xy, pr, tm;
        while (r_.hasNext()) {
            if (!r_.name(&key)) return false;
            if (key == "c") { if (!r_.i64(&v)) return false; s->color = static_cast<uint32_t>(static_cast<uint64_t>(v)); }
            else if (key == "w") { if (!r_.f32(&s->width)) return false; }
            else if (key == "e") { bool b = false; if (!r_.boolean(&b)) return false; s->erase = b; }
            else if (key == "t") { if (!r_.f32(&s->taper)) return false; }
            else if (key == "k") { if (!r_.f32(&s->hardness)) return false; }
            else if (key == "b") { if (!r_.str(&str)) return false; s->brush = str; }
            else if (key == "m") { if (!r_.i64(&v)) return false; s->mode = static_cast<int32_t>(v); }
            else if (key == "p") { if (!r_.floats(&xy)) return false; }
            else if (key == "q") { if (!r_.floats(&pr)) return false; }
            else if (key == "tm") { if (!r_.floats(&tm)) return false; }
            else if (key == "f") { if (!readFill(s)) return false; }
            else if (key == "i") { if (!readImage(s)) return false; }
            else if (!r_.skipValue()) return false;
        }
        if (!r_.endObject()) return false;
        const size_t n = xy.size() / 2;
        s->pts.resize(n);
        for (size_t k = 0; k < n; ++k) {
            pdoc::Pt& p = s->pts[k];
            p.x = xy[2 * k];
            p.y = xy[2 * k + 1];
            p.p = k < pr.size() ? pr[k] : 1.f;
            p.t = k < tm.size() ? tm[k] : 0.f;
        }
        return true;
    }

    bool readFill(pdoc::Stroke* s) {
        FillBlob f;
        std::string key;
        int64_t v = 0;
        if (!r_.beginObject()) return false;
        while (r_.hasNext()) {
            if (!r_.name(&key)) return false;
            if (key == "x") { if (!r_.i64(&v)) return false; f.x = static_cast<int32_t>(v); }
            else if (key == "y") { if (!r_.i64(&v)) return false; f.y = static_cast<int32_t>(v); }
            else if (key == "w") { if (!r_.i64(&v)) return false; f.w = static_cast<int32_t>(v); }
            else if (key == "h") { if (!r_.i64(&v)) return false; f.h = static_cast<int32_t>(v); }
            else if (key == "u") { if (!r_.f32(&f.unit)) return false; }
            else if (key == "r") { if (!r_.ints(&f.runs)) return false; }
            else if (!r_.skipValue()) return false;
        }
        if (!r_.endObject()) return false;
        const int64_t id = nextBlob_++;
        res_->blobs[id] = encodeFill(f);
        s->fillBlob = id;
        return true;
    }

    bool readImage(pdoc::Stroke* s) {
        ImageBlob im;
        std::string key;
        int64_t v = 0;
        bool valid = true;
        if (!r_.beginObject()) return false;
        while (r_.hasNext()) {
            if (!r_.name(&key)) return false;
            if (key == "w") { if (!r_.i64(&v)) return false; im.w = static_cast<int32_t>(v); }
            else if (key == "h") { if (!r_.i64(&v)) return false; im.h = static_cast<int32_t>(v); }
            else if (key == "png") { if (!r_.b64(&im.png, &valid)) return false; }
            else if (key == "m") {
                std::vector<float> m;
                if (!r_.floats(&m)) return false;
                if (m.size() >= 6) for (int i = 0; i < 6; ++i) im.m[i] = m[static_cast<size_t>(i)];
            } else if (!r_.skipValue()) return false;
        }
        if (!r_.endObject()) return false;
        if (!valid || im.png.empty()) { ++res_->droppedImages; return true; }
        const int64_t id = nextBlob_++;
        res_->blobs[id] = encodeImage(im);
        s->imageBlob = id;
        return true;
    }

    void finish() {
        Result& R = *res_;
        if (version_ >= 0 && version_ != 1) { R.err = "Versão não suportada"; return; }
        if (!parsedOk_ && !r_.ok() && layers_.empty() && frameIds_.empty() && !haveFrameIds_) {
            R.err = r_.err().empty() ? "ficheiro ilegível" : r_.err();
            return;
        }
        if (parsedOk_ && !haveFrameIds_) { R.err = "frameIds em falta"; return; }
        if (parsedOk_ && layers_.empty() && version_ < 0) { R.err = "não é um projeto"; return; }

        // Camadas: ids de desenho repetidos entre camadas (ficheiros estragados) passam a ter id próprio.
        int64_t maxId = 0;
        for (int64_t f : frameIds_) maxId = std::max(maxId, f);
        for (const LayerAcc& a : layers_) {
            maxId = std::max(maxId, a.id);
            for (const auto& d : a.drawings) maxId = std::max(maxId, d.first);
        }
        int64_t fresh = std::max(nextId_, maxId + 1);
        std::vector<pdoc::Layer> layers;
        std::vector<std::vector<std::pair<int64_t, int64_t>>> allCels;  // por camada: (id do quadro antigo, desenho)
        bool anyDrawing = false;
        size_t maxDrawings = 0;
        for (LayerAcc& a : layers_) {
            pdoc::Layer l;
            l.id = a.id;
            l.name = a.hasName ? a.name : "Camada";
            l.kind = a.kind;
            l.opacity = a.opacity;
            l.visible = a.visible;
            std::map<int64_t, int64_t> remap;
            std::vector<std::pair<int64_t, int64_t>> cl;
            for (auto& d : a.drawings) {
                int64_t id = d.first;
                if (R.doc.drawings.count(id)) {
                    const int64_t nid = fresh++;
                    remap[id] = nid;
                    id = nid;
                }
                d.second.id = id;
                R.doc.drawings[id] = std::move(d.second);
                l.drawingIds.push_back(id);
                anyDrawing = true;
            }
            maxDrawings = std::max(maxDrawings, l.drawingIds.size());
            for (const auto& c : a.cels) {
                auto it = remap.find(c.second);
                const int64_t did = it == remap.end() ? c.second : it->second;
                // Uma ligação a um desenho que não chegou a ser lido (ficheiro cortado) não é aproveitável.
                if (std::find(l.drawingIds.begin(), l.drawingIds.end(), did) == l.drawingIds.end()) continue;
                cl.emplace_back(c.first, did);
            }
            layers.push_back(std::move(l));
            allCels.push_back(std::move(cl));
        }

        std::vector<int64_t> ids = frameIds_;
        if (ids.empty()) {
            if (maxDrawings == 0) { R.err = "o ficheiro não tem quadros nem desenhos"; return; }
            for (size_t i = 0; i < maxDrawings; ++i) ids.push_back(static_cast<int64_t>(i) + 1);
        }
        if (layers.empty() || (!anyDrawing && ids.size() < 2)) { R.err = "o ficheiro não tem desenhos aproveitáveis"; return; }

        // Formato antigo: os quadros eram globais e cada camada tinha ligações (quadro -> desenho). Agora cada camada tem a sua
        // própria sequência: o frame i da camada é o desenho ligado ao quadro i (ou vazio). Camadas cortadas antes de "cels"
        // ficam com os desenhos pela ordem em que foram lidos.
        for (size_t li = 0; li < layers.size(); ++li) {
            pdoc::Layer& l = layers[li];
            l.tail = pdoc::TailEmpty;  // como era: depois do último frame a camada não mostra nada
            const std::vector<std::pair<int64_t, int64_t>>& cl = allCels[li];
            if (cl.empty() && !l.drawingIds.empty()) {
                for (size_t i = 0; i < l.drawingIds.size() && i < ids.size(); ++i) l.frames.push_back(l.drawingIds[i]);
            } else {
                std::map<int64_t, int64_t> byFrame(cl.begin(), cl.end());
                for (int64_t fid : ids) {
                    auto it = byFrame.find(fid);
                    l.frames.push_back(it == byFrame.end() ? -1 : it->second);
                }
            }
            while (l.frames.size() > 1 && l.frames.back() == -1) l.frames.pop_back();  // vazios no fim não contam
            if (l.frames.empty()) l.frames.push_back(-1);
        }

        for (int64_t f : ids) maxId = std::max(maxId, f);
        R.doc.sceneLength = static_cast<int32_t>(ids.size());  // a duração que o projeto tinha
        R.doc.layers = std::move(layers);
        R.doc.nextId = std::max(fresh, std::max(nextId_, maxId + 1));
        R.doc.currentFrame = std::min<int32_t>(std::max<int32_t>(currentFrame_, 0), R.doc.length() - 1);
        R.doc.meta = meta_;
        R.doc.meta["importedFrom"] = "json1";
        R.recovered = !parsedOk_;
        R.ok = true;
    }

    Reader r_;
    Result* res_;
    bool parsedOk_ = false;
    int64_t version_ = -1;
    int64_t nextId_ = 0;
    int32_t currentFrame_ = 0;
    bool haveFrameIds_ = false;
    std::vector<int64_t> frameIds_;
    std::vector<LayerAcc> layers_;
    std::map<std::string, std::string> meta_;
    int64_t nextBlob_ = 1;
};

}  // namespace detail

/** Lê um projeto JSON v1. [fallback] preenche o que o cabeçalho (perdido num ficheiro cortado) não tem: id, name, fps, w, h, created, modified, type. */
inline Result importJson(const char* data, size_t n, const std::map<std::string, std::string>& fallback = {}) {
    Result r;
    detail::Importer imp(data, n, &r);
    imp.run();
    if (r.ok) for (const auto& kv : fallback) if (!r.doc.meta.count(kv.first)) r.doc.meta[kv.first] = kv.second;
    return r;
}

/** Grava o projeto importado no diário: primeiro os blobs, depois o documento, tudo numa só confirmação. */
inline bool writeToJournal(const Result& r, pfile::Journal& j, pdoc::Saver& sv, std::string* err) {
    if (!r.ok) { if (err) *err = r.err; return false; }
    for (const auto& kv : r.blobs) j.put(pfile::Blob, static_cast<uint64_t>(kv.first), kv.second);
    sv.markAll();
    pdoc::SaveResult s = sv.save(j, r.doc);
    if (!s.ok && err) *err = s.err;
    return s.ok;
}

}  // namespace studio::pimport
