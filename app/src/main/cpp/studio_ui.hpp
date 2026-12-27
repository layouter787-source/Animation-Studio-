// Interface do estúdio em C++: a do desenho original (barra da linha do tempo, painel de ferramentas, pegas azuis para os
// mover e a aba que abre as camadas), com as mesmas medidas em dp e as mesmas cores. Desenha-se por cima do buffer final da
// janela, nunca no buffer da folha.
//
//   barra:  menu e ⋮ | nomes das camadas | frames | câmara e ajustar / Studio e referência
//   painel: cor | pincel borracha | laço novo-frame | desfazer refazer | reproduzir | anterior seguinte
#pragma once
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>
#include "studio_app.hpp"
#include "studio_font.hpp"
#include "studio_icon.hpp"
#include "studio_brushlist.hpp"
#include "studio_colors.hpp"
#include "studio_library.hpp"

namespace studio::ui {

struct Box {
    float x = 0, y = 0, w = 0, h = 0;
    bool has(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; }
    Box inset(float d) const { return Box{x + d, y + d, w - 2 * d, h - 2 * d}; }
};

/** Cores (0xAARRGGBB) do tema cinzento. */
namespace theme {
constexpr uint32_t kBar = 0xFF3C4149u, kCell = 0xFF4F545Bu, kOutline = 0xFF666A71u, kActive = 0xFF585D64u, kAccent = 0xFFC8CCD4u,
                   kInk = 0xFFF1F2F5u, kWhite = 0xFFFFFFFFu, kDim = 0x80A9ADB4u, kBlue = 0xFF6E96FFu, kDark = 0xFF1B1E24u;
}

/** Ícones Material (Apache 2.0), numa grelha 24 x 24, preenchidos com a regra não-zero. */
namespace path {
constexpr const char* kBrush = "M7 14c-1.66 0-3 1.34-3 3 0 1.31-1.16 2-2 2 .92 1.22 2.49 2 4 2 2.21 0 4-1.79 4-4 0-1.66-1.34-3-3-3zm13.71-9.37l-1.34-1.34c-.39-.39-1.02-.39-1.41 0L9 12.25 11.75 15l8.96-8.96c.39-.39.39-1.02 0-1.41z";
constexpr const char* kUndo = "M12.5 8c-2.65 0-5.05.99-6.9 2.6L2 7v9h9l-3.62-3.62c1.39-1.16 3.16-1.88 5.12-1.88 3.54 0 6.55 2.31 7.6 5.5l2.37-.78C21.08 11.03 17.15 8 12.5 8z";
constexpr const char* kRedo = "M18.4 10.6C16.55 8.99 14.15 8 11.5 8c-4.65 0-8.58 3.03-9.96 7.22L3.9 16c1.05-3.19 4.05-5.5 7.6-5.5 1.95 0 3.73.72 5.12 1.88L13 16h9V7l-3.6 3.6z";
constexpr const char* kSearch = "M15.5 14h-.79l-.28-.27C15.41 12.59 16 11.11 16 9.5 16 5.91 13.09 3 9.5 3S3 5.91 3 9.5 5.91 16 9.5 16c1.61 0 3.09-.59 4.23-1.57l.27.28v.79l5 4.99L20.49 19l-4.99-5zm-6 0C7.01 14 5 11.99 5 9.5S7.01 5 9.5 5 14 7.01 14 9.5 11.99 14 9.5 14z";
constexpr const char* kClose = "M19 6.41L17.59 5 12 10.59 6.41 5 5 6.41 10.59 12 5 17.59 6.41 19 12 13.41 17.59 19 19 17.59 13.41 12z";
constexpr const char* kBackspace = "M22 3H7c-.69 0-1.23.35-1.59.88L0 12l5.41 8.11c.36.53.9.89 1.59.89h15c1.1 0 2-.9 2-2V5c0-1.1-.9-2-2-2zm-3 12.59L17.59 17 14 13.41 10.41 17 9 15.59 12.59 12 9 8.41 10.41 7 14 10.59 17.59 7 19 8.41 15.41 12 19 15.59z";
constexpr const char* kPlay = "M8 5v14l11-7z";
constexpr const char* kPause = "M6 19h4V5H6v14zm8-14v14h4V5h-4z";
constexpr const char* kAdd = "M19 13h-6v6h-2v-6H5v-2h6V5h2v6h6v2z";
constexpr const char* kVideocam = "M17 10.5V7c0-.55-.45-1-1-1H4c-.55 0-1 .45-1 1v10c0 .55.45 1 1 1h12c.55 0 1-.45 1-1v-3.5l4 4v-11l-4 4z";
constexpr const char* kFit = "M17 4h3c1.1 0 2 .9 2 2v2h-2V6h-3V4zM4 8V6h3V4H4c-1.1 0-2 .9-2 2v2h2zm16 8v2h-3v2h3c1.1 0 2-.9 2-2v-2h-2zM7 18H4v-2H2v2c0 1.1.9 2 2 2h3v-2zM18 8H6v8h12V8z";
constexpr const char* kMovie = "M18 4l2 4h-3l-2-4h-2l2 4h-3l-2-4H8l2 4H7L5 4H4c-1.1 0-1.99.9-1.99 2L2 18c0 1.1.9 2 2 2h16c1.1 0 2-.9 2-2V4h-4z";
constexpr const char* kImage = "M21 19V5c0-1.1-.9-2-2-2H5c-1.1 0-2 .9-2 2v14c0 1.1.9 2 2 2h14c1.1 0 2-.9 2-2zM8.5 13.5l2.5 3.01L14.5 12l4.5 6H5l3.5-4.5z";
constexpr const char* kMore = "M12 8c1.1 0 2-.9 2-2s-.9-2-2-2-2 .9-2 2 .9 2 2 2zm0 2c-1.1 0-2 .9-2 2s.9 2 2 2 2-.9 2-2-.9-2-2-2zm0 6c-1.1 0-2 .9-2 2s.9 2 2 2 2-.9 2-2-.9-2-2-2z";
}  // namespace path

/** Formas já rasterizadas, pelo conteúdo dos polígonos: a interface quase não muda entre imagens, por isso só se mistura. */
struct MaskCache {
    std::unordered_map<uint64_t, raster::Mask> map;
    size_t bytes = 0;
    const raster::Mask& get(const std::vector<float>& p, int w, int h) {
        uint64_t k = 1469598103934665603ull ^ (static_cast<uint64_t>(w) << 32) ^ static_cast<uint64_t>(h);
        for (const float v : p) {
            uint32_t u;
            std::memcpy(&u, &v, sizeof u);
            k = (k ^ u) * 1099511628211ull;
        }
        const auto it = map.find(k);
        if (it != map.end()) return it->second;
        if (bytes > (size_t{8} << 20) || map.size() > 1024) { map.clear(); bytes = 0; }
        raster::Mask m = raster::fillNonZero(p, w, h);
        bytes += m.cov.size();
        return map.emplace(k, std::move(m)).first->second;
    }
};

/** Pintura sobre o buffer RGBA da janela, com recorte. */
class Painter {
public:
    Painter(uint8_t* p, int stride, int w, int h, MaskCache* cache) : p_(p), stride_(stride), w_(w), h_(h), cache_(cache) { unclip(); }
    void clip(const Box& b) {
        cx0_ = std::max(0, static_cast<int>(std::floor(b.x))); cy0_ = std::max(0, static_cast<int>(std::floor(b.y)));
        cx1_ = std::min(w_, static_cast<int>(std::ceil(b.x + b.w))); cy1_ = std::min(h_, static_cast<int>(std::ceil(b.y + b.h)));
    }
    void unclip() { cx0_ = cy0_ = 0; cx1_ = w_; cy1_ = h_; }

    /** [argb2]: se diferente, a cor passa em degradê vertical de [argb] (em cima) para [argb2] (em baixo). */
    void mask(const raster::Mask& m, uint32_t argb, uint32_t argb2 = 0) {
        const int y0 = std::max(m.y0, cy0_), y1 = std::min(m.y0 + m.h, cy1_);
        const int x0 = std::max(m.x0, cx0_), x1 = std::min(m.x0 + m.w, cx1_);
        for (int y = y0; y < y1; ++y) {
            const uint32_t c = argb2 ? mix(argb, argb2, m.h > 1 ? static_cast<float>(y - m.y0) / (m.h - 1) : 0.f) : argb;
            const uint8_t* cov = m.cov.data() + static_cast<size_t>(y - m.y0) * m.w + (x0 - m.x0);
            uint8_t* d = p_ + static_cast<size_t>(y) * stride_ + static_cast<size_t>(x0) * 4;
            const bool solid = (c >> 24) == 255;
            const uint8_t rgba[4] = {static_cast<uint8_t>(c >> 16), static_cast<uint8_t>(c >> 8), static_cast<uint8_t>(c), 255};
            for (int x = x0; x < x1; ++x, ++cov, d += 4) {
                if (*cov == 255 && solid) std::memcpy(d, rgba, 4);
                else if (*cov) blend(d, c, *cov);
            }
        }
    }
    /** Uma amostra com tom: cada píxel tem a sua cor de [colors]. */
    void mask(const raster::Mask& m, const tone::Palette& colors) {
        const int y0 = std::max(m.y0, cy0_), y1 = std::min(m.y0 + m.h, cy1_), x0 = std::max(m.x0, cx0_), x1 = std::min(m.x0 + m.w, cx1_);
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x) {
                const size_t i = static_cast<size_t>(y - m.y0) * m.w + (x - m.x0);
                if (!m.cov[i]) continue;
                const uint8_t* c = colors.rgb[m.tone[i]];
                blend(p_ + static_cast<size_t>(y) * stride_ + static_cast<size_t>(x) * 4, 0xFF000000u | static_cast<uint32_t>(c[0] << 16 | c[1] << 8 | c[2]), m.cov[i]);
            }
    }
    void polys(const std::vector<float>& p, uint32_t argb, uint32_t argb2 = 0) { mask(cache_->get(p, w_, h_), argb, argb2); }

    /** Retângulo de cantos redondos como polígono; [reverse] inverte o sentido (para fazer um buraco). */
    static void rrectPoly(std::vector<float>& out, const Box& b, float r, bool reverse = false) {
        r = std::max(0.f, std::min(r, std::min(b.w, b.h) * 0.5f));
        const int seg = std::max(4, static_cast<int>(std::ceil(std::sqrt(r) * 2.5f)));
        std::vector<float> pts;
        const float cx[4] = {b.x + b.w - r, b.x + b.w - r, b.x + r, b.x + r}, cy[4] = {b.y + r, b.y + b.h - r, b.y + b.h - r, b.y + r};
        for (int k = 0; k < 4; ++k)
            for (int i = 0; i <= seg; ++i) {
                const float a = (k * 90 + 90.f * i / seg - 90.f) * 3.14159265f / 180.f;
                pts.push_back(cx[k] + r * std::cos(a));
                pts.push_back(cy[k] + r * std::sin(a));
            }
        const size_t n = pts.size() / 2;
        out.push_back(static_cast<float>(n));
        for (size_t i = 0; i < n; ++i) {
            const size_t j = reverse ? n - 1 - i : i;
            out.push_back(pts[2 * j]);
            out.push_back(pts[2 * j + 1]);
        }
    }
    void rrect(const Box& b, float r, uint32_t argb) {
        std::vector<float> p;
        rrectPoly(p, b, r);
        polys(p, argb);
    }
    void border(const Box& b, float r, float width, uint32_t argb, uint32_t argb2 = 0) {
        std::vector<float> p;
        rrectPoly(p, b, r);
        rrectPoly(p, b.inset(width), r - width, true);
        polys(p, argb, argb2);
    }
    void circle(float x, float y, float r, uint32_t argb) { rrect(Box{x - r, y - r, 2 * r, 2 * r}, r, argb); }

    /** Ícone de grelha 24 x 24 centrado em [b]. */
    void icon(const char* d, const Box& b, float size, uint32_t argb) {
        const float k = size / 24.f, ox = b.x + (b.w - size) * 0.5f, oy = b.y + (b.h - size) * 0.5f;
        std::vector<float> p;
        for (const icon::Polyline& l : icon::parse(d, 0.02f)) {
            if (l.xy.size() < 6) continue;
            p.push_back(static_cast<float>(l.xy.size() / 2));
            for (size_t i = 0; i + 1 < l.xy.size(); i += 2) { p.push_back(ox + l.xy[i] * k); p.push_back(oy + l.xy[i + 1] * k); }
        }
        polys(p, argb);
    }
    /** Linha com pontas redondas. */
    void line(float ax, float ay, float bx, float by, float width, uint32_t argb) {
        std::vector<float> p;
        stroke::detail::lineStroke(p, {{ax, ay}, {bx, by}}, width);
        polys(p, argb);
    }
    /** Texto com o peso médio (o contorno repetido um nada ao lado). */
    void text(const font::Font& f, const std::string& s, float x, float baseline, float size, uint32_t argb) {
        std::vector<float> p;
        f.outline(s, x, baseline, size, &p);
        f.outline(s, x + size * 0.022f, baseline, size, &p);
        polys(p, argb);
    }
    /**
     * Miniatura numa célula de qualquer largura: a imagem vê-se inteira, com as proporções certas, centrada sobre branco. Se a
     * célula é mais estreita do que a imagem, reduz-se por média das áreas (nunca se estica nem se corta).
     */
    void thumbnail(const std::vector<uint8_t>& rgba, int iw, int ih, const Box& b, float r) {
        const int dw = std::max(1, std::min(iw, static_cast<int>(std::lround(b.w))));
        const int dh = std::max(1, static_cast<int>(std::lround(static_cast<float>(ih) * dw / iw)));
        const int cw = std::max(1, static_cast<int>(std::lround(b.w))), ch = std::max(1, static_cast<int>(std::lround(b.h)));
        std::vector<uint8_t> cell(static_cast<size_t>(cw) * ch * 4, 255);
        const int ox = (cw - dw) / 2, oy = (ch - dh) / 2;
        const float kx = static_cast<float>(iw) / dw, ky = static_cast<float>(ih) / dh;
        for (int y = 0; y < dh; ++y) {
            if (y + oy < 0 || y + oy >= ch) continue;
            const float v0 = y * ky, v1 = std::min<float>(static_cast<float>(ih), v0 + ky);
            for (int x = 0; x < dw; ++x) {
                const float u0 = x * kx, u1 = std::min<float>(static_cast<float>(iw), u0 + kx);
                float sum[3] = {0, 0, 0}, area = 0;
                for (int sy = static_cast<int>(v0); sy < ih && sy < v1; ++sy)
                    for (int sx = static_cast<int>(u0); sx < iw && sx < u1; ++sx) {
                        const float a = (std::min(u1, sx + 1.f) - std::max(u0, static_cast<float>(sx))) * (std::min(v1, sy + 1.f) - std::max(v0, static_cast<float>(sy)));
                        const uint8_t* q = &rgba[(static_cast<size_t>(sy) * iw + sx) * 4];
                        for (int k = 0; k < 3; ++k) sum[k] += q[k] * a;
                        area += a;
                    }
                if (area <= 0) continue;
                uint8_t* d = &cell[(static_cast<size_t>(y + oy) * cw + x + ox) * 4];
                for (int k = 0; k < 3; ++k) d[k] = static_cast<uint8_t>(std::min(255.f, sum[k] / area + 0.5f));
            }
        }
        image(cell, cw, ch, b, r);
    }
    /** Píxeis 0xAARRGGBB (não premultiplicados), um para um, com o canto em (x, y). */
    void pixels(const std::vector<uint32_t>& argb, int w, int h, int x, int y) {
        for (int j = std::max(0, cy0_ - y); j < std::min(h, cy1_ - y); ++j)
            for (int i = std::max(0, cx0_ - x); i < std::min(w, cx1_ - x); ++i)
                blend(p_ + static_cast<size_t>(y + j) * stride_ + static_cast<size_t>(x + i) * 4, argb[static_cast<size_t>(j) * w + i], 255);
    }
    /** Imagem RGBA opaca com cantos redondos. */
    void image(const std::vector<uint8_t>& rgba, int iw, int ih, const Box& b, float r) {
        std::vector<float> p;
        rrectPoly(p, b, r);
        const raster::Mask& m = cache_->get(p, w_, h_);
        const int bx = static_cast<int>(std::lround(b.x)), by = static_cast<int>(std::lround(b.y));
        for (int y = std::max(m.y0, cy0_); y < std::min(m.y0 + m.h, cy1_); ++y)
            for (int x = std::max(m.x0, cx0_); x < std::min(m.x0 + m.w, cx1_); ++x) {
                const int sx = std::max(0, std::min(iw - 1, x - bx)), sy = std::max(0, std::min(ih - 1, y - by));
                const uint8_t* q = &rgba[(static_cast<size_t>(sy) * iw + sx) * 4];
                const uint32_t c = 0xFF000000u | (uint32_t{q[0]} << 16) | (uint32_t{q[1]} << 8) | q[2];
                const int cov = m.cov[static_cast<size_t>(y - m.y0) * m.w + (x - m.x0)];
                if (cov) blend(p_ + static_cast<size_t>(y) * stride_ + static_cast<size_t>(x) * 4, c, cov);
            }
    }

private:
    static uint32_t mix(uint32_t a, uint32_t b, float t) {
        uint32_t o = 0;
        for (int s = 0; s < 32; s += 8) {
            const float u = static_cast<float>((a >> s) & 255), v = static_cast<float>((b >> s) & 255);
            o |= static_cast<uint32_t>(std::lround(u + (v - u) * t)) << s;
        }
        return o;
    }
    static void blend(uint8_t* px, uint32_t argb, int cov) {
        const int a = static_cast<int>(((argb >> 24) & 255) * static_cast<uint32_t>(cov) / 255);
        if (a <= 0) return;
        const int r = (argb >> 16) & 255, g = (argb >> 8) & 255, b = argb & 255;
        px[0] = static_cast<uint8_t>((r * a + px[0] * (255 - a) + 127) / 255);
        px[1] = static_cast<uint8_t>((g * a + px[1] * (255 - a) + 127) / 255);
        px[2] = static_cast<uint8_t>((b * a + px[2] * (255 - a) + 127) / 255);
        // o alfa também se mistura: sobre fundo opaco fica 255; sobre uma camada vazia (GPU) sai a interface premultiplicada
        px[3] = static_cast<uint8_t>(a + (px[3] * (255 - a) + 127) / 255);
    }
    uint8_t* p_;
    int stride_, w_, h_;
    MaskCache* cache_;
    int cx0_ = 0, cy0_ = 0, cx1_ = 0, cy1_ = 0;
};

