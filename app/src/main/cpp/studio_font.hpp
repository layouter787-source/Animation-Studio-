// Letras a partir de um ficheiro TrueType (no telemóvel: /system/fonts/Roboto-Regular.ttf), lidas e desenhadas em C++.
// Só o que a interface precisa: cmap (formatos 4 e 12), hmtx, loca e glyf (simples e compostos). Os contornos são curvas
// quadráticas achatadas em polígonos e pintados pelo mesmo rasterizador dos traços. Todas as leituras são verificadas:
// um ficheiro estragado dá letras em falta, nunca leitura fora da memória.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
#include "studio_raster.hpp"

namespace studio::font {

/** Próximo carácter de uma string UTF-8 (avança [i]). */
inline uint32_t nextCp(const std::string& s, size_t& i) {
    const uint8_t c = static_cast<uint8_t>(s[i++]);
    if (c < 0x80) return c;
    int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
    uint32_t cp = c & (0x3F >> n);
    while (n-- > 0 && i < s.size()) cp = (cp << 6) | (static_cast<uint8_t>(s[i++]) & 0x3F);
    return cp;
}

class Font {
public:
    bool load(const std::string& path) {
        std::FILE* f = std::fopen(path.c_str(), "rb");
        if (!f) return false;
        std::vector<uint8_t> d;
        uint8_t buf[65536];
        size_t n;
        while ((n = std::fread(buf, 1, sizeof buf, f)) > 0 && d.size() < (size_t{32} << 20)) d.insert(d.end(), buf, buf + n);
        std::fclose(f);
        return loadData(std::move(d));
    }

    bool loadData(std::vector<uint8_t> d) {
        d_ = std::move(d);
        head_ = table("head"); maxp_ = table("maxp"); hhea_ = table("hhea"); hmtx_ = table("hmtx");
        loca_ = table("loca"); glyf_ = table("glyf"); cmap_ = table("cmap");
        ok_ = head_ && maxp_ && hhea_ && hmtx_ && loca_ && glyf_ && cmap_;
        if (!ok_) return false;
        em_ = static_cast<float>(std::max<uint32_t>(16, u16(head_ + 18)));
        longLoca_ = u16(head_ + 50) != 0;
        glyphs_ = u16(maxp_ + 4);
        metrics_ = u16(hhea_ + 34);
        sub4_ = sub12_ = 0;
        const uint32_t n = u16(cmap_ + 2);
        for (uint32_t i = 0; i < n; ++i) {
            const size_t st = cmap_ + u32(cmap_ + 4 + 8 * i + 4);
            const uint32_t fmt = u16(st);
            if (fmt == 4 && !sub4_) sub4_ = st;
            if (fmt == 12 && !sub12_) sub12_ = st;
        }
        ok_ = (sub4_ || sub12_) && metrics_ > 0;
        return ok_;
    }

    bool ok() const { return ok_; }

    uint32_t glyphIndex(uint32_t cp) const {
        if (sub12_) {
            const uint32_t n = std::min<uint32_t>(u32(sub12_ + 12), 20000);
            for (uint32_t i = 0; i < n; ++i) {
                const size_t g = sub12_ + 16 + 12 * i;
                if (cp >= u32(g) && cp <= u32(g + 4)) return u32(g + 8) + (cp - u32(g));
            }
        }
        if (sub4_ && cp <= 0xFFFF) {
            const uint32_t segX2 = u16(sub4_ + 6);
            for (uint32_t i = 0; i < segX2; i += 2) {
                if (cp > u16(sub4_ + 14 + i)) continue;
                const uint32_t start = u16(sub4_ + 16 + segX2 + i);
                if (cp < start) return 0;
                const uint32_t delta = u16(sub4_ + 16 + 2 * segX2 + i);
                const size_t ro = sub4_ + 16 + 3 * segX2 + i;
                const uint32_t off = u16(ro);
                if (!off) return (cp + delta) & 0xFFFF;
                const uint32_t g = u16(ro + off + 2 * (cp - start));
                return g ? (g + delta) & 0xFFFF : 0;
            }
        }
        return 0;
    }

