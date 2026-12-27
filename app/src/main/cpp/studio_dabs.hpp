// Toques de pincel (aerógrafo, lápis, cerdas) desenhados em C++ numa só imagem de opacidade, em vez de um desenho do
// ecrã por toque. Antes, cada toque era uma imagem desenhada com filtro de cor, e um pincel grande (toques de centenas de
// píxeis, milhares de toques, camadas com textura) fazia o ecrã engasgar. Agora o custo é limitado:
//  - a imagem cobre só a caixa do traço e nunca passa de kMaxSide píxeis de lado;
//  - o trabalho total (soma das áreas dos toques, em píxeis da imagem) nunca passa de kBudget: se o pincel é enorme a
//    resolução da imagem desce (o traço fica um pouco mais suave, mas nunca trava);
//  - cada toque só toca nos píxeis da sua caixa.
// A composição é a do desenho por toques: a' = a + (1 - a) * (fluxo * opacidade do toque * máscara). Com grão, a cobertura
// acumulada final é cortada uma vez pelos "dentes" do papel (textura fixa na folha): só os picos recebem grafite, como no
// papel real. Só C++ padrão; sem dependências.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace studio {
namespace dabs {

constexpr int kMaxSide = 2400;
constexpr double kBudget = 40e6;      // píxeis de toque (soma das áreas) por traço acabado
constexpr double kLiveBudget = 12e6;  // idem para o traço em curso (refeito a cada imagem do ecrã)

/** Cada toque: x, y, tamanho (diâmetro), rotação (rad), opacidade. */
constexpr int kStride = 5;

struct Plan {
    float x0 = 0, y0 = 0;  // canto superior esquerdo, em unidades da folha
    int w = 0, h = 0;      // píxeis da imagem
    float res = 1.f;       // píxeis da imagem por unidade da folha
    bool ok = false;
};

/**
 * Plano da imagem de toques. A grelha é fixa na folha (a origem é um múltiplo da célula e a resolução só depende do tamanho do pincel
 * [refSize], não da caixa do traço): assim um traço que cresce não muda de escala nem de fase e a textura do traço em curso é a do final.
 */
inline Plan plan(const float* d, int n, double budget = kBudget, float refSize = 0.f, float reach = 1.f) {
    Plan p;
    if (n <= 0) return p;
    float minX = 1e30f, minY = 1e30f, maxX = -1e30f, maxY = -1e30f, maxSize = 0.f;
    double area = 0.0;
    for (int i = 0; i < n; ++i) {
        const float x = d[i * kStride], y = d[i * kStride + 1], s = std::max(0.f, d[i * kStride + 2]);
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(s)) continue;
        const float r = s * 0.5f * reach + 1.5f;  // [reach] > 1: os cantos de uma ponta direita
        minX = std::min(minX, x - r); maxX = std::max(maxX, x + r);
        minY = std::min(minY, y - r); maxY = std::max(maxY, y + r);
        maxSize = std::max(maxSize, s);
        area += static_cast<double>(s) * s * 0.7854;
    }
    if (minX > maxX || minY > maxY) return p;
    const float bw = maxX - minX, bh = maxY - minY;
    // 1,25 píxeis por unidade para toques pequenos (um pouco mais suave, mais natural), 1 para os normais.
    float res = (refSize > 0.f ? refSize : maxSize) < 24.f ? 1.25f : 1.f;
    res = std::min(res, static_cast<float>(kMaxSide) / std::max(bw, bh));
    if (area > 0.0) res = std::min(res, static_cast<float>(std::sqrt(budget / area)));
    res = std::max(res, 0.02f);
    p.res = res;
    p.x0 = std::floor(minX * res) / res;  // alinhada à grelha da folha
    p.y0 = std::floor(minY * res) / res;
    p.w = std::max(1, static_cast<int>(std::ceil((maxX - p.x0) * res)));
    p.h = std::max(1, static_cast<int>(std::ceil((maxY - p.y0) * res)));
    p.ok = true;
    return p;
}

