// Comprimir (DEFLATE, RFC 1951) em C++, sem bibliotecas: procura o que já apareceu até 32 KB atrás e escreve cada bloco com os seus
// próprios códigos de Huffman. É o que os PNG levam por dentro; quem lê é studio_png.hpp.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

namespace studio::deflate {

/** Comprimentos dos códigos para as contagens [f], nenhum acima de [most]. Com um só símbolo fica um código de um bit. */
inline std::vector<uint8_t> lengths(const std::vector<uint32_t>& f, int most) {
    std::vector<uint8_t> out(f.size(), 0);
    struct Node { uint64_t n; int a, b; };
    std::vector<Node> t;
    std::vector<int> leaf;
    for (size_t i = 0; i < f.size(); ++i) if (f[i]) { t.push_back({f[i], -1, static_cast<int>(i)}); leaf.push_back(static_cast<int>(i)); }
    if (leaf.empty()) return out;
    if (leaf.size() == 1) { out[static_cast<size_t>(leaf[0])] = 1; return out; }
    std::sort(t.begin(), t.end(), [](const Node& x, const Node& y) { return x.n != y.n ? x.n < y.n : x.b < y.b; });
    const size_t n = t.size();
    // duas filas, ambas por ordem: as folhas e o que se foi juntando
    size_t p = 0, q = n;
    const auto least = [&] { return static_cast<int>(p < n && (q >= t.size() || t[p].n <= t[q].n) ? p++ : q++); };
    for (size_t k = 0; k + 1 < n; ++k) { const int a = least(), b = least(); t.push_back({t[static_cast<size_t>(a)].n + t[static_cast<size_t>(b)].n, a, b}); }
    std::vector<int> deep(t.size(), 0);
    std::vector<int> count(static_cast<size_t>(most) + 1, 0);
    for (size_t i = t.size(); i-- > 0;) {
        if (i >= n) { deep[static_cast<size_t>(t[i].a)] = deep[static_cast<size_t>(t[i].b)] = deep[i] + 1; continue; }
        ++count[static_cast<size_t>(std::min(most, deep[i]))];
    }
    // os que passavam do limite ficaram nele: gastam de mais, e recupera-se alongando outros
    int64_t used = 0;
    for (int k = 1; k <= most; ++k) used += static_cast<int64_t>(count[static_cast<size_t>(k)]) << (most - k);
    while (used > int64_t{1} << most) {
        --count[static_cast<size_t>(most)];
        for (int k = most - 1; k > 0; --k) if (count[static_cast<size_t>(k)]) { --count[static_cast<size_t>(k)]; count[static_cast<size_t>(k) + 1] += 2; break; }
        --used;
    }
    size_t i = 0;  // os mais raros levam os mais compridos
    for (int k = most; k > 0; --k) for (int c = count[static_cast<size_t>(k)]; c > 0; --c) out[static_cast<size_t>(t[i++].b)] = static_cast<uint8_t>(k);
    return out;
}

/** Os códigos que esses comprimentos dão, já com os bits pela ordem em que se escrevem. */
inline std::vector<uint16_t> codes(const std::vector<uint8_t>& len) {
    uint32_t count[16] = {}, next[16] = {};
    for (const uint8_t l : len) ++count[l];
    count[0] = 0;
    for (int k = 1; k < 16; ++k) next[k] = (next[k - 1] + count[k - 1]) << 1;
    std::vector<uint16_t> out(len.size(), 0);
    for (size_t i = 0; i < len.size(); ++i) {
        uint32_t c = len[i] ? next[len[i]]++ : 0, r = 0;
        for (int k = 0; k < len[i]; ++k) { r = r << 1 | (c & 1); c >>= 1; }
        out[i] = static_cast<uint16_t>(r);
    }
    return out;
}

/** Junta a [out] os [n] bytes de [src] comprimidos. */
class Packer {
public:
    void pack(const uint8_t* src, size_t n, std::vector<uint8_t>* out) {
        out_ = out;
        bits_ = 0; held_ = 0;
        head_.assign(size_t{1} << kHash, -1);
        prev_.assign(kWindow, -1);
        start();
        size_t i = 0;
        while (i < n) {
            const Match m = i + 4 <= n ? find(src, i, n) : Match{};
            if (m.len >= 4) {
                // vale a pena esperar um byte, se a seguir houver uma repetição maior
                if (m.len < 32 && i + 5 <= n) {
                    enter(src, i);
                    if (const Match next = find(src, i + 1, n); next.len > m.len) { literal(src[i]); ++i; copy(next); run(src, i, n, next.len, 0); i += static_cast<size_t>(next.len); room(); continue; }
                    copy(m); run(src, i, n, m.len, 1);
                } else { copy(m); run(src, i, n, m.len, 0); }
                i += static_cast<size_t>(m.len);
            } else {
                if (i + 4 <= n) enter(src, i);
                literal(src[i++]);
            }
            room();
        }
        block(true);
        if (held_ > 0) out_->push_back(static_cast<uint8_t>(bits_));
    }

private:
    static constexpr int kHash = 15, kTries = 12;
    static constexpr size_t kWindow = 32768, kBlock = 40000;
    struct Match { int len = 0, back = 0; };

