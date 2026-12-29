// O desenho dobrado pelos ossos (studio_bones.hpp), à resolução do ecrã.
//
// Uma imagem já pintada e depois torcida ficava mole de perto. Aqui cada osso pinta outra vez o seu bocado do desenho, já rodado e
// esticado como ele está: longe das juntas é tal e qual como se tivesse sido desenhado assim. Uma malha fina (quadradinhos de poucos
// píxeis) junta os bocados no ecrã; só nas juntas é que ela dobra a imagem, e aí por pouco. O bocado de um osso passa inteiro à frente
// dos ossos anteriores: um braço cruza o corpo com o seu enchimento e o seu contorno.
//
// Só contas: quem pinta é studio_gpu.hpp ou, sem GPU, studio_dpaint.hpp, e os dois a partir da mesma malha.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

#include "studio_bones.hpp"
#include "studio_xform.hpp"

namespace studio::flex {

/** Um bocado do desenho: pinta-se por [view], só dentro da caixa [x0, x1) x [y0, y1) da página. */
struct Look { Xform view; int x0 = 0, y0 = 0, x1 = 0, y1 = 0; };
/** Uma página do tamanho do ecrã, com os bocados lado a lado, e os triângulos que os levam ao sítio: x, y no ecrã e u, v na página. */
struct Page { std::vector<Look> looks; std::vector<float> tri; };

constexpr float kCell = 14.f;     // píxeis do ecrã
constexpr int kMostCells = 12000;

namespace detail {
struct Cell { float p[16]; float u0, v0, u1, v1; };  // 4 cantos: x, y, u, v
struct Piece { size_t look; std::vector<Cell> cells; float u0, v0, u1, v1; };

inline void fit(Piece& p) {
    p.u0 = p.v0 = 1e30f; p.u1 = p.v1 = -1e30f;
    for (const Cell& c : p.cells) { p.u0 = std::min(p.u0, c.u0); p.v0 = std::min(p.v0, c.v0); p.u1 = std::max(p.u1, c.u1); p.v1 = std::max(p.v1, c.v1); }
}
/** Reparte um bocado maior do que a página. */
inline void split(Piece p, float w, float h, std::vector<Piece>* out) {
    fit(p);
    const bool wide = p.u1 - p.u0 > w, tall = p.v1 - p.v0 > h;
    if ((!wide && !tall) || p.cells.size() < 2) { out->push_back(std::move(p)); return; }
    const float mid = wide ? (p.u0 + p.u1) * 0.5f : (p.v0 + p.v1) * 0.5f;
    Piece a{p.look, {}, 0, 0, 0, 0}, b{p.look, {}, 0, 0, 0, 0};
    for (const Cell& c : p.cells) ((wide ? c.u0 + c.u1 : c.v0 + c.v1) * 0.5f < mid ? a : b).cells.push_back(c);
    if (a.cells.empty() || b.cells.empty()) { out->push_back(std::move(p)); return; }
    split(std::move(a), w, h, out);
    split(std::move(b), w, h, out);
}
}  // namespace detail

/** [box]: o que há no desenho, na folha (x0, y0, x1, y1); [view]: por onde se vê a camada num ecrã de [w] x [h]. */
inline std::vector<Page> pages(const bones::Skin& skin, const Xform& view, const float box[4], int w, int h) {
    using detail::Cell;
    using detail::Piece;
    std::vector<Page> out;
    const float W = static_cast<float>(w), H = static_cast<float>(h), side = std::max(box[2] - box[0], box[3] - box[1]) / 24.f;
    if (!(side > 0.f) || !skin.size() || w < 8 || h < 8) return out;
    // 1. os quadrados grandes que se vêem
    const int nx = std::max(1, static_cast<int>(std::ceil((box[2] - box[0]) / side))), ny = std::max(1, static_cast<int>(std::ceil((box[3] - box[1]) / side)));
    std::vector<std::pair<int, int>> big;
    float most = 0.f;
    for (int j = 0; j < ny; ++j) for (int i = 0; i < nx; ++i) {
        float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
        for (int k = 0; k < 9; ++k) {
            float x, y;
            skin.apply(box[0] + side * (static_cast<float>(i) + 0.5f * static_cast<float>(k % 3)), box[1] + side * (static_cast<float>(j) + 0.5f * static_cast<float>(k / 3)), &x, &y);
            view.apply(x, y, &x, &y);
            x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y);
        }
        const float size = std::max(x1 - x0, y1 - y0), more = size * 0.35f;
        if (x1 + more < 0.f || y1 + more < 0.f || x0 - more > W || y0 - more > H) continue;
        big.push_back({i, j});
        most = std::max(most, size);
    }
    if (big.empty()) return out;
    const int most_k = std::max(1, static_cast<int>(std::sqrt(static_cast<float>(kMostCells) / static_cast<float>(big.size()))));
    const int k = std::max(1, std::min(most_k, static_cast<int>(std::ceil(most / kCell))));
    const float step = side / static_cast<float>(k);

