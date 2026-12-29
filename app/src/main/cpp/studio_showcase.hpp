// A montra do Pro: cada ferramenta mostra-se a trabalhar, desenhada pela própria app. Por baixo, uma tira de frames com todas, como na linha do tempo.
// Uma cena é uma função do tempo: a mesma hora dá sempre a mesma imagem.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "studio_lang.hpp"
#include "studio_painter.hpp"
#include "studio_pro.hpp"

namespace studio::showcase {

using ui::Box;
using ui::Painter;

enum Feature : int { Bones = pro::Bones, Mesh = pro::Mesh, Camera = pro::Camera, Solid = pro::Solid, Video = pro::Video, Voice = pro::Voice, Export = pro::Export, kFeatures = pro::kTools,
                     Brushes = kFeatures, kScenes };  // os pincéis são de toda a gente: a cena deles é só para enquanto se espera
struct Words { const char *tab, *title, *about; };
inline Words words(int f) {
    switch (f) {
        case Bones: return {tr("Ossos"), tr("Ossos e poses"), tr("IK, FK, molas e poses espelhadas")};
        case Mesh: return {tr("Malha"), tr("Malha"), tr("Oito pincéis para dobrar um desenho")};
        case Camera: return {tr("Câmara"), tr("Câmara com profundidade"), tr("O cenário ganha distância quando ela anda")};
        case Solid: return {"3D", tr("Modelar e esculpir em 3D"), tr("Dez pincéis de barro e exportar em GLB")};
        case Video: return {tr("Vídeo"), tr("Editor de vídeo"), tr("Cortar, juntar, velocidade, texto e som")};
        case Voice: return {tr("Voz"), tr("Voz e boca"), tr("Gravas a voz e a boca acompanha")};
        default: return {"GIF", tr("GIF e fundo transparente"), tr("Leva o desenho sem o papel, em GIF ou PNG")};
    }
}

/** Uma cena: 100 de alto, com o meio em x = 0. */
class Scene {
public:
    static constexpr uint32_t kOrange = 0xFFFF8A4Cu, kYellow = 0xFFFFCB57u, kMint = 0xFF3FD6A2u, kPink = 0xFFF2709Cu, kSky = 0xFF58B7F6u, kCream = 0xFFFFF4ECu, kNight = 0xFF141B33u;
    /** [live]: muda a cada imagem, e por isso não se guardam as formas. */
    Scene(Painter& g, const font::Font& f, const Box& b, bool live) : g_(g), f_(f), k_(b.h / 100.f), x_(b.x + b.w * 0.5f), y_(b.y), side_(50.f * b.w / b.h), live_(live) {}
    static uint32_t ground(int f) {
        static constexpr uint32_t c[kScenes] = {0xFF2B2F6Bu, 0xFF0F5C6Bu, 0xFF7CC8F8u, 0xFF3B2459u, 0xFF1C2338u, 0xFFE8563Fu, 0xFF17614Fu, 0xFFFFF4ECu};
        return c[f];
    }
    void draw(int f, float t) {
        switch (f) {
            case Bones: bones(t); break;
            case Mesh: mesh(t); break;
            case Camera: camera(t); break;
            case Solid: solid(t); break;
            case Video: video(t); break;
            case Voice: voice(t); break;
            case Brushes: brushes(t); break;
            default: leave(t); break;
        }
    }

private:
    struct P { float x, y; };
    static float ease(float u) { u = std::min(1.f, std::max(0.f, u)); return u * u * (3.f - 2.f * u); }
    static float frac(float v) { return v - std::floor(v); }
    P at(float x, float y) const { return {x_ + x * k_, y_ + y * k_}; }
    void shape(const std::vector<P>& pts, uint32_t c, uint32_t c2 = 0) {
        std::vector<float> p{static_cast<float>(pts.size())};
        for (const P& q : pts) { const P s = at(q.x, q.y); p.push_back(s.x); p.push_back(s.y); }
        if (live_) g_.fresh(p, c, c2); else g_.polys(p, c, c2);
    }
    void disc(float x, float y, float r, uint32_t c) { oval(x, y, r, r, c); }
    void oval(float x, float y, float rx, float ry, uint32_t c) {
        std::vector<P> p;
        const int n = std::max(rx, ry) > 12.f ? 72 : 28;
        for (int i = 0; i < n; ++i) { const float a = static_cast<float>(i) * 6.2831853f / static_cast<float>(n); p.push_back({x + rx * std::cos(a), y + ry * std::sin(a)}); }
        shape(p, c);
    }
    void card(float x, float y, float w, float h, float r, uint32_t c, uint32_t c2 = 0) {
        const P a = at(x, y);
        std::vector<float> p;
        Painter::rrectPoly(p, Box{a.x, a.y, w * k_, h * k_}, r * k_);
        if (live_) g_.fresh(p, c, c2); else g_.polys(p, c, c2);
    }
    void stick(float ax, float ay, float bx, float by, float w, uint32_t c) { const P a = at(ax, ay), b = at(bx, by); g_.capsule(a.x, a.y, b.x, b.y, w * k_, c); }
    void words(const std::string& s, float x, float y, float size, uint32_t c) { const P a = at(x, y); g_.text(f_, s, a.x - f_.width(s, size * k_) * 0.5f, a.y + size * k_ * 0.36f, size * k_, c); }
    static P reach(P a, float turn, float len) { return {a.x + std::sin(turn) * len, a.y + std::cos(turn) * len}; }

