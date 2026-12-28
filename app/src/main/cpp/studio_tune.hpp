// O afinar de um pincel: o que a pessoa muda no comportamento do traço (as pontas, a velocidade, a pressão, a forma do toque, a variação).
// Uma só tabela ([kFields]) diz o que há, entre que valores e em que pincéis; daqui saem o painel, o que se grava e a leitura.
// Um traço sem afinação é o pincel tal como foi feito, e uma afinação toda nos valores de base dá exatamente o mesmo traço.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

#include "studio_brush.hpp"

namespace studio::tune {

/** O número de cada um fica gravado nos projetos: os novos entram sempre no fim. */
enum Field : int {
    Tapered, Sharp, In, Out, InLength, OutLength, InAlpha, OutAlpha,
    FastThin, FastPale, PressWide, PressDark,
    Spacing, Angle, Round, Follow,
    Density, Edge, Paper, Wet, Dry,
    Shake, Scatter, SizeVary, AlphaVary, AngleVary, Count, Dot,
    kCount
};
enum Tab : int { Stroke, Ends, Motion, Shape, Paint, Vary, kTabs };
constexpr const char* kTabNames[kTabs] = {"Traço", "Pontas", "Dinâmica", "Forma", "Tinta", "Variação"};
/** A que pincéis serve: tinta de contorno, toques, penas largas, formas soltas; e os que têm borda ou são de muitos pontos. */
enum For : int { Ink = 1, Touch = 2, Nib = 4, Form = 8, Edged = 16, Spray = 32 };
enum class Unit : int { Switch, Percent, Degrees, Number };

struct Info {
    const char* name;
    Tab tab;
    int from;      // For
    Unit unit;
    float low, high, base;
};
/** Pela ordem de [Field]. O valor de cada pincel tal como foi feito sai de brushspec::natural; [base] é o dos outros. */
constexpr Info kFields[kCount] = {
    {"Pontas afinadas", Ends, Ink | Touch | Nib, Unit::Switch, 0, 1, 1},
    {"Sempre em bico", Ends, Ink, Unit::Switch, 0, 1, 0},
    {"Espessura no início", Ends, Ink | Touch, Unit::Percent, 0, 1, 0},
    {"Espessura no fim", Ends, Ink | Touch, Unit::Percent, 0, 1, 0},
    {"Duração do início", Ends, Ink | Touch, Unit::Percent, 0, 4, 1},
    {"Duração do fim", Ends, Ink | Touch, Unit::Percent, 0, 4, 1},
    {"Opacidade no início", Ends, Touch, Unit::Percent, 0, 1, 1},
    {"Opacidade no fim", Ends, Touch, Unit::Percent, 0, 1, 1},
    {"Velocidade: espessura", Motion, Ink | Touch, Unit::Percent, -1, 1, 0},
    {"Velocidade: opacidade", Motion, Touch, Unit::Percent, -1, 1, 0},
    {"Pressão: espessura", Motion, Ink | Touch, Unit::Percent, 0, 1, 0},
    {"Pressão: opacidade", Motion, Touch, Unit::Percent, 0, 1, 0},
    {"Espaçamento", Shape, Touch | Form, Unit::Percent, 0.01f, 10, 0.08f},
    {"Ângulo", Shape, Touch | Nib | Form, Unit::Degrees, -90, 90, 0},
    {"Achatamento", Shape, Touch | Nib, Unit::Percent, 0, 0.98f, 0},
    {"Seguir o traço", Shape, Touch | Nib | Form, Unit::Switch, 0, 1, 0},
    {"Densidade", Paint, Touch, Unit::Percent, 0.02f, 1, 0.95f},
    {"Dureza da borda", Paint, Edged, Unit::Percent, 0, 1, 1},
    {"Textura do papel", Paint, Ink | Touch, Unit::Percent, 0, 1, 0},
    {"Borda molhada", Paint, Touch, Unit::Percent, 0, 1, 0},
    {"Tinta que acaba", Paint, Touch, Unit::Percent, 0, 1, 0},
    {"Tremor", Vary, Ink, Unit::Percent, 0, 1, 0},
    {"Dispersão", Vary, Touch | Form, Unit::Percent, 0, 8, 0},
    {"Espessura irregular", Vary, Ink | Touch | Form, Unit::Percent, 0, 1, 0},
    {"Opacidade irregular", Vary, Touch, Unit::Percent, 0, 1, 0},
    {"Ângulo irregular", Vary, Touch | Form, Unit::Percent, 0, 1, 0},
    {"Quantidade", Vary, Spray, Unit::Number, 1, 80, 1},
    {"Tamanho dos pontos", Vary, Spray, Unit::Percent, 0.01f, 1, 1},
};

/** Onde o valor está na régua, 0..1. As que vão longe têm mais espaço para os valores pequenos, que são os de todos os dias. */
inline bool curved(const Info& i) { return i.low >= 0.f && i.high > 1.f; }
inline float placeOf(const Info& i, float v) {
    const float u = std::min(1.f, std::max(0.f, (v - i.low) / (i.high - i.low)));
    return curved(i) ? std::sqrt(u) : u;
}
/** O valor desse sítio, em passos certos (1 %, 1 grau, 1 ponto). */
inline float valueAt(const Info& i, float u) {
    u = std::min(1.f, std::max(0.f, u));
    const float v = i.low + (i.high - i.low) * (curved(i) ? u * u : u), grid = i.unit == Unit::Percent ? 100.f : 1.f;
    return std::min(i.high, std::max(i.low, std::round(v * grid) / grid));
}

struct Tune {
    std::array<float, kCount> v{};
    Tune() { for (int i = 0; i < kCount; ++i) v[static_cast<size_t>(i)] = kFields[i].base; }
    float operator[](Field f) const { return v[f]; }
    float& operator[](Field f) { return v[f]; }
    bool on(Field f) const { return v[f] > 0.5f; }
    bool operator==(const Tune& o) const { return v == o.v; }
    bool operator!=(const Tune& o) const { return !(*this == o); }
    /** Um valor lido de um ficheiro: fora dos limites encosta-se, estragado fica o de base. */
    void set(int i, float x) {
        if (i < 0 || i >= kCount || !std::isfinite(x)) return;
        v[static_cast<size_t>(i)] = std::min(kFields[i].high, std::max(kFields[i].low, x));
    }
};
using Ref = std::shared_ptr<const Tune>;

/** Ruído suave e sempre igual ao longo do traço, em -1..1: só depende da distância ao início, por isso não treme enquanto se desenha. */
inline float wave(uint32_t seed, float x) {
    const auto h = [&](int32_t i) {
        uint32_t k = seed * 2654435761u ^ static_cast<uint32_t>(i) * 2246822519u;
        k ^= k >> 15; k *= 0x85EBCA77u; k ^= k >> 13; k *= 0xC2B2AE3Du; k ^= k >> 16;
        return static_cast<float>(k & 0xFFFFFF) / static_cast<float>(0x800000) - 1.f;
    };
    const float f = std::floor(x), t = brush::smooth(x - f);
    return h(static_cast<int32_t>(f)) * (1.f - t) + h(static_cast<int32_t>(f) + 1) * t;
}

/** 0 devagar, 1 depressa (píxeis da folha por ms), como na caneta natural. */
inline float haste(float speed) { return std::sqrt(std::min(1.f, std::max(0.f, (speed - 0.4f) / 1.6f))); }
/** O que sobra quando [amount] (-1..1) tira conforme [x] (0..1); negativo tira ao contrário. */
inline float less(float amount, float x) { return 1.f - std::fabs(amount) * (amount >= 0.f ? x : 1.f - x); }

/** Onde vai cada posição de um traço de toques: a mesma curva e o mesmo passo que os geradores de studio_brush.hpp, com a pressão e a velocidade. */
class Track {
public:
    /** [force], [ms]: por ponto; [unit]: unidades de [pts] por unidade da folha. */
    Track(const std::vector<brush::P2>& pts, const std::vector<float>& force, const std::vector<float>& ms, float step, float unit) {
        const size_t n = pts.size();
        std::vector<float> arc(n, 0.f), pace(n, 0.f);
        for (size_t i = 1; i < n; ++i) arc[i] = arc[i - 1] + std::hypot(pts[i].x - pts[i - 1].x, pts[i].y - pts[i - 1].y);
        for (size_t i = 0, lo = 0, hi = 0; i < n; ++i) {  // numa janela de ~40 ms
            while (lo < i && ms[i] - ms[lo] > 20.f) ++lo;
            hi = std::max(hi, i);
            while (hi + 1 < n && ms[hi + 1] - ms[i] <= 20.f) ++hi;
            // entre dois pontos muito afastados no tempo a janela só tem um: vale o troço que lá chega
            const size_t a = lo == hi && lo > 0 ? lo - 1 : lo, b = lo == hi && lo == 0 && n > 1 ? 1 : hi;
            const float dt = ms[b] - ms[a];
            pace[i] = dt > 1e-3f ? (arc[b] - arc[a]) / dt / std::max(1e-6f, unit) : 0.f;
        }
        at_.push_back({0.f, n ? force[0] : 1.f, n ? pace[0] : 0.f});
        for (size_t i = 0; i + 1 < n; ++i) {
            const float seg = std::hypot(pts[i + 1].x - pts[i].x, pts[i + 1].y - pts[i].y);
            if (seg == 0.f) continue;
            const std::vector<brush::P2> piece = brush::span(pts, i, seg, step);
            brush::P2 was = pts[i];
            for (size_t k = 0; k < piece.size(); ++k) {
                const float u = static_cast<float>(k + 1) / static_cast<float>(piece.size());
                total_ += std::hypot(piece[k].x - was.x, piece[k].y - was.y);
                was = piece[k];
                at_.push_back({total_, force[i] + (force[i + 1] - force[i]) * u, pace[i] + (pace[i + 1] - pace[i]) * u});
            }
        }
    }
    float total() const { return total_; }
    /** A pressão e a velocidade a [s] do início. Pergunta-se por ordem. */
    void read(float s, float* force, float* speed) {
        while (i_ + 2 < at_.size() && at_[i_ + 1].s < s) ++i_;
        const Mark a = at_[i_], b = at_[std::min(i_ + 1, at_.size() - 1)];
        const float u = b.s > a.s ? std::min(1.f, std::max(0.f, (s - a.s) / (b.s - a.s))) : 0.f;
        *force = a.p + (b.p - a.p) * u;
        *speed = a.v + (b.v - a.v) * u;
    }

private:
    struct Mark { float s, p, v; };
    std::vector<Mark> at_;
    float total_ = 0.f;
    size_t i_ = 0;
};

/** Muda os toques [d] (5 valores por toque: x, y, tamanho, rotação, opacidade) com a velocidade e a pressão da mão e o ângulo irregular.
 *  [step]: distância entre posições; [each]: toques por posição; [pile]: os toques somam-se uns por cima dos outros. */
inline void apply(const Tune& T, float step, int each, bool pile, int32_t seed, Track& along, std::vector<float>* d) {
    brush::JavaRandom dice(static_cast<int64_t>(seed) * 31 + 7);
    const size_t n = d->size() / 5;
    for (size_t i = 0; i < n; ++i) {
        float* q = &(*d)[i * 5];
        float force = 1.f, speed = 0.f;
        along.read(std::min(along.total(), static_cast<float>(i / static_cast<size_t>(std::max(1, each))) * step), &force, &speed);
        const float fast = haste(speed), light = 1.f - std::min(1.f, std::max(0.f, force));
        const float dark = less(T[FastPale], fast) * less(T[PressDark], light);
        q[2] = std::max(0.5f, q[2] * less(T[FastThin], fast) * less(T[PressWide], light));
        q[3] += (dice.nextFloat() * 2.f - 1.f) * T[AngleVary] * brush::kPi;
        if (dark >= 1.f) continue;
        if (!pile) { q[4] *= dark; continue; }
        // a opacidade que se pede é a do traço, não a de cada toque: contam-se os que se sobrepõem
        const float over = std::max(1.f, q[2] / std::max(0.01f, step));
        const float full = 1.f - std::pow(1.f - std::min(0.999f, std::max(0.f, q[4])), over);
        q[4] = 1.f - std::pow(1.f - full * std::max(0.f, dark), 1.f / over);
    }
}

}  // namespace studio::tune
