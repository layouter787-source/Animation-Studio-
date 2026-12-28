// Borda suave do balde: a máscara em píxeis (studio_fill.hpp) é refinada em k×k células por píxel, só onde passa o eixo de um traço.
// Uma célula fica com a cor se, do lado do eixo em que ela está, o píxel mais perto também ficou. Assim a borda segue o eixo com
// precisão de 1/k de píxel, mesmo debaixo de uma linha de espessura 0,3, e uma linha solta no meio da região não deixa risco nenhum.
// Fora dos eixos vale a máscara. O resultado é uma máscara com unit = 1/k, que a pintura (render::paintFill) reduz a cobertura por
// píxel. Só C++ padrão.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

#include "studio_fill.hpp"

namespace studio::fillaa {

/** Um segmento do eixo de uma linha (coordenadas da folha) com as normais nos extremos (para decidir o lado perto das juntas). */
struct Seg {
    float ax, ay, bx, by;
    float nax, nay, nbx, nby;  // normal unitária em a e em b (média das normais dos segmentos vizinhos); (0,0) = extremidade da linha
    float half;                // meia espessura
};

/** Eixos das linhas: cada polilinha vira segmentos com normais de junta. [widths]: uma espessura por ponto, se não é sempre a mesma. */
inline void addPolyline(std::vector<Seg>& out, const float* xy, size_t n, float width, const float* widths = nullptr) {
    if (n < 2) return;
    std::vector<float> nx(n, 0.f), ny(n, 0.f);
    std::vector<float> sx(n - 1), sy(n - 1);  // normais dos segmentos
    std::vector<uint8_t> ok(n - 1, 0);
    for (size_t i = 0; i + 1 < n; ++i) {
        const float dx = xy[2 * i + 2] - xy[2 * i], dy = xy[2 * i + 3] - xy[2 * i + 1], l = std::hypot(dx, dy);
        if (l < 1e-5f) continue;
        sx[i] = -dy / l; sy[i] = dx / l; ok[i] = 1;
    }
    for (size_t i = 0; i < n; ++i) {
        float ax = 0, ay = 0;
        int c = 0;
        if (i > 0 && ok[i - 1]) { ax += sx[i - 1]; ay += sy[i - 1]; ++c; }
        if (i + 1 < n && ok[i]) { ax += sx[i]; ay += sy[i]; ++c; }
        const float l = std::hypot(ax, ay);
        if (c == 2 && l > 0.2f) { nx[i] = ax / l; ny[i] = ay / l; }          // junta: normal média
        else if (c == 1) { nx[i] = ax; ny[i] = ay; }                      // só um lado
    }
    for (size_t i = 0; i + 1 < n; ++i) {
        if (!ok[i]) continue;
        Seg s{xy[2 * i], xy[2 * i + 1], xy[2 * i + 2], xy[2 * i + 3], nx[i], ny[i], nx[i + 1], ny[i + 1], std::max(0.f, widths ? (widths[i] + widths[i + 1]) * 0.5f : width) * 0.5f};
        // extremidades da linha toda: sem normal (o lado ali não é fiável)
        if (i == 0) { s.nax = 0; s.nay = 0; }
        if (i + 2 == n) { s.nbx = 0; s.nby = 0; }
        out.push_back(s);
    }
}

/** Índice espacial dos segmentos (grelha de 16 px). */
class SegIndex {
public:
    SegIndex(const std::vector<Seg>& segs, int W, int H) : segs_(segs), gw_((W + 15) / 16), gh_((H + 15) / 16), cells_(static_cast<size_t>(gw_) * gh_) {
        for (size_t i = 0; i < segs.size(); ++i) {
            const Seg& s = segs[i];
            const float r = s.half + 2.f;
            const int x0 = std::max(0, static_cast<int>(std::floor((std::min(s.ax, s.bx) - r) / 16))), x1 = std::min(gw_ - 1, static_cast<int>(std::floor((std::max(s.ax, s.bx) + r) / 16)));
            const int y0 = std::max(0, static_cast<int>(std::floor((std::min(s.ay, s.by) - r) / 16))), y1 = std::min(gh_ - 1, static_cast<int>(std::floor((std::max(s.ay, s.by) + r) / 16)));
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x) cells_[static_cast<size_t>(y) * gw_ + x].push_back(static_cast<int>(i));
        }
    }
    /** Ponto mais perto do eixo: devolve false se não há segmento ao alcance. [dx, dy] = vetor do ponto do eixo até (px, py); [nx, ny] = normal ali (0,0 = não fiável). */
    bool nearest(float px, float py, float* dx, float* dy, float* nx, float* ny, float* half) const {
        const int gx = static_cast<int>(std::floor(px / 16)), gy = static_cast<int>(std::floor(py / 16));
        if (gx < 0 || gy < 0 || gx >= gw_ || gy >= gh_) return false;
        float best = 1e9f;
        bool found = false;
        for (int si : cells_[static_cast<size_t>(gy) * gw_ + gx]) {
            const Seg& s = segs_[static_cast<size_t>(si)];
            const float ex = s.bx - s.ax, ey = s.by - s.ay, l2 = ex * ex + ey * ey;
            float t = l2 > 0 ? ((px - s.ax) * ex + (py - s.ay) * ey) / l2 : 0.f;
            t = std::min(1.f, std::max(0.f, t));
            const float qx = s.ax + ex * t, qy = s.ay + ey * t;
            const float d2 = (px - qx) * (px - qx) + (py - qy) * (py - qy);
            if (d2 >= best) continue;
            best = d2;
            found = true;
            *dx = px - qx; *dy = py - qy;
            *half = s.half;
            if (t <= 0.f) { *nx = s.nax; *ny = s.nay; }
            else if (t >= 1.f) { *nx = s.nbx; *ny = s.nby; }
            else {
                float ux = s.nax * (1.f - t) + s.nbx * t, uy = s.nay * (1.f - t) + s.nby * t;
                if (s.nax == 0.f && s.nay == 0.f) { ux = ex; uy = ey; const float l = std::sqrt(l2); ux = -ey / l; uy = ex / l; }
                else if (s.nbx == 0.f && s.nby == 0.f) { const float l = std::sqrt(l2); ux = -ey / l; uy = ex / l; }
                const float l = std::hypot(ux, uy);
                *nx = l > 1e-6f ? ux / l : 0.f; *ny = l > 1e-6f ? uy / l : 0.f;
            }
        }
        return found;
    }
private:
    const std::vector<Seg>& segs_;
    int gw_, gh_;
    std::vector<std::vector<int>> cells_;
};