    static uint32_t hash(const uint8_t* p) { uint32_t v; std::memcpy(&v, p, 4); return v * 2654435761u >> (32 - kHash); }
    void enter(const uint8_t* src, size_t i) { int32_t& h = head_[hash(src + i)]; prev_[i % kWindow] = h; h = static_cast<int32_t>(i); }
    /** Entra no índice o que a repetição saltou; das muito compridas só as pontas, que o meio é igual. */
    void run(const uint8_t* src, size_t i, size_t n, int len, int from) {
        for (int k = from; k < len; ++k) {
            if (len > 32 && k == 8) k = len - 8;
            if (i + static_cast<size_t>(k) + 4 <= n) enter(src, i + static_cast<size_t>(k));
        }
    }
    Match find(const uint8_t* src, size_t i, size_t n) const {
        Match best;
        const int most = static_cast<int>(std::min<size_t>(258, n - i));
        int32_t at = head_[hash(src + i)];
        for (int k = 0; k < kTries && at >= 0; ++k) {
            const size_t p = static_cast<size_t>(at);
            if (p >= i || i - p > kWindow - 1) break;
            if (src[p + static_cast<size_t>(best.len)] == src[i + static_cast<size_t>(best.len)]) {
                int l = 0;
                while (l + 8 <= most) { uint64_t a, b; std::memcpy(&a, src + p + l, 8); std::memcpy(&b, src + i + l, 8); if (a != b) break; l += 8; }
                while (l < most && src[p + static_cast<size_t>(l)] == src[i + static_cast<size_t>(l)]) ++l;
                if (l > best.len) { best = {l, static_cast<int>(i - p)}; if (l == most) break; }
            }
            const int32_t before = prev_[p % kWindow];
            if (before >= at) break;
            at = before;
        }
        return best;
    }

    static constexpr uint16_t kLenBase[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static constexpr uint8_t kLenMore[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static constexpr uint16_t kFarBase[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static constexpr uint8_t kFarMore[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    template <size_t N> static size_t slot(const uint16_t (&base)[N], int v) { return static_cast<size_t>(std::upper_bound(base, base + N, v) - base) - 1; }

    void start() { said_.clear(); lit_.assign(286, 0); far_.assign(30, 0); }
    void literal(uint8_t v) { said_.push_back(v); ++lit_[v]; }
    void copy(const Match& m) { said_.push_back(static_cast<uint32_t>(m.back) << 9 | static_cast<uint32_t>(m.len)); ++lit_[257 + slot(kLenBase, m.len)]; ++far_[slot(kFarBase, m.back)]; }
    void room() { if (said_.size() >= kBlock) { block(false); start(); } }

    void put(uint32_t v, int n) {
        bits_ |= static_cast<uint64_t>(v) << held_;
        held_ += n;
        while (held_ >= 8) { out_->push_back(static_cast<uint8_t>(bits_)); bits_ >>= 8; held_ -= 8; }
    }
    void block(bool last) {
        lit_[256] = 1;
        const std::vector<uint8_t> ll = lengths(lit_, 15);
        std::vector<uint8_t> dl = lengths(far_, 15);
        size_t nl = 286, nd = 30;
        while (nl > 257 && !ll[nl - 1]) --nl;
        while (nd > 1 && !dl[nd - 1]) --nd;
        // os comprimentos também vão comprimidos: 16 repete o anterior, 17 e 18 são zeros seguidos
        std::vector<uint8_t> all(ll.begin(), ll.begin() + static_cast<std::ptrdiff_t>(nl));
        all.insert(all.end(), dl.begin(), dl.begin() + static_cast<std::ptrdiff_t>(nd));
        struct Say { uint8_t s, more, bits; };
        std::vector<Say> says;
        std::vector<uint32_t> cf(19, 0);
        for (size_t i = 0; i < all.size();) {
            size_t j = i + 1;
            while (j < all.size() && all[j] == all[i]) ++j;
            size_t n = j - i;
            if (all[i] == 0) {
                while (n >= 11) { const size_t k = std::min<size_t>(138, n); says.push_back({18, static_cast<uint8_t>(k - 11), 7}); n -= k; }
                if (n >= 3) { says.push_back({17, static_cast<uint8_t>(n - 3), 3}); n = 0; }
            } else {
                says.push_back({all[i], 0, 0}); --n;
                while (n >= 3) { const size_t k = std::min<size_t>(6, n); says.push_back({16, static_cast<uint8_t>(k - 3), 2}); n -= k; }
            }
            while (n--) says.push_back({all[i], 0, 0});
            i = j;
        }
        for (const Say& s : says) ++cf[s.s];
        const std::vector<uint8_t> cl = lengths(cf, 7);
        static constexpr uint8_t kOrder[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
        size_t nc = 19;
        while (nc > 4 && !cl[kOrder[nc - 1]]) --nc;
        const std::vector<uint16_t> cc = codes(cl), lc = codes(ll), dc = codes(dl);
        put(last ? 1 : 0, 1); put(2, 2);
        put(static_cast<uint32_t>(nl - 257), 5); put(static_cast<uint32_t>(nd - 1), 5); put(static_cast<uint32_t>(nc - 4), 4);
        for (size_t i = 0; i < nc; ++i) put(cl[kOrder[i]], 3);
        for (const Say& s : says) { put(cc[s.s], cl[s.s]); if (s.bits) put(s.more, s.bits); }
        for (const uint32_t v : said_) {
            if (v < 256) { put(lc[v], ll[v]); continue; }
            const int len = static_cast<int>(v & 511), back = static_cast<int>(v >> 9);
            const size_t l = slot(kLenBase, len), d = slot(kFarBase, back);
            put(lc[257 + l], ll[257 + l]); put(static_cast<uint32_t>(len - kLenBase[l]), kLenMore[l]);
            put(dc[d], dl[d]); put(static_cast<uint32_t>(back - kFarBase[d]), kFarMore[d]);
        }
        put(lc[256], ll[256]);
    }

    std::vector<uint8_t>* out_ = nullptr;
    uint64_t bits_ = 0;
    int held_ = 0;
    std::vector<int32_t> head_, prev_;
    std::vector<uint32_t> said_, lit_, far_;
};

}  // namespace studio::deflate
