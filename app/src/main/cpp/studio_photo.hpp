// Abrir uma imagem guardada, seja qual for o formato, já direita: um telemóvel fotografa sempre deitado e escreve no ficheiro para que
// lado se deve rodar (EXIF). O PNG abre-se aqui; os outros formatos abre-os o sistema (studio_gallery.hpp).
#pragma once
#include <cstdint>
#include <cstring>
#include <vector>

#include "studio_png.hpp"

namespace studio::photo {

/** Quem abre os outros formatos (JPEG, WebP, HEIC). Põe-se ao arrancar; pode ser chamado de vários fios. */
using Other = bool (*)(const uint8_t* data, size_t n, png::Image* img);
inline Other& others() { static Other f = nullptr; return f; }

/** Como a máquina estava quando fotografou um JPEG: 1 a 8, como no EXIF; 1 = direita, ou não se sabe. */
inline int turned(const uint8_t* d, size_t n) {
    if (n < 4 || d[0] != 0xFF || d[1] != 0xD8) return 1;
    for (size_t at = 2; at + 4 <= n && d[at] == 0xFF;) {
        const size_t len = static_cast<size_t>(d[at + 2]) << 8 | d[at + 3];
        if (d[at + 1] == 0xDA || len < 2 || at + 2 + len > n) return 1;
        const uint8_t* e = d + at + 4;
        const size_t m = len - 2;
        if (d[at + 1] == 0xE1 && m >= 14 && !std::memcmp(e, "Exif\0", 6)) {
            const uint8_t* t = e + 6;
            const size_t size = m - 6;
            const bool little = t[0] == 'I';
            const auto u16 = [&](size_t p) -> uint32_t { return p + 2 > size ? 0u : little ? t[p] | t[p + 1] << 8 : t[p] << 8 | t[p + 1]; };
            const auto u32 = [&](size_t p) -> uint32_t { return little ? u16(p) | u16(p + 2) << 16 : u16(p) << 16 | u16(p + 2); };
            const size_t dir = u32(4);
            const uint32_t count = dir < size ? u16(dir) : 0;
            for (uint32_t i = 0; i < count && dir + 14 + 12 * i <= size; ++i)
                if (u16(dir + 2 + 12 * i) == 0x0112) { const int o = static_cast<int>(u16(dir + 10 + 12 * i)); return o >= 1 && o <= 8 ? o : 1; }
        }
        at += 2 + len;
    }
    return 1;
}

/** Põe direita uma imagem com a marca [o] do EXIF. */
inline void straighten(png::Image* img, int o) {
    if (o <= 1 || o > 8) return;
    const int w = img->w, h = img->h, W = o >= 5 ? h : w, H = o >= 5 ? w : h;
    std::vector<uint8_t> out(img->rgba.size());
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            int sx = x, sy = y;
            switch (o) {
                case 2: sx = w - 1 - x; break;
                case 3: sx = w - 1 - x; sy = h - 1 - y; break;
                case 4: sy = h - 1 - y; break;
                case 5: sx = y; sy = x; break;
                case 6: sx = y; sy = h - 1 - x; break;
                case 7: sx = w - 1 - y; sy = h - 1 - x; break;
                case 8: sx = w - 1 - y; sy = x; break;
                default: break;
            }
            std::memcpy(&out[(static_cast<size_t>(y) * W + x) * 4], &img->rgba[(static_cast<size_t>(sy) * w + sx) * 4], 4);
        }
    img->rgba.swap(out);
    img->w = W; img->h = H;
}

/** Abre um ficheiro de imagem. Guarda-se sempre o original, sem o voltar a comprimir. */
inline bool open(const uint8_t* data, size_t n, png::Image* img) {
    if (png::decode(data, n, img)) return true;
    if (!others() || !others()(data, n, img) || img->w < 1 || img->h < 1 || img->rgba.size() != static_cast<size_t>(img->w) * img->h * 4) return false;
    straighten(img, turned(data, n));
    return true;
}

}  // namespace studio::photo
