// Motor do canvas (C++ puro, sem Android): camadas em tiles RGBA premultiplicado, carimbo de toques (pincel redondo e borracha),
// desfazer por tiles (cópia na primeira escrita de cada traço), composição só do retângulo sujo. Serve de base à GPU: o que muda
// é só o conjunto de tiles sujos, que se envia à textura; nada é redesenhado inteiro a cada gesto.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

#include "studio_tone.hpp"

namespace studio::canvas {

constexpr int kTile = 64;

struct Rect {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;  // [x0,x1) x [y0,y1)
    bool empty() const { return x1 <= x0 || y1 <= y0; }
    void add(const Rect& r) {
        if (r.empty()) return;
        if (empty()) { *this = r; return; }
        x0 = std::min(x0, r.x0); y0 = std::min(y0, r.y0);
        x1 = std::max(x1, r.x1); y1 = std::max(y1, r.y1);
    }
};

using Tile = std::array<uint8_t, kTile * kTile * 4>;  // RGBA premultiplicado

class Layer {
public:
    Layer(int w, int h)
        : w_(w), h_(h), tx_((w + kTile - 1) / kTile), ty_((h + kTile - 1) / kTile), tiles_(static_cast<size_t>(std::max(0, tx_)) * std::max(0, ty_)) {}
    int width() const { return w_; }
    int height() const { return h_; }

    const Tile* tile(int tx, int ty) const {
        if (tx < 0 || ty < 0 || tx >= tx_ || ty >= ty_) return nullptr;
        return tiles_[index(tx, ty)].get();
    }
    size_t tileCount() const {
        size_t n = 0;
        for (const auto& t : tiles_) if (t) ++n;
        return n;
    }

    void pixel(int x, int y, uint8_t out[4]) const {
        out[0] = out[1] = out[2] = out[3] = 0;
        if (x < 0 || y < 0 || x >= w_ || y >= h_) return;
        const Tile* t = tile(x / kTile, y / kTile);
        if (!t) return;
        const uint8_t* p = t->data() + ((y % kTile) * kTile + (x % kTile)) * 4;
        for (int i = 0; i < 4; ++i) out[i] = p[i];
    }

    // Começa um traço: a partir daqui cada tile tocado é guardado uma só vez para o desfazer.
    void beginStroke() { saved_.clear(); dirty_ = Rect{}; strokeOpen_ = true; }

    // Carimba um toque redondo. r = raio em pixéis, hardness 0..1, flow 0..1. erase=true apaga (reduz alfa).
    // Cor em 0..255 não premultiplicada. Devolve o retângulo alterado.
    Rect stampDab(float cx, float cy, float r, float hardness, float flow, const uint8_t rgb[3], bool erase) {
        Rect box{(int)std::floor(cx - r - 1), (int)std::floor(cy - r - 1), (int)std::ceil(cx + r + 1), (int)std::ceil(cy + r + 1)};
        box.x0 = std::max(box.x0, 0); box.y0 = std::max(box.y0, 0);
        box.x1 = std::min(box.x1, w_); box.y1 = std::min(box.y1, h_);
        if (box.empty() || r <= 0.f) return Rect{};
        hardness = std::clamp(hardness, 0.f, 1.f);
        for (int ty = box.y0 / kTile; ty <= (box.y1 - 1) / kTile; ++ty)
            for (int tx = box.x0 / kTile; tx <= (box.x1 - 1) / kTile; ++tx) {
                Tile* t = touch(tx, ty);
                int xa = std::max(box.x0, tx * kTile), xb = std::min(box.x1, (tx + 1) * kTile);
                int ya = std::max(box.y0, ty * kTile), yb = std::min(box.y1, (ty + 1) * kTile);
                for (int y = ya; y < yb; ++y)
                    for (int x = xa; x < xb; ++x) {
                        float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
                        float u = std::sqrt(dx * dx + dy * dy) / r;
                        if (u >= 1.f) continue;
                        float m = u <= hardness ? 1.f : smooth((1.f - u) / std::max(1.f - hardness, 1e-4f));
                        float a = flow * m;
                        if (a <= 0.f) continue;
                        uint8_t* p = t->data() + ((y % kTile) * kTile + (x % kTile)) * 4;
                        if (erase) {
                            float k = 1.f - a;
                            for (int i = 0; i < 4; ++i) p[i] = (uint8_t)std::lround(p[i] * k);
                        } else {
                            float k = 1.f - a;  // fonte sobre destino, premultiplicado
                            for (int i = 0; i < 3; ++i) p[i] = (uint8_t)std::lround(rgb[i] * a + p[i] * k);
                            p[3] = (uint8_t)std::lround(255.f * a + p[3] * k);
                        }
                    }
            }
        dirty_.add(box);
        return box;
    }

