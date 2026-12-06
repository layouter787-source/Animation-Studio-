// Ferramenta Mesh (deformação por malha de triângulos), estilo dos tutoriais: Draw Mesh (contorno à mão), Generate Mesh
// (automática a partir do desenho, com "Point Spacing"), Smudge Mesh (arrastar pontos com tamanho/força), Cut Mesh (cortar).
// A malha guarda posições de repouso e posições atuais; keyframes de malha por frame (interpolados) alimentam o motor
// híbrido (um frame com malha conta como pose). Tudo em C++; a UI só envia toques e desenha o resultado.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace studio::mesh {

struct P { float x = 0, y = 0; };
struct Tri { int a, b, c; };

inline float cross(P a, P b, P c) { return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x); }

/** Delaunay (Bowyer-Watson). O(n^2) no pior caso: chega para centenas de pontos de uma malha de personagem. */
inline std::vector<Tri> delaunay(const std::vector<P>& pts) {
    const int n = static_cast<int>(pts.size());
    std::vector<Tri> out;
    if (n < 3) return out;
    float minx = pts[0].x, miny = pts[0].y, maxx = minx, maxy = miny;
    for (const P& p : pts) { minx = std::min(minx, p.x); miny = std::min(miny, p.y); maxx = std::max(maxx, p.x); maxy = std::max(maxy, p.y); }
    const float d = std::max(maxx - minx, maxy - miny) * 20.f + 10.f, mx = (minx + maxx) / 2, my = (miny + maxy) / 2;
    std::vector<P> v = pts;
    v.push_back({mx - d, my - d}); v.push_back({mx + d, my - d}); v.push_back({mx, my + d});
    std::vector<Tri> tris{{n, n + 1, n + 2}};
    auto inCircle = [&](const Tri& t, P p) {
        P a = v[t.a], b = v[t.b], c = v[t.c];
        if (cross(a, b, c) < 0) std::swap(b, c);
        const double ax = a.x - p.x, ay = a.y - p.y, bx = b.x - p.x, by = b.y - p.y, cx = c.x - p.x, cy = c.y - p.y;
        const double det = (ax * ax + ay * ay) * (bx * cy - cx * by) - (bx * bx + by * by) * (ax * cy - cx * ay) + (cx * cx + cy * cy) * (ax * by - bx * ay);
        return det > 1e-9;
    };
    for (int i = 0; i < n; ++i) {
        std::vector<Tri> keep;
        std::map<std::pair<int, int>, int> edges;
        for (const Tri& t : tris) {
            if (inCircle(t, v[i])) {
                const int e[3][2] = {{t.a, t.b}, {t.b, t.c}, {t.c, t.a}};
                for (auto& ed : e) ++edges[{std::min(ed[0], ed[1]), std::max(ed[0], ed[1])}];
            } else keep.push_back(t);
        }
        for (const auto& [e, cnt] : edges) if (cnt == 1) keep.push_back({e.first, e.second, i});
        tris.swap(keep);
    }
    for (const Tri& t : tris) if (t.a < n && t.b < n && t.c < n && std::fabs(cross(pts[t.a], pts[t.b], pts[t.c])) > 1e-4f) out.push_back(t);
    return out;
}

/** Ponto dentro de polígono (par-ímpar). */
inline bool inPoly(const std::vector<P>& poly, float x, float y) {
    bool in = false;
    for (size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++)
        if (((poly[i].y > y) != (poly[j].y > y)) && (x < (poly[j].x - poly[i].x) * (y - poly[i].y) / (poly[j].y - poly[i].y) + poly[i].x)) in = !in;
    return in;
}

/** Amostragem bilinear de ARGB, com as cores pesadas pelo alfa (sem bordas escuras nas margens transparentes). */
inline uint32_t sampleBilinear(const uint32_t* src, int w, int h, float fx, float fy) {
    const int x0 = static_cast<int>(std::floor(fx)), y0 = static_cast<int>(std::floor(fy));
    const float tx = fx - x0, ty = fy - y0;
    float a = 0, r = 0, g = 0, b = 0;
    for (int j = 0; j < 2; ++j)
        for (int i = 0; i < 2; ++i) {
            const int xx = std::min(w - 1, std::max(0, x0 + i)), yy = std::min(h - 1, std::max(0, y0 + j));
            const float wt = (i ? tx : 1.f - tx) * (j ? ty : 1.f - ty);
            const uint32_t c = src[static_cast<size_t>(yy) * w + xx];
            const float ca = static_cast<float>(c >> 24) * wt;
            a += ca;
            r += ca * static_cast<float>((c >> 16) & 0xFF);
            g += ca * static_cast<float>((c >> 8) & 0xFF);
            b += ca * static_cast<float>(c & 0xFF);
        }
    if (a < 0.5f) return 0u;
    const uint32_t A = static_cast<uint32_t>(std::lround(std::min(255.f, a)));
    auto ch = [&](float v) { return static_cast<uint32_t>(std::lround(std::min(255.f, v / a))); };
    return (A << 24) | (ch(r) << 16) | (ch(g) << 8) | ch(b);
}

