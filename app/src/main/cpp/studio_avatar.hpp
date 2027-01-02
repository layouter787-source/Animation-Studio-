// A foto do perfil: recortar em círculo a imagem escolhida na galeria (pedido do dono em 02/01/2027: "nome e foto").
// Um dedo leva a imagem, dois aproximam; o círculo fica sempre cheio (a imagem nunca sai dele). No fim sai um quadrado de kFaceSide
// píxeis, reduzido pela média (nunca esticado), em JPEG escrito por nós: só os píxeis, sem dados da câmara nem do lugar.
// A conta (studio_account.hpp) manda-o; só a própria pessoa o lê. Só contas e desenho: o ecrã que o usa é o das Definições.
#pragma once
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "studio_account.hpp"
#include "studio_jpeg.hpp"
#include "studio_painter.hpp"
#include "studio_png.hpp"

namespace studio::avatar {

/** O quadrado [x, y, side] (em píxeis da imagem) reduzido a [out] x [out] pela média: cada píxel de saída junta os que lhe cabem. */
inline std::vector<uint8_t> square(const png::Image& img, float x, float y, float side, int out) {
    std::vector<uint8_t> px(static_cast<size_t>(out) * out * 4, 255);
    if (img.w < 1 || img.h < 1 || side <= 0.f) return px;
    const float step = side / static_cast<float>(out), taps = std::max(1.f, std::ceil(step));
    const int n = static_cast<int>(std::min(8.f, taps));
    for (int oy = 0; oy < out; ++oy)
        for (int ox = 0; ox < out; ++ox) {
            float sum[3] = {0, 0, 0};
            for (int j = 0; j < n; ++j)
                for (int i = 0; i < n; ++i) {
                    const float sx = x + (static_cast<float>(ox) + (static_cast<float>(i) + 0.5f) / static_cast<float>(n)) * step;
                    const float sy = y + (static_cast<float>(oy) + (static_cast<float>(j) + 0.5f) / static_cast<float>(n)) * step;
                    const int ix = std::max(0, std::min(img.w - 1, static_cast<int>(sx))), iy = std::max(0, std::min(img.h - 1, static_cast<int>(sy)));
                    const uint8_t* q = &img.rgba[(static_cast<size_t>(iy) * img.w + ix) * 4];
                    const float a = q[3] / 255.f;  // o transparente fica branco
                    for (int c = 0; c < 3; ++c) sum[c] += q[c] * a + 255.f * (1.f - a);
                }
            uint8_t* o = &px[(static_cast<size_t>(oy) * out + ox) * 4];
            for (int c = 0; c < 3; ++c) o[c] = static_cast<uint8_t>(std::lround(sum[c] / static_cast<float>(n * n)));
        }
    return px;
}

/** O ecrã de recortar. [b] é onde se desenha; a roda fica ao meio dele. */
class Cropper {
public:
    using Box = ui::Box;
    bool on() const { return !img_.rgba.empty(); }
    /** Começa com a imagem toda a caber na roda pelo lado mais curto, ao meio. */
    void start(png::Image img) {
        img_ = std::move(img);
        zoom_ = 1.f;
        cx_ = img_.w * 0.5f; cy_ = img_.h * 0.5f;
        ptr_[0] = ptr_[1] = -1;
        view_.clear();
    }
    void stop() { img_ = {}; view_.clear(); }
    /** A roda no ecrã. */
    static Box ring(const Box& b, float density) {
        const float d = std::min(b.w, b.h) - 40.f * density;
        return Box{b.x + (b.w - d) * 0.5f, b.y + (b.h - d) * 0.5f, d, d};
    }
    /** Quantos píxeis da imagem cabem no diâmetro da roda. */
    float side() const { return static_cast<float>(std::min(img_.w, img_.h)) / zoom_; }
    /** [action]: 0 desce, 1 move, 2 sobe, 3 cancela. */
    void touch(int action, int id, float x, float y, const Box& b, float density) {
        const Box r = ring(b, density);
        if (action == 0) {
            for (int k = 0; k < 2; ++k) if (ptr_[k] < 0) { ptr_[k] = id; at_[k][0] = x; at_[k][1] = y; break; }
            return;
        }
        int k = ptr_[0] == id ? 0 : ptr_[1] == id ? 1 : -1;
        if (k < 0) return;
        if (action >= 2) { ptr_[k] = -1; return; }
        const float per = side() / r.w;  // píxeis da imagem por píxel do ecrã
        if (ptr_[0] >= 0 && ptr_[1] >= 0) {  // dois dedos: aproximar à volta do meio deles
            const float ox = at_[1 - k][0], oy = at_[1 - k][1];
            const float was = std::hypot(at_[k][0] - ox, at_[k][1] - oy), now = std::hypot(x - ox, y - oy);
            if (was > 8.f && now > 8.f) zoom_ = std::max(1.f, std::min(8.f, zoom_ * now / was));
            const float mx = (x - at_[k][0]) * 0.5f, my = (y - at_[k][1]) * 0.5f;
            cx_ -= mx * per; cy_ -= my * per;
        } else { cx_ -= (x - at_[k][0]) * per; cy_ -= (y - at_[k][1]) * per; }
        at_[k][0] = x; at_[k][1] = y;
        keep();
    }
    void draw(ui::Painter& g, const Box& b, float density) {
        const Box r = ring(b, density);
        const float s = side(), k = r.w / s;  // ecrã por píxel da imagem
        // a imagem à volta da roda, como se vê, reduzida para o ecrã (refaz-se só quando a vista muda)
        const int vw = static_cast<int>(b.w), vh = static_cast<int>(b.h);
        const std::string key = std::to_string(cx_) + ":" + std::to_string(cy_) + ":" + std::to_string(zoom_) + ":" + std::to_string(vw) + "x" + std::to_string(vh);
        if (key != viewKey_) {
            viewKey_ = key;
            view_.assign(static_cast<size_t>(vw) * vh * 4, 0);
            for (int y = 0; y < vh; ++y)
                for (int x = 0; x < vw; ++x) {
                    const float ix = cx_ + (b.x + static_cast<float>(x) + 0.5f - (r.x + r.w * 0.5f)) / k, iy = cy_ + (b.y + static_cast<float>(y) + 0.5f - (r.y + r.h * 0.5f)) / k;
                    uint8_t* o = &view_[(static_cast<size_t>(y) * vw + x) * 4];
                    if (ix < 0 || iy < 0 || ix >= img_.w || iy >= img_.h) { o[0] = o[1] = o[2] = 0; continue; }
                    const uint8_t* q = &img_.rgba[(static_cast<size_t>(iy) * img_.w + static_cast<int>(ix)) * 4];
                    const float a = q[3] / 255.f;
                    for (int c = 0; c < 3; ++c) o[c] = static_cast<uint8_t>(q[c] * a + 255.f * (1.f - a));
                }
        }
        g.image(view_, vw, vh, b, 0.f);
        // fora da roda escurece; a roda tem uma linha fina
        std::vector<float> p;
        ui::Painter::rrectPoly(p, b, 0.f);
        ui::Painter::rrectPoly(p, r, r.w * 0.5f, true);
        g.polys(p, 0xA0000000u);
        g.border(r, r.w * 0.5f, 1.5f * density, 0xE6FFFFFFu);
    }
    /** O recorte pronto: JPEG de kFaceSide. Vazio se não há imagem. */
    std::string jpeg() const {
        if (!on()) return {};
        const float s = side();
        const std::vector<uint8_t> px = square(img_, cx_ - s * 0.5f, cy_ - s * 0.5f, s, pro::kFaceSide);
        for (int q = 90; q >= 50; q -= 10) {  // o servidor aceita até 256 KB: um quadrado de 256 fica muito abaixo, mas confirma-se
            const std::vector<uint8_t> out = jpeg::encode(px.data(), pro::kFaceSide, pro::kFaceSide, q);
            if (!out.empty() && out.size() <= pro::kFaceBytes) return std::string(out.begin(), out.end());
        }
        return {};
    }
    /** Para os testes e a gravação: o meio e o zoom. */
    void place(float cx, float cy, float zoom) { cx_ = cx; cy_ = cy; zoom_ = std::max(1.f, zoom); keep(); }

private:
    /** A roda fica sempre cheia de imagem. */
    void keep() {
        const float h = side() * 0.5f;
        cx_ = std::max(h, std::min(static_cast<float>(img_.w) - h, cx_));
        cy_ = std::max(h, std::min(static_cast<float>(img_.h) - h, cy_));
    }
    png::Image img_;
    float cx_ = 0, cy_ = 0, zoom_ = 1;
    int ptr_[2] = {-1, -1};
    float at_[2][2] = {};
    std::vector<uint8_t> view_;
    std::string viewKey_;
};

}  // namespace studio::avatar
