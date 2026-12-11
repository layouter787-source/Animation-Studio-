// Câmera completa do editor, em C++ (só C++ padrão; a ponte JNI está em studio_camera_jni.hpp).
//
// A câmera é um enquadramento (centro, zoom, rotação) que se move sobre a folha. Cada keyframe tem:
//   - posição na timeline (índice de frame), centro (cx, cy), zoom e rotação;
//   - interpolação até ao keyframe seguinte: linear, ease in, ease out, ease in-out, hold (corte seco) ou curva Bézier própria;
//   - trajetória: reta ou suave (Catmull-Rom, o centro passa pelos keyframes numa curva em vez de em bicos);
//   - giros: voltas completas extra na rotação (a rotação normal escolhe o caminho angular mais curto).
// Além dos keyframes há "tremores" (câmera na mão): ruído suave e determinístico, igual na pré-visualização e na exportação.
// Também: pontos da trajetória (para desenhar), suavização e simplificação de gravações (modo Perform).
//
// Regras (especificação do modo Studio, secção 6): t = clamp((frame − A)/(B − A), 0, 1); u = easing(t); valor = lerp(A, B, u);
// vetores componente a componente; ângulos pelo caminho mais curto; escala protegida contra valores inválidos.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "studio_geom.hpp"

namespace studio::camera {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kMinZoom = 0.05f;
constexpr float kMaxZoom = 40.f;

enum Interp : int { LINEAR = 0, EASE_IN = 1, EASE_OUT = 2, EASE_IN_OUT = 3, HOLD = 4, BEZIER = 5 };

/** Keyframe. A interpolação, a trajetória e os giros descrevem o troço que SAI deste keyframe. */
struct Key {
    float pos = 0;                  // índice de frame (pode ser fracionário nos testes)
    float cx = 0, cy = 0;           // centro, em coordenadas da folha
    float zoom = 1;                 // 1 = vê a folha toda
    float rot = 0;                  // radianos, horário no ecrã
    int interp = LINEAR;
    float bx1 = 0.42f, by1 = 0.f, bx2 = 0.58f, by2 = 1.f;  // curva própria (Interp::BEZIER), como cubic-bezier do CSS
    int turns = 0;                  // voltas completas extra no troço (negativo = sentido contrário)
    bool smooth = false;            // trajetória suave por este keyframe
    int channels = 7;               // canais que este keyframe fixa (CH_POS | CH_ZOOM | CH_ROT): cada canal tem as suas próprias chaves
    bool cycle = false;             // só vale no último keyframe: depois dele o movimento repete-se desde o primeiro
};
/** Canais da câmera com chaves independentes (como os canais X/Y, escala e ângulo do OpenToonz). */
enum Channel : int { CH_POS = 1, CH_ZOOM = 2, CH_ROT = 4, CH_ALL = 7 };
constexpr int kKeyStride = 13;      // pos cx cy zoom rot interp bx1 by1 bx2 by2 turns smooth flags (canais | ciclo << 3)

/** Tremor: ruído suave entre [start, end] (índices de frame), com entrada e saída progressivas. */
struct Shake {
    float start = 0, end = 0;
    float posAmp = 0;               // amplitude do deslocamento (unidades da folha, com zoom 1)
    float rotAmp = 0;               // amplitude da rotação (rad)
    float freq = 6;                 // oscilações por segundo
    float seed = 1;
    float fadeIn = 3, fadeOut = 3;  // frames
};
constexpr int kShakeStride = 8;     // start end posAmp rotAmp freq seed fadeIn fadeOut

struct State {
    float cx = 0, cy = 0, zoom = 1, rot = 0;
};

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float lerpf(float a, float b, float u) { return a + (b - a) * u; }

/** Diferença angular normalizada para (−π, π]. */
inline float wrapAngle(float a) {
    float r = std::fmod(a + kPi, 2.f * kPi);
    if (r < 0.f) r += 2.f * kPi;
    return r - kPi;
}

inline float safeZoom(float z) { return clampf(std::isfinite(z) ? z : 1.f, kMinZoom, kMaxZoom); }

// ---------------------------------------------------------------------------------------------
// Easing
// ---------------------------------------------------------------------------------------------

/** cubic-bezier(x1, y1, x2, y2) como no CSS: dado o tempo t (0..1) devolve a progressão u. y pode passar de 0..1 (ressalto). */
inline float bezierEase(float x1, float y1, float x2, float y2, float t) {
    t = clampf(t, 0.f, 1.f);
    x1 = clampf(x1, 0.f, 1.f);
    x2 = clampf(x2, 0.f, 1.f);
    if (x1 == y1 && x2 == y2) return t;
    auto bx = [&](float s) { const float m = 1.f - s; return 3.f * m * m * s * x1 + 3.f * m * s * s * x2 + s * s * s; };
    auto by = [&](float s) { const float m = 1.f - s; return 3.f * m * m * s * y1 + 3.f * m * s * s * y2 + s * s * s; };
    auto dbx = [&](float s) { const float m = 1.f - s; return 3.f * m * m * x1 + 6.f * m * s * (x2 - x1) + 3.f * s * s * (1.f - x2); };
    float s = t;
    for (int i = 0; i < 8; ++i) {
        const float e = bx(s) - t;
        if (std::fabs(e) < 1e-6f) break;
        const float d = dbx(s);
        if (std::fabs(d) < 1e-6f) break;
        s -= e / d;
    }
    if (!(s >= 0.f && s <= 1.f) || std::fabs(bx(s) - t) > 1e-4f) {  // Newton falhou: bissecção
        float lo = 0.f, hi = 1.f;
        s = t;
        for (int i = 0; i < 40; ++i) {
            if (bx(s) < t) lo = s; else hi = s;
            s = 0.5f * (lo + hi);
        }
    }
    return by(s);
}

/** Progressão do troço que sai do keyframe [k] ao tempo normalizado [t]. */
inline float ease(const Key& k, float t) {
    t = clampf(t, 0.f, 1.f);
    switch (k.interp) {
        case HOLD: return 0.f;
        case EASE_IN: return bezierEase(0.42f, 0.f, 1.f, 1.f, t);
        case EASE_OUT: return bezierEase(0.f, 0.f, 0.58f, 1.f, t);
        case EASE_IN_OUT: return bezierEase(0.42f, 0.f, 0.58f, 1.f, t);
        case BEZIER: return bezierEase(k.bx1, k.by1, k.bx2, k.by2, t);
        default: return t;
    }
}

// ---------------------------------------------------------------------------------------------
// Avaliação dos keyframes
// ---------------------------------------------------------------------------------------------

/** Cópia ordenada por posição, sem keyframes repetidos na mesma posição (fica o último) e com valores válidos. */
inline std::vector<Key> normalized(std::vector<Key> keys) {
    std::stable_sort(keys.begin(), keys.end(), [](const Key& a, const Key& b) { return a.pos < b.pos; });
    std::vector<Key> out;
    for (Key k : keys) {
        k.zoom = safeZoom(k.zoom);
        if (!out.empty() && out.back().pos == k.pos) out.back() = k; else out.push_back(k);
    }
    return out;
}

inline State fromKey(const Key& k) { return {k.cx, k.cy, safeZoom(k.zoom), k.rot}; }

/** Centro no troço [i, i+1] ao parâmetro u (já com easing): reta, ou Hermite com tangentes Catmull-Rom nos keyframes suaves. */
inline Pt segmentPoint(const std::vector<Key>& K, size_t i, float u) {
    const Key &a = K[i], &b = K[i + 1];
    if (!a.smooth && !b.smooth) return {lerpf(a.cx, b.cx, u), lerpf(a.cy, b.cy, u)};
    const float dt = b.pos - a.pos;
    float m0x = b.cx - a.cx, m0y = b.cy - a.cy, m1x = m0x, m1y = m0y;
    if (a.smooth && i > 0) {
        const float k = dt / std::max(1e-6f, b.pos - K[i - 1].pos);
        m0x = (b.cx - K[i - 1].cx) * k;
        m0y = (b.cy - K[i - 1].cy) * k;
    }
    if (b.smooth && i + 2 < K.size()) {
        const float k = dt / std::max(1e-6f, K[i + 2].pos - a.pos);
        m1x = (K[i + 2].cx - a.cx) * k;
        m1y = (K[i + 2].cy - a.cy) * k;
    }
    const float u2 = u * u, u3 = u2 * u;
    const float h00 = 2 * u3 - 3 * u2 + 1, h10 = u3 - 2 * u2 + u, h01 = -2 * u3 + 3 * u2, h11 = u3 - u2;
    return {h00 * a.cx + h10 * m0x + h01 * b.cx + h11 * m1x, h00 * a.cy + h10 * m0y + h01 * b.cy + h11 * m1y};
}

/** Troços de uma só lista de chaves (todos os canais juntos). Sem keyframes: a folha inteira. Fora do intervalo: o mais próximo. */
inline State evalSingle(const std::vector<Key>& K, float p, float sw, float sh) {
    if (K.empty()) return {sw / 2.f, sh / 2.f, 1.f, 0.f};
    if (K.size() == 1 || p <= K.front().pos) return fromKey(K.front());
    if (p >= K.back().pos) return fromKey(K.back());
    size_t i = 0;
    while (i + 2 < K.size() && K[i + 1].pos <= p) ++i;   // maior i com K[i].pos <= p (troço [i, i+1])
    const Key &a = K[i], &b = K[i + 1];
    const float t = (p - a.pos) / std::max(1e-6f, b.pos - a.pos);
    const float u = ease(a, t);
    const Pt c = segmentPoint(K, i, u);
    const float lz = lerpf(std::log(safeZoom(a.zoom)), std::log(safeZoom(b.zoom)), u);   // zoom proporcional
    const float dr = wrapAngle(b.rot - a.rot) + static_cast<float>(a.turns) * 2.f * kPi;
    return {c.x, c.y, safeZoom(std::exp(lz)), a.rot + dr * u};
}

/**
 * Câmera só pelos keyframes (sem tremor) na posição [p]. Cada canal (posição, zoom, rotação) usa só os keyframes que o fixam,
 * por isso o zoom pode ter chaves em frames diferentes dos da posição. Um canal sem nenhuma chave fica no valor base (folha
 * inteira, zoom 1, sem rotação). Se o último keyframe tem [Key::cycle], depois dele o movimento repete-se desde o primeiro.
 */
inline State evalKeys(const std::vector<Key>& K, float p, float sw, float sh) {
    if (K.empty()) return evalSingle(K, p, sw, sh);
    if (K.back().cycle && K.size() >= 2) {
        const float a = K.front().pos, span = K.back().pos - a;
        if (span > 1e-6f && p > K.back().pos) p = a + std::fmod(p - a, span);
    }
    bool all = true;
    for (const Key& k : K) all = all && (k.channels & CH_ALL) == CH_ALL;
    if (all) return evalSingle(K, p, sw, sh);
    auto subset = [&](int ch) {
        std::vector<Key> o;
        for (const Key& k : K) if (k.channels & ch) o.push_back(k);
        return o;
    };
    const State pos = evalSingle(subset(CH_POS), p, sw, sh);
    const State zm = evalSingle(subset(CH_ZOOM), p, sw, sh);
    const State rt = evalSingle(subset(CH_ROT), p, sw, sh);
    return {pos.cx, pos.cy, zm.zoom, rt.rot};
}

// ---------------------------------------------------------------------------------------------
// Tremor (câmera na mão)
// ---------------------------------------------------------------------------------------------

inline float hash01(int32_t n, uint32_t seed) {
    uint32_t h = static_cast<uint32_t>(n) * 374761393u + seed * 668265263u + 0x9E3779B9u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return static_cast<float>(h & 0xFFFFFFu) / 16777215.f;
}

/** Ruído de valor 1D suave em −1..1. */
inline float noise1(float x, uint32_t seed) {
    const float fl = std::floor(x);
    const int32_t i = static_cast<int32_t>(fl);
    const float f = x - fl;
    const float s = f * f * (3.f - 2.f * f);
    return lerpf(hash01(i, seed), hash01(i + 1, seed), s) * 2.f - 1.f;
}

/** Duas oitavas, normalizadas, para o tremor não parecer uma onda. */
inline float shakeNoise(float x, uint32_t seed) { return (noise1(x, seed) + 0.5f * noise1(2.3f * x + 17.f, seed + 101u)) / 1.5f; }

/** Soma dos tremores ativos em [p]. O deslocamento divide pelo zoom: o tremor vê-se com a mesma força no ecrã. */
inline State applyShakes(State s, const std::vector<Shake>& shakes, float p, float fps) {
    const float f = std::max(1.f, fps);
    for (const Shake& k : shakes) {
        if (p < k.start || p > k.end) continue;
        float env = 1.f;
        if (k.fadeIn > 0.f) env = std::min(env, (p - k.start) / k.fadeIn);
        if (k.fadeOut > 0.f) env = std::min(env, (k.end - p) / k.fadeOut);
        env = clampf(env, 0.f, 1.f);
        if (env <= 0.f) continue;
        const float x = p * k.freq / f;
        const uint32_t sd = static_cast<uint32_t>(std::fabs(k.seed) * 7.f) + 1u;
        s.cx += env * k.posAmp * shakeNoise(x, sd * 3u + 1u) / s.zoom;
        s.cy += env * k.posAmp * shakeNoise(x + 37.7f, sd * 5u + 2u) / s.zoom;
        s.rot += env * k.rotAmp * shakeNoise(x + 91.3f, sd * 7u + 3u);
    }
    return s;
}

/** Câmera final: keyframes + tremores. */
inline State eval(const std::vector<Key>& keys, const std::vector<Shake>& shakes, float p, float fps, float sw, float sh) {
    const std::vector<Key> K = normalized(keys);
    return applyShakes(evalKeys(K, p, sw, sh), shakes, p, fps);
}

// ---------------------------------------------------------------------------------------------
// Geometria da saída
// ---------------------------------------------------------------------------------------------

/** Folha → imagem de saída (do tamanho da folha): o centro da câmera vai para o meio da saída. */
inline Affine outputAffine(const State& s, float sw, float sh) {
    const Affine toOrigin = Affine::translate(-s.cx, -s.cy);
    const Affine rot = Affine::around({0, 0}, 1.f, -s.rot, 0.f, 0.f);
    const Affine scale{s.zoom, 0, 0, s.zoom, 0, 0};
    const Affine toCenter = Affine::translate(sw / 2.f, sh / 2.f);
    return toCenter.times(scale).times(rot).times(toOrigin);
}

/** Os quatro cantos do enquadramento na folha (8 números), ou vazio se a transformação não tem inversa. */
inline std::vector<float> corners(const State& s, float sw, float sh) {
    const auto inv = outputAffine(s, sw, sh).inverse();
    std::vector<float> r;
    if (!inv) return r;
    for (Pt p : {Pt{0, 0}, Pt{sw, 0}, Pt{sw, sh}, Pt{0, sh}}) {
        const Pt q = inv->map(p);
        r.push_back(q.x);
        r.push_back(q.y);
    }
    return r;
}

// ---------------------------------------------------------------------------------------------
// Trajetória, suavização e simplificação
// ---------------------------------------------------------------------------------------------

/** Pontos da trajetória do centro (x, y, ...) de um keyframe ao último, [perSegment] pontos por troço; a forma não depende do easing. */
inline std::vector<float> pathPoints(const std::vector<Key>& keys, int perSegment) {
    std::vector<Key> posKeys;
    for (const Key& k : keys) if (k.channels & CH_POS) posKeys.push_back(k);
    const std::vector<Key> K = normalized(posKeys);
    std::vector<float> out;
    if (K.size() < 2) return out;
    const int n = std::max(1, perSegment);
    out.push_back(K[0].cx);
    out.push_back(K[0].cy);
    for (size_t i = 0; i + 1 < K.size(); ++i) {
        for (int s = 1; s <= n; ++s) {
            const Pt p = segmentPoint(K, i, static_cast<float>(s) / static_cast<float>(n));
            out.push_back(p.x);
            out.push_back(p.y);
        }
    }
    return out;
}

/**
 * Suaviza os keyframes com posição em [from, to] (média ponderada triangular, [radius] keyframes para cada lado; zoom em
 * escala logarítmica). O primeiro e o último keyframe do intervalo ficam como estão. Serve para gravações (Perform).
 */
inline std::vector<Key> smoothRange(const std::vector<Key>& keys, float from, float to, int radius) {
    const std::vector<Key> K = normalized(keys);
    std::vector<Key> out = K;
    if (radius < 1) return out;
    int lo = -1, hi = -1;
    for (size_t i = 0; i < K.size(); ++i) {
        if (K[i].pos >= from && K[i].pos <= to) {
            if (lo < 0) lo = static_cast<int>(i);
            hi = static_cast<int>(i);
        }
    }
    if (lo < 0 || hi - lo < 2) return out;
    for (int i = lo + 1; i < hi; ++i) {
        float wsum = 0, x = 0, y = 0, lz = 0, r = 0;
        for (int j = std::max(lo, i - radius); j <= std::min(hi, i + radius); ++j) {
            const float w = static_cast<float>(radius + 1 - std::abs(j - i));
            wsum += w;
            x += w * K[static_cast<size_t>(j)].cx;
            y += w * K[static_cast<size_t>(j)].cy;
            lz += w * std::log(safeZoom(K[static_cast<size_t>(j)].zoom));
            r += w * K[static_cast<size_t>(j)].rot;
        }
        Key& o = out[static_cast<size_t>(i)];
        o.cx = x / wsum;
        o.cy = y / wsum;
        o.zoom = safeZoom(std::exp(lz / wsum));
        o.rot = r / wsum;
    }
    return out;
}

/**
 * Simplifica (Ramer–Douglas–Peucker) os keyframes com posição em [from, to]: tira os que a interpolação linear dos vizinhos
 * já reproduz com erro menor que [tol] (unidades da folha; o zoom e a rotação medem-se em [scale] unidades por unidade de
 * ln(zoom) e por radiano). Os extremos do intervalo ficam. Os keyframes fora do intervalo não mudam.
 */
inline std::vector<Key> simplifyRange(const std::vector<Key>& keys, float from, float to, float tol, float scale) {
    const std::vector<Key> K = normalized(keys);
    std::vector<char> keep(K.size(), 1);
    int lo = -1, hi = -1;
    for (size_t i = 0; i < K.size(); ++i) {
        if (K[i].pos >= from && K[i].pos <= to) {
            if (lo < 0) lo = static_cast<int>(i);
            hi = static_cast<int>(i);
        }
    }
    if (lo < 0 || hi - lo < 2) return K;
    struct Span { int a, b; };
    std::vector<Span> stack{{lo, hi}};
    while (!stack.empty()) {
        const Span sp = stack.back();
        stack.pop_back();
        if (sp.b - sp.a < 2) continue;
        const Key &A = K[static_cast<size_t>(sp.a)], &B = K[static_cast<size_t>(sp.b)];
        float worst = -1.f;
        int wi = -1;
        for (int i = sp.a + 1; i < sp.b; ++i) {
            const Key& M = K[static_cast<size_t>(i)];
            const float u = (M.pos - A.pos) / std::max(1e-6f, B.pos - A.pos);
            const float ex = std::fabs(M.cx - lerpf(A.cx, B.cx, u));
            const float ey = std::fabs(M.cy - lerpf(A.cy, B.cy, u));
            const float ez = scale * std::fabs(std::log(safeZoom(M.zoom)) - lerpf(std::log(safeZoom(A.zoom)), std::log(safeZoom(B.zoom)), u));
            const float er = scale * std::fabs(M.rot - lerpf(A.rot, B.rot, u));
            const float e = std::max(std::max(ex, ey), std::max(ez, er));
            if (e > worst) { worst = e; wi = i; }
        }
        if (worst > tol && wi >= 0) {
            stack.push_back({sp.a, wi});
            stack.push_back({wi, sp.b});
        } else {
            for (int i = sp.a + 1; i < sp.b; ++i) keep[static_cast<size_t>(i)] = 0;
        }
    }
    std::vector<Key> out;
    for (size_t i = 0; i < K.size(); ++i) if (keep[i]) out.push_back(K[i]);
    return out;
}

// ---------------------------------------------------------------------------------------------
// Conversões da/para as listas planas da ponte JNI
// ---------------------------------------------------------------------------------------------

inline std::vector<Key> keysFromFlat(const float* a, int n) {
    std::vector<Key> k;
    for (int i = 0; i < n; ++i) {
        const float* p = a + static_cast<size_t>(i) * kKeyStride;
        Key x;
        x.pos = p[0]; x.cx = p[1]; x.cy = p[2]; x.zoom = p[3]; x.rot = p[4];
        x.interp = static_cast<int>(p[5]);
        x.bx1 = p[6]; x.by1 = p[7]; x.bx2 = p[8]; x.by2 = p[9];
        x.turns = static_cast<int>(p[10]);
        x.smooth = p[11] > 0.5f;
        const int flags = static_cast<int>(p[12]);
        x.channels = (flags & CH_ALL) == 0 ? CH_ALL : (flags & CH_ALL);
        x.cycle = (flags & 8) != 0;
        k.push_back(x);
    }
    return k;
}

inline std::vector<float> keysToFlat(const std::vector<Key>& keys) {
    std::vector<float> o;
    o.reserve(keys.size() * kKeyStride);
    for (const Key& x : keys) {
        const float v[kKeyStride] = {x.pos, x.cx, x.cy, x.zoom, x.rot, static_cast<float>(x.interp), x.bx1, x.by1, x.bx2, x.by2,
                                     static_cast<float>(x.turns), x.smooth ? 1.f : 0.f, static_cast<float>((x.channels & CH_ALL) | (x.cycle ? 8 : 0))};
        o.insert(o.end(), v, v + kKeyStride);
    }
    return o;
}

inline std::vector<Shake> shakesFromFlat(const float* a, int n) {
    std::vector<Shake> s;
    for (int i = 0; i < n; ++i) {
        const float* p = a + static_cast<size_t>(i) * kShakeStride;
        Shake x;
        x.start = p[0]; x.end = p[1]; x.posAmp = p[2]; x.rotAmp = p[3]; x.freq = p[4]; x.seed = p[5]; x.fadeIn = p[6]; x.fadeOut = p[7];
        s.push_back(x);
    }
    return s;
}

}  // namespace studio::camera