class Mesh {
public:
    std::vector<P> rest, cur;
    std::vector<Tri> tris;
    bool empty() const { return tris.empty(); }

    /** Draw Mesh: contorno desenhado à mão (polígono); [spacing] em pixels. Devolve o nº de pontos. */
    int fromOutline(const std::vector<P>& outline, float spacing) {
        clear();
        if (outline.size() < 3 || spacing < 2.f) return 0;
        std::vector<P> pts;
        // contorno reamostrado a cada [spacing]
        const size_t m = outline.size();
        float carry = 0;
        for (size_t i = 0; i < m; ++i) {
            P a = outline[i], b = outline[(i + 1) % m];
            const float len = std::hypot(b.x - a.x, b.y - a.y);
            if (len < 1e-4f) continue;
            float t = carry;
            for (; t < len; t += spacing) pts.push_back({a.x + (b.x - a.x) * t / len, a.y + (b.y - a.y) * t / len});
            carry = t - len;
        }
        // interior: rede hexagonal, afastada do contorno
        float minx = 1e30f, miny = 1e30f, maxx = -1e30f, maxy = -1e30f;
        for (const P& p : outline) { minx = std::min(minx, p.x); miny = std::min(miny, p.y); maxx = std::max(maxx, p.x); maxy = std::max(maxy, p.y); }
        const float dy = spacing * 0.866f;
        int row = 0;
        const size_t nb = pts.size();
        for (float y = miny + dy; y < maxy; y += dy, ++row)
            for (float x = minx + ((row & 1) ? spacing / 2 : 0.f); x < maxx; x += spacing) {
                if (!inPoly(outline, x, y)) continue;
                bool far = true;
                for (size_t k = 0; k < nb && far; ++k) far = std::hypot(pts[k].x - x, pts[k].y - y) >= spacing * 0.7f;
                if (far) pts.push_back({x, y});
            }
        rest = pts; cur = pts;
        for (const Tri& t : delaunay(pts)) {
            const P c{(pts[t.a].x + pts[t.b].x + pts[t.c].x) / 3, (pts[t.a].y + pts[t.b].y + pts[t.c].y) / 3};
            if (inPoly(outline, c.x, c.y)) tris.push_back(t);
        }
        return static_cast<int>(rest.size());
    }

