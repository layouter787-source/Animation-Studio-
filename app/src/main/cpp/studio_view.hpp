// Vista do canvas (C++ puro): pirâmide de mips por camada + composição do que está no ecrã a partir dos MESMOS pixéis.
// Mudar o zoom só muda de nível de mip e de amostragem; nunca se volta a desenhar a folha com outra textura, por isso
// não há troca de imagem ao fazer zoom (o "emenda" de antes). Cada nível é construído por média 2x2 (premultiplicado),
// só nas zonas sujas. A composição aqui é a referência da CPU; a GPU usa os mesmos tiles e os mesmos mips.
#pragma once
#include <cmath>
#include <memory>
#include <vector>
#include "studio_canvas.hpp"

namespace studio::canvas {

struct View {
    float scale = 1.f;      // ecrã = folha * scale + offset
    float ox = 0.f, oy = 0.f;
    int w = 0, h = 0;       // tamanho do buffer de saída
};

// Um nível de mip: tiles próprios, só os que têm conteúdo.
class MipLevel {
public:
    MipLevel(int w, int h) : w_(w), h_(h) {}
    int width() const { return w_; }
    int height() const { return h_; }
    void pixel(int x, int y, uint8_t out[4]) const {
        out[0] = out[1] = out[2] = out[3] = 0;
        if (x < 0 || y < 0 || x >= w_ || y >= h_) return;
        auto it = tiles_.find(key(x / kTile, y / kTile));
        if (it == tiles_.end()) return;
        const uint8_t* p = it->second->data() + ((y % kTile) * kTile + (x % kTile)) * 4;
        for (int i = 0; i < 4; ++i) out[i] = p[i];
    }
    bool hasTile(int x, int y) const { return tiles_.count(key(x / kTile, y / kTile)) != 0; }
    uint8_t* edit(int x, int y) {
        auto& t = tiles_[key(x / kTile, y / kTile)];
        if (!t) { t = std::make_unique<Tile>(); t->fill(0); }
        return t->data() + ((y % kTile) * kTile + (x % kTile)) * 4;
    }
private:
    static int64_t key(int tx, int ty) { return ((int64_t)ty << 32) | (uint32_t)tx; }
    int w_, h_;
    std::unordered_map<int64_t, std::unique_ptr<Tile>> tiles_;
};

class Pyramid {
public:
    explicit Pyramid(const Layer& src) : src_(src) {
        int w = src.width(), h = src.height();
        while (w > kTile && h > kTile && levels_.size() < 8) {
            w = (w + 1) / 2; h = (h + 1) / 2;
            levels_.push_back(std::make_unique<MipLevel>(w, h));
        }
        refresh(Rect{0, 0, src.width(), src.height()});
    }
    int levelCount() const { return (int)levels_.size(); }  // sem contar o nível 0 (a própria camada)

    // Reconstrói os mips só na área suja (coordenadas da folha, nível 0).
    void refresh(Rect dirty) {
        dirty.x0 = std::max(dirty.x0, 0); dirty.y0 = std::max(dirty.y0, 0);
        dirty.x1 = std::min(dirty.x1, src_.width()); dirty.y1 = std::min(dirty.y1, src_.height());
        for (int k = 1; k <= levelCount() && !dirty.empty(); ++k) {
            MipLevel& dst = *levels_[k - 1];
            Rect r{dirty.x0 / 2, dirty.y0 / 2, (dirty.x1 + 1) / 2, (dirty.y1 + 1) / 2};
            r.x1 = std::min(r.x1, dst.width()); r.y1 = std::min(r.y1, dst.height());
            for (int y = r.y0; y < r.y1; ++y)
                for (int x = r.x0; x < r.x1; ++x) {
                    int sum[4] = {0, 0, 0, 0};
                    for (int j = 0; j < 4; ++j) {
                        uint8_t p[4];
                        if (k == 1) src_.pixel(x * 2 + (j & 1), y * 2 + (j >> 1), p);
                        else levels_[k - 2]->pixel(x * 2 + (j & 1), y * 2 + (j >> 1), p);
                        for (int i = 0; i < 4; ++i) sum[i] += p[i];
                    }
                    if (!sum[3] && !dst.hasTile(x, y)) continue;
                    uint8_t* d = dst.edit(x, y);
                    for (int i = 0; i < 4; ++i) d[i] = (uint8_t)((sum[i] + 2) / 4);
                }
            dirty = r;
        }
    }