enum class Btn : int {
    None, Blank, Menu, More, Layer, LayerGrip, Frame, Hold, Camera, Fit, Studio, Reference, BarTab, Expand,
    PanelTab, Swatch, Brush, Eraser, Lasso, AddFrame, Undo, Redo, Play, Prev, Next, Item, Slider, OpenLibrary, Category, BrushItem, Swallow,
    LibraryTab, Search, SearchClear, Key, KeepBrush, MyBrush, ForgetBrush,
    ColorTab, Wheel, ColorBack, KeepColor, RecentColor, MyColor, Picked
};
/** As três vistas da biblioteca. */
enum class LibraryTab : int { All, Recent, Mine };
/** As vistas da cor. */
enum class ColorTab : int { Wheel, Hsb, Rgb, Palettes };
enum class Popup : int { None, LayerMenu, FrameMenu, Colors, Size, Onion, Library, LayerProps, Rename };

struct Hit {
    Btn b = Btn::None;
    int layer = -1, frame = -1;
    bool operator==(const Hit& o) const { return b == o.b && layer == o.layer && frame == o.frame; }
};

class Ui {
public:
    float density = 2.f;        // píxeis por dp
    bool timelineBottom = false;  // barra em baixo (arrasta-se pela pega)
    bool toolsRight = false;      // painel à direita
    static constexpr float kMinSize = 0.3f, kMaxSize = 100.f;
    static constexpr int64_t kLongPressMs = 420, kToastMs = 1600;
    /** Largura (dp) de cada frame na linha do tempo: dois dedos na barra esticam ou comprimem. Não muda o número de frames. */
    static constexpr float kCellMin = 14.f, kCellDefault = 41.f, kCellMax = 96.f;
    float frameWidth = kCellDefault;

    bool loadFont(const std::string& path) { return font_.load(path); }
    void layout(int w, int h, float insetTop = 0.f, float insetBottom = 0.f) {
        w_ = w; h_ = h; insetTop_ = insetTop; insetBottom_ = insetBottom;
    }
    /** Espaço que a barra (recolhida) ocupa em cima ou em baixo; a folha ajusta-se fora dele. */
    float topReserve() const { return timelineBottom ? insetTop_ : insetTop_ + dp(79); }
    float bottomReserve() const { return timelineBottom ? insetBottom_ + dp(79) : insetBottom_; }
    void fit(app::Session& S) const { S.fitView(dp(8), bottomReserve(), topReserve()); }

    Popup popup() const { return popup_; }
    bool popoverOpen() const { return popup_ != Popup::None; }
    bool holding() const { return ptr_ >= 0; }
    /** Há algo que muda com o tempo (um aviso para apagar). */
    bool busy() const { return !toast_.empty(); }
    /** Há mais para mostrar já na próxima imagem: amostras de pincéis por fazer (poucas de cada vez, para nada parar) ou a lista a deslizar. */
    bool pending() const { return (pending_ && popup_ == Popup::Library) || settling_; }
    /** Está uma camada levantada, à espera de lugar. */
    bool lifting() const { return lifted_ >= 0; }
    bool expanded() const { return expanded_; }
    /** Os pincéis usados há pouco e os guardados: vivem num ficheiro à parte ([brushlist::save]). */
    brushlist::Lists penLists, rubberLists;
    const std::string& query() const { return query_; }
    /** As cores usadas há pouco e as guardadas: vivem num ficheiro à parte ([colors::save]). */
    colors::Lists inks;
    /** Onde está um comando (para os testes). */
    Box boxOf(const app::Session& S, Btn b, int layer = -1, int frame = -1) const {
        const Layout L = arrange(S);
        for (const Zone& z : L.zones)
            if (z.hit.b == b && (layer < 0 || z.hit.layer == layer) && (frame < 0 || z.hit.frame == frame)) return z.box;
        return {};
    }

    /** Devolve true se há algo novo a desenhar (toque longo, aviso que expira). */
    bool tick(app::Session& S, int64_t tMs) {
        bool redraw = false;
        S.dp = density;
        const float dt = static_cast<float>(std::max<int64_t>(0, std::min<int64_t>(50, tMs - tickT_)));
        tickT_ = tMs;
        if (ptr_ >= 0 && !dragging_ && !longDone_ && tMs - downT_ >= kLongPressMs && (down_.b == Btn::Layer || down_.b == Btn::LayerGrip)) {
            longDone_ = true;
            lift(S, down_.layer);
            redraw = true;
        }
        if (lifted_ >= 0) redraw = carry(S, dt) || redraw;
        else if (settling_) settle(dt);
        if (S.takeMissed()) { say("O laço não apanhou nada", tMs); redraw = true; }
        if (S.takeRefused()) { say("A camada está escondida", tMs); redraw = true; }
        if (ptr_ >= 0 && !dragging_ && !longDone_ && tMs - downT_ >= kLongPressMs && (down_.b == Btn::Brush || down_.b == Btn::Eraser)) {
            longDone_ = true;
            S.tool = down_.b == Btn::Brush ? app::Tool::Pen : app::Tool::Eraser;
            popup_ = Popup::Size;
            redraw = true;
        }
        if (pending()) redraw = true;
        if (!toast_.empty() && tMs >= toastUntil_) { toast_.clear(); redraw = true; }
        return redraw;
    }

    /** Volta aos pincéis da última vez ("-" = os de base); um id desconhecido fica no de base. */
    void restoreBrushes(app::Session& S, const char* pen, float w, float o, const char* rubber, float ew, float eo) {
        const app::Tool was = S.tool;
        for (const bool er : {false, true}) {
            const library::Brush* b = library::find(er ? rubber : pen);
            S.tool = er ? app::Tool::Eraser : app::Tool::Pen;
            choose(S, b ? static_cast<int>(b - library::kBrushes) : -1);
            const float size = er ? ew : w, strength = er ? eo : o;
            if (size >= kMinSize && size <= kMaxSize) (er ? S.eraserWidth : S.width) = size;
            if (strength > 0.f && strength <= 1.f) (er ? S.eraserOpacity : S.opacity) = strength;
        }
        S.tool = was;
    }

    /** Mensagem curta em baixo, que desaparece sozinha ao fim de [ms]. */
    void announce(const std::string& text, int64_t tMs, int64_t ms) { toast_ = text; toastUntil_ = tMs + ms; }

    /** Toque. Devolve true se a interface consumiu o evento (a sessão não o vê). */
    bool touch(app::Session& S, int action, int id, float x, float y, int64_t tMs) {
        if (action == app::Down) {
            if (ptr_ >= 0 && down_.b == Btn::Key) release();  // escrever depressa: a tecla seguinte não espera que a anterior largue
            if (ptr_ >= 0) return startPinch(S, id, x, y);
            const Layout L = arrange(S);
            const Hit h = hitAt(L, x, y);
            if (popup_ != Popup::None && !L.popup.has(x, y)) {  // tocar fora fecha, sem desenhar
                if (popup_ == Popup::Rename) applyName(S);
                popup_ = Popup::None;
                endPick(S);
                if (h.b == Btn::None) { ptr_ = id; down_ = Hit{Btn::Blank}; downT_ = tMs; dragging_ = false; return true; }
            }
            if (h.b == Btn::None) return false;
            ptr_ = id; down_ = h; downT_ = tMs; dragging_ = false; longDone_ = false;
            dx0_ = lx_ = x; dy0_ = ly_ = y; acc_ = 0.f;
            if (h.b == Btn::Layer || h.b == Btn::LayerGrip) { settling_ = false; vspeed_ = 0.f; moveT_ = tMs; }  // o dedo pára a lista
            pickFrom_ = S.color;
            if (h.b == Btn::Slider) slide(S, L, h, x);
            if (h.b == Btn::Wheel) { onRing_ = ringAt(L, x, y); pick(S, L, x, y); }
            if (h.b == Btn::Hold) holdBarX_ = L.bar.x;
            if (h.b == Btn::Key) type(S, h.frame);
            return true;
        }
        if (id != ptr_ && id != ptr2_) return false;
        if (action == app::Cancel) {
            if (popup_ == Popup::Colors && (down_.b == Btn::Wheel || down_.b == Btn::Slider)) S.color = pickFrom_;
            S.endOpacity(false); seenLayer_ = -1; release(); return true; }
        if (ptr2_ >= 0) { pinch(S, action, id, x, y); return true; }
        if (!dragging_ && std::hypot(x - dx0_, y - dy0_) > dp(8)) dragging_ = true;
        if (action == app::Move) {
            if (dragging_) { drag(S, x, y, tMs); lx_ = x; ly_ = y; }  // até passar a folga, o último ponto é o do toque
            return true;
        }
        Hit d = down_;
        const bool dragged = dragging_, longDone = longDone_;
        if (dragged) drop(S, x, y, tMs);
        if (d.b == Btn::Slider) S.endOpacity(true);
        if (lifted_ >= 0) seenLayer_ = -1;  // a lista fecha-se: volta a mostrar a camada que se moveu
        release();
        if (!dragged && !longDone) {
            const Layout now = arrange(S);
            if (d.b == Btn::Hold) {  // um toque simples na zona da pega vale o que está por baixo (o frame)
                d = hitAt(now, x, y, Btn::Hold);
                if (d.b != Btn::None) tap(S, d, x, tMs);
            } else if (hitAt(now, x, y) == d) {
                tap(S, d, x, tMs);
            }
            endPick(S);
        }
        return true;
    }

    /**
     * Um segundo dedo pousou na folha logo a seguir a um dedo num botão: é um zoom em que o primeiro caiu na interface.
     * Larga o botão (não o aciona) e devolve onde está esse dedo, para quem chama começar o zoom com os dois.
     */
    bool yieldToCanvas(app::Session& S, float x, float y, int64_t tMs, int* id, float* px, float* py) {
        if (ptr_ < 0 || ptr2_ >= 0 || dragging_ || longDone_ || down_.b == Btn::Swallow || tMs - downT_ > kPinchJoinMs) return false;
        const Layout L = arrange(S);
        if (hitAt(L, x, y).b != Btn::None || (popup_ != Popup::None && L.popup.has(x, y))) return false;
        *id = ptr_; *px = lx_; *py = ly_;
        release();
        return true;
    }
    static constexpr int64_t kPinchJoinMs = 300;

    /** Desenha a interface por cima de dst (RGBA). */
    void draw(uint8_t* dst, int stride, app::Session& S) {
        if (w_ < 1 || !S.isOpen()) return;
        follow(S);
        if (!S.gpu()) marks::paint(dst, stride, w_, h_, S.marks());  // com a GPU é ela que as pinta
        const Layout L = arrange(S);
        Painter g(dst, stride, w_, h_, &masks_);
        drawExpandTab(g, L);
        drawBar(g, S, L);
        drawPanel(g, S, L);
        drawPicked(g, L);
        if (dragging_ && down_.b == Btn::Hold) drawHoldBubble(g, S, L);
        if (popup_ != Popup::None) drawPopup(g, S, L);
        if (dragging_ && down_.b == Btn::Swatch) {
            g.circle(lx_, ly_ - dp(24), dp(17), theme::kInk);
            g.circle(lx_, ly_ - dp(24), dp(15), S.color | 0xFF000000u);
        }
        if (!toast_.empty()) {
            const float ts = dp(12), tw = font_.width(toast_, ts) + dp(24);
            const Box b{(w_ - tw) * 0.5f, h_ - bottomReserve() - dp(48), tw, dp(32)};
            card(g, b, dp(16));
            g.text(font_, toast_, b.x + dp(12), b.y + b.h * 0.5f + ts * 0.36f, ts, theme::kInk);
        }
    }

private:
    struct Zone { Box box; Hit hit; };
    struct Layout {
        Box bar, names, strip, panel, barTab, panelTab, expand, popup, picked;
        std::vector<Zone> zones;  // por ordem de desenho: a última ganha o toque
        std::vector<float> y;     // onde começa a linha de cada camada (de baixo para cima)
        int rows = 2, frames = 1;
    };
    struct Thumb { uint32_t version = 0; int w = 0, h = 0; bool empty = true; std::vector<uint8_t> px; };

    float dp(float v) const { return v * density; }
    /** Largura de um frame na fita, em píxeis inteiros (todas as células ficam iguais). */
    float cellW() const { return std::round(dp(std::max(kCellMin, std::min(kCellMax, frameWidth)))); }

    /** Frames comprimidos: a pega não cabe dentro da célula e assenta logo a seguir, com este espaço no fim da fita. */
    float gripPad() const { return cellW() < dp(28) ? dp(10) : 0.f; }
    float gripWidth(const app::Session& S) const {
        if (gripPad() > 0 && S.holdEnd() + 1 < S.length()) return dp(6);
        return std::max(dp(10), std::min(dp(14), cellW() * 0.55f));
    }
    float maxScroll(int frames, float stripW) const { return std::max(0.f, frames * cellW() + gripPad() - stripW); }

    // ---------- dois dedos na linha do tempo ----------
    bool startPinch(app::Session& S, int id, float x, float y) {
        if (ptr2_ >= 0 || id == ptr_) return false;
        const bool onStrip = down_.b == Btn::Frame || down_.b == Btn::Blank || (down_.b == Btn::Hold && !dragging_);
        if (!onStrip) return false;
        const Layout L = arrange(S);
        const Box area{L.bar.x, L.bar.y - dp(24), L.bar.w, L.bar.h + dp(48)};
        if (!area.has(x, y) || !area.has(dx0_, dy0_)) return false;
        ptr2_ = id;
        x2_ = x;
        pinchSpan_ = std::max(dp(24), std::fabs(x2_ - lx_));
        pinchCell_ = frameWidth;
        pinchFrame_ = ((lx_ + x2_) * 0.5f - L.strip.x + scroll_) / cellW();
        return true;
    }
    /** Os dedos afastam ou juntam os frames; o frame que está entre eles acompanha-os (também serve para deslizar). */
    void pinch(app::Session& S, int action, int id, float x, float y) {
        if (action == app::Up) {  // o dedo que fica já não toca em nada: espera que saia
            if (id == ptr_) { ptr_ = ptr2_; lx_ = x2_; }
            ptr2_ = -1;
            down_ = Hit{Btn::Swallow};
            dragging_ = true;
            return;
        }
        if (id == ptr_) { lx_ = x; ly_ = y; } else x2_ = x;
        frameWidth = std::max(kCellMin, std::min(kCellMax, pinchCell_ * std::max(dp(24), std::fabs(x2_ - lx_)) / pinchSpan_));
        const Layout L = arrange(S);
        scroll_ = pinchFrame_ * cellW() - ((lx_ + x2_) * 0.5f - L.strip.x);
        scroll_ = std::max(0.f, std::min(scroll_, maxScroll(L.frames, L.strip.w)));
    }

