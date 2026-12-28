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
    tune::Ref tune;             // a afinação da pessoa; vazia = o pincel tal como é
};

/** Semente estável do traço: decide variante das cerdas, ruído do lápis e opacidade de cada linha. */
inline int seedOf(const std::vector<stroke::Pt>& pts) {
    if (pts.empty()) return 0;
    return static_cast<int>(pts[0].x * 131.f) * 31 + static_cast<int>(pts[0].y * 131.f);
}

/** A receita do pincel tal como foi feito (ver [make]). */
inline bool raw(const StrokeInfo& s, const std::vector<stroke::Pt>& pts, bool taperEnds, bool live, stroke::Spec* out) {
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

/** Os controlos que mexem neste pincel (tune::For); 0 = nenhum. */
inline int tunable(const stroke::Spec& S) {
    if (S.kind == stroke::SOLID || S.kind == stroke::SOFT_STACK) return tune::Ink | tune::Edged;
    if (S.kind == stroke::DABS_TIP && S.tip.path == tip::LINE)
        return tune::Touch | (S.tip.bristle > 0.f ? 0 : tune::Edged) | (S.tip.count > 1 || S.tip.dot < 0.5f ? tune::Spray : 0);
    if (S.kind == stroke::SHAPES && S.tip.shape == shapes::NIB) return tune::Nib;
    if (S.kind == stroke::SHAPES && shapes::scattered(S.tip)) return tune::Form;
    return 0;  // nuvens, fogo, luz e padrões têm a sua própria física
}
/** Os valores de um pincel tal como foi feito. */
inline tune::Tune natural(const stroke::Spec& S) {
    tune::Tune T;
    const int can = tunable(S);
    const tip::Tip& t = S.tip;
    T.set(tune::Paper, S.grain);
    T.set(tune::Edge, S.hardness);
    if (can & tune::Ink) T.set(tune::FastThin, S.pen ? S.speedWidth : 0.f);
    if ((can & tune::Ink) && S.taper > 0.f) { T.set(tune::InLength, S.pen ? S.taper * 2.f : S.taper); T.set(tune::OutLength, T[tune::InLength]); }
    if (can & (tune::Ink | tune::Nib)) T.set(tune::Tapered, S.taper > 0.f ? 1.f : 0.f);
    if (!(can & (tune::Touch | tune::Nib | tune::Form))) return T;
    if (can & tune::Touch) {
        const bool thin = t.taper > 0.f, pale = t.fade > 0.f;
        T.set(tune::Tapered, thin || pale ? 1.f : 0.f);
        for (const tune::Field f : {tune::In, tune::Out}) T.set(f, thin ? t.thinIn : pale ? 1.f : 0.f);
        for (const tune::Field f : {tune::InAlpha, tune::OutAlpha}) T.set(f, pale ? t.paleIn : 1.f);
    }
    T.set(tune::Spacing, t.spacing); T.set(tune::Angle, t.angle); T.set(tune::Round, 1.f - t.round); T.set(tune::Follow, t.follow ? 1.f : 0.f);
    T.set(tune::Density, t.density); T.set(tune::Wet, t.wet); T.set(tune::Dry, t.dry);
    T.set(tune::Scatter, t.scatter); T.set(tune::SizeVary, t.sizeJitter); T.set(tune::AlphaVary, t.alphaJitter);
    T.set(tune::AngleVary, can & tune::Form ? t.turn / 360.f : 0.f);
    T.set(tune::Count, static_cast<float>(t.count)); T.set(tune::Dot, t.dot);
    return T;
}
/** O que se pode afinar num pincel da biblioteca, e os seus valores. */
struct Knobs { int can = 0; tune::Tune natural; };
inline Knobs knobsOf(const char* brush, float taper, float hardness) {
    StrokeInfo s;
    s.brush = brush; s.taper = taper; s.hardness = hardness;
    stroke::Spec S;
    Knobs k;
    if (raw(s, {}, true, false, &S)) { k.can = tunable(S); k.natural = natural(S); }
    return k;
}
/** O [taper] com que se desenha: num pincel de pontas redondas em que se ligaram as pontas afinadas, as da caneta. */
inline float taperOf(const tune::Ref& t, float taper) { return t && taper <= 0.f && t->on(tune::Tapered) ? 0.6f : taper; }

/** Receita do traço. [taperEnds] = opção "pontas afinadas"; [live] = traço em curso (a ponta do fim nasce ao levantar a caneta).
 *  Devolve false se o pincel não é desenhável (formas de carimbo antigas, que já não existem no catálogo). */
inline bool make(const StrokeInfo& s, const std::vector<stroke::Pt>& pts, bool taperEnds, bool live, stroke::Spec* out) {
    if (!raw(s, pts, taperEnds && (!s.tune || s.tune->on(tune::Tapered)), live, out)) return false;
    stroke::Spec& S = *out;
    const int can = tunable(S);
    if (!s.tune || !can) return true;
    const tune::Tune& T = *s.tune;
    S.tune = s.tune;
    if (can & tune::Edged) S.hardness = T[tune::Edge];
    if (can & (tune::Ink | tune::Touch)) {
        if (T[tune::Paper] > 0.f && S.grain <= 0.f) S.grainKind = grain::kFinePapers;
        S.grain = T[tune::Paper];
    }
    if ((can & tune::Ink) && S.taper > 0.f) {  // 1 = o comprimento das pontas da caneta
        S.taper = T[tune::InLength] * (S.pen ? 0.5f : 1.f);
        if (!live) S.endTaper = T[tune::OutLength] * (S.pen ? 0.6f : 1.f);
    }
    if (can & tune::Ink) { S.kind = S.hardness > 0.95f ? stroke::SOLID : stroke::SOFT_STACK; return true; }
    tip::Tip& t = S.tip;
    t.angle = T[tune::Angle]; t.follow = T.on(tune::Follow);
    if (can & (tune::Touch | tune::Nib)) t.round = 1.f - T[tune::Round];
    if (can & tune::Nib) return true;
    t.spacing = T[tune::Spacing]; t.scatter = T[tune::Scatter]; t.sizeJitter = T[tune::SizeVary];
    if (can & tune::Form) { t.turn = T[tune::AngleVary] * 360.f; return true; }
    t.density = T[tune::Density]; t.wet = T[tune::Wet]; t.dry = T[tune::Dry]; t.alphaJitter = T[tune::AlphaVary];
    if (can & tune::Spray) { t.count = static_cast<int>(std::lround(T[tune::Count])); t.dot = T[tune::Dot]; }
    const bool tips = T.on(tune::Tapered);
    t.taper = !tips || (T[tune::In] >= 1.f && T[tune::Out] >= 1.f) ? 0.f : t.taper > 0.f ? t.taper : 3.f;
    t.fade = !tips || (T[tune::InAlpha] >= 1.f && T[tune::OutAlpha] >= 1.f) ? 0.f : t.fade > 0.f ? t.fade : 3.f;
    t.thinIn = T[tune::In]; t.thinOut = T[tune::Out]; t.paleIn = T[tune::InAlpha]; t.paleOut = T[tune::OutAlpha];
    t.longIn = T[tune::InLength]; t.longOut = T[tune::OutLength];
    return true;
}

}  // namespace studio::brushspec

