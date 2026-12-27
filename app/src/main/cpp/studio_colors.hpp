#pragma once
/**
 * Cor: contas de matiz, saturação e brilho; as cores usadas há pouco e as guardadas; e as paletas prontas. Só contas e texto;
 * quem desenha é studio_ui.hpp. Uma cor é 0xRRGGBB (a opacidade é do pincel, não da cor).
 */
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace studio::colors {

constexpr size_t kRecents = 7, kMine = 60;

/** Matiz 0..1 (0 = vermelho), saturação e brilho 0..1. */
struct Hsv { float h = 0, s = 0, v = 0; };

inline uint32_t pack(float r, float g, float b) {
    auto u = [](float x) { return static_cast<uint32_t>(std::max(0.f, std::min(1.f, x)) * 255.f + 0.5f); };
    return u(r) << 16 | u(g) << 8 | u(b);
}
inline uint32_t rgb(const Hsv& c) {
    const float h = (c.h - std::floor(c.h)) * 6.f;
    auto k = [&](float shift) {  // quanto deste canal tem a cor pura
        const float x = std::fmod(h + shift, 6.f);
        return std::max(0.f, std::min(1.f, std::fabs(x - 3.f) - 1.f));
    };
    auto one = [&](float shift) { return c.v * (1.f - c.s * (1.f - k(shift))); };
    return pack(one(0.f), one(4.f), one(2.f));
}
/** [was]: de onde vêm a matiz de um cinzento e a saturação do preto, que a cor sozinha não diz. */
inline Hsv hsv(uint32_t c, const Hsv& was = {}) {
    const float r = static_cast<float>(c >> 16 & 255) / 255.f, g = static_cast<float>(c >> 8 & 255) / 255.f, b = static_cast<float>(c & 255) / 255.f;
    const float hi = std::max({r, g, b}), d = hi - std::min({r, g, b});
    Hsv o{was.h, hi > 0 ? d / hi : was.s, hi};
    if (d > 0) {
        const float h = hi == r ? (g - b) / d : hi == g ? 2.f + (b - r) / d : 4.f + (r - g) / d;
        o.h = (h < 0 ? h + 6.f : h) / 6.f;
    }
    return o;
}
/** Quão clara parece (0..1), para escolher a tinta do que se escreve por cima. */
inline float light(uint32_t c) {
    return (0.299f * static_cast<float>(c >> 16 & 255) + 0.587f * static_cast<float>(c >> 8 & 255) + 0.114f * static_cast<float>(c & 255)) / 255.f;
}

struct Palette {
    const char* name;
    uint32_t c[12];
};
inline constexpr Palette kPalettes[] = {
    {"Base", {0x111111, 0xFFFFFF, 0xE5484D, 0xF76B15, 0xFFC53D, 0x30A46C, 0x12A594, 0x3E63DD, 0x8E4EC6, 0xD6409F, 0x7A4A2B, 0x8B8D98}},
    {"Pele", {0xFFE8D6, 0xFAD7BD, 0xF2C19E, 0xE5A980, 0xD19065, 0xB9774D, 0x9C5F3B, 0x7E4A2D, 0x613722, 0x472718, 0xE88F80, 0xB5574F}},
    {"Cabelo", {0x17131A, 0x2E2024, 0x4A2E22, 0x6B412A, 0x8E5A34, 0xB37B45, 0xD9A860, 0xF1D395, 0xA63C22, 0xD0602F, 0x9A9AA3, 0xE4E4E9}},
    {"Natureza", {0x1F3322, 0x2F5233, 0x44773F, 0x65994B, 0x93BA5C, 0xC8D77F, 0x3B2A1E, 0x5E4530, 0x876648, 0xB39470, 0x77787A, 0xA9ADA6}},
    {"Céu e água", {0x0D1B3D, 0x1B3A6B, 0x2C62A6, 0x4A90D0, 0x82BCE8, 0xC4E2F6, 0x0F4C5C, 0x1E8A8C, 0x63C4B8, 0xFFD9A8, 0xF7A07C, 0x9C6BA8}},
    {"Fogo e luz", {0x3A0D0A, 0x7A1710, 0xBF2A12, 0xE8541A, 0xFB8B24, 0xFFBE3B, 0xFFE27A, 0xFFF7D1, 0xFF3FA4, 0xB43CFF, 0x3FD0FF, 0x5CFF9D}},
    {"Pastel", {0xF9C6CF, 0xFBD6BE, 0xFCEBB8, 0xDDEFC2, 0xBFE8D3, 0xBCE3EE, 0xC3D3F5, 0xD6C9F2, 0xF0C8E8, 0xEADFD3, 0xF6F1E7, 0xC9CCD6}},
    {"Cinzas", {0x000000, 0x17181A, 0x2C2E31, 0x43464A, 0x5B5F64, 0x747980, 0x8E939A, 0xA7ACB3, 0xC0C4CA, 0xD7DADF, 0xEBEDF0, 0xFFFFFF}},
};
constexpr int kPaletteCount = static_cast<int>(sizeof kPalettes / sizeof kPalettes[0]);

/** As cores da pessoa, da mais recente para a mais antiga. */
struct Lists {
    std::vector<uint32_t> recent, mine;

    void used(uint32_t c) {
        c &= 0xFFFFFFu;
        recent.erase(std::remove(recent.begin(), recent.end(), c), recent.end());
        recent.insert(recent.begin(), c);
        if (recent.size() > kRecents) recent.resize(kRecents);
    }
    bool has(uint32_t c) const { return std::find(mine.begin(), mine.end(), c & 0xFFFFFFu) != mine.end(); }
    /** Guarda a cor; se já estava guardada, tira-a. Devolve se ficou guardada. */
    bool toggle(uint32_t c) {
        c &= 0xFFFFFFu;
        const auto at = std::find(mine.begin(), mine.end(), c);
        if (at != mine.end()) { mine.erase(at); return false; }
        mine.insert(mine.begin(), c);
        if (mine.size() > kMine) mine.resize(kMine);
        return true;
    }
};

/** Grava as listas e a cor [now]. Escreve ao lado e troca no fim: se faltar a luz a meio, fica o ficheiro antigo. */
inline bool save(const std::string& path, const Lists& l, uint32_t now) {
    const std::string part = path + ".novo";
    std::FILE* f = std::fopen(part.c_str(), "w");
    if (!f) return false;
    auto put = [&](char kind, uint32_t c) { std::fprintf(f, "%c %06X\n", kind, static_cast<unsigned>(c & 0xFFFFFFu)); };
    put('a', now);
    for (const uint32_t c : l.recent) put('u', c);
    for (const uint32_t c : l.mine) put('m', c);
    const bool ok = std::fflush(f) == 0 && !std::ferror(f);
    std::fclose(f);
    return ok && std::rename(part.c_str(), path.c_str()) == 0;
}
/** Lê as listas e, se lá estiver, a cor que estava escolhida; salta linhas estragadas. */
inline void load(const std::string& path, Lists* l, uint32_t* now) {
    *l = Lists{};
    std::FILE* f = std::fopen(path.c_str(), "r");
    if (!f) return;
    char line[64];
    while (std::fgets(line, sizeof line, f)) {
        char kind = 0;
        unsigned c = 0;
        if (std::sscanf(line, "%c %x", &kind, &c) != 2 || c > 0xFFFFFFu) continue;
        std::vector<uint32_t>& v = kind == 'u' ? l->recent : l->mine;
        if (kind == 'a') *now = 0xFF000000u | c;
        else if ((kind == 'u' || kind == 'm') && v.size() < (kind == 'u' ? kRecents : kMine) && std::find(v.begin(), v.end(), c) == v.end()) v.push_back(c);
    }
    std::fclose(f);
}

}  // namespace studio::colors