    // ---------- lista de camadas ----------
    /** Linhas à vista; com uma camada levantada a lista abre-se, para se ver onde pousar. */
    int rowsFor(const app::Session& S) const { return std::max(1, std::min(S.layerCount(), expanded_ || lifted_ >= 0 ? 5 : 2)); }
    float rowH() const { return dp(33); }
    float listAt(const app::Session& S, float v) const { return std::max(0.f, std::min(v, static_cast<float>(S.layerCount() - rowsFor(S)) * rowH())); }

    void lift(app::Session& S, int layer) {
        if (S.layerCount() < 2 || S.layerId(layer) < 0 || layer < 0) return;
        const Layout L = arrange(S);
        S.setLayer(layer);
        carried_ = false;
        grab_ = dy0_ - L.y[static_cast<size_t>(layer)];
        lifted_ = S.layerId(layer);
        vpos_ = listAt(S, vpos_);
        glide_.clear();
        for (int i = 0; i < S.layerCount(); ++i) glide_[S.layerId(i)] = static_cast<float>(S.layerCount() - 1 - i);
    }
    /** Lugar (0 = em cima) por baixo do dedo. Ao abrir-se, a lista pode mudar debaixo dele: até andar meia linha, é o de onde saiu. */
    int liftSlot(const app::Session& S, float top) const {
        const int n = S.layerCount();
        if (!carried_) return n - 1 - S.indexOfLayer(lifted_);
        return std::max(0, std::min(n - 1, static_cast<int>(std::floor((ly_ - top + vpos_) / rowH()))));
    }
    /** Com a camada na mão: a lista rola junto à beira e as outras chegam-se para dar lugar. */
    bool carry(app::Session& S, float dt) {
        const int n = S.layerCount(), from = S.indexOfLayer(lifted_);
        if (from < 0) { lifted_ = -1; return true; }
        const Layout L = arrange(S);
        bool moved = false;
        if (carried_) {
            const float edge = dp(14), above = L.names.y + edge - ly_, below = ly_ - (L.names.y + L.names.h - edge);
            const float push = above > 0 ? -above : below > 0 ? below : 0.f;
            const float to = listAt(S, vpos_ + std::max(-1.5f, std::min(1.5f, push / edge)) * rowH() * 0.006f * dt);
            moved = to != vpos_;
            vpos_ = to;
        }
        const int slot = liftSlot(S, L.names.y), was = n - 1 - from;
        const float k = 1.f - std::exp(-dt / 55.f);
        for (int i = 0; i < n; ++i) {
            if (i == from) continue;
            int at = n - 1 - i;
            if (at > was) --at;
            if (at >= slot) ++at;
            float& y = glide_[S.layerId(i)];
            const float d = static_cast<float>(at) - y;
            if (d == 0.f) continue;
            y = std::fabs(d) < 0.01f ? static_cast<float>(at) : y + d * k;
            moved = true;
        }
        return moved;
    }
    /** Depois de largar, a lista segue o embalo e assenta numa linha certa. */
    void settle(float dt) {
        const float d = vgoal_ - vpos_;
        if (std::fabs(d) < 0.5f) { vpos_ = vgoal_; settling_ = false; return; }
        vpos_ += d * (1.f - std::exp(-dt / 85.f));
    }

    void applyName(app::Session& S) { S.renameLayer(S.layer(), name_); }

    Layout arrange(const app::Session& S) const {
        Layout L;
        if (!S.isOpen()) return L;
        const int n = S.layerCount();
        L.rows = rowsFor(S);
        L.frames = S.length();
        const float barH = dp(4 + 4) + std::max(2, L.rows) * dp(33) - dp(3);
        const float fixed = dp(4 + 30 + 3 + 92 + 3 + 3 + 63 + 4);
        // enquanto se arrasta a pega, a barra não se recentra (a pega fica debaixo do dedo) e cresce só para a direita
        const bool held = down_.b == Btn::Hold;
        const float room = held ? w_ - holdBarX_ - fixed - dp(8) : w_ - fixed - dp(16);
        const float stripW = std::max(dp(41), std::min(L.frames * cellW() + gripPad(), room));
        const float barW = fixed + stripW;
        const float off = dragging_ && down_.b == Btn::BarTab ? ly_ - dy0_ : 0.f;
        L.bar = Box{held ? holdBarX_ : (w_ - barW) * 0.5f, (timelineBottom ? h_ - insetBottom_ - dp(4) - barH : insetTop_ + dp(4)) + off, barW, barH};
        const Box& B = L.bar;
        auto add = [&](const Box& b, Btn t, int layer = -1, int frame = -1) { L.zones.push_back(Zone{b, Hit{t, layer, frame}}); };
        auto cell = [&](float x, float y) { return Box{x, y, dp(30), dp(30)}; };

        L.expand = Box{(w_ - dp(50)) * 0.5f, timelineBottom ? B.y - dp(13) : B.y + B.h - dp(1), dp(50), dp(14)};
        add(L.expand, Btn::Expand);
        add(B, Btn::Blank);
        add(cell(B.x + dp(4), B.y + dp(4)), Btn::Menu);
        add(cell(B.x + dp(4), B.y + dp(37)), Btn::More);
        L.names = Box{B.x + dp(37), B.y + dp(4), dp(92), L.rows * dp(33) - dp(3)};
        L.strip = Box{B.x + dp(132), B.y + dp(4), stripW, L.names.h};
        const int held_ = lifted_ >= 0 ? S.indexOfLayer(lifted_) : -1;
        const float at = listAt(S, vpos_);
        L.y.resize(static_cast<size_t>(n));
        for (int i = 0; i < n; ++i) {
            const auto g = held_ >= 0 ? glide_.find(S.layerId(i)) : glide_.end();
            const float row = g == glide_.end() ? static_cast<float>(n - 1 - i) : g->second;  // a camada de cima é a primeira linha
            L.y[static_cast<size_t>(i)] = std::round(L.names.y + row * rowH() - at);
        }
        if (held_ >= 0) L.y[static_cast<size_t>(held_)] = std::max(L.names.y, std::min(ly_ - grab_, L.names.y + L.names.h - dp(30)));
        auto line = [&](int layer) {
            const Box whole{L.names.x, L.y[static_cast<size_t>(layer)], dp(92), dp(30)}, b = inside(whole, L.names);
            if (b.h <= 0) return;
            add(b, Btn::Layer, layer);
            if (n > 1) add(Box{b.x + b.w - dp(24), b.y, dp(24), b.h}, Btn::LayerGrip, layer);
            const int len = static_cast<int>(const_cast<app::Session&>(S).project()->doc.layers[static_cast<size_t>(layer)].frames.size());
            for (int i = 0; i < len; ++i) {
                const float left = L.strip.x + i * cellW() + dp(1.5f) - scroll_;
                const float x0 = std::max(left, L.strip.x), x1 = std::min(left + cellW() - dp(3), L.strip.x + L.strip.w);
                if (x1 > x0) add(Box{x0, b.y, x1 - x0, b.h}, Btn::Frame, layer, i);
            }
        };
        for (int i = n - 1; i >= 0; --i) if (i != held_) line(i);
        if (held_ >= 0) line(held_);  // por cima das outras
        const float rx = L.strip.x + stripW + dp(3);
        add(cell(rx, B.y + dp(4)), Btn::Camera);
        add(cell(rx + dp(33), B.y + dp(4)), Btn::Fit);
        add(cell(rx, B.y + dp(37)), Btn::Studio);
        add(cell(rx + dp(33), B.y + dp(37)), Btn::Reference);
        // pega do fim da exposição, na linha da camada ativa
        const float mine = S.layer() < n ? L.y[static_cast<size_t>(S.layer())] : 0.f;
        if (!S.playing() && lifted_ < 0 && mine > L.names.y - dp(4) && mine < L.names.y + L.names.h - dp(26)) {
            // a pega assenta no fim da exposição; vê-se pequena, mas apanha-se numa zona do tamanho de um dedo
            const float end = L.strip.x + (S.holdEnd() + 1) * cellW() - scroll_;
            const float grip = gripWidth(S);
            // comprimidos: no último frame assenta logo a seguir; a meio fica fina, sobre a divisão, sem tapar nenhum
            const float gx = gripPad() <= 0 ? end - grip + dp(1) : S.holdEnd() + 1 >= S.length() ? end - dp(1) : end - grip * 0.5f;
            const Box h{gx, mine, grip, dp(30)};
            if (end > L.strip.x + dp(4) && end <= L.strip.x + L.strip.w + dp(2))
                add(Box{h.x + h.w * 0.5f - dp(20), h.y - dp(5), dp(40), dp(40)}, Btn::Hold, S.layer());
        }
        L.barTab = Box{B.x + B.w - dp(10), B.y + B.h * 0.5f - dp(16), dp(14), dp(32)};
        add(L.barTab, Btn::BarTab);

        // painel de ferramentas: centrado no espaço que a barra deixa
        const float pw = dp(71), ph = dp(203);
        const float areaTop = insetTop_ + (timelineBottom ? 0.f : dp(79)), areaBot = h_ - insetBottom_ - (timelineBottom ? dp(79) : 0.f);
        const float poff = dragging_ && down_.b == Btn::PanelTab ? lx_ - dx0_ : 0.f;
        L.panel = Box{(toolsRight ? w_ - dp(6) - pw : dp(6)) + poff, std::max(areaTop + dp(13), areaTop + (areaBot - areaTop - ph) * 0.5f), pw, ph};
        const Box& P = L.panel;
        add(P, Btn::Blank);
        auto row_ = [&](int i) { return P.y + dp(4) + i * dp(33); };
        add(cell(P.x + dp(20.5f), row_(0)), Btn::Swatch);
        const Btn left[5] = {Btn::Brush, Btn::Lasso, Btn::Undo, Btn::Play, Btn::Prev}, right[5] = {Btn::Eraser, Btn::AddFrame, Btn::Redo, Btn::None, Btn::Next};
        for (int i = 0; i < 5; ++i) {
            if (right[i] == Btn::None) { add(Box{P.x + dp(4), row_(i + 1), dp(63), dp(30)}, left[i]); continue; }
            add(cell(P.x + dp(4), row_(i + 1)), left[i]);
            add(cell(P.x + dp(37), row_(i + 1)), right[i]);
        }
        L.panelTab = Box{P.x + (P.w - dp(32)) * 0.5f, P.y - dp(13), dp(32), dp(14)};
        add(L.panelTab, Btn::PanelTab);

        // o que se pode fazer com o que o laço apanhou: ao lado do painel, só enquanto há alguma coisa para fazer
        if (S.tool == app::Tool::Lasso && !S.playing() && (S.picked() || S.canPaste())) {
            const bool some = S.picked();
            const int n = some ? kPickedCount - (S.canPaste() ? 0 : 1) : 1;
            const float w = dp(76), h = dp(5) + n * dp(33);
            L.picked = Box{toolsRight ? P.x - dp(6) - w : P.x + P.w + dp(6), P.y + (P.h - h) * 0.5f, w, h};
            add(L.picked, Btn::Blank);
            float y = L.picked.y + dp(4);
            for (int i = 0; i < kPickedCount; ++i) {
                if (i == kPaste ? !S.canPaste() : !some) continue;
                add(Box{L.picked.x + dp(4), y, w - dp(8), dp(30)}, Btn::Picked, -1, i);
                y += dp(33);
            }
        }

        if (popup_ != Popup::None) {
            const Box M = popupBox(L);
            L.popup = M;
            add(M, Btn::Blank);
            if (popup_ == Popup::Onion) {
                add(Box{M.x + dp(8), M.y + dp(36), M.w - dp(16), dp(36)}, Btn::Item, -1, 0);                    // ligar/desligar
                add(Box{M.x + dp(8), M.y + dp(96), M.w - dp(16), dp(32)}, Btn::Slider, 0);                      // anteriores
                add(Box{M.x + dp(8), M.y + dp(152), M.w - dp(16), dp(32)}, Btn::Slider, 1);                     // seguintes
                add(Box{M.x + M.w - dp(76), M.y + M.h - dp(44), dp(64), dp(34)}, Btn::Item, -1, 1);             // OK
            } else if (popup_ == Popup::LayerProps) {
                for (int i = 0; i < 5; ++i) add(Box{M.x + dp(4), M.y + dp(4) + i * dp(36) + (i > 1 ? dp(46) : 0.f), M.w - dp(8), dp(36)}, Btn::Item, -1, i);
                add(Box{M.x + dp(8), M.y + dp(94), M.w - dp(16), dp(30)}, Btn::Slider, 2);
            } else if (popup_ == Popup::Rename) {
                if (!name_.empty()) add(Box{M.x + M.w - dp(42), M.y + dp(8), dp(34), dp(34)}, Btn::SearchClear);
                eachKey(nameKeys(M), true, [&](int c, const Box& b) { add(b, Btn::Key, -1, c); });
            } else if (popup_ == Popup::LayerMenu || popup_ == Popup::FrameMenu)
                for (int i = 0; i < (popup_ == Popup::LayerMenu ? 3 : 2); ++i) add(Box{M.x + dp(4), M.y + dp(4) + i * dp(36), M.w - dp(8), dp(36)}, Btn::Item, -1, i);
            else if (popup_ == Popup::Colors)
                colorZones(M, add);
            else if (popup_ == Popup::Library)
                libraryZones(S, M, add);
            else {
                add(Box{M.x + dp(8), M.y + dp(8), M.w - dp(16), dp(34)}, Btn::OpenLibrary);
                add(Box{M.x + dp(8), M.y + dp(68), M.w - dp(16), dp(32)}, Btn::Slider, 0);
                add(Box{M.x + dp(8), M.y + dp(122), M.w - dp(16), dp(32)}, Btn::Slider, 1);
            }
        }
        return L;
    }

    Box popupBox(const Layout& L) const {
        float w = dp(190), h = dp(80);
        if (popup_ == Popup::Colors) { w = dp(214); h = dp(inks.recent.empty() ? 240 : 272); }
        if (popup_ == Popup::LayerMenu) h = dp(116);
        if (popup_ == Popup::Onion) {  // diálogo ao centro
            w = dp(300); h = dp(236);
            return Box{(w_ - w) * 0.5f, std::max(dp(4), (h_ - h) * 0.5f), w, h};
        }
        if (popup_ == Popup::Size) h = dp(160);
        if (popup_ == Popup::LayerProps) h = dp(234);
        if (popup_ == Popup::Rename) {  // ao centro, para o teclado caber inteiro
            w = std::min(w_ - dp(12), dp(356)); h = dp(8 + 34 + 6 + 5 * kKeyDp + 8);
            return Box{std::round((w_ - w) * 0.5f), std::round(std::max(dp(4), (h_ - h) * 0.5f)), w, h};
        }
        if (popup_ == Popup::Library) {
            const float tall = h_ - insetTop_ - insetBottom_;  // ao centro do ecrã, compacto
            w = std::min(w_ - dp(12), dp(356)); h = std::min(tall - dp(12), dp(296));
            return Box{std::round((w_ - w) * 0.5f), std::round(insetTop_ + (tall - h) * 0.5f), w, h};
        }
        const bool fromBar = popup_ == Popup::LayerMenu || popup_ == Popup::FrameMenu || popup_ == Popup::LayerProps;
        float x, y;
        if (fromBar) {
            x = popup_ == Popup::LayerMenu ? L.bar.x : popup_ == Popup::LayerProps ? L.names.x : L.strip.x;
            y = timelineBottom ? L.bar.y - h - dp(6) : L.bar.y + L.bar.h + dp(16);
        } else {
            x = toolsRight ? L.panel.x - w - dp(6) : L.panel.x + L.panel.w + dp(6);
            y = popup_ == Popup::Colors ? L.panel.y : L.panel.y + dp(37);
        }
        return Box{std::max(dp(4), std::min(x, w_ - w - dp(4))), std::max(dp(4), std::min(y, h_ - h - dp(4))), w, h};
    }

