// Geração dos toques e das linhas dos pincéis em C++ (antes em Kotlin: StampGeometry e StrokeGeometry.parallel).
// O resultado é igual ao do Kotlin: a mesma curva (Béziers com alças a 1/3), o mesmo espaçamento e o mesmo gerador de números
// aleatórios (o LCG de 48 bits do java.util.Random), por isso o mesmo traço dá sempre os mesmos toques, em qualquer parte.
// Cada toque ocupa 5 floats: x, y, tamanho, rotação (rad), opacidade (ver studio_dabs.hpp). Só C++ padrão.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace studio {
namespace brush {

constexpr int kMaxStamps = 20000;
constexpr float kPi = 3.14159265358979323846f;

struct P2 {
    float x, y;
};

/** java.util.Random: mesma sequência para a mesma semente. */
class JavaRandom {
public:
    explicit JavaRandom(int64_t seed) : s_((static_cast<uint64_t>(seed) ^ 0x5DEECE66DULL) & kMask) {}
    float nextFloat() { return static_cast<float>(next(24)) / static_cast<float>(1 << 24); }

private:
    static constexpr uint64_t kMask = (1ULL << 48) - 1;
    int32_t next(int bits) {
        s_ = (s_ * 0x5DEECE66DULL + 0xBULL) & kMask;
        return static_cast<int32_t>(static_cast<int64_t>(s_) >> (48 - bits));
    }
    uint64_t s_;
};

inline float smooth(float t) {
    const float x = std::min(1.f, std::max(0.f, t));
    return x * x * (3.f - 2.f * x);
}

/** As amostras da curva suave no troço [i] (de comprimento [seg]) de [pts], sem o ponto de partida. */
inline std::vector<P2> span(const std::vector<P2>& pts, size_t i, float seg, float step) {
    const size_t last = pts.size() - 1;
    const P2 p0 = pts[i > 0 ? i - 1 : 0], p1 = pts[i], p2 = pts[i + 1], p3 = pts[i + 2 <= last ? i + 2 : last];
    const float d0x = p2.x - p0.x, d0y = p2.y - p0.y, l0 = std::hypot(d0x, d0y);
    const float d3x = p3.x - p1.x, d3y = p3.y - p1.y, l3 = std::hypot(d3x, d3y);
    const float c1x = l0 > 0.f ? p1.x + d0x / l0 * seg / 3.f : p1.x, c1y = l0 > 0.f ? p1.y + d0y / l0 * seg / 3.f : p1.y;
    const float c2x = l3 > 0.f ? p2.x - d3x / l3 * seg / 3.f : p2.x, c2y = l3 > 0.f ? p2.y - d3y / l3 * seg / 3.f : p2.y;
    const int n = std::min(64, std::max(1, static_cast<int>(std::ceil(seg / step))));
    std::vector<P2> out;
    out.reserve(static_cast<size_t>(n));
    for (int k = 1; k <= n; ++k) {
        const float t = static_cast<float>(k) / static_cast<float>(n), u = 1.f - t;
        const float b0 = u * u * u, b1 = 3.f * u * u * t, b2 = 3.f * u * t * t, b3 = t * t * t;
        out.push_back({b0 * p1.x + b1 * c1x + b2 * c2x + b3 * p2.x, b0 * p1.y + b1 * c1y + b2 * c2y + b3 * p2.y});
    }
    return out;
}

/** Amostras a cada ~[step] da curva suave por [pts] (Béziers cúbicas com alças limitadas a 1/3 do segmento). */
inline std::vector<P2> sample(const std::vector<P2>& pts, float step) {
    std::vector<P2> out;
    if (pts.empty()) return out;
    if (pts.size() < 2) { out.push_back(pts[0]); return out; }
    out.push_back(pts[0]);
    const size_t last = pts.size() - 1;
    for (size_t i = 0; i < last; ++i) {
        const float seg = std::hypot(pts[i + 1].x - pts[i].x, pts[i + 1].y - pts[i].y);
        if (seg == 0.f) continue;
        const std::vector<P2> piece = span(pts, i, seg, step);
        out.insert(out.end(), piece.begin(), piece.end());
    }
    return out;
}

inline float pathLength(const std::vector<P2>& s) {
    float total = 0.f;
    for (size_t i = 1; i < s.size(); ++i) total += std::hypot(s[i].x - s[i - 1].x, s[i].y - s[i - 1].y);
    return total;
}

inline void put(std::vector<float>& out, float x, float y, float size, float rot, float alpha) {
    out.push_back(x); out.push_back(y); out.push_back(size); out.push_back(rot); out.push_back(alpha);
}
inline int count(const std::vector<float>& v) { return static_cast<int>(v.size() / 5); }

/** Toques redondos ao longo do traço; com [taper] > 0 o tamanho diminui nas pontas. A rotação é a direção do traço. */
inline std::vector<float> dabs(const std::vector<P2>& points, float width, float taper, float spacingFrac) {
    std::vector<float> out;
    if (points.empty()) return out;
    if (points.size() < 2) { put(out, points[0].x, points[0].y, width, 0.f, 1.f); return out; }
    const float spacing = std::max(0.5f, width * spacingFrac);
    const std::vector<P2> s = sample(points, std::max(0.4f, spacing / 2.f));
    const float total = pathLength(s);
    const float taperLen = std::min(total / 2.4f, width * 3.f);
    const float t = std::min(1.f, std::max(0.f, taper));
    float next = 0.f, travelled = 0.f;
    for (size_t i = 1; i < s.size(); ++i) {
        const P2 a = s[i - 1], b = s[i];
        const float seg = std::hypot(b.x - a.x, b.y - a.y);
        if (seg == 0.f) continue;
        const float tx = (b.x - a.x) / seg, ty = (b.y - a.y) / seg, ang = std::atan2(ty, tx);
        while (next <= travelled + seg) {
            const float d = next - travelled;
            const float edge = std::min(next, total - next);
            const float factor = (t < 0.05f || taperLen <= 0.f) ? 1.f : 1.f - t * 0.9f * (1.f - smooth(edge / taperLen));
            put(out, a.x + tx * d, a.y + ty * d, std::max(0.5f, width * factor), ang, 1.f);
            next += spacing;
            if (count(out) >= kMaxStamps) return out;
        }
        travelled += seg;
    }
    return out;
}

/** Toques do lápis realista: posição e tamanho irregulares, opacidade que sobe nas pontas (sem afinar a espessura). */
inline std::vector<float> penDabs(const std::vector<P2>& points, float width, float spacingFrac, float fadeFactor, float minAlpha,
                                  float jitter, int32_t seed) {
    std::vector<float> out;
    if (points.empty()) return out;
    if (points.size() < 2) { put(out, points[0].x, points[0].y, width, 0.f, 1.f); return out; }
    JavaRandom rnd(seed);
    const float spacing = std::max(0.7f, width * spacingFrac);
    const std::vector<P2> s = sample(points, std::max(0.4f, spacing / 2.f));
    const float total = pathLength(s);
    const float fadeLen = std::min(total / 2.f, width * fadeFactor);
    const float lo = std::min(1.f, std::max(0.f, minAlpha));
    float next = 0.f, travelled = 0.f;
    for (size_t i = 1; i < s.size(); ++i) {
        const P2 a = s[i - 1], b = s[i];
        const float seg = std::hypot(b.x - a.x, b.y - a.y);
        if (seg == 0.f) continue;
        const float tx = (b.x - a.x) / seg, ty = (b.y - a.y) / seg, ang = std::atan2(ty, tx);
        while (next <= travelled + seg) {
            const float d = next - travelled;
            const float edge = std::min(next, total - next);
            const float alpha = fadeLen <= 0.f ? 1.f : lo + (1.f - lo) * smooth(edge / fadeLen);
            const float lat = (rnd.nextFloat() - 0.5f) * 2.f * jitter * width * 0.5f;
            const float size = width * (1.f + (rnd.nextFloat() - 0.5f) * 2.f * jitter);
            put(out, a.x + tx * d - ty * lat, a.y + ty * d + tx * lat, std::max(0.5f, size), ang, alpha);
            next += spacing;
            if (count(out) >= kMaxStamps) return out;
        }
        travelled += seg;
    }
    return out;
}

/** Classes de carimbo (o Kotlin converte a forma do pincel num destes códigos). */
enum Kind : int {
    GRAIN = 1, DOT, LEAF, GRASS, STAR, HAIR, NEEDLE, PETAL, FLAKE, STREAK, RAIN, BOLT, TWIG, DASH,
    FOLLOW = 20,   // segue a direção do traço (linha, seta, onda, ziguezague, risco)
    UPRIGHT = 21,  // "em pé", ligeiramente inclinado (árvores, plantas, chamas, gotas)
    AXIS = 22,     // alinhado aos eixos (geometria, padrões)
    FREE = 23,     // rotação livre
};

/** Carimbos espalhados ao longo do traço (preset com forma): [density] por posição, [scatter], [spacing], [sizeJitter]. */
inline std::vector<float> stamps(const std::vector<P2>& points, float width, int kind, int density, float scatter, float spacing,
                                 float sizeJitter, int32_t seed) {
    std::vector<float> out;
    if (points.empty() || kind <= 0) return out;
    JavaRandom rnd(seed);
    const float r = width / 2.f, spacingDist = std::max(0.5f, width * spacing), twoPi = 2.f * kPi;
    auto emit = [&](float x, float y, float tx, float ty) {
        const float ang = std::atan2(ty, tx);
        for (int k = 0; k < density; ++k) {
            if (count(out) >= kMaxStamps) return;
            const float lat = (rnd.nextFloat() * 2.f - 1.f) * scatter * r;
            const float along = (rnd.nextFloat() * 2.f - 1.f) * scatter * r * 0.5f;
            const float px = x - ty * lat + tx * along, py = y + tx * lat + ty * along;
            const float jit = 1.f - sizeJitter * rnd.nextFloat();
            switch (kind) {
                case GRAIN: { const float a = 0.35f + 0.65f * rnd.nextFloat(); put(out, px, py, std::max(0.5f, width * 0.09f * jit), 0.f, a); break; }
                case DOT: put(out, px, py, std::max(0.5f, width * 0.28f * jit), 0.f, 1.f); break;
                case LEAF: { const float rt = rnd.nextFloat() * twoPi; put(out, px, py, std::max(1.f, width * 0.55f * jit), rt, 1.f); break; }
                case GRASS: {
                    const float sz = width * (0.55f + 0.45f * rnd.nextFloat()) * jit;
                    const float rt = -kPi / 2.f + (rnd.nextFloat() - 0.5f) * 0.9f;
                    put(out, px, py, std::max(1.f, sz), rt, 1.f);
                    break;
                }
                case STAR: {
                    const float rt = rnd.nextFloat() * kPi;
                    const float a = 0.6f + 0.4f * rnd.nextFloat();
                    put(out, px, py, std::max(1.f, width * 0.45f * jit), rt, a);
                    break;
                }
                case HAIR: {
                    const float sz = width * (0.9f + 0.5f * rnd.nextFloat()) * jit;
                    const float rt = ang + (rnd.nextFloat() - 0.5f) * 0.35f;
                    put(out, px, py, std::max(1.f, sz), rt, 1.f);
                    break;
                }
                case NEEDLE: case PETAL: { const float rt = rnd.nextFloat() * twoPi; put(out, px, py, std::max(1.f, width * 0.5f * jit), rt, 1.f); break; }
                case FLAKE: {
                    const float rt = rnd.nextFloat() * kPi;
                    const float a = 0.6f + 0.4f * rnd.nextFloat();
                    put(out, px, py, std::max(1.f, width * 0.4f * jit), rt, a);
                    break;
                }
                case STREAK: {
                    const float sz = width * (0.8f + 0.8f * rnd.nextFloat()) * jit;
                    const float a = 0.5f + 0.5f * rnd.nextFloat();
                    put(out, px, py, std::max(1.f, sz), ang, a);
                    break;
                }
                case RAIN: {
                    const float sz = width * (0.8f + 0.6f * rnd.nextFloat()) * jit;
                    const float rt = kPi / 2.f + 0.25f + (rnd.nextFloat() - 0.5f) * 0.1f;
                    const float a = 0.5f + 0.5f * rnd.nextFloat();
                    put(out, px, py, std::max(1.f, sz), rt, a);
                    break;
                }
                case BOLT: put(out, px, py, std::max(1.f, width * spacing * 1.1f * jit), ang, 1.f); break;
                case TWIG: { const float rt = ang + (rnd.nextFloat() - 0.5f) * 0.8f; put(out, px, py, std::max(1.f, width * 0.8f * jit), rt, 1.f); break; }
                case DASH: put(out, px, py, std::max(1.f, width * 0.9f * jit), ang, 1.f); break;
                case FOLLOW: { const float rt = ang + (rnd.nextFloat() - 0.5f) * 0.08f; put(out, px, py, std::max(1.f, width * 0.9f * jit), rt, 1.f); break; }
                case UPRIGHT: { const float rt = (rnd.nextFloat() - 0.5f) * 0.2f; put(out, px, py, std::max(1.f, width * 0.8f * jit), rt, 1.f); break; }
                case AXIS: put(out, px, py, std::max(1.f, width * 0.6f * jit), 0.f, 1.f); break;
                case FREE: { const float rt = rnd.nextFloat() * twoPi; put(out, px, py, std::max(1.f, width * 0.55f * jit), rt, 1.f); break; }
                default: break;
            }
        }
    };
    const std::vector<P2> s = sample(points, std::max(0.4f, spacingDist / 3.f));
    if (s.size() < 2) { emit(points[0].x, points[0].y, 1.f, 0.f); return out; }
    float next = 0.f, travelled = 0.f;
    for (size_t i = 1; i < s.size(); ++i) {
        const P2 a = s[i - 1], b = s[i];
        const float seg = std::hypot(b.x - a.x, b.y - a.y);
        if (seg == 0.f) continue;
        const float tx = (b.x - a.x) / seg, ty = (b.y - a.y) / seg;
        while (next <= travelled + seg) {
            const float t = next - travelled;
            emit(a.x + tx * t, a.y + ty * t, tx, ty);
            next += spacingDist;
            if (count(out) >= kMaxStamps) return out;
        }
        travelled += seg;
    }
    return out;
}

/**
 * [lines] polilinhas paralelas distribuídas pela espessura (linha dupla, tripla, cerdas...). Saída:
 * [espessura da linha, n pontos por linha, nº de linhas, depois as linhas: x0, y0, x1, y1, ...].
 */
inline std::vector<float> parallel(const std::vector<P2>& points, float width, int lines) {
    const int n = std::max(1, lines);
    const float lw = n <= 5 ? std::max(1.f, width * 0.1f) : std::max(0.8f, width / static_cast<float>(n) * 0.85f);
    const std::vector<P2> s = sample(points, std::min(4.f, std::max(0.5f, lw * 1.5f)));
    const float span = std::max(0.f, width - lw);
    std::vector<float> out;
    out.push_back(lw);
    out.push_back(static_cast<float>(s.size()));
    out.push_back(static_cast<float>(n));
    std::vector<std::vector<P2>> ls(static_cast<size_t>(n));
    for (auto& l : ls) l.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        float nx = 0.f, ny = 0.f;
        if (points.size() >= 2) {
            const P2 a = s[i > 0 ? i - 1 : 0], b = s[i + 1 < s.size() ? i + 1 : s.size() - 1];
            float tx = b.x - a.x, ty = b.y - a.y;
            const float len = std::hypot(tx, ty);
            if (len > 0.f) { tx /= len; ty /= len; }
            nx = -ty; ny = tx;
        }
        for (int k = 0; k < n; ++k) {
            const float off = n == 1 ? 0.f : (static_cast<float>(k) / (static_cast<float>(n) - 1.f) - 0.5f) * span;
            ls[static_cast<size_t>(k)].push_back({s[i].x + nx * off, s[i].y + ny * off});
        }
    }
    for (const auto& l : ls) for (const P2& p : l) { out.push_back(p.x); out.push_back(p.y); }
    return out;
}

}  // namespace brush
}  // namespace studio
