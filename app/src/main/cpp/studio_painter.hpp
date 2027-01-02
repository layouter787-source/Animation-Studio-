// Pintura da interface sobre um buffer RGBA: retângulos de cantos redondos, ícones, letras, imagens. Partilhada pelo ecrã de desenho
// (studio_ui.hpp) e pelo ecrã dos projetos (studio_home.hpp).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

#include "studio_font.hpp"
#include "studio_icon.hpp"
#include "studio_raster.hpp"
#include "studio_stroke.hpp"
#include "studio_tone.hpp"

namespace studio::ui {

struct Box {
    float x = 0, y = 0, w = 0, h = 0;
    bool has(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; }
    Box inset(float d) const { return Box{x + d, y + d, w - 2 * d, h - 2 * d}; }
};

/** Cores (0xAARRGGBB) do tema cinzento. */
namespace theme {
// Estas mudam com a cor da interface (studio_tones.hpp). Num tema claro trocam-se os papéis: a letra é escura e kDark (o fundo de um campo e a letra
// em cima do que está escolhido) é branco. kWhite é branco de verdade: a folha, e a letra em cima da cor de ação.
inline uint32_t kBar = 0xFF3C4149u, kCell = 0xFF4F545Bu, kOutline = 0xFF666A71u, kActive = 0xFF585D64u, kAccent = 0xFFC8CCD4u,
                kBlue = 0xFF5279F0u, kDark = 0xFF1B1E24u, kBack = 0xFF25282Du, kPaper = 0xFF31353Bu;  // os dois últimos: o fundo da lista dos projetos e um cartão
inline uint32_t kInk = 0xFFF1F2F5u, kStrong = 0xFFFFFFFFu, kSoft = 0xFFA9ADB4u, kDim = 0x80A9ADB4u, kDanger = 0xFFFF8A85u,  // a letra: normal, forte, nota, apagada, perigo
                kPress = 0x28FFFFFFu, kTrack = 0x0EFFFFFFu,  // por cima do que se carrega; o fundo de uma linha sem frames
                kTint = 0x19FFFFFFu, kTintOn = 0x2CFFFFFFu;  // células sobre um painel que deixa ver um pouco o que está por baixo
constexpr uint32_t kWhite = 0xFFFFFFFFu, kNight = 0xFF1B1E24u;  // não mudam: para cima da folha ou de uma cor
// Uma só regra em toda a app. Cantos (dp): um painel, uma tecla, um frame (quase reto, como uma folha de animação). Letras: título, texto, nota.
// Sem contornos nas teclas nem nos painéis. O que está escolhido é claro (kAccent): a tecla enche-se, um objeto (frame, camada, pincel, formato) leva um
// contorno. A cor de ação (kBlue: azul no tema de origem) é só da ação principal, do que se arrasta e do que está ligado.
constexpr float kPanel = 10.f, kKey = 6.f, kCel = 2.5f, kTitle = 14.f, kText = 13.f, kNote = 11.f;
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
constexpr const char* kFolder = "M10 4H4c-1.1 0-1.99.9-1.99 2L2 18c0 1.1.9 2 2 2h16c1.1 0 2-.9 2-2V8c0-1.1-.9-2-2-2h-8l-2-2z";
constexpr const char* kNewFolder = "M20 6h-8l-2-2H4c-1.11 0-1.99.89-1.99 2L2 18c0 1.11.89 2 2 2h16c1.11 0 2-.89 2-2V8c0-1.11-.89-2-2-2zm-1 8h-3v3h-2v-3h-3v-2h3V9h2v3h3v2z";
constexpr const char* kCube = "M12 1.5L2.5 7v10l9.5 5.5 9.5-5.5V7L12 1.5zM12 3.8L18.4 7.5 12 11.2 5.6 7.5 12 3.8zM4.5 9.2L11 13v6.9l-6.5-3.8V9.2zM13 19.9V13l6.5-3.8v6.9L13 19.9z";  // desenhado aqui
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
            int same = 0;  // num painel liso a conta é sempre a mesma: faz-se uma vez
            uint32_t was = 0, is = 0;
            for (int x = x0; x < x1; ++x, ++cov, d += 4) {
                if (!*cov) continue;
                if (*cov == 255 && solid) { std::memcpy(d, rgba, 4); continue; }
                uint32_t px;
                std::memcpy(&px, d, 4);
                if (*cov != same || px != was) {
                    was = px; same = *cov;
                    blend(d, c, *cov);
                    std::memcpy(&is, d, 4);
                } else std::memcpy(d, &is, 4);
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
    /** Uma forma que muda a cada imagem: não se guarda. */
    void fresh(const std::vector<float>& p, uint32_t argb, uint32_t argb2 = 0) { mask(raster::fillNonZero(p, w_, h_), argb, argb2); }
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
    /** Retângulo direito, ao píxel mais próximo: para muitos e pequenos (as ondas do som). */
    void rect(const Box& b, uint32_t argb) {
        const int x0 = std::max(cx0_, static_cast<int>(std::lround(b.x))), x1 = std::min(cx1_, std::max(static_cast<int>(std::lround(b.x)) + 1, static_cast<int>(std::lround(b.x + b.w))));
        const int y0 = std::max(cy0_, static_cast<int>(std::lround(b.y))), y1 = std::min(cy1_, std::max(static_cast<int>(std::lround(b.y)) + 1, static_cast<int>(std::lround(b.y + b.h))));
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x) blend(p_ + static_cast<size_t>(y) * stride_ + static_cast<size_t>(x) * 4, argb, 255);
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
    /** Uma linha de pontas redondas sem máscara: só passa pelos píxeis dela. Para as que mudam a cada imagem ou atravessam o ecrã. */
    void capsule(float ax, float ay, float bx, float by, float width, uint32_t argb) {
        const float r = width * 0.5f, dx = bx - ax, dy = by - ay, len = std::hypot(dx, dy);
        const bool tall = std::fabs(dy) > std::fabs(dx);
        const float reach = (r + 1.f) * (len > 0.f ? len / std::max(std::fabs(dx), std::fabs(dy)) : 1.f);  // para cada lado, na outra direção
        const float p0 = tall ? ay : ax, p1 = tall ? by : bx, q0 = tall ? ax : ay, q1 = tall ? bx : by;
        const int lo = tall ? cy0_ : cx0_, hi = tall ? cy1_ : cx1_, qlo = tall ? cx0_ : cy0_, qhi = tall ? cx1_ : cy1_;
        const auto in = [](float v, int l, int h) { return static_cast<int>(std::max(static_cast<float>(l), std::min(static_cast<float>(h), v))); };
        for (int i = in(std::floor(std::min(p0, p1) - r - 1.f), lo, hi), e = in(std::ceil(std::max(p0, p1) + r + 1.f), lo, hi); i < e; ++i) {
            const float at = static_cast<float>(i) + 0.5f, u = p1 == p0 ? 0.f : std::max(0.f, std::min(1.f, (at - p0) / (p1 - p0))), mid = q0 + (q1 - q0) * u;
            for (int j = in(std::floor(mid - reach - 1.f), qlo, qhi), f = in(std::ceil(mid + reach + 1.f), qlo, qhi); j < f; ++j) {
                const float x = static_cast<float>(tall ? j : i) + 0.5f, y = static_cast<float>(tall ? i : j) + 0.5f;
                const float k = len > 0.f ? std::max(0.f, std::min(1.f, ((x - ax) * dx + (y - ay) * dy) / (len * len))) : 0.f;
                const float c = r + 0.5f - std::hypot(x - ax - dx * k, y - ay - dy * k);
                if (c > 0.f) blend(p_ + static_cast<size_t>(tall ? i : j) * stride_ + static_cast<size_t>(tall ? j : i) * 4, argb, static_cast<int>(std::min(1.f, c) * 255.f + 0.5f));
            }
        }
    }
    /** Sombra suave por baixo de um retângulo de cantos redondos [b] (raio [r]), descida [dy] e esbatida em [blur] até nada, sem borda nem degraus:
     *  cada píxel leva a força pela distância à forma (uma curva lisa), e dentro da forma não se pinta (o botão tapa-a, mesmo que seja meio transparente). */
    void softShadow(const Box& b, float r, float dy, float blur, uint32_t argb, float squash = 1.f) {  // [squash] > 1: espalha-se menos para cima e para baixo
        if (blur <= 0.f || (argb >> 24) == 0) return;
        r = std::min(r, std::min(b.w, b.h) * 0.5f);
        const float cx = b.x + b.w * 0.5f, cy = b.y + b.h * 0.5f + dy, hx = b.w * 0.5f - r, hy = b.h * 0.5f - r;
        const auto sd = [&](float x, float y, float ox, float oy) {  // distância com sinal à forma posta em (ox, oy)
            const float qx = std::fabs(x - ox) - hx, qy = std::fabs(y - oy) - hy;
            return std::hypot(std::max(qx, 0.f), std::max(qy, 0.f)) + std::min(std::max(qx, qy), 0.f) - r;
        };
        const int x0 = std::max(cx0_, static_cast<int>(std::floor(b.x - blur))), x1 = std::min(cx1_, static_cast<int>(std::ceil(b.x + b.w + blur)));
        const float tall = blur / std::max(1.f, squash);
        const int y0 = std::max(cy0_, static_cast<int>(std::floor(b.y + dy - tall))), y1 = std::min(cy1_, static_cast<int>(std::ceil(b.y + b.h + dy + tall)));
        const float bx = b.x + b.w * 0.5f, by = b.y + b.h * 0.5f;
        for (int y = y0; y < y1; ++y) {
            const float py = static_cast<float>(y) + 0.5f;
            for (int x = x0; x < x1; ++x) {
                const float px = static_cast<float>(x) + 0.5f;
                const float inside = -sd(px, py, bx, by);  // > 0 dentro do próprio botão
                if (inside > 0.5f) continue;
                const float qy = py < cy - hy ? cy - hy + (py - (cy - hy)) * squash : py > cy + hy ? cy + hy + (py - (cy + hy)) * squash : py;
                const float d = sd(px, qy, cx, cy);
                const float u = std::max(0.f, std::min(1.f, (d + blur * 0.35f) / blur));  // começa um pouco por dentro da forma descida
                const float k = (1.f - u) * (1.f - u) * (1.f + 2.f * u) * std::min(1.f, 0.5f - inside);  // curva lisa até zero
                if (k > 0.002f) blend(p_ + static_cast<size_t>(y) * stride_ + static_cast<size_t>(x) * 4, argb, static_cast<int>(k * 255.f + 0.5f));
            }
        }
    }
    /** Uma luz dentro de uma pílula [b]: mais forte em [at] e a apagar-se para os lados numa curva em sino de largura [spread], píxel a píxel
     *  (sem tiras, por isso sem faixas nem riscas), e nunca fora da pílula (a beira leva a cobertura de cada píxel). */
    void sheen(const Box& b, float at, float spread, float peak, uint32_t rgb) {
        if (peak <= 0.f || spread <= 0.f) return;
        const float r = b.h * 0.5f, cy = b.y + r, hx = b.w * 0.5f - r, mx = b.x + b.w * 0.5f;
        const int x0 = std::max({cx0_, static_cast<int>(std::floor(b.x)), static_cast<int>(std::floor(at - spread * 3.f))});
        const int x1 = std::min({cx1_, static_cast<int>(std::ceil(b.x + b.w)), static_cast<int>(std::ceil(at + spread * 3.f))});
        const int y0 = std::max(cy0_, static_cast<int>(std::floor(b.y))), y1 = std::min(cy1_, static_cast<int>(std::ceil(b.y + b.h)));
        for (int x = x0; x < x1; ++x) {
            const float px = static_cast<float>(x) + 0.5f, d = (px - at) / spread, k = peak * std::exp(-d * d);
            if (k < 0.002f) continue;
            const float qx = std::max(0.f, std::fabs(px - mx) - hx);
            for (int y = y0; y < y1; ++y) {
                const float py = static_cast<float>(y) + 0.5f, cov = std::min(1.f, std::max(0.f, r + 0.5f - std::hypot(qx, py - cy)));
                if (cov > 0.f) blend(p_ + static_cast<size_t>(y) * stride_ + static_cast<size_t>(x) * 4, 0xFF000000u | rgb, static_cast<int>(k * cov * 255.f + 0.5f));
            }
        }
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
    /** Uma imagem que enche a caixa [b] sem se deformar: corta-se o que sobra. */
    void cover(const std::vector<uint8_t>& rgba, int iw, int ih, const Box& b, float r) {
        const int w = std::max(1, static_cast<int>(std::lround(b.w))), h = std::max(1, static_cast<int>(std::lround(b.h)));
        const float k = std::min(static_cast<float>(iw) / w, static_cast<float>(ih) / h), ox = (iw - w * k) * 0.5f, oy = (ih - h * k) * 0.5f;
        std::vector<uint8_t> out(static_cast<size_t>(w) * h * 4);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {  // média do pedaço que cabe em cada píxel
                const int x0 = std::min(iw - 1, static_cast<int>(ox + x * k)), x1 = std::max(x0 + 1, std::min(iw, static_cast<int>(ox + (x + 1) * k)));
                const int y0 = std::min(ih - 1, static_cast<int>(oy + y * k)), y1 = std::max(y0 + 1, std::min(ih, static_cast<int>(oy + (y + 1) * k)));
                int sum[3] = {0, 0, 0};
                for (int j = y0; j < y1; ++j) for (int i = x0; i < x1; ++i) for (int c = 0; c < 3; ++c) sum[c] += rgba[(static_cast<size_t>(j) * iw + i) * 4 + c];
                const int n = (x1 - x0) * (y1 - y0);
                for (int c = 0; c < 3; ++c) out[(static_cast<size_t>(y) * w + x) * 4 + c] = static_cast<uint8_t>(sum[c] / n);
            }
        image(out, w, h, b, r);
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

    static uint32_t mix(uint32_t a, uint32_t b, float t) {
        uint32_t o = 0;
        for (int s = 0; s < 32; s += 8) {
            const float u = static_cast<float>((a >> s) & 255), v = static_cast<float>((b >> s) & 255);
            o |= static_cast<uint32_t>(std::lround(u + (v - u) * t)) << s;
        }
        return o;
    }
private:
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

/** A marca do Google: o "G" das regras de marca do Google para o botão de entrar, com as quatro formas e cores dele (em 48 unidades), sem
 *  mudar nada. [x], [y] é o meio, [size] o lado. */
inline void googleMark(Painter& g, float x, float y, float size) {
    static constexpr const char* kParts[4] = {
        "M24 9.5c3.54 0 6.71 1.22 9.21 3.6l6.85-6.85C35.9 2.38 30.47 0 24 0 14.62 0 6.51 5.38 2.56 13.22l7.98 6.19C12.43 13.72 17.74 9.5 24 9.5z",
        "M46.98 24.55c0-1.57-.15-3.09-.38-4.55H24v9.02h12.94c-.58 2.96-2.26 5.48-4.78 7.18l7.73 6c4.51-4.18 7.09-10.36 7.09-17.65z",
        "M10.53 28.59c-.48-1.45-.76-2.99-.76-4.59s.27-3.14.76-4.59l-7.98-6.19C.92 16.46 0 20.12 0 24c0 3.88.92 7.54 2.56 10.78l7.97-6.19z",
        "M24 48c6.48 0 11.93-2.13 15.89-5.81l-7.73-6c-2.15 1.45-4.92 2.3-8.16 2.3-6.26 0-11.57-4.22-13.47-9.91l-7.98 6.19C6.51 42.62 14.62 48 24 48z"};
    static constexpr uint32_t kInk[4] = {0xFFEA4335u, 0xFF4285F4u, 0xFFFBBC05u, 0xFF34A853u};  // vermelho, azul, amarelo, verde
    const float half = size * 0.5f;  // icon() lê 24 unidades por [size]; o G tem 48
    for (int i = 0; i < 4; ++i) g.icon(kParts[i], Box{x - half, y - half, half, half}, half, kInk[i]);
}

}  // namespace studio::ui
