// As linhas, os pontos e as faces acesas que se veem por cima de uma cena 3D: a grelha do chão, as arestas do que se modela, as pegas. Só o que há para
// pintar; quem pinta é a GPU (studio_glwire.hpp) ou, sem ela, o ecrã de modelar.
#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <vector>

#include "studio_scenery.hpp"
#include "studio_world.hpp"

namespace studio::wire {

using world::Vec;
/** De [a] a [b], com [wide] píxeis; se forem o mesmo ponto é uma bola. [color]: 0xAARRGGBB. */
struct Line { Vec a, b; uint32_t color = 0; float wide = 1.f; };
struct Tri { std::array<Vec, 3> at; uint32_t color = 0; };
struct Marks {
    std::vector<Line> lines;
    std::vector<Tri> fills;
    void line(Vec a, Vec b, uint32_t c, float w) { lines.push_back({a, b, c, w}); }
    void dot(Vec a, uint32_t c, float w) { lines.push_back({a, a, c, w}); }
};
/** Quanto se vê da grelha a [far] do meio dela. É a mesma conta da placa gráfica. */
inline float fade(float far, float reach) { const float k = far < reach ? 1.f - far / reach : 0.f; return k * k; }
/** Tudo o que se vê. [serial] muda quando alguma coisa muda. */
struct Sight {
    std::shared_ptr<const scenery::Ready> is;
    scenery::Shot shot;
    scenery::View view;
    float near = 0.05f, far = 100.f;
    std::shared_ptr<const Marks> ground, body, tool;  // o chão; a peça, tapada pelo que está à frente; as pegas, sempre à vista
    Vec hub; float reach = 0.f;                        // a grelha perde-se à volta de [hub], e a [reach] já não se vê
    float veil = 0.f;                                  // quanto se vê, das linhas da peça, o que está tapado
    const scenery::Live* clay = nullptr;               // a peça que se está a esculpir, no lugar do nó [seat]
    int seat = -1;
    uint64_t serial = 0;
};

}  // namespace studio::wire
