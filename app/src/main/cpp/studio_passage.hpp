// A passagem de um sítio da app para outro: de setor em setor, da lista para um projeto e de volta. Aqui está só o tempo e a forma; quem pinta é studio_glpassage.hpp.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace studio::passage {

struct Rect { float x = 0, y = 0, w = 0, h = 0; };

/**
 * Iris: entre setores, um obturador ao contrário: nasce um ponto ao meio, gira e abre, e a página nova está lá dentro. Grow: o cartão em que se tocou cresce até encher o ecrã.
 * Shrink: o ecrã volta para o cartão dele. Melt: o resto, um ecrã por cima do outro.
 */
enum class Kind { None, Iris, Grow, Shrink, Melt };

/** Onde se está: a lista (com o setor), a cena 3D, a folha de desenho ou o Studio. */
struct Place {
    enum Where { Home, Bench, Sheet, Film } where = Home;
    int sector = 0, page = 0;
    bool operator==(const Place& o) const { return where == o.where && sector == o.sector && page == o.page; }
    bool operator!=(const Place& o) const { return !(*this == o); }
};
inline Kind between(const Place& a, const Place& b) {
    if (a == b) return Kind::None;
    if (a.where == Place::Home && b.where == Place::Home) return a.sector != b.sector ? Kind::Iris : Kind::Melt;
    if (a.where == Place::Home) return Kind::Grow;
    return b.where == Place::Home ? Kind::Shrink : Kind::Melt;
}

constexpr float lasts(Kind k) { return k == Kind::Iris ? 700.f : k == Kind::Grow ? 460.f : k == Kind::Shrink ? 420.f : k == Kind::Melt ? 260.f : 0.f; }  // ms

/** Sai depressa e pousa devagar, sem parar de repente. */
inline float land(float t) { t = std::max(0.f, std::min(1.f, t)); const float q = 1.f - t; return 1.f - q * q * q * q; }
/** Começa e acaba devagar. */
inline float glide(float t) { t = std::max(0.f, std::min(1.f, t)); return t * t * t * (t * (6.f * t - 15.f) + 10.f); }

class Passage {
public:
    bool on() const { return kind_ != Kind::None; }
    Kind kind() const { return kind_; }
    /** Começa; o tempo só conta a partir do primeiro ecrã mostrado, para um projeto pesado a abrir não comer a animação. */
    void begin(Kind k) { kind_ = k; spent_ = 0; last_ = -1; }
    void end() { kind_ = Kind::None; }
    /** Mais um ecrã. Um engasgo atrasa a passagem, não a faz saltar. */
    void step(int64_t ms) {
        if (!on()) return;
        if (last_ >= 0) spent_ += static_cast<float>(std::max<int64_t>(0, std::min<int64_t>(34, ms - last_)));
        last_ = ms;
        if (spent_ >= lasts(kind_)) end();
    }
    float part() const { return on() ? std::min(1.f, spent_ / lasts(kind_)) : 1.f; }

    /** O retângulo que cresce ou encolhe, entre o cartão [seat] e o ecrã de [w] x [h]. */
    Rect frame(const Rect& seat, float w, float h) const {
        const float k = kind_ == Kind::Shrink ? 1.f - land(part()) : kind_ == Kind::Grow ? land(part()) : 1.f;
        const auto mix = [k](float a, float b) { return a + (b - a) * k; };
        return {mix(seat.x, 0), mix(seat.y, 0), mix(seat.w, w), mix(seat.h, h)};
    }

private:
    Kind kind_ = Kind::None;
    float spent_ = 0;
    int64_t last_ = -1;
};

}  // namespace studio::passage
