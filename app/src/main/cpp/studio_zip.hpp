// Ler um ZIP em C++, sem bibliotecas: a lista do que tem dentro e um ficheiro de cada vez (nunca o arquivo todo em memória).
#pragma once
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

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
        list_.clear();
        f_.reset(std::fopen(path.c_str(), "rb"));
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

private:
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

}  // namespace studio::zip