    // Nível de mip para um zoom: ao afastar usa-se o nível cuja resolução é >= à do ecrã; ao aproximar, o nível 0.
    int levelFor(float scale) const {
        if (scale >= 1.f) return 0;
        int k = (int)std::floor(std::log2(1.f / scale) + 1e-4f);
        return std::clamp(k, 0, levelCount());
    }

    // Amostra bilinear premultiplicada em coordenadas da folha (centro do pixel = +0.5), no nível dado.
    void sample(int level, float cx, float cy, float out[4]) const {
        float f = 1.f / (float)(1 << level);
        float x = cx * f - 0.5f, y = cy * f - 0.5f;
        int x0 = (int)std::floor(x), y0 = (int)std::floor(y);
        float fx = x - x0, fy = y - y0;
        out[0] = out[1] = out[2] = out[3] = 0.f;
        for (int j = 0; j < 4; ++j) {
            int lw = level == 0 ? src_.width() : levels_[level - 1]->width();
            int lh = level == 0 ? src_.height() : levels_[level - 1]->height();
            int px = std::clamp(x0 + (j & 1), 0, lw - 1), py = std::clamp(y0 + (j >> 1), 0, lh - 1);
            float wgt = ((j & 1) ? fx : 1.f - fx) * ((j >> 1) ? fy : 1.f - fy);
            uint8_t p[4];
            if (level == 0) src_.pixel(px, py, p); else levels_[level - 1]->pixel(px, py, p);
            for (int i = 0; i < 4; ++i) out[i] += p[i] * wgt;
        }
    }

private:
    const Layer& src_;
    std::vector<std::unique_ptr<MipLevel>> levels_;
};

// Compõe as camadas (de baixo para cima) sobre o fundo para o buffer RGBA8 da vista. Fora da folha fica a cor `outside`.
inline void composeView(const std::vector<const Pyramid*>& layers, const std::vector<const Layer*>& srcs,
                        const std::vector<float>& opacity, const uint8_t bg[3], const uint8_t outside[3], const View& v,
                        std::vector<uint8_t>& out) {
    out.assign((size_t)v.w * v.h * 4, 255);
    if (layers.empty() || v.scale <= 0.f) return;
    const int cw = srcs[0]->width(), ch = srcs[0]->height();
    const int lvl = layers[0]->levelFor(v.scale);
    for (int sy = 0; sy < v.h; ++sy)
        for (int sx = 0; sx < v.w; ++sx) {
            float cx = (sx + 0.5f - v.ox) / v.scale, cy = (sy + 0.5f - v.oy) / v.scale;
            uint8_t* d = out.data() + ((size_t)sy * v.w + sx) * 4;
            if (cx < 0 || cy < 0 || cx >= cw || cy >= ch) {
                d[0] = outside[0]; d[1] = outside[1]; d[2] = outside[2];
                continue;
            }
            float c[3] = {(float)bg[0], (float)bg[1], (float)bg[2]};
            for (size_t i = 0; i < layers.size(); ++i) {
                float p[4];
                layers[i]->sample(lvl, cx, cy, p);
                if (p[3] <= 0.f) continue;
                float o = opacity[i], k = 1.f - (p[3] / 255.f) * o;
                for (int j = 0; j < 3; ++j) c[j] = p[j] * o + c[j] * k;
            }
            for (int j = 0; j < 3; ++j) d[j] = (uint8_t)std::lround(std::clamp(c[j], 0.f, 255.f));
        }
}

}  // namespace studio::canvas
