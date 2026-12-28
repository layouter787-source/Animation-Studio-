// Balde de tinta: que píxeis ficam com a cor. Recebe a folha já separada no que conta (Ground): a tinta dos traços, o eixo de cada
// traço, e o que está pintado por baixo deles (baldes e imagens). Nunca as três coisas misturadas: era por misturar que, ao pintar
// ao lado de uma zona já pintada, a vizinha passava por linha e a cor entrava por ela dentro.
//
//  1. Parede = qualquer vestígio de tinta, ou o eixo de um traço (mesmo onde a tinta não chega a ver-se). A inundação é de 4
//     vizinhos, por isso uma parede ligada na diagonal também fecha. Fora das paredes só se passa enquanto a pintura por baixo for a
//     mesma em que se tocou.
//  2. Debaixo das linhas: as duas regiões avançam ao mesmo tempo por dentro da tinta e param no eixo. Cada uma fica com o seu lado,
//     com qualquer espessura e qualquer pincel. O que ficar sem dono (cruzamentos, tinta esfregada) vai para a mais perto.
//  3. Grãos de papel dentro de um traço com textura, cantos minúsculos e a borda macia de outra pintura não são regiões: tratam-se
//     como linha. Uma região pequena a sério (um olho, um 'o') fica de fora.
//  4. Frestas: só se a cor sair para a folha. Primeiro pelas pontas dos traços (Ground::joins), que é onde uma linha fica por
//     fechar; depois, sem geometria, pelo fecho morfológico, cada vez maior.
// Só C++ padrão; sem dependências.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace studio {

struct FillParams {
    int inkAlpha = 0;          // 0..255: opacidade acima da qual um píxel de tinta é parede
    int colorTolerance = 8;    // soma das diferenças de canal até à qual duas pinturas são a mesma
    int solid = 230;           // tinta a partir da qual se tocou mesmo nela (e não numa linha fraca por onde se vê)
    int reach = 4;             // até onde se procura uma região a partir de um toque em cima da tinta
};

/** A folha como o balde a vê. */
struct Ground {
    int w = 0, h = 0;
    std::vector<uint8_t> ink;      // opacidade dos traços
    std::vector<uint8_t> axis;     // 1 = passa aqui o eixo de um traço (pode vir vazio)
    std::vector<uint8_t> body;     // 1 = corpo de um traço com textura: papel que se veja aqui é grão (pode vir vazio)
    std::vector<uint32_t> paint;   // ARGB do que está pintado por baixo dos traços (pode vir vazio)
    std::vector<int32_t> joins;    // píxeis das linhas que faltam entre a ponta de um traço e a linha a que devia chegar
    size_t size() const { return static_cast<size_t>(w) * static_cast<size_t>(h); }
};

/** O que saiu, para quem suaviza a borda (studio_fillaa.hpp) e para quem recebe o toque. */
struct FillDetail {
    std::vector<uint8_t> mask;   // 1 = preencher
    std::vector<uint8_t> axis;   // os eixos que contaram, já com as frestas fechadas
    bool closed = false;         // fecharam-se frestas pelas pontas
    bool onInk = false;          // tocou-se em tinta cheia, longe de qualquer região: não há onde preencher
};

