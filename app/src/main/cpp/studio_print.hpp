// Uma imagem do telemóvel posta numa peça 3D: de que lado vem, a que tamanho, rodada para onde, e o que há para lá da beira dela. Só contas: em que ponto da
// imagem cai cada canto de cada face, e a imagem já por cima da cor da peça. O que sai é um material vulgar, igual no ecrã, no filme e no ficheiro GLB.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

#include "studio_photo.hpp"
#include "studio_png.hpp"
#include "studio_stills.hpp"
#include "studio_world.hpp"

namespace studio::print {

using world::Vec;

constexpr int kSide = 1024, kTwice = 768;  // o lado maior de uma imagem; e o de cada uma quando vão quatro, espelhadas
/** Uma imagem, partilhada por todas as peças que a levam: o ficheiro, que é o que se guarda, e os pontos dela. */
struct Art {
    std::vector<uint8_t> file;
    png::Image image;
    bool clear = false;  // tem partes transparentes
    float shape() const { return static_cast<float>(image.w) / static_cast<float>(std::max(1, image.h)); }
};
/** A mesma imagem com o lado maior em [side], pela média do que cada ponto tapa. */
inline png::Image fitted(const png::Image& in, int side) {
    const int most = std::max(in.w, in.h);
    if (most <= side) return in;
    png::Image o;
    o.w = std::max(1, in.w * side / most); o.h = std::max(1, in.h * side / most);
    o.rgba.resize(static_cast<size_t>(o.w) * static_cast<size_t>(o.h) * 4);
    const float kx = static_cast<float>(in.w) / static_cast<float>(o.w), ky = static_cast<float>(in.h) / static_cast<float>(o.h);
    for (int y = 0; y < o.h; ++y) for (int x = 0; x < o.w; ++x) {
        const float x0 = static_cast<float>(x) * kx, x1 = x0 + kx, y0 = static_cast<float>(y) * ky, y1 = y0 + ky;
        float c[4] = {0, 0, 0, 0}, all = 0;
        for (int j = static_cast<int>(y0); j < in.h && static_cast<float>(j) < y1; ++j) for (int i = static_cast<int>(x0); i < in.w && static_cast<float>(i) < x1; ++i) {
            const uint8_t* q = &in.rgba[(static_cast<size_t>(j) * static_cast<size_t>(in.w) + static_cast<size_t>(i)) * 4];
            const float part = (std::min(x1, static_cast<float>(i + 1)) - std::max(x0, static_cast<float>(i))) * (std::min(y1, static_cast<float>(j + 1)) - std::max(y0, static_cast<float>(j))), a = part * q[3];
            for (int k = 0; k < 3; ++k) c[k] += a * q[k];
            c[3] += a; all += part;
        }
        uint8_t* to = &o.rgba[(static_cast<size_t>(y) * static_cast<size_t>(o.w) + static_cast<size_t>(x)) * 4];
        for (int k = 0; k < 3; ++k) to[k] = c[3] > 0 ? static_cast<uint8_t>(c[k] / c[3] + 0.5f) : 0;
        to[3] = all > 0 ? static_cast<uint8_t>(c[3] / all + 0.5f) : 0;
    }
    return o;
}
/** Abre um ficheiro de imagem. Se for maior do que se usa, guarda-se já pequena: uma fotografia inteira só ocuparia espaço. */
inline std::shared_ptr<const Art> open(std::vector<uint8_t> file) {
    auto a = std::make_shared<Art>();
    if (file.empty() || !photo::open(file.data(), file.size(), &a->image) || a->image.w < 1 || a->image.h < 1) return nullptr;
    const bool big = std::max(a->image.w, a->image.h) > kSide;
    if (big) a->image = fitted(a->image, kSide);
    for (size_t i = 3; i < a->image.rgba.size() && !a->clear; i += 4) a->clear = a->image.rgba[i] < 250;
    if (big) { stills::Png out; file = out.encode(a->image.rgba.data(), a->image.w, a->image.h, a->clear); }
    a->file = std::move(file);
    return a;
}

/** De que lado vem a imagem. */
enum Way : int { Around, Front, Roll, Globe, kWays };
/** O que há para lá da beira dela. */
enum Edge : int { Repeat, Mirror, Once, kEdges };
struct Print {
    std::shared_ptr<const Art> art;  // nula: não há imagem
    int way = Around, edge = Repeat;
    int size = 50, turn = 0, x = 0, y = 0, deep = 0;  // 0 a 100; -180 a 180 graus; -100 a 100 (uma imagem inteira para cada lado); 0 a 100
    bool operator==(const Print& o) const { return art == o.art && (!art || (way == o.way && edge == o.edge && size == o.size && turn == o.turn && x == o.x && y == o.y && deep == o.deep)); }
    bool operator!=(const Print& o) const { return !(*this == o); }
    /** Cai no mesmo sítio? O relevo e o que está para lá da beira não mudam isso, salvo o espelho, que leva quatro imagens. */
    bool sits(const Print& o) const { return !art == !o.art && (!art || (art->shape() == o.art->shape() && way == o.way && edge == o.edge && size == o.size && turn == o.turn && x == o.x && y == o.y)); }
};
inline Print sane(Print p) {
    const auto in = [](int v, int a, int b) { return std::max(a, std::min(b, v)); };
    p.way = in(p.way, 0, kWays - 1); p.edge = in(p.edge, 0, kEdges - 1);
    p.size = in(p.size, 0, 100); p.turn = in(p.turn, -180, 180); p.x = in(p.x, -100, 100); p.y = in(p.y, -100, 100); p.deep = in(p.deep, 0, 100);
    return p;
}

/** Onde cai cada ponto de uma peça que vai de [low] a [high], já com o tamanho que tem no mundo: assim esticar a peça não estica a imagem. */
class Caster {
public:
    Caster(const Print& p, Vec low, Vec high) : p_(p), mid_((low + high) * 0.5f) {
        const Vec s = high - low;
        const float a = p.art ? std::max(1e-3f, p.art->shape()) : 1.f, by = std::exp2(static_cast<float>(p.size - 50) / 12.5f);
        float w = 1.f;
        if (p.way == Around) { const float e = std::max({s.x, s.y, s.z, 1e-4f}); w = a > 1.f ? e * a : e; }  // tapa o lado maior
        if (p.way == Front) w = std::max({s.x, s.y * a, 1e-4f});
        if (p.way == Roll) { round_ = std::max({s.x, s.z, 1e-4f}) * 0.5f; w = kTurn * round_; }
        if (p.way == Globe) { round_ = 1.f; w = kTurn; }
        w *= by;
        if (round_ > 0 && p.edge != Once && by < 1.f) w = kTurn * round_ / std::round(1.f / by);  // dá a volta um número certo de vezes: não se vê a emenda
        if (round_ > 0 && p.edge == Mirror && by < 1.f) w = kTurn * round_ / (2.f * std::max(1.f, std::round(0.5f / by)));
        w_ = w; h_ = w / a;
        const float r = static_cast<float>(p.turn) * kTurn / 360.f;
        c_ = std::cos(r); s_ = std::sin(r);
    }
    /** O canto [q] de uma face com o meio em [mid], virada para [n] (tudo já com o tamanho do mundo). */
    std::array<float, 2> at(Vec q, Vec mid, Vec n) const {
        q = q - mid_; mid = mid - mid_;
        const float ax = std::fabs(n.x), ay = std::fabs(n.y), az = std::fabs(n.z);
        float u, v;
        if (p_.way == Front) { u = q.x; v = -q.y; }
        else if (p_.way == Around) {
            if (ay >= ax && ay >= az) { u = q.x; v = n.y > 0 ? q.z : -q.z; }
            else if (ax > az) { u = n.x > 0 ? -q.z : q.z; v = -q.y; }
            else { u = n.z > 0 ? q.x : -q.x; v = -q.y; }
        } else if (p_.way == Roll) {
            if (ay > 0.7f * std::sqrt(dot(n, n))) { u = q.x; v = n.y > 0 ? q.z : -q.z; }  // os topos
            else { u = angle(q, mid) * round_; v = -q.y; }
        } else {
            const float flat = std::sqrt(q.x * q.x + q.z * q.z);
            u = angle(q, mid); v = -std::atan2(q.y, flat);
        }
        const float x = (u * c_ + v * s_) / w_ + 0.5f - static_cast<float>(p_.x) / 100.f, y = (v * c_ - u * s_) / h_ + 0.5f + static_cast<float>(p_.y) / 100.f;
        if (p_.edge == Mirror) return {x * 0.5f, y * 0.5f};                                                        // vão quatro numa
        if (p_.edge == Once) return {(x - 0.5f) * kInner + 0.5f, (y - 0.5f) * kInner + 0.5f};                        // e aqui uma com moldura
        return {x, y};
    }
    static constexpr float kInner = 0.875f, kTurn = 6.2831853f;

private:
    /** A volta em que está [q], do mesmo lado que o meio da face: uma face nunca atravessa a emenda. */
    static float angle(Vec q, Vec mid) {
        const float m = std::atan2(mid.x, mid.z);
        if (q.x * q.x + q.z * q.z < 1e-8f * (mid.x * mid.x + mid.z * mid.z) + 1e-20f) return m;  // no polo não há lado
        float a = std::atan2(q.x, q.z);
        if (a - m > kTurn * 0.5f) a -= kTurn;
        if (a - m < -kTurn * 0.5f) a += kTurn;
        return a;
    }
    Print p_;
    Vec mid_;
    float round_ = 0, w_ = 1, h_ = 1, c_ = 1, s_ = 0;
};

/** A imagem como vai para a peça: por cima da cor [color], com quatro espelhadas ou com a moldura da cor da peça. Sempre opaca. */
inline std::shared_ptr<const png::Image> baked(const Art& art, int edge, uint32_t color) {
    const png::Image small = edge == Mirror && std::max(art.image.w, art.image.h) > kTwice ? fitted(art.image, kTwice) : png::Image{};
    const png::Image& in = small.w ? small : art.image;
    auto o = std::make_shared<png::Image>();
    const int w = in.w, h = in.h;
    const auto lay = [&](uint8_t* to, const uint8_t* q) {
        const uint32_t a = q[3];
        for (int k = 0; k < 3; ++k) to[k] = static_cast<uint8_t>((q[k] * a + (color >> (16 - 8 * k) & 255) * (255 - a) + 127) / 255);
        to[3] = 255;
    };
    const auto from = [&](int x, int y) { return &in.rgba[(static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4]; };
    int mx = 0, my = 0;
    if (edge == Mirror) { o->w = w * 2; o->h = h * 2; }
    else if (edge == Once) { mx = std::max(1, static_cast<int>(std::lround(static_cast<float>(w) * (1.f / Caster::kInner - 1.f) * 0.5f))); my = std::max(1, static_cast<int>(std::lround(static_cast<float>(h) * (1.f / Caster::kInner - 1.f) * 0.5f))); o->w = w + 2 * mx; o->h = h + 2 * my; }
    else { o->w = w; o->h = h; }
    o->rgba.resize(static_cast<size_t>(o->w) * static_cast<size_t>(o->h) * 4);
    const uint8_t none[4] = {0, 0, 0, 0};
    for (int y = 0; y < o->h; ++y) for (int x = 0; x < o->w; ++x) {
        uint8_t* to = &o->rgba[(static_cast<size_t>(y) * static_cast<size_t>(o->w) + static_cast<size_t>(x)) * 4];
        if (edge == Mirror) lay(to, from(x < w ? x : 2 * w - 1 - x, y < h ? y : 2 * h - 1 - y));
        else { const int i = x - mx, j = y - my; lay(to, i < 0 || j < 0 || i >= w || j >= h ? none : from(i, j)); }
    }
    return o;
}
/** O relevo que se tira de uma imagem já feita: o claro sobe, o escuro desce. */
inline std::shared_ptr<const png::Image> raised(const png::Image& in) {
    auto o = std::make_shared<png::Image>();
    o->w = in.w; o->h = in.h; o->rgba.assign(in.rgba.size(), 255);
    const size_t w = static_cast<size_t>(in.w), h = static_cast<size_t>(in.h);
    std::vector<float> high(w * h);
    for (size_t i = 0; i < w * h; ++i) high[i] = (0.30f * in.rgba[i * 4] + 0.59f * in.rgba[i * 4 + 1] + 0.11f * in.rgba[i * 4 + 2]) / 255.f;
    const auto at = [&](size_t x, size_t y) { return high[(y % h) * w + x % w]; };
    const float k = 8.f * static_cast<float>(std::max(in.w, in.h)) / 1024.f;
    const auto byte = [](float v) { return static_cast<uint8_t>(std::max(0.f, std::min(1.f, v)) * 255.f + 0.5f); };
    for (size_t y = 0; y < h; ++y) for (size_t x = 0; x < w; ++x) {
        // um pouco mais largo do que um ponto, para o grão da fotografia não virar lixa
        const float dx = (at(x + w - 1, y) + at(x + 2 * w - 2, y) - at(x + 1, y) - at(x + 2, y)) * k * 0.5f, dy = (at(x, y + 1) + at(x, y + 2) - at(x, y + h - 1) - at(x, y + 2 * h - 2)) * k * 0.5f, l = 1.f / std::sqrt(dx * dx + dy * dy + 1.f);
        uint8_t* to = &o->rgba[(y * w + x) * 4];
        to[0] = byte(0.5f + 0.5f * dx * l); to[1] = byte(0.5f + 0.5f * dy * l); to[2] = byte(0.5f + 0.5f * l);
    }
    return o;
}
/** A cor que uma imagem tem no meio de tudo, para quando só se pode pôr uma. 0xRRGGBB. */
inline uint32_t mean(const png::Image& in) {
    uint64_t c[3] = {0, 0, 0}, n = 0;
    for (size_t i = 0; i + 3 < in.rgba.size(); i += 4 * 7) { for (size_t k = 0; k < 3; ++k) c[k] += in.rgba[i + k]; ++n; }
    return n ? static_cast<uint32_t>(c[0] / n) << 16 | static_cast<uint32_t>(c[1] / n) << 8 | static_cast<uint32_t>(c[2] / n) : 0xC9CCD6;
}

}  // namespace studio::print