struct Params {
    int k = 3;               // células por píxel, em cada eixo (2..6)
    float overlap = 0.2f;    // quanto a região entra no lado de lá do eixo da linha, em píxeis
    float meet = 0.5f;       // o mesmo quando do outro lado já há pintura: as duas sobrepõem-se e não se vê papel entre elas
};

/**
 * Preenchimento com borda suave: [d] é o pormenor de computeFill; [segs] são os eixos das linhas (pode ser nulo); [paint] é o que já
 * estava pintado por baixo dos traços (pode vir vazio). Devolve os dados no formato de dfill::encode (x, y, w, h, bits da unidade,
 * corridas), em células de 1/k de píxel. Vazio se não há região.
 */
inline std::vector<int32_t> encode(const FillDetail& d, int W, int H, const std::vector<Seg>* segs = nullptr, const std::vector<uint32_t>& paint = {}, const Params& P = Params{}) {
    const size_t n = static_cast<size_t>(W) * H;
    if (W < 1 || H < 1 || d.mask.size() != n || d.axis.size() != n) return {};
    const int k = std::min(6, std::max(2, P.k));
    int x0 = W, y0 = H, x1 = -1, y1 = -1;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x)
            if (d.mask[static_cast<size_t>(y) * W + x]) { x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); }
    if (x1 < 0) return {};
    x0 = std::max(0, x0 - 1); y0 = std::max(0, y0 - 1); x1 = std::min(W - 1, x1 + 1); y1 = std::min(H - 1, y1 + 1);
    const int bw = x1 - x0 + 1, bh = y1 - y0 + 1;
    std::unique_ptr<SegIndex> index;
    if (segs && !segs->empty()) index.reset(new SegIndex(*segs, W, H));

    std::vector<int32_t> out = {x0 * k, y0 * k, bw * k, bh * k, 0};
    const float unit = 1.f / static_cast<float>(k);
    std::memcpy(&out[4], &unit, 4);
    bool on = false;
    int32_t run = 0;
    auto put = [&](bool v) {
        if (v == on) { ++run; return; }
        out.push_back(run);
        run = 1;
        on = v;
    };
    const auto spine = [&](int x, int y) {
        for (int yy = std::max(0, y - 1); yy <= std::min(H - 1, y + 1); ++yy)
            for (int xx = std::max(0, x - 1); xx <= std::min(W - 1, x + 1); ++xx) if (d.axis[static_cast<size_t>(yy) * W + xx]) return true;
        return false;
    };
    std::vector<uint8_t> kind(static_cast<size_t>(bw));
    std::vector<uint8_t> cells(static_cast<size_t>(bw) * k * k);
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            uint8_t& kd = kind[static_cast<size_t>(x - x0)];
            kd = d.mask[static_cast<size_t>(y) * W + x] ? 1 : 0;
            if (!index || !spine(x, y)) continue;
            // quem está à volta, sem contar o próprio eixo: a cor (1) ou não (0), e se lá já havia pintura
            struct Near { float x, y; bool mine, painted; } near[49];
            int count = 0, mine = 0;
            for (int yy = std::max(0, y - 3); yy <= std::min(H - 1, y + 3); ++yy)
                for (int xx = std::max(0, x - 3); xx <= std::min(W - 1, x + 3); ++xx) {
                    const size_t j = static_cast<size_t>(yy) * W + xx;
                    if (d.axis[j]) continue;
                    near[count] = {static_cast<float>(xx) + 0.5f, static_cast<float>(yy) + 0.5f, d.mask[j] != 0, !paint.empty() && (paint[j] >> 24) != 0};
                    mine += near[count++].mine;
                }
            if (!count) continue;
            if (mine == count || mine == 0) { kd = mine ? 1 : 0; continue; }
            uint8_t* cc = cells.data() + static_cast<size_t>(x - x0) * k * k;
            const uint8_t plain = kd;
            kd = 2;
            for (int cy = 0; cy < k; ++cy)
                for (int cx = 0; cx < k; ++cx) {
                    uint8_t& c = cc[cy * k + cx];
                    c = plain;
                    const float fx = x + (cx + 0.5f) / k, fy = y + (cy + 0.5f) / k;
                    float dx, dy, nx, ny, half;
                    if (!index->nearest(fx, fy, &dx, &dy, &nx, &ny, &half) || (nx == 0.f && ny == 0.f) || std::hypot(dx, dy) > 2.2f) continue;
                    const float side = dx * nx + dy * ny;
                    const Near *here = nullptr, *there = nullptr;
                    float a = 1e9f, b = 1e9f;
                    for (int i = 0; i < count; ++i) {
                        const Near& q = near[i];
                        const float s = (q.x - (fx - dx)) * nx + (q.y - (fy - dy)) * ny;
                        if (std::fabs(s) < 0.25f) continue;
                        const float far = (q.x - fx) * (q.x - fx) + (q.y - fy) * (q.y - fy);
                        if (s * side >= 0.f) { if (far < a) { a = far; here = &q; } } else if (far < b) { b = far; there = &q; }
                    }
                    if (here) c = here->mine;
                    if (!c && there && there->mine && std::fabs(side) < (here && here->painted ? P.meet : P.overlap)) c = 1;
                }
        }
        for (int cy = 0; cy < k; ++cy)
            for (int x = 0; x < bw; ++x) {
                const uint8_t kd = kind[static_cast<size_t>(x)];
                if (kd == 2) {
                    const uint8_t* cc = cells.data() + static_cast<size_t>(x) * k * k + cy * k;
                    for (int cx = 0; cx < k; ++cx) put(cc[cx] != 0);
                } else {
                    for (int cx = 0; cx < k; ++cx) put(kd == 1);
                }
            }
    }
    out.push_back(run);
    for (size_t i = 6; i < out.size(); i += 2) if (out[i] > 0) return out;
    return {};
}

}  // namespace studio::fillaa