    // Segmento com espaçamento fixo entre toques (fração do diâmetro); devolve o retângulo alterado.
    Rect stampLine(float x0, float y0, float x1, float y1, float r, float hardness, float flow, const uint8_t rgb[3], bool erase,
                   float spacing = 0.15f) {
        Rect out;
        float len = std::hypot(x1 - x0, y1 - y0);
        float step = std::max(0.5f, 2.f * r * spacing);
        int n = std::max(1, (int)std::ceil(len / step));
        for (int i = 0; i <= n; ++i) {
            float t = (float)i / n;
            out.add(stampDab(x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, r, hardness, flow, rgb, erase));
        }
        return out;
    }

    // Operações de mistura de uma máscara: normal (fonte sobre destino), só onde já há tinta (SrcAtop), por trás (DstOver) e apagar (DstOut).
    enum Op : int { OVER = 0, ATOP = 1, UNDER = 2, ERASE = 3 };

    // Mistura uma máscara de cobertura (0..255, w x h a partir de x0,y0) com cor uniforme e opacidade `alpha` conforme `op`
    // (premultiplicado). É o que põe no canvas o contorno de um traço rasterizado de uma só vez (sem somar a opacidade onde os
    // pedaços do contorno se sobrepõem). Devolve o retângulo alterado.
    /** A cor de cada píxel sai do seu tom (studio_tone.hpp); sem [tone], da própria cobertura. */
    struct Dye {
        int kind = tone::FLAT;
        const uint8_t* tone = nullptr;  // w x h, como a cobertura
    };
    Rect blendCoverage(int x0, int y0, int w, int h, const uint8_t* cov, const uint8_t rgb[3], float alpha, Op op) {
        return blendCoverage(x0, y0, w, h, cov, rgb, alpha, op, Dye{});
    }
    Rect blendCoverage(int x0, int y0, int w, int h, const uint8_t* cov, const uint8_t rgb[3], float alpha, Op op, Dye dye) {
        const Rect changed = blendCoverageTiles(x0, y0, w, h, cov, rgb, alpha, op, dye);
        dirty_.add(changed);
        return changed;
    }

