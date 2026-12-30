// As formas do editor de vídeo (quadrado, seta, balão, estrela…), em contornos: ficam nítidas em qualquer tamanho e vestem-se como as letras.
#pragma once
#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <vector>

namespace studio::figure {

enum Kind : int { Square, Soft, Circle, Ring, Frame, Bar, Triangle, Diamond, Hexagon, Star, Heart, Arrow, Curl, Speech, Thought, Burst, Bolt, Cloud, Drop, Tick, Cross, kKinds };
constexpr const char* kNames[kKinds] = {"Quadrado", "Redondo", "Círculo", "Anel", "Moldura", "Barra", "Triângulo", "Losango", "Hexágono", "Estrela", "Coração", "Seta", "Seta curva", "Balão de fala", "Balão de pensar", "Explosão", "Raio", "Nuvem", "Gota", "Certo", "Errado"};

namespace detail {
/** Uma linha fechada, sempre a rodar para o mesmo lado; [hole]: para o outro, e abre um buraco. */
struct Pen {
    std::vector<float>* out;
    float cx, cy, kx, ky;
    void line(std::vector<float> p, bool hole = false) const {
        float turn = 0.f;
        const size_t n = p.size() / 2;
        for (size_t i = 0; i < n; ++i) { const size_t j = (i + 1) % n; turn += p[2 * i] * p[2 * j + 1] - p[2 * j] * p[2 * i + 1]; }
        const bool back = (turn < 0.f) != hole;
        out->push_back(static_cast<float>(n));
        for (size_t i = 0; i < n; ++i) { const size_t k = back ? n - 1 - i : i; out->push_back(cx + p[2 * k] * kx); out->push_back(cy + p[2 * k + 1] * ky); }
    }
    static std::vector<float> oval(float x, float y, float rx, float ry, int n = 72, float from = 0.f) { std::vector<float> p; for (int i = 0; i < n; ++i) { const float a = from + 6.2831853f * static_cast<float>(i) / static_cast<float>(n); p.push_back(x + rx * std::cos(a)); p.push_back(y + ry * std::sin(a)); } return p; }
    /** Os cantos ([rx], [ry]) já contam com o que a forma está esticada: ficam redondos na mesma. */
    static std::vector<float> plate(float x0, float y0, float x1, float y1, float rx, float ry) {
        std::vector<float> p;
        const float at[4][3] = {{x1 - rx, y0 + ry, -1.5707963f}, {x1 - rx, y1 - ry, 0.f}, {x0 + rx, y1 - ry, 1.5707963f}, {x0 + rx, y0 + ry, 3.1415927f}};
        for (const auto& c : at) for (int i = 0; i <= 12; ++i) { const float a = c[2] + 1.5707963f * static_cast<float>(i) / 12.f; p.push_back(c[0] + rx * std::cos(a)); p.push_back(c[1] + ry * std::sin(a)); }
        return p;
    }
    static std::vector<float> spikes(int n, float r, const std::initializer_list<float>& deep) {
        std::vector<float> p;
        int i = 0;
        for (int k = 0; k < n; ++k) for (const float d : {1.f, *(deep.begin() + k % static_cast<int>(deep.size()))}) { const float a = -1.5707963f + 3.1415927f * static_cast<float>(i++) / static_cast<float>(n); p.push_back(r * d * std::cos(a)); p.push_back(r * d * std::sin(a)); }
        return p;
    }
};
}  // namespace detail

/** A forma [kind] ao meio de ([cx], [cy]), com [half] para cada lado e a largura vezes [wide]. */
inline void outline(int kind, float cx, float cy, float half, float wide, std::vector<float>* out) {
    using detail::Pen;
    const Pen pen{out, cx, cy, half * wide, half};
    const auto round = [&](float r) { return std::min(0.98f, r / wide); };  // um raio que não estica com a forma
    switch (kind) {
        case Soft: pen.line(Pen::plate(-1, -1, 1, 1, round(0.34f), 0.34f)); break;
        case Circle: pen.line(Pen::oval(0, 0, 1, 1)); break;
        case Ring: pen.line(Pen::oval(0, 0, 1, 1)); pen.line(Pen::oval(0, 0, 1.f - round(0.22f), 0.78f), true); break;
        case Frame: pen.line(Pen::plate(-1, -1, 1, 1, round(0.16f), 0.16f)); pen.line(Pen::plate(-1.f + round(0.16f), -0.84f, 1.f - round(0.16f), 0.84f, round(0.05f), 0.05f), true); break;
        case Bar: pen.line(Pen::plate(-1, -0.12f, 1, 0.12f, round(0.12f), 0.12f)); break;
        case Triangle: pen.line({0, -0.92f, 1, 0.84f, -1, 0.84f}); break;
        case Diamond: pen.line({0, -1, 0.8f, 0, 0, 1, -0.8f, 0}); break;
        case Hexagon: pen.line(Pen::oval(0, 0, 1, 1, 6)); break;
        case Star: pen.line(Pen::spikes(5, 1.05f, {0.46f})); break;
        case Heart: {
            std::vector<float> p;
            for (int i = 0; i < 96; ++i) { const float a = 6.2831853f * static_cast<float>(i) / 96.f, q = std::sin(a); p.push_back(q * q * q); p.push_back(-(13.f * std::cos(a) - 5.f * std::cos(2 * a) - 2.f * std::cos(3 * a) - std::cos(4 * a)) / 16.f - 0.12f); }
            pen.line(p);
            break;
        }
        case Arrow: { const float neck = 1.f - round(0.95f); pen.line({-1, -0.3f, neck, -0.3f, neck, -0.8f, 1, 0, neck, 0.8f, neck, 0.3f, -1, 0.3f}); break; }
        case Curl: {
            std::vector<float> p;
            for (int i = 0; i <= 28; ++i) { const float a = 3.1415927f + 2.5f * static_cast<float>(i) / 28.f; p.push_back(0.92f * std::cos(a)); p.push_back(0.5f + 1.02f * std::sin(a)); }
            for (int i = 28; i >= 0; --i) { const float a = 3.1415927f + 2.5f * static_cast<float>(i) / 28.f, r = 0.36f - 0.1f * static_cast<float>(i) / 28.f; p.push_back((0.92f - r) * std::cos(a)); p.push_back(0.5f + (1.02f - r) * std::sin(a)); }
            pen.line(p);
            pen.line({1.02f, 0.42f, 0.98f, -0.56f, 0.12f, 0.06f});
            break;
        }
        case Speech: pen.line(Pen::plate(-1, -0.86f, 1, 0.5f, round(0.34f), 0.34f)); pen.line({-0.56f, 0.4f, -0.02f, 0.4f, -0.64f, 0.98f}); break;
        case Thought:
            for (const auto& c : {std::initializer_list<float>{-0.5f, -0.3f, 0.48f, 0.42f}, {0.02f, -0.52f, 0.52f, 0.42f}, {0.52f, -0.28f, 0.46f, 0.42f}, {0.24f, 0.04f, 0.5f, 0.38f}, {-0.28f, 0.06f, 0.48f, 0.36f}, {-0.52f, 0.62f, 0.16f, 0.14f}, {-0.76f, 0.88f, 0.09f, 0.08f}}) { const float* v = c.begin(); pen.line(Pen::oval(v[0], v[1], v[2], v[3], 40)); }
            break;
        case Burst: pen.line(Pen::spikes(14, 1.05f, {0.7f, 0.62f, 0.74f})); break;
        case Bolt: pen.line({0.2f, -1, -0.62f, 0.16f, -0.08f, 0.16f, -0.26f, 1, 0.64f, -0.26f, 0.08f, -0.26f, 0.46f, -1}); break;
        case Cloud:
            for (const auto& c : {std::initializer_list<float>{-0.56f, 0.16f, 0.44f, 0.4f}, {-0.16f, -0.18f, 0.5f, 0.5f}, {0.34f, -0.04f, 0.42f, 0.42f}, {0.64f, 0.22f, 0.36f, 0.34f}}) { const float* v = c.begin(); pen.line(Pen::oval(v[0], v[1], v[2], v[3], 48)); }
            pen.line(Pen::plate(-0.8f, 0.1f, 0.82f, 0.56f, 0.2f, 0.2f));
            break;
        case Drop: {
            std::vector<float> p{0, -1.05f};
            for (int i = 0; i <= 44; ++i) { const float a = -0.62f + (3.1415927f + 1.24f) * static_cast<float>(i) / 44.f; p.push_back(0.72f * std::cos(a)); p.push_back(0.3f + 0.72f * std::sin(a)); }
            pen.line(p);
            break;
        }
        case Tick: pen.line({-1, 0.06f, -0.7f, -0.24f, -0.28f, 0.18f, 0.7f, -0.8f, 1, -0.5f, -0.28f, 0.78f}); break;
        case Cross: pen.line({-0.62f, -0.92f, 0, -0.3f, 0.62f, -0.92f, 0.92f, -0.62f, 0.3f, 0, 0.92f, 0.62f, 0.62f, 0.92f, 0, 0.3f, -0.62f, 0.92f, -0.92f, 0.62f, -0.3f, 0, -0.92f, -0.62f}); break;
        default: pen.line({-1, -1, 1, -1, 1, 1, -1, 1}); break;
    }
}

}  // namespace studio::figure