    static Hit hitAt(const Layout& L, float x, float y, Btn skip = Btn::None) {
        for (size_t i = L.zones.size(); i-- > 0;)
            if (L.zones[i].box.has(x, y) && (skip == Btn::None || L.zones[i].hit.b != skip)) return L.zones[i].hit;
        return {};
    }

    void release() { ptr_ = ptr2_ = -1; down_ = Hit{}; dragging_ = false; lifted_ = -1; glide_.clear(); }

    void drag(app::Session& S, float x, float y, int64_t tMs) {
        if (std::fabs(y - dy0_) > rowH() * 0.5f) carried_ = true;
        switch (down_.b) {
            case Btn::Frame: {  // arrastar os frames desliza a fita
                const Layout L = arrange(S);
                scroll_ = std::max(0.f, std::min(scroll_ - (x - lx_), maxScroll(L.frames, L.strip.w)));
                break;
            }
            case Btn::LayerGrip:  // pela pega a camada levanta-se logo
                if (lifted_ < 0) lift(S, down_.layer);
                break;
            case Btn::Layer: {  // deslizar os nomes rola as camadas (a menos que uma já esteja levantada)
                if (lifted_ >= 0) break;
                const float dy = ly_ - y;
                vpos_ = listAt(S, listAt(S, vpos_) + dy);
                vspeed_ = 0.5f * vspeed_ + 0.5f * dy / static_cast<float>(std::max<int64_t>(1, tMs - moveT_));
                moveT_ = tMs;
                break;
            }
            case Btn::Hold:
                acc_ += x - lx_;
                // muda quando o dedo passa de meio frame: responde logo e não treme
                while (acc_ >= cellW() * 0.6f) { S.holdStep(1); acc_ -= cellW(); }
                while (acc_ <= -cellW() * 0.6f) { S.holdStep(-1); acc_ += cellW(); }
                showEnd(S);
                break;
            case Btn::Slider: slide(S, arrange(S), down_, x); break;
            case Btn::Wheel: pick(S, arrange(S), x, y); break;
            case Btn::Category: case Btn::BrushItem: case Btn::MyBrush: case Btn::KeepBrush: case Btn::ForgetBrush: case Btn::Blank:
                if (popup_ == Popup::Library) scrollLibrary(S, down_.b == Btn::Category, ly_ - y);
                if (popup_ == Popup::Colors) scrollPalettes(ly_ - y);
                break;
            case Btn::Item: case Btn::MyColor: case Btn::KeepColor:
                if (popup_ == Popup::Colors) scrollPalettes(ly_ - y);
                break;
            case Btn::Expand: {
                const float dy = (y - dy0_) * (timelineBottom ? -1.f : 1.f);
                if (dy > dp(8)) expanded_ = true;
                if (dy < -dp(8)) expanded_ = false;
                break;
            }
            default: break;
        }
    }

    void drop(app::Session& S, float x, float y, int64_t tMs) {
        if (lifted_ >= 0) {
            ly_ = y;
            S.moveLayer(S.indexOfLayer(lifted_), S.layerCount() - 1 - liftSlot(S, arrange(S).names.y));
            return;
        }
        if (down_.b == Btn::Layer) {
            const float v = tMs - moveT_ > 60 ? 0.f : vspeed_;
            vgoal_ = listAt(S, std::round((vpos_ + v * 160.f) / rowH()) * rowH());
            settling_ = vgoal_ != vpos_;
            return;
        }
        if (down_.b == Btn::BarTab) {  // fica na borda mais próxima
            const bool bottom = (timelineBottom ? h_ - dp(40) : dp(40)) + (y - dy0_) > h_ * 0.5f;
            if (bottom != timelineBottom) { timelineBottom = bottom; fit(S); }
        } else if (down_.b == Btn::PanelTab) {
            toolsRight = (toolsRight ? w_ - dp(40) : dp(40)) + (x - dx0_) > w_ * 0.5f;
        } else if (down_.b == Btn::Swatch) {
            const Layout L = arrange(S);
            if (hitAt(L, x, y - dp(24)).b == Btn::None) S.bucketAt(x, y - dp(24));  // o ponto é o da bolha, acima do dedo
        }
    }

    void slide(app::Session& S, const Layout& L, const Hit& h, float x) {
        if (popup_ == Popup::Onion) {  // h.layer: 0 = anteriores, 1 = seguintes; h.frame não se usa
            const float x0 = L.popup.x + dp(24), x1 = L.popup.x + L.popup.w - dp(24);
            const float u = std::max(0.f, std::min(1.f, (x - x0) / std::max(1.f, x1 - x0)));
            (h.layer == 0 ? S.onionBefore : S.onionAfter) = static_cast<int>(std::lround(u * 3.f));
            return;
        }
        const float x0 = L.popup.x + dp(20), x1 = L.popup.x + L.popup.w - dp(20);
        const float u = std::max(0.f, std::min(1.f, (x - x0) / std::max(1.f, x1 - x0)));
        if (popup_ == Popup::Colors) { setChannel(S, h.layer, u); return; }
        if (h.layer == 2) { S.previewOpacity(S.layer(), std::max(5, static_cast<int>(std::lround(u * 100.f)))); return; }
        if (h.layer == 1) {
            (S.tool == app::Tool::Eraser ? S.eraserOpacity : S.opacity) = std::max(0.05f, std::round(u * 100.f) / 100.f);
            return;
        }
        const float v = std::round(kMinSize * std::pow(kMaxSize / kMinSize, u) * 10.f) / 10.f;
        (S.tool == app::Tool::Eraser ? S.eraserWidth : S.width) = v;
    }

    void say(const char* text, int64_t t) { toast_ = text; toastUntil_ = t + kToastMs; }

    void tap(app::Session& S, const Hit& h, float x, int64_t t) {
        (void)x;
        const bool twice = h.b == lastTap_ && t - lastTapT_ < 320;
        lastTap_ = h.b; lastTapT_ = t;
        switch (h.b) {
            case Btn::Menu: say("Menu: ainda por fazer", t); break;
            case Btn::Camera: say("Câmara: ainda por fazer", t); break;
            case Btn::Studio: say("Modo Studio: ainda por fazer", t); break;
            case Btn::Reference: say("Referência: ainda por fazer", t); break;
            case Btn::Lasso:
                S.tool = app::Tool::Lasso;
                if (twice) S.unpick();
                break;
            case Btn::Picked:
                if (h.frame == 0) S.duplicatePicked();
                else if (h.frame == 1) S.mirrorPicked();
                else if (h.frame == 2) { if (S.copyPicked()) say("Copiado: muda de frame e toca em Colar", t); }
                else if (h.frame == kPaste) S.paste();
                else S.erasePicked();
                break;
            case Btn::Fit: fit(S); break;
            case Btn::More: popup_ = Popup::LayerMenu; break;
            case Btn::Expand: expanded_ = !expanded_; seenLayer_ = -1; break;
            case Btn::Layer: case Btn::LayerGrip:
                if (S.layer() == h.layer) popup_ = Popup::LayerProps;
                else S.setLayer(h.layer);
                break;
            case Btn::Frame:
                if (S.layer() == h.layer && S.frame() == h.frame) popup_ = Popup::FrameMenu;
                else S.selectCell(h.layer, h.frame);
                break;
            case Btn::Swatch:
                popup_ = Popup::Colors;
                picking_ = true;
                before_ = S.color;
                break;
            case Btn::ColorTab: colorTab_ = static_cast<ColorTab>(h.frame); break;
            case Btn::ColorBack: S.color = before_; break;
            case Btn::KeepColor: say(inks.toggle(S.color) ? "Cor guardada em Paletas" : "Cor retirada das guardadas", t); scrollPalettes(0.f); break;
            case Btn::RecentColor: takeColor(S, inks.recent, h.frame); break;
            case Btn::MyColor: takeColor(S, inks.mine, h.frame); break;
            case Btn::Brush:
                S.tool = app::Tool::Pen;
                if (twice) popup_ = Popup::Size;
                break;
            case Btn::Eraser:
                S.tool = app::Tool::Eraser;
                if (twice) popup_ = Popup::Size;
                break;
            case Btn::OpenLibrary: openLibrary(S); break;
            case Btn::Category: category_ = h.frame; listScroll_ = 0.f; break;
            case Btn::BrushItem:
                choose(S, h.frame - 1);
                lists(S).used(S.tool == app::Tool::Eraser ? S.eraserBrush : S.brush);
                popup_ = Popup::None;
                break;
            case Btn::LibraryTab: tab_ = static_cast<LibraryTab>(h.frame); listScroll_ = 0.f; break;
            case Btn::Search: keys_ = !keys_; scrollLibrary(S, false, 0.f); scrollLibrary(S, true, 0.f); break;
            case Btn::SearchClear:
                if (popup_ == Popup::Rename) { name_.clear(); break; }
                query_.clear(); listScroll_ = 0.f; break;
            case Btn::KeepBrush: {
                const bool er = S.tool == app::Tool::Eraser;
                const bool fresh = lists(S).keep({er ? S.eraserBrush : S.brush, er ? S.eraserWidth : S.width, er ? S.eraserOpacity : S.opacity});
                say(fresh ? "Pincel guardado" : "Este pincel já está guardado", t);
                break;
            }
            case Btn::ForgetBrush: lists(S).remove(static_cast<size_t>(h.frame)); scrollLibrary(S, false, 0.f); break;
            case Btn::MyBrush: {
                const std::vector<brushlist::Mine>& mine = lists(S).mine;
                if (h.frame < 0 || static_cast<size_t>(h.frame) >= mine.size()) break;
                const brushlist::Mine m = mine[static_cast<size_t>(h.frame)];
                choose(S, indexOf(m.id));
                const bool er = S.tool == app::Tool::Eraser;
                (er ? S.eraserWidth : S.width) = m.width;
                (er ? S.eraserOpacity : S.opacity) = m.opacity;
                lists(S).used(m.id);
                popup_ = Popup::None;
                break;
            }
            case Btn::AddFrame: S.addFrame(); break;
            case Btn::Undo: S.undo(); break;
            case Btn::Redo: S.redo(); break;
            case Btn::Play: S.play(!S.playing(), t); break;
            case Btn::Prev: S.setFrame(S.frame() - 1); break;
            case Btn::Next: S.setFrame(S.frame() + 1); break;
            case Btn::Item:
                if (popup_ == Popup::Onion) {
                    if (h.frame == 0) { S.onion = !S.onion; break; }
                } else if (popup_ == Popup::LayerMenu) {
                    if (h.frame == 2) { popup_ = Popup::Onion; break; }
                    if (h.frame == 0) S.addLayer(); else S.addScenery();
                }
                else if (popup_ == Popup::LayerProps) {
                    const int l = S.layer();
                    const pdoc::Layer& layer = S.project()->doc.layers[static_cast<size_t>(l)];
                    if (h.frame == 0) { name_ = layer.name; fresh_ = true; popup_ = Popup::Rename; break; }
                    if (h.frame == 1) S.showLayer(l, !layer.visible);
                    if (h.frame == 2 || h.frame == 3) S.duplicateLayer(l, h.frame == 3);
                    if (h.frame == 4) say(S.removeLayer(l) ? "Camada apagada · 2 dedos desfazem" : "A última camada não se apaga", t);
                }
                else if (popup_ == Popup::FrameMenu) { if (h.frame == 0) S.duplicateFrame(); else S.removeFrame(); }
                else if (popup_ == Popup::Colors) S.color = 0xFF000000u | colors::kPalettes[h.frame / 12].c[h.frame % 12];
                popup_ = Popup::None;
                break;
            default: break;
        }
    }

    /** Desliza a fita o que for preciso para o fim da exposição ficar à vista. */
    void showEnd(app::Session& S) {
        const Layout L = arrange(S);
        const float end = (S.holdEnd() + 1) * cellW() + gripPad();
        if (end - scroll_ > L.strip.w) scroll_ = end - L.strip.w;
        if (end - scroll_ < cellW() + gripPad()) scroll_ = std::max(0.f, end - cellW() - gripPad());
        scroll_ = std::max(0.f, std::min(scroll_, maxScroll(L.frames, L.strip.w)));
    }

    /** A fita acompanha o frame atual e a lista a camada ativa, quando mudam. */
    void follow(app::Session& S) {
        if (S.frame() != seenFrame_ || S.length() != seenLength_) {
            seenFrame_ = S.frame();
            seenLength_ = S.length();
            if (down_.b == Btn::Hold) { showEnd(S); return; }  // a arrastar a pega a fita segue o fim, não salta
            const Layout L = arrange(S);
            const float left = S.frame() * cellW(), right = left + cellW() + (S.frame() + 1 >= S.length() ? gripPad() : 0.f);
            if (S.playing()) scroll_ = left - L.strip.w * 0.3f;
            else if (left < scroll_) scroll_ = left;
            else if (right > scroll_ + L.strip.w) scroll_ = right - L.strip.w;
            scroll_ = std::max(0.f, std::min(scroll_, maxScroll(L.frames, L.strip.w)));
        }
        if (lifted_ < 0 && (S.layer() != seenLayer_ || S.layerCount() != seenLayers_)) {
            seenLayer_ = S.layer();
            seenLayers_ = S.layerCount();
            const float top = static_cast<float>(S.layerCount() - 1 - S.layer()) * rowH(), seen = static_cast<float>(rowsFor(S) - 1) * rowH();
            settling_ = false;
            vpos_ = listAt(S, std::max(top - seen, std::min(vpos_, top)));
        }
    }

    // ---------- biblioteca de pincéis ----------
    /** Partes do painel: separadores, pesquisa, categorias à esquerda, pincéis à direita e, a escrever, as teclas em baixo. */
    struct Shelf { Box tabs, search, cats, list, keys; int cols = 1; float cellW = 0; };
    static constexpr float kRowDp = 52.f, kCatDp = 32.f, kKeyDp = 29.f;
    /** O que está em cada casa da lista: um pincel da biblioteca (-1 = o de base), um guardado, ou o botão de guardar. */
    struct Cell {
        enum Kind { Brush, Mine, Keep } kind;
        int index;
    };
    brushlist::Lists& lists(const app::Session& S) { return S.tool == app::Tool::Eraser ? rubberLists : penLists; }
    const brushlist::Lists& lists(const app::Session& S) const { return S.tool == app::Tool::Eraser ? rubberLists : penLists; }
    static int indexOf(const std::string& id) {
        const library::Brush* b = library::find(id.c_str());
        return b ? static_cast<int>(b - library::kBrushes) : -1;
    }
    /** As categorias só ajudam a folhear: com uma pesquisa, nas outras vistas e na borracha a lista ocupa tudo. */
    bool categorized(const app::Session& S) const { return tab_ == LibraryTab::All && query_.empty() && !keys_ && S.tool != app::Tool::Eraser; }

