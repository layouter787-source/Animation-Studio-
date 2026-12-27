// Descodificador de PNG em C++ puro (inflate + filtros), sem bibliotecas: dá píxeis RGBA retos (não premultiplicados).
// Cobre os tipos de cor 0, 2, 3, 4 e 6, profundidades 1/2/4/8/16 e entrelaçamento Adam7; ignora blocos auxiliares.
// Falha (devolve false) com dados truncados, CRC dos blocos não é verificado (só a estrutura), e limita as dimensões.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

namespace studio::png {

struct Image {
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;  // w*h*4, reto (não premultiplicado)
};

namespace detail {

struct Bits {
    const uint8_t* d; size_t n, pos = 0; uint32_t buf = 0; int cnt = 0; bool bad = false;
    Bits(const uint8_t* p, size_t len) : d(p), n(len) {}
    uint32_t get(int k) {
        while (cnt < k) { if (pos >= n) { bad = true; buf |= 0; cnt += 8; continue; } buf |= static_cast<uint32_t>(d[pos++]) << cnt; cnt += 8; }
        const uint32_t v = buf & ((k == 32) ? 0xFFFFFFFFu : ((1u << k) - 1u));
        buf >>= k; cnt -= k;
        return v;
    }
    void alignByte() { buf = 0; cnt = 0; }
};

struct Huff {
    uint16_t count[16] = {0};
    uint16_t symbol[288] = {0};
    bool build(const uint8_t* len, int n) {
        std::memset(count, 0, sizeof(count));
        for (int i = 0; i < n; ++i) ++count[len[i]];
        count[0] = 0;
        int left = 1;
        for (int l = 1; l < 16; ++l) { left <<= 1; left -= count[l]; if (left < 0) return false; }
        uint16_t offs[16]; offs[1] = 0;
        for (int l = 1; l < 15; ++l) offs[l + 1] = static_cast<uint16_t>(offs[l] + count[l]);
        for (int i = 0; i < n; ++i) if (len[i]) symbol[offs[len[i]]++] = static_cast<uint16_t>(i);
        return true;
    }
    int decode(Bits& b) const {
        int code = 0, first = 0, index = 0;
        for (int l = 1; l < 16; ++l) {
            code |= static_cast<int>(b.get(1));
            const int c = count[l];
            if (code - c < first) return symbol[index + (code - first)];
            index += c; first += c; first <<= 1; code <<= 1;
            if (b.bad) return -1;
        }
        return -1;
    }
};

inline bool inflate(const uint8_t* src, size_t n, std::vector<uint8_t>& out, size_t maxOut) {
    static const uint16_t lbase[29] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
    static const uint8_t lext[29] = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
    static const uint16_t dbase[30] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
    static const uint8_t dext[30] = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};
    Bits b(src, n);
    for (;;) {
        const uint32_t last = b.get(1), type = b.get(2);
        if (b.bad) return false;
        if (type == 0) {
            b.alignByte();
            if (b.pos + 4 > n) return false;
            const uint32_t len = src[b.pos] | (src[b.pos + 1] << 8), nlen = src[b.pos + 2] | (src[b.pos + 3] << 8);
            b.pos += 4;
            if ((len ^ 0xFFFFu) != nlen || b.pos + len > n || out.size() + len > maxOut) return false;
            out.insert(out.end(), src + b.pos, src + b.pos + len);
            b.pos += len;
        } else if (type == 1 || type == 2) {
            Huff lit, dist;
            if (type == 1) {
                uint8_t l[288];
                for (int i = 0; i < 144; ++i) l[i] = 8;
                for (int i = 144; i < 256; ++i) l[i] = 9;
                for (int i = 256; i < 280; ++i) l[i] = 7;
                for (int i = 280; i < 288; ++i) l[i] = 8;
                lit.build(l, 288);
                uint8_t d[30];
                for (int i = 0; i < 30; ++i) d[i] = 5;
                dist.build(d, 30);
            } else {
                const int nlen = static_cast<int>(b.get(5)) + 257, ndist = static_cast<int>(b.get(5)) + 1, ncode = static_cast<int>(b.get(4)) + 4;
                if (nlen > 286 || ndist > 30) return false;
                static const uint8_t order[19] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
                uint8_t lengths[320] = {0};
                for (int i = 0; i < ncode; ++i) lengths[order[i]] = static_cast<uint8_t>(b.get(3));
                Huff lencode;
                if (!lencode.build(lengths, 19)) return false;
                int idx = 0;
                uint8_t ll[320] = {0};
                while (idx < nlen + ndist) {
                    const int sym = lencode.decode(b);
                    if (sym < 0 || b.bad) return false;
                    if (sym < 16) ll[idx++] = static_cast<uint8_t>(sym);
                    else {
                        int rep, val = 0;
                        if (sym == 16) { if (idx == 0) return false; val = ll[idx - 1]; rep = 3 + static_cast<int>(b.get(2)); }
                        else if (sym == 17) rep = 3 + static_cast<int>(b.get(3));
                        else rep = 11 + static_cast<int>(b.get(7));
                        if (idx + rep > nlen + ndist) return false;
                        while (rep--) ll[idx++] = static_cast<uint8_t>(val);
                    }
                }
                if (!lit.build(ll, nlen) || !dist.build(ll + nlen, ndist)) return false;
            }
            for (;;) {
                const int sym = lit.decode(b);
                if (sym < 0 || b.bad) return false;
                if (sym < 256) { if (out.size() >= maxOut) return false; out.push_back(static_cast<uint8_t>(sym)); }
                else if (sym == 256) break;
                else {
                    const int s = sym - 257;
                    if (s >= 29) return false;
                    const int len = lbase[s] + static_cast<int>(b.get(lext[s]));
                    const int ds = dist.decode(b);
                    if (ds < 0 || ds >= 30 || b.bad) return false;
                    const size_t dd = dbase[ds] + b.get(dext[ds]);
                    if (dd > out.size() || out.size() + len > maxOut) return false;
                    for (int i = 0; i < len; ++i) out.push_back(out[out.size() - dd]);
                }
            }
        } else return false;
        if (last) return true;
    }
}

inline uint32_t be32(const uint8_t* p) { return (static_cast<uint32_t>(p[0]) << 24) | (p[1] << 16) | (p[2] << 8) | p[3]; }

}  // namespace detail