namespace fill_detail {

/** Dilatação quadrada de raio r em O(n) (somas de prefixos). */
inline std::vector<uint8_t> dilate(const std::vector<uint8_t>& src, int w, int h, int r) {
    if (r <= 0) return src;
    std::vector<uint8_t> tmp(src.size(), 0), out(src.size(), 0);
    for (int y = 0; y < h; ++y) {
        const size_t row = static_cast<size_t>(y) * w;
        int sum = 0;
        for (int x = 0; x < std::min(r, w); ++x) sum += src[row + x] != 0;
        for (int x = 0; x < w; ++x) {
            if (x + r < w) sum += src[row + x + r] != 0;
            if (x - r - 1 >= 0) sum -= src[row + x - r - 1] != 0;
            tmp[row + x] = sum > 0;
        }
    }
    std::vector<int> sum(static_cast<size_t>(w), 0);
    for (int y = 0; y < std::min(r, h); ++y) for (int x = 0; x < w; ++x) sum[x] += tmp[static_cast<size_t>(y) * w + x];
    for (int y = 0; y < h; ++y) {
        const size_t row = static_cast<size_t>(y) * w;
        if (y + r < h) for (int x = 0; x < w; ++x) sum[x] += tmp[row + static_cast<size_t>(r) * w + x];
        if (y - r - 1 >= 0) for (int x = 0; x < w; ++x) sum[x] -= tmp[row - static_cast<size_t>(r + 1) * w + x];
        for (int x = 0; x < w; ++x) out[row + x] = sum[x] > 0;
    }
    return out;
}

/** Fecho morfológico: dilatar e depois erodir (erodir = dilatar o complemento). Não engrossa as linhas. */
inline std::vector<uint8_t> closeGaps(const std::vector<uint8_t>& src, int w, int h, int r) {
    std::vector<uint8_t> inv = dilate(src, w, h, r);
    for (auto& v : inv) v = !v;
    std::vector<uint8_t> out = dilate(inv, w, h, r);
    for (size_t i = 0; i < src.size(); ++i) out[i] = src[i] || !out[i];
    return out;
}

inline int differ(uint32_t a, uint32_t b) {
    if ((a >> 24) == 0 && (b >> 24) == 0) return 0;
    int d = 0;
    for (int s = 0; s < 32; s += 8) d += std::abs(static_cast<int>((a >> s) & 0xFF) - static_cast<int>((b >> s) & 0xFF));
    return d;
}

class Pour {
public:
    Pour(const Ground& g, const FillParams& P) : g_(g), P_(P), w_(g.w), h_(g.h), n_(g.size()), wall_(n_) {
        for (size_t i = 0; i < n_; ++i) wall_[i] = g.ink[i] > P.inkAlpha || (!g.axis.empty() && g.axis[i]);
    }

    std::vector<uint8_t> run(int sx, int sy, FillDetail* detail) {
        FillDetail own;
        FillDetail& d = detail ? *detail : own;
        d = FillDetail{};
        std::vector<uint8_t> axis = g_.axis.empty() ? std::vector<uint8_t>(n_, 0) : g_.axis;
        int seed = seedNear(sy * w_ + sx, axis, &d.onInk);
        if (seed < 0) return {};
        Region first = flood(seed, wall_);
        std::vector<uint8_t> done;
        if (first.edge && !g_.joins.empty()) {  // a cor saiu para a folha: as pontas por ligar são linha
            std::vector<uint8_t> shut = wall_, spine = axis;
            for (const int32_t i : g_.joins) shut[static_cast<size_t>(i)] = spine[static_cast<size_t>(i)] = 1;
            const int from = shut[static_cast<size_t>(seed)] ? -1 : seed;
            if (from >= 0) {
                Region r = flood(from, shut);
                if (!r.edge) { d.closed = true; done = finish(r.in, shut, spine); axis.swap(spine); }
            }
        }
        for (const int gap : {4, 12, 24}) {
            if (!done.empty() || !first.edge) break;
            const bool wide = static_cast<float>(first.count) > 0.85f * static_cast<float>(n_);
            if (gap > 4 && !wide) break;
            const std::vector<uint8_t> shut = closeGaps(wall_, w_, h_, gap);
            const int from = opening(seed, shut, gap * 2);
            if (from < 0) continue;
            Region r = flood(from, shut);
            if (!r.edge && r.count > 12) done = finish(r.in, shut, axis);
        }
        if (done.empty()) done = finish(first.in, wall_, axis);
        d.axis = std::move(axis);
        if (detail) d.mask = done;
        return done;
    }

private:
    struct Region { std::vector<uint8_t> in; size_t count = 0; bool edge = false; };

    uint32_t paintAt(size_t i) const { return g_.paint.empty() ? 0u : g_.paint[i]; }
    template <class F> void around(int i, F f) const {
        const int x = i % w_;
        if (x > 0) f(i - 1);
        if (x < w_ - 1) f(i + 1);
        if (i >= w_) f(i - w_);
        if (i + w_ < static_cast<int>(n_)) f(i + w_);
    }

