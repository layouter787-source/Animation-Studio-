// O texto do filme do modo Studio: o que está escrito, com que letra e cor, e como se pinta. As letras são contornos, por isso pintam-se
// sempre na medida em que se vão ver: crescer um texto nunca o desfoca. A GPU e a CPU usam a mesma imagem, feita aqui.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "studio_font.hpp"
#include "studio_raster.hpp"
#include "studio_xform.hpp"

namespace studio::text {

constexpr int kLongest = 160;        // letras num texto
constexpr float kBody = 0.14f;       // o corpo da letra, em alturas do filme
constexpr float kWide = 0.9f;        // a linha mais comprida, em larguras do filme
constexpr int kPerSecond = 15;       // letras por segundo, quando aparecem uma a uma

/** O aspeto de um texto. */
struct Look {
    uint32_t rgb = 0x000000u;
    int32_t face = 0;
    bool line = false;               // com contorno, da cor que mais se distingue
    bool typed = false;              // aparece letra a letra
    bool operator==(const Look& o) const { return rgb == o.rgb && face == o.face && line == o.line && typed == o.typed; }
};

/** As letras que há: as do telemóvel. As que ele não tiver não se mostram, e um texto que as use fica com a primeira. */
class Faces {
public:
    static constexpr int kCount = 6;
    static constexpr const char* kNames[kCount] = {"Simples", "Forte", "Clássica", "À mão", "Convite", "Máquina"};
    /** A letra da app, que serve para o que faltar às outras. */
    void base(const font::Font& f) { std::lock_guard<std::mutex> g(m_); base_ = std::make_shared<font::Font>(f); }
    bool has(int i) { return i == 0 || i == 1 || (i > 1 && i < kCount && get(i)); }
    std::shared_ptr<const font::Font> get(int i) {
        std::lock_guard<std::mutex> g(m_);
        if (i <= 1 || i >= kCount) return base_;
        const size_t k = static_cast<size_t>(i);
        if (!tried_[k]) {
            tried_[k] = true;
            static constexpr const char* kFiles[kCount][3] = {{}, {}, {"NotoSerif-Bold.ttf", "NotoSerif-Regular.ttf", "DroidSerif-Regular.ttf"}, {"ComingSoon.ttf"},
                                                              {"DancingScript-Bold.ttf", "DancingScript-Regular.ttf"}, {"CutiveMono.ttf", "DroidSansMono.ttf"}};
            for (const char* f : kFiles[k]) {
                auto one = std::make_shared<font::Font>();
                if (f && one->load(folder + f)) { faces_[k] = one; break; }
            }
        }
        return faces_[k];
    }
    std::string folder = "/system/fonts/";

private:
    std::mutex m_;
    std::shared_ptr<const font::Font> base_;
    std::array<std::shared_ptr<const font::Font>, kCount> faces_;
    std::array<bool, kCount> tried_{};
};
inline Faces& faces() { static Faces f; return f; }

/** Uma letra, com a fonte que a tem. Nenhuma a tem: não se mostra. */
struct Letter { std::string s; const font::Font* from = nullptr; float wide = 0.f; };
struct Line { std::vector<Letter> letters; float wide = 0.f; };
struct Lines {
    std::shared_ptr<const font::Font> own, base;  // seguram as fontes de que as letras falam
    std::vector<Line> all;
    float size = 0.f, x = 0.f, y = 0.f, w = 0.f, h = 0.f;  // o corpo e a caixa, no filme
    int count = 0;
};

/** Quantas letras tem [s]. */
inline int lettersIn(const std::string& s) { return static_cast<int>(std::count_if(s.begin(), s.end(), [](char c) { return (static_cast<uint8_t>(c) & 0xC0) != 0x80; })); }

/** As linhas de [words], ao meio de um filme de [fw] x [fh]. */
inline Lines arrange(const std::string& words, const Look& look, float fw, float fh) {
    Lines o;
    o.base = faces().get(0);
    o.own = faces().get(look.face);
    if (!o.own) o.own = o.base;
    if (!o.base || !o.own) return o;
    o.size = fh * kBody;
    const float most = fw * kWide;
    Line now;
    const auto width = [](const Line& l) { float w = 0.f; for (const Letter& c : l.letters) w += c.wide; return w; };
    const auto close = [&]() {
        while (!now.letters.empty() && now.letters.back().s == " ") now.letters.pop_back();
        now.wide = width(now);
        o.all.push_back(std::move(now));
        now = {};
    };
    for (size_t i = 0; i < words.size();) {
        const size_t a = i;
        const uint32_t cp = font::nextCp(words, i);
        ++o.count;
        if (cp == '\n') { close(); continue; }
        Letter c;
        c.s = words.substr(a, i - a);
        c.from = o.own->glyphIndex(cp) ? o.own.get() : o.base->glyphIndex(cp) ? o.base.get() : nullptr;
        c.wide = c.from ? c.from->width(c.s, o.size) * (look.face == 1 ? 1.04f : 1.f) : 0.f;
        now.letters.push_back(c);
        if (c.s == " " || width(now) <= most) continue;
        size_t cut = now.letters.size() - 1;  // a palavra que não coube passa para baixo; se é maior do que a linha, parte-se
        while (cut > 0 && now.letters[cut - 1].s != " ") --cut;
        if (cut == 0) cut = std::max<size_t>(1, now.letters.size() - 1);
        std::vector<Letter> rest(now.letters.begin() + static_cast<std::ptrdiff_t>(cut), now.letters.end());
        now.letters.resize(cut);
        close();
        now.letters = std::move(rest);
    }
    close();
    for (const Line& l : o.all) o.w = std::max(o.w, l.wide);
    o.h = static_cast<float>(o.all.size()) * o.size * 1.2f;
    o.x = (fw - o.w) * 0.5f; o.y = (fh - o.h) * 0.5f;
    return o;
}

/** Uma imagem com as cores já multiplicadas pela transparência, para pôr em ([x], [y]). */
struct Painted { int x = 0, y = 0, w = 0, h = 0; std::vector<uint8_t> px; };

/** Engrossa os contornos: uma tira de largura 2 [r] à volta de cada um, em polígonos que rodam todos para o mesmo lado. */
inline void thicken(const std::vector<float>& polys, float r, std::vector<float>* out) {
    const int round = std::max(8, std::min(20, static_cast<int>(r * 3.f)));
    for (size_t i = 0; i < polys.size();) {
        const size_t n = static_cast<size_t>(polys[i]);
        const float* p = &polys[i + 1];
        i += 1 + 2 * n;
        float ux = 0.f, uy = 0.f;  // para onde ia a aresta anterior
        for (size_t k = n; k-- > 0;) if (const float x = p[0] - p[2 * k], y = p[1] - p[2 * k + 1], d = std::hypot(x, y); d > 1e-4f) { ux = x / d; uy = y / d; break; }
        for (size_t k = 0; k < n; ++k) {
            const float ax = p[2 * k], ay = p[2 * k + 1], bx = p[2 * ((k + 1) % n)], by = p[2 * ((k + 1) % n) + 1], d = std::hypot(bx - ax, by - ay);
            if (d < 1e-4f) continue;
            const float vx = (bx - ax) / d, vy = (by - ay) / d, bend = ux * vy - uy * vx;
            if (ux * vx + uy * vy > 0.8f) {  // numa curva basta fechar a cunha do lado de fora
                const float o = bend > 0.f ? -r : r, qx = ax - uy * o, qy = ay + ux * o, wx = ax - vy * o, wy = ay + vx * o;
                if (bend > 0.f) for (const float v : {3.f, ax, ay, qx, qy, wx, wy}) out->push_back(v);
                else for (const float v : {3.f, ax, ay, wx, wy, qx, qy}) out->push_back(v);
            } else {
                out->push_back(static_cast<float>(round));
                for (int q = 0; q < round; ++q) { const float a = 6.2831853f * static_cast<float>(q) / static_cast<float>(round); out->push_back(ax + r * std::cos(a)); out->push_back(ay + r * std::sin(a)); }
            }
            const float nx = -vy * r, ny = vx * r;
            for (const float v : {4.f, ax - nx, ay - ny, bx - nx, by - ny, bx + nx, by + ny, ax + nx, ay + ny}) out->push_back(v);
            ux = vx; uy = vy;
        }
    }
}

/** O contorno que se distingue da cor [rgb]. */
inline uint32_t against(uint32_t rgb) { return 299u * (rgb >> 16 & 255) + 587u * (rgb >> 8 & 255) + 114u * (rgb & 255) > 60000u ? 0x101014u : 0xFFFFFFu; }

/** O texto visto por [view] (do filme para os píxeis), num alvo de [w] x [h]; [shown]: só as primeiras letras (-1 = todas). */
inline Painted paint(const std::string& words, const Look& look, int shown, float fw, float fh, const Xform& view, int w, int h) {
    Painted o;
    const Lines l = arrange(words, look, fw, fh);
    std::vector<float> body;
    float y = l.y;
    int k = 0;
    // as curvas medem-se no tamanho em que se vão ver, para não aparecerem cantos
    const float fine = std::max(1.f, std::min(16.f, view.scale));
    for (const Line& line : l.all) {
        float x = (fw - line.wide) * 0.5f;
        for (const Letter& c : line.letters) {
            if (shown >= 0 && k++ >= shown) break;
            if (c.from) c.from->outline(c.s, x * fine, (y + l.size * 0.93f) * fine, l.size * fine, &body);
            x += c.wide;
        }
        y += l.size * 1.2f;
    }
    for (size_t i = 0; i < body.size();) {
        const size_t n = static_cast<size_t>(body[i]);
        for (size_t q = i + 1; q < i + 1 + 2 * n; q += 2) view.apply(body[q] / fine, body[q + 1] / fine, &body[q], &body[q + 1]);
        i += 1 + 2 * n;
    }
    if (body.empty()) return o;
    const float em = l.size * view.scale;
    std::vector<raster::Mask> masks;
    std::vector<uint32_t> inks;
    if (look.line) {
        std::vector<float> wide;
        thicken(body, em * (look.face == 1 ? 0.062f : 0.045f), &wide);
        masks.push_back(raster::fillNonZero(wide, w, h));
        inks.push_back(against(look.rgb));
    }
    if (look.face == 1) {
        std::vector<float> wide;
        thicken(body, em * 0.02f, &wide);
        masks.push_back(raster::fillNonZero(wide, w, h));
        inks.push_back(look.rgb);
    }
    masks.push_back(raster::fillNonZero(body, w, h));
    inks.push_back(look.rgb);
    int x0 = w, y0 = h, x1 = 0, y1 = 0;
    for (const raster::Mask& m : masks) if (!m.empty()) { x0 = std::min(x0, m.x0); y0 = std::min(y0, m.y0); x1 = std::max(x1, m.x0 + m.w); y1 = std::max(y1, m.y0 + m.h); }
    if (x1 <= x0 || y1 <= y0) return o;
    o.x = x0; o.y = y0; o.w = x1 - x0; o.h = y1 - y0;
    o.px.assign(static_cast<size_t>(o.w) * static_cast<size_t>(o.h) * 4, 0);
    for (size_t i = 0; i < masks.size(); ++i) {
        const raster::Mask& m = masks[i];
        const uint32_t c[4] = {inks[i] >> 16 & 255, inks[i] >> 8 & 255, inks[i] & 255, 255};
        for (int j = 0; j < m.h; ++j) {
            const uint8_t* s = &m.cov[static_cast<size_t>(j) * static_cast<size_t>(m.w)];
            uint8_t* d = &o.px[(static_cast<size_t>(m.y0 - y0 + j) * static_cast<size_t>(o.w) + static_cast<size_t>(m.x0 - x0)) * 4];
            for (int x = 0; x < m.w; ++x, ++s, d += 4) {
                if (!*s) continue;
                const uint32_t a = *s, not_ = 255 - a;
                for (int q = 0; q < 4; ++q) d[q] = static_cast<uint8_t>((c[q] * a + d[q] * not_ + 127) / 255);
            }
        }
    }
    return o;
}

}  // namespace studio::text
