// As duas cores que se escolhem. A da interface: temas prontos, escuros e claros, e uma cor própria; muda a matiz dos painéis e das teclas e guarda a
// claridade de cada uma. A de destaque: a das ações, das pegas e do que está escolhido; ou acompanha a da interface ou tem a sua matiz. Nas duas a letra lê-se sempre. O que está à volta da folha não muda, para não enganar as cores do desenho.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

#include "studio_painter.hpp"

namespace studio::tones {

namespace theme = ui::theme;

struct Preset { const char* name; float hue, soft, light; bool day = false; };  // matiz (graus), saturação e claridade em relação ao tema de origem; [day]: claro
constexpr Preset kPresets[] = {
    {"Grafite", 0, 0, 1}, {"Preto", 0, 0, 0.5f}, {"Claro", 0, 0, 1, true}, {"Papel", 34, 0.42f, 1, true}, {"Azul", 220, 0.38f, 0.95f}, {"Petróleo", 188, 0.42f, 0.88f},
    {"Verde", 152, 0.30f, 0.86f}, {"Café", 26, 0.27f, 0.90f}, {"Vinho", 342, 0.32f, 0.90f}, {"Violeta", 265, 0.30f, 0.98f},
};
constexpr int kOwn = 10;  // a cor própria: só se escolhe a matiz

struct Accent { const char* name; int hue; };
constexpr Accent kAccents[] = {{"Azul", 225}, {"Ciano", 190}, {"Verde", 150}, {"Laranja", 25}, {"Rosa", 335}, {"Violeta", 265}};
constexpr int kAccentCount = 6;

struct Tone {
    int which = 0, hue = 200;  // a matiz e [day] só contam na cor própria
    bool day = false;          // a cor própria é clara
    int act = -1;              // a matiz do destaque; -1: a da interface
    bool operator==(const Tone& o) const { return which == o.which && act == o.act && (which != kOwn || (hue == o.hue && day == o.day)); }
    bool sound() const { return which >= 0 && which <= kOwn && hue >= 0 && hue < 360 && act >= -1 && act < 360; }
    std::string accentName() const {
        if (act < 0) return "Da interface";
        for (const Accent& a : kAccents) if (a.hue == act) return a.name;
        return "A tua cor";
    }
    Preset is() const { return which == kOwn ? Preset{"A tua cor", static_cast<float>(hue), day ? 0.42f : 0.34f, day ? 1.f : 0.92f, day} : kPresets[which]; }
};

inline uint32_t fromHsl(float h, float s, float l) {
    const float c = (1 - std::fabs(2 * l - 1)) * s;
    const auto part = [&](float n) {
        const float k = std::fmod(n + h / 30.f, 12.f);
        return static_cast<uint32_t>(std::lround(255.f * (l - c * 0.5f * std::max(-1.f, std::min({k - 3.f, 9.f - k, 1.f})))));
    };
    return 0xFF000000u | part(0) << 16 | part(8) << 8 | part(4);
}
/** Contraste entre duas cores (1 a 21, como nas regras de acessibilidade). */
inline float contrast(uint32_t a, uint32_t b) {
    const auto light = [](uint32_t c) {
        const auto lin = [](uint32_t v) { const float u = static_cast<float>(v & 0xFF) / 255.f; return u <= 0.04045f ? u / 12.92f : std::pow((u + 0.055f) / 1.055f, 2.4f); };
        return 0.2126f * lin(c >> 16) + 0.7152f * lin(c >> 8) + 0.0722f * lin(c);
    };
    const float x = light(a), y = light(b);
    return (std::max(x, y) + 0.05f) / (std::min(x, y) + 0.05f);
}
struct Colors { uint32_t bar, cell, outline, active, accent, act, dark, back, paper, ink, strong, soft, dim, danger, press, track, tint, tintOn, around; };  // [around]: à volta da folha
constexpr Colors kFirst{0xFF3C4149u, 0xFF4F545Bu, 0xFF666A71u, 0xFF585D64u, 0xFFC8CCD4u, 0xFF5279F0u, 0xFF1B1E24u, 0xFF25282Du, 0xFF31353Bu,
                        0xFFF1F2F5u, 0xFFFFFFFFu, 0xFFA9ADB4u, 0x80A9ADB4u, 0xFFFF8A85u, 0x28FFFFFFu, 0x0EFFFFFFu, 0x19FFFFFFu, 0x2CFFFFFFu, 0xFF272A2Fu};
constexpr Colors kDay{0xFFEEF0F3u, 0xFFCFD3DAu, 0xFFA7ADB7u, 0xFFBFC4CCu, 0xFF3C424Du, 0xFF3D66E6u, 0xFFFFFFFFu, 0xFFE2E5EAu, 0xFFCDD1D8u,
                      0xFF2A2E36u, 0xFF14171Cu, 0xFF565C67u, 0x80565C67u, 0xFFC0322Du, 0x24000000u, 0x0A000000u, 0x16000000u, 0x2A000000u, 0xFFB4B9C2u};
/** A cor de ação desta matiz: a mais clara em que o branco por cima ainda se lê. */
inline uint32_t actOf(float hue) {
    uint32_t c = 0;
    for (float l = 0.63f; l > 0.2f; l -= 0.01f) if (c = fromHsl(hue, 0.66f, l); contrast(c, 0xFFFFFFFFu) >= 3.9f) break;
    return c;
}
/** A cor da interface, com o destaque dela. */
inline Colors plain(const Tone& t) {
    const Preset p = t.is();
    const Colors& from = p.day ? kDay : kFirst;
    if (p.soft == 0 && p.light == 1) return from;
    const auto dye = [&](uint32_t c, float soft, float light) {
        const uint32_t hi = std::max({c >> 16 & 0xFF, c >> 8 & 0xFF, c & 0xFF}), lo = std::min({c >> 16 & 0xFF, c >> 8 & 0xFF, c & 0xFF});
        return fromHsl(p.hue, soft, static_cast<float>(hi + lo) / 510.f * light);
    };
    Colors k = from;
    k.bar = dye(from.bar, p.soft, p.light); k.cell = dye(from.cell, p.soft * 0.8f, p.light); k.outline = dye(from.outline, p.soft * 0.6f, p.light);
    k.active = dye(from.active, p.soft * 0.8f, p.light); k.accent = dye(from.accent, p.soft * 0.6f, 1); k.dark = dye(from.dark, p.soft, p.light);
    k.back = dye(from.back, p.soft, p.light); k.paper = dye(from.paper, p.soft, p.light);
    if (p.day) k.around = dye(from.around, p.soft * 0.5f, 1);  // nos escuros fica o cinzento neutro
    else { k.soft = 0xFFB9BDC5u; k.danger = 0xFFFF9C98u; }  // um painel com cor é mais claro à vista: a letra pequena acompanha
    if (p.soft > 0) k.act = actOf(p.hue);
    return k;
}
inline Colors colors(const Tone& t) {
    Colors k = plain(t);
    if (t.act < 0) return k;
    const float h = static_cast<float>(t.act);
    const bool day = t.is().day;
    k.act = actOf(h);
    // o que está escolhido: claro nos temas escuros, escuro nos claros; afasta-se do painel até se ver bem
    for (float l = day ? 0.34f : 0.76f; l > 0.1f && l < 0.95f; l += day ? -0.01f : 0.01f)
        if (k.accent = fromHsl(h, 0.6f, l); contrast(k.accent, k.bar) >= 4.7f && contrast(k.accent, k.dark) >= 7.2f) break;
    return k;
}
/** Veste a interface com esta cor. O que estiver pintado e guardado tem de se voltar a pintar. */
inline void wear(const Tone& t) {
    const Colors c = colors(t);
    theme::kBar = c.bar; theme::kCell = c.cell; theme::kOutline = c.outline; theme::kActive = c.active; theme::kAccent = c.accent;
    theme::kBlue = c.act; theme::kDark = c.dark; theme::kBack = c.back; theme::kPaper = c.paper;
    theme::kInk = c.ink; theme::kStrong = c.strong; theme::kSoft = c.soft; theme::kDim = c.dim; theme::kDanger = c.danger;
    theme::kPress = c.press; theme::kTrack = c.track; theme::kTint = c.tint; theme::kTintOn = c.tintOn;
}

}  // namespace studio::tones