    /** Uma boca a rir: [h] é quanto se abre. */
    void grin(float x, float y, float w, float h, float up, uint32_t c) {
        std::vector<P> p;
        for (int i = 0; i <= 16; ++i) { const float u = static_cast<float>(i) / 8.f - 1.f; p.push_back({x + u * w, y - up * u * u}); }
        for (int i = 16; i >= 0; --i) { const float u = static_cast<float>(i) / 8.f - 1.f; p.push_back({x + u * w, y - up * u * u + h * (1.f - u * u)}); }
        shape(p, c);
    }
    void bones(float t) {
        const float beat = t * 5.2f, hop = std::fabs(std::sin(beat)) * 5.f, sway = std::sin(beat) * 0.16f;
        oval(0, 92, 22.f - hop, 3.2f, 0x40000000u);
        for (int i = 0; i < 5; ++i) disc(-side_ * 0.86f + static_cast<float>(i) * side_ * 0.43f, 22.f + 9.f * std::sin(t * 1.4f + static_cast<float>(i) * 1.7f), 2.2f + static_cast<float>(i % 3), i % 2 ? 0x55FFCB57u : 0x55F2709Cu);
        const P hip{0, 64 - hop}, neck = reach(hip, 3.1415927f + sway, 27);
        struct Limb { P a; float up, low, one, two; };
        const float w = std::sin(t * 7.8f) * 0.45f;
        const Limb limbs[4] = {{{neck.x + 5, neck.y + 4}, 2.2f + 0.2f * std::sin(beat), 2.9f + w, 15, 15}, {{neck.x - 5, neck.y + 4}, -0.95f - 0.25f * std::sin(beat), -0.15f + 0.5f * std::sin(beat), 15, 14},
                               {{hip.x + 4, hip.y}, 0.42f + 0.16f * std::sin(beat), -0.05f - 0.10f * std::sin(beat) + hop * 0.03f, 14, 14}, {{hip.x - 4, hip.y}, -0.42f + 0.16f * std::sin(beat), 0.05f - 0.10f * std::sin(beat) - hop * 0.03f, 14, 14}};
        std::vector<std::pair<P, P>> lines{{hip, neck}};
        for (int i = 0; i < 4; ++i) {
            const Limb& l = limbs[i];
            const P mid = reach(l.a, l.up, l.one), end = reach(mid, l.low, l.two);
            const uint32_t c = i < 2 ? kOrange : kSky;
            stick(l.a.x, l.a.y, mid.x, mid.y, 8, c);
            stick(mid.x, mid.y, end.x, end.y, 7, c);
            if (i < 2) disc(end.x, end.y, 4.6f, 0xFFFFD9B8u); else stick(end.x, end.y, end.x + (i == 2 ? 5.f : -5.f), end.y, 6, kCream);
            lines.push_back({l.a, mid});
            lines.push_back({mid, end});
        }
        stick(hip.x, hip.y - 2, neck.x, neck.y + 6, 17, kOrange);
        const P head = reach(neck, 3.1415927f + sway * 1.8f, 11);
        disc(head.x, head.y, 11.5f, 0xFFFFD9B8u);
        disc(head.x - 3.6f, head.y - 0.5f, 1.4f, kNight);
        disc(head.x + 4.2f, head.y - 0.5f, 1.4f, kNight);
        grin(head.x + 0.4f, head.y + 4.4f, 5, 4.2f, 1.6f, 0xFF7A1F2Bu);
        std::vector<P> hair;
        for (int i = 0; i <= 14; ++i) { const float a = 3.3f + 2.75f * static_cast<float>(i) / 14.f; hair.push_back({head.x + 12.2f * std::cos(a), head.y + 12.2f * std::sin(a)}); }
        hair.push_back({head.x + 5, head.y - 6}); hair.push_back({head.x - 1, head.y - 8.5f}); hair.push_back({head.x - 6, head.y - 5});
        shape(hair, 0xFF5A2E1Fu);
        for (const auto& [a, b] : lines) stick(a.x, a.y, b.x, b.y, 1.3f, 0xE6FFFFFFu);
        for (const auto& [a, b] : lines) { disc(a.x, a.y, 2.5f, kCream); disc(a.x, a.y, 1.4f, 0xFF5279F0u); disc(b.x, b.y, 2.5f, kCream); disc(b.x, b.y, 1.4f, 0xFF5279F0u); }
    }
    void mesh(float t) {
        for (int i = 0; i < 6; ++i) { const float u = frac(t * 0.22f + static_cast<float>(i) * 0.37f); disc(-side_ * 0.8f + static_cast<float>(i) * side_ * 0.33f, 104.f - u * 112.f, 1.5f + static_cast<float>(i % 3), 0x38FFFFFFu); }
        const auto warp = [t](float x, float y) { const float far = (46.f - x) / 92.f; return P{x + 2.2f * std::sin(t * 3.4f + y * 0.09f), 50.f + y + std::sin(t * 4.4f + x * 0.055f) * (2.f + 11.f * far)}; };
        const auto part = [&](const std::vector<P>& in, uint32_t c) { std::vector<P> out; for (const P& p : in) out.push_back(warp(p.x, p.y)); shape(out, c); };
        std::vector<P> tail{{-22, 0}, {-46, -20}, {-40, 0}, {-46, 20}}, fin{{0, -20}, {-14, -33}, {-20, -14}}, body, belly;
        for (int i = 0; i < 40; ++i) {
            const float a = static_cast<float>(i) * 0.1570796f, c = std::cos(a), s = std::sin(a);
            body.push_back({6 + 36 * c, s * (22 - 5 * c)});
            if (s >= 0) belly.push_back({6 + 35 * c, 4 + s * (17 - 5 * c)});
        }
        part(tail, kOrange); part(fin, kOrange); part(body, kYellow); part(belly, 0xFFFFE3A1u);
        for (int i = 0; i < 3; ++i) { const float x = -14.f + static_cast<float>(i) * 13.f, h = 16.f - 2.f * std::fabs(static_cast<float>(i) - 1.f); part({{x, -h}, {x + 5, -h}, {x + 7, 0}, {x + 5, h}, {x, h}, {x + 2, 0}}, kOrange); }
        const P eye = warp(30, -5);
        disc(eye.x, eye.y, 5, kCream); disc(eye.x + 1.2f, eye.y, 2.6f, kNight);
        constexpr int C = 6, R = 4;
        std::array<std::array<P, C + 1>, R + 1> n;
        for (int r = 0; r <= R; ++r) for (int c = 0; c <= C; ++c) n[r][c] = warp(-48.f + 92.f * static_cast<float>(c) / C, -30.f + 60.f * static_cast<float>(r) / R);
        for (int r = 0; r <= R; ++r) for (int c = 0; c <= C; ++c) {
            if (c < C) stick(n[r][c].x, n[r][c].y, n[r][c + 1].x, n[r][c + 1].y, 0.8f, 0x8CFFFFFFu);
            if (r < R) stick(n[r][c].x, n[r][c].y, n[r + 1][c].x, n[r + 1][c].y, 0.8f, 0x8CFFFFFFu);
        }
        for (const auto& row : n) for (const P& p : row) disc(p.x, p.y, 1.7f, kCream);
    }
    void hills(float base, float high, float wide, float move, uint32_t c, uint32_t c2) {
        std::vector<P> p{{-side_ - 1, 101}};
        for (int i = 0; i <= 48; ++i) { const float x = -side_ - 1 + (2 * side_ + 2) * static_cast<float>(i) / 48.f, a = (x + move) / wide; p.push_back({x, base - high * (0.6f * std::sin(a) + 0.4f * std::sin(a * 2.3f + 1.f))}); }
        p.push_back({side_ + 1, 101});
        shape(p, c, c2);
    }
    void camera(float t) {
        const float go = t * 9.f;
        disc(side_ * 0.42f, 27, 13, 0x66FFF4ECu); disc(side_ * 0.42f, 27, 9.5f, kYellow);
        for (int i = 0; i < 3; ++i) { const float x = side_ * 1.3f - std::fmod(go * 0.35f + static_cast<float>(i) * side_ * 0.95f, side_ * 2.7f), y = 16.f + 11.f * static_cast<float>(i % 2); disc(x, y, 5, 0xD9FFFFFFu); disc(x + 7, y - 2, 6.5f, 0xD9FFFFFFu); disc(x + 14, y, 5, 0xD9FFFFFFu); }
        hills(57, 11, 26, go * 0.5f, 0xFF8E9BE0u, 0xFFB9A7E6u);
        hills(70, 8, 21, go * 1.3f, 0xFF4F9F9Au, 0xFF2F7F86u);
        const float step = 34, first = -side_ - 20 - std::fmod(go * 2.8f, step);
        hills(86, 3, 30, go * 2.8f, 0xFF1F5B5Eu, 0xFF14403Fu);
        for (int i = 0; first + static_cast<float>(i) * step < side_ + 20; ++i) {
            const float x = first + static_cast<float>(i) * step, h = 26;
            stick(x, 90, x, 78, 3, 0xFF14302Eu);
            for (int k = 0; k < 3; ++k) { const float y = 82.f - static_cast<float>(k) * 9.f, w = 10.f - 2.4f * static_cast<float>(k); shape({{x - w, y}, {x + w, y}, {x, y - h * 0.5f}}, 0xFF14403Fu); }
        }
        const float z = 6.f + 3.f * std::sin(t * 1.3f), a = side_ - z - 4, top = z + 2, low = 98 - z, l = 9;
        for (const float sx : {-1.f, 1.f}) for (const float y : {top, low}) { const float in = y == top ? l : -l; stick(sx * a, y, sx * (a - l), y, 1.6f, 0xFFFFFFFFu); stick(sx * a, y, sx * a, y + in, 1.6f, 0xFFFFFFFFu); }
        if (frac(t * 0.9f) < 0.6f) disc(-a + 8, top + 8, 2.6f, 0xFFE8432Fu);
    }
    void solid(float t) {
        struct V { float x, y, z; };
        static const std::vector<std::array<V, 3>> ball = [] {  // um icosaedro com cada face partida em quatro
            const float g = 1.618034f;
            const V v[12] = {{-1, g, 0}, {1, g, 0}, {-1, -g, 0}, {1, -g, 0}, {0, -1, g}, {0, 1, g}, {0, -1, -g}, {0, 1, -g}, {g, 0, -1}, {g, 0, 1}, {-g, 0, -1}, {-g, 0, 1}};
            const int f[20][3] = {{0, 11, 5}, {0, 5, 1}, {0, 1, 7}, {0, 7, 10}, {0, 10, 11}, {1, 5, 9}, {5, 11, 4}, {11, 10, 2}, {10, 7, 6}, {7, 1, 8}, {3, 9, 4}, {3, 4, 2}, {3, 2, 6}, {3, 6, 8}, {3, 8, 9}, {4, 9, 5}, {2, 4, 11}, {6, 2, 10}, {8, 6, 7}, {9, 8, 1}};
            const auto unit = [](V a) { const float l = std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); return V{a.x / l, a.y / l, a.z / l}; };
            const auto mid = [&](V a, V b) { return unit({a.x + b.x, a.y + b.y, a.z + b.z}); };
            std::vector<std::array<V, 3>> out;
            for (const auto& i : f) { const V a = unit(v[i[0]]), b = unit(v[i[1]]), c = unit(v[i[2]]), ab = mid(a, b), bc = mid(b, c), ca = mid(c, a); out.push_back({a, ab, ca}); out.push_back({ab, b, bc}); out.push_back({ca, bc, c}); out.push_back({ab, bc, ca}); }
            return out;
        }();
        oval(0, 91, 26, 3.6f, 0x50000000u);
        for (int i = 0; i < 7; ++i) stick(-side_, 62.f + static_cast<float>(i * i) * 1.1f, side_, 62.f + static_cast<float>(i * i) * 1.1f, 0.5f, 0x26FFFFFFu);
        const float ca = std::cos(t * 0.9f), sa = std::sin(t * 0.9f), cb = std::cos(0.42f), sb = std::sin(0.42f), grow = 0.5f - 0.5f * std::cos(t * 1.7f);
        struct Face { std::vector<P> p; float z; uint32_t c; };
        std::vector<Face> faces;
        for (const auto& tri : ball) {
            V q[3];
            for (int i = 0; i < 3; ++i) {
                const V& v = tri[i];
                const float r = 33.f * (1.f + grow * 0.24f * std::sin(v.x * 4.f + 1.f) * std::cos(v.y * 3.2f) + grow * 0.14f * std::sin(v.z * 5.f));
                const float x = v.x * ca + v.z * sa, z = v.z * ca - v.x * sa;
                q[i] = {x * r, (v.y * cb - z * sb) * r, (v.y * sb + z * cb) * r};
            }
            const V a{q[1].x - q[0].x, q[1].y - q[0].y, q[1].z - q[0].z}, b{q[2].x - q[0].x, q[2].y - q[0].y, q[2].z - q[0].z};
            V n{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
            const float l = std::max(1e-5f, std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z)), out = n.x * q[0].x + n.y * q[0].y + n.z * q[0].z < 0 ? -1.f : 1.f;
            n = {n.x / l * out, n.y / l * out, n.z / l * out};
            if (n.z < 0.f) continue;
            const float light = std::min(1.f, std::max(0.f, 0.22f + 0.78f * std::max(0.f, -0.45f * n.x + 0.6f * n.y + 0.66f * n.z)));
            const float mx = (q[0].x + q[1].x + q[2].x) / 3.f, my = (q[0].y + q[1].y + q[2].y) / 3.f;
            Face f{{}, q[0].z + q[1].z + q[2].z, light < 0.5f ? Painter::mix(0xFF1D6F78u, kMint, light * 2.f) : Painter::mix(kMint, 0xFFE6FFF4u, light * 2.f - 1.f)};
            for (const V& v : q) f.p.push_back({mx + (v.x - mx) * 1.05f, 47.f - (my + (v.y - my) * 1.05f)});  // um nada maiores, para não se ver o fundo entre elas
            faces.push_back(std::move(f));
        }
        std::sort(faces.begin(), faces.end(), [](const Face& a, const Face& b) { return a.z < b.z; });
        for (const Face& f : faces) shape(f.p, f.c);
        const float a = t * 1.7f;
        const float px = 25.f * std::cos(a), py = 44.f + 17.f * std::sin(a * 1.3f);
        for (int i = 0; i < 24; ++i) { const float u = static_cast<float>(i) * 0.2617994f; stick(px + 9 * std::cos(u), py + 9 * std::sin(u), px + 9 * std::cos(u + 0.17f), py + 9 * std::sin(u + 0.17f), 1.1f, 0xFFFFFFFFu); }
    }
    void video(float t) {
        card(-29, 5, 58, 37, 4, kSky, 0xFFBFE3FFu);
        const float ball = frac(t * 0.8f), y = 34.f - 22.f * 4.f * ball * (1.f - ball);
        card(-29, 34, 58, 8, 3, kMint);
        disc(-18.f + 36.f * (0.5f - 0.5f * std::cos(t * 0.8f)), y - 1, 5, kOrange);
        const float scroll = std::fmod(t * 13.f, 132.f);
        static constexpr uint32_t c[3][4] = {{0xFF5279F0u, 0xFFF2709Cu, 0xFFFFCB57u, 0xFF58B7F6u}, {0xFFFF8A4Cu, 0xFF8E6BF0u, 0xFFFF8A4Cu, 0xFF8E6BF0u}, {0xFF2E9E7Cu, 0xFF2E9E7Cu, 0xFF2E9E7Cu, 0xFF2E9E7Cu}};
        static constexpr float len[3][4] = {{40, 28, 36, 28}, {22, 44, 22, 44}, {66, 66, 0, 0}}, gap[3] = {0, 14, 0};
        for (int r = 0; r < 3; ++r) {
            const float top = 50.f + 16.f * static_cast<float>(r);
            card(-side_, top, 2 * side_, 13, 0, 0x14FFFFFFu);
            for (float x = -side_ - scroll - 132.f + gap[r]; x < side_;)
                for (int i = 0; i < 4; ++i) {
                    const float w = len[r][i];
                    if (w <= 0) continue;
                    if (x + w > -side_ && x < side_) {
                        card(x + 0.8f, top, w - 1.6f, 13, 2.4f, c[r][i]);
                        if (r == 2) for (float s = 4; s < w - 4; s += 3.f) { const float h = 2.f + 8.f * std::fabs(std::sin(s * 1.7f + static_cast<float>(i)) * std::sin(s * 0.23f)); stick(x + s, top + 6.5f - h * 0.5f, x + s, top + 6.5f + h * 0.5f, 1.1f, 0xB3FFFFFFu); }
                    }
                    x += w;
                }
        }
        stick(0, 46, 0, 99, 1.4f, 0xFFFFFFFFu);
        shape({{-4, 43}, {4, 43}, {4, 47}, {0, 51}, {-4, 47}}, 0xFFFFFFFFu);
    }
    void voice(float t) {
        const auto loud = [](float s) { return std::fabs(std::sin(s * 7.1f) * std::sin(s * 2.3f + 0.6f)) * (0.55f + 0.45f * std::sin(s * 0.9f)); };
        const float open = loud(t);
        for (int i = 0; 40.f + static_cast<float>(i) * 6.f < side_ - 5; ++i) {
            const float h = 5.f + 50.f * loud(t - static_cast<float>(i) * 0.06f) * (1.f - static_cast<float>(i) * 0.03f), x = 42.f + static_cast<float>(i) * 6.f;
            for (const float s : {-1.f, 1.f}) stick(s * x, 50 - h * 0.5f, s * x, 50 + h * 0.5f, 3, i % 3 == 2 ? kYellow : kCream);
        }
        const float nod = std::sin(t * 2.6f) * 2.f;
        oval(0, 51 + nod, 32, 36, kYellow);
        const float blink = frac(t * 0.37f) > 0.95f ? 0.12f : 1.f;
        for (const float s : {-1.f, 1.f}) { oval(s * 11.5f, 40 + nod, 6.4f, 8 * blink, kCream); if (blink > 0.5f) disc(s * 11.5f + 1.4f * std::sin(t), 41 + nod, 3.2f, kNight); oval(s * 21, 56 + nod, 4.6f, 3.2f, 0x66F2709Cu); stick(s * 7, 27.5f + nod - 3 * open, s * 17, 27.f + nod - 4 * open, 2.4f, 0xFFB9772Au); }
        const float w = 15.f - 3.f * open, h = 2.f + 17.f * open;
        grin(0, 62 + nod, w, h, 3.5f, 0xFF7A1F2Bu);
        if (open > 0.2f) { grin(0, 62 + nod, w * 0.86f, std::min(3.4f, h * 0.4f), 3.f, kCream); oval(0, 62 + nod + h * 0.78f, w * 0.42f, h * 0.17f, kPink); }
    }
    void brushes(float t) {
        static constexpr uint32_t c[4] = {0xFF5279F0u, 0xFFF2709Cu, 0xFF2FB78Au, 0xFFFF8A4Cu};
        static constexpr float wide[4] = {4, 11, 7, 14};
        const float all = std::fmod(t, 4.4f), left = -side_ * 0.86f, room = side_ * 1.72f;
        P tip{0, 0};
        float tilt = 0;
        bool busy = false;
        for (int k = 0; k < 4; ++k) {
            const float u = ease((all - 0.75f * static_cast<float>(k)) / 0.95f);
            if (u <= 0) break;
            const float mid = 17.f + 22.f * static_cast<float>(k), way = k % 2 ? -1.f : 1.f;
            const auto on = [&](float s) { return P{way > 0 ? left + room * s : left + room * (1.f - s), mid + 6.5f * std::sin(s * (9.f + 3.f * static_cast<float>(k))) * (1.f - 0.3f * s)}; };
            std::vector<P> a, b;
            for (int i = 0; i <= 44; ++i) {
                const float s = u * static_cast<float>(i) / 44.f;
                const P p = on(s), q = on(s + 0.004f);
                const float dx = q.x - p.x, dy = q.y - p.y, l = std::max(1e-4f, std::hypot(dx, dy));
                const float press = std::min(1.f, s * 9.f) * std::min(1.f, 0.12f + (u >= 1.f ? (1.f - s) * 8.f : 1.f)) * (0.62f + 0.38f * std::sin(s * 13.f + static_cast<float>(k)));
                const float h = 0.5f * wide[k] * press;
                a.push_back({p.x - dy / l * h, p.y + dx / l * h});
                b.push_back({p.x + dy / l * h, p.y - dx / l * h});
            }
            a.insert(a.end(), b.rbegin(), b.rend());
            shape(a, c[k]);
            if (u < 1.f) { tip = on(u); tilt = 0.25f * std::sin(t * 9.f); busy = true; }
        }
        if (!busy) return;
        const float a = -0.75f + tilt * 0.4f, dx = std::cos(a), dy = std::sin(a), nx = -dy, ny = dx;
        const auto pt = [&](float s, float n) { return P{tip.x + dx * s + nx * n, tip.y + dy * s + ny * n}; };
        shape({pt(0, 0), pt(9, 3.6f), pt(9, -3.6f)}, 0xFFFFD9B8u);
        shape({pt(0, 0), pt(3, 1.2f), pt(3, -1.2f)}, kNight);
        shape({pt(9, 3.6f), pt(38, 3.6f), pt(38, -3.6f), pt(9, -3.6f)}, kNight);
        shape({pt(9, 1.2f), pt(38, 1.2f), pt(38, -1.2f), pt(9, -1.2f)}, 0xFF33406Bu);
        shape({pt(38, 3.6f), pt(43, 3.6f), pt(43, -3.6f), pt(38, -3.6f)}, kPink);
    }
    void leave(float t) {
        static const char* const names[2] = {"GIF", "PNG"};
        static constexpr uint32_t c[2] = {0xFFF2709Cu, 0xFF5279F0u};
        const float turn = t / 0.95f;
        for (int k = 0; k < 2; ++k) {  // cada um sai do telemóvel, um de cada vez
            const float u = frac((turn - 2.f * static_cast<float>(k)) / 4.f) * 4.f, go = ease(std::min(1.f, u / 0.8f)), side = k ? 1.f : -1.f;
            const float x = side * (6.f + (side_ - 24.f) * go), y = 50.f, s = (0.5f + 0.5f * go) * (u > 3.7f ? std::max(0.f, (4.f - u) / 0.3f) : 1.f);
            if (s < 0.05f) continue;
            card(x - 14 * s, y - 10 * s, 28 * s, 20 * s, 5 * s, c[k]);
            if (s > 0.6f) words(names[k], x, y, 9.5f * s, 0xFFFFFFFFu);
        }
        const float kick = 1.f + 0.035f * std::max(0.f, 1.f - frac(turn) * 4.f);
        const float w = 25 * kick, h = 43 * kick;
        card(-w, 50 - h, 2 * w, 2 * h, 7, kNight);
        card(-w + 3, 53 - h, 2 * w - 6, 2 * h - 6, 5, kCream);
        for (int j = 0; j < 10; ++j) for (int i = j % 2; i < 5; i += 2)  // o papel desapareceu: vê-se o xadrez
            card(-20 + 8 * static_cast<float>(i), 10 + 8 * static_cast<float>(j), 8, 8, 0.1f, 0xFFDDD5CCu);
        const float a = t * 3.1f, jump = std::fabs(std::sin(a)) * 24.f, flat = 1.f + 0.28f * std::max(0.f, 1.f - jump / 5.f);
        oval(0, 76, 9.f - jump * 0.15f, 1.8f, 0x30000000u);
        oval(0, 66 - jump + 9 * (1 - 1 / flat), 9.5f * flat, 9.5f / flat, kOrange);
        card(-14, 84, 28, 2.4f, 1.2f, 0x30141B33u);
        card(-14, 84, 28 * frac(t / 3.8f), 2.4f, 1.2f, 0xFF17614Fu);
    }

