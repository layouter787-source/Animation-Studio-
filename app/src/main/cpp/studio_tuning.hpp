// O painel das definições avançadas do pincel: os separadores, os controlos de cada um e a amostra do traço que muda com eles.
// Só mostra o que mexe mesmo no pincel escolhido. Os valores são da interface (que os lê e escreve); aqui está o que há, onde e como se desenha.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "studio_lang.hpp"
#include "studio_font.hpp"
#include "studio_painter.hpp"
#include "studio_tune.hpp"

namespace studio::ui::tuning {

/** Os controlos do separador Traço, que não são do pincel mas da mão; os outros são os de tune::Field. */
enum Own : int { Size = tune::kCount, Opacity, Even, Rope, Mode };
constexpr const char* kOwn[5] = {"Tamanho", "Opacidade", "Suavização", "Corda", "Desenhar"};
constexpr const char* kModes[3] = {"Normal", "Dentro", "Por trás"};

inline const char* nameOf(int code) { return tr(code < tune::kCount ? tune::kFields[code].name : kOwn[code - tune::kCount]); }
inline bool isSwitch(int code) { return code < tune::kCount && tune::kFields[code].unit == tune::Unit::Switch; }

constexpr int kGapCell = -1;  // um lugar vazio
/** Os controlos de um separador num pincel que se deixa afinar em [can]; [every]: também os que agora estão escondidos. */
inline std::vector<int> rows(int tab, int can, const tune::Tune& T, bool eraser, bool every = false) {
    if (tab == tune::Stroke) return eraser ? std::vector<int>{Size, Opacity, Even, Rope} : std::vector<int>{Size, Opacity, Even, Rope, Mode};
    std::vector<int> out;
    for (int i = 0; i < tune::kCount; ++i) {
        const tune::Info& f = tune::kFields[i];
        if (f.tab != tab || !(f.from & can)) continue;
        if (!every && tab == tune::Ends && i != tune::Tapered && !T.on(tune::Tapered)) continue;  // sem pontas não há o que medir nelas
        out.push_back(i);
        if (i == tune::Tapered && !(tune::kFields[tune::Sharp].from & can) && (every || T.on(tune::Tapered))) out.push_back(kGapCell);  // o início à esquerda e o fim à direita
    }
    return out;
}
/** Os separadores que têm alguma coisa. */
inline std::vector<int> tabs(int can, const tune::Tune& T, bool eraser) {
    std::vector<int> out;
    for (int t = 0; t < tune::kTabs; ++t) if (!rows(t, can, T, eraser, true).empty()) out.push_back(t);
    return out;
}

/** O valor por palavras. */
inline std::string wordsOf(int code, float v) {
    char b[24];
    const auto whole = [](float x) { return static_cast<int>(std::lround(x)); };
    if (code == Size) std::snprintf(b, sizeof b, v < 100.f ? "%.1f" : "%.0f", static_cast<double>(v));
    else if (code == Rope) std::snprintf(b, sizeof b, "%d px", whole(v * 40.f));
    else if (code < tune::kCount && tune::kFields[code].unit == tune::Unit::Degrees) std::snprintf(b, sizeof b, "%d°", whole(v));
    else if (code < tune::kCount && tune::kFields[code].unit == tune::Unit::Number) std::snprintf(b, sizeof b, "%d", whole(v));
    else std::snprintf(b, sizeof b, "%d%%", whole(v * 100.f));
    return b;
}

/** As medidas do painel, sempre as mesmas em todos os separadores de um pincel: nada salta ao trocar. */
struct Frame {
    Box all;
    float density = 2.f;
    float dp(float v) const { return v * density; }
    static constexpr float kHead = 42.f, kTabs = 28.f, kRow = 44.f, kGap = 8.f;
    static float tall(int rowsMost) { return kGap + kHead + 4.f + kTabs + 6.f + kRow * static_cast<float>(rowsMost) + 4.f; }

