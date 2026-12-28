// Ler e fazer um ZIP em C++, sem bibliotecas: a lista do que tem dentro e um ficheiro de cada vez (nunca o arquivo todo em memória).
#pragma once
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "studio_pfile.hpp"
#include "studio_png.hpp"

namespace studio::zip {

/** Ordem de gente: "cena 2" vem antes de "cena 10", e maiúsculas não contam. */
inline bool before(const std::string& a, const std::string& b) {
    size_t i = 0, j = 0;
    const auto digit = [](char c) { return c >= '0' && c <= '9'; };
    while (i < a.size() && j < b.size()) {
        if (digit(a[i]) && digit(b[j])) {
            while (i < a.size() && a[i] == '0') ++i;
            while (j < b.size() && b[j] == '0') ++j;
            const size_t p = i, q = j;
            while (i < a.size() && digit(a[i])) ++i;
            while (j < b.size() && digit(b[j])) ++j;
            if (i - p != j - q) return i - p < j - q;
            const int c = a.compare(p, i - p, b, q, j - q);
            if (c) return c < 0;
        } else {
            const int x = std::tolower(static_cast<unsigned char>(a[i])), y = std::tolower(static_cast<unsigned char>(b[j]));
            if (x != y) return x < y;
            ++i; ++j;
        }
    }
    if (a.size() - i != b.size() - j) return a.size() - i < b.size() - j;
    return a < b;  // "1" e "01": uma ordem certa, seja qual for
}

struct Entry { std::string name; uint32_t packed = 0, size = 0, at = 0; uint16_t method = 0; };

class Archive {
public:
    static constexpr uint32_t kMost = 256u << 20;  // o maior ficheiro que se abre

    bool open(const std::string& path) {
        f_.reset(std::fopen(path.c_str(), "rb"));
        return index();
    }
    /** O mesmo com um que já está na memória, e lá tem de continuar enquanto se lê. */
    bool open(const uint8_t* data, size_t n) {
        f_.reset(n ? fmemopen(const_cast<uint8_t*>(data), n, "rb") : nullptr);
        return index();
    }
    const std::vector<Entry>& list() const { return list_; }
    bool read(const Entry& e, std::vector<uint8_t>* out) {
        std::vector<uint8_t> h, in;
        out->clear();
        if (e.size == 0 || e.size > kMost || e.packed > kMost || !get(e.at, 30, &h) || u32(h.data()) != 0x04034b50) return false;
        const uint64_t at = uint64_t{e.at} + 30 + u16(&h[26]) + u16(&h[28]);
        if (at > 0xFFFFFFFFu || !get(static_cast<uint32_t>(at), e.packed, &in)) return false;
        if (e.method == 0) { *out = std::move(in); return out->size() == e.size; }
        if (e.method != 8) return false;
        out->reserve(e.size);
        return png::detail::inflate(in.data(), in.size(), *out, e.size) && out->size() == e.size;
    }

    /** Tira um ficheiro para [path], aos bocados se não estiver comprimido (os projetos grandes não cabem na memória). */
    bool extract(const Entry& e, const std::string& path) {
        std::vector<uint8_t> part;
        std::unique_ptr<FILE, Close> to(std::fopen(path.c_str(), "wb"));
        bool ok = static_cast<bool>(to);
        if (ok && e.method == 8) ok = read(e, &part) && std::fwrite(part.data(), 1, part.size(), to.get()) == part.size();
        else if (ok) {
            ok = e.method == 0 && e.size == e.packed && get(e.at, 30, &part) && u32(part.data()) == 0x04034b50;
            uint64_t at = ok ? uint64_t{e.at} + 30 + u16(&part[26]) + u16(&part[28]) : 0;
            for (uint32_t left = e.size; ok && left > 0;) {
                const uint32_t n = std::min<uint32_t>(left, 1u << 18);
                ok = at + n <= 0xFFFFFFFFu && get(static_cast<uint32_t>(at), n, &part) && std::fwrite(part.data(), 1, n, to.get()) == n;
                at += n; left -= n;
            }
        }
        if (to && std::fclose(to.release()) != 0) ok = false;
        if (!ok) std::remove(path.c_str());
        return ok;
    }

private:
    bool index() {
        list_.clear();
        if (!f_ || std::fseek(f_.get(), 0, SEEK_END) != 0) return false;
        const long whole = std::ftell(f_.get());
        if (whole < 22 || whole > 0xFFFFFFFFl) return false;
        // o índice está no fim, antes de um comentário que quase nunca há
        const size_t tail = static_cast<size_t>(std::min(whole, 65557l));
        std::vector<uint8_t> t;
        if (!get(static_cast<uint32_t>(whole - static_cast<long>(tail)), tail, &t)) return false;
        for (size_t p = tail - 22 + 1; p-- > 0;) {
            if (u32(&t[p]) != 0x06054b50) continue;
            const uint32_t count = u16(&t[p + 10]), bytes = u32(&t[p + 12]), at = u32(&t[p + 16]);
            std::vector<uint8_t> d;
            if (count == 0xFFFF || uint64_t{at} + bytes > static_cast<uint64_t>(whole) || !get(at, bytes, &d)) return false;
            size_t q = 0;
            for (uint32_t i = 0; i < count; ++i) {
                if (q + 46 > d.size() || u32(&d[q]) != 0x02014b50) return false;
                const size_t n = u16(&d[q + 28]), skip = size_t{u16(&d[q + 30])} + u16(&d[q + 32]);
                if (q + 46 + n + skip > d.size()) return false;
                Entry e;
                e.name.assign(reinterpret_cast<const char*>(&d[q + 46]), n);
                e.method = u16(&d[q + 10]); e.packed = u32(&d[q + 20]); e.size = u32(&d[q + 24]); e.at = u32(&d[q + 42]);
                if (u16(&d[q + 8]) & 1) e.method = 0xFFFF;  // com palavra-passe: não se abre
                list_.push_back(std::move(e));
                q += 46 + n + skip;
            }
            return true;
        }
        return false;
    }
    static uint16_t u16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | p[1] << 8); }
    static uint32_t u32(const uint8_t* p) { return uint32_t{p[0]} | uint32_t{p[1]} << 8 | uint32_t{p[2]} << 16 | uint32_t{p[3]} << 24; }
    bool get(uint32_t at, size_t n, std::vector<uint8_t>* out) {
        out->resize(n);
        return std::fseek(f_.get(), static_cast<long>(at), SEEK_SET) == 0 && std::fread(out->data(), 1, n, f_.get()) == n;
    }
    struct Close { void operator()(FILE* f) const { if (f) std::fclose(f); } };
    std::unique_ptr<FILE, Close> f_;
    std::vector<Entry> list_;
};

