// Ícones vetoriais em C++: lê um subconjunto de caminhos SVG (M L H V C S Q T A Z, maiúsculas e minúsculas), achata as curvas
// e desenha o traço com pontas e junções redondas sobre a máscara de cobertura de studio_raster (antialiasing de 4 sub-linhas).
// Os dados dos ícones (studio_icondata.hpp) vêm do conjunto Lucide (licença ISC, ver THIRD_PARTY/LUCIDE-LICENSE), grelha 24x24,
// traço 2, pontas redondas. Sem Compose, sem fontes de ícones, sem imagens: é só geometria, escala a qualquer tamanho.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "studio_raster.hpp"

namespace studio::icon {

struct Polyline {
    std::vector<float> xy;  // x0,y0,x1,y1...
    bool closed = false;
};

namespace detail {

inline bool isNum(char c) { return (c >= '0' && c <= '9') || c == '-' || c == '+' || c == '.'; }

struct Reader {
    const char* p;
    const char* e;
    void skip() { while (p < e && (*p == ' ' || *p == ',' || *p == '\n' || *p == '\t' || *p == '\r')) ++p; }
    bool more() { skip(); return p < e && (isNum(*p)); }
    bool number(float* v) {
        skip();
        if (p >= e || !isNum(*p)) return false;
        char* end = nullptr;
        *v = std::strtof(p, &end);
        if (end == p) return false;
        p = end;
        return true;
    }
    // Os sinalizadores do arco podem vir colados ("a2 2 0 011 1").
    bool flag(int* v) {
        skip();
        if (p >= e || (*p != '0' && *p != '1')) return false;
        *v = *p - '0';
        ++p;
        return true;
    }
};

inline void flattenCubic(std::vector<float>& o, float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, float tol) {
    const float d = std::fabs(x0 - x3) + std::fabs(y0 - y3) + std::fabs(x1 - x0) + std::fabs(y1 - y0) + std::fabs(x2 - x3) + std::fabs(y2 - y3);
    const int n = std::max(4, std::min(64, static_cast<int>(std::sqrt(d / tol) * 1.2f) + 2));
    for (int i = 1; i <= n; ++i) {
        const float t = static_cast<float>(i) / n, u = 1 - t;
        o.push_back(u * u * u * x0 + 3 * u * u * t * x1 + 3 * u * t * t * x2 + t * t * t * x3);
        o.push_back(u * u * u * y0 + 3 * u * u * t * y1 + 3 * u * t * t * y2 + t * t * t * y3);
    }
}

inline void flattenArc(std::vector<float>& o, float x0, float y0, float rx, float ry, float phiDeg, int fa, int fs, float x1, float y1, float tol) {
    if (x0 == x1 && y0 == y1) return;
    rx = std::fabs(rx); ry = std::fabs(ry);
    if (rx < 1e-6f || ry < 1e-6f) { o.push_back(x1); o.push_back(y1); return; }
    const float phi = phiDeg * 3.14159265f / 180.f, cp = std::cos(phi), sp = std::sin(phi);
    const float dx = (x0 - x1) * 0.5f, dy = (y0 - y1) * 0.5f;
    const float xp = cp * dx + sp * dy, yp = -sp * dx + cp * dy;
    float lam = (xp * xp) / (rx * rx) + (yp * yp) / (ry * ry);
    if (lam > 1.f) { const float s = std::sqrt(lam); rx *= s; ry *= s; }
    const float num = rx * rx * ry * ry - rx * rx * yp * yp - ry * ry * xp * xp;
    const float den = rx * rx * yp * yp + ry * ry * xp * xp;
    float co = den > 0 ? std::sqrt(std::max(0.f, num / den)) : 0.f;
    if (fa == fs) co = -co;
    const float cxp = co * rx * yp / ry, cyp = -co * ry * xp / rx;
    const float cx = cp * cxp - sp * cyp + (x0 + x1) * 0.5f, cy = sp * cxp + cp * cyp + (y0 + y1) * 0.5f;
    auto ang = [](float ux, float uy, float vx, float vy) {
        const float a = std::atan2(ux * vy - uy * vx, ux * vx + uy * vy);
        return a;
    };
    const float th1 = ang(1, 0, (xp - cxp) / rx, (yp - cyp) / ry);
    float dth = ang((xp - cxp) / rx, (yp - cyp) / ry, (-xp - cxp) / rx, (-yp - cyp) / ry);
    if (!fs && dth > 0) dth -= 6.2831853f;
    if (fs && dth < 0) dth += 6.2831853f;
    const float r = std::max(rx, ry);
    const int n = std::max(4, std::min(96, static_cast<int>(std::fabs(dth) * std::sqrt(r / tol) * 0.9f) + 2));
    for (int i = 1; i <= n; ++i) {
        const float a = th1 + dth * i / n;
        const float ex = rx * std::cos(a), ey = ry * std::sin(a);
        o.push_back(cp * ex - sp * ey + cx);
        o.push_back(sp * ex + cp * ey + cy);
    }
    o[o.size() - 2] = x1; o[o.size() - 1] = y1;
}

}  // namespace detail

/** Caminho SVG -> polilinhas (coordenadas da grelha original). tol = erro máximo de achatamento. */
inline std::vector<Polyline> parse(const char* d, float tol = 0.02f) {
    std::vector<Polyline> out;
    detail::Reader R{d, d + std::strlen(d)};
    Polyline cur;
    float cx = 0, cy = 0, sx = 0, sy = 0, lcx = 0, lcy = 0;  // ponto atual, início do subcaminho, último controlo
    char cmd = 0, prev = 0;
    auto flush = [&]() { if (cur.xy.size() >= 2) out.push_back(std::move(cur)); cur = Polyline{}; };
    auto moveTo = [&](float x, float y) { flush(); cur.xy = {x, y}; cx = sx = x; cy = sy = y; };
    auto lineTo = [&](float x, float y) { if (cur.xy.empty()) cur.xy = {cx, cy}; cur.xy.push_back(x); cur.xy.push_back(y); cx = x; cy = y; };
    for (;;) {
        R.skip();
        if (R.p >= R.e) break;
        if ((*R.p >= 'a' && *R.p <= 'z') || (*R.p >= 'A' && *R.p <= 'Z')) { cmd = *R.p++; }
        else if (!cmd) break;
        else if (cmd == 'M') cmd = 'L';
        else if (cmd == 'm') cmd = 'l';
        const bool rel = cmd >= 'a';
        const char C = rel ? static_cast<char>(cmd - 32) : cmd;
        const float ox = rel ? cx : 0, oy = rel ? cy : 0;
        float a[7];
        if (C == 'Z') {
            cur.closed = true;
            const float ex = sx, ey = sy;
            flush();
            cx = ex; cy = ey;
            prev = 'Z';
            continue;
        }
        if (C == 'M') { if (!R.number(&a[0]) || !R.number(&a[1])) break; moveTo(ox + a[0], oy + a[1]); }
        else if (C == 'L') { if (!R.number(&a[0]) || !R.number(&a[1])) break; lineTo(ox + a[0], oy + a[1]); }
        else if (C == 'H') { if (!R.number(&a[0])) break; lineTo(ox + a[0], cy); }
        else if (C == 'V') { if (!R.number(&a[0])) break; lineTo(cx, oy + a[0]); }
        else if (C == 'C') {
            for (int i = 0; i < 6; ++i) if (!R.number(&a[i])) return out;
            if (cur.xy.empty()) cur.xy = {cx, cy};
            detail::flattenCubic(cur.xy, cx, cy, ox + a[0], oy + a[1], ox + a[2], oy + a[3], ox + a[4], oy + a[5], tol);
            lcx = ox + a[2]; lcy = oy + a[3]; cx = ox + a[4]; cy = oy + a[5];
        } else if (C == 'S') {
            for (int i = 0; i < 4; ++i) if (!R.number(&a[i])) return out;
            const bool pc = prev == 'C' || prev == 'S';
            const float x1 = pc ? 2 * cx - lcx : cx, y1 = pc ? 2 * cy - lcy : cy;
            if (cur.xy.empty()) cur.xy = {cx, cy};
            detail::flattenCubic(cur.xy, cx, cy, x1, y1, ox + a[0], oy + a[1], ox + a[2], oy + a[3], tol);
            lcx = ox + a[0]; lcy = oy + a[1]; cx = ox + a[2]; cy = oy + a[3];
        } else if (C == 'Q' || C == 'T') {
            float x1, y1;
            if (C == 'Q') {
                for (int i = 0; i < 4; ++i) if (!R.number(&a[i])) return out;
                x1 = ox + a[0]; y1 = oy + a[1];
            } else {
                for (int i = 2; i < 4; ++i) if (!R.number(&a[i])) return out;
                const bool pq = prev == 'Q' || prev == 'T';
                x1 = pq ? 2 * cx - lcx : cx; y1 = pq ? 2 * cy - lcy : cy;
                a[2] = a[2]; a[3] = a[3];
            }
            const float ex = (C == 'Q') ? ox + a[2] : ox + a[2], ey = (C == 'Q') ? oy + a[3] : oy + a[3];
            if (cur.xy.empty()) cur.xy = {cx, cy};
            detail::flattenCubic(cur.xy, cx, cy, cx + 2.f / 3 * (x1 - cx), cy + 2.f / 3 * (y1 - cy), ex + 2.f / 3 * (x1 - ex), ey + 2.f / 3 * (y1 - ey), ex, ey, tol);
            lcx = x1; lcy = y1; cx = ex; cy = ey;
        } else if (C == 'A') {
            int fa, fs;
            if (!R.number(&a[0]) || !R.number(&a[1]) || !R.number(&a[2]) || !R.flag(&fa) || !R.flag(&fs) || !R.number(&a[5]) || !R.number(&a[6])) return out;
            if (cur.xy.empty()) cur.xy = {cx, cy};
            detail::flattenArc(cur.xy, cx, cy, a[0], a[1], a[2], fa, fs, ox + a[5], oy + a[6], tol);
            cx = ox + a[5]; cy = oy + a[6];
        } else break;
        prev = C;
    }
    flush();
    return out;
}

/** Máscara de cobertura de um caminho com traço redondo. Escala = píxeis por unidade da grelha. */
inline void strokePolys(const std::vector<Polyline>& pls, float ox, float oy, float scale, float halfW, std::vector<float>* polys) {
    auto add = [&](const float* q, int n) {
        float area = 0;
        for (int i = 0; i < n; ++i) { const int j = (i + 1) % n; area += q[2 * i] * q[2 * j + 1] - q[2 * j] * q[2 * i + 1]; }
        polys->push_back(static_cast<float>(n));
        if (area >= 0) for (int i = 0; i < 2 * n; ++i) polys->push_back(q[i]);
        else for (int i = n - 1; i >= 0; --i) { polys->push_back(q[2 * i]); polys->push_back(q[2 * i + 1]); }
    };
    auto disc = [&](float x, float y) {
        const int n = std::max(10, std::min(48, static_cast<int>(halfW * 3.f) + 10));
        std::vector<float> q(2 * n);
        for (int i = 0; i < n; ++i) { const float a = 6.2831853f * i / n; q[2 * i] = x + halfW * std::cos(a); q[2 * i + 1] = y + halfW * std::sin(a); }
        add(q.data(), n);
    };
    for (const Polyline& pl : pls) {
        const size_t n = pl.xy.size() / 2;
        std::vector<float> P(pl.xy.size());
        for (size_t i = 0; i < n; ++i) { P[2 * i] = ox + scale * pl.xy[2 * i]; P[2 * i + 1] = oy + scale * pl.xy[2 * i + 1]; }
        const size_t segs = pl.closed ? n : n - 1;
        for (size_t i = 0; i < segs; ++i) {
            const size_t j = (i + 1) % n;
            const float x0 = P[2 * i], y0 = P[2 * i + 1], x1 = P[2 * j], y1 = P[2 * j + 1];
            const float dx = x1 - x0, dy = y1 - y0, L = std::hypot(dx, dy);
            if (L < 1e-5f) continue;
            const float nx = -dy / L * halfW, ny = dx / L * halfW;
            const float q[8] = {x0 + nx, y0 + ny, x1 + nx, y1 + ny, x1 - nx, y1 - ny, x0 - nx, y0 - ny};
            add(q, 4);
        }
        // junções e pontas redondas (só onde fazem falta: em curvas finas o quadrilátero já cobre)
        for (size_t i = 0; i < n; ++i) {
            if (!pl.closed && i != 0 && i + 1 != n) {
                const float ax = P[2 * i] - P[2 * (i - 1)], ay = P[2 * i + 1] - P[2 * (i - 1) + 1];
                const float bx = P[2 * (i + 1)] - P[2 * i], by = P[2 * (i + 1) + 1] - P[2 * i + 1];
                const float la = std::hypot(ax, ay), lb = std::hypot(bx, by);
                if (la > 1e-6f && lb > 1e-6f && (ax * bx + ay * by) / (la * lb) > 0.995f) continue;
            }
            disc(P[2 * i], P[2 * i + 1]);
        }
    }
}

/** Desenha vários caminhos (separados por '\n' ou vindos em lista) numa máscara. */
inline raster::Mask rasterize(const std::vector<std::vector<Polyline>>& paths, float ox, float oy, float scale, float strokeW, int maxW, int maxH) {
    std::vector<float> polys;
    for (const auto& p : paths) strokePolys(p, ox, oy, scale, strokeW * scale * 0.5f, &polys);
    return raster::fillNonZero(polys, maxW, maxH);
}

}  // namespace studio::icon

#include "studio_icondata.hpp"

namespace studio::icon {

/** Ícone completo numa máscara: (ox,oy) = canto superior esquerdo em píxeis, size = lado em píxeis. Traço em unidades da grelha. */
inline raster::Mask render(Id id, float ox, float oy, float size, float stroke = 2.f, int maxW = 1 << 14, int maxH = 1 << 14) {
    const Def& d = defs()[id];
    std::vector<std::vector<Polyline>> paths;
    const float scale = size / 24.f;
    for (const char* s : d.paths) {
        if (!s) break;
        paths.push_back(parse(s, 0.02f * (24.f / std::max(8.f, size)) * 6.f));
    }
    return rasterize(paths, ox, oy, scale, stroke, maxW, maxH);
}

}  // namespace studio::icon
