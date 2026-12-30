// Selos: SHA-256, SHA-512 e a verificação de uma assinatura Ed25519 (RFC 8032), feitos aqui, sem bibliotecas. Só se verifica: a chave que
// assina está no servidor e nunca vem para a app. Nada disto é secreto, por isso as contas podem demorar o que demorarem (não precisam de
// tempo constante). As contas do campo usam cinco pedaços de 51 bits, e os pontos as coordenadas estendidas da curva de Edwards torcida.
#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace studio::seal {

// ---------------- SHA-256 e SHA-512 ----------------

namespace detail {
inline uint32_t rotr(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
inline uint64_t rotr(uint64_t x, int n) { return (x >> n) | (x << (64 - n)); }
}  // namespace detail

inline std::array<uint8_t, 32> sha256(const uint8_t* data, size_t n) {
    static constexpr uint32_t k[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3,
        0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13,
        0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
        0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    std::vector<uint8_t> m(data, data + n);
    m.push_back(0x80);
    while (m.size() % 64 != 56) m.push_back(0);
    const uint64_t bits = static_cast<uint64_t>(n) * 8;
    for (int i = 7; i >= 0; --i) m.push_back(static_cast<uint8_t>(bits >> (8 * i)));
    for (size_t at = 0; at < m.size(); at += 64) {
        uint32_t w[64];
        for (int i = 0; i < 16; ++i) w[i] = uint32_t(m[at + 4 * i]) << 24 | uint32_t(m[at + 4 * i + 1]) << 16 | uint32_t(m[at + 4 * i + 2]) << 8 | m[at + 4 * i + 3];
        for (int i = 16; i < 64; ++i) {
            const uint32_t s0 = detail::rotr(w[i - 15], 7) ^ detail::rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const uint32_t s1 = detail::rotr(w[i - 2], 17) ^ detail::rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; ++i) {
            const uint32_t t1 = hh + (detail::rotr(e, 6) ^ detail::rotr(e, 11) ^ detail::rotr(e, 25)) + ((e & f) ^ (~e & g)) + k[i] + w[i];
            const uint32_t t2 = (detail::rotr(a, 2) ^ detail::rotr(a, 13) ^ detail::rotr(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
            hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }
    std::array<uint8_t, 32> out{};
    for (int i = 0; i < 32; ++i) out[i] = static_cast<uint8_t>(h[i / 4] >> (24 - 8 * (i % 4)));
    return out;
}

inline std::array<uint8_t, 64> sha512(const uint8_t* data, size_t n) {
    static constexpr uint64_t k[80] = {
        0x428a2f98d728ae22, 0x7137449123ef65cd, 0xb5c0fbcfec4d3b2f, 0xe9b5dba58189dbbc, 0x3956c25bf348b538, 0x59f111f1b605d019, 0x923f82a4af194f9b,
        0xab1c5ed5da6d8118, 0xd807aa98a3030242, 0x12835b0145706fbe, 0x243185be4ee4b28c, 0x550c7dc3d5ffb4e2, 0x72be5d74f27b896f, 0x80deb1fe3b1696b1,
        0x9bdc06a725c71235, 0xc19bf174cf692694, 0xe49b69c19ef14ad2, 0xefbe4786384f25e3, 0x0fc19dc68b8cd5b5, 0x240ca1cc77ac9c65, 0x2de92c6f592b0275,
        0x4a7484aa6ea6e483, 0x5cb0a9dcbd41fbd4, 0x76f988da831153b5, 0x983e5152ee66dfab, 0xa831c66d2db43210, 0xb00327c898fb213f, 0xbf597fc7beef0ee4,
        0xc6e00bf33da88fc2, 0xd5a79147930aa725, 0x06ca6351e003826f, 0x142929670a0e6e70, 0x27b70a8546d22ffc, 0x2e1b21385c26c926, 0x4d2c6dfc5ac42aed,
        0x53380d139d95b3df, 0x650a73548baf63de, 0x766a0abb3c77b2a8, 0x81c2c92e47edaee6, 0x92722c851482353b, 0xa2bfe8a14cf10364, 0xa81a664bbc423001,
        0xc24b8b70d0f89791, 0xc76c51a30654be30, 0xd192e819d6ef5218, 0xd69906245565a910, 0xf40e35855771202a, 0x106aa07032bbd1b8, 0x19a4c116b8d2d0c8,
        0x1e376c085141ab53, 0x2748774cdf8eeb99, 0x34b0bcb5e19b48a8, 0x391c0cb3c5c95a63, 0x4ed8aa4ae3418acb, 0x5b9cca4f7763e373, 0x682e6ff3d6b2b8a3,
        0x748f82ee5defb2fc, 0x78a5636f43172f60, 0x84c87814a1f0ab72, 0x8cc702081a6439ec, 0x90befffa23631e28, 0xa4506cebde82bde9, 0xbef9a3f7b2c67915,
        0xc67178f2e372532b, 0xca273eceea26619c, 0xd186b8c721c0c207, 0xeada7dd6cde0eb1e, 0xf57d4f7fee6ed178, 0x06f067aa72176fba, 0x0a637dc5a2c898a6,
        0x113f9804bef90dae, 0x1b710b35131c471b, 0x28db77f523047d84, 0x32caab7b40c72493, 0x3c9ebe0a15c9bebc, 0x431d67c49c100d4c, 0x4cc5d4becb3e42b6,
        0x597f299cfc657e2a, 0x5fcb6fab3ad6faec, 0x6c44198c4a475817};
    uint64_t h[8] = {0x6a09e667f3bcc908, 0xbb67ae8584caa73b, 0x3c6ef372fe94f82b, 0xa54ff53a5f1d36f1,
                     0x510e527fade682d1, 0x9b05688c2b3e6c1f, 0x1f83d9abfb41bd6b, 0x5be0cd19137e2179};
    std::vector<uint8_t> m(data, data + n);
    m.push_back(0x80);
    while (m.size() % 128 != 112) m.push_back(0);
    for (int i = 0; i < 8; ++i) m.push_back(0);  // os 64 bits de cima do comprimento
    const uint64_t bits = static_cast<uint64_t>(n) * 8;
    for (int i = 7; i >= 0; --i) m.push_back(static_cast<uint8_t>(bits >> (8 * i)));
    for (size_t at = 0; at < m.size(); at += 128) {
        uint64_t w[80];
        for (int i = 0; i < 16; ++i) { w[i] = 0; for (int j = 0; j < 8; ++j) w[i] = w[i] << 8 | m[at + 8 * i + j]; }
        for (int i = 16; i < 80; ++i) {
            const uint64_t s0 = detail::rotr(w[i - 15], 1) ^ detail::rotr(w[i - 15], 8) ^ (w[i - 15] >> 7);
            const uint64_t s1 = detail::rotr(w[i - 2], 19) ^ detail::rotr(w[i - 2], 61) ^ (w[i - 2] >> 6);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint64_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 80; ++i) {
            const uint64_t t1 = hh + (detail::rotr(e, 14) ^ detail::rotr(e, 18) ^ detail::rotr(e, 41)) + ((e & f) ^ (~e & g)) + k[i] + w[i];
            const uint64_t t2 = (detail::rotr(a, 28) ^ detail::rotr(a, 34) ^ detail::rotr(a, 39)) + ((a & b) ^ (a & c) ^ (b & c));
            hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }
    std::array<uint8_t, 64> out{};
    for (int i = 0; i < 64; ++i) out[i] = static_cast<uint8_t>(h[i / 8] >> (56 - 8 * (i % 8)));
    return out;
}

inline std::string hex(const uint8_t* p, size_t n) {
    static const char* d = "0123456789abcdef";
    std::string s;
    for (size_t i = 0; i < n; ++i) { s += d[p[i] >> 4]; s += d[p[i] & 15]; }
    return s;
}
inline std::string sha256hex(const std::string& s) { const auto h = sha256(reinterpret_cast<const uint8_t*>(s.data()), s.size()); return hex(h.data(), h.size()); }

/** Base64 com - e _ (ou + e /), com ou sem =. false = há uma letra que não é dele, ou bits a mais no fim. */
inline bool unbase64(const std::string& s, std::vector<uint8_t>* out) {
    out->clear();
    uint32_t acc = 0;
    int bits = 0;
    size_t n = s.size();
    while (n > 0 && s[n - 1] == '=') --n;
    if (s.size() - n > 2 || n % 4 == 1) return false;
    for (size_t i = 0; i < n; ++i) {
        const char c = s[i];
        int v = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '-' || c == '+' ? 62 : c == '_' || c == '/' ? 63 : -1;
        if (v < 0) return false;
        acc = acc << 6 | static_cast<uint32_t>(v);
        bits += 6;
        if (bits >= 8) { bits -= 8; out->push_back(static_cast<uint8_t>(acc >> bits)); acc &= (1u << bits) - 1; }
    }
    return acc == 0;  // o que sobra tem de ser zeros, senão o mesmo texto teria duas escritas
}
inline std::string base64url(const uint8_t* p, size_t n) {
    static const char* d = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    std::string s;
    uint32_t acc = 0;
    int bits = 0;
    for (size_t i = 0; i < n; ++i) {
        acc = acc << 8 | p[i];
        bits += 8;
        while (bits >= 6) { bits -= 6; s += d[(acc >> bits) & 63]; }
    }
    if (bits > 0) s += d[(acc << (6 - bits)) & 63];
    return s;
}

// ---------------- Ed25519 ----------------

namespace ed {

using u64 = uint64_t;
using u128 = unsigned __int128;
constexpr u64 kMask = (u64(1) << 51) - 1;

/** Um número módulo p = 2^255 - 19. */
struct Fe { u64 v[5] = {0, 0, 0, 0, 0}; };

inline Fe small(u64 a) { Fe r; r.v[0] = a; return r; }
inline void carry(Fe& a) {
    for (int k = 0; k < 2; ++k) {
        u64 c = 0;
        for (int i = 0; i < 5; ++i) { a.v[i] += c; c = a.v[i] >> 51; a.v[i] &= kMask; }
        a.v[0] += 19 * c;
    }
}
inline Fe add(const Fe& a, const Fe& b) { Fe r; for (int i = 0; i < 5; ++i) r.v[i] = a.v[i] + b.v[i]; carry(r); return r; }
inline Fe sub(const Fe& a, const Fe& b) {
    // soma-se 4p para nunca ficar negativo
    static constexpr u64 four[5] = {0x1FFFFFFFFFFFB4, 0x1FFFFFFFFFFFFC, 0x1FFFFFFFFFFFFC, 0x1FFFFFFFFFFFFC, 0x1FFFFFFFFFFFFC};
    Fe r;
    for (int i = 0; i < 5; ++i) r.v[i] = a.v[i] + four[i] - b.v[i];
    carry(r);
    return r;
}
inline Fe neg(const Fe& a) { return sub(Fe{}, a); }
inline Fe mul(const Fe& a, const Fe& b) {
    const u64 a0 = a.v[0], a1 = a.v[1], a2 = a.v[2], a3 = a.v[3], a4 = a.v[4];
    const u64 b0 = b.v[0], b1 = b.v[1], b2 = b.v[2], b3 = b.v[3], b4 = b.v[4];
    const u64 c1 = 19 * b1, c2 = 19 * b2, c3 = 19 * b3, c4 = 19 * b4;
    u128 r0 = (u128)a0 * b0 + (u128)a1 * c4 + (u128)a2 * c3 + (u128)a3 * c2 + (u128)a4 * c1;
    u128 r1 = (u128)a0 * b1 + (u128)a1 * b0 + (u128)a2 * c4 + (u128)a3 * c3 + (u128)a4 * c2;
    u128 r2 = (u128)a0 * b2 + (u128)a1 * b1 + (u128)a2 * b0 + (u128)a3 * c4 + (u128)a4 * c3;
    u128 r3 = (u128)a0 * b3 + (u128)a1 * b2 + (u128)a2 * b1 + (u128)a3 * b0 + (u128)a4 * c4;
    u128 r4 = (u128)a0 * b4 + (u128)a1 * b3 + (u128)a2 * b2 + (u128)a3 * b1 + (u128)a4 * b0;
    r1 += static_cast<u64>(r0 >> 51); r2 += static_cast<u64>(r1 >> 51); r3 += static_cast<u64>(r2 >> 51); r4 += static_cast<u64>(r3 >> 51);
    Fe r;
    r.v[0] = static_cast<u64>(r0) & kMask; r.v[1] = static_cast<u64>(r1) & kMask; r.v[2] = static_cast<u64>(r2) & kMask; r.v[3] = static_cast<u64>(r3) & kMask;
    r.v[4] = static_cast<u64>(r4) & kMask;
    r.v[0] += 19 * static_cast<u64>(r4 >> 51);
    carry(r);
    return r;
}
inline Fe sq(const Fe& a) { return mul(a, a); }
/** a elevado ao número de 256 bits [e] (bytes do menos ao mais significativo). */
inline Fe power(const Fe& a, const uint8_t (&e)[32]) {
    Fe r = small(1);
    for (int i = 255; i >= 0; --i) {
        r = sq(r);
        if (e[i / 8] >> (i % 8) & 1) r = mul(r, a);
    }
    return r;
}
inline void bytes(Fe a, uint8_t out[32]) {
    carry(a);
    u64 q = (a.v[0] + 19) >> 51;  // é maior do que p? então tira-se p
    q = (a.v[1] + q) >> 51; q = (a.v[2] + q) >> 51; q = (a.v[3] + q) >> 51; q = (a.v[4] + q) >> 51;
    a.v[0] += 19 * q;
    for (int i = 0; i < 4; ++i) { a.v[i + 1] += a.v[i] >> 51; a.v[i] &= kMask; }
    a.v[4] &= kMask;
    std::memset(out, 0, 32);
    for (int bit = 0; bit < 255; ++bit) if (a.v[bit / 51] >> (bit % 51) & 1) out[bit / 8] |= static_cast<uint8_t>(1u << (bit % 8));
}
inline Fe fromBytes(const uint8_t in[32]) {
    Fe r;
    for (int bit = 0; bit < 255; ++bit) if (in[bit / 8] >> (bit % 8) & 1) r.v[bit / 51] |= u64(1) << (bit % 51);
    return r;
}
inline bool same(const Fe& a, const Fe& b) { uint8_t x[32], y[32]; bytes(a, x); bytes(b, y); return std::memcmp(x, y, 32) == 0; }
inline bool odd(const Fe& a) { uint8_t x[32]; bytes(a, x); return x[0] & 1; }
inline Fe invert(const Fe& a) {
    static constexpr uint8_t e[32] = {0xEB, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
                                      0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x7F};  // p - 2
    return power(a, e);
}

struct Point { Fe x, y, z, t; };

struct Consts {
    Fe d, d2, root;  // d da curva, 2d, raiz quadrada de -1
    Point base;
    bool ok = false;
};
bool decodeWith(const Consts& k, const uint8_t in[32], Point* p);
inline const Consts& consts() {
    static const Consts c = [] {
        Consts k;
        k.d = mul(neg(small(121665)), invert(small(121666)));
        k.d2 = add(k.d, k.d);
        static constexpr uint8_t e[32] = {0xFB, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
                                          0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x1F};  // (p - 1) / 4
        k.root = power(small(2), e);
        return k;
    }();
    static const Consts full = [] {
        Consts k = c;
        uint8_t b[32];
        std::memset(b, 0x66, 32);
        b[0] = 0x58;  // y = 4/5, x par
        k.ok = decodeWith(c, b, &k.base);
        return k;
    }();
    return full.ok ? full : c;
}

inline Point zero() { return Point{Fe{}, small(1), small(1), Fe{}}; }
/** Soma completa (serve também para dobrar). */
inline Point plus(const Point& p, const Point& q) {
    const Consts& k = consts();
    const Fe a = mul(sub(p.y, p.x), sub(q.y, q.x)), b = mul(add(p.y, p.x), add(q.y, q.x));
    const Fe c = mul(mul(p.t, k.d2), q.t), d = mul(add(p.z, p.z), q.z);
    const Fe e = sub(b, a), f = sub(d, c), g = add(d, c), h = add(b, a);
    return Point{mul(e, f), mul(g, h), mul(f, g), mul(e, h)};
}
inline Point times(const Point& p, const uint8_t s[32]) {
    Point r = zero();
    for (int i = 255; i >= 0; --i) {
        r = plus(r, r);
        if (s[i / 8] >> (i % 8) & 1) r = plus(r, p);
    }
    return r;
}
inline void encode(const Point& p, uint8_t out[32]) {
    const Fe zi = invert(p.z), x = mul(p.x, zi), y = mul(p.y, zi);
    bytes(y, out);
    if (odd(x)) out[31] |= 0x80;
}
/** Lê um ponto; false = não está na curva ou a escrita não é a única. */
inline bool decodeWith(const Consts& k, const uint8_t in[32], Point* p) {
    uint8_t y8[32];
    std::memcpy(y8, in, 32);
    const bool sign = y8[31] >> 7;
    y8[31] &= 0x7F;
    const Fe y = fromBytes(y8);
    uint8_t back[32];
    bytes(y, back);
    if (std::memcmp(back, y8, 32) != 0) return false;  // y >= p
    const Fe yy = sq(y), u = sub(yy, small(1)), v = add(mul(k.d, yy), small(1));
    static constexpr uint8_t e[32] = {0xFD, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
                                      0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x0F};  // (p - 5) / 8
    const Fe v3 = mul(sq(v), v), v7 = mul(sq(v3), v);
    Fe x = mul(mul(u, v3), power(mul(u, v7), e));
    const Fe vx2 = mul(v, sq(x));
    if (!same(vx2, u)) {
        if (!same(vx2, neg(u))) return false;
        x = mul(x, k.root);
    }
    const bool zeroX = same(x, Fe{});
    if (zeroX && sign) return false;
    if (odd(x) != sign) x = neg(x);
    *p = Point{x, y, small(1), mul(x, y)};
    return true;
}
inline bool decode(const uint8_t in[32], Point* p) { return decodeWith(consts(), in, p); }

/** L, a ordem do grupo, e as contas com ela. */
constexpr uint8_t kL[32] = {0xed, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58, 0xd6, 0x9c, 0xf7, 0xa2, 0xde, 0xf9, 0xde, 0x14,
                            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10};
/** O número de [n] bytes (do menos significativo) é menor do que L? */
inline bool belowL(const uint8_t s[32]) {
    for (int i = 31; i >= 0; --i) { if (s[i] < kL[i]) return true; if (s[i] > kL[i]) return false; }
    return false;
}
/** Resto da divisão por L de um número de 64 bytes. */
inline std::array<uint8_t, 32> modL(const uint8_t h[64]) {
    u64 l[5] = {0, 0, 0, 0, 0}, r[5] = {0, 0, 0, 0, 0};
    for (int i = 0; i < 32; ++i) l[i / 8] |= u64(kL[i]) << (8 * (i % 8));
    for (int bit = 511; bit >= 0; --bit) {
        for (int i = 4; i > 0; --i) r[i] = r[i] << 1 | r[i - 1] >> 63;
        r[0] = r[0] << 1 | (h[bit / 8] >> (bit % 8) & 1);
        bool ge = true;
        for (int i = 4; i >= 0; --i) { if (r[i] != l[i]) { ge = r[i] > l[i]; break; } }
        if (ge) {
            u64 borrow = 0;
            for (int i = 0; i < 5; ++i) {
                const u64 a = r[i], b = l[i] + borrow;
                borrow = (borrow && l[i] == ~u64(0)) || a < b;
                r[i] = a - b;
            }
        }
    }
    std::array<uint8_t, 32> out{};
    for (int i = 0; i < 32; ++i) out[i] = static_cast<uint8_t>(r[i / 8] >> (8 * (i % 8)));
    return out;
}

}  // namespace ed

/** A assinatura [sig] (64 bytes) de [msg] é da chave [key] (32 bytes)? Sem aceitar escritas duplas: S tem de ser menor do que L. */
inline bool verify(const uint8_t key[32], const uint8_t* msg, size_t n, const uint8_t sig[64]) {
    const ed::Consts& k = ed::consts();
    if (!k.ok || !ed::belowL(sig + 32)) return false;
    ed::Point a;
    if (!ed::decode(key, &a)) return false;
    std::vector<uint8_t> all(sig, sig + 32);
    all.insert(all.end(), key, key + 32);
    all.insert(all.end(), msg, msg + n);
    const auto h = sha512(all.data(), all.size());
    const auto hl = ed::modL(h.data());
    const ed::Point minusA{ed::neg(a.x), a.y, a.z, ed::neg(a.t)};
    const ed::Point p = ed::plus(ed::times(k.base, sig + 32), ed::times(minusA, hl.data()));
    uint8_t r[32];
    ed::encode(p, r);
    return std::memcmp(r, sig, 32) == 0;
}

}  // namespace studio::seal