/** Descodifica um PNG completo. Largura/altura máximas 16384 e no máximo 100 milhões de píxeis. */
inline bool decode(const uint8_t* data, size_t n, Image* img) {
    using detail::be32;
    static const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (!data || !img || n < 33 || std::memcmp(data, sig, 8) != 0) return false;
    size_t pos = 8;
    uint32_t w = 0, h = 0; int depth = 0, ctype = 0, interlace = 0;
    bool gotHdr = false;
    std::vector<uint8_t> idat, plte, trns;
    while (pos + 12 <= n) {
        const uint32_t len = be32(data + pos);
        const char* t = reinterpret_cast<const char*>(data + pos + 4);
        if (pos + 12 + static_cast<size_t>(len) > n) return false;
        const uint8_t* body = data + pos + 8;
        if (!std::memcmp(t, "IHDR", 4)) {
            if (len != 13) return false;
            w = be32(body); h = be32(body + 4); depth = body[8]; ctype = body[9]; interlace = body[12];
            if (body[10] != 0 || body[11] != 0 || interlace > 1) return false;
            gotHdr = true;
        } else if (!std::memcmp(t, "PLTE", 4)) plte.assign(body, body + len);
        else if (!std::memcmp(t, "tRNS", 4)) trns.assign(body, body + len);
        else if (!std::memcmp(t, "IDAT", 4)) idat.insert(idat.end(), body, body + len);
        else if (!std::memcmp(t, "IEND", 4)) break;
        pos += 12 + len;
    }
    if (!gotHdr || w < 1 || h < 1 || w > 16384 || h > 16384 || static_cast<uint64_t>(w) * h > 100000000ull) return false;
    int ch;
    switch (ctype) { case 0: ch = 1; break; case 2: ch = 3; break; case 3: ch = 1; break; case 4: ch = 2; break; case 6: ch = 4; break; default: return false; }
    const bool okDepth = (ctype == 0 && (depth == 1 || depth == 2 || depth == 4 || depth == 8 || depth == 16)) || (ctype == 3 && (depth == 1 || depth == 2 || depth == 4 || depth == 8)) || ((ctype == 2 || ctype == 4 || ctype == 6) && (depth == 8 || depth == 16));
    if (!okDepth || idat.size() < 6) return false;
    if (ctype == 3 && plte.empty()) return false;
    const int bpp = std::max(1, ch * depth / 8);  // bytes por píxel para os filtros
    const uint64_t rawMax = static_cast<uint64_t>(h) * (1 + (static_cast<uint64_t>(w) * ch * depth + 7) / 8) * 2 + 1024;  // folga para Adam7
    if (rawMax > 600000000ull) return false;
    std::vector<uint8_t> raw;
    if (!detail::inflate(idat.data() + 2, idat.size() - 2, raw, static_cast<size_t>(rawMax))) return false;  // salta o cabeçalho zlib de 2 bytes
    img->w = static_cast<int>(w); img->h = static_cast<int>(h);
    img->rgba.assign(static_cast<size_t>(w) * h * 4, 0);
    auto pass = [&](size_t& off, int pw, int ph, int x0, int y0, int dx, int dy) -> bool {
        if (pw <= 0 || ph <= 0) return true;
        const size_t stride = (static_cast<size_t>(pw) * ch * depth + 7) / 8;
        if (off + (stride + 1) * ph > raw.size()) return false;
        std::vector<uint8_t> prev(stride, 0), cur(stride);
        for (int y = 0; y < ph; ++y) {
            const uint8_t f = raw[off++];
            std::memcpy(cur.data(), &raw[off], stride);
            off += stride;
            for (size_t i = 0; i < stride; ++i) {
                const int a = i >= static_cast<size_t>(bpp) ? cur[i - bpp] : 0, b = prev[i], c = i >= static_cast<size_t>(bpp) ? prev[i - bpp] : 0;
                int v = cur[i];
                switch (f) {
                    case 0: break;
                    case 1: v += a; break;
                    case 2: v += b; break;
                    case 3: v += (a + b) / 2; break;
                    case 4: { const int p = a + b - c, pa = std::abs(p - a), pb = std::abs(p - b), pc = std::abs(p - c); v += (pa <= pb && pa <= pc) ? a : (pb <= pc ? b : c); break; }
                    default: return false;
                }
                cur[i] = static_cast<uint8_t>(v);
            }
            for (int x = 0; x < pw; ++x) {
                auto sample = [&](int k) -> uint32_t {  // amostra k do píxel x, valor inteiro na profundidade original
                    const size_t bit = (static_cast<size_t>(x) * ch + k) * depth;
                    if (depth == 8) return cur[bit / 8];
                    if (depth == 16) return (static_cast<uint32_t>(cur[bit / 8]) << 8) | cur[bit / 8 + 1];
                    return (cur[bit / 8] >> (8 - depth - (bit % 8))) & ((1u << depth) - 1u);
                };
                auto to8 = [&](uint32_t v) -> uint8_t {
                    if (depth == 8) return static_cast<uint8_t>(v);
                    if (depth == 16) return static_cast<uint8_t>(v >> 8);
                    return static_cast<uint8_t>(v * 255u / ((1u << depth) - 1u));
                };
                uint8_t r, g, bl, al = 255;
                if (ctype == 0) {
                    const uint32_t v = sample(0);
                    r = g = bl = to8(v);
                    if (trns.size() >= 2 && v == ((static_cast<uint32_t>(trns[0]) << 8) | trns[1])) al = 0;
                } else if (ctype == 2) {
                    const uint32_t R = sample(0), G = sample(1), B = sample(2);
                    r = to8(R); g = to8(G); bl = to8(B);
                    if (trns.size() >= 6 && R == ((static_cast<uint32_t>(trns[0]) << 8) | trns[1]) && G == ((static_cast<uint32_t>(trns[2]) << 8) | trns[3]) && B == ((static_cast<uint32_t>(trns[4]) << 8) | trns[5])) al = 0;
                } else if (ctype == 3) {
                    const uint32_t i = sample(0);
                    if (i * 3 + 2 < plte.size()) { r = plte[i * 3]; g = plte[i * 3 + 1]; bl = plte[i * 3 + 2]; } else { r = g = bl = 0; }
                    if (i < trns.size()) al = trns[i];
                } else if (ctype == 4) {
                    r = g = bl = to8(sample(0)); al = to8(sample(1));
                } else {
                    r = to8(sample(0)); g = to8(sample(1)); bl = to8(sample(2)); al = to8(sample(3));
                }
                uint8_t* o = &img->rgba[(static_cast<size_t>(y0 + y * dy) * w + (x0 + x * dx)) * 4];
                o[0] = r; o[1] = g; o[2] = bl; o[3] = al;
            }
            prev = cur;
        }
        return true;
    };
    size_t off = 0;
    if (!interlace) return pass(off, static_cast<int>(w), static_cast<int>(h), 0, 0, 1, 1);
    static const int X0[7] = {0,4,0,2,0,1,0}, Y0[7] = {0,0,4,0,2,0,1}, DX[7] = {8,8,4,4,2,2,1}, DY[7] = {8,8,8,4,4,2,2};
    for (int p = 0; p < 7; ++p) {
        const int pw = (static_cast<int>(w) - X0[p] + DX[p] - 1) / DX[p], ph = (static_cast<int>(h) - Y0[p] + DY[p] - 1) / DY[p];
        if (pw > 0 && ph > 0 && !pass(off, pw, ph, X0[p], Y0[p], DX[p], DY[p])) return false;
    }
    return true;
}

/** Quem abre os outros formatos (JPEG, WebP, HEIC): o do sistema, que a app põe aqui ao arrancar. Pode ser chamado de vários fios. */
using Other = bool (*)(const uint8_t* data, size_t n, Image* img);
inline Other& others() { static Other f = nullptr; return f; }

/** Abre uma imagem guardada, em que formato for. Guarda-se sempre o ficheiro original, sem o voltar a comprimir. */
inline bool open(const uint8_t* data, size_t n, Image* img) {
    if (decode(data, n, img)) return true;
    return others() && others()(data, n, img) && img->w > 0 && img->h > 0 && img->rgba.size() == static_cast<size_t>(img->w) * img->h * 4;
}

}  // namespace studio::png
