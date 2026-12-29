// Os desenhos do meio, feitos sozinhos: dados dois desenhos, como é o que fica entre eles.
//
// 1. Que traço de um é que traço do outro: pelo sítio, o tamanho, a forma, a cor e a ordem por que se desenharam. A pessoa pode ligar pares.
// 2. Que ponto de um traço é que ponto do outro: anda-se pelos dois ao mesmo tempo, a fazer calhar canto com canto e curva com curva.
// 3. O caminho: o que rodou anda em arco, não a direito (um braço não encolhe a meio); o resto da forma muda aos poucos.
// O que só existe num dos desenhos vê-se do lado dele.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

#include "studio_pdoc.hpp"

namespace studio::tween {

using C = std::complex<double>;
constexpr int kSteps = 48;  // pontos com que se comparam dois traços

/** Um traço ao longo do comprimento, de 0 a 1. */
struct Line {
    int stroke = -1;
    std::vector<C> at;
    std::vector<double> p, along;  // pressão, e quanto já se andou (0 a 1)
    double length = 0;
    bool closed = false;
    C center;

    double pressure(double u) const { size_t i; const double k = part(u, &i); return p[i] + (p[std::min(i + 1, p.size() - 1)] - p[i]) * k; }
    C point(double u) const { size_t i; const double k = part(u, &i); return at[i] + (at[std::min(i + 1, at.size() - 1)] - at[i]) * k; }

private:
    double part(double u, size_t* i) const {
        const size_t n = static_cast<size_t>(std::upper_bound(along.begin(), along.end(), u) - along.begin());
        *i = n ? std::min(n - 1, along.size() - 1) : 0;
        if (*i + 1 >= along.size()) return 0.;
        const double d = along[*i + 1] - along[*i];
        return d > 0 ? std::max(0., std::min(1., (u - along[*i]) / d)) : 0.;
    }
};

/** Entra no meio-termo? O balde refaz-se por cima (ver Session), e uma imagem ou um traço recortado não se torcem. */
inline bool bendable(const pdoc::Stroke& s) { return !s.pts.empty() && s.fillBlob < 0 && s.imageBlob < 0 && s.cuts.empty(); }

inline Line lineOf(const pdoc::Stroke& s, int index) {
    Line l;
    l.stroke = index;
    for (const pdoc::Pt& q : pdoc::pointsOf(s)) {
        const C z(q.x, q.y);
        if (!l.at.empty()) l.length += std::abs(z - l.at.back());
        l.at.push_back(z); l.p.push_back(q.p); l.along.push_back(l.length);
    }
    for (double& a : l.along) a = l.length > 0 ? a / l.length : 0.;
    l.closed = l.length > 0 && std::abs(l.at.back() - l.at.front()) < std::max(l.length * 0.06, 1.5 * static_cast<double>(pdoc::widthOf(s)));
    for (int i = 0; i < kSteps; ++i) l.center += l.point((i + 0.5) / kSteps) / static_cast<double>(kSteps);
    return l;
}

/** Como se percorre o segundo traço: ao contrário, e (se for fechado) a partir de onde. */
struct Way {
    bool back = false;
    double from = 0;
    double operator()(double u) const { const double v = back ? 1. - u : u; return from > 0 ? std::fmod(v + from, 1.) : v; }
};

/** Uma mudança de sítio, tamanho e rotação: z -> turn * z + move. */
struct Turn {
    C turn{1., 0.}, move{0., 0.};
    C operator()(C z) const { return turn * z + move; }
    /** A meio dela: a rodar à volta do ponto que fica parado, por isso em arco. */
    Turn part(double u) const {
        const C grow = std::polar(std::pow(std::abs(turn), u), std::arg(turn) * u);
        return {grow, std::abs(1. - turn) > 1e-3 ? move * (1. - grow) / (1. - turn) : move * u};
    }
};
/** A que melhor leva os pontos [a] aos [b]. */
inline Turn fit(const std::vector<C>& a, const std::vector<C>& b) {
    if (a.empty()) return {};
    C ca, cb, top;
    double low = 0;
    for (size_t i = 0; i < a.size(); ++i) { ca += a[i]; cb += b[i]; }
    ca /= static_cast<double>(a.size()); cb /= static_cast<double>(b.size());
    for (size_t i = 0; i < a.size(); ++i) { top += (b[i] - cb) * std::conj(a[i] - ca); low += std::norm(a[i] - ca); }
    Turn t;
    if (low > 1e-6 && std::abs(top) > low * 0.05) t.turn = top / low;
    t.move = cb - t.turn * ca;
    return t;
}

struct Pair {
    Line a, b;
    Way way;
    std::vector<double> to;  // a que parte do segundo traço corresponde cada parte do primeiro, em kSteps + 1 passos iguais
    Turn turn;               // o que a forma rodou e cresceu
};

namespace detail {

inline double apart(const Line& a, const Line& b, const Way& w, const Turn& all, int n) {
    double d = 0;
    for (int i = 0; i < n; ++i) { const double u = n > 1 ? static_cast<double>(i) / (n - 1) : 0.; d += std::abs(all(a.point(u)) - b.point(w(u))); }
    return d / n;
}
inline Way wayOf(const Line& a, const Line& b, const Turn& all, double* cost = nullptr) {
    Way best;
    double least = std::numeric_limits<double>::max();
    const bool loop = a.closed && b.closed;
    for (const bool back : {false, true}) for (int k = 0; k < (loop ? 24 : 1); ++k) {
        const Way w{back, k / 24.};
        const double d = apart(a, b, w, all, 12) * (back ? 1.02 : 1.);
        if (d < least) { least = d; best = w; }
    }
    if (cost) *cost = least;
    return best;
}

/** O par de cada linha pelo custo total mais baixo (método húngaro). [cost]: n x m, com n <= m. Devolve a coluna de cada linha. */
inline std::vector<int> assign(const std::vector<std::vector<double>>& cost) {
    const int n = static_cast<int>(cost.size()), m = n ? static_cast<int>(cost[0].size()) : 0;
    std::vector<double> u(static_cast<size_t>(n + 1)), v(static_cast<size_t>(m + 1));
    std::vector<int> row(static_cast<size_t>(m + 1)), way(static_cast<size_t>(m + 1));
    for (int i = 1; i <= n; ++i) {
        row[0] = i;
        int j0 = 0;
        std::vector<double> least(static_cast<size_t>(m + 1), std::numeric_limits<double>::max());
        std::vector<char> used(static_cast<size_t>(m + 1));
        do {
            used[static_cast<size_t>(j0)] = 1;
            const int i0 = row[static_cast<size_t>(j0)];
            double step = std::numeric_limits<double>::max();
            int j1 = 0;
            for (int j = 1; j <= m; ++j) if (!used[static_cast<size_t>(j)]) {
                const double c = cost[static_cast<size_t>(i0 - 1)][static_cast<size_t>(j - 1)] - u[static_cast<size_t>(i0)] - v[static_cast<size_t>(j)];
                if (c < least[static_cast<size_t>(j)]) { least[static_cast<size_t>(j)] = c; way[static_cast<size_t>(j)] = j0; }
                if (least[static_cast<size_t>(j)] < step) { step = least[static_cast<size_t>(j)]; j1 = j; }
            }
            for (int j = 0; j <= m; ++j) {
                if (used[static_cast<size_t>(j)]) { u[static_cast<size_t>(row[static_cast<size_t>(j)])] += step; v[static_cast<size_t>(j)] -= step; }
                else least[static_cast<size_t>(j)] -= step;
            }
            j0 = j1;
        } while (row[static_cast<size_t>(j0)]);
        do { const int j1 = way[static_cast<size_t>(j0)]; row[static_cast<size_t>(j0)] = row[static_cast<size_t>(j1)]; j0 = j1; } while (j0);
    }
    std::vector<int> out(static_cast<size_t>(n), -1);
    for (int j = 1; j <= m; ++j) if (row[static_cast<size_t>(j)]) out[static_cast<size_t>(row[static_cast<size_t>(j)] - 1)] = j - 1;
    return out;
}

/** Anda pelos dois traços ao mesmo tempo, para os cantos calharem nos cantos. */
inline void walk(Pair* p) {
    constexpr int n = kSteps + 1;
    std::vector<C> a(n), b(n), da(n), db(n);
    for (int i = 0; i < n; ++i) { a[static_cast<size_t>(i)] = p->a.point(static_cast<double>(i) / kSteps); b[static_cast<size_t>(i)] = p->b.point(p->way(static_cast<double>(i) / kSteps)); }
    p->turn = fit(a, b);
    p->to.resize(n);
    for (int i = 0; i < n; ++i) p->to[static_cast<size_t>(i)] = static_cast<double>(i) / kSteps;
    if (p->a.length <= 0 || p->b.length <= 0) return;
    const C spin = p->turn.turn / std::max(1e-9, std::abs(p->turn.turn));
    const auto heading = [](const std::vector<C>& z, int i) { const C d = z[static_cast<size_t>(std::min(kSteps, i + 1))] - z[static_cast<size_t>(std::max(0, i - 1))]; return d / std::max(1e-9, std::abs(d)); };
    for (int i = 0; i < n; ++i) { da[static_cast<size_t>(i)] = heading(a, i) * spin; db[static_cast<size_t>(i)] = heading(b, i); }
    std::vector<std::array<double, n>> d(n);
    std::vector<std::array<int8_t, n>> from(n);
    static constexpr int kGo[5][2] = {{1, 1}, {1, 2}, {2, 1}, {1, 3}, {3, 1}};
    for (auto& r : d) r.fill(1e18);
    d[0][0] = 0;
    for (int i = 0; i < n; ++i) for (int j = 0; j < n; ++j) {
        if (!i && !j) continue;
        const size_t x = static_cast<size_t>(i), y = static_cast<size_t>(j);
        const double here = std::norm(da[x] - db[y]) + 0.02 * std::abs(i - j) / 4.;
        for (int k = 0; k < 5; ++k) {
            const int pi = i - kGo[k][0], pj = j - kGo[k][1];
            if (pi < 0 || pj < 0) continue;
            const double c = d[static_cast<size_t>(pi)][static_cast<size_t>(pj)] + here * (kGo[k][0] + kGo[k][1]) * 0.5 + (k ? 0.02 : 0.);
            if (c < d[x][y]) { d[x][y] = c; from[x][y] = static_cast<int8_t>(k); }
        }
    }
    for (int i = kSteps, j = kSteps; i > 0 || j > 0;) {
        const auto* const go = kGo[from[static_cast<size_t>(i)][static_cast<size_t>(j)]];
        for (int k = 0; k <= go[0]; ++k) p->to[static_cast<size_t>(i - k)] = (j - static_cast<double>(go[1]) * k / go[0]) / kSteps;
        i -= go[0]; j -= go[1];
    }
    for (int i = 0; i < n; ++i) b[static_cast<size_t>(i)] = p->b.point(p->way(p->to[static_cast<size_t>(i)]));
    p->turn = fit(a, b);
}

}  // namespace detail

using Links = std::vector<std::pair<int, int>>;  // pares ligados à mão: traço do primeiro, traço do segundo

/** Tudo o que se sabe dos dois desenhos: calcula-se uma vez, e daí sai qualquer meio-termo. */
struct Plan {
    std::vector<Pair> pairs;
    std::vector<int> mateA, mateB;  // o par de cada traço, ou -1
    Turn all;                       // o que o desenho todo andou
};

inline Plan plan(const pdoc::Drawing& A, const pdoc::Drawing& B, const Links& links = {}) {
    Plan out;
    out.mateA.assign(A.strokes.size(), -1);
    out.mateB.assign(B.strokes.size(), -1);
    std::vector<Line> a, b;
    for (size_t i = 0; i < A.strokes.size(); ++i) if (bendable(A.strokes[i])) a.push_back(lineOf(A.strokes[i], static_cast<int>(i)));
    for (size_t i = 0; i < B.strokes.size(); ++i) if (bendable(B.strokes[i])) b.push_back(lineOf(B.strokes[i], static_cast<int>(i)));
    if (a.empty() || b.empty()) return out;
    double x0 = 1e18, y0 = 1e18, x1 = -1e18, y1 = -1e18, la = 0, lb = 0;
    C ca, cb;
    for (const Line& l : a) { ca += l.center * (l.length + 1); la += l.length + 1; for (const C& z : l.at) { x0 = std::min(x0, z.real()); x1 = std::max(x1, z.real()); y0 = std::min(y0, z.imag()); y1 = std::max(y1, z.imag()); } }
    for (const Line& l : b) { cb += l.center * (l.length + 1); lb += l.length + 1; }
    const double size = std::max(20., std::hypot(x1 - x0, y1 - y0));
    const auto linked = [&](int i, int j) { int r = 0; for (const auto& l : links) { if (l.first == i && l.second == j) return 1; if (l.first == i || l.second == j) r = -1; } return r; };
    const bool swap = a.size() > b.size();
    const std::vector<Line>&few = swap ? b : a, &many = swap ? a : b;
    constexpr double kNo = 1e6, kAlone = 0.55;  // mais do que isto: antes sozinho
    std::vector<int> mate;
    Turn guess;
    guess.move = cb / lb - ca / la;
    for (int round = 0; round < 3; ++round) {
        std::vector<std::vector<double>> cost(few.size(), std::vector<double>(many.size() + few.size(), kAlone));  // as colunas a mais: ficar sozinho
        for (size_t i = 0; i < few.size(); ++i) for (size_t j = 0; j < many.size(); ++j) {
            const Line &p = swap ? many[j] : few[i], &q = swap ? few[i] : many[j];
            const pdoc::Stroke &s = A.strokes[static_cast<size_t>(p.stroke)], &t = B.strokes[static_cast<size_t>(q.stroke)];
            const int tie = linked(p.stroke, q.stroke);
            double c = kNo;
            if (tie > 0) c = -100.;
            else if (tie == 0 && s.erase == t.erase && s.mode == t.mode) {
                detail::wayOf(p, q, guess, &c);
                const double grown = std::fabs(std::log((p.length * std::abs(guess.turn) + size * 0.02) / (q.length + size * 0.02)));
                const auto far = [](uint32_t x, uint32_t y) { int d = 0; for (int k = 0; k < 24; k += 8) d += std::abs(static_cast<int>(x >> k & 255) - static_cast<int>(y >> k & 255)); return d / 765.; };
                c = c / size + 0.16 * grown + 0.5 * far(s.color, t.color) + (s.brush != t.brush ? 0.15 : 0.)
                  + 0.12 * std::fabs(static_cast<double>(p.stroke) / static_cast<double>(A.strokes.size()) - static_cast<double>(q.stroke) / static_cast<double>(B.strokes.size()));
            }
            cost[i][j] = c;
        }
        mate = detail::assign(cost);
        // com os pares que já há, sabe-se melhor quanto é que o desenho todo andou e rodou
        std::vector<C> pa, pb;
        for (size_t i = 0; i < few.size(); ++i) {
            if (mate[i] < 0 || mate[i] >= static_cast<int>(many.size()) || cost[i][static_cast<size_t>(mate[i])] >= kNo) { mate[i] = -1; continue; }
            const Line &p = swap ? many[static_cast<size_t>(mate[i])] : few[i], &q = swap ? few[i] : many[static_cast<size_t>(mate[i])];
            const Way w = detail::wayOf(p, q, guess);
            const int n = 2 + static_cast<int>(10. * p.length / size);
            for (int k = 0; k < std::min(n, 40); ++k) { const double u = (k + 0.5) / std::min(n, 40); pa.push_back(p.point(u)); pb.push_back(q.point(w(u))); }
        }
        if (!pa.empty()) guess = fit(pa, pb);
        // só se roda o desenho todo se isso explica mesmo o que se vê; linhas que trocam de lado, por exemplo, não são uma volta
        double left = 0, spread = 1e-9;
        C middle;
        for (const C& z : pb) middle += z / static_cast<double>(pb.size());
        for (size_t i = 0; i < pa.size(); ++i) { left += std::norm(guess(pa[i]) - pb[i]); spread += std::norm(pb[i] - middle); }
        if (left > 0.35 * spread || std::abs(guess.turn) < 0.2 || std::abs(guess.turn) > 5.) { guess = {}; guess.move = cb / lb - ca / la; }
    }
    out.all = guess;
    for (size_t i = 0; i < few.size(); ++i) {
        if (mate[i] < 0) continue;
        Pair p;
        p.a = swap ? many[static_cast<size_t>(mate[i])] : few[i];
        p.b = swap ? few[i] : many[static_cast<size_t>(mate[i])];
        p.way = detail::wayOf(p.a, p.b, guess);
        detail::walk(&p);
        out.mateA[static_cast<size_t>(p.a.stroke)] = out.mateB[static_cast<size_t>(p.b.stroke)] = static_cast<int>(out.pairs.size());
        out.pairs.push_back(std::move(p));
    }
    return out;
}

/** O traço do par [p] a [u] do caminho (0 = o primeiro desenho, 1 = o segundo). */
inline pdoc::Stroke between(const pdoc::Stroke& s, const pdoc::Stroke& t, const Pair& p, const Turn& all, double u) {
    pdoc::Stroke out = s;
    out.place = {};
    out.uid = pdoc::freshUid();
    if (!out.hasSeed) {  // a textura fica quieta de um desenho para o outro
        out.hasSeed = true;
        out.seed = static_cast<int32_t>(s.pts[0].x * 31.f + s.pts[0].y * 17.f);
    }
    const auto mix = [u](double x, double y) { return static_cast<float>(x + (y - x) * u); };
    out.width = mix(pdoc::widthOf(s), pdoc::widthOf(t));
    out.taper = mix(s.taper, t.taper);
    out.hardness = mix(s.hardness, t.hardness);
    out.color = 0;
    for (int k = 0; k < 32; k += 8) out.color |= static_cast<uint32_t>(std::lround(mix(s.color >> k & 255, t.color >> k & 255))) << k;
    const Turn whole = all.part(u), own{p.turn.turn / all.turn, {}};  // entre meia volta para um lado e para o outro, vai pelo do desenho todo
    const C grow = whole.turn * own.part(u).turn, center = whole(p.a.center) + u * (p.turn(p.a.center) - all(p.a.center));
    const size_t n = p.a.length <= 0 && p.b.length <= 0 ? 1 : std::max<size_t>(2, std::min<size_t>(600, std::max(p.a.at.size(), p.b.at.size())));
    const float last = std::max(s.pts.back().t - s.pts.front().t, 1.f);
    out.pts.clear();
    for (size_t i = 0; i < n; ++i) {
        const double v = n > 1 ? static_cast<double>(i) / static_cast<double>(n - 1) : 0., x = v * kSteps;
        const size_t k = std::min<size_t>(kSteps - 1, static_cast<size_t>(x));
        const double w = p.way(p.to[k] + (p.to[k + 1] - p.to[k]) * (x - static_cast<double>(k)));
        const C a = p.a.point(v), b = p.b.point(w);
        const C off = a - p.a.center, rest = (b - p.turn(p.a.center)) / p.turn.turn - off;
        const C z = center + grow * (off + u * rest);
        out.pts.push_back({static_cast<float>(z.real()), static_cast<float>(z.imag()), mix(p.a.pressure(v), p.b.pressure(w)), static_cast<float>(v) * last});
    }
    return out;
}

/** O desenho a [u] do caminho, sem os baldes. */
inline std::vector<pdoc::Stroke> at(const pdoc::Drawing& A, const pdoc::Drawing& B, const Plan& plan, double u) {
    std::vector<pdoc::Stroke> out;
    const bool first = u < 0.5;
    const pdoc::Drawing& d = first ? A : B;
    const std::vector<int>& mate = first ? plan.mateA : plan.mateB;
    for (size_t i = 0; i < d.strokes.size(); ++i) {
        if (d.strokes[i].fillBlob >= 0) continue;
        if (mate[i] < 0) {  // só há neste desenho: anda com ele
            pdoc::Stroke s = d.strokes[i];
            const Turn part = plan.all.part(u), full = plan.all;
            const C z(pdoc::pointsOf(s).empty() ? 0. : pdoc::pointsOf(s)[0].x, pdoc::pointsOf(s).empty() ? 0. : pdoc::pointsOf(s)[0].y);
            const C home = first ? z : (z - full.move) / full.turn, go = part(home) - z;
            if (!s.place.bent) { s.place.ox += static_cast<float>(go.real()); s.place.oy += static_cast<float>(go.imag()); }
            s.uid = pdoc::freshUid();
            out.push_back(std::move(s));
            continue;
        }
        const Pair& p = plan.pairs[static_cast<size_t>(mate[i])];
        out.push_back(between(A.strokes[static_cast<size_t>(p.a.stroke)], B.strokes[static_cast<size_t>(p.b.stroke)], p, plan.all, u));
    }
    return out;
}

}  // namespace studio::tween
