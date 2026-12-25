// Imagens colocadas na folha, em C++: uma imagem RGBA com uma transformação afim (como o ImageData do app) é pintada nos tiles
// de um Layer. Ao reduzir usa uma pirâmide de médias (mips) com mistura entre dois níveis, para não serrilhar; ao ampliar,
// interpola bilinearmente. Opcionalmente tinge (a imagem passa a ter só a cor escolhida, mantendo o alfa).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>
#include "studio_canvas.hpp"

namespace studio::image {

/** x' = a·x + c·y + tx ; y' = b·x + d·y + ty (leva a imagem 0..w, 0..h para a folha). */
struct Affine {
    float a = 1, b = 0, c = 0, d = 1, tx = 0, ty = 0;
    bool inverse(Affine* o) const {
        const float det = a * d - b * c;
        if (std::fabs(det) < 1e-9f) return false;
        o->a = d / det; o->b = -b / det; o->c = -c / det; o->d = a / det;
        o->tx = -(o->a * tx + o->c * ty); o->ty = -(o->b * tx + o->d * ty);
        return true;
    }
    float scale() const { return std::sqrt(std::fabs(a * d - b * c)); }
};

/** Níveis de média 2x2 em premultiplicado (nível 0 = original). */
struct Mips {
    struct Level { int w = 0, h = 0; std::vector<float> px; };  // premultiplicado, 0..1
    std::vector<Level> lv;
    Mips(const uint8_t* rgba, int w, int h) {
        Level l0; l0.w = w; l0.h = h; l0.px.resize(static_cast<size_t>(w) * h * 4);
        for (size_t i = 0; i < static_cast<size_t>(w) * h; ++i) {
            const float a = rgba[i * 4 + 3] / 255.f;
            l0.px[i * 4] = rgba[i * 4] / 255.f * a; l0.px[i * 4 + 1] = rgba[i * 4 + 1] / 255.f * a; l0.px[i * 4 + 2] = rgba[i * 4 + 2] / 255.f * a; l0.px[i * 4 + 3] = a;
        }
        lv.push_back(std::move(l0));
        while (lv.back().w > 1 || lv.back().h > 1) {
            const Level& p = lv.back();
            Level n; n.w = std::max(1, p.w / 2); n.h = std::max(1, p.h / 2); n.px.assign(static_cast<size_t>(n.w) * n.h * 4, 0.f);
            for (int y = 0; y < n.h; ++y)
                for (int x = 0; x < n.w; ++x)
                    for (int c = 0; c < 4; ++c) {
                        float s = 0; int cnt = 0;
                        for (int dy = 0; dy < 2; ++dy)
                            for (int dx = 0; dx < 2; ++dx) {
                                const int sx = std::min(p.w - 1, x * 2 + dx), sy = std::min(p.h - 1, y * 2 + dy);
                                s += p.px[(static_cast<size_t>(sy) * p.w + sx) * 4 + c]; ++cnt;
                            }
                        n.px[(static_cast<size_t>(y) * n.w + x) * 4 + c] = s / cnt;
                    }
            lv.push_back(std::move(n));
        }
    }
    /** Amostra bilinear do nível [L] na posição (u, v) em píxeis do nível 0 (centro do píxel em +0,5). Fora da imagem = transparente. */
    void sample(int L, float u, float v, float out[4]) const {
        const Level& l = lv[static_cast<size_t>(L)];
        const float k = static_cast<float>(l.w) / lv[0].w, kv = static_cast<float>(l.h) / lv[0].h;
        const float fx = u * k - 0.5f, fy = v * kv - 0.5f;
        const int ix = static_cast<int>(std::floor(fx)), iy = static_cast<int>(std::floor(fy));
        const float tx = fx - ix, ty = fy - iy;
        auto at = [&](int x, int y, int c) { return (x < 0 || y < 0 || x >= l.w || y >= l.h) ? 0.f : l.px[(static_cast<size_t>(y) * l.w + x) * 4 + c]; };
        for (int c = 0; c < 4; ++c)
            out[c] = (at(ix, iy, c) * (1 - tx) + at(ix + 1, iy, c) * tx) * (1 - ty) + (at(ix, iy + 1, c) * (1 - tx) + at(ix + 1, iy + 1, c) * tx) * ty;
    }
};

/** Pinta a imagem (rgba reto, w x h) com a transformação [m] no layer. [tint] (3 bytes) tinge; [alpha] opacidade do grupo; [op] como em
 *  Layer::Op. Devolve o retângulo alterado. */
/** Uma imagem preparada para um destino de [W] x [H]: reduções (mips), transformação inversa e caixa; as linhas pintam-se faixa a faixa. */
struct Ready {
    std::shared_ptr<const Mips> mips;
    Affine inv;
    int w = 0, h = 0, x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    float lod = 0.f;
    bool empty() const { return !mips || x1 <= x0 || y1 <= y0; }
};

inline Ready prepare(int W, int H, const uint8_t* rgba, int w, int h, const Affine& m) {
    Ready r;
    if (!rgba || w < 1 || h < 1 || !m.inverse(&r.inv)) return r;
    r.w = w; r.h = h;
    const float cx[4] = {0.f, static_cast<float>(w), static_cast<float>(w), 0.f}, cy[4] = {0.f, 0.f, static_cast<float>(h), static_cast<float>(h)};
    float minX = 1e30f, minY = 1e30f, maxX = -1e30f, maxY = -1e30f;
    for (int i = 0; i < 4; ++i) {
        const float x = m.a * cx[i] + m.c * cy[i] + m.tx, y = m.b * cx[i] + m.d * cy[i] + m.ty;
        minX = std::min(minX, x); maxX = std::max(maxX, x); minY = std::min(minY, y); maxY = std::max(maxY, y);
    }
    r.x0 = std::max(0, static_cast<int>(std::floor(minX)));
    r.y0 = std::max(0, static_cast<int>(std::floor(minY)));
    r.x1 = std::min(W, static_cast<int>(std::ceil(maxX)));
    r.y1 = std::min(H, static_cast<int>(std::ceil(maxY)));
    if (r.x1 <= r.x0 || r.y1 <= r.y0) return r;
    r.mips = std::make_shared<const Mips>(rgba, w, h);
    // nível de redução: log2 do número de píxeis da imagem por píxel da folha
    const float s = std::max(1e-6f, m.scale());
    r.lod = std::min(static_cast<float>(r.mips->lv.size() - 1), std::max(0.f, -std::log2(s)));
    return r;
}

/** Píxeis RGBA (retos) das linhas [from, to) da imagem preparada, com a largura da caixa. */
inline std::vector<uint8_t> rows(const Ready& R, int from, int to, const uint8_t* tint = nullptr) {
    const int bw = R.x1 - R.x0, bh = to - from, w = R.w, h = R.h;
    const Mips& mips = *R.mips;
    const Affine& inv = R.inv;
    const int L0 = static_cast<int>(std::floor(R.lod)), L1 = std::min(static_cast<int>(mips.lv.size()) - 1, L0 + 1);
    const float f = R.lod - L0;
    std::vector<uint8_t> out(static_cast<size_t>(bw) * bh * 4, 0);
    for (int y = 0; y < bh; ++y)
        for (int x = 0; x < bw; ++x) {
            const float px = R.x0 + x + 0.5f, py = from + y + 0.5f;
            const float u = inv.a * px + inv.c * py + inv.tx, v = inv.b * px + inv.d * py + inv.ty;
            if (u < -0.5f || v < -0.5f || u > w + 0.5f || v > h + 0.5f) continue;
            float a[4], b[4], r[4];
            mips.sample(L0, u, v, a);
            if (f > 0.f && L1 != L0) { mips.sample(L1, u, v, b); for (int c = 0; c < 4; ++c) r[c] = a[c] * (1 - f) + b[c] * f; }
            else for (int c = 0; c < 4; ++c) r[c] = a[c];
            // cobertura da borda: a imagem acaba em 0..w, 0..h (suaviza meio píxel para fora)
            const float edge = std::min(std::min(std::min(u + 0.5f, w + 0.5f - u), std::min(v + 0.5f, h + 0.5f - v)), 1.f);
            const float al = std::min(1.f, std::max(0.f, r[3])) * std::max(0.f, edge);
            uint8_t* o = &out[(static_cast<size_t>(y) * bw + x) * 4];
            const int A = static_cast<int>(std::lround(al * 255.f));
            if (A <= 0) continue;
            if (tint) { o[0] = tint[0]; o[1] = tint[1]; o[2] = tint[2]; }
            else for (int c = 0; c < 3; ++c) o[c] = static_cast<uint8_t>(std::min(255.f, std::max(0.f, (r[3] > 1e-6f ? r[c] / r[3] : 0.f) * 255.f + 0.5f)));
            o[3] = static_cast<uint8_t>(A);
        }
    return out;
}

inline canvas::Rect draw(canvas::Layer& L, const uint8_t* rgba, int w, int h, const Affine& m, float alpha = 1.f, canvas::Layer::Op op = canvas::Layer::OVER, const uint8_t* tint = nullptr) {
    if (alpha <= 0.f) return canvas::Rect{};
    const Ready R = prepare(L.width(), L.height(), rgba, w, h, m);
    if (R.empty()) return canvas::Rect{};
    const std::vector<uint8_t> out = rows(R, R.y0, R.y1, tint);
    return L.blendPixels(R.x0, R.y0, R.x1 - R.x0, R.y1 - R.y0, out.data(), alpha, op);
}

}  // namespace studio::image