    /**
     * O mesmo que [blendCoverage] sem atualizar o retângulo sujo. Várias threads podem chamar isto ao mesmo tempo desde que cada
     * uma fique nas suas filas de tiles e não haja traço aberto para desfazer (é assim que um desenho se pinta em paralelo).
     */
    Rect blendCoverageTiles(int x0, int y0, int w, int h, const uint8_t* cov, const uint8_t rgb[3], float alpha, Op op) {
        return blendCoverageTiles(x0, y0, w, h, cov, rgb, alpha, op, Dye{});
    }
    Rect blendCoverageTiles(int x0, int y0, int w, int h, const uint8_t* cov, const uint8_t base[3], float alpha, Op op, Dye dye) {
        uint8_t rgb[3] = {base[0], base[1], base[2]};
        Rect box{std::max(x0, 0), std::max(y0, 0), std::min(x0 + w, w_), std::min(y0 + h, h_)};
        if (box.empty() || alpha <= 0.f) return Rect{};
        alpha = std::min(alpha, 1.f);
        std::unique_ptr<tone::Palette> colors;
        if (dye.kind != tone::FLAT) colors = std::make_unique<tone::Palette>(dye.kind, base);
        const bool opaque = alpha >= 1.f && op == OVER;  // cobertura total escreve a cor sem contas
        Rect changed;
        for (int ty = box.y0 / kTile; ty <= (box.y1 - 1) / kTile; ++ty)
            for (int tx = box.x0 / kTile; tx <= (box.x1 - 1) / kTile; ++tx) {
                const int xa = std::max(box.x0, tx * kTile), xb = std::min(box.x1, (tx + 1) * kTile);
                const int ya = std::max(box.y0, ty * kTile), yb = std::min(box.y1, (ty + 1) * kTile);
                bool any = false;
                for (int y = ya; y < yb && !any; ++y) {
                    const uint8_t* c = cov + static_cast<size_t>(y - y0) * w + (xa - x0);
                    for (int x = 0; x < xb - xa; ++x)
                        if (c[x]) { any = true; break; }
                }
                if (!any) continue;
                // Sem tinta neste tile: por trás ainda pinta; só-onde-há-tinta e apagar não fazem nada.
                if ((op == ATOP || op == ERASE) && !tile(tx, ty)) continue;
                Tile* t = touch(tx, ty);
                for (int y = ya; y < yb; ++y) {
                    const uint8_t* cr = cov + static_cast<size_t>(y - y0) * w + (xa - x0);
                    uint8_t* p = t->data() + ((y % kTile) * kTile + (xa % kTile)) * 4;
                    for (int x = xa; x < xb; ++x, ++cr, p += 4) {
                        const uint8_t c = *cr;
                        if (!c) continue;
                        if (colors) std::copy_n(colors->rgb[dye.tone ? dye.tone[cr - cov] : c], 3, rgb);
                        if (opaque && c == 255) { p[0] = rgb[0]; p[1] = rgb[1]; p[2] = rgb[2]; p[3] = 255; continue; }
                        const float a = alpha * (c / 255.f), k = 1.f - a;
                        switch (op) {
                            case ERASE:
                                for (int i = 0; i < 4; ++i) p[i] = round8(p[i] * k);
                                break;
                            case ATOP: {  // cor * alfa do destino por cima; o alfa do destino não muda
                                const float da = p[3] / 255.f;
                                for (int i = 0; i < 3; ++i) p[i] = round8(rgb[i] * a * da + p[i] * k);
                                break;
                            }
                            case UNDER: {  // o destino fica à frente; a cor entra só onde ainda há transparência
                                const float room = (1.f - p[3] / 255.f) * a;
                                for (int i = 0; i < 3; ++i) p[i] = round8(p[i] + rgb[i] * room);
                                p[3] = round8(p[3] + 255.f * room);
                                break;
                            }
                            default:
                                for (int i = 0; i < 3; ++i) p[i] = round8(rgb[i] * a + p[i] * k);
                                p[3] = round8(255.f * a + p[3] * k);
                        }
                    }
                }
                changed.add(Rect{xa, ya, xb, yb});
            }
        return changed;
    }
    Rect blendCoverage(int x0, int y0, int w, int h, const uint8_t* cov, const uint8_t rgb[3], float alpha, bool erase) {
        return blendCoverage(x0, y0, w, h, cov, rgb, alpha, erase ? ERASE : OVER);
    }