    Painter& g_;
    const font::Font& f_;
    float k_, x_, y_, side_;
    bool live_;
};

class Showcase {
public:
    static constexpr int64_t kEach = 3800, kSwap = 420;
    void open(int64_t t, int f = 0) { at_ = t; now_ = std::max(now_, t); shown_ = was_ = f; swap_ = -100000; }
    void pick(int f) { turn(f, now_); }
    int shown() const { return shown_; }
    void tick(int64_t t) { now_ = t; if (at_ < 0) at_ = t; if (t - at_ >= kEach) turn((shown_ + 1) % kFeatures, t); }
    /** O palco: a cena em cima, e o que ela é por baixo. */
    void stage(Painter& g, const font::Font& f, const Box& b, float dp) const {
        const float u = std::min(1.f, static_cast<float>(now_ - swap_) / static_cast<float>(kSwap)), e = 1.f - (1.f - u) * (1.f - u) * (1.f - u), foot = 50 * dp;
        g.rrect(b, 14 * dp, ui::theme::kPaper);
        const Box top{b.x, b.y, b.w, b.h - foot};
        if (u < 1.f) scene(g, f, top, was_, top.x - top.w * 0.35f * e, static_cast<float>(now_ - before_) / 1000.f);
        scene(g, f, top, shown_, top.x + top.w * (1.f - e), static_cast<float>(now_ - at_) / 1000.f);
        g.unclip();
        for (const float s : {0.f, 1.f}) {  // os cantos de cima, redondos
            const float r = 14 * dp, x = s > 0 ? b.x + b.w : b.x, d = s > 0 ? -1.f : 1.f;
            std::vector<float> p{12, x - d, b.y - 1, x + d * r, b.y - 1};
            for (int i = 0; i <= 8; ++i) { const float a = static_cast<float>(i) * 0.1963495f; p.push_back(x + d * r * (1.f - std::sin(a))); p.push_back(b.y + r * (1.f - std::cos(a))); }
            p.push_back(x - d); p.push_back(b.y + r);
            g.polys(p, ui::theme::kBack);
        }
        const Words w = words(shown_);
        const float in = 14 * dp, room = b.w - 2 * in, slide = 10 * dp * (1.f - e);
        const auto line = [&](const char* s, float y, float size, uint32_t c) { g.text(f, s, b.x + in + slide, y, size * std::min(1.f, room / std::max(1.f, f.width(s, size))), c); };
        line(w.title, b.y + b.h - foot + 21 * dp, 15.5f * dp, ui::theme::kStrong);
        line(w.about, b.y + b.h - foot + 39 * dp, 12 * dp, ui::theme::kSoft);
    }
    static Box cell(const Box& strip, int i, float dp) { const float gap = 5 * dp, w = (strip.w - gap * (kFeatures - 1)) / kFeatures; return Box{strip.x + (w + gap) * static_cast<float>(i), strip.y, w, strip.h}; }
    /** A tira de frames, com a agulha a passar. */
    void strip(Painter& g, const font::Font& f, const Box& b, float dp) const {
        for (int i = 0; i < kFeatures; ++i) {
            const Box c = cell(b, i, dp), pic{c.x, c.y, c.w, c.h - 17 * dp};
            const bool on = i == shown_;
            g.rrect(pic, 5 * dp, Scene::ground(i));
            const Box in = pic.inset(1.5f * dp);
            g.clip(in);
            Scene(g, f, in, false).draw(i, i == Export ? 3.3f : 1.1f);
            g.unclip();
            if (on) g.border(Box{pic.x - 2 * dp, pic.y - 2 * dp, pic.w + 4 * dp, pic.h + 4 * dp}, 7 * dp, 2 * dp, ui::theme::kBlue);
            const char* const s = words(i).tab;
            const float size = 10.5f * dp * std::min(1.f, c.w / std::max(1.f, f.width(s, 10.5f * dp)));
            g.text(f, s, c.x + (c.w - f.width(s, size)) * 0.5f, c.y + c.h - 3 * dp, size, on ? ui::theme::kStrong : ui::theme::kSoft);
        }
        const Box c = cell(b, shown_, dp);
        const float x = c.x + c.w * std::min(1.f, static_cast<float>(now_ - at_) / static_cast<float>(kEach)), y = c.y - 5 * dp, low = c.y + c.h - 17 * dp;
        g.capsule(x, y, x, low, 1.6f * dp, ui::theme::kWhite);
        g.capsule(x, y, x, y, 6 * dp, ui::theme::kWhite);
    }
    /** Uma cena sozinha, num quadrado redondo: enquanto se espera. */
    void alone(Painter& g, const font::Font& f, int which, const Box& b, float r) const {
        g.rrect(b, r, Scene::ground(which));
        g.clip(b);
        Scene(g, f, b, true).draw(which, static_cast<float>(now_ - at_) / 1000.f);
        g.unclip();
    }

private:
    void turn(int f, int64_t t) { was_ = shown_; before_ = at_; shown_ = f; at_ = swap_ = t; }
    void scene(Painter& g, const font::Font& f, const Box& top, int which, float x, float t) const {
        const float a = std::max(top.x, x), e = std::min(top.x + top.w, x + top.w);
        if (e - a < 1) return;
        g.clip(Box{a, top.y, e - a, top.h});
        g.rect(Box{a, top.y, e - a, top.h}, Scene::ground(which));
        Scene(g, f, Box{x, top.y, top.w, top.h}, true).draw(which, t);
    }
    int shown_ = 0, was_ = 0;
    int64_t at_ = -1, before_ = 0, swap_ = -100000, now_ = 0;
};

}  // namespace studio::showcase
