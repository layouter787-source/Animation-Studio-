// As passagens de um pedaço para o outro, e as animações com que um pedaço entra, sai e mexe enquanto lá está. Cada uma é só uma conta: para onde o
// quadro vai, quanto se vê dele e que efeitos leva (studio_effects.hpp). Por isso a GPU, a CPU e o vídeo fazem-nas sem saberem que existem.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "studio_effects.hpp"
#include "studio_xform.hpp"

namespace studio::film {

/** Gravam-se por esta ordem: uma nova entra no fim, e o painel é que as arruma por grupos. */
enum Joint : int32_t {
    Straight = 0, Melt, Dark, Flash, Push, Rise, Near,
    Haze, PushRight, Fall, Cover, Uncover, Away, Spin, Whip, WhipUp, Bounce, Jolt,
    WipeRight, WipeLeft, WipeUp, WipeDown, Slant, Circle, Diamond, Clock, Doors, Blinds, Chess, InkSpread, Stripes, Star, Drops, WaveWipe, Burn,
    Glitched, Pixels, Colours, Ripple, Vortex, Leak, Tunnel, Dripping, BadLine, Inverted,
    kJoints
};
enum JointGroup : int { Plain = 0, Going, Showing, Wild, kJointGroups };
constexpr const char* kJointGroupNames[kJointGroups] = {"Simples", "Mover", "Revelar", "Efeito"};
struct JointEntry { const char* name; int group; };
constexpr JointEntry kJointList[kJoints] = {
    {"Corte", Plain}, {"Dissolver", Plain}, {"Escurecer", Plain}, {"Clarão", Plain}, {"Empurrar", Going}, {"Subir", Going}, {"Aproximar", Going},
    {"Desfocar", Plain}, {"Para a direita", Going}, {"Descer", Going}, {"Cobrir", Going}, {"Sair de cima", Going}, {"Afastar", Going}, {"Rodar", Going}, {"Chicote", Going}, {"Chicote ao alto", Going}, {"Ressalto", Going}, {"Abanão", Going},
    {"Cortina", Showing}, {"Cortina à esquerda", Showing}, {"Cortina a subir", Showing}, {"Cortina a descer", Showing}, {"De canto", Showing}, {"Círculo", Showing}, {"Losango", Showing}, {"Relógio", Showing}, {"Portas", Showing}, {"Persianas", Showing}, {"Quadrados", Showing}, {"Tinta", Showing}, {"Riscas", Showing}, {"Estrela", Showing}, {"Bolas", Showing}, {"Onda", Showing}, {"Queimar", Showing},
    {"Glitch", Wild}, {"Píxeis", Wild}, {"Cores separadas", Wild}, {"Ondas", Wild}, {"Remoinho", Wild}, {"Fuga de luz", Wild}, {"Túnel", Wild}, {"Derreter", Wild}, {"Sinal fraco", Wild}, {"Negativo", Wild},
};

/** Um dos dois lados: para onde vai, quanto se vê e que efeitos leva. */
struct Side { Xform by; float fade = 1.f; std::vector<fx::Live> fx; };
struct Cross {
    Side a, b;               // o que sai e o que entra
    bool sum = false;        // somam-se (dissolver, revelar): só depois se põem por cima do resto
    bool under = false;      // o que entra fica por baixo do que sai
    bool showA = true, showB = true;
    float wash = 0.f;        // uma cor por cima de tudo
    uint32_t rgb = 0;
};
namespace pass {
constexpr int kReveal = fx::named("Destapar no filme"), kRevealOwn = fx::named("Destapar"), kBlur = fx::named("Desfocar"), kMotion = fx::named("Movimento"), kZoomBlur = fx::named("Zoom"), kGlitch = fx::named("Glitch"), kPixels = fx::named("Píxeis"),
    kSplit = fx::named("Cores separadas"), kWaves = fx::named("Ondas"), kVortex = fx::named("Remoinho"), kLeak = fx::named("Fuga de luz"), kMelt = fx::named("Derreter"), kBad = fx::named("Sinal fraco"), kNegative = fx::named("Negativo"), kSpinBlur = fx::named("Girar"), kHeat = fx::named("Calor");
static_assert(kReveal >= 0 && kRevealOwn >= 0 && kBlur >= 0 && kMotion >= 0 && kZoomBlur >= 0 && kGlitch >= 0 && kPixels >= 0 && kSplit >= 0 && kWaves >= 0 && kVortex >= 0 && kLeak >= 0 && kMelt >= 0 && kBad >= 0 && kNegative >= 0 && kSpinBlur >= 0 && kHeat >= 0);
inline float ease(float u) { u = std::max(0.f, std::min(1.f, u)); return u * u * (3.f - 2.f * u); }
/** Passa do sítio e volta. */
inline float spring(float u) { if (u <= 0.f) return 0.f; if (u >= 1.f) return 1.f; return 1.f - std::exp(-6.5f * u) * std::cos(11.f * u) * (1.f - u * u * u); }
/** Cai e salta, cada vez menos. */
inline float bounce(float u) {
    if (u >= 1.f) return 1.f;
    const float n = 7.5625f, d = 2.75f;
    if (u < 1.f / d) return n * u * u;
    if (u < 2.f / d) { u -= 1.5f / d; return n * u * u + 0.75f; }
    if (u < 2.5f / d) { u -= 2.25f / d; return n * u * u + 0.9375f; }
    u -= 2.625f / d;
    return n * u * u + 0.984375f;
}
inline void add(Side& s, int kind, float force, float size = 0.5f, float time = 0.f) { if (force > 0.f) { fx::Live l; l.kind = kind; l.force = std::min(1.f, force); l.size = size; l.time = time; s.fx.push_back(l); } }
}  // namespace pass

/** A passagem [joint] à altura [u] (0 a 1), num filme de w x h; [seconds]: há quanto tempo começou. */
inline Cross crossAt(int32_t joint, float u, float seconds, float w, float h) {
    using namespace pass;
    Cross c;
    const float v = ease(u), cx = w * 0.5f, cy = h * 0.5f, up = 1.f - std::fabs(2.f * u - 1.f);  // [up]: sobe até ao corte e volta a descer
    const auto cut = [&] { c.showA = u < 0.5f; c.showB = !c.showA; };
    const auto slide = [&](float x, float y, float k) { c.a.by = Xform::shift(-x * k * w, -y * k * h); c.b.by = Xform::shift(x * (1.f - k) * w, y * (1.f - k) * h); };
    const auto both = [&](int kind, float force, float size) { add(c.a, kind, force, size, seconds); add(c.b, kind, force, size, seconds); };
    const auto show = [&](int shape) { c.sum = true; fx::Live l; l.kind = kReveal; l.force = v; l.time = static_cast<float>(shape); c.b.fx.push_back(l); l.size = 1.f; c.a.fx.push_back(l); };
    switch (joint) {
        case Dark: case Flash: cut(); c.wash = up; c.rgb = joint == Dark ? 0x000000u : 0xFFFFFFu; break;
        case Push: slide(1.f, 0.f, v); break;
        case PushRight: slide(-1.f, 0.f, v); break;
        case Rise: slide(0.f, 1.f, v); break;
        case Fall: slide(0.f, -1.f, v); break;
        case Bounce: slide(0.f, -1.f, bounce(u)); break;
        case Cover: c.b.by = Xform::shift((1.f - v) * w, 0.f); break;
        case Uncover: c.a.by = Xform::shift(-v * w, 0.f); c.under = true; break;
        case Near: c.sum = true; c.a.by = Xform::around(cx, cy, 1.f + 0.6f * v, 0.f); c.a.fade = 1.f - v; c.b.by = Xform::around(cx, cy, 0.7f + 0.3f * v, 0.f); c.b.fade = v; break;
        case Away: c.sum = true; c.a.by = Xform::around(cx, cy, 1.f - 0.35f * v, 0.f); c.a.fade = 1.f - v; c.b.by = Xform::around(cx, cy, 1.5f - 0.5f * v, 0.f); c.b.fade = v; break;
        case Spin: {
            c.sum = true;
            c.a.by = Xform::around(cx, cy, 1.f + 1.4f * v, 1.7f * v); c.a.fade = 1.f - v; c.b.by = Xform::around(cx, cy, 2.4f - 1.4f * v, -1.7f * (1.f - v)); c.b.fade = v;
            both(kSpinBlur, 0.45f * up, 0.5f);
            break;
        }
        case Whip: slide(1.f, 0.f, ease(v)); both(kMotion, up * up, 0.f); break;
        case WhipUp: slide(0.f, 1.f, ease(v)); both(kMotion, up * up, 0.25f); break;
        case Jolt: {
            cut();
            const float k = up * up, x = std::sin(seconds * 71.f) * 0.09f * k * w, y = std::cos(seconds * 53.f) * 0.09f * k * h;
            c.a.by = c.b.by = Xform::shift(x, y).after(Xform::around(cx, cy, 1.f + 0.3f * k, 0.12f * k * std::sin(seconds * 47.f)));
            both(kMotion, 0.5f * k, 0.1f);
            break;
        }
        case Haze: c.sum = true; c.a.fade = 1.f - v; c.b.fade = v; both(kBlur, up, 0.5f); break;
        case Glitched: cut(); both(kGlitch, 0.35f + 0.65f * up, 0.5f); both(kSplit, 0.5f * up, 0.f); break;
        case Pixels: c.sum = true; c.a.fade = 1.f - v; c.b.fade = v; both(kPixels, up, 0.5f); break;
        case Colours: c.sum = true; c.a.fade = 1.f - v; c.b.fade = v; both(kSplit, up, 0.f); break;
        case Ripple: c.sum = true; c.a.fade = 1.f - v; c.b.fade = v; both(kWaves, up, 0.5f); break;
        case Vortex: c.sum = true; c.a.fade = 1.f - v; c.b.fade = v; both(kVortex, up, 1.f); break;
        case Leak: c.sum = true; c.a.fade = 1.f - v; c.b.fade = v; both(kLeak, up, 0.5f); c.wash = 0.75f * up * up * up; c.rgb = 0xFFE0A8u; break;
        case Tunnel: c.sum = true; c.a.by = Xform::around(cx, cy, 1.f + 2.2f * v * v, 0.f); c.a.fade = 1.f - v; c.b.by = Xform::around(cx, cy, 1.f - 0.45f * (1.f - v), 0.f); c.b.fade = v; both(kZoomBlur, up, 0.5f); break;
        case Dripping: c.sum = true; c.a.fade = 1.f - ease((u - 0.4f) / 0.6f); c.b.fade = 1.f - c.a.fade; add(c.a, kMelt, v, 0.5f, 1.f + seconds); break;
        case BadLine: cut(); both(kBad, 0.2f + 0.8f * up, 0.5f); break;
        case Inverted: cut(); both(kNegative, up > 0.35f ? 1.f : 0.f, 0.5f); break;
        case WipeRight: show(0); break;
        case WipeLeft: show(1); break;
        case WipeUp: show(2); break;
        case WipeDown: show(3); break;
        case Slant: show(4); break;
        case Circle: show(5); break;
        case Diamond: show(6); break;
        case Clock: show(7); break;
        case Doors: show(8); break;
        case Blinds: show(9); break;
        case Chess: show(10); break;
        case InkSpread: show(11); break;
        case Stripes: show(12); break;
        case Star: show(13); break;
        case Drops: show(14); break;
        case WaveWipe: show(15); break;
        case Burn: show(16); break;
        default: c.sum = true; c.a.fade = 1.f - u; c.b.fade = u;
    }
    return c;
}

// ---------- animações de um pedaço ----------
/** Entrar e sair usam a mesma lista; a sair, anda ao contrário. Também se gravam por ordem. */
enum Come : int32_t { NoCome = 0, Fade, Grow, Pop, Shrink, FromLeft, FromRight, FromUp, FromDown, Drop, Roll, Blurry, Flicker, Pixely, Curtain, Rounded, Watch, Inky, Slats, Chop, WhipIn, SplitIn, Wavy, Twirl, kComes };
constexpr const char* kComeNames[kComes] = {"Nenhuma", "Aparecer", "Crescer", "Mola", "Encolher", "Da esquerda", "Da direita", "De cima", "De baixo", "Cair e saltar", "Rodar", "Desfocar", "Glitch", "Píxeis", "Cortina", "Círculo", "Relógio", "Tinta", "Persianas", "Quadrados", "Chicote", "Cores separadas", "Ondas", "Remoinho"};
/** Enquanto lá está, sem parar. */
enum Loop : int32_t { NoLoop = 0, Float, Breathe, Rock, Turning, Jitter, Jump, Pendulum, Blink, ZoomIn, ZoomOut, Drift, Beating, Waving, Hot, kLoops };
constexpr const char* kLoopNames[kLoops] = {"Nenhuma", "Flutuar", "Respirar", "Baloiçar", "Girar", "Nervoso", "Saltitar", "Pêndulo", "Piscar", "Aproximar devagar", "Afastar devagar", "Passear", "Coração a bater", "Ondular", "Calor"};
constexpr int64_t kShortCome = 4800, kUsualCome = 28800, kLongCome = 144000;  // em amostras de som: 0,1 s, 0,6 s e 3 s

struct Lively {
    int32_t come = NoCome, go = NoCome, loop = NoLoop, pace = 50, reach = 50;  // [pace], [reach]: a rapidez e o tamanho do que não para
    int64_t comeFor = kUsualCome, goFor = kUsualCome;
    bool still() const { return come == NoCome && go == NoCome && loop == NoLoop; }
    bool operator==(const Lively& o) const { return come == o.come && go == o.go && loop == o.loop && pace == o.pace && reach == o.reach && comeFor == o.comeFor && goFor == o.goFor; }
    bool operator!=(const Lively& o) const { return !(*this == o); }
};
inline Lively tidy(Lively l) {
    const auto in = [](int32_t v, int32_t most) { return v < 0 || v >= most ? 0 : v; };
    l.come = in(l.come, kComes); l.go = in(l.go, kComes); l.loop = in(l.loop, kLoops);
    l.pace = std::max(0, std::min(100, l.pace)); l.reach = std::max(0, std::min(100, l.reach));
    for (int64_t* t : {&l.comeFor, &l.goFor}) *t = std::max(kShortCome, std::min(kLongCome, *t));
    return l;
}
/** Uma entrada à altura [u] (0 fora, 1 no sítio): junta-se a [s]. (cx, cy): o meio do pedaço no filme. */
inline void comeAt(int32_t kind, float u, float seconds, float cx, float cy, float w, float h, Side& s) {
    using namespace pass;
    if (kind == NoCome || u >= 1.f) return;
    const float v = ease(u), out = 1.f - v;
    const auto by = [&](const Xform& x) { s.by = x.after(s.by); };
    const auto show = [&](int shape) { fx::Live l; l.kind = kRevealOwn; l.force = v; l.time = static_cast<float>(shape); s.fx.push_back(l); };
    const auto quick = [&](float by_) { s.fade *= std::min(1.f, u * by_); };
    switch (kind) {
        case Fade: s.fade *= v; break;
        case Grow: by(Xform::around(cx, cy, std::max(0.01f, v), 0.f)); quick(4.f); break;
        case Pop: by(Xform::around(cx, cy, std::max(0.01f, spring(u)), 0.f)); quick(8.f); break;
        case Shrink: by(Xform::around(cx, cy, 1.f + 1.6f * out, 0.f)); s.fade *= v; break;
        case FromLeft: by(Xform::shift(-out * (cx + w * 0.5f), 0.f)); break;
        case FromRight: by(Xform::shift(out * (w * 1.5f - cx), 0.f)); break;
        case FromUp: by(Xform::shift(0.f, -out * (cy + h * 0.5f))); break;
        case FromDown: by(Xform::shift(0.f, out * (h * 1.5f - cy))); break;
        case Drop: by(Xform::shift(0.f, -(1.f - bounce(u)) * (cy + h * 0.5f))); break;
        case Roll: by(Xform::around(cx, cy, std::max(0.01f, v), -3.1416f * out)); quick(4.f); break;
        case Blurry: s.fade *= v; add(s, kBlur, out, 0.5f); break;
        case Flicker: quick(6.f); add(s, kGlitch, out, 0.5f, seconds); add(s, kSplit, out * 0.6f, 0.f); break;
        case Pixely: s.fade *= std::min(1.f, u * 3.f); add(s, kPixels, out, 0.5f); break;
        case Curtain: show(0); break;
        case Rounded: show(5); break;
        case Watch: show(7); break;
        case Inky: show(11); break;
        case Slats: show(9); break;
        case Chop: show(10); break;
        case WhipIn: by(Xform::shift(-out * (cx + w * 0.5f), 0.f)); add(s, kMotion, out, 0.f); break;
        case SplitIn: s.fade *= v; add(s, kSplit, out, 0.f); break;
        case Wavy: s.fade *= v; add(s, kWaves, out, 0.5f, seconds); break;
        case Twirl: s.fade *= v; add(s, kVortex, out, 1.f); break;
        default: break;
    }
}
/** O que não para, aos [seconds] segundos do pedaço, que vai a [u] do seu tempo. */
inline void loopAt(const Lively& l, float u, double seconds, float cx, float cy, float w, float h, Side& s) {
    using namespace pass;
    if (l.loop == NoLoop) return;
    const float k = static_cast<float>(l.reach) / 50.f, side = std::min(w, h);
    const double t = seconds * std::exp2((l.pace - 50) / 25.);
    const auto wave = [&](double each) { return static_cast<float>(std::sin(t * 6.283185307179586 / each)); };
    const auto by = [&](const Xform& x) { s.by = x.after(s.by); };
    const float f = static_cast<float>(std::fmod(t, 900.));
    switch (l.loop) {
        case Float: by(Xform::shift(0.f, wave(2.4) * 0.03f * k * side)); break;
        case Breathe: by(Xform::around(cx, cy, 1.f + 0.05f * k * (0.5f + 0.5f * wave(2.4)), 0.f)); break;
        case Rock: by(Xform::around(cx, cy, 1.f, wave(1.6) * 0.09f * k)); break;
        case Turning: by(Xform::around(cx, cy, 1.f, static_cast<float>(std::fmod(t * 1.5707963, 6.283185307179586)))); break;
        case Jitter: {
            const int32_t n = static_cast<int32_t>(std::fmod(t * 12., 100000.));
            by(Xform::shift(grade::noise(n, 0, 1u) * 0.03f * k * side, grade::noise(n, 0, 2u) * 0.03f * k * side).after(Xform::around(cx, cy, 1.f, grade::noise(n, 0, 3u) * 0.06f * k)));
            break;
        }
        case Jump: { const float q = static_cast<float>(std::fmod(t * 1.4, 1.)); by(Xform::shift(0.f, -4.f * q * (1.f - q) * 0.1f * k * side)); break; }
        case Pendulum: by(Xform::around(cx, cy - side * 0.5f, 1.f, wave(2.) * 0.16f * k)); break;
        case Blink: s.fade *= 1.f - std::min(1.f, k * 0.5f) * (0.5f + 0.5f * wave(0.9)) * 1.f; break;
        case ZoomIn: by(Xform::around(cx, cy, 1.f + 0.25f * k * u, 0.f)); break;
        case ZoomOut: by(Xform::around(cx, cy, 1.f + 0.25f * k * (1.f - u), 0.f)); break;
        case Drift: by(Xform::around(cx, cy, 1.f + 0.16f * k, 0.f)); by(Xform::shift((0.5f - u) * 0.14f * k * w, 0.f)); break;
        case Beating: { const float q = static_cast<float>(std::fmod(t * 1.1, 1.)); by(Xform::around(cx, cy, 1.f + 0.16f * k * (std::exp(-60.f * (q - 0.1f) * (q - 0.1f)) + 0.65f * std::exp(-60.f * (q - 0.38f) * (q - 0.38f))), 0.f)); break; }
        case Waving: add(s, kWaves, 0.18f * k, 0.5f, f); break;
        case Hot: add(s, kHeat, 0.3f * k, 0.5f, f); break;
        default: break;
    }
}

// ---------- miniaturas ----------
/** Uma imagem opaca de w x h levada por [s], por cima da que lá está. */
inline void lay(std::vector<float>& under, const std::vector<uint8_t>& rgba, int w, int h, const Side& s, bool sum) {
    std::vector<float> from(rgba.size()), px(rgba.size(), 0.f);
    for (size_t i = 0; i < from.size(); ++i) from[i] = static_cast<float>(rgba[i]) / 255.f;
    const fx::sl::Image im{from.data(), w, h};
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        float X, Y;
        s.by.invert(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f, &X, &Y);
        const float in = s.fade * std::max(0.f, std::min(1.f, std::min(X, static_cast<float>(w) - X) + 0.5f)) * std::max(0.f, std::min(1.f, std::min(Y, static_cast<float>(h) - Y) + 0.5f));
        if (in <= 0.f) continue;
        const fx::sl::vec4 c = im.at(X, Y) * in;
        float* q = &px[(static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4];
        q[0] = c.r; q[1] = c.g; q[2] = c.b; q[3] = c.a;
    }
    fx::Where at;
    at.in.piece = s.by; at.fill = true; at.opacity = s.fade;
    at.in.w = at.in.iw = static_cast<float>(w); at.in.h = at.in.ih = static_cast<float>(h);
    fx::apply(s.fx, at, px, 0, 0, w, h);
    for (size_t i = 0; i < px.size(); i += 4) { const float k = sum ? 1.f : 1.f - px[i + 3]; for (size_t c = 0; c < 4; ++c) under[i + c] = under[i + c] * k + px[i + c]; }
}
inline std::vector<uint8_t> opaque(const std::vector<float>& px) {
    std::vector<uint8_t> out(px.size(), 255);
    for (size_t i = 0; i < px.size(); i += 4) for (size_t c = 0; c < 3; ++c) out[i + c] = static_cast<uint8_t>(std::max(0.f, std::min(1.f, px[i + c] + std::max(0.f, 1.f - px[i + 3]) * 0.86f)) * 255.f + 0.5f);
    return out;
}
/** A passagem de [a] para [b] à altura [u]. */
inline std::vector<uint8_t> crossed(int32_t joint, float u, const std::vector<uint8_t>& a, const std::vector<uint8_t>& b, int w, int h) {
    if (joint == Straight) return u < 0.5f ? a : b;
    std::vector<float> px(a.size(), 0.f);
    const Cross c = crossAt(joint, u, u * 0.6f, static_cast<float>(w), static_cast<float>(h));
    if (c.under) { lay(px, b, w, h, c.b, false); lay(px, a, w, h, c.a, false); }
    else { if (c.showA) lay(px, a, w, h, c.a, false); if (c.showB) lay(px, b, w, h, c.b, c.sum && c.showA); }
    if (c.wash > 0.f) for (size_t i = 0; i < px.size(); i += 4) { for (size_t k = 0; k < 3; ++k) px[i + k] = px[i + k] * (1.f - c.wash) + c.wash * static_cast<float>((c.rgb >> (16 - 8 * k)) & 255u) / 255.f; px[i + 3] = px[i + 3] * (1.f - c.wash) + c.wash; }
    return opaque(px);
}
/** Uma animação, à altura [u]: [when] 0 a entrar, 1 a sair, 2 sem parar. */
inline std::vector<uint8_t> enlivened(int when, int32_t kind, float u, const std::vector<uint8_t>& a, int w, int h) {
    static constexpr double kRound[kLoops] = {1., 2.4, 2.4, 1.6, 4., 1., 0.7142857, 2., 0.9, 1., 1., 1., 0.9090909, 1., 1.};  // quanto dura uma volta de cada uma
    std::vector<float> px(a.size(), 0.f);
    Side s;
    const float W = static_cast<float>(w), H = static_cast<float>(h);
    if (when == 2) { Lively l; l.loop = kind; l.reach = 100; loopAt(l, u, u * kRound[kind], W * 0.5f, H * 0.5f, W, H, s); }
    else comeAt(kind, when ? 1.f - u : u, u * 0.6f, W * 0.5f, H * 0.5f, W, H, s);
    if (s.fade > 0.f) lay(px, a, w, h, s, false);
    return opaque(px);
}

}  // namespace studio::film