    // Mistura uma imagem RGBA reta (4 bytes por píxel, w x h a partir de x0,y0) com opacidade `alpha` conforme `op`: cada píxel traz
    // a sua cor (ao contrário da máscara com cor uniforme). ERASE usa o alfa da imagem como cobertura. Devolve o retângulo alterado.
    Rect blendPixels(int x0, int y0, int w, int h, const uint8_t* rgba, float alpha, Op op) {
        const Rect changed = blendPixelsTiles(x0, y0, w, h, rgba, alpha, op);
        dirty_.add(changed);
        return changed;
    }
    /** Como [blendCoverageTiles], para uma imagem. */
    Rect blendPixelsTiles(int x0, int y0, int w, int h, const uint8_t* rgba, float alpha, Op op) {
        Rect box{std::max(x0, 0), std::max(y0, 0), std::min(x0 + w, w_), std::min(y0 + h, h_)};
        if (box.empty() || alpha <= 0.f) return Rect{};
        alpha = std::min(alpha, 1.f);
        Rect changed;
        for (int ty = box.y0 / kTile; ty <= (box.y1 - 1) / kTile; ++ty)
            for (int tx = box.x0 / kTile; tx <= (box.x1 - 1) / kTile; ++tx) {
                int xa = std::max(box.x0, tx * kTile), xb = std::min(box.x1, (tx + 1) * kTile);
                int ya = std::max(box.y0, ty * kTile), yb = std::min(box.y1, (ty + 1) * kTile);
                bool any = false;
                for (int y = ya; y < yb && !any; ++y)
                    for (int x = xa; x < xb; ++x)
                        if (rgba[((size_t)(y - y0) * w + (x - x0)) * 4 + 3]) { any = true; break; }
                if (!any) continue;
                if ((op == ATOP || op == ERASE) && !tile(tx, ty)) continue;
                Tile* t = touch(tx, ty);
                for (int y = ya; y < yb; ++y)
                    for (int x = xa; x < xb; ++x) {
                        const uint8_t* s = rgba + ((size_t)(y - y0) * w + (x - x0)) * 4;
                        if (!s[3]) continue;
                        const float a = alpha * (s[3] / 255.f), k = 1.f - a;
                        uint8_t* p = t->data() + ((y % kTile) * kTile + (x % kTile)) * 4;
                        switch (op) {
                            case ERASE:
                                for (int i = 0; i < 4; ++i) p[i] = round8(p[i] * k);
                                break;
                            case ATOP: {
                                const float da = p[3] / 255.f;
                                for (int i = 0; i < 3; ++i) p[i] = round8(s[i] * a * da + p[i] * k);
                                break;
                            }
                            case UNDER: {
                                const float room = (1.f - p[3] / 255.f) * a;
                                for (int i = 0; i < 3; ++i) p[i] = round8(p[i] + s[i] * room);
                                p[3] = round8(p[3] + 255.f * room);
                                break;
                            }
                            default:
                                for (int i = 0; i < 3; ++i) p[i] = round8(s[i] * a + p[i] * k);
                                p[3] = round8(255.f * a + p[3] * k);
                        }
                    }
                changed.add(Rect{xa, ya, xb, yb});
            }
        return changed;
    }

    // Põe `top` (mesmo tamanho) por cima desta camada (fonte sobre destino, premultiplicado). Devolve o retângulo alterado.
    Rect compositeOver(const Layer& top) {
        const Rect changed = compositeOverRows(top, 0, ty_);
        dirty_.add(changed);
        return changed;
    }
    /** O mesmo só nas filas de tiles [from, to), sem atualizar o retângulo sujo (para pintar em paralelo). */
    Rect compositeOverRows(const Layer& top, int from, int to) {
        Rect changed;
        if (top.w_ != w_ || top.h_ != h_) return changed;
        for (int ty = std::max(0, from); ty < std::min(ty_, to); ++ty)
            for (int tx = 0; tx < tx_; ++tx) {
                const Tile* src = top.tile(tx, ty);
                if (!src) continue;
                Tile* dst = touch(tx, ty);
                for (int i = 0; i < kTile * kTile; ++i) {
                    const uint8_t* s = src->data() + i * 4;
                    if (!s[3]) continue;
                    uint8_t* d = dst->data() + i * 4;
                    const int k = 255 - s[3];
                    for (int c = 0; c < 4; ++c) d[c] = (uint8_t)std::min(255, s[c] + (d[c] * k + 127) / 255);
                }
                changed.add(Rect{tx * kTile, ty * kTile, std::min((tx + 1) * kTile, w_), std::min((ty + 1) * kTile, h_)});
            }
        return changed;
    }
    /** Um píxel premultiplicado por cima do que lá está. */
    void over(int x, int y, const uint8_t s[4]) {
        if (!s[3]) return;
        uint8_t* d = touch(x / kTile, y / kTile)->data() + ((y % kTile) * kTile + x % kTile) * 4;
        const int k = 255 - s[3];
        for (int c = 0; c < 4; ++c) d[c] = static_cast<uint8_t>(std::min(255, s[c] + (d[c] * k + 127) / 255));
    }
    int tileRows() const { return ty_; }

