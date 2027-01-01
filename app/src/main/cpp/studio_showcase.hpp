// A montra do Pro: cada ferramenta mostra-se na própria app, gravada a trabalhar (studio_montra.hpp). Por baixo, uma tira com uma imagem de
// cada, como na linha do tempo, e uma agulha que anda com a gravação.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "studio_lang.hpp"
#include "studio_montra.hpp"
#include "studio_painter.hpp"
#include "studio_pro.hpp"

namespace studio::showcase {

using ui::Box;
using ui::Painter;

enum Feature : int { Bones = pro::Bones, Mesh = pro::Mesh, Camera = pro::Camera, Solid = pro::Solid, Video = pro::Video, Voice = pro::Voice, Export = pro::Export, kFeatures = pro::kTools };
struct Words { const char *tab, *title, *about; };
inline Words words(int f) {
    switch (f) {
        case Bones: return {tr("Ossos"), tr("Ossos e poses"), tr("IK, FK, molas e poses espelhadas")};
        case Mesh: return {tr("Malha"), tr("Malha"), tr("Oito pincéis para dobrar um desenho")};
        case Camera: return {tr("Câmara"), tr("Câmara com profundidade"), tr("O cenário ganha distância quando ela anda")};
        case Solid: return {"3D", tr("Modelar e esculpir em 3D"), tr("Dez pincéis de barro e exportar em GLB")};
        case Video: return {tr("Vídeo"), tr("Editor de vídeo"), tr("Cortar, juntar, velocidade, texto e som")};
        case Voice: return {tr("Voz"), tr("Voz e boca"), tr("Gravas a voz e a boca acompanha")};
        default: return {"GIF", tr("GIF e fundo transparente"), tr("Leva o desenho sem o papel, em GIF ou PNG")};
    }
}

class Showcase {
public:
    static constexpr int64_t kEach = 6000, kSwap = 420;  // sem gravação, quanto fica cada uma
    /** A hora de quem chama pode estar parada desde a última vez: a primeira começa a contar no primeiro tick. */
    void open(int64_t t, int f = 0) { at_ = -1; now_ = std::max(now_, t); shown_ = was_ = std::max(0, std::min(kFeatures - 1, f)); swap_ = -100000; }
    void pick(int f) { turn(f, now_); }
    int shown() const { return shown_; }
    /** Fechou-se: os vídeos deixam de se ler. */
    void rest() { reels_.rest(); }
    void tick(int64_t t) {
        now_ = t;
        if (at_ < 0) at_ = t;
        if (t - at_ >= each(shown_)) turn((shown_ + 1) % kFeatures, t);
    }
    /** O palco: a gravação, com o nome e o que faz por baixo. [words]: com a frase por baixo; sem ela, só a gravação. */
    void stage(Painter& g, const font::Font& f, const Box& b, float dp, bool words = true) {
        const float u = std::min(1.f, static_cast<float>(now_ - swap_) / static_cast<float>(kSwap)), e = 1.f - (1.f - u) * (1.f - u) * (1.f - u);
        const float foot = words ? 52 * dp : 0;
        const Box top{b.x, b.y, b.w, b.h - foot};
        const float r = 14 * dp;
        g.clip(top);
        if (u < 1.f) film(g, f, Box{top.x - top.w * 0.35f * e, top.y, top.w, top.h}, was_, now_ - before_, r);
        film(g, f, Box{top.x + top.w * (1.f - e), top.y, top.w, top.h}, shown_, since(), r);
        g.unclip();
        if (!words) return;
        const Words w = showcase::words(shown_);
        const float in = 4 * dp, room = b.w - 2 * in, slide = 10 * dp * (1.f - e);
        const auto line = [&](const char* s, float y, float size, uint32_t c) { g.text(f, s, b.x + in + slide, y, size * std::min(1.f, room / std::max(1.f, f.width(s, size))), c); };
        line(w.title, top.y + top.h + 24 * dp, 16.f * dp, ui::theme::kStrong);
        line(w.about, top.y + top.h + 44 * dp, 12.5f * dp, ui::theme::kSoft);
    }
    static Box cell(const Box& strip, int i, float dp) { const float gap = 6 * dp, w = (strip.w - gap * (kFeatures - 1)) / kFeatures; return Box{std::round(strip.x + (w + gap) * static_cast<float>(i)), strip.y, std::floor(w), strip.h}; }
    /** A tira: uma imagem de cada ferramenta, com o nome por baixo, e a agulha a passar pela que está à vista. */
    void strip(Painter& g, const font::Font& f, const Box& b, float dp) {
        for (int i = 0; i < kFeatures; ++i) {
            const Box c = cell(b, i, dp), pic{c.x, c.y, c.w, c.h - 18 * dp};
            const bool on = i == shown_;
            const auto p = reels_.poster(i, static_cast<int>(pic.w), static_cast<int>(pic.h));
            if (p) g.image(p->rgba, p->w, p->h, pic, 5 * dp);
            else g.rrect(pic, 5 * dp, ui::theme::kPaper);
            if (!on && p) g.rrect(pic, 5 * dp, 0x46000000u);  // as outras um pouco apagadas
            if (on) g.border(Box{pic.x - 2 * dp, pic.y - 2 * dp, pic.w + 4 * dp, pic.h + 4 * dp}, 7 * dp, 2 * dp, ui::theme::kBlue);
            const char* const s = words(i).tab;
            const float size = 10.5f * dp * std::min(1.f, c.w / std::max(1.f, f.width(s, 10.5f * dp)));
            g.text(f, s, c.x + (c.w - f.width(s, size)) * 0.5f, c.y + c.h - 3 * dp, size, on ? ui::theme::kStrong : ui::theme::kSoft);
        }
        const Box c = cell(b, shown_, dp);
        const float x = c.x + c.w * std::min(1.f, static_cast<float>(since()) / static_cast<float>(each(shown_))), y = c.y - 5 * dp, low = c.y + c.h - 18 * dp;
        g.capsule(x, y, x, low, 1.6f * dp, ui::theme::kWhite);
        g.capsule(x, y, x, y, 6 * dp, ui::theme::kWhite);
    }
    /** A gravação que está à vista, sozinha, num quadrado redondo: enquanto se espera. */
    void alone(Painter& g, const font::Font& f, const Box& b, float r) {
        g.clip(b);
        film(g, f, b, shown_, since(), r);
        g.unclip();
    }

private:
    int64_t since() const { return at_ < 0 ? 0 : now_ - at_; }
    int64_t each(int f) const { const int64_t n = reels_.length(f); return n > 0 ? n : kEach; }
    void turn(int f, int64_t t) { was_ = shown_; before_ = at_; shown_ = f; at_ = swap_ = t; }
    /** Uma gravação em [b]. Enquanto ainda não chegou (ou se não há gravações), um cartão com o nome dela. */
    void film(Painter& g, const font::Font& f, const Box& b, int which, int64_t ms, float r) {
        const auto p = reels_.frame(which, ms, static_cast<int>(std::lround(b.w)), static_cast<int>(std::lround(b.h)));
        if (p) { g.image(p->rgba, p->w, p->h, Box{std::round(b.x), std::round(b.y), b.w, b.h}, r); return; }
        g.rrect(b, r, ui::theme::kPaper);
        const char* const s = words(which).title;
        const float size = 15.f * (b.h / 200.f);
        g.text(f, s, b.x + (b.w - f.width(s, size)) * 0.5f, b.y + b.h * 0.5f + size * 0.35f, size, ui::theme::kSoft);
    }
    montra::Reels reels_;
    int shown_ = 0, was_ = 0;
    int64_t at_ = -1, before_ = 0, swap_ = -100000, now_ = 0;
};

}  // namespace studio::showcase
