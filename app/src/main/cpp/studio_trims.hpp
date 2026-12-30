#pragma once
/*
 * Recortar, máscaras e curvas do editor de vídeo: as contas do que os dedos fazem e as miniaturas. Não sabe nada do ecrã.
 */
#include <algorithm>
#include <cmath>
#include <vector>

#include "studio_film.hpp"

namespace studio::trims {

/** Os formatos de recorte. 0 = à vontade. */
struct Cut { const char* name; float ratio; };
constexpr Cut kCuts[] = {{"Livre", 0.f}, {"1:1", 1.f}, {"4:5", 0.8f}, {"9:16", 0.5625f}, {"16:9", 16.f / 9.f}, {"4:3", 4.f / 3.f}, {"3:4", 0.75f}, {"21:9", 21.f / 9.f}};
constexpr int kCutCount = static_cast<int>(sizeof kCuts / sizeof kCuts[0]);

/** As pegas de um recorte: as beiras em que mexem, somadas; [Whole] leva-o inteiro. */
enum Grip : int { Whole = 0, Left = 1, Right = 2, Top = 4, Bottom = 8 };
constexpr int kGrips[] = {Left | Top, Right | Top, Right | Bottom, Left | Bottom, Left, Right, Top, Bottom};

/** O maior recorte com esta forma, ao meio do que já lá estava. [aspect]: a largura da imagem a dividir pela altura. */
inline film::Crop framed(const film::Crop& c, float ratio, float aspect) {
    if (ratio <= 0.f) return c;
    const float k = ratio / aspect, w = std::min(1.f, k), h = w / k;  // em partes da imagem
    const float cx = (c.l + 1.f - c.r) * 0.5f, cy = (c.t + 1.f - c.b) * 0.5f;
    const float x = std::max(0.f, std::min(1.f - w, cx - w * 0.5f)), y = std::max(0.f, std::min(1.f - h, cy - h * 0.5f));
    return film::tidy(film::Crop{x, y, 1.f - x - w, 1.f - y - h});
}
/** O recorte [c] com a pega [grip] levada ([u], [v]), em partes da imagem. Com [ratio] > 0 a forma não muda. */
inline film::Crop pulled(const film::Crop& c, int grip, float u, float v, float ratio, float aspect) {
    float x0 = c.l, x1 = 1.f - c.r, y0 = c.t, y1 = 1.f - c.b;
    const float least = film::kLeastCrop;
    const auto within = [](float q, float a, float b) { return std::max(a, std::min(std::max(a, b), q)); };
    if (grip == Whole) {
        const float w = x1 - x0, h = y1 - y0;
        x0 = within(x0 + u, 0.f, 1.f - w); y0 = within(y0 + v, 0.f, 1.f - h);
        return {x0, y0, std::max(0.f, 1.f - x0 - w), std::max(0.f, 1.f - y0 - h)};
    }
    if (ratio <= 0.f) {
        if (grip & Left) x0 = within(x0 + u, 0.f, x1 - least);
        if (grip & Right) x1 = within(x1 + u, x0 + least, 1.f);
        if (grip & Top) y0 = within(y0 + v, 0.f, y1 - least);
        if (grip & Bottom) y1 = within(y1 + v, y0 + least, 1.f);
        return {x0, y0, 1.f - x1, 1.f - y1};
    }
    const float k = ratio / aspect;
    const bool wide = grip & (Left | Right), tall = grip & (Top | Bottom);
    const float w = x1 - x0 + (grip & Left ? -u : u), h = y1 - y0 + (grip & Top ? -v : v), cx = (x0 + x1) * 0.5f, cy = (y0 + y1) * 0.5f;
    const float roomX = grip & Left ? x1 : grip & Right ? 1.f - x0 : 2.f * std::min(cx, 1.f - cx), roomY = grip & Top ? y1 : grip & Bottom ? 1.f - y0 : 2.f * std::min(cy, 1.f - cy);
    const float most = std::min(roomX, roomY * k), few = std::min(most, std::max(least, least * k));
    const float W = within(wide && tall ? std::max(w, h * k) : wide ? w : h * k, few, most), H = W / k;
    if (grip & Left) x0 = x1 - W; else if (grip & Right) x1 = x0 + W; else { x0 = cx - W * 0.5f; x1 = cx + W * 0.5f; }
    if (grip & Top) y0 = y1 - H; else if (grip & Bottom) y1 = y0 + H; else { y0 = cy - H * 0.5f; y1 = cy + H * 0.5f; }
    return {std::max(0.f, x0), std::max(0.f, y0), std::max(0.f, 1.f - x1), std::max(0.f, 1.f - y1)};
}
/** Em que é que uma forma cresce: a [Metade] não tem tamanho, a [Faixa] só tem altura. */
inline bool sized(int shape) { return shape > 0 && shape != 4; }
inline bool broad(int shape) { return sized(shape) && shape != 5; }

/** O ponto [i] da curva [b] levado para ([x], [y]), de 0 a 255, sem passar pelos vizinhos. */
inline grade::Bend moved(grade::Bend b, int i, int x, int y) {
    if (i < 0 || static_cast<size_t>(i) >= b.size()) return b;
    const size_t k = static_cast<size_t>(i);
    const int lo = k ? b[k - 1].x + 4 : 0, hi = k + 1 < b.size() ? b[k + 1].x - 4 : 255;
    b[k].x = std::max(lo, std::min(std::max(lo, hi), x));
    b[k].y = std::max(0, std::min(255, y));
    return b;
}
/** Os pontos que se veem: uma curva a direito tem os das pontas. */
inline grade::Bend dots(const grade::Bend& b) { return b.empty() ? grade::Bend{{0, 0}, {255, 255}} : b; }
/** Mais um ponto. Devolve o número dele, ou -1 se já não cabe. */
inline int add(grade::Bend& b, int x, int y) {
    if (b.size() >= static_cast<size_t>(grade::kMostDots)) return -1;
    size_t k = 0;
    while (k < b.size() && b[k].x < x) ++k;
    if ((k > 0 && x - b[k - 1].x < 4) || (k < b.size() && b[k].x - x < 4)) return -1;
    b.insert(b.begin() + static_cast<std::ptrdiff_t>(k), grade::Dot{x, std::max(0, std::min(255, y))});
    return static_cast<int>(k);
}

/** A miniatura [rgba] vista pela forma [shape], sobre cinzento. */
inline std::vector<uint8_t> masked(int shape, const std::vector<uint8_t>& rgba, int w, int h) {
    if (!shape) return rgba;
    std::vector<float> px(rgba.size());
    for (size_t i = 0; i < px.size(); ++i) px[i] = static_cast<float>(rgba[i]) / 255.f;
    fx::Live l;
    l.kind = fx::kMasking; l.force = 1.f; l.time = static_cast<float>(shape);
    l.more = {0.f, 0.f, 0.38f, shape == 5 ? 0.2f : 0.38f, 0.f, 0.f};
    fx::Where at;
    at.in.w = at.in.iw = static_cast<float>(w); at.in.h = at.in.ih = static_cast<float>(h);
    fx::apply({l}, at, px, 0, 0, w, h);
    std::vector<uint8_t> out(px.size());
    for (size_t i = 0; i < px.size(); i += 4) { for (size_t c = 0; c < 3; ++c) out[i + c] = static_cast<uint8_t>(std::min(1.f, px[i + c] + (1.f - px[i + 3]) * 0.82f) * 255.f + 0.5f); out[i + 3] = 255; }
    return out;
}
/** A miniatura [rgba] dobrada por [n], sobre cinzento. */
inline std::vector<uint8_t> bent(const warp::Net& n, const std::vector<uint8_t>& rgba, int w, int h) {
    std::vector<float> px(rgba.size());
    for (size_t i = 0; i < px.size(); ++i) px[i] = static_cast<float>(rgba[i]) / 255.f;
    fx::Live l;
    l.kind = fx::kFolding; l.force = 1.f; l.net.assign(n.begin(), n.end());
    fx::Where at;  // mais pequena, para caber dobrada
    at.in.w = at.in.iw = static_cast<float>(w); at.in.h = at.in.ih = static_cast<float>(h);
    at.in.piece = Xform::around(static_cast<float>(w) * 0.5f, static_cast<float>(h) * 0.5f, 0.74f, 0.f);
    std::vector<float> small(px.size(), 0.f);
    const float lift = 1.f / 0.74f;
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        const float u = (static_cast<float>(x) + 0.5f - static_cast<float>(w) * 0.5f) * lift + static_cast<float>(w) * 0.5f, v = (static_cast<float>(y) + 0.5f - static_cast<float>(h) * 0.5f) * lift + static_cast<float>(h) * 0.5f;
        if (u < 0.f || v < 0.f || u >= static_cast<float>(w) || v >= static_cast<float>(h)) continue;
        std::copy_n(&px[(static_cast<size_t>(v) * static_cast<size_t>(w) + static_cast<size_t>(u)) * 4], 4, &small[(static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4]);
    }
    fx::apply({l}, at, small, 0, 0, w, h);
    std::vector<uint8_t> out(px.size());
    for (size_t i = 0; i < px.size(); i += 4) { for (size_t c = 0; c < 3; ++c) out[i + c] = static_cast<uint8_t>(std::min(1.f, small[i + c] + (1.f - small[i + 3]) * 0.3f) * 255.f + 0.5f); out[i + 3] = 255; }
    return out;
}
/** A miniatura misturada, pelo modo [mode], com um pôr do sol que está por baixo. */
inline std::vector<uint8_t> blended(int mode, const std::vector<uint8_t>& rgba, int w, int h, const std::vector<uint8_t>& under, int32_t back) {
    std::vector<uint8_t> out(rgba.size());
    const bool pictured = under.size() == rgba.size();
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        const size_t i = (static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4;
        float d[4] = {0.f, 0.f, 0.f, 1.f}, s[4];
        for (size_t c = 0; c < 3; ++c) d[c] = static_cast<float>(pictured ? under[i + c] : static_cast<uint8_t>(back >> (16 - 8 * static_cast<int>(c)))) / 255.f;
        for (int c = 0; c < 4; ++c) s[c] = static_cast<float>(rgba[i + static_cast<size_t>(c)]) / 255.f;
        style::over(d, s, mode, false);
        for (int c = 0; c < 4; ++c) out[i + static_cast<size_t>(c)] = static_cast<uint8_t>(std::max(0.f, std::min(1.f, d[c])) * 255.f + 0.5f);
    }
    return out;
}

/** O desenho de uma velocidade que muda: ao fundo o princípio do pedaço à esquerda, e mais alto onde vai mais depressa. */
inline std::vector<uint8_t> ramped(int kind, int w, int h) {
    std::vector<uint8_t> out(static_cast<size_t>(w) * static_cast<size_t>(h) * 4, 255);
    const auto high = [&](float x) { const float k = static_cast<float>(film::rampSpeed(kind, x / static_cast<float>(w - 1))); return static_cast<float>(h) * (0.5f - 0.3f * std::log(k) / std::log(3.4f)); };
    const float thick = std::max(1.2f, static_cast<float>(h) * 0.035f);
    std::vector<float> way(static_cast<size_t>(w) + 1);  // a curva em pedacinhos: a grossura é a mesma suba ela muito ou pouco
    for (int x = 0; x <= w; ++x) way[static_cast<size_t>(x)] = high(static_cast<float>(x));
    const int reach = static_cast<int>(thick) + 2;
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        const float fx = static_cast<float>(x) + 0.5f, fy = static_cast<float>(y) + 0.5f, at = high(fx);
        float far = 1e9f;
        for (int k = std::max(0, x - reach); k <= std::min(w - 1, x + reach); ++k) {
            const float ay = way[static_cast<size_t>(k)], dy = way[static_cast<size_t>(k) + 1] - ay, px = fx - static_cast<float>(k), py = fy - ay, u = std::max(0.f, std::min(1.f, (px + py * dy) / (1.f + dy * dy)));
            far = std::min(far, std::hypot(px - u, py - u * dy));
        }
        const float line = std::max(0.f, std::min(1.f, thick + 0.5f - far)), under = fy > at ? 0.30f - 0.24f * (fy - at) / static_cast<float>(h) : 0.f;
        const float mid = std::fabs(fy - static_cast<float>(h) * 0.5f) < 0.6f && x / 4 % 2 == 0 ? 0.16f : 0.f;  // a velocidade normal
        const float paper[3] = {38, 41, 48}, ink[3] = {92, 128, 245}, white[3] = {240, 243, 250};
        for (int c = 0; c < 3; ++c) {
            float v = paper[c] + (ink[c] - paper[c]) * std::max(0.f, under) + (white[c] - paper[c]) * mid;
            v += (white[c] - v) * line;
            out[(static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4 + static_cast<size_t>(c)] = static_cast<uint8_t>(v + 0.5f);
        }
    }
    return out;
}

}  // namespace studio::trims
