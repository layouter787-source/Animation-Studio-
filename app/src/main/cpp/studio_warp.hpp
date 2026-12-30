#pragma once
/*
 * Dobrar uma imagem: dezasseis pontos, quatro por quatro, e o que está entre eles vai atrás por uma superfície lisa. As contas são estas para o
 * ecrã, para o vídeo e para os dedos; a placa e o processador só pintam a rede de triângulos que [mesh] lhes dá.
 */
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace studio::warp {

constexpr int kSide = 4, kDots = kSide * kSide;
constexpr int kCells = 18;                       // em quantos quadrados se parte a imagem, de cada lado
constexpr float kMost = 1.5f;                    // até onde um ponto se afasta do sítio dele, em tamanhos da imagem
constexpr size_t kMostKnots = 400;
/** Quanto cada ponto saiu do sítio dele, para o lado e para baixo, em partes da imagem. */
using Net = std::array<float, kDots * 2>;
/** Um keyframe, num instante da fonte (em film::kStep). */
struct Knot { int32_t at = 0; Net net{}; bool operator==(const Knot& o) const { return at == o.at && net == o.net; } };
struct Warp {
    Net net{};
    std::vector<Knot> knots;  // por ordem; com algum, são eles que mandam
    bool none() const { return knots.empty() && net == Net{}; }
    bool operator==(const Warp& o) const { return net == o.net && knots == o.knots; }
    bool operator!=(const Warp& o) const { return !(*this == o); }
};

/** A rede num instante: entre dois keyframes arranca e chega devagar. */
inline Net netAt(const Warp& w, float at) {
    if (w.knots.empty()) return w.net;
    if (at <= static_cast<float>(w.knots.front().at)) return w.knots.front().net;
    for (size_t i = 1; i < w.knots.size(); ++i) if (at < static_cast<float>(w.knots[i].at)) {
        const Knot &a = w.knots[i - 1], &b = w.knots[i];
        const float u = (at - static_cast<float>(a.at)) / static_cast<float>(b.at - a.at), k = u * u * (3.f - 2.f * u);
        Net n;
        for (size_t q = 0; q < n.size(); ++q) n[q] = a.net[q] * (1.f - k) + b.net[q] * k;
        return n;
    }
    return w.knots.back().net;
}
inline int knotNear(const Warp& w, int32_t at, int32_t near) {
    int best = -1;
    for (size_t i = 0; i < w.knots.size(); ++i) if (const int32_t d = std::abs(w.knots[i].at - at); d <= near) { near = d; best = static_cast<int>(i); }
    return best;
}
/** Marca em [at] a forma que tem aí. */
inline Knot& mark(Warp& w, int32_t at) {
    const Knot k{at, netAt(w, static_cast<float>(at))};
    const auto i = std::lower_bound(w.knots.begin(), w.knots.end(), at, [](const Knot& q, int32_t v) { return q.at < v; });
    if (i != w.knots.end() && i->at == at) return *i;
    return *w.knots.insert(i, k);
}
/** Tira o keyframe [i]; o último deixa a imagem como estava nele. */
inline void unmark(Warp& w, size_t i) {
    if (w.knots.size() == 1) w.net = w.knots[0].net;
    w.knots.erase(w.knots.begin() + static_cast<std::ptrdiff_t>(i));
}
/** A forma passa a ser [n] em [at]: com keyframes, no que lá está ou num que nasce aí. */
inline void set(Warp& w, const Net& n, int32_t at, int32_t near) {
    if (w.knots.empty()) { w.net = n; return; }
    const int had = knotNear(w, at, near);
    (had >= 0 ? w.knots[static_cast<size_t>(had)] : mark(w, at)).net = n;
}
inline Net tidy(Net n) { for (float& v : n) v = std::isfinite(v) ? std::max(-kMost, std::min(kMost, v)) : 0.f; return n; }
inline Warp tidy(Warp w) {
    w.net = tidy(w.net);
    std::stable_sort(w.knots.begin(), w.knots.end(), [](const Knot& a, const Knot& b) { return a.at < b.at; });
    w.knots.erase(std::unique(w.knots.begin(), w.knots.end(), [](const Knot& a, const Knot& b) { return a.at == b.at; }), w.knots.end());
    if (w.knots.size() > kMostKnots) w.knots.resize(kMostKnots);
    for (Knot& k : w.knots) k.net = tidy(k.net);
    return w;
}

/** Quanto conta cada um dos quatro pontos de uma fila em [u] (0 a 1, e um bocadinho para fora): a linha passa por todos. */
inline std::array<float, kSide> weights(float u) {
    const float t = u * static_cast<float>(kSide - 1);
    const int i = std::max(0, std::min(kSide - 2, static_cast<int>(std::floor(t))));
    const float f = t - static_cast<float>(i), f2 = f * f, f3 = f2 * f;
    const float c[4] = {-0.5f * f + f2 - 0.5f * f3, 1.f - 2.5f * f2 + 1.5f * f3, 0.5f * f + 2.f * f2 - 1.5f * f3, -0.5f * f2 + 0.5f * f3};
    std::array<float, kSide> w{};
    for (int k = 0; k < 4; ++k) {
        const int q = i - 1 + k;
        if (q < 0) { w[0] += 2.f * c[k]; w[1] -= c[k]; }  // para fora da rede continua a direito
        else if (q >= kSide) { w[kSide - 1] += 2.f * c[k]; w[kSide - 2] -= c[k]; }
        else w[static_cast<size_t>(q)] += c[k];
    }
    return w;
}
/** Para onde vai o ponto ([u], [v]) da imagem, em partes dela. */
inline void point(const Net& n, float u, float v, float* x, float* y) {
    const std::array<float, kSide> a = weights(u), b = weights(v);
    *x = u; *y = v;
    for (size_t j = 0; j < kSide; ++j) for (size_t i = 0; i < kSide; ++i) { const float k = a[i] * b[j]; *x += k * n[(j * kSide + i) * 2]; *y += k * n[(j * kSide + i) * 2 + 1]; }
}

/** A rede num alvo: para cada canto (x, y) onde fica e (s, t) de onde vem, em píxeis. [to]: da imagem (0 a 1) para o alvo; [edge]: meio píxel e pouco,
 *  em partes da imagem, que a rede tem a mais para a beira esbatida vir também. */
struct Mesh { std::vector<float> at; };  // (kCells + 1) ao quadrado cantos, por filas
template <class To> Mesh mesh(const Net& n, const To& to, float edgeU, float edgeV) {
    Mesh m;
    m.at.reserve(static_cast<size_t>((kCells + 1) * (kCells + 1) * 4));
    for (int j = 0; j <= kCells; ++j) for (int i = 0; i <= kCells; ++i) {
        const float u = -edgeU + (1.f + 2.f * edgeU) * static_cast<float>(i) / kCells, v = -edgeV + (1.f + 2.f * edgeV) * static_cast<float>(j) / kCells;
        float x, y, a, b;
        point(n, u, v, &x, &y);
        to(x, y, &a, &b); m.at.push_back(a); m.at.push_back(b);
        to(u, v, &a, &b); m.at.push_back(a); m.at.push_back(b);
    }
    return m;
}
/** Os dois triângulos de cada quadrado, seis cantos: os números deles na rede. */
template <class Each> void triangles(const Each& each) {
    for (int j = 0; j < kCells; ++j) for (int i = 0; i < kCells; ++i) {
        const int a = j * (kCells + 1) + i, b = a + 1, c = a + kCells + 1, d = c + 1;
        each(a, b, c); each(b, d, c);
    }
}
/** Pinta a imagem [px] (w x h, quatro números por ponto) dobrada pela rede, em [out]. */
inline void paint(const Mesh& m, const std::vector<float>& px, std::vector<float>& out, int w, int h) {
    std::fill(out.begin(), out.end(), 0.f);
    const auto read = [&](float s, float t, float* o) {
        s = std::max(0.f, std::min(static_cast<float>(w - 1), s - 0.5f)); t = std::max(0.f, std::min(static_cast<float>(h - 1), t - 0.5f));
        const int x = static_cast<int>(s), y = static_cast<int>(t), x1 = std::min(w - 1, x + 1), y1 = std::min(h - 1, y + 1);
        const float fx = s - static_cast<float>(x), fy = t - static_cast<float>(y);
        const auto at = [&](int i, int j) { return &px[(static_cast<size_t>(j) * static_cast<size_t>(w) + static_cast<size_t>(i)) * 4]; };
        const float *a = at(x, y), *b = at(x1, y), *c = at(x, y1), *d = at(x1, y1);
        for (int k = 0; k < 4; ++k) o[k] = (a[k] * (1.f - fx) + b[k] * fx) * (1.f - fy) + (c[k] * (1.f - fx) + d[k] * fx) * fy;
    };
    triangles([&](int ia, int ib, int ic) {
        const float *a = &m.at[static_cast<size_t>(ia) * 4], *b = &m.at[static_cast<size_t>(ib) * 4], *c = &m.at[static_cast<size_t>(ic) * 4];
        const double area = (static_cast<double>(b[0]) - a[0]) * (static_cast<double>(c[1]) - a[1]) - (static_cast<double>(b[1]) - a[1]) * (static_cast<double>(c[0]) - a[0]);
        if (std::fabs(area) < 1e-9) return;
        const auto lo = [](float p, float q, float r) { return std::min(p, std::min(q, r)); };
        const auto hi = [](float p, float q, float r) { return std::max(p, std::max(q, r)); };
        const auto in = [](float v, int most) { return static_cast<int>(std::max(0.f, std::min(static_cast<float>(most), v))); };
        const int x0 = in(std::floor(lo(a[0], b[0], c[0]) - 0.5f), w), x1 = in(std::ceil(hi(a[0], b[0], c[0]) + 0.5f), w), y0 = in(std::floor(lo(a[1], b[1], c[1]) - 0.5f), h), y1 = in(std::ceil(hi(a[1], b[1], c[1]) + 0.5f), h);
        for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x) {
            const double X = x + 0.5, Y = y + 0.5;
            const double p = ((b[0] - X) * (c[1] - Y) - (b[1] - Y) * (c[0] - X)) / area, q = ((c[0] - X) * (a[1] - Y) - (c[1] - Y) * (a[0] - X)) / area, r = 1. - p - q;
            if (p < -1e-7 || q < -1e-7 || r < -1e-7) continue;
            read(static_cast<float>(p * a[2] + q * b[2] + r * c[2]), static_cast<float>(p * a[3] + q * b[3] + r * c[3]), &out[(static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4]);
        }
    });
}

/** O dedo pegou no ponto [dot] e levou-o ([du], [dv]); sem ponto (-1), pegou em ([u], [v]) e os que estão perto vão atrás. */
inline Net pulled(Net n, int dot, float u, float v, float du, float dv) {
    for (int k = 0; k < kDots; ++k) {
        const size_t q = static_cast<size_t>(k) * 2;
        float much = k == dot ? 1.f : 0.f;
        if (dot < 0) {
            const float x = static_cast<float>(k % kSide) / (kSide - 1) + n[q] - u, y = static_cast<float>(k / kSide) / (kSide - 1) + n[q + 1] - v;
            much = std::exp(-(x * x + y * y) / 0.09f);
        }
        n[q] += du * much; n[q + 1] += dv * much;
    }
    return tidy(n);
}

/** As formas já feitas. A 0 é a direita. */
constexpr const char* kReady[] = {"Direita", "Bandeira", "Arco", "Taça", "Bojo", "Aperto", "Torcer", "Longe em cima", "Longe em baixo", "Inclinar", "Cintura", "Barril", "Vela"};
constexpr int kReadyCount = static_cast<int>(sizeof kReady / sizeof kReady[0]);
inline Net ready(int kind) {
    Net n{};
    for (int k = 0; k < kDots; ++k) {
        const float u = static_cast<float>(k % kSide) / (kSide - 1), v = static_cast<float>(k / kSide) / (kSide - 1), x = u * 2.f - 1.f, y = v * 2.f - 1.f;
        float dx = 0.f, dy = 0.f;
        switch (kind) {
            case 1: dy = 0.13f * std::sin(u * 6.2831853f); break;
            case 2: dy = -0.24f * (1.f - x * x) + 0.12f; break;
            case 3: dy = 0.24f * (1.f - x * x) - 0.12f; break;
            case 4: { const float r = 1.f - 0.5f * (x * x + y * y); dx = 0.3f * x * std::max(0.f, r); dy = 0.3f * y * std::max(0.f, r); break; }
            case 5: { const float r = 1.f - 0.5f * (x * x + y * y); dx = -0.42f * x * std::max(0.f, r); dy = -0.42f * y * std::max(0.f, r); break; }
            case 6: { const float a = 0.9f * std::max(0.f, 1.2f - std::hypot(x, y)), c = std::cos(a), s = std::sin(a); dx = (x * c - y * s - x) * 0.5f; dy = (x * s + y * c - y) * 0.5f; break; }
            case 7: dx = -0.3f * x * (1.f - v); dy = 0.12f * (1.f - v); break;
            case 8: dx = -0.3f * x * v; dy = -0.12f * v; break;
            case 9: dx = -0.2f * y; break;
            case 10: dx = -0.2f * x * (1.f - y * y); break;
            case 11: dx = 0.12f * x * (1.f - y * y) - 0.06f * x; dy = 0.12f * y * (1.f - x * x) - 0.06f * y; break;
            case 12: dx = 0.22f * (1.f - y * y); dy = 0.06f * x * y; break;
            default: break;
        }
        n[static_cast<size_t>(k) * 2] = dx; n[static_cast<size_t>(k) * 2 + 1] = dy;
    }
    return n;
}

}  // namespace studio::warp