    /** Inundação de 4 vizinhos às linhas inteiras: [can](i) diz por onde passa, [take](x0, x1, y) fica com elas (e tem de fazer can dar não). */
    template <class Can, class Take> void spill(int from, Can can, Take take) const {
        std::vector<int> stack{from};
        while (!stack.empty()) {
            const int i = stack.back();
            stack.pop_back();
            if (!can(i)) continue;
            const int y = i / w_, row = y * w_;
            int a = i, b = i;
            while (a > row && can(a - 1)) --a;
            while (b < row + w_ - 1 && can(b + 1)) ++b;
            take(a - row, b - row, y);
            for (const int next : {-w_, w_}) {
                if (next < 0 ? y == 0 : y == h_ - 1) continue;
                bool on = false;
                for (int k = a + next; k <= b + next; ++k) { const bool now = can(k); if (now && !on) stack.push_back(k); on = now; }
            }
        }
    }

    /** A região livre ligada a [from], sem sair da mesma pintura. */
    Region flood(int from, const std::vector<uint8_t>& wall) const {
        Region r;
        r.in.assign(n_, 0);
        const uint32_t tone = paintAt(static_cast<size_t>(from));
        const uint32_t* const paint = g_.paint.empty() ? nullptr : g_.paint.data();
        const uint8_t* const shut = wall.data();
        uint8_t* const in = r.in.data();
        spill(from, [&](int i) { return !shut[i] && !in[i] && (!paint || paint[i] == tone || differ(paint[i], tone) <= P_.colorTolerance); }, [&](int x0, int x1, int y) {
            std::fill(in + y * w_ + x0, in + y * w_ + x1 + 1, uint8_t{1});
            r.count += static_cast<size_t>(x1 - x0 + 1);
            r.edge = r.edge || x0 == 0 || x1 == w_ - 1 || y == 0 || y == h_ - 1;
        });
        return r;
    }

    /** Um grão de papel dentro da tinta, e não uma região. */
    bool speck(int from) const {
        std::vector<int> list{from};
        std::vector<int> seen{from};
        const uint32_t tone = paintAt(static_cast<size_t>(from));
        bool inside = !g_.body.empty();
        for (size_t k = 0; k < list.size(); ++k) {
            const int i = list[k];
            inside = inside && g_.body[static_cast<size_t>(i)];
            if (list.size() > 12 && !inside) return false;
            if (list.size() > 4000) return false;
            around(i, [&](int j) {
                if (wall_[static_cast<size_t>(j)] || differ(paintAt(static_cast<size_t>(j)), tone) > P_.colorTolerance) return;
                if (list.size() <= 64 ? std::find(list.begin(), list.end(), j) != list.end() : !std::binary_search(seen.begin(), seen.end(), j) ? false : true) return;
                list.push_back(j);
                if (list.size() == 65) { seen = list; std::sort(seen.begin(), seen.end()); }
                else if (list.size() > 65) seen.insert(std::lower_bound(seen.begin(), seen.end(), j), j);
            });
        }
        return true;
    }

    /** De onde se parte: o sítio do toque ou, em cima da tinta, a região mais perto desse lado do eixo. */
    int seedNear(int at, const std::vector<uint8_t>& axis, bool* onInk) const {
        if (!wall_[static_cast<size_t>(at)] && !speck(at)) return at;
        const bool solid = g_.ink[static_cast<size_t>(at)] >= P_.solid;
        std::vector<uint8_t> seen(n_, 0), tried(n_, 0);
        int grain = -1;
        for (const bool cross : {false, true}) {
            std::vector<int> now{at}, next;
            std::fill(seen.begin(), seen.end(), 0);
            seen[static_cast<size_t>(at)] = 1;
            for (int d = 0; !now.empty() && (!solid || d <= P_.reach); ++d) {
                next.clear();
                for (const int i : now) {
                    const size_t k = static_cast<size_t>(i);
                    if (!wall_[k] && !tried[k]) { if (!speck(i)) return i; tried[k] = 1; if (grain < 0) grain = i; }
                    if (axis[k] && !cross && i != at) continue;
                    around(i, [&](int j) { if (!seen[static_cast<size_t>(j)]) { seen[static_cast<size_t>(j)] = 1; next.push_back(j); } });
                }
                now.swap(next);
            }
            if (grain >= 0 && !solid) return grain;  // deste lado da linha só há grão: a região é ele e a tinta à volta, nunca o lado de lá
        }
        *onInk = true;
        return -1;
    }

