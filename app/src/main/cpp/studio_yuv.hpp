// Uma imagem de vídeo (luz e cor separadas, a cor com metade do tamanho) em píxeis RGBA, já direita.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

#include "studio_png.hpp"

namespace studio::yuv {

struct Plane { const uint8_t* at = nullptr; int row = 0, pixel = 1; };
/** [x0, y0]: onde começa a parte que se vê (o descodificador arredonda os tamanhos). [bt]: 601, 709 ou 2020. [full]: o preto é 0, e não 16. */
struct Picture { Plane y, u, v; int x0 = 0, y0 = 0, w = 0, h = 0; int bt = 709; bool full = false; };

/** [turn]: quantos graus se roda para a direita (0, 90, 180, 270): os telemóveis gravam deitado. */
inline void toRgba(const Picture& p, int turn, png::Image* out) {
    const bool side = turn == 90 || turn == 270;
    out->w = side ? p.h : p.w; out->h = side ? p.w : p.h;
    out->rgba.resize(static_cast<size_t>(p.w) * p.h * 4);
    const double kr = p.bt == 601 ? 0.299 : p.bt == 2020 ? 0.2627 : 0.2126, kb = p.bt == 601 ? 0.114 : p.bt == 2020 ? 0.0593 : 0.0722, kg = 1 - kr - kb;
    const double sy = p.full ? 1.0 : 255.0 / 219, sc = p.full ? 1.0 : 255.0 / 224;
    const auto fix = [](double v) { return static_cast<int>(std::lround(v * 65536)); };
    const int cy = fix(sy), rv = fix(2 * (1 - kr) * sc), bu = fix(2 * (1 - kb) * sc), gu = fix(2 * (1 - kb) * kb / kg * sc), gv = fix(2 * (1 - kr) * kr / kg * sc), black = p.full ? 0 : 16;
    const auto put = [](int v) { v = (v + 32768) >> 16; return static_cast<uint8_t>(v < 0 ? 0 : v > 255 ? 255 : v); };
    const std::ptrdiff_t W = out->w, H = out->h;
    // onde cai o primeiro píxel, e quanto se anda por coluna e por linha
    const std::ptrdiff_t from = turn == 90 ? W - 1 : turn == 180 ? H * W - 1 : turn == 270 ? (H - 1) * W : 0;
    const std::ptrdiff_t dx = turn == 90 ? W : turn == 180 ? -1 : turn == 270 ? -W : 1, dy = turn == 90 ? -1 : turn == 180 ? -W : turn == 270 ? 1 : W;
    for (int y = 0; y < p.h; ++y) {
        const int sy0 = y + p.y0, cyRow = sy0 >> 1;
        const uint8_t* l = p.y.at + static_cast<std::ptrdiff_t>(sy0) * p.y.row;
        const uint8_t* u = p.u.at + static_cast<std::ptrdiff_t>(cyRow) * p.u.row;
        const uint8_t* v = p.v.at + static_cast<std::ptrdiff_t>(cyRow) * p.v.row;
        uint8_t* o = out->rgba.data() + (from + y * dy) * 4;
        for (int x = 0; x < p.w; ++x, o += dx * 4) {
            const int sx = x + p.x0, c = sx >> 1;
            const int Y = (l[static_cast<std::ptrdiff_t>(sx) * p.y.pixel] - black) * cy;
            const int U = u[static_cast<std::ptrdiff_t>(c) * p.u.pixel] - 128, V = v[static_cast<std::ptrdiff_t>(c) * p.v.pixel] - 128;
            o[0] = put(Y + rv * V); o[1] = put(Y - gu * U - gv * V); o[2] = put(Y + bu * U); o[3] = 255;
        }
    }
}

}  // namespace studio::yuv
