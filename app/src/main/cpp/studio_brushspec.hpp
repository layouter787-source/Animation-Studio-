// Do traço gravado (+ pincel do catálogo) à receita do motor de traço (studio_stroke.hpp). Mesma decisão que a interface antiga
// tomava ao desenhar: tinta contínua ou de borda suave, toques suaves, cerdas, lápis realista ou linhas paralelas.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "studio_catalog.hpp"
#include "studio_library.hpp"
#include "studio_stroke.hpp"

namespace studio::brushspec {

/** Id dos traços feitos com a caneta natural. Os desenhos antigos têm o id vazio e ficam com o aspeto de sempre. */
inline constexpr const char* kPen = "caneta-b";

/** Tinta com o contorno da caneta natural (a caneta da app e as canetas da biblioteca). */
inline bool isPen(const char* brush) {
    if (std::strcmp(brush, kPen) == 0) return true;
    const catalog::Preset* p = library::preset(brush);
    return p && p->tip.mode == tip::PEN;
}

/** O que o traço gravado guarda (sem os pontos). */
struct StrokeInfo {
    uint32_t colorArgb = 0xFF000000u;
    float width = 4.f;
    float taper = 0.6f;
    float hardness = 1.f;
    bool erase = false;
    int mode = 0;               // 0 normal, 1 dentro, 2 por trás
    const char* brush = "";     // id do catálogo; vazio = traço contínuo
    bool hasSeed = false;       // semente fixada pelo documento (traço movido): usa [seed] em vez do primeiro ponto
    int seed = 0;
};

/** Semente estável do traço: decide variante das cerdas, ruído do lápis e opacidade de cada linha. */
inline int seedOf(const std::vector<stroke::Pt>& pts) {
    if (pts.empty()) return 0;
    return static_cast<int>(pts[0].x * 131.f) * 31 + static_cast<int>(pts[0].y * 131.f);
}

/** Receita do traço. [taperEnds] = opção "pontas afinadas"; [live] = traço em curso (a ponta do fim nasce ao levantar a caneta).
 *  Devolve false se o pincel não é desenhável (formas de carimbo antigas, que já não existem no catálogo). */
inline bool make(const StrokeInfo& s, const std::vector<stroke::Pt>& pts, bool taperEnds, bool live, stroke::Spec* out) {
    stroke::Spec S;
    const catalog::Preset* p = library::preset(s.brush);
    if (p && p->stamp != 0) return false;  // formas de carimbo antigas: não existem no catálogo
    S.rgb[0] = static_cast<uint8_t>((s.colorArgb >> 16) & 255);
    S.rgb[1] = static_cast<uint8_t>((s.colorArgb >> 8) & 255);
    S.rgb[2] = static_cast<uint8_t>(s.colorArgb & 255);
    S.alpha = static_cast<float>((s.colorArgb >> 24) & 255) / 255.f;
    S.erase = s.erase;
    S.mode = s.erase ? stroke::NORMAL : std::min(2, std::max(0, s.mode));
    S.width = s.width;
    S.hardness = std::min(1.f, std::max(0.f, s.hardness));
    S.endTaper = -1.f;
    S.seed = s.hasSeed ? s.seed : seedOf(pts);
    S.eraserBleed = 1.f;
    if (p && p->proc >= 0) {  // carimbo procedural: espalhado ao longo do traço, pinta sempre com a cor escolhida
        S.kind = stroke::STAMPS;
        S.stampKind = p->proc;
        S.stampSpacing = p->spacing;
        S.stampSizeJitter = p->sizeJitter;
        S.stampRot = p->rotJitter;
        S.stampScatter = p->scatter;
        S.stampFollow = p->follow;
        *out = S;
        return true;
    }
    if (p) {
        S.grain = p->grain;
        S.grainKind = p->texture;
        if (p->tip.mode == tip::DABS || p->tip.mode == tip::SHAPES) {
            S.kind = p->tip.mode == tip::DABS ? stroke::DABS_TIP : stroke::SHAPES;
            S.tip = p->tip;
            S.taper = taperEnds ? std::min(1.f, std::max(0.f, s.taper)) : 0.f;
            S.variant = ((S.seed % 6) + 6) % 6;
            *out = S;
            return true;
        }
        if (p->bristle > 0.f) {
            S.kind = stroke::DABS_BRISTLE;
            S.bristle = p->bristle;
            const long long v = static_cast<long long>(S.seed);
            S.variant = static_cast<int>(((v % 6) + 6) % 6);
            *out = S;
            return true;
        }
        if (p->pencil) {
            S.kind = stroke::DABS_PEN;
            S.hardness = p->penHardness;
            S.flow = p->penFlow;
            S.penSpacing = 0.07f;
            S.penFade = p->penFade;
            S.penJitter = p->penJitter;
            *out = S;
            return true;
        }
        if (p->soft) {
            S.kind = stroke::DABS_SOFT;
            S.spacing = 0.08f;
            S.flow = 1.f - static_cast<float>(std::pow(0.05, 0.08f));
            S.dabTaper = taperEnds ? s.taper * 0.4f : 0.f;
            *out = S;
            return true;
        }
        if (p->lines > 1) {
            S.kind = stroke::LINES;
            S.lines = p->lines;
            S.lineJitter = p->lineJitter;
            *out = S;
            return true;
        }
    }
    const float inkTaper = taperEnds ? std::min(1.5f, std::max(0.f, s.taper / 0.6f)) : 0.f;
    S.pen = isPen(s.brush);
    if (p && p->tip.mode == tip::PEN) S.speedWidth = p->tip.speed;
    S.taper = S.pen ? inkTaper * 0.5f : inkTaper;
    S.endTaper = live ? 0.f : (S.pen ? inkTaper * 0.6f : inkTaper);
    S.kind = S.hardness > 0.95f ? stroke::SOLID : stroke::SOFT_STACK;
    *out = S;
    return true;
}

}  // namespace studio::brushspec