    /** O sítio mais perto de [seed], a direito pelo espaço livre, que o fecho não tapou. */
    int opening(int seed, const std::vector<uint8_t>& shut, int reach) const {
        if (!shut[static_cast<size_t>(seed)]) return seed;
        std::vector<uint8_t> seen(n_, 0);
        std::vector<int> now{seed}, next;
        seen[static_cast<size_t>(seed)] = 1;
        for (int d = 0; d < reach && !now.empty(); ++d) {
            next.clear();
            for (const int i : now) {
                if (!shut[static_cast<size_t>(i)]) return i;
                around(i, [&](int j) { if (!seen[static_cast<size_t>(j)] && !wall_[static_cast<size_t>(j)]) { seen[static_cast<size_t>(j)] = 1; next.push_back(j); } });
            }
            now.swap(next);
        }
        return -1;
    }

    /** Pertence a uma mancha de cor lisa (com pelo menos 3x3), e não à borda macia dela. */
    bool flat(size_t i) const {
        const int x = static_cast<int>(i) % w_, y = static_cast<int>(i) / w_;
        const uint32_t c = g_.paint[i];
        if (x > 0 && y > 0 && x < w_ - 1 && y < h_ - 1) {  // quase sempre: à volta é tudo igual
            const uint32_t* const p = &g_.paint[i];
            uint32_t odd = 0;
            for (const int row : {-w_, 0, w_}) odd |= (p[row - 1] ^ c) | (p[row] ^ c) | (p[row + 1] ^ c);
            if (!odd) return true;
        }
        const auto same = [&](int u, int v) { return u < 0 || v < 0 || u >= w_ || v >= h_ || differ(g_.paint[static_cast<size_t>(v) * w_ + u], c) <= P_.colorTolerance; };
        for (int cy = y - 1; cy <= y + 1; ++cy) for (int cx = x - 1; cx <= x + 1; ++cx) {
            bool all = true;
            for (int v = cy - 1; v <= cy + 1 && all; ++v) for (int u = cx - 1; u <= cx + 1; ++u) if (!same(u, v)) { all = false; break; }
            if (all) return true;
        }
        return false;
    }

