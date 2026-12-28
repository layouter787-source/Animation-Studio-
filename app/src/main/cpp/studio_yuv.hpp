// Uma imagem de vídeo (luz e cor separadas, a cor com metade do tamanho) em píxeis RGBA, já direita; e ao contrário, para exportar.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

#include "studio_png.hpp"

namespace studio::yuv {

struct Plane { const uint8_t* at = nullptr; int row = 0, pixel = 1; };
/** [x0, y0]: onde começa a parte que se vê (o descodificador arredonda os tamanhos). [bt]: 601, 709 ou 2020. [full]: o preto é 0, e não 16. */
struct Picture { Plane y, u, v; int x0 = 0, y0 = 0, w = 0, h = 0; int bt = 709; bool full = false; };

/** Quanto pesa cada parte: R = y(Y - black) + rv V; G = y(Y - black) - gu U - gv V; B = y(Y - black) + bu U. */
struct Weights { double y, rv, bu, gu, gv; int black; };
inline Weights weights(int bt, bool full) {
    const double kr = bt == 601 ? 0.299 : bt == 2020 ? 0.2627 : 0.2126, kb = bt == 601 ? 0.114 : bt == 2020 ? 0.0593 : 0.0722, kg = 1 - kr - kb;
    const double sy = full ? 1.0 : 255.0 / 219, sc = full ? 1.0 : 255.0 / 224;
    return {sy, 2 * (1 - kr) * sc, 2 * (1 - kb) * sc, 2 * (1 - kb) * kb / kg * sc, 2 * (1 - kr) * kr / kg * sc, full ? 0 : 16};
}

/** [turn]: quantos graus se roda para a direita (0, 90, 180, 270): os telemóveis gravam deitado. */
inline void toRgba(const Picture& p, int turn, png::Image* out) {
    const bool side = turn == 90 || turn == 270;
    out->w = side ? p.h : p.w; out->h = side ? p.w : p.h;
    out->rgba.resize(static_cast<size_t>(p.w) * p.h * 4);
    const Weights k = weights(p.bt, p.full);
    const auto fix = [](double v) { return static_cast<int>(std::lround(v * 65536)); };
    const int cy = fix(k.y), rv = fix(k.rv), bu = fix(k.bu), gu = fix(k.gu), gv = fix(k.gv), black = k.black;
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

/** RGBA opaco (medidas pares) para a gama de vídeo (16 a 235). A cor é a média de cada quadrado de 4 píxeis. */
struct Target { uint8_t *y = nullptr, *u = nullptr, *v = nullptr; int row = 0, colourRow = 0, pixel = 1; };
inline void fromRgba(const uint8_t* rgba, int w, int h, int bt, const Target& t) {
    const double kr = bt == 601 ? 0.299 : 0.2126, kb = bt == 601 ? 0.114 : 0.0722, kg = 1 - kr - kb;
    const auto fix = [](double v) { return static_cast<int>(std::lround(v * 65536)); };
    const double sy = 219.0 / 255, sc = 224.0 / 255;
    const int yr = fix(kr * sy), yg = fix(kg * sy), yb = fix(kb * sy);
    const int ur = fix(-kr / (2 * (1 - kb)) * sc), ub = fix(0.5 * sc), ug = -ur - ub, vr = fix(0.5 * sc), vb = fix(-kb / (2 * (1 - kr)) * sc), vg = -vr - vb;
    for (int j = 0; j < h; j += 2) {
        const uint8_t* a = rgba + static_cast<size_t>(j) * w * 4;
        const uint8_t* b = a + static_cast<size_t>(w) * 4;
        uint8_t *l = t.y + static_cast<std::ptrdiff_t>(j) * t.row, *m = l + t.row;
        uint8_t *u = t.u + static_cast<std::ptrdiff_t>(j / 2) * t.colourRow, *v = t.v + static_cast<std::ptrdiff_t>(j / 2) * t.colourRow;
        for (int i = 0; i < w; i += 2, a += 8, b += 8, l += 2, m += 2, u += t.pixel, v += t.pixel) {
            const auto light = [&](const uint8_t* p) { return static_cast<uint8_t>((yr * p[0] + yg * p[1] + yb * p[2] + (16 << 16) + 32768) >> 16); };
            l[0] = light(a); l[1] = light(a + 4); m[0] = light(b); m[1] = light(b + 4);
            const int R = a[0] + a[4] + b[0] + b[4], G = a[1] + a[5] + b[1] + b[5], B = a[2] + a[6] + b[2] + b[6];
            *u = static_cast<uint8_t>((ur * R + ug * G + ub * B + (512 << 16) + 131072) >> 18);
            *v = static_cast<uint8_t>((vr * R + vg * G + vb * B + (512 << 16) + 131072) >> 18);
        }
    }
}

}  // namespace studio::yuv