    /** Generate Mesh: automática a partir do alfa do desenho (w*h bytes de alfa, 0 = vazio). */
    int fromMask(const uint8_t* alpha, int w, int h, float spacing, uint8_t threshold = 16) {
        clear();
        if (alpha == nullptr || w <= 0 || h <= 0 || spacing < 2.f) return 0;
        auto on = [&](int x, int y) { return x >= 0 && y >= 0 && x < w && y < h && alpha[static_cast<size_t>(y) * w + x] > threshold; };
        // grelha de aceleração para amostragem de Poisson determinística (contorno primeiro, depois interior)
        const int cs = std::max(1, static_cast<int>(spacing));
        const int gw = w / cs + 2, gh = h / cs + 2;
        std::vector<std::vector<int>> grid(static_cast<size_t>(gw) * gh);
        std::vector<P> pts;
        auto tryAdd = [&](float x, float y, float r) {
            const int gx = static_cast<int>(x) / cs, gy = static_cast<int>(y) / cs;
            const int span = static_cast<int>(std::ceil(r / cs));
            for (int j = std::max(0, gy - span); j <= std::min(gh - 1, gy + span); ++j)
                for (int i = std::max(0, gx - span); i <= std::min(gw - 1, gx + span); ++i)
                    for (int k : grid[static_cast<size_t>(j) * gw + i]) if (std::hypot(pts[static_cast<size_t>(k)].x - x, pts[static_cast<size_t>(k)].y - y) < r) return;
            grid[static_cast<size_t>(gy) * gw + gx].push_back(static_cast<int>(pts.size()));
            pts.push_back({x, y});
        };
        for (int pass = 0; pass < 2; ++pass)
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x) {
                    if (!on(x, y)) continue;
                    const bool edge = !on(x - 1, y) || !on(x + 1, y) || !on(x, y - 1) || !on(x, y + 1);
                    if (pass == 0 ? edge : !edge) tryAdd(static_cast<float>(x), static_cast<float>(y), pass == 0 ? spacing * 0.9f : spacing);
                }
        if (pts.size() < 3) return 0;
        rest = pts; cur = pts;
        for (const Tri& t : delaunay(pts)) {
            const float cx = (pts[t.a].x + pts[t.b].x + pts[t.c].x) / 3, cy = (pts[t.a].y + pts[t.b].y + pts[t.c].y) / 3;
            // o triângulo fica se o centróide e os pontos médios das arestas caem no desenho
            auto mid = [&](P a, P b) { return on(static_cast<int>((a.x + b.x) / 2), static_cast<int>((a.y + b.y) / 2)); };
            if (on(static_cast<int>(cx), static_cast<int>(cy)) && mid(pts[t.a], pts[t.b]) && mid(pts[t.b], pts[t.c]) && mid(pts[t.c], pts[t.a])) tris.push_back(t);
        }
        return static_cast<int>(rest.size());
    }

    /** Smudge Mesh: arrasta os pontos do círculo (cx,cy,raio) por (dx,dy)*força, com queda suave. Devolve os pontos movidos. */
    int smudge(float cx, float cy, float radius, float strength, float dx, float dy) {
        int n = 0;
        if (radius <= 0.f) return 0;
        for (P& p : cur) {
            const float d = std::hypot(p.x - cx, p.y - cy) / radius;
            if (d >= 1.f) continue;
            const float f = (1.f - d * d) * (1.f - d * d) * std::clamp(strength, 0.f, 1.f);
            p.x += dx * f; p.y += dy * f;
            ++n;
        }
        return n;
    }

    /** Cut Mesh: remove os triângulos cortados pelo segmento (os pontos soltos ficam). Devolve os removidos. */
    int cut(float x0, float y0, float x1, float y1) {
        auto segs = [](P a, P b, P c, P d) {
            const float d1 = cross(a, b, c), d2 = cross(a, b, d), d3 = cross(c, d, a), d4 = cross(c, d, b);
            return (d1 * d2 < 0) && (d3 * d4 < 0);
        };
        const P s{x0, y0}, e{x1, y1};
        const size_t before = tris.size();
        tris.erase(std::remove_if(tris.begin(), tris.end(), [&](const Tri& t) {
            const P a = cur[static_cast<size_t>(t.a)], b = cur[static_cast<size_t>(t.b)], c = cur[static_cast<size_t>(t.c)];
            return segs(s, e, a, b) || segs(s, e, b, c) || segs(s, e, c, a);
        }), tris.end());
        return static_cast<int>(before - tris.size());
    }

    void reset() { cur = rest; }

    /** Deforma [src] (ARGB, w*h) para [dst] usando a transformação afim de cada triângulo (repouso -> atual). */
    void warp(const uint32_t* src, int w, int h, uint32_t* dst) const {
        // O que está fora da malha fica como está; a área de repouso da malha é limpa e volta a ser preenchida já deformada.
        std::copy(src, src + static_cast<size_t>(w) * h, dst);
        for (const Tri& t : tris) {
            const P r0 = rest[static_cast<size_t>(t.a)], r1 = rest[static_cast<size_t>(t.b)], r2 = rest[static_cast<size_t>(t.c)];
            const float den = cross(r0, r1, r2);
            if (std::fabs(den) < 1e-6f) continue;
            const int x0 = std::max(0, static_cast<int>(std::floor(std::min({r0.x, r1.x, r2.x})))), x1 = std::min(w - 1, static_cast<int>(std::ceil(std::max({r0.x, r1.x, r2.x}))));
            const int y0 = std::max(0, static_cast<int>(std::floor(std::min({r0.y, r1.y, r2.y})))), y1 = std::min(h - 1, static_cast<int>(std::ceil(std::max({r0.y, r1.y, r2.y}))));
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x) {
                    const P p{x + 0.5f, y + 0.5f};
                    const float l0 = cross(p, r1, r2) / den, l1 = cross(r0, p, r2) / den, l2 = 1.f - l0 - l1;
                    if (l0 >= -0.01f && l1 >= -0.01f && l2 >= -0.01f) dst[static_cast<size_t>(y) * w + x] = 0u;
                }
        }
        for (const Tri& t : tris) {
            const P r0 = rest[static_cast<size_t>(t.a)], r1 = rest[static_cast<size_t>(t.b)], r2 = rest[static_cast<size_t>(t.c)];
            const P c0 = cur[static_cast<size_t>(t.a)], c1 = cur[static_cast<size_t>(t.b)], c2 = cur[static_cast<size_t>(t.c)];
            const float den = cross(c0, c1, c2);
            if (std::fabs(den) < 1e-6f) continue;
            const int x0 = std::max(0, static_cast<int>(std::floor(std::min({c0.x, c1.x, c2.x})))), x1 = std::min(w - 1, static_cast<int>(std::ceil(std::max({c0.x, c1.x, c2.x}))));
            const int y0 = std::max(0, static_cast<int>(std::floor(std::min({c0.y, c1.y, c2.y})))), y1 = std::min(h - 1, static_cast<int>(std::ceil(std::max({c0.y, c1.y, c2.y}))));
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x) {
                    const P p{x + 0.5f, y + 0.5f};
                    const float l0 = cross(p, c1, c2) / den, l1 = cross(c0, p, c2) / den, l2 = 1.f - l0 - l1;
                    if (l0 < -0.01f || l1 < -0.01f || l2 < -0.01f) continue;
                    const float fx = l0 * r0.x + l1 * r1.x + l2 * r2.x - 0.5f, fy = l0 * r0.y + l1 * r1.y + l2 * r2.y - 0.5f;
                    if (fx < -0.5f || fy < -0.5f || fx > w - 0.5f || fy > h - 0.5f) continue;
                    dst[static_cast<size_t>(y) * w + x] = sampleBilinear(src, w, h, fx, fy);
                }
        }
    }

    void clear() { rest.clear(); cur.clear(); tris.clear(); }
};

