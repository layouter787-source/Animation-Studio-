// Marcas que se veem por cima da folha e não fazem parte do desenho (o laço, a caixa e as pegas): tiras de pontas redondas em
// píxeis do ecrã. A GPU pinta-as em studio_glmarks.hpp com a mesma conta.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace studio::marks {

struct Mark { float x0, y0, x1, y1, r; uint32_t argb; };

/** A parte (0..1) do troço que passa no ecrã w x h, com folga. false se não passa. */
inline bool within(float x0, float y0, float dx, float dy, float w, float h, float* from, float* to) {
    constexpr float kRoom = 40.f;
    float a = 0.f, b = 1.f;
    const float p[4] = {-dx, dx, -dy, dy}, q[4] = {x0 + kRoom, w + kRoom - x0, y0 + kRoom, h + kRoom - y0};
    for (int i = 0; i < 4; ++i) {
        if (p[i] == 0.f) { if (q[i] < 0.f) return false; continue; }
        const float t = q[i] / p[i];
        if (p[i] < 0.f) a = std::max(a, t); else b = std::min(b, t);
    }
    *from = a; *to = b;
    return a < b;
}

/** Uma linha partida: por fora escura e por dentro azul, para se ver em qualquer fundo. [dash] = 0: cheia. Só o que cabe em w x h. */
inline void line(std::vector<Mark>& out, const std::vector<float>& xy, float r, float edge, float dash = 0.f, bool closed = false, float w = 1e9f, float h = 1e9f) {
    constexpr uint32_t kDark = 0xB0101318u, kLight = 0xFF6E96FFu;
    const size_t n = xy.size() / 2;
    if (n < 2) return;
    for (int pass = 0; pass < 2; ++pass) {
        const float half = pass == 0 ? r + edge : r;
        const uint32_t c = pass == 0 ? kDark : kLight;
        float walked = 0.f;
        for (size_t i = 0; i + (closed ? 0 : 1) < n; ++i) {
            const size_t j = (i + 1) % n;
            const float x0 = xy[2 * i], y0 = xy[2 * i + 1], dx = xy[2 * j] - x0, dy = xy[2 * j + 1] - y0, len = std::hypot(dx, dy);
            if (len <= 0.f) continue;
            float a, b;
            if (!within(x0, y0, dx, dy, w, h, &a, &b)) { walked = std::fmod(walked + len, 2.f * dash); continue; }
            if (dash <= 0.f) { out.push_back({x0, y0, x0 + dx, y0 + dy, half, c}); continue; }
            for (float at = a * len; at < b * len;) {  // traço, falha, traço, falha
                const float in = std::fmod(walked + at, 2.f * dash), to = std::min(len, at + (in < dash ? dash - in : 2.f * dash - in) + 1e-3f);
                if (in < dash) out.push_back({x0 + dx * at / len, y0 + dy * at / len, x0 + dx * to / len, y0 + dy * to / len, half, c});
                at = to;
            }
            walked = std::fmod(walked + len, 2.f * dash);
        }
    }
}
/** O risco do dedo: um fio branco com um contorno escuro, opacos (senão notam-se as juntas). Se está aberto, a volta que falta fechar vê-se mais apagada. */
inline void thread(std::vector<Mark>& out, const std::vector<float>& xy, float dp, bool closed, float w, float h) {
    const size_t n = xy.size() / 2;
    if (n < 2) return;
    for (int pass = 0; pass < 2; ++pass) {
        const float r = (pass == 0 ? 0.85f : 0.4f) * dp;
        for (size_t i = 0; i < n; ++i) {
            const size_t j = (i + 1) % n;
            const bool last = j == 0 && !closed;
            const float x0 = xy[2 * i], y0 = xy[2 * i + 1], dx = xy[2 * j] - x0, dy = xy[2 * j + 1] - y0;
            float a, b;
            if ((dx == 0.f && dy == 0.f) || !within(x0, y0, dx, dy, w, h, &a, &b)) continue;
            out.push_back({x0, y0, x0 + dx, y0 + dy, r, pass == 0 ? (last ? 0x30101318u : 0xFF3A3F48u) : (last ? 0x70FFFFFFu : 0xFFFFFFFFu)});
        }
    }
}
inline void dot(std::vector<Mark>& out, float x, float y, float r, float edge) {
    out.push_back({x, y, x, y, r + edge, 0xD0101318u});
    out.push_back({x, y, x, y, r, 0xFFFFFFFFu});
}

/** Quanto do píxel com centro em (x, y) a marca tapa (0 a 1). */
inline float cover(const Mark& m, float x, float y) {
    const float dx = m.x1 - m.x0, dy = m.y1 - m.y0, l2 = dx * dx + dy * dy;
    const float t = l2 > 0.f ? std::min(1.f, std::max(0.f, ((x - m.x0) * dx + (y - m.y0) * dy) / l2)) : 0.f;
    return std::min(1.f, std::max(0.f, m.r + 0.5f - std::hypot(x - m.x0 - dx * t, y - m.y0 - dy * t)));
}

/** Pinta na CPU, por cima de um ecrã RGBA opaco. */
inline void paint(uint8_t* px, int stride, int w, int h, const std::vector<Mark>& all) {
    for (const Mark& m : all) {
        const int xa = std::max(0, static_cast<int>(std::floor(std::min(m.x0, m.x1) - m.r - 1.f))), xb = std::min(w - 1, static_cast<int>(std::ceil(std::max(m.x0, m.x1) + m.r + 1.f)));
        const int ya = std::max(0, static_cast<int>(std::floor(std::min(m.y0, m.y1) - m.r - 1.f))), yb = std::min(h - 1, static_cast<int>(std::ceil(std::max(m.y0, m.y1) + m.r + 1.f)));
        for (int y = ya; y <= yb; ++y)
            for (int x = xa; x <= xb; ++x) {
                const float a = cover(m, x + 0.5f, y + 0.5f) * static_cast<float>(m.argb >> 24) / 255.f;
                if (a <= 0.f) continue;
                uint8_t* p = px + static_cast<size_t>(y) * stride + static_cast<size_t>(x) * 4;
                for (int k = 0; k < 3; ++k) p[k] = static_cast<uint8_t>(std::lround(p[k] + (static_cast<float>((m.argb >> (16 - 8 * k)) & 255) - p[k]) * a));
            }
    }
}

}  // namespace studio::marks