    // 2. os pequenos: cada canto calcula-se do seu número, para ser o mesmo em todos os que o têm
    //    Onde a malha estica o desenho, o bocado pinta-se já maior, para nunca se aumentar uma imagem: cada osso tem um bocado por cada
    //    tamanho de que precise, de raiz de 2 em raiz de 2.
    constexpr int kSizes = 13, kSame = 6;  // de 1/8 a 8 vezes
    const bool stretchy = skin.net() != nullptr;
    const size_t looks = skin.size() * static_cast<size_t>(stretchy ? kSizes : 1);
    const float zoom = 1.f / std::max(1e-6f, view.growth(0.f, 0.f) * step);
    std::vector<Xform> through(looks);
    for (size_t b = 0; b < skin.size(); ++b) {
        const Xform alone = view.after(skin.alone(b));
        if (!stretchy) { through[b] = alone; continue; }
        for (int s = 0; s < kSizes; ++s) through[b * kSizes + static_cast<size_t>(s)] = s == kSame ? alone : Xform::around(0.f, 0.f, std::pow(2.f, static_cast<float>(s - kSame) * 0.5f), 0.f).after(alone);
    }
    std::vector<Piece> all(looks);
    for (size_t b = 0; b < all.size(); ++b) all[b].look = b;
    std::vector<float> at(static_cast<size_t>(k + 1) * static_cast<size_t>(k + 1) * 4);
    for (const auto& [i, j] : big) {
        for (int y = 0; y <= k; ++y) for (int x = 0; x <= k; ++x) {
            float* q = &at[static_cast<size_t>(y * (k + 1) + x) * 4];
            q[2] = box[0] + static_cast<float>(i * k + x) * step;
            q[3] = box[1] + static_cast<float>(j * k + y) * step;
            skin.apply(q[2], q[3], &q[0], &q[1]);
            view.apply(q[0], q[1], &q[0], &q[1]);
        }
        for (int y = 0; y < k; ++y) for (int x = 0; x < k; ++x) {
            const float* c[4] = {&at[static_cast<size_t>(y * (k + 1) + x) * 4], &at[static_cast<size_t>(y * (k + 1) + x + 1) * 4],
                                 &at[static_cast<size_t>((y + 1) * (k + 1) + x + 1) * 4], &at[static_cast<size_t>((y + 1) * (k + 1) + x) * 4]};
            float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
            for (const float* q : c) { x0 = std::min(x0, q[0]); x1 = std::max(x1, q[0]); y0 = std::min(y0, q[1]); y1 = std::max(y1, q[1]); }
            if (x1 <= 0.f || y1 <= 0.f || x0 >= W || y0 >= H) continue;
            float mx, my;
            size_t look = static_cast<size_t>(skin.apply((c[0][2] + c[2][2]) * 0.5f, (c[0][3] + c[2][3]) * 0.5f, &mx, &my));
            if (stretchy) {  // o lado que mais cresceu diz o tamanho
                const auto side2 = [&](int a, int b) { return std::hypot(c[a][0] - c[b][0], c[a][1] - c[b][1]); };
                const float grown = std::max({side2(0, 1), side2(1, 2), side2(2, 3), side2(3, 0), (side2(0, 2)) * 0.70710678f, side2(1, 3) * 0.70710678f}) * zoom;
                look = look * kSizes + static_cast<size_t>(std::max(0, std::min(kSizes - 1, kSame + static_cast<int>(std::ceil(std::log2(std::max(1e-3f, grown)) * 2.f - 0.06f)))));
            }
            Cell cell;
            cell.u0 = cell.v0 = 1e30f; cell.u1 = cell.v1 = -1e30f;
            float off = 0.f;
            for (int n = 0; n < 4; ++n) {
                float* q = &cell.p[n * 4];
                q[0] = c[n][0]; q[1] = c[n][1];
                through[look].apply(c[n][2], c[n][3], &q[2], &q[3]);
                cell.u0 = std::min(cell.u0, q[2]); cell.u1 = std::max(cell.u1, q[2]); cell.v0 = std::min(cell.v0, q[3]); cell.v1 = std::max(cell.v1, q[3]);
                off = std::max({off, std::fabs(q[2] - q[0]), std::fabs(q[3] - q[1])});
            }
            // do que sai do ecrã só faz falta o que a dobra puxa para dentro dele
            if (off < 0.5f) off = 0.f;
            cell.u0 = std::max(cell.u0, -off); cell.v0 = std::max(cell.v0, -off); cell.u1 = std::min(cell.u1, W + off); cell.v1 = std::min(cell.v1, H + off);
            if (cell.u1 <= cell.u0 || cell.v1 <= cell.v0) continue;
            all[look].cells.push_back(cell);
        }
    }

    // 3. arrumados em páginas, por ordem, com uma margem à volta de cada um
    std::vector<Piece> parts;
    for (Piece& p : all) if (!p.cells.empty()) detail::split(std::move(p), W, H, &parts);
    int px = 0, py = 0, row = 0;
    for (const Piece& p : parts) {
        const auto span = [](float a, float b, int room, int* from) {
            int lo = static_cast<int>(std::floor(a)), hi = static_cast<int>(std::ceil(b));
            for (int m = 0; m < 2; ++m) { if (hi - lo < room) --lo; if (hi - lo < room) ++hi; }
            *from = lo;
            return std::min(room, hi - lo);
        };
        int u, v;
        const int pw = span(p.u0, p.u1, w, &u), ph = span(p.v0, p.v1, h, &v);
        if (px + pw > w) { px = 0; py += row; row = 0; }
        if (out.empty() || py + ph > h) { out.emplace_back(); px = py = row = 0; }
        const float dx = static_cast<float>(px - u), dy = static_cast<float>(py - v);
        Page& page = out.back();
        page.looks.push_back({Xform::shift(dx, dy).after(through[p.look]), px, py, px + pw, py + ph});
        for (const Cell& c : p.cells) for (const int n : {0, 1, 2, 0, 2, 3}) {
            const float* q = &c.p[n * 4];
            page.tri.insert(page.tri.end(), {q[0], q[1], q[2] + dx, q[3] + dy});
        }
        px += pw;
        row = std::max(row, ph);
    }
    return out;
}

}  // namespace studio::flex