    Shelf shelf(const app::Session& S, const Box& M) const {
        Shelf s;
        const float in = dp(8), left = M.x + in, wide = M.w - 2 * in;
        s.tabs = Box{left, M.y + in, wide, dp(28)};
        s.search = Box{left, s.tabs.y + s.tabs.h + dp(6), wide, dp(30)};
        const float top = s.search.y + s.search.h + dp(6);
        float bottom = M.y + M.h - in;
        if (keys_) {
            s.keys = Box{left, bottom - 4 * dp(kKeyDp), wide, 4 * dp(kKeyDp)};
            bottom = s.keys.y - dp(4);
        }
        const float side = categorized(S) ? dp(106) : 0.f;
        if (side > 0.f) s.cats = Box{left, top, side - dp(6), bottom - top};
        s.list = Box{left + side, top, wide - side, bottom - top};
        s.cols = std::max(1, static_cast<int>(s.list.w / dp(108)));
        s.cellW = std::floor(std::min(s.list.w / static_cast<float>(s.cols), dp(113)));  // a mesma casa em todas as vistas: as amostras servem
        return s;
    }
    static const char* titleOf(const app::Session& S, int index) { return index >= 0 ? library::kBrushes[index].name : S.tool == app::Tool::Eraser ? "Borracha" : "Caneta"; }
    bool found(const app::Session& S, int index) const {
        const int cat = index >= 0 ? static_cast<int>(library::kBrushes[index].category) : S.tool == app::Tool::Eraser ? static_cast<int>(library::ERASER) : static_cast<int>(library::INK);
        return brushlist::matches(titleOf(S, index), library::kCategoryNames[cat], query_);
    }
    std::vector<Cell> listed(const app::Session& S) const {
        const bool er = S.tool == app::Tool::Eraser;
        std::vector<Cell> v;
        if (tab_ == LibraryTab::Recent) {
            for (const std::string& id : lists(S).recent) if (found(S, indexOf(id))) v.push_back({Cell::Brush, indexOf(id)});
        } else if (tab_ == LibraryTab::Mine) {
            if (query_.empty()) v.push_back({Cell::Keep, 0});
            const std::vector<brushlist::Mine>& mine = lists(S).mine;
            for (size_t i = 0; i < mine.size(); ++i) if (found(S, indexOf(mine[i].id))) v.push_back({Cell::Mine, static_cast<int>(i)});
        } else {
            const bool one = categorized(S);  // só a categoria escolhida
            if ((!one || category_ == library::INK) && found(S, -1)) v.push_back({Cell::Brush, -1});
            for (int i = 0; i < library::kCount; ++i) {
                const int cat = library::kBrushes[i].category;
                if ((cat == library::ERASER) == er && (!one || cat == category_) && found(S, i)) v.push_back({Cell::Brush, i});
            }
        }
        return v;
    }
    static Box inside(const Box& b, const Box& c) {
        const float y0 = std::max(b.y, c.y), y1 = std::min(b.y + b.h, c.y + c.h);
        return Box{b.x, y0, b.w, std::max(0.f, y1 - y0)};
    }
    Box tabBox(const Shelf& s, int i) const {
        static constexpr float at[4] = {0.f, 0.27f, 0.58f, 1.f};
        return Box{s.tabs.x + at[i] * s.tabs.w, s.tabs.y, (at[i + 1] - at[i]) * s.tabs.w, s.tabs.h};
    }
    Box clearBox(const Shelf& s) const { return Box{s.search.x + s.search.w - dp(32), s.search.y, dp(32), s.search.h}; }
    Box catBox(const Shelf& s, int i) const { return Box{s.cats.x, s.cats.y + static_cast<float>(i) * dp(kCatDp) - catScroll_, s.cats.w, dp(kCatDp)}; }
    Box brushBox(const Shelf& s, int i) const {
        return Box{s.list.x + static_cast<float>(i % s.cols) * s.cellW + dp(2), s.list.y + static_cast<float>(i / s.cols) * dp(kRowDp) - listScroll_ + dp(2), s.cellW - dp(4), dp(kRowDp - 4)};
    }
    Box forgetBox(const Box& cell) const { return Box{cell.x + cell.w - dp(24), cell.y, dp(24), dp(24)}; }

    /** O teclado é desenhado pela app: o do sistema, sem Java, falha em muitos telemóveis. A pesquisa não precisa de acentos. */
    static constexpr const char* kKeys[4] = {"qwertyuiop", "asdfghjkl", "zxcvbnm\b", "1234567890 \n"};
    /** Só para nomes: a app é em português. Em Latin-1, um byte por tecla (utf8 converte). */
    static constexpr const char* kAccents = "\xE1\xE0\xE2\xE3\xE7\xE9\xEA\xED\xF3\xF4\xF5\xFA";
    template <class Each> void eachKey(const Box& K, bool accents, Each&& each) const {
        for (int r = accents ? -1 : 0; r < 4; ++r) {
            const std::string row = r < 0 ? kAccents : kKeys[r];
            const float unit = K.w / (r < 0 ? static_cast<float>(row.size()) : r == 3 ? 14.f : 10.f), y = K.y + static_cast<float>(r + (accents ? 1 : 0)) * dp(kKeyDp);
            float x = K.x + (r == 1 ? unit * 0.5f : r == 2 ? unit : 0.f);
            for (const char c : row) {
                const float w = c == '\b' ? unit * 2.f : c == ' ' ? unit * 1.5f : c == '\n' ? unit * 2.5f : unit;
                each(static_cast<int>(static_cast<uint8_t>(c)), Box{x + dp(1.5f), y + dp(1.5f), w - dp(3), dp(kKeyDp - 3)});
                x += w;
            }
        }
    }
    static std::string utf8(int c) {
        if (c < 0x80) return std::string(1, static_cast<char>(c));
        return {static_cast<char>(0xC0 | c >> 6), static_cast<char>(0x80 | (c & 0x3F))};
    }
    Box nameKeys(const Box& M) const { return Box{M.x + dp(8), M.y + M.h - dp(8 + 5 * kKeyDp), M.w - dp(16), dp(5 * kKeyDp)}; }
    /** O nome da camada: a primeira tecla substitui o que lá estava; a primeira letra sai maiúscula. */
    void typeName(app::Session& S, int c) {
        if (c == '\n') { applyName(S); popup_ = Popup::None; return; }
        if (fresh_) name_.clear();
        fresh_ = false;
        if (c == '\b') {
            while (!name_.empty() && (static_cast<uint8_t>(name_.back()) & 0xC0) == 0x80) name_.pop_back();
            if (!name_.empty()) name_.pop_back();
            return;
        }
        const auto letters = std::count_if(name_.begin(), name_.end(), [](char k) { return (static_cast<uint8_t>(k) & 0xC0) != 0x80; });
        if (letters >= 24 || (c == ' ' && name_.empty())) return;
        if (name_.empty() && ((c >= 'a' && c <= 'z') || c >= 0xE0)) c -= 0x20;
        name_ += utf8(c);
    }
    void type(app::Session& S, int c) {
        if (popup_ == Popup::Rename) { typeName(S, c); return; }
        if (c == '\n') { keys_ = false; scrollLibrary(S, false, 0.f); return; }
        if (c == '\b') { if (!query_.empty()) query_.pop_back(); }
        else if (query_.size() < 24 && !(c == ' ' && query_.empty())) query_ += static_cast<char>(c);
        listScroll_ = 0.f;
    }

    template <class Add> void libraryZones(const app::Session& S, const Box& M, Add& add) const {
        const Shelf s = shelf(S, M);
        for (int i = 0; i < 3; ++i) add(tabBox(s, i), Btn::LibraryTab, -1, i);
        add(s.search, Btn::Search);
        if (!query_.empty()) add(clearBox(s), Btn::SearchClear);
        if (s.cats.w > 0) for (int i = 0; i < library::ERASER; ++i) { const Box b = inside(catBox(s, i), s.cats); if (b.h > 0) add(b, Btn::Category, -1, i); }
        const std::vector<Cell> v = listed(S);
        for (size_t i = 0; i < v.size(); ++i) {
            const Box whole = brushBox(s, static_cast<int>(i)), b = inside(whole, s.list);
            if (b.h <= 0) continue;
            if (v[i].kind == Cell::Brush) add(b, Btn::BrushItem, -1, v[i].index + 1);
            else if (v[i].kind == Cell::Keep) add(b, Btn::KeepBrush);
            else {
                add(b, Btn::MyBrush, -1, v[i].index);
                const Box x = inside(forgetBox(whole), s.list);
                if (x.h > 0) add(x, Btn::ForgetBrush, -1, v[i].index);
            }
        }
        if (keys_) eachKey(s.keys, false, [&](int c, const Box& b) { add(b, Btn::Key, -1, c); });
    }
    void scrollLibrary(const app::Session& S, bool cats, float dy) {
        const Shelf s = shelf(S, popupBox(arrange(S)));
        const int rows = (static_cast<int>(listed(S).size()) + s.cols - 1) / s.cols;
        float& at = cats ? catScroll_ : listScroll_;
        const float full = cats ? static_cast<float>(library::ERASER) * dp(kCatDp) : static_cast<float>(rows) * dp(kRowDp);
        at = std::max(0.f, std::min(at + dy, std::max(0.f, full - s.list.h)));
    }
    /** Abre na categoria do pincel atual, com ele à vista. */
    void openLibrary(const app::Session& S) {
        popup_ = Popup::Library;
        tab_ = LibraryTab::All;
        query_.clear();
        keys_ = false;
        const bool er = S.tool == app::Tool::Eraser;
        const int now = indexOf(er ? S.eraserBrush : S.brush);
        if (!er) category_ = now >= 0 && library::kBrushes[now].category != library::ERASER ? library::kBrushes[now].category : library::INK;
        catScroll_ = listScroll_ = 0.f;
        const Shelf s = shelf(S, popupBox(arrange(S)));
        scrollLibrary(S, true, static_cast<float>(category_) * dp(kCatDp) - s.cats.h * 0.4f);
        const std::vector<Cell> v = listed(S);
        for (size_t i = 0; i < v.size(); ++i)
            if (now >= 0 && v[i].index == now) scrollLibrary(S, false, static_cast<float>(static_cast<int>(i) / s.cols) * dp(kRowDp) - s.list.h * 0.4f);
    }
    static const char* brushName(const app::Session& S) {
        const bool er = S.tool == app::Tool::Eraser;
        const library::Brush* b = library::find((er ? S.eraserBrush : S.brush).c_str());
        return b ? b->name : er ? "Borracha" : "Caneta";
    }
    /** Escolhe um pincel; cada um lembra-se da última espessura com que foi usado. */
    void choose(app::Session& S, int index) {
        const bool er = S.tool == app::Tool::Eraser;
        std::string& id = er ? S.eraserBrush : S.brush;
        float& width = er ? S.eraserWidth : S.width;
        const std::string old = (er ? "-" : "+") + id;
        sizes_[old] = width;
        id = index < 0 ? std::string() : library::kBrushes[index].preset.id;
        const auto known = sizes_.find((er ? "-" : "+") + id);
        const catalog::Preset* p = index < 0 ? nullptr : &library::kBrushes[index].preset;
        width = known != sizes_.end() ? known->second : p ? std::min(kMaxSize, p->size) : er ? 24.f : 6.f;
        (er ? S.eraserTaper : S.taper) = p ? p->taper : 0.6f;
        (er ? S.eraserHardness : S.hardness) = p ? p->hardness : 1.f;
        (er ? S.eraserOpacity : S.opacity) = p ? p->opacity : 1.f;
    }
    /** Amostra do pincel feita pelo próprio motor, com w x h píxeis. nullptr se fica para a próxima imagem. */
    raster::Mask* sample(int index, int w, int h) {
        if (sampleW_ != w || sampleH_ != h) { samples_.clear(); sampleW_ = w; sampleH_ = h; }
        const auto it = samples_.find(index);
        if (it != samples_.end()) return &it->second;
        if (budget_ <= 0.f) { pending_ = true; return nullptr; }
        const auto t0 = std::chrono::steady_clock::now();
        const catalog::Preset* p = index < 0 ? nullptr : &library::kBrushes[index].preset;
        brushspec::StrokeInfo info;
        info.brush = p ? p->id : brushspec::kPen;
        info.width = p ? p->size : 6.f;
        info.taper = p ? p->taper : 0.6f;
        info.hardness = p ? p->hardness : 1.f;
        const bool shape = p && (p->tip.mode == tip::SHAPES || p->tip.path != tip::LINE);
        const float H = static_cast<float>(h), W = static_cast<float>(w), wide = std::min(info.width * density * 0.6f, H * (shape ? 0.62f : 0.42f));
        Xform X;
        X.scale = wide / info.width;
        std::vector<stroke::Pt> pts;
        const float pad = std::min(W * 0.2f, wide * 0.5f + dp(4));
        for (int i = 0; i <= 48; ++i) {
            const float u = static_cast<float>(i) / 48.f;
            pts.push_back({(pad + (W - 2 * pad) * u) / X.scale, (H * 0.5f - std::sin(u * 6.2831853f) * std::max(0.f, H * 0.42f - wide * 0.5f)) / X.scale, 1.f, static_cast<float>(i) * 9.f});
        }
        stroke::Spec spec;
        raster::Mask m;
        if (brushspec::make(info, pts, true, false, &spec)) m = stroke::prepare(spec, pts, w, h, &X);
        budget_ -= std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
        return &samples_.emplace(index, std::move(m)).first->second;
    }
    void drawLibrary(Painter& g, const app::Session& S, const Box& M) {
        const Shelf s = shelf(S, M);
        const bool er = S.tool == app::Tool::Eraser;
        pending_ = false;
        budget_ = 5.f;  // milissegundos por imagem
        auto middle = [&](const std::string& text, const Box& b, float size, uint32_t color) {
            g.text(font_, text, b.x + (b.w - font_.width(text, size)) * 0.5f, b.y + b.h * 0.5f + size * 0.36f, size, color);
        };
        // separadores
        static constexpr const char* kTabs[3] = {"Todos", "Recentes", "Personalizados"};
        g.rrect(s.tabs, dp(9), theme::kCell);
        for (int i = 0; i < 3; ++i) {
            const Box b = tabBox(s, i);
            const bool on = static_cast<int>(tab_) == i;
            if (on) g.rrect(b.inset(dp(2)), dp(7), theme::kAccent);
            middle(kTabs[i], b, dp(12.5f), on ? theme::kDark : theme::kInk);
        }
        // pesquisa
        g.rrect(s.search, dp(9), theme::kDark);
        g.border(s.search, dp(9), dp(1), keys_ ? theme::kAccent : theme::kOutline);
        g.icon(path::kSearch, Box{s.search.x + dp(4), s.search.y, dp(26), s.search.h}, dp(17), theme::kInk);
        const float tx = s.search.x + dp(34), ty = s.search.y + s.search.h * 0.5f + dp(13) * 0.36f;
        if (query_.empty() && !keys_) g.text(font_, "Pesquisar pincéis", tx, ty, dp(13), 0xFFA9ADB4u);
        else g.text(font_, query_, tx, ty, dp(13), theme::kWhite);
        if (keys_) g.rrect(Box{tx + font_.width(query_, dp(13)) + dp(1), s.search.y + dp(7), dp(1.5f), s.search.h - dp(14)}, 0.f, theme::kAccent);
        if (!query_.empty()) g.icon(path::kClose, clearBox(s), dp(16), theme::kInk);

        if (s.cats.w > 0) {
            g.clip(s.cats);
            for (int i = 0; i < library::ERASER; ++i) {
                const Box b = catBox(s, i);
                if (inside(b, s.cats).h <= 0) continue;
                if (i == category_) g.rrect(Box{b.x, b.y + dp(1), b.w, b.h - dp(2)}, dp(8), theme::kAccent);
                g.text(font_, library::kCategoryNames[i], b.x + dp(8), b.y + b.h * 0.5f + dp(12) * 0.36f, dp(12), i == category_ ? theme::kDark : theme::kInk);
            }
        }
        g.clip(s.list);
        const std::string& id = er ? S.eraserBrush : S.brush;
        const float width = er ? S.eraserWidth : S.width, strength = er ? S.eraserOpacity : S.opacity;
        const std::vector<Cell> v = listed(S);
        for (size_t i = 0; i < v.size(); ++i) {
            const Box b = brushBox(s, static_cast<int>(i));
            if (inside(b, s.list).h <= 0) continue;
            if (v[i].kind == Cell::Keep) {
                g.rrect(b, dp(8), theme::kDark);
                g.border(b, dp(8), dp(1), theme::kOutline);
                g.icon(path::kAdd, Box{b.x, b.y + dp(3), b.w, dp(24)}, dp(18), theme::kInk);
                middle("Guardar o atual", Box{b.x, b.y + dp(26), b.w, dp(16)}, dp(11), theme::kWhite);
                continue;
            }
            const brushlist::Mine* mine = v[i].kind == Cell::Mine ? &lists(S).mine[static_cast<size_t>(v[i].index)] : nullptr;
            const int index = mine ? indexOf(mine->id) : v[i].index;
            const bool on = (index < 0 ? id.empty() : id == library::kBrushes[index].preset.id) && (!mine || (mine->width == width && mine->opacity == strength));
            g.rrect(b, dp(8), on ? theme::kActive : theme::kCell);
            g.border(b, dp(8), on ? dp(2) : dp(1), on ? theme::kAccent : theme::kOutline);
            const int w = static_cast<int>(b.w - dp(8)), h = static_cast<int>(b.h - dp(20));
            if (raster::Mask* m = sample(index, w, h)) {
                const int x = static_cast<int>(b.x + dp(4)), y = static_cast<int>(b.y + dp(18)), x0 = m->x0, y0 = m->y0;
                m->x0 += x; m->y0 += y;
                if (m->tone.empty()) g.mask(*m, theme::kInk);
                else {
                    static constexpr uint8_t white[3] = {theme::kInk >> 16 & 0xFF, theme::kInk >> 8 & 0xFF, theme::kInk & 0xFF}, green[3] = {128, 196, 96};
                    const library::Brush& brush = library::kBrushes[index];
                    g.mask(*m, tone::Palette(brush.preset.tip.dye, brush.category == library::NATURE ? green : white));
                }
                m->x0 = x0; m->y0 = y0;
            }
            g.text(font_, ellipsize(titleOf(S, index), dp(11), b.w - dp(mine ? 34 : 14)), b.x + dp(8), b.y + dp(14), dp(11), theme::kWhite);
            if (mine) {
                char note[32];
                std::snprintf(note, sizeof note, "%.4g · %d%%", static_cast<double>(mine->width), static_cast<int>(std::lround(mine->opacity * 100.f)));
                const float size = dp(9.5f), wide = font_.width(note, size) + dp(8);
                g.rrect(Box{b.x + b.w - wide - dp(4), b.y + b.h - dp(16), wide, dp(13)}, dp(5), 0xC01B1E24u);
                g.text(font_, note, b.x + b.w - wide, b.y + b.h - dp(6.3f), size, theme::kInk);
                g.icon(path::kClose, forgetBox(b), dp(12), theme::kInk);
            }
        }
        if (v.empty() || (v.size() == 1 && v[0].kind == Cell::Keep)) {
            const char* why = !query_.empty() ? "Nenhum pincel encontrado" : tab_ == LibraryTab::Recent ? "Os pincéis que escolher aparecem aqui" : "Guarda o pincel com o seu tamanho e opacidade";
            const float top = v.empty() ? 0.f : dp(kRowDp);
            middle(why, Box{s.list.x, s.list.y + top, s.list.w, std::min(dp(60), s.list.h - top)}, dp(12), 0xFFA9ADB4u);
        }
        g.unclip();
        if (keys_) drawKeys(g, s.keys, false);
    }
    void drawKeys(Painter& g, const Box& K, bool accents) const {
        eachKey(K, accents, [&](int c, const Box& b) {
            const bool done = c == '\n', down = down_.b == Btn::Key && down_.frame == c;
            g.rrect(b, dp(6), done || down ? theme::kAccent : theme::kCell);
            const uint32_t ink = done || down ? theme::kDark : theme::kWhite;
            if (c == '\b') g.icon(path::kBackspace, b, dp(16), ink);
            else if (c == ' ') g.rrect(Box{b.x + b.w * 0.25f, b.y + b.h * 0.6f, b.w * 0.5f, dp(2)}, dp(1), ink);
            else {
                const std::string text = done ? "OK" : utf8(c);
                g.text(font_, text, b.x + (b.w - font_.width(text, dp(13))) * 0.5f, b.y + b.h * 0.5f + dp(13) * 0.36f, dp(13), ink);
            }
        });
    }
    /** Mudar o nome da camada: o nome, por cima do teclado da app. */
    void drawRename(Painter& g, const Box& M) const {
        const Box f{M.x + dp(8), M.y + dp(8), M.w - dp(16), dp(34)};
        g.rrect(f, dp(9), theme::kDark);
        g.border(f, dp(9), dp(1), theme::kAccent);
        const float ts = dp(14), x = f.x + dp(12), wide = font_.width(name_, ts);
        if (fresh_ && !name_.empty()) g.rrect(Box{x - dp(3), f.y + dp(7), wide + dp(6), f.h - dp(14)}, dp(4), 0xFF3E63DDu);  // a primeira tecla substitui
        if (name_.empty()) g.text(font_, "Nome da camada", x, f.y + f.h * 0.5f + ts * 0.36f, ts, 0xFFA9ADB4u);
        g.text(font_, name_, x, f.y + f.h * 0.5f + ts * 0.36f, ts, theme::kWhite);
        if (!fresh_) g.rrect(Box{x + wide + dp(1), f.y + dp(8), dp(1.5f), f.h - dp(16)}, 0.f, theme::kAccent);
        if (!name_.empty()) g.icon(path::kClose, Box{f.x + f.w - dp(34), f.y, dp(34), f.h}, dp(16), theme::kInk);
        drawKeys(g, nameKeys(M), true);
    }