    /** Da região livre [in] à máscara: reparte o que está debaixo das linhas. */
    std::vector<uint8_t> finish(const std::vector<uint8_t>& in, const std::vector<uint8_t>& shut, const std::vector<uint8_t>& axis) const {
        enum : uint8_t { kLine = 0, kMine = 1, kOther = 2, kLoose = 3 };
        std::vector<uint8_t> own(n_, kLine);
        uint32_t tone = 0;
        for (size_t i = 0; i < n_; ++i) if (in[i]) { tone = paintAt(i); break; }
        for (size_t i = 0; i < n_; ++i) {
            if (in[i]) { own[i] = kMine; continue; }
            if (shut[i]) continue;
            own[i] = kLoose;
            if (g_.paint.empty() || g_.paint[i] == tone || differ(g_.paint[i], tone) <= P_.colorTolerance) continue;
            if (!flat(i)) own[i] = kLine;  // a borda macia de outra pintura
        }
        // as outras regiões; os grãos e as tiras ficam como linha
        const size_t cap = std::max<size_t>(400, n_ / 4000);
        std::vector<int> all;
        for (size_t s = 0; s < n_; ++s) {
            if (own[s] != kLoose) continue;
            all.clear();
            size_t count = 0, grain = 0;
            bool plain = true;
            const bool rough = !g_.body.empty();
            spill(static_cast<int>(s), [&](int i) { return own[static_cast<size_t>(i)] == kLoose; }, [&](int x0, int x1, int y) {
                for (int i = y * w_ + x0; i <= y * w_ + x1; ++i) {
                    const size_t k = static_cast<size_t>(i);
                    own[k] = kOther;
                    ++count;
                    grain += rough && g_.body[k];
                    if (!plain || (count > cap && grain * 2 < count)) continue;  // grande de mais: é uma região
                    plain = differ(paintAt(k), tone) <= P_.colorTolerance;
                    all.push_back(i);
                }
            });
            const bool inside = rough && grain * 2 >= count;
            if (!plain || (count > cap && !inside) || all.size() < count) continue;
            size_t edge = 0;
            for (const int i : all) { int sides = 0; around(i, [&](int j) { sides += own[static_cast<size_t>(j)] == kOther; }); edge += sides < 4; }
            if (inside || count <= 12 || static_cast<float>(count) * 2.f / static_cast<float>(edge ? edge : 1) <= 2.5f) for (const int i : all) own[static_cast<size_t>(i)] = kLine;
        }
        // as duas avançam ao mesmo tempo, primeiro até ao eixo e depois pelo que sobrar; num empate ganha a que se pinta
        std::vector<int> mine, other, next;
        for (const bool cross : {false, true}) {
            // o que nenhuma alcançou está fechado por eixos: um cruzamento é de quem estiver perto, um espaço maior é uma forma por
            // pintar, mesmo que a tinta a cubra toda
            if (cross) for (size_t s = 0; s < n_; ++s) {
                if (own[s] != kLine || (axis[s] && shut[s])) continue;
                all.clear();
                spill(static_cast<int>(s), [&](int i) { const size_t k = static_cast<size_t>(i); return own[k] == kLine && !(axis[k] && shut[k]); }, [&](int x0, int x1, int y) {
                    for (int i = y * w_ + x0; i <= y * w_ + x1; ++i) { own[static_cast<size_t>(i)] = kLoose; all.push_back(i); }
                });
                if (all.size() > 400) for (const int i : all) own[static_cast<size_t>(i)] = kOther;
            }
            if (cross) for (uint8_t& v : own) if (v == kLoose) v = kLine;
            mine.clear(); other.clear();
            for (size_t i = 0; i < n_; ++i) {
                if (own[i] != kLine) continue;  // a partir das linhas, que são poucas
                around(static_cast<int>(i), [&](int j) {
                    const size_t k = static_cast<size_t>(j);
                    if (own[k] == kLine || (!cross && axis[k] && shut[k])) return;
                    (own[k] == kMine ? mine : other).push_back(j);
                });
            }
            while (!mine.empty() || !other.empty()) {
                for (const uint8_t who : {kMine, kOther}) {
                    std::vector<int>& now = who == kMine ? mine : other;
                    next.clear();
                    for (const int i : now) around(i, [&](int j) {
                        const size_t k = static_cast<size_t>(j);
                        if (own[k] != kLine) return;
                        own[k] = who;
                        if (cross || !axis[k]) next.push_back(j);
                    });
                    now.swap(next);
                }
            }
        }
        for (uint8_t& v : own) v = v == kMine;
        return own;
    }

    const Ground& g_;
    const FillParams P_;
    int w_, h_;
    size_t n_;
    std::vector<uint8_t> wall_;
};

}  // namespace fill_detail

/** A região que fica com a cor ao tocar em (sx, sy); vazia se não há onde. */
inline std::vector<uint8_t> computeFill(const Ground& g, int sx, int sy, const FillParams& P, FillDetail* detail = nullptr) {
    if (detail) *detail = FillDetail{};
    if (g.w <= 0 || g.h <= 0 || sx < 0 || sy < 0 || sx >= g.w || sy >= g.h || g.ink.size() != g.size()) return {};
    return fill_detail::Pour(g, P).run(sx, sy, detail);
}

/** O mesmo, sobre uma imagem de tinta sem geometria: toda a opacidade é parede. */
inline std::vector<uint8_t> computeFill(const uint32_t* px, int w, int h, int sx, int sy, const FillParams& P) {
    Ground g;
    g.w = w; g.h = h;
    if (w <= 0 || h <= 0) return {};
    g.ink.resize(g.size());
    for (size_t i = 0; i < g.ink.size(); ++i) g.ink[i] = static_cast<uint8_t>(px[i] >> 24);
    return computeFill(g, sx, sy, P);
}

}  // namespace studio