    Box reset() const { return Box{all.x + all.w - dp(kGap + 64), all.y + dp(kGap), dp(64), dp(kHead - 6)}; }
    Box name() const { return Box{all.x + dp(kGap + 4), all.y + dp(kGap), dp(96), dp(kHead - 6)}; }
    Box sample() const { return Box{all.x + dp(kGap + 104), all.y + dp(kGap), all.w - dp(kGap * 3 + 168), dp(kHead - 6)}; }
    Box bar() const { return Box{all.x + dp(kGap), all.y + dp(kGap + kHead), all.w - dp(2 * kGap), dp(kTabs)}; }
    Box tab(int i, int n) const { const Box b = bar(); const float w = b.w / static_cast<float>(n); return Box{b.x + w * static_cast<float>(i), b.y, w, b.h}; }
    Box cell(int i) const {
        const float w = (all.w - dp(4 * kGap)) * 0.5f;
        return Box{all.x + dp(kGap) + static_cast<float>(i % 2) * (w + dp(2 * kGap)), all.y + dp(kGap + kHead + 4 + kTabs + 6) + static_cast<float>(i / 2) * dp(kRow), w, dp(kRow)};
    }
    static Box minus(const Box& c, float d) { return Box{c.x, c.y + 14 * d, 28 * d, 28 * d}; }
    static Box plus(const Box& c, float d) { return Box{c.x + c.w - 28 * d, c.y + 14 * d, 28 * d, 28 * d}; }
    static Box rail(const Box& c, float d) { return Box{c.x + 28 * d, c.y + 14 * d, c.w - 56 * d, 28 * d}; }
    /** Onde começa e acaba o caminho do botão dentro da régua. */
    static float railFrom(const Box& r, float d) { return r.x + 11 * d; }
    static float railTo(const Box& r, float d) { return r.x + r.w - 11 * d; }
    static Box mode(const Box& c, int i, float d) { const float w = c.w / 3.f; return Box{c.x + w * static_cast<float>(i), c.y + 15 * d, w, 26 * d}; }
};

/** Desenha um controlo. [v]: o valor; [u]: o lugar na régua; [press]: que parte está debaixo do dedo (-1 menos, 1 mais, 0 nenhuma). */
inline void drawCell(Painter& g, const font::Font& f, const Box& c, int code, float v, float u, int press, float d) {
    const float note = d * theme::kNote, base = c.y + 11 * d;
    if (isSwitch(code)) {
        const float cy = c.y + 22 * d, x = c.x + c.w - 40 * d;
        g.text(f, nameOf(code), c.x + 2 * d, cy + d * theme::kText * 0.36f, d * theme::kText, theme::kInk);
        g.rrect(Box{x, cy - 10 * d, 38 * d, 20 * d}, 10 * d, v > 0.5f ? theme::kBlue : theme::kOutline);
        g.circle(x + (v > 0.5f ? 28 : 10) * d, cy, 8 * d, theme::kWhite);
        return;
    }
    g.text(f, nameOf(code), c.x + 2 * d, base, note, theme::kAccent);
    if (code == Mode) {
        g.rrect(Box{c.x, c.y + 15 * d, c.w, 26 * d}, d * theme::kKey, theme::kTint);
        for (int i = 0; i < 3; ++i) {
            const Box b = Frame::mode(c, i, d);
            const bool on = i == static_cast<int>(v);
            if (on) g.rrect(b.inset(2 * d), d * (theme::kKey - 1.5f), theme::kAccent);
            g.text(f, tr(kModes[i]), b.x + (b.w - f.width(tr(kModes[i]), note)) * 0.5f, b.y + b.h * 0.5f + note * 0.36f, note, on ? theme::kDark : theme::kInk);
        }
        return;
    }
    const std::string words = wordsOf(code, v);
    g.text(f, words, c.x + c.w - 2 * d - f.width(words, note), base, note, theme::kStrong);
    for (const int side : {-1, 1}) {
        const Box b = side < 0 ? Frame::minus(c, d) : Frame::plus(c, d);
        const float x = b.x + b.w * 0.5f, y = b.y + b.h * 0.5f;
        g.circle(x, y, 10 * d, press == side ? theme::kTintOn : theme::kTint);
        g.line(x - 4 * d, y, x + 4 * d, y, 1.6f * d, theme::kInk);
        if (side > 0) g.line(x, y - 4 * d, x, y + 4 * d, 1.6f * d, theme::kInk);
    }
    const Box r = Frame::rail(c, d);
    const float x0 = Frame::railFrom(r, d), x1 = Frame::railTo(r, d), cy = r.y + r.h * 0.5f, x = x0 + (x1 - x0) * u;
    // a régua de um valor que também vai para menos enche a partir do zero
    const float zero = code < tune::kCount && tune::kFields[code].low < 0.f ? x0 + (x1 - x0) * tune::placeOf(tune::kFields[code], 0.f) : x0;
    g.line(x0, cy, x1, cy, 4 * d, theme::kOutline);
    if (std::fabs(x - zero) > 0.5f) g.line(std::min(x, zero), cy, std::max(x, zero), cy, 4 * d, theme::kBlue);
    g.circle(x, cy, 8 * d, theme::kInk);
}

}  // namespace studio::ui::tuning