namespace detail {

inline float smooth(float x) {
    x = std::min(1.f, std::max(0.f, x));
    return x * x * (3.f - 2.f * x);
}

/** Intensidade de cada fio de cerda (64 fios): entre (1 - contraste) e 1; muda com [variant]. */
inline std::vector<float> strands(int variant, float amount) {
    const int n = 64;
    uint32_t s = 2463534242u ^ static_cast<uint32_t>(1000 + variant) * 2654435761u;
    auto rnd = [&]() {
        s ^= s << 13; s ^= s >> 17; s ^= s << 5;
        return static_cast<float>(s & 0xFFFFFF) / static_cast<float>(0x1000000);
    };
    std::vector<float> raw(n), sm(n), out(n);
    for (float& v : raw) v = rnd();
    float lo = 1e30f, hi = -1e30f;
    for (int i = 0; i < n; ++i) {
        sm[i] = raw[i] * 0.6f + raw[(i + 1) % n] * 0.2f + raw[(i + n - 1) % n] * 0.2f;
        lo = std::min(lo, sm[i]); hi = std::max(hi, sm[i]);
    }
    const float span = std::max(1e-4f, hi - lo);
    const float a0 = std::min(1.f, std::max(0.f, amount));
    for (int i = 0; i < n; ++i) out[i] = 1.f - a0 * (1.f - (0.15f + 0.85f * (sm[i] - lo) / span));
    return out;
}

/**
 * "Dentes" do papel: a textura [tex] (256x256) misturada com grão fino por píxel e equalizada (valores uniformes em 0..1), para o
 * grão ter sempre contraste ([grit] = 0: a textura já é o relevo certo, só se equaliza): 0 = vale (não recebe grafite), 1 = pico (recebe primeiro).
 */
inline std::vector<float> tooth(const float* tex, float grit = 0.3f) {
    const int n = 256 * 256;
    std::vector<float> v(static_cast<size_t>(n));
    uint32_t h = 2166136261u;
    for (int i = 0; i < n; ++i) {
        h ^= static_cast<uint32_t>(i); h *= 16777619u; h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
        const float fine = static_cast<float>(h & 0xFFFF) / 65535.f;
        v[static_cast<size_t>(i)] = (1.f - grit) * tex[i] + grit * fine;
    }
    float lo = 1e30f, hi = -1e30f;
    for (float x : v) { lo = std::min(lo, x); hi = std::max(hi, x); }
    const float span = std::max(1e-6f, hi - lo);
    const int B = 1024;
    std::vector<int> hist(B, 0);
    for (float x : v) ++hist[std::min(B - 1, static_cast<int>((x - lo) / span * B))];
    std::vector<float> cdf(B);
    int acc = 0;
    for (int b = 0; b < B; ++b) { acc += hist[b]; cdf[b] = static_cast<float>(acc) / static_cast<float>(n); }
    for (float& x : v) x = cdf[std::min(B - 1, static_cast<int>((x - lo) / span * B))];
    return v;
}

/** Grafite que fica no papel: cobertura [c] (0..1, acumulada) num ponto de altura [t] (0 vale .. 1 pico), grão [g]. Só passa onde a pressão vence o vale. */
inline float deposit(float c, float g, float t) {
    const float ge = g * (0.2f + 0.8f * (1.f - c));  // miolo (cobertura cheia) quase sem grão; o grão aparece nas bordas
    const float x = (0.8f * c + t - 0.45f - 0.55f * ge) / 0.45f;
    return std::min(1.f, (0.35f + 0.65f * c) * smooth(x));
}

/**
 * Grafite e giz: a ponta carrega com a força [c] e toca nos pontos do papel conforme a sua altura [t]; nos vales fundos ([g] alto)
 * só chega quando se carrega. Dá meios-tons, como a grafite, em vez de pontos pretos e brancos.
 */
inline float rub(float c, float g, float t) {
    const float h = g * (1.f - t);
    return c * (1.f - 0.5f * h) * smooth((1.15f * c - 0.9f * h + 0.2f) / 0.7f);
}

/**
 * Borda molhada: o pigmento da cobertura [c] junta-se na beira e clareia no meio, como a aguarela ao secar. [cloud]: mancha larga
 * do papel (0..1), que ondula a beira e o tom; [t]: altura do papel, onde o pigmento assenta.
 */
inline float wetEdge(float c, float wet, float cloud, float g, float t) {
    c = std::min(1.f, std::max(0.f, c + wet * 1.6f * (cloud - 0.5f) * c * (1.f - c)));
    const float body = 1.f - 0.62f * wet * smooth((c - 0.3f) / 0.6f);
    const float tone = 1.f - wet * 0.35f * (1.f - cloud);
    return std::min(1.f, smooth(c / 0.3f) * body * tone * (1.f - g * 0.5f * (1.f - t)));
}

/** Amostra com interpolação de uma textura de 256 x 256 que se repete (como a GPU). */
inline float sample(const float* tex, float x, float y) {
    x -= 0.5f; y -= 0.5f;
    const float fx = std::floor(x), fy = std::floor(y), u = x - fx, v = y - fy;
    const int x0 = static_cast<int>(fx) & 255, y0 = static_cast<int>(fy) & 255, x1 = (x0 + 1) & 255, y1 = (y0 + 1) & 255;
    return (tex[y0 * 256 + x0] * (1.f - u) + tex[y0 * 256 + x1] * u) * (1.f - v) + (tex[y1 * 256 + x0] * (1.f - u) + tex[y1 * 256 + x1] * u) * v;
}

/** Cerdas com falhas: a que tem força [s] pinta se a carga [load] ainda chega para ela. */
inline float strandInk(float s, float bristle, float load) {
    const float cut = 0.62f * bristle + 0.75f * (1.f - load);
    return smooth((s - cut + 0.14f) / 0.28f);
}

/** Quanto da ponta cobre o ponto (x, y) do toque, medido nos eixos dele; [r] é meio comprimento. u: 0 no centro, 1 na beira. */
struct TipShape {
    float round = 1.f;
    bool square = false;
    bool exact = false;  // a borda dura fica a meio do píxel certo (os pincéis antigos cortam-na por dentro)
};
inline void tipAt(const TipShape& T, float x, float y, float r, float* u, float* inside) {
    const float rx = std::max(0.25f, r * T.round);
    if (T.square) {
        *u = std::max(std::fabs(x) / rx, std::fabs(y) / r);
        *inside = std::min(rx - std::fabs(x), r - std::fabs(y));
        return;
    }
    const float qx = x * r / rx, d = std::sqrt(qx * qx + y * y);
    *u = d / r;
    const float gx = qx * r / rx, g = d > 1e-4f ? std::sqrt(gx * gx + y * y) / d : 1.f;
    *inside = (r - d) / std::max(1e-4f, g);
}

/** Luz: halo que cresce para dentro e miolo aceso, de beira nítida. [glow] maior = miolo mais largo. */
inline float lamp(float c, float glow) {
    const float e = 1.f - 0.45f * glow, halo = 0.75f * c * (0.3f + 0.7f * c), core = brush::smooth((c - e) / (0.35f * (1.f - e) + 0.02f));
    return halo + (1.f - halo) * core;
}

/** Como a cobertura acumulada passa a tinta: molhada (com a textura larga [cloud]) ou não. */
struct Finish {
    float wet = 0.f;
    const float* cloud = nullptr;
    bool rubbed = false;  // [rub] em vez de [deposit]
    float grit = 0.3f;
    float glow = 0.f;   // luz: [lamp]
};
inline constexpr float kCloudScale = 0.45f;  // as manchas da água são maiores do que o grão

}  // namespace detail

