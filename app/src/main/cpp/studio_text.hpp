// O texto do filme do modo Studio: o que está escrito, com que letra e cor, e como se pinta. As letras são contornos, por isso pintam-se
// sempre na medida em que se vão ver: crescer um texto nunca o desfoca. A GPU e a CPU usam a mesma imagem, feita aqui.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "studio_figure.hpp"
#include "studio_font.hpp"
#include "studio_raster.hpp"
#include "studio_xform.hpp"

namespace studio::text {

constexpr int kLongest = 160;        // letras num texto
constexpr float kBody = 0.14f;       // o corpo da letra, em alturas do filme
constexpr float kFigure = 0.18f;      // metade de uma forma, em alturas do filme
constexpr float kWide = 0.9f;        // a linha mais comprida, em larguras do filme
constexpr int kPerSecond = 15;       // letras por segundo, quando aparecem uma a uma

/** O aspeto de um texto. */
struct Look {
    uint32_t rgb = 0x000000u;
    int32_t face = 0;
    bool line = false;               // com contorno, da cor que mais se distingue
    bool typed = false;              // aparece letra a letra
    // o resto é do editor de vídeo; as cores são 0xRRGGBB, e -1 = não tem
    int32_t second = -1;             // a cor de baixo, num degradê
    int32_t edge = -1, thick = 35;   // a cor do contorno (-1 = a que mais se distingue) e a grossura, de 0 a 100
    int32_t shade = -1, drop = 40;   // a sombra, e a que distância cai
    int32_t halo = -1, glow = 60;    // o brilho à volta, e até onde chega
    int32_t board = -1, cover = 100; // a placa por trás, e quanto tapa
    int32_t side = 0;                // as linhas: 0 ao meio, 1 à esquerda, 2 à direita
    int32_t apart = 0, leading = 0;  // mais espaço entre as letras e entre as linhas, em centésimos do corpo
    int32_t arch = 0;                // em arco: de -100 (para baixo) a 100 (para cima)
    int32_t figure = -1;             // em vez de letras, uma forma (figure::Kind); -1 = é um texto
    int32_t stretch = 0;             // e quanto está esticada para os lados, de -100 a 100
    /** Tudo o que se guarda a mais, por ordem. */
    static constexpr int32_t Look::* kMore[] = {&Look::second, &Look::edge, &Look::thick, &Look::shade, &Look::drop, &Look::halo, &Look::glow, &Look::board, &Look::cover, &Look::side, &Look::apart, &Look::leading, &Look::arch, &Look::figure, &Look::stretch};
    bool dressed() const { return std::any_of(std::begin(kMore), std::end(kMore), [&, none = Look()](int32_t Look::* m) { return this->*m != none.*m; }); }
    bool operator==(const Look& o) const { return rgb == o.rgb && face == o.face && line == o.line && typed == o.typed && std::all_of(std::begin(kMore), std::end(kMore), [&](int32_t Look::* m) { return this->*m == o.*m; }); }
};
constexpr int kTight = -20, kLoose = 80;  // [apart] e [leading]
inline Look tidy(Look l) {
    for (int32_t* c : {&l.second, &l.edge, &l.shade, &l.halo, &l.board}) *c = *c < 0 ? -1 : *c & 0xFFFFFF;
    for (int32_t* v : {&l.thick, &l.drop, &l.glow, &l.cover}) *v = std::max(0, std::min(100, *v));
    if (l.side < 0 || l.side > 2) l.side = 0;
    for (int32_t* v : {&l.apart, &l.leading}) *v = std::max(kTight, std::min(kLoose, *v));
    l.arch = std::max(-100, std::min(100, l.arch));
    l.stretch = std::max(-100, std::min(100, l.stretch));
    if (l.figure < 0 || l.figure >= figure::kKinds) { l.figure = -1; l.stretch = 0; }
    else { l.face = l.side = l.apart = l.leading = l.arch = 0; l.board = -1; l.typed = false; }  // isso é das letras
    return l;
}
/** Um estilo pronto: dá as cores, o contorno, a sombra, o brilho e a placa; a letra e o arranjo ficam como estavam. */
struct Style { const char* name; uint32_t rgb; int32_t second; bool line; int32_t edge, thick, shade, drop, halo, glow, board, cover; };
constexpr Style kStyles[] = {
    {"Simples", 0xFFFFFF, -1, false, -1, 35, -1, 40, -1, 60, -1, 100},
    {"Legenda", 0xFFFFFF, -1, false, -1, 35, -1, 40, -1, 60, 0x000000, 60},
    {"Contornado", 0xFFFFFF, -1, true, 0x000000, 45, -1, 40, -1, 60, -1, 100},
    {"Sombra", 0xFFFFFF, -1, false, -1, 35, 0x000000, 45, -1, 60, -1, 100},
    {"Etiqueta", 0x15161A, -1, false, -1, 35, -1, 40, -1, 60, 0xFFD23F, 100},
    {"Papel", 0x15161A, -1, false, -1, 35, -1, 40, -1, 60, 0xFFFFFF, 100},
    {"BD", 0xFFD23F, 0xFF8A1E, true, 0x15161A, 60, 0x15161A, 55, -1, 60, -1, 100},
    {"Néon rosa", 0xFFE6F7, -1, false, -1, 35, -1, 40, 0xFF2FA8, 75, -1, 100},
    {"Néon azul", 0xE4F8FF, -1, false, -1, 35, -1, 40, 0x1FA8FF, 75, -1, 100},
    {"Néon verde", 0xEDFFE6, -1, false, -1, 35, -1, 40, 0x3DFF5A, 70, -1, 100},
    {"Ouro", 0xFFF3B0, 0xC98A14, true, 0x5A3A06, 30, 0x000000, 35, -1, 60, -1, 100},
    {"Prata", 0xFFFFFF, 0x8E97A6, true, 0x2C313B, 30, 0x000000, 35, -1, 60, -1, 100},
    {"Fogo", 0xFFE45C, 0xE5261B, false, -1, 35, -1, 40, 0xFF5A1E, 70, -1, 100},
    {"Gelo", 0xFFFFFF, 0x6CC7FF, true, 0x1C5FA8, 35, -1, 40, 0x9FE0FF, 45, -1, 100},
    {"Doce", 0xFF7AC3, 0x8B5CF6, true, 0xFFFFFF, 55, 0x5A2E8C, 35, -1, 60, -1, 100},
    {"Pôr do sol", 0xFFC24B, 0xF0468A, false, -1, 35, 0x3A1030, 40, -1, 60, -1, 100},
    {"Terror", 0xC41616, 0x4A0505, false, -1, 35, 0x000000, 30, 0xA00000, 40, -1, 100},
    {"Notícia", 0xFFFFFF, -1, false, -1, 35, -1, 40, -1, 60, 0xD21F26, 100},
};
constexpr int kStyleCount = static_cast<int>(sizeof kStyles / sizeof kStyles[0]);
inline Look styled(Look l, int i) {
    const Style& s = kStyles[std::max(0, std::min(kStyleCount - 1, i))];
    l.rgb = s.rgb; l.second = s.second; l.line = s.line; l.edge = s.edge; l.thick = s.thick; l.shade = s.shade; l.drop = s.drop;
    l.halo = s.halo; l.glow = s.glow; l.board = s.board; l.cover = s.cover;
    if (l.figure >= 0 && l.board >= 0) { l.rgb = static_cast<uint32_t>(l.board); l.board = -1; l.cover = 100; }  // uma forma não tem placa: fica ela da cor
    return l;
}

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
struct Line { std::vector<Letter> letters; float wide = 0.f, x = 0.f, y = 0.f; };
struct Lines {
    std::shared_ptr<const font::Font> own, base;  // seguram as fontes de que as letras falam
    std::vector<Line> all;
    float size = 0.f, x = 0.f, y = 0.f, w = 0.f, h = 0.f;  // o corpo e a caixa, no filme
    float row = 0.f, mx = 0.f, my = 0.f, bend = 0.f, lift = 0.f;  // de linha a linha; e o meio e o raio do arco (0 = direito)
    float bx = 0.f, by = 0.f, bw = 0.f, bh = 0.f;          // a mesma caixa antes de se pôr em arco
    int count = 0;
    /** Onde fica o que estava em ([u], [v]) quando o texto se põe em arco, e quanto roda aí. */
    float arc(float u, float v, float* ox, float* oy) const {
        if (bend == 0.f) { *ox = u; *oy = v; return 0.f; }
        const float a = (u - mx) / bend, r = bend + my - v;
        *ox = mx + r * std::sin(a); *oy = my + bend - r * std::cos(a) + lift;
        return a;
    }
};

/** Quantas letras tem [s]. */
inline int lettersIn(const std::string& s) { return static_cast<int>(std::count_if(s.begin(), s.end(), [](char c) { return (static_cast<uint8_t>(c) & 0xC0) != 0x80; })); }

/** As linhas de [words], ao meio de um filme de [fw] x [fh]. */
inline Lines arrange(const std::string& words, const Look& look, float fw, float fh) {
    Lines o;
    if (look.figure >= 0) {
        const float half = fh * kFigure, wide = std::pow(5.f, static_cast<float>(look.stretch) * 0.01f);
        o.size = half; o.row = 2 * half; o.count = 1;
        o.w = o.bw = 2 * half * wide; o.h = o.bh = 2 * half;
        o.x = o.bx = (fw - o.w) * 0.5f; o.y = o.by = (fh - o.h) * 0.5f;
        o.mx = fw * 0.5f; o.my = fh * 0.5f;
        return o;
    }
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
        c.wide = c.from ? c.from->width(c.s, o.size) * (look.face == 1 ? 1.04f : 1.f) + o.size * static_cast<float>(look.apart) * 0.01f : 0.f;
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
    const float gap = o.size * static_cast<float>(look.apart) * 0.01f;  // a seguir à última letra não se conta
    for (Line& l : o.all) { if (!l.letters.empty()) l.wide -= gap; o.w = std::max(o.w, l.wide); }
    o.row = o.size * (1.2f + static_cast<float>(look.leading) * 0.01f);
    o.h = static_cast<float>(o.all.size() - 1) * o.row + o.size * 1.2f;
    o.x = (fw - o.w) * 0.5f; o.y = (fh - o.h) * 0.5f;
    for (size_t i = 0; i < o.all.size(); ++i) { Line& l = o.all[i]; l.x = look.side == 1 ? o.x : look.side == 2 ? o.x + o.w - l.wide : (fw - l.wide) * 0.5f; l.y = o.y + static_cast<float>(i) * o.row; }
    o.bx = o.x; o.by = o.y; o.bw = o.w; o.bh = o.h;
    o.mx = fw * 0.5f; o.my = fh * 0.5f;
    if (look.arch && o.w > 0.f) {
        const float turn = static_cast<float>(look.arch) * 0.01f * 5.8f;  // no fim quase fecha a roda
        o.bend = o.w / turn;
        if (std::fabs(o.bend) < o.h * 0.6f) o.bend = std::copysign(o.h * 0.6f, o.bend);  // as linhas de dentro não passam para o outro lado
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
        for (int i = 0; i <= 32; ++i) for (const float v : {o.by, o.by + o.bh}) { float x, y; o.arc(o.bx + o.bw * static_cast<float>(i) / 32.f, v, &x, &y); x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); }
        const float up = o.my - (y0 + y1) * 0.5f;  // o arco fica ao meio do sítio dele
        o.x = x0; o.y = y0 + up; o.w = x1 - x0; o.h = y1 - y0;
        o.lift = up;
    }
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

/** Uma mancha esbatida: a cobertura dos polígonos com a beira a morrer em [r] píxeis. Sai do alvo, para a beira dele não a cortar. */
inline raster::Mask smudge(std::vector<float> polys, float r, int w, int h) {
    const int each = std::max(1, static_cast<int>(std::lround(r / 2.f))), pad = 3 * each + 1;
    for (size_t i = 0; i < polys.size();) { const size_t n = static_cast<size_t>(polys[i]); for (size_t q = i + 1; q < i + 1 + 2 * n; ++q) polys[q] += static_cast<float>(pad); i += 1 + 2 * n; }
    const raster::Mask m = raster::fillNonZero(polys, w + 2 * pad, h + 2 * pad);
    if (m.empty()) return m;
    raster::Mask o;
    o.w = m.w + 2 * pad; o.h = m.h + 2 * pad; o.x0 = m.x0 - 2 * pad; o.y0 = m.y0 - 2 * pad;
    const size_t W = static_cast<size_t>(o.w), H = static_cast<size_t>(o.h);
    o.cov.assign(W * H, 0);
    for (int y = 0; y < m.h; ++y) std::copy_n(&m.cov[static_cast<size_t>(y) * static_cast<size_t>(m.w)], static_cast<size_t>(m.w), &o.cov[static_cast<size_t>(y + pad) * W + static_cast<size_t>(pad)]);
    // três médias seguidas dão quase o mesmo do que um sino, e custam o mesmo seja qual for o raio
    std::vector<uint8_t> line(std::max(W, H));
    const uint32_t span = static_cast<uint32_t>(2 * each + 1);
    const auto pass = [&](uint8_t* p, size_t n, size_t step) {
        for (size_t k = 0; k < n; ++k) line[k] = p[k * step];
        uint32_t sum = 0;
        const size_t e = static_cast<size_t>(each);
        for (size_t k = 0; k < std::min(n, e); ++k) sum += line[k];
        for (size_t k = 0; k < n; ++k) { if (k + e < n) sum += line[k + e]; if (k > e) sum -= line[k - e - 1]; p[k * step] = static_cast<uint8_t>((sum + span / 2) / span); }
    };
    for (int t = 0; t < 3; ++t) for (size_t y = 0; y < H; ++y) pass(&o.cov[y * W], W, 1);
    for (int t = 0; t < 3; ++t) for (size_t x = 0; x < W; ++x) pass(&o.cov[x], H, W);
    // só o que cai no alvo
    const int x0 = std::max(0, o.x0), y0 = std::max(0, o.y0), x1 = std::min(w, o.x0 + o.w), y1 = std::min(h, o.y0 + o.h);
    raster::Mask c;
    if (x1 <= x0 || y1 <= y0) return c;
    c.x0 = x0; c.y0 = y0; c.w = x1 - x0; c.h = y1 - y0;
    c.cov.resize(static_cast<size_t>(c.w) * static_cast<size_t>(c.h));
    for (int y = 0; y < c.h; ++y) std::copy_n(&o.cov[static_cast<size_t>(y0 - o.y0 + y) * W + static_cast<size_t>(x0 - o.x0)], static_cast<size_t>(c.w), &c.cov[static_cast<size_t>(y) * static_cast<size_t>(c.w)]);
    return c;
}

/** O texto visto por [view] (do filme para os píxeis), num alvo de [w] x [h]; [shown]: só as primeiras letras (-1 = todas). */
inline Painted paint(const std::string& words, const Look& look, int shown, float fw, float fh, const Xform& view, int w, int h) {
    Painted o;
    const Lines l = arrange(words, look, fw, fh);
    std::vector<float> body, letter;
    int k = 0;
    // as curvas medem-se no tamanho em que se vão ver, para não aparecerem cantos
    const float fine = std::max(1.f, std::min(16.f, view.scale));
    if (look.figure >= 0) figure::outline(look.figure, l.mx * fine, l.my * fine, l.size * fine, l.w / l.h, &body);
    for (const Line& line : l.all) {
        float x = line.x;
        for (const Letter& c : line.letters) {
            if (shown >= 0 && k++ >= shown) break;
            const float foot = line.y + l.size * 0.93f;
            if (c.from && l.bend == 0.f) c.from->outline(c.s, x * fine, foot * fine, l.size * fine, &body);
            else if (c.from) {  // em arco: cada letra roda inteira à volta do meio dela, e não se torce
                letter.clear();
                c.from->outline(c.s, 0.f, 0.f, l.size * fine, &letter);
                const float half = c.wide * 0.5f;
                float px, py;
                const float a = l.arc(x + half, foot, &px, &py), cs = std::cos(a), sn = std::sin(a);
                for (size_t i = 0; i < letter.size();) {
                    const size_t n = static_cast<size_t>(letter[i]);
                    for (size_t q = i + 1; q < i + 1 + 2 * n; q += 2) { const float u = letter[q] - half * fine, v = letter[q + 1]; letter[q] = px * fine + u * cs - v * sn; letter[q + 1] = py * fine + u * sn + v * cs; }
                    i += 1 + 2 * n;
                }
                body.insert(body.end(), letter.begin(), letter.end());
            }
            x += c.wide;
        }
    }
    for (size_t i = 0; i < body.size();) {
        const size_t n = static_cast<size_t>(body[i]);
        for (size_t q = i + 1; q < i + 1 + 2 * n; q += 2) view.apply(body[q] / fine, body[q + 1] / fine, &body[q], &body[q + 1]);
        i += 1 + 2 * n;
    }
    if (body.empty() && look.board < 0) return o;
    const float em = l.size * view.scale;
    /** Uma demão: a cobertura, a cor, quanto tapa em 255 e se é das que levam o degradê. */
    struct Coat { raster::Mask m; uint32_t rgb; uint32_t most = 255; bool faded = false; uint32_t gain = 1; };
    std::vector<Coat> coats;
    if (look.board >= 0 && l.count) {  // a placa: um retângulo de cantos redondos, ou a fita em arco
        const float side = l.size * 0.3f, up = l.size * 0.1f, x0 = l.bx - side, x1 = l.bx + l.bw + side, y0 = l.by - up, y1 = l.by + l.bh + up, r = std::min(l.size * 0.22f, (y1 - y0) * 0.5f);
        std::vector<float> p{0.f};
        const auto dot = [&](float u, float v) { float x, y; l.arc(u, v, &x, &y); view.apply(x, y, &x, &y); p.push_back(x); p.push_back(y); p[0] += 1.f; };
        const int along = l.bend == 0.f ? 0 : 40;
        const auto corner = [&](float cx, float cy, float from) { for (int i = 0; i <= 8; ++i) { const float a = from + 1.5707963f * static_cast<float>(i) / 8.f; dot(cx + r * std::cos(a), cy + r * std::sin(a)); } };
        corner(x0 + r, y0 + r, 3.1415927f);
        for (int i = 1; i < along; ++i) dot(x0 + r + (x1 - x0 - 2 * r) * static_cast<float>(i) / static_cast<float>(along), y0);
        corner(x1 - r, y0 + r, 4.712389f);
        corner(x1 - r, y1 - r, 0.f);
        for (int i = along - 1; i > 0; --i) dot(x0 + r + (x1 - x0 - 2 * r) * static_cast<float>(i) / static_cast<float>(along), y1);
        corner(x0 + r, y1 - r, 1.5707963f);
        coats.push_back({raster::fillNonZero(p, w, h), static_cast<uint32_t>(look.board), static_cast<uint32_t>(look.cover) * 255u / 100u});
    }
    std::vector<float> bold, rim;
    if (!body.empty() && look.face == 1) thicken(body, em * 0.02f, &bold);
    if (!body.empty() && look.line && look.thick > 0) thicken(body, em * (0.045f * static_cast<float>(look.thick) / 35.f + (look.face == 1 ? 0.017f : 0.f)), &rim);
    std::vector<float> whole = !rim.empty() ? rim : bold;  // o que faz sombra e brilho: a letra com tudo o que leva
    whole.insert(whole.end(), body.begin(), body.end());
    if (look.shade >= 0 && !body.empty()) {
        std::vector<float> fallen = whole;
        const float far = l.size * 0.22f * static_cast<float>(look.drop) / 100.f;
        float ox, oy, dx, dy;
        view.apply(0.f, 0.f, &ox, &oy); view.apply(far * 0.75f, far, &dx, &dy);
        for (size_t i = 0; i < fallen.size();) { const size_t n = static_cast<size_t>(fallen[i]); for (size_t q = i + 1; q < i + 1 + 2 * n; q += 2) { fallen[q] += dx - ox; fallen[q + 1] += dy - oy; } i += 1 + 2 * n; }
        coats.push_back({smudge(std::move(fallen), em * 0.05f, w, h), static_cast<uint32_t>(look.shade), 200});
    }
    if (look.halo >= 0 && look.glow > 0 && !body.empty()) {  // largo e fraco, e outro mais apertado e forte
        const float r = em * (0.05f + 0.0035f * static_cast<float>(look.glow));
        coats.push_back({smudge(whole, r * 1.6f, w, h), static_cast<uint32_t>(look.halo), 215, false, 2});
        coats.push_back({smudge(whole, r * 0.45f, w, h), static_cast<uint32_t>(look.halo), 235, false, 2});
    }
    if (!rim.empty()) coats.push_back({raster::fillNonZero(rim, w, h), look.edge >= 0 ? static_cast<uint32_t>(look.edge) : against(look.rgb)});
    if (!bold.empty()) coats.push_back({raster::fillNonZero(bold, w, h), look.rgb, 255, look.second >= 0});
    if (!body.empty()) coats.push_back({raster::fillNonZero(body, w, h), look.rgb, 255, look.second >= 0});
    int x0 = w, y0 = h, x1 = 0, y1 = 0;
    for (const Coat& c : coats) if (const raster::Mask& m = c.m; !m.empty()) { x0 = std::min(x0, m.x0); y0 = std::min(y0, m.y0); x1 = std::max(x1, m.x0 + m.w); y1 = std::max(y1, m.y0 + m.h); }
    if (x1 <= x0 || y1 <= y0) return o;
    o.x = x0; o.y = y0; o.w = x1 - x0; o.h = y1 - y0;
    o.px.assign(static_cast<size_t>(o.w) * static_cast<size_t>(o.h) * 4, 0);
    // o degradê vai do cimo ao fundo do texto, no filme: roda e cresce com ele
    float u0, v0, u1, v1, u2, v2;
    view.invert(0.f, 0.f, &u0, &v0); view.invert(1.f, 0.f, &u1, &v1); view.invert(0.f, 1.f, &u2, &v2);
    const float skip = look.figure >= 0 ? 0.f : l.size * 0.2f, tall = std::max(1.f, l.h - skip * 1.75f), base = (v0 - l.y - skip) / tall, alongX = (v1 - v0) / tall, alongY = (v2 - v0) / tall;
    for (const Coat& coat : coats) {
        const raster::Mask& m = coat.m;
        const uint32_t c[4] = {coat.rgb >> 16 & 255, coat.rgb >> 8 & 255, coat.rgb & 255, 255};
        const int32_t to[3] = {look.second >> 16 & 255, look.second >> 8 & 255, look.second & 255};
        for (int j = 0; j < m.h; ++j) {
            const uint8_t* s = &m.cov[static_cast<size_t>(j) * static_cast<size_t>(m.w)];
            uint8_t* d = &o.px[(static_cast<size_t>(m.y0 - y0 + j) * static_cast<size_t>(o.w) + static_cast<size_t>(m.x0 - x0)) * 4];
            for (int x = 0; x < m.w; ++x, ++s, d += 4) {
                if (!*s) continue;
                const uint32_t a = coat.most == 255 && coat.gain == 1 ? *s : std::min(255u, *s * coat.gain) * coat.most / 255u, not_ = 255 - a;
                if (coat.faded) {
                    const float t = std::max(0.f, std::min(1.f, base + alongX * (static_cast<float>(m.x0 + x) + 0.5f) + alongY * (static_cast<float>(m.y0 + j) + 0.5f)));
                    for (int q = 0; q < 3; ++q) { const uint32_t v = static_cast<uint32_t>(static_cast<float>(c[q]) + (static_cast<float>(to[q]) - static_cast<float>(c[q])) * t + 0.5f); d[q] = static_cast<uint8_t>((v * a + d[q] * not_ + 127) / 255); }
                    d[3] = static_cast<uint8_t>((255 * a + d[3] * not_ + 127) / 255);
                    continue;
                }
                for (int q = 0; q < 4; ++q) d[q] = static_cast<uint8_t>((c[q] * a + d[q] * not_ + 127) / 255);
            }
        }
    }
    return o;
}

}  // namespace studio::text