    // ---------- cor ----------
    /** Partes do painel: separadores, o que muda com eles, e as cores usadas há pouco. */
    struct Pots { Box tabs, body, recent; };
    static constexpr float kWheelDp = 190.f, kRingDp = 19.f, kHueGapDp = 6.f, kDropDp = 31.f, kTitleDp = 20.f;
    Pots pots(const Box& M) const {
        Pots p;
        p.tabs = Box{M.x + dp(8), M.y + dp(8), M.w - dp(16), dp(28)};
        p.body = Box{p.tabs.x, p.tabs.y + p.tabs.h + dp(6), p.tabs.w, dp(kWheelDp)};
        p.recent = Box{p.tabs.x, p.body.y + p.body.h + dp(6), p.tabs.w, dp(26)};
        return p;
    }
    Box colorTabBox(const Pots& p, int i) const {  // "Paletas" é a palavra maior: leva mais espaço
        const float w = p.tabs.w * 0.23f;
        return Box{p.tabs.x + w * static_cast<float>(i), p.tabs.y, i == 3 ? p.tabs.w - 3 * w : w, p.tabs.h};
    }
    Box recentBox(const Pots& p, int i) const {
        const float w = p.recent.w / static_cast<float>(colors::kRecents);
        return Box{p.recent.x + w * static_cast<float>(i), p.recent.y, w, p.recent.h};
    }
    /** O círculo inteiro; o quadrado de dentro (saturação e brilho) cabe no buraco do anel. */
    Box wheelBox(const Pots& p) const { return Box{std::round(p.body.x + (p.body.w - dp(kWheelDp)) * 0.5f), std::round(p.body.y), std::round(dp(kWheelDp)), std::round(dp(kWheelDp))}; }
    Box shadeBox(const Box& W) const {
        const float side = std::round((W.w * 0.5f - dp(kRingDp + kHueGapDp)) * 1.41421356f);
        return Box{std::round(W.x + (W.w - side) * 0.5f), std::round(W.y + (W.h - side) * 0.5f), side, side};
    }
    Box nowBox(const Pots& p) const { return Box{p.body.x, p.body.y, p.body.w - dp(36), dp(34)}; }
    Box channelBox(const Pots& p, int i) const { return Box{p.body.x, p.body.y + dp(62) + static_cast<float>(i) * dp(44), p.body.w, dp(28)}; }

    /** Percorre as casas das paletas: título (cor -1), guardadas (0..) e prontas (a partir de 1000). Devolve a altura toda. */
    template <class Each> float eachDrop(const Box& B, Each&& each) const {
        const float w = B.w / 6.f;
        float y = B.y - paletteScroll_;
        const float top = y;
        auto title = [&](const char* name) { each(name, -1, Box{B.x, y, B.w, dp(kTitleDp)}); y += dp(kTitleDp); };
        auto drops = [&](int first, int count) {
            for (int i = 0; i < count; ++i) each(nullptr, first + i, Box{B.x + w * static_cast<float>(i % 6), y + static_cast<float>(i / 6) * dp(kDropDp), w, dp(kDropDp)});
            y += static_cast<float>((count + 5) / 6) * dp(kDropDp) + dp(4);
        };
        title("Guardadas");
        drops(-2, static_cast<int>(inks.mine.size()) + 1);  // a primeira casa (-2) guarda ou tira a cor atual; ver dropIndex
        for (int k = 0; k < colors::kPaletteCount; ++k) { title(colors::kPalettes[k].name); drops(1000 + 12 * k, 12); }
        return y - top;
    }
    void scrollPalettes(float dy) {
        if (colorTab_ != ColorTab::Palettes) return;
        const float all = eachDrop(Box{0, 0, dp(198), 0}, [](const char*, int, const Box&) {});
        paletteScroll_ = std::max(0.f, std::min(paletteScroll_ + dy, all - dp(kWheelDp)));
    }
    /** eachDrop conta as guardadas a partir de -2: -2 é o botão, -1 e seguintes são as cores 0, 1, ... */
    static int dropIndex(int k) { return k + 1; }

    template <class Add> void colorZones(const Box& M, Add& add) const {
        const Pots p = pots(M);
        const Box B = p.body;
        if (colorTab_ == ColorTab::Wheel) {
            const Box W = wheelBox(p);
            add(W, Btn::Wheel);
            add(Box{B.x, B.y, dp(32), dp(32)}, Btn::ColorBack);
            add(Box{B.x + B.w - dp(32), B.y, dp(32), dp(32)}, Btn::KeepColor);
        } else if (colorTab_ == ColorTab::Palettes) {
            eachDrop(B, [&](const char* name, int k, const Box& whole) {
                const Box b = inside(whole, B);
                if (name || b.h <= 0) return;
                if (k == -2) add(b, Btn::KeepColor);
                else if (k < 1000) add(b, Btn::MyColor, -1, dropIndex(k));
                else add(b, Btn::Item, -1, k - 1000);
            });
        } else {
            const Box n = nowBox(p);
            add(Box{n.x + n.w * 0.5f, n.y, n.w * 0.5f, n.h}, Btn::ColorBack);
            add(Box{B.x + B.w - dp(32), n.y, dp(32), n.h}, Btn::KeepColor);
            for (int i = 0; i < 3; ++i) add(channelBox(p, i), Btn::Slider, i);
        }
        for (int i = 0; i < 4; ++i) add(colorTabBox(p, i), Btn::ColorTab, -1, i);
        for (size_t i = 0; i < inks.recent.size(); ++i) add(recentBox(p, static_cast<int>(i)), Btn::RecentColor, -1, static_cast<int>(i));
    }

    /** A cor em matiz, saturação e brilho; um cinzento não esquece a matiz em que se estava. */
    colors::Hsv hsvOf(const app::Session& S) const { return colors::rgb(hsv_) == (S.color & 0xFFFFFFu) ? hsv_ : colors::hsv(S.color & 0xFFFFFFu, hsv_); }
    void setHsv(app::Session& S, const colors::Hsv& c) { hsv_ = c; S.color = 0xFF000000u | colors::rgb(c); }
    bool ringAt(const Layout& L, float x, float y) const {
        const Box W = wheelBox(pots(L.popup));
        return std::hypot(x - W.x - W.w * 0.5f, y - W.y - W.h * 0.5f) > W.w * 0.5f - dp(kRingDp + kHueGapDp * 0.6f);
    }
    /** O dedo na roda: no anel escolhe a matiz; no quadrado, saturação e brilho. Fica preso à parte onde começou. */
    void pick(app::Session& S, const Layout& L, float x, float y) {
        const Box W = wheelBox(pots(L.popup)), Q = shadeBox(W);
        colors::Hsv c = hsvOf(S);
        if (onRing_) {
            const float a = std::atan2(x - W.x - W.w * 0.5f, W.y + W.h * 0.5f - y) / 6.2831853f;  // vermelho em cima, no sentido do relógio
            c.h = a < 0 ? a + 1.f : a;
        } else {
            c.s = std::max(0.f, std::min(1.f, (x - Q.x) / Q.w));
            c.v = 1.f - std::max(0.f, std::min(1.f, (y - Q.y) / Q.h));
        }
        setHsv(S, c);
    }
    void setChannel(app::Session& S, int i, float u) {
        if (colorTab_ == ColorTab::Hsb) {
            colors::Hsv c = hsvOf(S);
            (i == 0 ? c.h : i == 1 ? c.s : c.v) = i == 0 ? std::min(u, 0.9999f) : u;
            setHsv(S, c);
            return;
        }
        const int shift = 16 - 8 * i;
        S.color = (S.color & ~(0xFFu << shift)) | static_cast<uint32_t>(std::lround(u * 255.f)) << shift;
        hsv_ = colors::hsv(S.color & 0xFFFFFFu, hsv_);
    }
    void takeColor(app::Session& S, const std::vector<uint32_t>& from, int i) {
        if (i < 0 || static_cast<size_t>(i) >= from.size()) return;
        S.color = 0xFF000000u | from[static_cast<size_t>(i)];
        popup_ = Popup::None;
    }
    /** Se o painel fechou: a cor escolhida, e a que estava antes, passam para as usadas há pouco. */
    void endPick(app::Session& S) {
        if (!picking_ || popup_ == Popup::Colors) return;
        picking_ = false;
        if (S.color == before_) return;
        inks.used(before_);
        inks.used(S.color);
    }