    /** Largura de [s] em píxeis, com o corpo (em) de [size] píxeis. */
    float width(const std::string& s, float size) const {
        if (!ok_) return 0.f;
        float w = 0.f;
        for (size_t i = 0; i < s.size();) w += advance(glyphIndex(nextCp(s, i)));
        return w * size / em_;
    }

    /** Contornos de [s] como polígonos [n, x0, y0, ...], com a linha de base em [baseline]. */
    void outline(const std::string& s, float x, float baseline, float size, std::vector<float>* out) const {
        if (!ok_) return;
        const float k = size / em_;
        for (size_t i = 0; i < s.size();) {
            const uint32_t g = glyphIndex(nextCp(s, i));
            glyph(g, M{k, 0.f, 0.f, -k, x, baseline}, out, 0);
            x += advance(g) * k;
        }
    }

private:
    struct M { float a, b, c, d, e, f; };  // x' = a x + c y + e;  y' = b x + d y + f
    struct P { float x, y; bool on; };

    uint32_t u8(size_t o) const { return o < d_.size() ? d_[o] : 0; }
    uint32_t u16(size_t o) const { return (u8(o) << 8) | u8(o + 1); }
    uint32_t u32(size_t o) const { return (u16(o) << 16) | u16(o + 2); }
    int s16(size_t o) const { return static_cast<int16_t>(u16(o)); }

    size_t table(const char* tag) const {
        const uint32_t n = u16(4);
        for (uint32_t i = 0; i < n && 12 + 16 * i + 16 <= d_.size(); ++i) {
            const size_t r = 12 + 16 * i;
            if (u8(r) == static_cast<uint8_t>(tag[0]) && u8(r + 1) == static_cast<uint8_t>(tag[1]) && u8(r + 2) == static_cast<uint8_t>(tag[2]) && u8(r + 3) == static_cast<uint8_t>(tag[3])) {
                const size_t off = u32(r + 8);
                return off < d_.size() ? off : 0;
            }
        }
        return 0;
    }

    float advance(uint32_t g) const { return static_cast<float>(u16(hmtx_ + 4 * std::min(g, metrics_ - 1))); }

    void glyph(uint32_t g, const M& m, std::vector<float>* out, int depth) const {
        if (g >= glyphs_ || depth > 4) return;
        const size_t a = longLoca_ ? u32(loca_ + 4 * g) : 2 * u16(loca_ + 2 * g);
        const size_t b = longLoca_ ? u32(loca_ + 4 * g + 4) : 2 * u16(loca_ + 2 * g + 2);
        if (b <= a) return;  // espaço
        size_t p = glyf_ + a;
        const int contours = s16(p);
        p += 10;
        if (contours < 0) { compound(p, m, out, depth); return; }
        if (contours == 0 || contours > 512) return;
        std::vector<uint32_t> ends(static_cast<size_t>(contours));
        for (auto& e : ends) { e = u16(p); p += 2; }
        const size_t n = ends.back() + 1u;
        if (n > 8192) return;
        p += 2 + u16(p);  // instruções
        std::vector<uint8_t> fl(n);
        for (size_t i = 0; i < n;) {
            const uint8_t f = static_cast<uint8_t>(u8(p++));
            fl[i++] = f;
            if (f & 8) for (uint32_t r = u8(p++); r > 0 && i < n; --r) fl[i++] = f;
        }
        std::vector<int> xs(n), ys(n);
        auto coords = [&](std::vector<int>& v, int shortBit, int sameBit) {
            int cur = 0;
            for (size_t i = 0; i < n; ++i) {
                if (fl[i] & shortBit) { const int dv = static_cast<int>(u8(p++)); cur += (fl[i] & sameBit) ? dv : -dv; }
                else if (!(fl[i] & sameBit)) { cur += s16(p); p += 2; }
                v[i] = cur;
            }
        };
        coords(xs, 2, 16);
        coords(ys, 4, 32);
        size_t first = 0;
        for (const uint32_t end : ends) {
            if (end < first || end >= n) break;
            std::vector<P> c;
            for (size_t i = first; i <= end; ++i) {
                const float x = static_cast<float>(xs[i]), y = static_cast<float>(ys[i]);
                c.push_back(P{m.a * x + m.c * y + m.e, m.b * x + m.d * y + m.f, (fl[i] & 1) != 0});
            }
            first = end + 1;
            contour(c, out);
        }
    }

