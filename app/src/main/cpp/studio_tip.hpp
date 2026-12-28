// A ponta de um pincel, descrita por números (nunca por uma imagem), e os toques que ela deixa ao longo do traço.
//  - Forma: redonda, achatada (elipse) ou de bordo direito (giz, pincel chato), a um ângulo fixo ou a acompanhar a mão.
//  - Densidade: diz-se quão cheio fica o traço por onde a ponta passa; a força de cada toque sai daí, seja qual for o
//    espaçamento e a direção (uma ponta achatada não escurece por andar de lado).
//  - Mão: pontas que afinam ou esbatem, irregularidade, tinta que acaba (cerdas que vão secando uma a uma).
//  - Spray: vários pontos soltos por posição.
// Cada toque são os 5 números de studio_dabs.hpp. O traço só cresce no fim: os toques já dados nunca mudam de sítio.
// Só C++ padrão.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "studio_brush.hpp"
#include "studio_tone.hpp"

namespace studio::tip {

enum Mode : int {
    NONE = 0,    // o pincel não usa isto
    PEN = 1,     // tinta: o contorno da caneta natural (studio_ink.hpp)
    DABS = 2,    // toques calculados
    SHAPES = 3,  // geometria (studio_shapes.hpp)
};

/** Caminhos de luz tirados do traço. */
enum Path : int { LINE = 0, BOLT = 1, FORKED = 2, ARC = 3, GLINT = 4, BILLOW = 5, FLAMES = 6, MOON = 7, SILK = 8 };

struct Tip {
    int mode = NONE;
    float spacing = 0.08f;     // distância entre posições, fração da espessura
    float density = 0.95f;     // cobertura no meio do traço (0..1)
    float round = 1.f;         // espessura da ponta / comprimento (1 = redonda)
    float angle = 0.f;         // graus: inclinação da ponta na folha (ou em relação ao traço, se [follow])
    bool follow = false;       // a ponta vira com o traço
    bool square = false;       // bordo direito
    float scatter = 0.f;       // afastamento da linha, fração da espessura
    int count = 1;             // pontos por posição (spray); formas por posição
    float dot = 1.f;           // tamanho de cada toque, fração da espessura
    float sizeJitter = 0.f, alphaJitter = 0.f;
    float fade = 0.f;          // as pontas esbatem ao longo de [fade] espessuras
    float taper = 0.f;         // as pontas afinam ao longo de [taper] espessuras
    float dry = 0.f;           // 0..1: a tinta acaba pelo caminho
    float bristle = 0.f;       // 0..1: falhas entre as cerdas
    float wet = 0.f;           // 0..1: borda molhada (pigmento que se junta na beira)
    float speed = 0.2f;        // PEN: quanto a velocidade afina o traço
    int shape = 0;             // SHAPES: a forma
    float turn = 0.f;          // SHAPES: rotação livre de cada forma, graus
    float glow = 0.f;          // DABS: luz: miolo aceso com halo; maior = miolo mais largo
    int dye = 0;               // a cor varia dentro do traço: sombra e luz, ou fogo (studio_tone.hpp)
    float relief = 0.f;        // DABS com sombra: quanto cada toque é redondo à luz
    float fleece = 0.f;        // BILLOW: quanto o ruído come a beira (0 = aerógrafo, 1 = farrapos)
    float edge = 0.4f;         // BILLOW: largura da passagem de vazio a cheio (menor = beira mais seca)
    // cada ponta por si: quanto sobra da espessura e da opacidade na extremidade, e o comprimento em vezes o de [taper] e [fade]
    float thinIn = 0.12f, thinOut = 0.12f, paleIn = 0.12f, paleOut = 0.12f, longIn = 1.f, longOut = 1.f;
    int path = 0;              // DABS: os toques seguem outros caminhos em vez da linha (Path)
};

namespace detail {
/** Ruído suave ao longo do traço, 0..1. */
inline float along(uint32_t seed, float x) {
    auto h = [&](int32_t i) {
        uint32_t v = seed * 2654435761u ^ static_cast<uint32_t>(i) * 2246822519u;
        v ^= v >> 15; v *= 0x85EBCA77u; v ^= v >> 13; v *= 0xC2B2AE3Du; v ^= v >> 16;
        return static_cast<float>(v & 0xFFFFFF) / static_cast<float>(0x1000000);
    };
    const float f = std::floor(x);
    const float t = brush::smooth(x - f);
    return h(static_cast<int32_t>(f)) * (1.f - t) + h(static_cast<int32_t>(f) + 1) * t;
}
}  // namespace detail

/** Fio de um raio ou de um brilho: pontos e, em cada um, a espessura (fração da do traço). */
struct Strand {
    std::vector<brush::P2> p;
    std::vector<float> size;
};

namespace detail {
/** Ruído em -1..1 de troços direitos (quebra em bicos, como um raio). */
inline float jag(uint32_t seed, float x) {
    const float f = std::floor(x), a = along(seed, f), b = along(seed, f + 1.f);
    return (a + (b - a) * (x - f)) * 2.f - 1.f;
}
struct Walk {  // o traço por distância percorrida
    std::vector<brush::P2> p;
    std::vector<float> cum;
    explicit Walk(const std::vector<brush::P2>& q, float step) : p(brush::sample(q, step)) {
        cum.assign(p.size(), 0.f);
        for (size_t i = 1; i < p.size(); ++i) cum[i] = cum[i - 1] + std::hypot(p[i].x - p[i - 1].x, p[i].y - p[i - 1].y);
    }
    float total() const { return cum.empty() ? 0.f : cum.back(); }
    void at(float s, brush::P2* q, float* angle) const {
        size_t i = static_cast<size_t>(std::upper_bound(cum.begin(), cum.end(), s) - cum.begin());
        i = std::min(std::max<size_t>(1, i), p.size() - 1);
        const brush::P2 a = p[i - 1], b = p[i];
        const float l = std::max(1e-6f, cum[i] - cum[i - 1]), t = std::min(1.f, std::max(0.f, (s - cum[i - 1]) / l));
        *q = {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t};
        const size_t j0 = i > 4 ? i - 4 : 0, j1 = std::min(p.size() - 1, i + 4);
        *angle = std::atan2(p[j1].y - p[j0].y, p[j1].x - p[j0].x);
    }
};
/** Ramo de um raio: avança aos passos, cada um a menos de 30 graus do rumo, e vai-se apagando. */
inline void fork(std::vector<Strand>* out, brush::P2 o, float heading, float length, float w, float size, uint32_t seed, int depth) {
    Strand b;
    const float step = w * 0.17f;
    const int n = std::max(3, static_cast<int>(length / step));
    b.p.push_back(o); b.size.push_back(size);
    for (int i = 1; i <= n; ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(n), r = along(seed, static_cast<float>(i)) * 2.f - 1.f;
        const float a = heading + (std::fabs(r) < 0.55f ? r : r * 1.35f) * 0.85f, l = step * (0.6f + 0.9f * along(seed + 17u, static_cast<float>(i)));
        o = {o.x + std::cos(a) * l, o.y + std::sin(a) * l};
        b.p.push_back(o); b.size.push_back(size * (1.f - 0.85f * u));
        if (depth > 0 && i > 1 && i + 2 < n && along(seed + 31u, static_cast<float>(i)) < 0.2f)
            fork(out, o, heading + (r > 0.f ? -1.f : 1.f) * (0.45f + 0.35f * along(seed + 5u, static_cast<float>(i))), length * (1.f - u) * 0.75f, w, b.size.back() * 0.6f, seed * 31u + static_cast<uint32_t>(i), depth - 1);
    }
    out->push_back(std::move(b));
}
}  // namespace detail

/**
 * Os fios de luz de um traço. Um raio verdadeiro avança aos saltos: mais de metade dos passos ficam a menos de 30 graus do rumo,
 * os ramos saem para a frente a partir das pontas dos passos e nunca voltam atrás. Tudo depende só da distância ao início:
 * o que já está desenhado não muda enquanto o traço cresce.
 */
inline std::vector<Strand> strands(const std::vector<brush::P2>& points, float w, int path, int32_t seed0) {
    std::vector<Strand> out;
    const uint32_t seed = static_cast<uint32_t>(seed0) * 7u + 3u;
    const detail::Walk L(points, std::max(0.5f, w * 0.05f));
    const float total = L.total();
    if (path == GLINT) {  // estrelas de luz: riscos finos em cruz, uns maiores do que outros
        const float every = w * 1.5f;
        for (int i = 0; static_cast<float>(i) * every <= total + 1e-3f; ++i) {
            brush::P2 q = points[0];
            float a = 0.f;
            if (L.p.size() > 1) L.at(static_cast<float>(i) * every, &q, &a);
            const float k = 0.35f + 0.65f * detail::along(seed, static_cast<float>(i) * 3.f), off = (detail::along(seed, static_cast<float>(i) * 3.f + 1.f) - 0.5f) * w * 0.7f;
            q = {q.x - std::sin(a) * off, q.y + std::cos(a) * off};
            for (int j = 0; j < 4; ++j) {
                const float reach = w * k * (j == 0 ? 0.95f : j == 1 ? 0.6f : 0.28f), t = brush::kPi * (j == 0 ? 0.5f : j == 1 ? 0.f : j == 2 ? 0.25f : 0.75f);
                Strand s;
                for (int m = -12; m <= 12; ++m) {
                    const float u = static_cast<float>(m) / 12.f;
                    s.p.push_back({q.x + std::cos(t) * reach * u, q.y + std::sin(t) * reach * u});
                    s.size.push_back((j < 2 ? 0.2f : 0.13f) * k * std::pow(1.f - std::fabs(u), 1.4f) + 0.004f);
                }
                out.push_back(std::move(s));
            }
        }
        return out;
    }
    if (L.p.size() < 2 || total <= 0.f) return out;
    const int threads = path == ARC ? 3 : 1;
    for (int k = 0; k < threads; ++k) {
        const uint32_t own = seed + static_cast<uint32_t>(k) * 101u;
        const float amp = path == ARC ? 0.3f + 0.12f * static_cast<float>(k) : 0.42f, size = path == ARC ? (k == 0 ? 0.34f : 0.16f) : 0.5f, step = w * 0.12f;
        Strand main;
        const int n = std::max(1, static_cast<int>(std::ceil(total / step)));
        for (int i = 0; i <= n; ++i) {
            const float s = std::min(total, static_cast<float>(i) * step);
            brush::P2 q; float a;
            L.at(s, &q, &a);
            const float in = std::min(1.f, s / (w * 0.8f)), end = path == ARC ? std::min(1.f, (total - s) / (w * 0.8f)) : 1.f;  // o arco prende-se nas duas pontas
            const float off = w * amp * in * end * (0.62f * detail::jag(own, s / (w * 1.35f)) + 0.4f * detail::jag(own + 7u, s / (w * 0.5f)) + 0.2f * detail::jag(own + 13u, s / (w * 0.19f)));
            const brush::P2 at{q.x - std::sin(a) * off, q.y + std::cos(a) * off};
            const float thin = 0.35f + 0.65f * std::min(1.f, (total - s) / (w * 2.5f));
            main.p.push_back(at);
            main.size.push_back(size * thin * (0.82f + 0.36f * detail::along(own + 3u, s / (w * 0.7f))));
            if (path == ARC || i < 3 || i % 3) continue;
            const float r = detail::along(own + 23u, static_cast<float>(i));
            if (r > (path == FORKED ? 0.42f : 0.3f)) continue;
            const float side = detail::along(own + 29u, static_cast<float>(i)) < 0.5f ? 1.f : -1.f, open = 0.4f + 0.45f * detail::along(own + 37u, static_cast<float>(i));
            const float length = w * (0.7f + (path == FORKED ? 3.2f : 1.9f) * detail::along(own + 41u, static_cast<float>(i)));
            detail::fork(&out, at, a + side * open, length, w, main.size.back() * (0.38f + 0.2f * r), own * 13u + static_cast<uint32_t>(i), path == FORKED ? 2 : 1);
        }
        out.push_back(std::move(main));
    }
    return out;
}

/** Comprimento da ponta (eixo maior [size]) medido na direção do traço, que faz [phi] radianos com o eixo maior. */
inline float chord(const Tip& T, float size, float phi) {
    const float a = std::fabs(std::cos(phi)), b = std::fabs(std::sin(phi)), r = std::max(0.02f, T.round);
    if (T.square) return size * std::min(a > 1e-4f ? 1.f / a : 1e4f, b > 1e-4f ? r / b : 1e4f);
    return size * r / std::sqrt(r * r * a * a + b * b);
}

/** Os toques do traço [points] com a espessura [width]. */
/** Os caminhos com física própria: calculam-se na folha, onde se sabe para que lado é cima. */
inline bool physical(const Tip& T) { return T.path >= BILLOW; }

/** BILLOW: quanto a luz cai de cima para baixo, por espessura do traço. É contínua: dois toques sobrepostos concordam. */
constexpr float kFall = 0.25f;

namespace detail {
/** Ruído suave no plano, 0..1. */
inline float field(uint32_t seed, float x, float y) {
    const float f = std::floor(y), t = brush::smooth(y - f);
    const uint32_t a = seed + static_cast<uint32_t>(static_cast<int32_t>(f)) * 7919u;
    return along(a, x) * (1.f - t) + along(a + 7919u, x) * t;
}
/** Números de uma posição do traço: só dependem da posição, por isso o que já está desenhado não muda quando o traço cresce. */
struct Dice {
    uint32_t seed;
    int n = 0;
    float operator()() { return along(seed, static_cast<float>(n++)); }
};

/**
 * Nuvem: aqui sai só a densidade, macia como a de um aerógrafo. É um corpo que incha e desincha, com a base à mesma altura (o que
 * cresce, cresce para cima), e volumes largos à volta. A beira em farrapos vem depois, do ruído que come a densidade
 * (dabs::detail::fleece), como o papel faz ao pastel. O tom de cada toque é a luz naquele sítio: mais em cima, menos em baixo.
 */
inline void billow(std::vector<float>* out, const Walk& L, float w, const Tip& T, uint32_t seed) {
    const float step = std::max(0.5f, w * std::max(0.03f, T.spacing)), total = L.total();
    const float full = std::min(0.997f, std::max(0.f, T.density));
    for (int i = 0; static_cast<float>(i) * step <= total + 1e-3f; ++i) {
        const float s = static_cast<float>(i) * step;
        if (brush::count(*out) + 40 >= brush::kMaxStamps) return;
        brush::P2 q; float dir = 0.f;
        L.at(s, &q, &dir);
        Dice d{seed * 31u + static_cast<uint32_t>(i) * 2654435761u};
        const float swell = brush::smooth(0.55f * along(seed + 5u, s / w * 1.2f) + 0.45f * along(seed + 6u, s / w * 2.9f));
        const float R = w * 0.5f * (0.55f + 0.6f * swell);
        const brush::P2 o{q.x, q.y + w * 0.22f - R * 0.62f};
        auto puff = [&](float x, float y, float size, float a) {
            const brush::P2 p{o.x + x, o.y + y};
            brush::put(*out, p.x, p.y, size, tone::kBase + 0.02f + kFall * std::min(0.12f, (q.y - p.y) / w), full * a);
        };
        puff(0.f, 0.f, R * 1.9f, 1.f);
        for (int k = 0; k < std::max(1, T.count); ++k) {
            const float a = d() * 2.f * brush::kPi, size = R * (0.5f + 0.7f * d()) * T.dot, far = R * (0.95f - 0.2f * d()) - size * 0.35f;
            puff(std::cos(a) * far, std::sin(a) * far * (std::sin(a) > 0.f ? 0.75f : 1.f), size, 1.f - T.alphaJitter * d());
        }
    }
}

/**
 * Fogo: o gás nasce no traço e sobe, levado pelo mesmo vento que os vizinhos (por isso se junta em línguas, que se inclinam para a
 * mais alta). Ao subir arrefece: cada fio afina e perde densidade; alguns soltam uma fagulha. A cor sai da densidade (tone::burn).
 */
inline void flames(std::vector<float>* out, const Walk& L, float w, const Tip& T, uint32_t seed) {
    const float step = std::max(0.5f, w * std::max(0.02f, T.spacing)), total = L.total();
    auto height = [&](float s) { const float n = 0.65f * along(seed + 3u, s / w * 1.7f) + 0.35f * along(seed + 9u, s / w * 4.1f); return 0.42f + 2.4f * n * n * n; };
    for (int i = 0; static_cast<float>(i) * step <= total + 1e-3f; ++i) {
        const float s = static_cast<float>(i) * step;
        if (brush::count(*out) + 28 >= brush::kMaxStamps) return;
        brush::P2 q; float dir = 0.f;
        L.at(s, &q, &dir);
        Dice d{seed * 131u + static_cast<uint32_t>(i) * 2654435761u};
        const float H = w * T.dot * height(s) * (0.7f + 0.5f * d());
        const float lean = (height(s + 0.12f * w) - height(s - 0.12f * w)) * 0.4f * std::cos(dir);
        const float x0 = (d() - 0.5f) * 0.3f * w, y0 = (d() - 0.4f) * 0.3f * w, thick = w * (0.2f + 0.22f * d());
        const int n = std::min(26, std::max(8, static_cast<int>(H / (0.07f * w))));
        float px = q.x + x0, py = q.y + y0;
        const float each = H / (static_cast<float>(n) * 0.07f * w);  // quanto do fio cabe a cada toque: fios curtos não ficam mais densos
        for (int k = 0; k < n; ++k) {
            const float u = static_cast<float>(k) / static_cast<float>(n - 1), cool = std::pow(1.f - u, 0.8f);
            const float wind = (field(seed + 77u, q.x / w * 1.3f, (py - q.y) / w * 2.6f) - 0.5f) * 1.5f + (field(seed + 91u, q.x / w * 4.f, (py - q.y) / w * 6.f) - 0.5f) * T.scatter;
            const float vx = (lean * 2.f * u * (1.f - u) + wind * u) * H / static_cast<float>(n), vy = -H / static_cast<float>(n);
            px += vx; py += vy;
            const float size = std::max(0.6f, thick * (0.12f + 0.88f * cool) / std::sqrt(std::max(0.2f, T.round)));
            brush::put(*out, px, py, size, std::atan2(vy, vx) - brush::kPi * 0.5f, 1.f - std::pow(1.f - T.density * (0.25f + 0.75f * cool), each));
        }
        if (d() < T.sizeJitter * 0.22f) {
            const float up = d();
            brush::put(*out, px + (d() - 0.5f) * 0.4f * w, py - up * 0.45f * w, w * (0.045f + 0.07f * d()), (d() - 0.5f) * 0.9f, std::min(0.95f, T.density * 2.6f));
        }
    }
}
/** Lua: uma por sítio, sempre direita na folha. */
inline void moons(std::vector<float>* out, const Walk& L, float w, const Tip& T) {
    const float step = w * std::max(0.5f, T.spacing), total = L.total();
    for (int i = 0; static_cast<float>(i) * step <= total && i < 400; ++i) {
        brush::P2 q; float dir = 0.f;
        L.at(static_cast<float>(i) * step, &q, &dir);
        brush::put(*out, q.x, q.y, w, 0.f, 1.f);
    }
}

/**
 * Névoa em fios: uma folha fina de fumo, cortada por uma linha que a mão arrasta. Cada toque é essa linha, com os fios marcados; ela
 * roda e respira devagar com o ar. Onde a folha fica de lado para quem vê, os fios juntam-se e brilham: é a mesma quantidade de fumo
 * em menos espaço. Nasce do nada e desfaz-se no fim.
 */
inline void silk(std::vector<float>* out, const Walk& L, float w, const Tip& T, uint32_t seed) {
    const float total = L.total(), thin = 0.5f * w * std::max(0.02f, T.round), most = static_cast<float>(brush::kMaxStamps / 2 - 4);
    float step = std::max(0.2f, thin * 0.4f);
    while (total / step > most) step *= 1.25f;  // aos saltos, para os toques já dados não mudarem a cada ponto
    const float one = 1.f - std::pow(1.f - std::min(0.99f, std::max(0.f, T.density)), step / std::max(0.01f, thin));
    const float base = -T.angle * brush::kPi / 180.f, ax = std::cos(base), ay = std::sin(base);
    for (int i = 0; static_cast<float>(i) * step <= total + 1e-3f; ++i) {
        const float s = static_cast<float>(i) * step, at = s / w;
        brush::P2 q; float dir = 0.f;
        L.at(s, &q, &dir);
        const float ends = total < 0.3f * w ? 0.6f : brush::smooth(std::min(s, total - s) / std::max(1e-3f, std::min(T.fade * total, 3.f * w)));
        for (uint32_t k = 0; k < 2; ++k) {  // duas folhas, cada uma com o seu ar: os fios cruzam-se
            const uint32_t own = seed + k * 101u;
            const float turn = (along(own + 3u, at * 0.5f) - 0.5f) * 2.f * T.scatter, breath = 0.6f + 0.4f * along(own + 8u, at * 0.6f);
            const float sway = (along(own + 13u, at * 0.7f) - 0.5f) * 0.45f * w * ends;
            brush::put(*out, q.x + ax * sway, q.y + ay * sway, w * breath * (0.35f + 0.65f * ends) * (k ? 0.8f : 1.f), base + turn + (k ? brush::kPi * 0.5f : -brush::kPi * 0.5f), one * ends * (k ? 0.7f : 1.f));
        }
    }
}
}  // namespace detail

inline std::vector<float> dabs(const std::vector<brush::P2>& points, float width, const Tip& T, int32_t seed) {
    std::vector<float> out;
    if (points.empty() || width <= 0.f) return out;
    if (physical(T)) {
        std::vector<brush::P2> p = points;
        if (p.size() < 2) p.push_back({p[0].x + 0.01f, p[0].y});
        const detail::Walk L(p, std::max(0.5f, width * 0.05f));
        if (L.p.size() < 2) return out;
        if (T.path == BILLOW) detail::billow(&out, L, width, T, static_cast<uint32_t>(seed));
        else if (T.path == MOON) detail::moons(&out, L, width, T);
        else if (T.path == SILK) detail::silk(&out, L, width, T, static_cast<uint32_t>(seed));
        else detail::flames(&out, L, width, T, static_cast<uint32_t>(seed));
        return out;
    }
    if (T.path != LINE) {
        const float full = std::min(0.997f, std::max(0.f, T.density)), gap = std::max(0.02f, T.spacing);
        const float alpha = 1.f - std::pow(1.f - full, gap);
        for (const Strand& s : strands(points, width, T.path, seed)) {
            float next = 0.f;
            for (size_t i = 1; i < s.p.size(); ++i) {
                const brush::P2 a = s.p[i - 1], b = s.p[i];
                const float l = std::hypot(b.x - a.x, b.y - a.y);
                while (next <= l) {
                    const float t = l > 0.f ? next / l : 0.f, size = std::max(0.6f, width * (s.size[i - 1] + (s.size[i] - s.size[i - 1]) * t));
                    if (brush::count(out) >= brush::kMaxStamps) return out;
                    brush::put(out, a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, size, 0.f, alpha);
                    next += std::max(0.3f, size * gap);
                }
                next -= l;
            }
        }
        return out;
    }
    const float step = std::max(0.35f, width * std::max(0.01f, T.spacing));
    const float fixed = -(T.angle + 90.f) * brush::kPi / 180.f;  // o eixo maior é o y do toque; na folha o y cresce para baixo
    const float density = std::min(0.997f, std::max(0.f, T.density));
    const bool spray = T.count > 1 || T.dot < 0.5f, brushy = T.bristle > 0.f;
    brush::JavaRandom rnd(seed);
    float total = 0.f;
    auto emit = [&](float x, float y, float tx, float ty, float s) {
        const float dir = std::atan2(ty, tx), rot = T.follow ? dir + T.angle * brush::kPi / 180.f : fixed;
        float body = 1.f, thin = 1.f;
        if (T.fade > 0.f && total > 0.f) {
            const auto end = [&](float from, float least, float times) {
                return least + (1.f - least) * brush::smooth(from / std::max(1e-3f, std::min(total / 2.2f, width * T.fade * times)));
            };
            body *= std::min(end(s, T.paleIn, T.longIn), end(total - s, T.paleOut, T.longOut));
        }
        if (T.taper > 0.f && total > 0.f) {
            const auto end = [&](float from, float least, float times) {
                const float u = 1.f - std::min(1.f, std::max(0.f, from / std::max(1e-3f, std::min(total / 2.2f, width * T.taper * times))));
                return least + (1.f - least) * std::sqrt(std::max(0.f, 1.f - u * u));
            };
            thin = std::min(end(s, T.thinIn, T.longIn), end(total - s, T.thinOut, T.longOut));
        }
        if (T.dry > 0.f) {
            const float run = brush::smooth(s / (width * 16.f));
            body *= 1.f - T.dry * (0.75f * run + 0.45f * (1.f - run * 0.5f) * detail::along(static_cast<uint32_t>(seed), s / (width * 0.8f)));
        }
        for (int k = 0; k < std::max(1, T.count); ++k) {
            if (brush::count(out) >= brush::kMaxStamps) return;
            const float j0 = rnd.nextFloat(), j1 = rnd.nextFloat(), j2 = rnd.nextFloat(), j3 = rnd.nextFloat();
            float px = x, py = y;
            const float size = std::max(0.5f, width * T.dot * thin * (1.f - T.sizeJitter * j2));
            if (spray) {  // pontos soltos num disco, mais juntos no meio
                const float a = j0 * 2.f * brush::kPi, r = T.scatter * width * 0.5f * thin * std::pow(j1, 0.75f);
                px += std::cos(a) * r; py += std::sin(a) * r;
            } else if (T.scatter > 0.f) {
                const float lat = (j0 - 0.5f) * T.scatter * size, lon = (j1 - 0.5f) * T.scatter * size * 0.5f;
                px += -ty * lat + tx * lon; py += tx * lat + ty * lon;
            }
            const float m = std::max(0.f, body * (1.f - T.alphaJitter * j3));
            float alpha;
            if (spray) alpha = density * m;
            else if (brushy) alpha = m;  // nas cerdas é a carga de tinta; a força vai no fluxo
            else {
                const float n = chord(T, size, dir - rot - brush::kPi * 0.5f) / step;
                alpha = 1.f - std::pow(1.f - density * std::min(1.f, m), 1.f / std::max(1.f, n));
            }
            brush::put(out, px, py, size, rot, alpha);
        }
    };
    const std::vector<brush::P2> s = brush::sample(points, std::max(0.4f, step * 0.5f));
    total = brush::pathLength(s);
    if (s.size() < 2 || total <= 0.f) {
        emit(points[0].x, points[0].y, 1.f, 0.f, 0.f);
        // um toque só tem de ficar tão cheio como um traço
        if (!spray && !brushy) for (size_t i = 4; i < out.size(); i += 5) out[i] = density;
        return out;
    }
    float next = 0.f, travelled = 0.f;
    for (size_t i = 1; i < s.size(); ++i) {
        const brush::P2 a = s[i - 1], b = s[i];
        const float seg = std::hypot(b.x - a.x, b.y - a.y);
        if (seg == 0.f) continue;
        const float tx = (b.x - a.x) / seg, ty = (b.y - a.y) / seg;
        while (next <= travelled + seg) {
            const float d = next - travelled;
            emit(a.x + tx * d, a.y + ty * d, tx, ty, next);
            next += step;
            if (brush::count(out) >= brush::kMaxStamps) return out;
        }
        travelled += seg;
    }
    return out;
}

/** Força de cada toque de cerdas para o traço chegar à densidade pedida. */
inline float bristleFlow(const Tip& T) {
    const float n = (T.follow ? std::max(0.02f, T.round) : 1.f) * T.dot / std::max(0.01f, T.spacing);
    return 1.f - std::pow(1.f - std::min(0.997f, std::max(0.f, T.density)), 1.f / std::max(1.f, n * 0.6f));
}

}  // namespace studio::tip
