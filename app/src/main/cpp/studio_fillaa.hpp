// Borda suave do balde: a região calculada à resolução da folha (inundação, sem vazar) é refinada em k×k células por píxel.
// Os píxeis livres da região ficam cheios. Os píxeis de parede (a tinta) repartem-se célula a célula usando a GEOMETRIA do traço:
// uma célula entra na região se está do mesmo lado do eixo da linha que a região (com uma sobreposição minúscula, para nunca
// ficar um fio sem cor). A borda segue o eixo da linha com precisão de 1/k de píxel, sem os degraus de um píxel de parede,
// mesmo debaixo de uma linha de espessura 0,3. Onde não há geometria que explique a parede (imagens, junções) usa-se a máscara
// em píxeis. O resultado é uma máscara com unit = 1/k, que a pintura (render::paintFill) reduz a cobertura por píxel. Só C++ padrão.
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
    float growCap = 24.f;    // até onde a região pode entrar debaixo de uma linha, em píxeis
};


/**
 * Preenchimento com borda suave: [d] é o pormenor de computeFill; [segs] são os eixos das linhas (pode ser nulo). Devolve os dados
 * no formato de dfill::encode (x, y, w, h, bits da unidade, corridas), em células de 1/k de píxel. Vazio se não há região.
 */
inline std::vector<int32_t> encode(const FillDetail& d, int W, int H, const std::vector<Seg>* segs = nullptr, const Params& P = Params{}) {
    const size_t n = static_cast<size_t>(W) * H;
    if (W < 1 || H < 1 || d.mask.size() != n || d.visited.size() != n || d.barrier.size() != n) return {};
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
    // pixel mais perto da região (centro) para saber de que lado da linha ela está
    auto regionSide = [&](int x, int y, float* qx, float* qy) {
        for (int r = 1; r <= 3; ++r) {
            float bestD = 1e9f;
            bool found = false;
            for (int yy = std::max(0, y - r); yy <= std::min(H - 1, y + r); ++yy)
                for (int xx = std::max(0, x - r); xx <= std::min(W - 1, x + r); ++xx) {
                    if (!d.visited[static_cast<size_t>(yy) * W + xx]) continue;
                    const float dd = static_cast<float>((xx - x) * (xx - x) + (yy - y) * (yy - y));
                    if (dd < bestD) { bestD = dd; *qx = xx + 0.5f; *qy = yy + 0.5f; found = true; }
                }
            if (found) return true;
        }
        return false;
    };
    std::vector<uint8_t> kind(static_cast<size_t>(bw));
    std::vector<uint8_t> cells(static_cast<size_t>(bw) * k * k);
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            const size_t i = static_cast<size_t>(y) * W + x;
            uint8_t& kd = kind[static_cast<size_t>(x - x0)];
            if (d.visited[i]) { kd = 1; continue; }
            if (!d.barrier[i]) { kd = 0; continue; }
            const uint8_t fallback = d.mask[i] ? 1 : 0;  // sem geometria: a decisão em píxeis
            // parede ao lado da região: se há geometria que a explica, a borda segue o eixo da linha (mesmo que o píxel inteiro fosse para a vizinha)
            float qx = 0, qy = 0;
            if (!index || !regionSide(x, y, &qx, &qy)) { kd = fallback; continue; }
            if (!d.mask[i]) {
                // parede que a máscara não deu à região: só se toca nela (a meia-linha de cá do eixo)
                bool touch = false;
                for (int yy = std::max(0, y - 1); yy <= std::min(H - 1, y + 1) && !touch; ++yy)
                    for (int xx = std::max(0, x - 1); xx <= std::min(W - 1, x + 1); ++xx)
                        if (d.visited[static_cast<size_t>(yy) * W + xx]) { touch = true; break; }
                if (!touch) { kd = 0; continue; }
            }
            uint8_t* cc = cells.data() + static_cast<size_t>(x - x0) * k * k;
            bool usable = true;
            for (int cy = 0; cy < k && usable; ++cy)
                for (int cx = 0; cx < k; ++cx) {
                    const float fx = x + (cx + 0.5f) / k, fy = y + (cy + 0.5f) / k;
                    float dx, dy, nx, ny, half;
                    if (!index->nearest(fx, fy, &dx, &dy, &nx, &ny, &half) || (nx == 0.f && ny == 0.f) || std::hypot(dx, dy) > half + 1.5f) { usable = false; break; }
                    // lado da região em relação ao mesmo ponto do eixo
                    const float sideQ = (qx - (fx - dx)) * nx + (qy - (fy - dy)) * ny;
                    if (std::fabs(sideQ) < 0.25f) { usable = false; break; }
                    const float sideC = dx * nx + dy * ny;
                    cc[cy * k + cx] = (sideC * sideQ > 0.f || std::fabs(sideC) < P.overlap) ? 1 : 0;
                }
            kd = usable ? 2 : fallback;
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
    bool any = false;
    for (size_t i = 5; i < out.size(); ++i) if ((i - 5) % 2 == 1 && out[i] > 0) { any = true; break; }
    if (!any) return {};
    return out;
}

}  // namespace studio::fillaa