/** Malha de um layer + keyframes de malha por frame (posições de todos os pontos), interpolados linearmente. */
class LayerMesh {
public:
    Mesh mesh;
    std::map<int, std::vector<P>> keys;

    bool setKey(int frame) {
        if (mesh.empty() || frame < 0) return false;
        keys[frame] = mesh.cur;
        return true;
    }
    bool removeKey(int frame) { return keys.erase(frame) > 0; }
    /** Coloca a malha na pose do frame (interpolação entre keyframes; fora do intervalo, mantém o mais próximo). */
    bool poseAt(int frame) {
        if (mesh.empty() || keys.empty()) return false;
        auto hi = keys.lower_bound(frame);
        if (hi == keys.end()) { mesh.cur = std::prev(hi)->second; return true; }
        if (hi->first == frame || hi == keys.begin()) { mesh.cur = hi->second; return true; }
        auto lo = std::prev(hi);
        const float t = static_cast<float>(frame - lo->first) / static_cast<float>(hi->first - lo->first);
        for (size_t i = 0; i < mesh.cur.size(); ++i) {
            mesh.cur[i].x = lo->second[i].x + (hi->second[i].x - lo->second[i].x) * t;
            mesh.cur[i].y = lo->second[i].y + (hi->second[i].y - lo->second[i].y) * t;
        }
        return true;
    }
    /** Frames cobertos por keyframes de malha: [primeiro, último]. */
    bool span(int* a, int* b) const {
        if (keys.empty()) return false;
        *a = keys.begin()->first; *b = keys.rbegin()->first;
        return true;
    }

    std::string toText() const {
        std::ostringstream o;
        o << "MSH1\nV " << mesh.rest.size() << "\n";
        for (const P& p : mesh.rest) o << p.x << ' ' << p.y << "\n";
        o << "T " << mesh.tris.size() << "\n";
        for (const Tri& t : mesh.tris) o << t.a << ' ' << t.b << ' ' << t.c << "\n";
        for (const auto& [f, v] : keys) {
            o << "K " << f;
            for (const P& p : v) o << ' ' << p.x << ' ' << p.y;
            o << "\n";
        }
        return o.str();
    }
    bool fromText(const std::string& s) {
        mesh.clear(); keys.clear();
        std::istringstream in(s);
        std::string line;
        if (!std::getline(in, line) || line != "MSH1") return false;
        size_t nv = 0, nt = 0;
        std::getline(in, line);
        if (std::sscanf(line.c_str(), "V %zu", &nv) != 1 || nv > 100000) return fail();
        for (size_t i = 0; i < nv; ++i) { P p; if (!std::getline(in, line) || std::sscanf(line.c_str(), "%f %f", &p.x, &p.y) != 2) return fail(); mesh.rest.push_back(p); }
        mesh.cur = mesh.rest;
        std::getline(in, line);
        if (std::sscanf(line.c_str(), "T %zu", &nt) != 1 || nt > 400000) return fail();
        for (size_t i = 0; i < nt; ++i) {
            Tri t;
            if (!std::getline(in, line) || std::sscanf(line.c_str(), "%d %d %d", &t.a, &t.b, &t.c) != 3) return fail();
            const int n = static_cast<int>(nv);
            if (t.a < 0 || t.b < 0 || t.c < 0 || t.a >= n || t.b >= n || t.c >= n) return fail();
            mesh.tris.push_back(t);
        }
        while (std::getline(in, line)) {
            if (line.empty()) continue;
            std::istringstream l(line);
            std::string tag; int f;
            if (!(l >> tag >> f) || tag != "K" || f < 0) return fail();
            std::vector<P> v(nv);
            for (size_t i = 0; i < nv; ++i) if (!(l >> v[i].x >> v[i].y)) return fail();
            keys[f] = std::move(v);
        }
        return true;
    }

private:
    bool fail() { mesh.clear(); keys.clear(); return false; }
};

}  // namespace studio::mesh