    void compound(size_t p, const M& m, std::vector<float>* out, int depth) const {
        for (int guard = 0; guard < 16; ++guard) {
            const uint32_t flags = u16(p), g = u16(p + 2);
            p += 4;
            float dx = 0, dy = 0, a = 1, b = 0, c = 0, d = 1;
            if (flags & 1) { if (flags & 2) { dx = static_cast<float>(s16(p)); dy = static_cast<float>(s16(p + 2)); } p += 4; }
            else { if (flags & 2) { dx = static_cast<int8_t>(u8(p)); dy = static_cast<int8_t>(u8(p + 1)); } p += 2; }
            auto f2 = [&](size_t o) { return static_cast<float>(s16(o)) / 16384.f; };
            if (flags & 8) { a = d = f2(p); p += 2; }
            else if (flags & 64) { a = f2(p); d = f2(p + 2); p += 4; }
            else if (flags & 128) { a = f2(p); b = f2(p + 2); c = f2(p + 4); d = f2(p + 6); p += 8; }
            const M n{m.a * a + m.c * b, m.b * a + m.d * b, m.a * c + m.c * d, m.b * c + m.d * d, m.a * dx + m.c * dy + m.e, m.b * dx + m.d * dy + m.f};
            glyph(g, n, out, depth + 1);
            if (!(flags & 32)) break;
        }
    }

    /** Contorno TrueType (pontos na curva e de controlo) -> polígono. */
    static void contour(const std::vector<P>& c, std::vector<float>* out) {
        const size_t n = c.size();
        if (n < 2) return;
        auto mid = [](const P& a, const P& b) { return P{(a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f, true}; };
        size_t s = 0;
        while (s < n && !c[s].on) ++s;
        const P start = s < n ? c[s] : mid(c[0], c[n - 1]);
        if (s == n) s = n - 1;
        std::vector<float> pts{start.x, start.y};
        P cur = start, ctl{0, 0, false};
        bool has = false;
        auto quad = [&](const P& q, const P& to) {
            const int steps = std::max(2, std::min(12, static_cast<int>(std::ceil(std::sqrt(std::hypot(cur.x - 2 * q.x + to.x, cur.y - 2 * q.y + to.y)) * 2.f))));
            for (int i = 1; i <= steps; ++i) {
                const float t = static_cast<float>(i) / steps, u = 1.f - t;
                pts.push_back(u * u * cur.x + 2 * u * t * q.x + t * t * to.x);
                pts.push_back(u * u * cur.y + 2 * u * t * q.y + t * t * to.y);
            }
            cur = to;
        };
        for (size_t k = 1; k <= n; ++k) {
            const P pt = k == n ? start : c[(s + k) % n];
            if (pt.on) {
                if (has) quad(ctl, pt);
                else { pts.push_back(pt.x); pts.push_back(pt.y); cur = pt; }
                has = false;
            } else {
                if (has) quad(ctl, mid(ctl, pt));
                ctl = pt;
                has = true;
            }
        }
        if (has) quad(ctl, start);
        out->push_back(static_cast<float>(pts.size() / 2));
        out->insert(out->end(), pts.begin(), pts.end());
    }

    std::vector<uint8_t> d_;
    size_t head_ = 0, maxp_ = 0, hhea_ = 0, hmtx_ = 0, loca_ = 0, glyf_ = 0, cmap_ = 0, sub4_ = 0, sub12_ = 0;
    float em_ = 1000.f;
    bool longLoca_ = false, ok_ = false;
    uint32_t glyphs_ = 0, metrics_ = 0;
};

}  // namespace studio::font