/**
 * Desenha os toques em [out] (ARGB, branco com a opacidade acumulada: 0x00FFFFFF .. 0xFFFFFFFF), w*h valores.
 * [kind]: 0 = toque liso com dureza [hardness]; 1 = cerdas ([bristle] = contraste, [variant] = disposição); 2 = cerdas com falhas.
 * [grain] > 0 aplica a textura [tex] (256x256, valores 0..1) fixa na folha: só os picos do papel recebem tinta.
 */
inline void render(const float* d, int n, const Plan& P, int kind, float hardness, float flow, float bristle, int variant, float grain,
                   const float* tex, uint32_t* out, detail::TipShape tip = {}, detail::Finish finish = {}) {
    const int W = P.w, H = P.h;
    std::vector<float> acc(static_cast<size_t>(W) * H, 0.f);
    const float hd = std::min(1.f, std::max(0.f, std::round(hardness * 20.f) / 20.f));
    const float g = std::min(1.f, std::max(0.f, std::round(grain * 20.f) / 20.f));
    std::vector<float> tt;
    if (g > 0.f && tex != nullptr) tt = detail::tooth(tex, finish.grit);
    const bool useTooth = !tt.empty();
    std::vector<float> strand;
    if (kind != 0) strand = detail::strands(variant, kind == 2 ? 1.f : std::round(bristle * 20.f) / 20.f);
    for (int i = 0; i < n; ++i) {
        const float x = d[i * kStride], y = d[i * kStride + 1], size = d[i * kStride + 2], rot = d[i * kStride + 3];
        const float alpha = std::min(1.f, std::max(0.f, d[i * kStride + 4]));
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(size) || size <= 0.f) continue;
        const float cx = (x - P.x0) * P.res, cy = (y - P.y0) * P.res, r = size * 0.5f * P.res;
        if (r < 0.05f) continue;
        const float reach = tip.square ? r * std::sqrt(1.f + tip.round * tip.round) : r;
        const int xa = std::max(0, static_cast<int>(std::floor(cx - reach - 1.f))), xb = std::min(W - 1, static_cast<int>(std::ceil(cx + reach + 1.f)));
        const int ya = std::max(0, static_cast<int>(std::floor(cy - reach - 1.f))), yb = std::min(H - 1, static_cast<int>(std::ceil(cy + reach + 1.f)));
        const float cs = std::cos(rot), sn = std::sin(rot);
        for (int py = ya; py <= yb; ++py) {
            float* row = &acc[static_cast<size_t>(py) * W];
            const float dy = py + 0.5f - cy;
            for (int px = xa; px <= xb; ++px) {
                const float dx = px + 0.5f - cx;
                if (dx * dx + dy * dy >= (r + 0.5f) * (r + 0.5f) * (tip.square ? 2.f : 1.f)) continue;
                const float lx = dx * cs + dy * sn, ly = -dx * sn + dy * cs;  // nos eixos do toque: ao longo e através do traço
                float u, inside;
                detail::tipAt(tip, lx, ly, r, &u, &inside);
                if (inside <= -0.5f) continue;
                const float edge = std::min(1.f, std::max(0.f, inside + 0.5f));  // borda sem serrilhado
                float a;
                if (kind != 0) {
                    float v = ly / (2.f * r) * 64.f + 31.5f;
                    v = std::min(62.999f, std::max(0.f, v));
                    const int v0 = static_cast<int>(v);
                    const float f = v - static_cast<float>(v0);
                    const float st = strand[static_cast<size_t>(v0)] * (1.f - f) + strand[static_cast<size_t>(v0) + 1] * f;
                    const float mask = u >= 1.f ? 0.f : detail::smooth((1.f - u) / (kind == 2 ? 0.12f : 0.3f));
                    a = flow * mask * (kind == 2 ? detail::strandInk(st, bristle, alpha) : st);
                } else {
                    float mask;
                    if (u >= 1.f) mask = tip.exact && hd >= 1.f ? 1.f : 0.f;
                    else if (u <= hd) mask = 1.f;
                    else mask = detail::smooth((1.f - u) / (1.f - hd));
                    a = flow * alpha * mask * edge;
                }
                if (a > 0.f) row[px] += (1.f - row[px]) * a;
            }
        }
    }
    for (int py = 0; py < H; ++py) {
        for (int px = 0; px < W; ++px) {
            float a = acc[static_cast<size_t>(py) * W + px];
            if (a > 0.f && (useTooth || finish.wet > 0.f)) {  // o papel corta a cobertura acumulada (uma vez), não cada toque: sem halo liso nas bordas
                const float sx = P.x0 + (px + 0.5f) / P.res, sy = P.y0 + (py + 0.5f) / P.res;
                const long tx = static_cast<long>(std::floor(sx)), ty = static_cast<long>(std::floor(sy));
                const float t = useTooth ? 1.f - tt[(((ty % 256) + 256) % 256) * 256 + (((tx % 256) + 256) % 256)] : 1.f;
                if (finish.wet > 0.f)
                    a = detail::wetEdge(a, finish.wet, finish.cloud ? detail::sample(finish.cloud, sx * detail::kCloudScale, sy * detail::kCloudScale) : 0.5f, g, t);
                else a = finish.rubbed ? detail::rub(a, g, t) : detail::deposit(a, g, t);
            }
            if (finish.glow > 0.f && a > 0.f) a = detail::lamp(a, finish.glow);
            const int v = static_cast<int>(std::lround(std::min(1.f, std::max(0.f, a)) * 255.f));
            out[static_cast<size_t>(py) * W + px] = (static_cast<uint32_t>(v) << 24) | 0x00FFFFFFu;
        }
    }
}

}  // namespace dabs
}  // namespace studio