/** Faz um ZIP, um ficheiro de cada vez e sem comprimir. Um que não chega ao fim não fica no disco. */
class Writer {
public:
    ~Writer() { if (f_) drop(); }
    bool open(const std::string& path) {
        path_ = path;
        at_ = 0; list_.clear(); ok_ = true;
        f_.reset(std::fopen(path.c_str(), "wb"));
        return f_ != nullptr;
    }
    bool begin(const std::string& name) {
        ok_ = ok_ && f_ && list_.size() < 65535;
        list_.push_back({name, 0, 0, static_cast<uint32_t>(at_), 0});
        crc_.push_back(0);
        head();
        return put(name.data(), name.size());
    }
    bool write(const void* data, size_t n) {
        crc_.back() = pfile::crc32(crc_.back(), data, n);
        list_.back().size += static_cast<uint32_t>(n);
        return put(data, n);
    }
    /** A soma e o tamanho só agora se sabem: volta-se ao princípio dele. */
    bool end() {
        const uint64_t here = at_;
        ok_ = ok_ && fseeko(f_.get(), static_cast<off_t>(list_.back().at), SEEK_SET) == 0;
        head();
        at_ = here;
        ok_ = ok_ && fseeko(f_.get(), static_cast<off_t>(here), SEEK_SET) == 0;
        return ok_;
    }
    bool finish() {
        const uint64_t index = at_;
        for (size_t i = 0; i < list_.size(); ++i) {
            say(0x02014b50, 4); say(20, 2); common(i); say(0, 2); say(0, 2); say(0, 2); say(0, 4); say(list_[i].at, 4);
            h_.insert(h_.end(), list_[i].name.begin(), list_[i].name.end());
        }
        const uint32_t n = static_cast<uint32_t>(list_.size()), size = static_cast<uint32_t>(h_.size());
        say(0x06054b50, 4); say(0, 4); say(n, 2); say(n, 2); say(size, 4); say(static_cast<uint32_t>(index), 4); say(0, 2);
        flush();
        if (!f_ || !ok_) { drop(); return false; }
        if (std::fclose(f_.release()) != 0) { std::remove(path_.c_str()); return false; }
        return true;
    }

private:
    struct Close { void operator()(FILE* f) const { if (f) std::fclose(f); } };
    void say(uint32_t v, int n) { while (n--) { h_.push_back(static_cast<uint8_t>(v)); v >>= 8; } }
    bool put(const void* data, size_t n) {
        ok_ = ok_ && at_ + n < 0xFFF00000u && std::fwrite(data, 1, n, f_.get()) == n;
        at_ += n;
        return ok_;
    }
    void flush() { put(h_.data(), h_.size()); h_.clear(); }
    /** O que se repete no princípio e no índice: versão, nomes em UTF-8, sem comprimir, 1/1/1980, soma, tamanhos. */
    void common(size_t i) {
        const Entry& e = list_[i];
        say(20, 2); say(0x800, 2); say(0, 2); say(0, 2); say(0x21, 2); say(crc_[i], 4); say(e.size, 4); say(e.size, 4); say(static_cast<uint32_t>(e.name.size()), 2); say(0, 2);
    }
    void head() { say(0x04034b50, 4); common(list_.size() - 1); flush(); }
    void drop() { f_.reset(); std::remove(path_.c_str()); }

    std::unique_ptr<FILE, Close> f_;
    std::string path_;
    std::vector<Entry> list_;
    std::vector<uint32_t> crc_;
    std::vector<uint8_t> h_;
    uint64_t at_ = 0;
    bool ok_ = true;
};

/** Um ZIP com ficheiros do disco: (o nome lá dentro, onde está). */
inline bool pack(const std::string& path, const std::vector<std::pair<std::string, std::string>>& files) {
    struct Close { void operator()(FILE* f) const { if (f) std::fclose(f); } };
    Writer to;
    bool ok = to.open(path);
    std::vector<uint8_t> part(1 << 18);
    for (const auto& [name, file] : files) {
        std::unique_ptr<FILE, Close> in(std::fopen(file.c_str(), "rb"));
        ok = ok && in && to.begin(name);
        while (ok) {
            const size_t n = std::fread(part.data(), 1, part.size(), in.get());
            if (n == 0) { ok = std::ferror(in.get()) == 0; break; }
            ok = to.write(part.data(), n);
        }
        ok = ok && to.end();
    }
    return ok && to.finish();
}
inline bool pack(const std::string& path, const std::string& name, const std::string& file) { return pack(path, {{name, file}}); }

}  // namespace studio::zip