    /** Um quadrado de cores: [at](u, v) com u e v de 0 a 1. Numa faixa ([strip]) as linhas são todas iguais: calcula-se uma. */
    template <class At> void shade(Painter& g, const Box& b, float r, bool strip, At&& at) {
        const int w = std::max(1, static_cast<int>(std::lround(b.w))), h = std::max(1, static_cast<int>(std::lround(b.h)));
        shade_.resize(static_cast<size_t>(w) * h * 4);
        for (int y = 0; y < (strip ? 1 : h); ++y)
            for (int x = 0; x < w; ++x) {
                const uint32_t c = at(static_cast<float>(x) / static_cast<float>(std::max(1, w - 1)), static_cast<float>(y) / static_cast<float>(std::max(1, h - 1)));
                uint8_t* q = &shade_[(static_cast<size_t>(y) * w + x) * 4];
                q[0] = static_cast<uint8_t>(c >> 16); q[1] = static_cast<uint8_t>(c >> 8); q[2] = static_cast<uint8_t>(c); q[3] = 255;
            }
        for (int y = 1; strip && y < h; ++y) std::memcpy(&shade_[static_cast<size_t>(y) * w * 4], shade_.data(), static_cast<size_t>(w) * 4);
        g.image(shade_, w, h, b, r);
    }
    /** O anel das matizes: calcula-se uma vez para cada tamanho. */
    const std::vector<uint32_t>& ring(int n) {
        if (ringN_ == n) return ring_;
        ringN_ = n;
        ring_.assign(static_cast<size_t>(n) * n, 0);
        const float c = static_cast<float>(n) * 0.5f, out = c - 0.5f, in = c - dp(kRingDp);
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const float dx = static_cast<float>(x) + 0.5f - c, dy = static_cast<float>(y) + 0.5f - c, d = std::hypot(dx, dy);
                const float cov = std::max(0.f, std::min(1.f, out - d + 0.5f)) * std::max(0.f, std::min(1.f, d - in + 0.5f));
                if (cov > 0.f) ring_[static_cast<size_t>(y) * n + x] = static_cast<uint32_t>(std::lround(cov * 255.f)) << 24 | colors::rgb({std::atan2(dx, -dy) / 6.2831853f, 1.f, 1.f});
            }
        return ring_;
    }
    /** Marca do sítio escolhido: a cor, com um aro branco e outro escuro, para se ver sobre qualquer cor. */
    void knob(Painter& g, float x, float y, float r, uint32_t color) const {
        g.circle(x, y, r + dp(1), 0x90000000u);
        g.circle(x, y, r, theme::kWhite);
        g.circle(x, y, r - dp(2.2f), 0xFF000000u | color);
    }
    void drop(Painter& g, const Box& b, float r, uint32_t color, bool on) const {
        const float x = b.x + b.w * 0.5f, y = b.y + b.h * 0.5f;
        g.circle(x, y, r + dp(on ? 2.5f : 1.f), on ? theme::kBlue : theme::kOutline);
        if (on) g.circle(x, y, r + dp(1), theme::kBar);
        g.circle(x, y, r, 0xFF000000u | color);
    }
    void drawColors(Painter& g, const app::Session& S, const Layout& L) {
        const Pots p = pots(L.popup);
        const Box B = p.body;
        const uint32_t now = S.color & 0xFFFFFFu;
        const colors::Hsv c = hsvOf(S);
        auto middle = [&](const std::string& text, const Box& b, float size, uint32_t color) {
            g.text(font_, text, b.x + (b.w - font_.width(text, size)) * 0.5f, b.y + b.h * 0.5f + size * 0.36f, size, color);
        };
        auto inkOn = [](uint32_t color) { return colors::light(color) > 0.55f ? theme::kDark : theme::kWhite; };
        auto keep = [&](const Box& b) {  // + guarda a cor; - tira-a
            g.circle(b.x + b.w * 0.5f, b.y + b.h * 0.5f, dp(12), theme::kCell);
            const float x = b.x + b.w * 0.5f, y = b.y + b.h * 0.5f, k = dp(5);
            g.line(x - k, y, x + k, y, dp(1.8f), theme::kInk);
            if (!inks.has(now)) g.line(x, y - k, x, y + k, dp(1.8f), theme::kInk);
        };
        static constexpr const char* kTabs[4] = {"Roda", "HSB", "RGB", "Paletas"};
        g.rrect(p.tabs, dp(9), theme::kCell);
        for (int i = 0; i < 4; ++i) {
            const Box b = colorTabBox(p, i);
            const bool on = static_cast<int>(colorTab_) == i;
            if (on) g.rrect(b.inset(dp(2)), dp(7), theme::kAccent);
            middle(kTabs[i], b, dp(12), on ? theme::kDark : theme::kInk);
        }
        if (colorTab_ == ColorTab::Wheel) {
            const Box W = wheelBox(p), Q = shadeBox(W);
            g.pixels(ring(static_cast<int>(W.w)), static_cast<int>(W.w), static_cast<int>(W.w), static_cast<int>(W.x), static_cast<int>(W.y));
            const uint32_t pure = colors::rgb({c.h, 1.f, 1.f});
            const float lack[3] = {1.f - static_cast<float>(pure >> 16 & 255) / 255.f, 1.f - static_cast<float>(pure >> 8 & 255) / 255.f, 1.f - static_cast<float>(pure & 255) / 255.f};
            shade(g, Q, dp(5), false, [&](float u, float v) { return colors::pack((1.f - v) * (1.f - u * lack[0]), (1.f - v) * (1.f - u * lack[1]), (1.f - v) * (1.f - u * lack[2])); });
            const float a = c.h * 6.2831853f, r = W.w * 0.5f - dp(kRingDp * 0.5f);
            knob(g, W.x + W.w * 0.5f + r * std::sin(a), W.y + W.h * 0.5f - r * std::cos(a), dp(9.5f), colors::rgb({c.h, 1.f, 1.f}));
            knob(g, Q.x + Q.w * c.s, Q.y + Q.h * (1.f - c.v), dp(8), now);
            // a cor que estava antes: tocar volta a ela
            const Box back = zone(L, Btn::ColorBack);
            drop(g, back, dp(12), before_ & 0xFFFFFFu, false);
            g.icon(path::kUndo, back, dp(14), inkOn(before_ & 0xFFFFFFu));
            keep(zone(L, Btn::KeepColor));
        } else if (colorTab_ == ColorTab::Palettes) {
            g.clip(B);
            eachDrop(B, [&](const char* name, int k, const Box& b) {
                if (inside(b, B).h <= 0) return;
                if (name) { g.text(font_, name, b.x + dp(4), b.y + dp(14), dp(11), 0xFFA9ADB4u); return; }
                if (k == -2) { keep(b); return; }
                const uint32_t v = k < 1000 ? inks.mine[static_cast<size_t>(dropIndex(k))] : colors::kPalettes[(k - 1000) / 12].c[(k - 1000) % 12];
                drop(g, b, dp(12), v, v == now);
            });
            g.unclip();
        } else {
            const Box n = nowBox(p), half{n.x, n.y, n.w * 0.5f, n.h}, old{n.x + n.w * 0.5f, n.y, n.w * 0.5f, n.h};
            shade(g, n, dp(9), true, [&](float u, float) { return u < 0.5f ? now : before_ & 0xFFFFFFu; });
            g.border(n, dp(9), dp(1), theme::kOutline);
            middle("Agora", half, dp(11), inkOn(now));
            middle("Antes", old, dp(11), inkOn(before_ & 0xFFFFFFu));
            keep(zone(L, Btn::KeepColor));
            const bool hsb = colorTab_ == ColorTab::Hsb;
            static constexpr const char* kNames[2][3] = {{"Matiz", "Saturação", "Brilho"}, {"Vermelho", "Verde", "Azul"}};
            for (int i = 0; i < 3; ++i) {
                const Box b = channelBox(p, i);
                const float x0 = L.popup.x + dp(20), x1 = L.popup.x + L.popup.w - dp(20), cy = b.y + b.h * 0.5f;
                const int shift = 16 - 8 * i;
                const float u = hsb ? (i == 0 ? c.h : i == 1 ? c.s : c.v) : static_cast<float>(now >> shift & 255) / 255.f;
                char num[16];
                if (hsb) std::snprintf(num, sizeof num, i == 0 ? "%d°" : "%d%%", static_cast<int>(std::lround(u * (i == 0 ? 360.f : 100.f))));
                else std::snprintf(num, sizeof num, "%d", static_cast<int>(now >> shift & 255));
                g.text(font_, kNames[hsb ? 0 : 1][i], x0 - dp(8), b.y - dp(3), dp(11), theme::kInk);
                g.text(font_, num, x1 + dp(8) - font_.width(num, dp(11)), b.y - dp(3), dp(11), theme::kInk);
                // a faixa mostra no que a cor se torna em cada ponto
                shade(g, Box{x0 - dp(7), std::round(cy - dp(7)), x1 - x0 + dp(14), std::round(dp(14))}, dp(7), true, [&](float e, float) {
                    const float q = std::max(0.f, std::min(1.f, (e * (x1 - x0 + dp(14)) - dp(7)) / (x1 - x0)));
                    if (!hsb) return (now & ~(0xFFu << shift)) | static_cast<uint32_t>(std::lround(q * 255.f)) << shift;
                    return colors::rgb(i == 0 ? colors::Hsv{q, 1.f, 1.f} : i == 1 ? colors::Hsv{c.h, q, c.v} : colors::Hsv{c.h, c.s, q});
                });
                knob(g, x0 + (x1 - x0) * u, cy, dp(9.5f), hsb && i == 0 ? colors::rgb({c.h, 1.f, 1.f}) : now);
            }
        }
        for (size_t i = 0; i < inks.recent.size(); ++i) drop(g, recentBox(p, static_cast<int>(i)), dp(10), inks.recent[i], inks.recent[i] == now);
    }

    // ---------- pintura ----------
    /** Cartão do estúdio: sombra suave, fundo e contorno em degradê. */
    void card(Painter& g, const Box& b, float r) const {
        for (int i = 4; i >= 1; --i) {
            const Box o{b.x - dp(i * 2.f), b.y - dp(i * 2.f) + dp(3), b.w + dp(i * 4.f), b.h + dp(i * 4.f)};
            std::vector<float> p;
            Painter::rrectPoly(p, o, r + dp(i * 2.f));
            Painter::rrectPoly(p, b.inset(dp(4)), r - dp(4), true);  // o miolo fica tapado pelo cartão
            g.polys(p, 0x05000000u);
        }
        g.rrect(b, r, theme::kBar);
        g.border(b, r, dp(1), 0xFF90949Cu, theme::kOutline);
    }
    /** Célula de botão; devolve a cor do ícone. */
    uint32_t cellBg(Painter& g, const Box& b, Btn id, bool selected = false, bool enabled = true) const {
        g.rrect(b, dp(8), selected ? theme::kAccent : theme::kCell);
        if (!selected) g.border(b, dp(8), dp(1), theme::kOutline);
        if (down_.b == id && !dragging_) g.rrect(b, dp(8), 0x28FFFFFFu);
        return selected ? theme::kWhite : enabled ? theme::kInk : theme::kDim;
    }
    void iconCell(Painter& g, const Layout& L, Btn id, const char* d, bool selected = false, bool enabled = true) const {
        for (const Zone& z : L.zones)
            if (z.hit.b == id) g.icon(d, z.box, dp(15), cellBg(g, z.box, id, selected, enabled));
    }
    static Box zone(const Layout& L, Btn id) {
        for (const Zone& z : L.zones) if (z.hit.b == id) return z.box;
        return {};
    }

    void moveTab(Painter& g, const Box& b, bool vertical) const {
        g.rrect(b, dp(7), theme::kBar);
        g.border(b, dp(7), dp(1), theme::kOutline);
        for (int i = -1; i <= 1; ++i) {
            const float cx = b.x + b.w * 0.5f, cy = b.y + b.h * 0.5f;
            if (vertical) g.rrect(Box{cx + i * dp(4) - dp(1), cy - dp(7), dp(2), dp(14)}, dp(1), theme::kBlue);
            else g.rrect(Box{cx - dp(7), cy + i * dp(4) - dp(1), dp(14), dp(2)}, dp(1), theme::kBlue);
        }
    }

    void drawExpandTab(Painter& g, const Layout& L) const {
        const Box& t = L.expand;
        // lado da barra reto, os outros cantos redondos (o resto do retângulo redondo fica fora do recorte)
        const Box r{t.x, timelineBottom ? t.y : t.y - dp(8), t.w, t.h + dp(8)};
        g.clip(t);
        g.rrect(r, dp(8), theme::kBar);
        g.border(r, dp(8), dp(1), theme::kOutline);
        g.unclip();
        g.rrect(Box{t.x + (t.w - dp(20)) * 0.5f, t.y + (t.h - dp(3)) * 0.5f, dp(20), dp(3)}, dp(1.5f), theme::kBlue);
    }

    const Thumb& thumb(app::Session& S, int64_t drawing) {
        Thumb& t = thumbs_[drawing];
        // uma miniatura com as proporções da folha, do maior tamanho que a célula mostra; células estreitas reduzem-na
        const int h = static_cast<int>(std::lround(dp(30)));
        const int w = std::max(1, static_cast<int>(std::lround(dp(30) * S.sheetW() / std::max(1, S.sheetH()))));
        const uint32_t v = S.drawingVersion(drawing) + 1;
        if (t.version == v && t.w == w && t.h == h) return t;
        t.version = v; t.w = w; t.h = h;
        const auto it = S.project()->doc.drawings.find(drawing);
        t.empty = it == S.project()->doc.drawings.end() || it->second.strokes.empty();
        if (t.empty) { t.px.clear(); return t; }
        Xform X;
        X.scale = std::min(static_cast<float>(w) / S.sheetW(), static_cast<float>(h) / S.sheetH());
        X.ox = (w - S.sheetW() * X.scale) * 0.5f;
        X.oy = (h - S.sheetH() * X.scale) * 0.5f;
        canvas::Layer layer(w, h);
        dpaint::paintDrawing(*S.project(), drawing, layer, true, &X);
        t.px.assign(static_cast<size_t>(w) * h * 4, 255);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const canvas::Tile* tile = layer.tile(x / canvas::kTile, y / canvas::kTile);
                if (!tile) continue;
                const uint8_t* s = tile->data() + ((y % canvas::kTile) * canvas::kTile + x % canvas::kTile) * 4;
                uint8_t* d = &t.px[(static_cast<size_t>(y) * w + x) * 4];
                for (int k = 0; k < 3; ++k) d[k] = static_cast<uint8_t>(std::min(255, s[k] + 255 - s[3]));  // sobre branco
            }
        return t;
    }

    void drawBar(Painter& g, app::Session& S, const Layout& L) {
        card(g, L.bar, dp(14));
        {
            const Box m = zone(L, Btn::Menu);
            const uint32_t c = cellBg(g, m, Btn::Menu);
            const float s = dp(15), x = m.x + (m.w - s) * 0.5f, y = m.y + (m.h - s) * 0.5f, t = s * 0.15f;
            g.line(x + t * 0.5f, y + s * 0.36f, x + s - t * 0.5f, y + s * 0.36f, t, c);
            g.line(x + t * 0.5f, y + s * 0.64f, x + s * 0.66f - t * 0.5f, y + s * 0.64f, t, c);
        }
        iconCell(g, L, Btn::More, path::kMore);
        iconCell(g, L, Btn::Camera, path::kVideocam);
        iconCell(g, L, Btn::Fit, path::kFit);
        iconCell(g, L, Btn::Studio, path::kMovie);
        iconCell(g, L, Btn::Reference, path::kImage);
        const pdoc::Doc& doc = S.project()->doc;
        const float ts = dp(11);
        if (S.layerCount() > L.rows) {  // risco: que parte da lista se vê
            const float n = static_cast<float>(S.layerCount()), all = L.names.h, x = L.names.x - dp(2.25f);
            g.rrect(Box{x, L.names.y, dp(1.5f), all}, dp(1), theme::kOutline);
            g.rrect(Box{x, L.names.y + all * listAt(S, vpos_) / (n * rowH()), dp(1.5f), all * static_cast<float>(L.rows) / n}, dp(1), theme::kInk);
        }
        g.clip(L.names);
        for (const Zone& z : L.zones) {
            if (z.hit.b != Btn::Layer) continue;
            const pdoc::Layer& l = doc.layers[static_cast<size_t>(z.hit.layer)];
            const bool on = z.hit.layer == S.layer(), up = l.id == lifted_, grip = S.layerCount() > 1;
            const Box b{z.box.x, L.y[static_cast<size_t>(z.hit.layer)], z.box.w, dp(30)};
            g.rrect(b, dp(8), up ? theme::kOutline : on ? theme::kActive : theme::kCell);
            g.border(b, dp(8), up ? dp(2) : dp(1), up ? theme::kBlue : on ? theme::kAccent : theme::kOutline);
            g.text(font_, ellipsize(l.name, ts, b.w - dp(grip ? 26 : 16)), b.x + dp(8), b.y + b.h * 0.5f + ts * 0.36f, ts, l.visible ? theme::kWhite : 0xFF8B9098u);
            if (grip)  // pega: seis pontos
                for (int i = 0; i < 6; ++i)
                    g.circle(b.x + b.w - dp(i % 2 ? 7.f : 11.f), b.y + b.h * 0.5f + static_cast<float>(i / 2 - 1) * dp(4.5f), dp(1.1f), up ? theme::kWhite : 0xFFA9ADB4u);
        }
        g.clip(L.strip);
        int64_t backed = -1;
        for (const Zone& z : L.zones) {
            if (z.hit.b != Btn::Frame) continue;
            const pdoc::Layer& l = doc.layers[static_cast<size_t>(z.hit.layer)];
            const int i = z.hit.frame;
            const Box b{L.strip.x + i * cellW() + dp(1.5f) - scroll_, L.y[static_cast<size_t>(z.hit.layer)], cellW() - dp(3), dp(30)};
            if (l.id == lifted_ && backed != l.id) {  // a linha levantada tapa as que passam por baixo
                backed = l.id;
                g.rrect(Box{L.strip.x, b.y, L.strip.w, b.h}, dp(8), theme::kBar);
            }
            const float radius = std::min(dp(8), b.w * 0.3f);
            const int64_t id = l.frames[static_cast<size_t>(i)];
            const Thumb* t = id >= 0 ? &thumb(S, id) : nullptr;
            const bool drawn = t && !t->empty, current = i == S.frame();
            if (drawn) g.thumbnail(t->px, t->w, t->h, b, radius);
            else g.rrect(b, radius, theme::kCell);
            g.border(b, radius, current ? dp(2) : dp(1), current ? theme::kAccent : theme::kOutline);
            // comprimidos, numera-se só de tantos em tantos frames (e o atual, se couber)
            const int every = std::max(1, static_cast<int>(std::ceil(dp(22) / cellW())));
            if (i % every != 0) continue;
            const float ns = dp(8.5f);  // pequeno, no canto de cima: não tapa o desenho
            g.text(font_, std::to_string(i + 1), b.x + std::min(dp(4), b.w * 0.15f), b.y + dp(3) + ns * 0.74f, ns, drawn ? theme::kDark : theme::kWhite);
        }
        const Box h = zone(L, Btn::Hold);
        if (h.w > 0) {
            const float grip = gripWidth(S);
            const Box bar{h.x + h.w * 0.5f - grip * 0.5f, h.y + dp(5), grip, dp(30)};
            g.clip(Box{L.strip.x, L.strip.y, L.strip.w + dp(3), L.strip.h});
            g.rrect(bar, dp(5), theme::kBlue);
            for (int k = -1; k <= 1; k += 2)  // dois riscos: "arrasta-me"
                g.rrect(Box{bar.x + bar.w * 0.5f + k * dp(2) - dp(0.75f), bar.y + bar.h * 0.3f, dp(1.5f), bar.h * 0.4f}, dp(0.75f), theme::kWhite);
        }
        g.unclip();
        moveTab(g, L.barTab, true);
    }

    /** Enquanto se arrasta a pega: até que frame vai o desenho. */
    void drawHoldBubble(Painter& g, app::Session& S, const Layout& L) const {
        const std::string text = "até ao frame " + std::to_string(S.holdEnd() + 1);
        const float ts = dp(12), tw = font_.width(text, ts) + dp(20);
        const float end = L.strip.x + (S.holdEnd() + 1) * cellW() - scroll_;
        const Box b{std::max(dp(4), std::min(end - tw * 0.5f, w_ - tw - dp(4))), timelineBottom ? L.bar.y - dp(36) : L.bar.y + L.bar.h + dp(14), tw, dp(28)};
        card(g, b, dp(10));
        g.text(font_, text, b.x + dp(10), b.y + b.h * 0.5f + ts * 0.36f, ts, theme::kWhite);
    }

    std::string ellipsize(std::string s, float size, float max) const {
        if (font_.width(s, size) <= max) return s;
        while (!s.empty() && font_.width(s + "…", size) > max) {
            while (!s.empty() && (static_cast<uint8_t>(s.back()) & 0xC0) == 0x80) s.pop_back();
            if (!s.empty()) s.pop_back();
        }
        return s + "…";
    }

    void drawPanel(Painter& g, app::Session& S, const Layout& L) const {
        card(g, L.panel, dp(14));
        {
            const Box c = zone(L, Btn::Swatch);
            g.circle(c.x + c.w * 0.5f, c.y + c.h * 0.5f, dp(15), theme::kInk);
            g.circle(c.x + c.w * 0.5f, c.y + c.h * 0.5f, dp(13), S.color | 0xFF000000u);
        }
        iconCell(g, L, Btn::Brush, path::kBrush, S.tool == app::Tool::Pen);
        iconCell(g, L, Btn::AddFrame, path::kAdd);
        iconCell(g, L, Btn::Undo, path::kUndo, false, S.canUndo() && !S.playing());
        iconCell(g, L, Btn::Redo, path::kRedo, false, S.canRedo() && !S.playing());
        iconCell(g, L, Btn::Play, S.playing() ? path::kPause : path::kPlay, S.playing());
        const float s = dp(15);
        {  // borracha
            const Box b = zone(L, Btn::Eraser);
            const uint32_t col = cellBg(g, b, Btn::Eraser, S.tool == app::Tool::Eraser);
            const float x = b.x + (b.w - s) * 0.5f, y = b.y + (b.h - s) * 0.5f, cx = x + s * 0.5f, cy = y + s * 0.5f;
            auto turned = [&](std::vector<float>& p, size_t from) {  // roda -45° à volta do centro
                for (size_t k = from; k < p.size();) {
                    const size_t n = static_cast<size_t>(p[k]);
                    for (size_t i = 0; i < n; ++i) {
                        const float dx = p[k + 1 + 2 * i] - cx, dy = p[k + 2 + 2 * i] - cy, q = 0.70710678f;
                        p[k + 1 + 2 * i] = cx + q * (dx + dy);
                        p[k + 2 + 2 * i] = cy + q * (dy - dx);
                    }
                    k += 1 + 2 * n;
                }
            };
            const Box body{x + s * 0.08f, y + s * 0.30f, s * 0.84f, s * 0.38f};
            std::vector<float> ring, fill;
            Painter::rrectPoly(ring, body.inset(-s * 0.04f), s * 0.12f);
            Painter::rrectPoly(ring, body.inset(s * 0.04f), s * 0.04f, true);
            turned(ring, 0);
            g.polys(ring, col);
            Painter::rrectPoly(fill, Box{body.x + body.w * 0.55f, body.y, body.w * 0.45f, body.h}, s * 0.08f);
            turned(fill, 0);
            g.polys(fill, col);
            g.line(x + s * 0.14f, y + s * 0.9f, x + s * 0.86f, y + s * 0.9f, s * 0.07f, col);
        }
        {  // laço: oval tracejada, nó e ponta
            const Box b = zone(L, Btn::Lasso);
            const uint32_t col = cellBg(g, b, Btn::Lasso, S.tool == app::Tool::Lasso);
            const float x = b.x + (b.w - s) * 0.5f, y = b.y + (b.h - s) * 0.5f;
            const float ox = x + s * 0.5f, oy = y + s * 0.375f, rx = s * 0.42f, ry = s * 0.275f;
            float walked = 0.f, px = ox + rx, py = oy;
            for (int i = 1; i <= 64; ++i) {
                const float a = i * 6.2831853f / 64, nx = ox + rx * std::cos(a), ny = oy + ry * std::sin(a);
                if (std::fmod(walked, s * 0.23f) < s * 0.14f) g.line(px, py, nx, ny, s * 0.08f, col);
                walked += std::hypot(nx - px, ny - py);
                px = nx; py = ny;
            }
            for (int i = 0; i < 16; ++i) {
                const float a = i * 6.2831853f / 16, c = (i + 1) * 6.2831853f / 16, r = s * 0.08f, kx = x + s * 0.30f, ky = y + s * 0.84f;
                g.line(kx + r * std::cos(a), ky + r * std::sin(a), kx + r * std::cos(c), ky + r * std::sin(c), s * 0.06f, col);
            }
            g.line(x + s * 0.36f, y + s * 0.77f, x + s * 0.46f, y + s * 0.64f, s * 0.06f, col);
        }
        for (const Btn id : {Btn::Prev, Btn::Next}) {
            const Box b = zone(L, id);
            const bool left = id == Btn::Prev;
            const bool can = !S.playing() && (left ? S.frame() > 0 : S.frame() < S.length() - 1);
            const uint32_t col = cellBg(g, b, id, false, can);
            const float x = b.x + (b.w - s) * 0.5f, y = b.y + (b.h - s) * 0.5f;
            const float back = left ? 0.72f : 0.28f, tip = left ? 0.24f : 0.76f;
            g.polys({3.f, x + s * back, y + s * 0.15f, x + s * tip, y + s * 0.5f, x + s * back, y + s * 0.85f}, col);
        }
        moveTab(g, L.panelTab, false);
    }

    static constexpr int kPickedCount = 5, kPaste = 3;
    void drawPicked(Painter& g, const Layout& L) const {
        if (L.picked.w <= 0.f) return;
        static constexpr const char* kNames[kPickedCount] = {"Duplicar", "Espelhar", "Copiar", "Colar", "Apagar"};
        card(g, L.picked, dp(12));
        const float ts = dp(12);
        for (const Zone& z : L.zones) {
            if (z.hit.b != Btn::Picked) continue;
            const Box& b = z.box;
            g.rrect(b, dp(8), theme::kCell);
            g.border(b, dp(8), dp(1), theme::kOutline);
            if (down_ == z.hit && !dragging_) g.rrect(b, dp(8), 0x28FFFFFFu);
            const char* name = kNames[z.hit.frame];
            g.text(font_, name, b.x + (b.w - font_.width(name, ts)) * 0.5f, b.y + b.h * 0.5f + ts * 0.36f, ts, theme::kInk);
        }
    }

    void drawPopup(Painter& g, app::Session& S, const Layout& L) {
        const Box& M = L.popup;
        card(g, M, dp(14));
        if (popup_ == Popup::Library) { drawLibrary(g, S, M); return; }
        if (popup_ == Popup::Rename) { drawRename(g, M); return; }
        if (popup_ == Popup::Colors) { drawColors(g, S, L); return; }
        const float ts = dp(13);
        for (const Zone& z : L.zones) {
            if (popup_ == Popup::Onion && z.hit.b == Btn::Item) {
                if (z.hit.frame == 0) {  // interruptor
                    const float cy = z.box.y + z.box.h * 0.5f, x = z.box.x + dp(6);
                    g.text(font_, "Onion skin", M.x + dp(14), M.y + dp(25), dp(15), theme::kInk);
                    g.rrect(Box{x, cy - dp(10), dp(38), dp(20)}, dp(10), S.onion ? theme::kBlue : theme::kOutline);
                    g.circle(x + (S.onion ? dp(28) : dp(10)), cy, dp(8), theme::kInk);
                    g.text(font_, "Mostrar frames vizinhos", x + dp(48), cy + ts * 0.36f, ts, theme::kInk);
                } else {
                    g.rrect(z.box, dp(8), theme::kAccent);
                    g.text(font_, "OK", z.box.x + (z.box.w - font_.width("OK", ts)) * 0.5f, z.box.y + z.box.h * 0.5f + ts * 0.36f, ts, theme::kBar);
                }
            } else if (popup_ == Popup::Onion && z.hit.b == Btn::Slider) {
                const int v = z.hit.layer == 0 ? S.onionBefore : S.onionAfter;
                const uint32_t tint = z.hit.layer == 0 ? 0xFFFF5C7Au : 0xFF3DD9A0u;
                char num[8];
                std::snprintf(num, sizeof num, "%d", v);
                g.text(font_, z.hit.layer == 0 ? "Frames anteriores (vermelho)" : "Frames seguintes (verde)", M.x + dp(14), z.box.y - dp(4), dp(11), theme::kInk);
                g.text(font_, num, M.x + M.w - dp(20), z.box.y - dp(4), dp(12), theme::kInk);
                const float x0 = M.x + dp(24), x1 = M.x + M.w - dp(24), cy = z.box.y + z.box.h * 0.5f;
                const float kx = x0 + (x1 - x0) * v / 3.f;
                g.line(x0, cy, x1, cy, dp(4), theme::kOutline);
                if (v > 0) g.line(x0, cy, kx, cy, dp(4), tint);
                for (int i = 0; i <= 3; ++i) g.circle(x0 + (x1 - x0) * i / 3.f, cy, dp(2.5f), theme::kInk);
                g.circle(kx, cy, dp(9), theme::kInk);
            } else if (z.hit.b == Btn::Item) {
                static const char* const layers[3] = {"Adicionar camada", "Adicionar cenário", "Configurar onion"};
                static const char* const frames[2] = {"Duplicar frame", "Apagar frame"};
                const bool shown = S.project()->doc.layers[static_cast<size_t>(S.layer())].visible;
                const char* const layer[5] = {"Mudar o nome", shown ? "Esconder" : "Mostrar", "Duplicar", "Duplicar vazia", "Apagar"};
                const bool props = popup_ == Popup::LayerProps, dead = props && z.hit.frame == 4 && S.layerCount() < 2;
                g.text(font_, props ? layer[z.hit.frame] : popup_ == Popup::LayerMenu ? layers[z.hit.frame] : frames[z.hit.frame], z.box.x + dp(8), z.box.y + z.box.h * 0.5f + ts * 0.36f, ts, dead ? theme::kDim : theme::kInk);
            } else if (z.hit.b == Btn::OpenLibrary) {  // o pincel escolhido: tocar abre a biblioteca
                cellBg(g, z.box, Btn::OpenLibrary);
                const float cx = z.box.x + z.box.w - dp(14), cy = z.box.y + z.box.h * 0.5f;
                g.text(font_, ellipsize(brushName(S), ts, z.box.w - dp(38)), z.box.x + dp(10), cy + ts * 0.36f, ts, theme::kWhite);
                g.line(cx - dp(3), cy - dp(5), cx + dp(2), cy, dp(1.8f), theme::kAccent);
                g.line(cx + dp(2), cy, cx - dp(3), cy + dp(5), dp(1.8f), theme::kAccent);
            } else if (z.hit.b == Btn::Slider) {
                const bool er = S.tool == app::Tool::Eraser;
                const bool size = z.hit.layer == 0;
                const bool ofLayer = z.hit.layer == 2;
                const float v = ofLayer ? static_cast<float>(S.project()->doc.layers[static_cast<size_t>(S.layer())].opacity) / 100.f : size ? (er ? S.eraserWidth : S.width) : (er ? S.eraserOpacity : S.opacity);
                char buf[48];
                if (size) std::snprintf(buf, sizeof buf, "Espessura %.1f", static_cast<double>(v));
                else std::snprintf(buf, sizeof buf, "Opacidade %d%%", static_cast<int>(std::lround(v * 100.f)));
                g.text(font_, buf, M.x + dp(12), z.box.y - dp(5), dp(12), theme::kInk);
                const float x0 = M.x + dp(20), x1 = M.x + M.w - dp(20), cy = z.box.y + z.box.h * 0.5f;
                const float u = std::max(0.f, std::min(1.f, size ? std::log(v / kMinSize) / std::log(kMaxSize / kMinSize) : v));
                g.line(x0, cy, x1, cy, dp(4), theme::kOutline);
                g.line(x0, cy, x0 + (x1 - x0) * u, cy, dp(4), theme::kBlue);
                g.circle(x0 + (x1 - x0) * u, cy, dp(9), theme::kInk);
            }
        }
    }

    font::Font font_;
    MaskCache masks_;
    int w_ = 0, h_ = 0;
    float insetTop_ = 0.f, insetBottom_ = 0.f;
    float scroll_ = 0.f;
    float holdBarX_ = 0.f;  // onde estava a barra quando se pegou na pega
    int ptr2_ = -1;  // segundo dedo na linha do tempo (esticar/comprimir)
    float x2_ = 0.f, pinchSpan_ = 1.f, pinchCell_ = kCellDefault, pinchFrame_ = 0.f;
    float vpos_ = 0.f, vgoal_ = 0.f, vspeed_ = 0.f;  // lista de camadas: onde está (píxeis), para onde vai e a que velocidade
    bool settling_ = false;
    int64_t lifted_ = -1;          // camada na mão (id)
    float grab_ = 0.f;             // onde o dedo a agarrou
    bool carried_ = false;         // já andou o bastante para mudar de lugar
    std::map<int64_t, float> glide_;  // linha de cada camada enquanto se arruma
    int64_t tickT_ = 0, moveT_ = 0;
    ColorTab colorTab_ = ColorTab::Wheel;
    colors::Hsv hsv_;              // a cor da roda (um cinzento não guarda a matiz na cor)
    bool picking_ = false, onRing_ = false;
    uint32_t before_ = 0xFF111111u, pickFrom_ = 0xFF111111u;  // a cor ao abrir o painel; a do início do toque
    float paletteScroll_ = 0.f;
    std::vector<uint32_t> ring_;
    int ringN_ = 0;
    std::vector<uint8_t> shade_;
    std::string name_;             // o nome que se está a escrever
    bool fresh_ = false;           // ainda não se tocou em nenhuma tecla
    int seenFrame_ = -1, seenLength_ = -1, seenLayer_ = -1, seenLayers_ = -1;
    bool expanded_ = false;
    Popup popup_ = Popup::None;
    int ptr_ = -1;
    Hit down_;
    int64_t downT_ = 0, lastTapT_ = 0, toastUntil_ = 0;
    Btn lastTap_ = Btn::None;
    bool dragging_ = false, longDone_ = false;
    float dx0_ = 0, dy0_ = 0, lx_ = 0, ly_ = 0, acc_ = 0;
    std::string toast_;
    std::map<int64_t, Thumb> thumbs_;
    int category_ = library::INK;
    LibraryTab tab_ = LibraryTab::All;
    std::string query_;
    bool keys_ = false;  // a escrever na pesquisa
    float catScroll_ = 0.f, listScroll_ = 0.f, budget_ = 0.f;
    std::map<std::string, float> sizes_;  // última espessura de cada pincel
    std::map<int, raster::Mask> samples_;
    int sampleW_ = 0, sampleH_ = 0;
    bool pending_ = false;
};

}  // namespace studio::ui