    const Rect& dirty() const { return dirty_; }
    void markDirty(const Rect& r) { dirty_.add(r); }  // o que se pintou pelos métodos ...Tiles
    void clearDirty() { dirty_ = Rect{}; }

    // Termina o traço: devolve os tiles antes do traço, para o desfazer.
    struct UndoStep { std::vector<std::pair<int64_t, std::unique_ptr<Tile>>> before; };
    UndoStep endStroke() {
        UndoStep u;
        for (auto& kv : saved_) u.before.emplace_back(kv.first, std::move(kv.second));
        saved_.clear();
        strokeOpen_ = false;
        return u;
    }
    // Aplica um passo de desfazer; devolve o passo inverso (para refazer).
    UndoStep apply(UndoStep&& s) {
        UndoStep inv;
        for (auto& kv : s.before) {
            const int tx = (int)(kv.first & 0xffffffff), ty = (int)(kv.first >> 32);
            std::unique_ptr<Tile>& slot = tiles_[index(tx, ty)];
            inv.before.emplace_back(kv.first, std::move(slot));
            slot = std::move(kv.second);
            dirty_.add(Rect{tx * kTile, ty * kTile, std::min((tx + 1) * kTile, w_), std::min((ty + 1) * kTile, h_)});
        }
        return inv;
    }

private:
    static float smooth(float x) { x = std::clamp(x, 0.f, 1.f); return x * x * (3.f - 2.f * x); }
    static int64_t key(int tx, int ty) { return ((int64_t)ty << 32) | (uint32_t)tx; }
    size_t index(int tx, int ty) const { return static_cast<size_t>(ty) * tx_ + tx; }
    static uint8_t round8(float v) { return static_cast<uint8_t>(static_cast<int>(v + 0.5f)); }  // v >= 0
    Tile* touch(int tx, int ty) {
        std::unique_ptr<Tile>& slot = tiles_[index(tx, ty)];
        if (strokeOpen_) {
            const int64_t k = key(tx, ty);
            if (saved_.find(k) == saved_.end()) saved_[k] = slot ? std::make_unique<Tile>(*slot) : nullptr;
        }
        if (!slot) {
            slot = std::make_unique<Tile>();
            slot->fill(0);
        }
        return slot.get();
    }
    int w_, h_, tx_, ty_;
    std::vector<std::unique_ptr<Tile>> tiles_;  // tx_ * ty_ lugares; nulo = tile vazio
    std::unordered_map<int64_t, std::unique_ptr<Tile>> saved_;
    Rect dirty_;
    bool strokeOpen_ = false;
};

// Compõe camadas (de baixo para cima) sobre fundo opaco dentro de `r`, para um buffer RGBA8 do tamanho da folha.
inline void composite(const std::vector<const Layer*>& layers, const std::vector<float>& opacity, const uint8_t bg[3], Rect r,
                      std::vector<uint8_t>& out, int w) {
    for (int y = r.y0; y < r.y1; ++y)
        for (int x = r.x0; x < r.x1; ++x) {
            float c[3] = {(float)bg[0], (float)bg[1], (float)bg[2]};
            for (size_t i = 0; i < layers.size(); ++i) {
                uint8_t p[4];
                layers[i]->pixel(x, y, p);
                if (!p[3]) continue;
                float o = opacity[i], k = 1.f - (p[3] / 255.f) * o;
                for (int j = 0; j < 3; ++j) c[j] = p[j] * o + c[j] * k;
            }
            uint8_t* d = out.data() + ((size_t)y * w + x) * 4;
            for (int j = 0; j < 3; ++j) d[j] = (uint8_t)std::lround(std::clamp(c[j], 0.f, 255.f));
            d[3] = 255;
        }
}

}  // namespace studio::canvas
