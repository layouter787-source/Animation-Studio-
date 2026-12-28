// Traço acabado em C++: recebe a RECEITA do traço (tipo de pincel e parâmetros já resolvidos) e os pontos, e pinta-o nos tiles
// de um Layer, sem passar pelo Compose. Une os motores que já existiam em C++ (contorno de tinta, toques, cerdas, lápis, linhas
// paralelas, grão) e acrescenta o que faltava: cobertura do traço calculada UMA vez (sem escurecer onde as peças se sobrepõem),
// opacidade do traço como grupo, modos (normal, só onde há tinta, por trás) e borracha.
//
// Tipos:
//  SOLID      contorno de tinta de espessura cheia (pontas por velocidade) - borda dura
//  SOFT_STACK borda suave por 4 passagens empilhadas (traços com dureza < 0,95)
//  DABS_SOFT  toques redondos suaves (aerógrafo, aguarela)
//  DABS_BRISTLE toques com cerdas (óleo, acrílico)
//  DABS_PEN   lápis realista (grafite que se acumula, borda esfumada)
//  LINES      linhas paralelas (borrachas de cerdas)
//  DABS_TIP   ponta descrita por números: chata, giz, spray, cerdas com falhas, borda molhada (studio_tip.hpp)
//  SHAPES     geometria: aparos chatos, linhas com desenho, folhas, relva, estrelas (studio_shapes.hpp)
//  STAMPS     carimbos procedurais (folhagem, relva, fumo, luz...) espalhados ao longo do traço (studio_stamps.hpp)
// O grão (textura fixa na folha) multiplica a cobertura no fim, ou vai dentro dos toques (como no motor de toques).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#include "studio_brush.hpp"
#include "studio_canvas.hpp"
#include "studio_dabs.hpp"
#include "studio_grain.hpp"
#include "studio_ink.hpp"
#include "studio_raster.hpp"
#include "studio_shapes.hpp"
#include "studio_face.hpp"
#include "studio_stamps_raster.hpp"
#include "studio_tip.hpp"
#include "studio_tune.hpp"
#include "studio_xform.hpp"

namespace studio::stroke {

enum Kind : int { SOLID = 0, SOFT_STACK = 1, DABS_SOFT = 2, DABS_BRISTLE = 3, DABS_PEN = 4, LINES = 5, STAMPS = 6, DABS_TIP = 7, SHAPES = 8 };
enum Mode : int { NORMAL = 0, ATOP = 1, UNDER = 2 };

struct Pt {
    float x = 0, y = 0, p = 1, t = 0;  // t: ms desde o início do traço
};

struct Spec {
    int kind = SOLID;
    uint8_t rgb[3] = {0, 0, 0};
    float alpha = 1.f;       // opacidade do traço (grupo)
    bool erase = false;
    int mode = NORMAL;
    float width = 4.f;
    float hardness = 1.f;    // SOLID/SOFT_STACK: dureza da borda; DABS: dureza do toque
    float taper = 0.f;       // pontas de tinta (0 = sem; 1 = normais; até 1,5)
    float endTaper = -1.f;   // ponta do fim (< 0 = igual a taper; 0 no traço em curso)
    bool pen = false;        // caneta natural: espessura segue um pouco a velocidade, pontas redondas quando a mão vai devagar
    // toques
    float spacing = 0.08f;   // fração da espessura (DABS_SOFT)
    float flow = 1.f;
    float dabTaper = 0.f;    // DABS_SOFT: afinar o tamanho nas pontas
    float bristle = 0.f;     // DABS_BRISTLE: contraste das cerdas
    int variant = 0;         // DABS_BRISTLE: disposição das cerdas
    // lápis
    float penSpacing = 0.1f, penFade = 3.f, penJitter = 0.1f;
    int seed = 0;
    // linhas paralelas
    int lines = 1;
    float lineJitter = 0.f;
    // grão
    float grain = 0.f;
    int grainKind = 0;
    // carimbos procedurais (STAMPS): forma, espaçamento (fração do tamanho), variação de tamanho, rotação livre (rad), dispersão, seguir o traço
    int stampKind = 0;
    float stampSpacing = 0.35f, stampSizeJitter = 0.2f, stampRot = 0.f, stampScatter = 0.f;
    bool stampFollow = false;
    float speedWidth = 0.2f; // [pen]: quanto a velocidade afina o traço
    tip::Tip tip;            // DABS_TIP e SHAPES
    tune::Ref tune;          // como a pessoa o afinou; vazio = o pincel tal como é
    float eraserBleed = 1.f; // a borracha contínua é mais larga para não deixar fio de cor
};

/** Cobertura em float (0..1) de uma caixa da folha. */
struct Cov {
    int x0 = 0, y0 = 0, w = 0, h = 0;
    std::vector<float> a, tone;  // [tone]: 0..1, só nos pincéis de tom
    bool empty() const { return w <= 0 || h <= 0; }
    float at(int x, int y) const {
        if (x < x0 || y < y0 || x >= x0 + w || y >= y0 + h) return 0.f;
        return a[static_cast<size_t>(y - y0) * w + (x - x0)];
    }
};

namespace detail {

inline Cov fromMask(const raster::Mask& m) {
    Cov c;
    if (m.empty()) return c;
    c.x0 = m.x0; c.y0 = m.y0; c.w = m.w; c.h = m.h;
    c.a.resize(m.cov.size());
    for (size_t i = 0; i < m.cov.size(); ++i) c.a[i] = m.cov[i] / 255.f;
    return c;
}

/** acc = acc + (1 - acc) * k * add (a união suave de duas coberturas). */
inline void over(Cov& acc, const Cov& add, float k) {
    if (add.empty() || k <= 0.f) return;
    if (acc.empty()) { acc = add; for (auto& v : acc.a) v *= k; return; }
    const int x0 = std::min(acc.x0, add.x0), y0 = std::min(acc.y0, add.y0);
    const int x1 = std::max(acc.x0 + acc.w, add.x0 + add.w), y1 = std::max(acc.y0 + acc.h, add.y0 + add.h);
    if (x0 != acc.x0 || y0 != acc.y0 || x1 != acc.x0 + acc.w || y1 != acc.y0 + acc.h) {
        Cov g;
        g.x0 = x0; g.y0 = y0; g.w = x1 - x0; g.h = y1 - y0;
        g.a.assign(static_cast<size_t>(g.w) * g.h, 0.f);
        for (int y = 0; y < acc.h; ++y)
            std::copy(acc.a.begin() + static_cast<size_t>(y) * acc.w, acc.a.begin() + static_cast<size_t>(y + 1) * acc.w,
                      g.a.begin() + static_cast<size_t>(y + acc.y0 - y0) * g.w + (acc.x0 - x0));
        acc = std::move(g);
    }
    for (int y = 0; y < add.h; ++y) {
        float* d = &acc.a[static_cast<size_t>(y + add.y0 - acc.y0) * acc.w + (add.x0 - acc.x0)];
        const float* s = &add.a[static_cast<size_t>(y) * add.w];
        for (int x = 0; x < add.w; ++x) d[x] += (1.f - d[x]) * k * s[x];
    }
}

inline Cov fromPolys(const std::vector<float>& polys, int W, int H) { return fromMask(raster::fillNonZero(polys, W, H)); }

/** As amostras e os parâmetros de tinta de um traço (os mesmos para o contorno e para a malha). */
inline ink::Params inkParams(const Spec& S, const std::vector<Pt>& pts, float width, float scale, std::vector<ink::Sample>& s) {
    s.resize(pts.size());
    for (size_t i = 0; i < pts.size(); ++i) s[i] = {pts[i].x, pts[i].y, pts[i].p, pts[i].t};
    ink::Params P;
    P.width = width; P.minWidthFraction = 0.01f; P.pressureWidth = 0.f; P.speedWidth = 0.f;
    P.startTaper = std::min(4.f, std::max(0.f, S.taper));
    P.endTaper = std::min(4.f, std::max(0.f, S.endTaper < 0.f ? S.taper : S.endTaper));
    P.taperSize = 1.f; P.taperMs = 100.f; P.smooth = 0.5f; P.scale = scale;
    if (S.pen) { P.speedWidth = S.speedWidth; P.taperSize = 0.9f; P.smooth = 0.3f; P.roundSlow = true; }
    if (S.tune) {
        const tune::Tune& T = *S.tune;
        P.speedWidth = T[tune::FastThin]; P.pressureWidth = T[tune::PressWide];
        P.startThin = 1.f - T[tune::In]; P.endThin = 1.f - T[tune::Out];
        P.startStretch = std::max(1.f, T[tune::InLength]); P.endStretch = std::max(1.f, T[tune::OutLength]);
        if (T.on(tune::Sharp)) { P.roundSlow = false; P.taperSize = 1.f; }
        P.shake = T[tune::Shake]; P.uneven = T[tune::SizeVary];
        P.seed = static_cast<uint32_t>(S.seed);
    }
    return P;
}

/** Polígonos do contorno de tinta; vazio se não há amostras. Um só ponto dá um círculo. */
inline std::vector<float> inkPolys(const Spec& S, const std::vector<Pt>& pts, float width, float scale = 1.f) {
    std::vector<float> out;
    if (pts.empty()) return out;
    if (pts.size() == 1) { ink::detail::circle(out, pts[0].x, pts[0].y, width * 0.5f, scale); return out; }
    std::vector<ink::Sample> s;
    const ink::Params P = inkParams(S, pts, width, scale, s);
    return ink::outline(s, P);
}

/** Toques -> cobertura à resolução da folha (a imagem do motor de toques pode ter resolução menor: amostra-se bilinear). */
inline Cov fromDabs(const std::vector<float>& d, int kind, float hardness, float flow, float bristle, int variant, float grain,
                    const float* tex, int W, int H, float refSize = 0.f, dabs::detail::TipShape tip = {}, dabs::detail::Finish finish = {}) {
    Cov c;
    const int n = static_cast<int>(d.size() / dabs::kStride);
    if (n <= 0) return c;
    const dabs::Plan P = dabs::plan(d.data(), n, dabs::kBudget, refSize, tip.square ? std::sqrt(1.f + tip.round * tip.round) : 1.f);
    if (!P.ok) return c;
    std::vector<uint32_t> img(static_cast<size_t>(P.w) * P.h);
    dabs::render(d.data(), n, P, kind, hardness, flow, bristle, variant, grain, tex, img.data(), tip, finish);
    const int x0 = std::max(0, static_cast<int>(std::floor(P.x0))), y0 = std::max(0, static_cast<int>(std::floor(P.y0)));
    const int x1 = std::min(W, static_cast<int>(std::ceil(P.x0 + P.w / P.res)) + 1), y1 = std::min(H, static_cast<int>(std::ceil(P.y0 + P.h / P.res)) + 1);
    if (x1 <= x0 || y1 <= y0) return c;
    c.x0 = x0; c.y0 = y0; c.w = x1 - x0; c.h = y1 - y0;
    c.a.assign(static_cast<size_t>(c.w) * c.h, 0.f);
    const bool toned = finish.dye >= tone::VOLUME;
    if (toned) c.tone.assign(c.a.size(), 0.f);
    auto px = [&](int ix, int iy) -> float {
        ix = std::min(P.w - 1, std::max(0, ix)); iy = std::min(P.h - 1, std::max(0, iy));
        return static_cast<float>(img[static_cast<size_t>(iy) * P.w + ix] >> 24) / 255.f;
    };
    for (int y = 0; y < c.h; ++y)
        for (int x = 0; x < c.w; ++x) {
            const float u = (x0 + x + 0.5f - P.x0) * P.res - 0.5f, v = (y0 + y + 0.5f - P.y0) * P.res - 0.5f;
            if (u < -1.f || v < -1.f || u > P.w || v > P.h) continue;
            const int iu = static_cast<int>(std::floor(u)), iv = static_cast<int>(std::floor(v));
            const float fu = u - iu, fv = v - iv;
            const float top = px(iu, iv) * (1.f - fu) + px(iu + 1, iv) * fu;
            const float bot = px(iu, iv + 1) * (1.f - fu) + px(iu + 1, iv + 1) * fu;
            const float all = top * (1.f - fv) + bot * fv;
            c.a[static_cast<size_t>(y) * c.w + x] = all;
            if (toned && all > 0.f) {  // o tom conta tanto quanto a tinta que o traz
                float sum = 0.f;
                for (int k = 0; k < 4; ++k) {
                    const int jx = std::min(P.w - 1, std::max(0, iu + (k & 1))), jy = std::min(P.h - 1, std::max(0, iv + (k >> 1)));
                    const uint32_t q = img[static_cast<size_t>(jy) * P.w + jx];
                    sum += (k & 1 ? fu : 1.f - fu) * (k >> 1 ? fv : 1.f - fv) * static_cast<float>(q >> 24) * static_cast<float>(q & 0xFF);
                }
                c.tone[static_cast<size_t>(y) * c.w + x] = sum / (255.f * 255.f * all);
            }
        }
    return c;
}

/** Polígonos de uma polilinha com espessura [w]: um quadrilátero por segmento e círculos nas juntas e pontas (todos com o mesmo sentido). */
inline void lineStroke(std::vector<float>& out, const std::vector<brush::P2>& s, float w, float scale = 1.f) {
    if (s.empty()) return;
    const float r = w * 0.5f;
    if (s.size() == 1) { ink::detail::circle(out, s[0].x, s[0].y, r, scale); return; }
    for (size_t i = 0; i + 1 < s.size(); ++i) {
        const float dx = s[i + 1].x - s[i].x, dy = s[i + 1].y - s[i].y, len = std::hypot(dx, dy);
        if (len < 1e-4f) continue;
        const float nx = -dy / len * r, ny = dx / len * r;
        float q[8] = {s[i].x + nx, s[i].y + ny, s[i + 1].x + nx, s[i + 1].y + ny, s[i + 1].x - nx, s[i + 1].y - ny, s[i].x - nx, s[i].y - ny};
        double area = 0;
        for (int k = 0; k < 4; ++k) area += static_cast<double>(q[2 * k]) * q[2 * ((k + 1) % 4) + 1] - static_cast<double>(q[2 * ((k + 1) % 4)]) * q[2 * k + 1];
        out.push_back(4.f);
        if (area < 0) for (int k = 0; k < 4; ++k) { out.push_back(q[2 * k]); out.push_back(q[2 * k + 1]); }
        else for (int k = 3; k >= 0; --k) { out.push_back(q[2 * k]); out.push_back(q[2 * k + 1]); }
    }
    for (const auto& p : s) ink::detail::circle(out, p.x, p.y, r, scale);
}

}  // namespace detail

/** true se o traço é feito de toques redondos ou de cerdas. */
inline bool isDabs(const Spec& S) { return S.kind == DABS_SOFT || S.kind == DABS_BRISTLE || S.kind == DABS_PEN || S.kind == DABS_TIP; }

/** true se o traço é de luz (miolo branco, halo da cor). */
inline bool isLit(const Spec& S) { return S.kind == DABS_TIP && S.tip.glow > 0.f; }

/** Como a cor varia dentro do traço (tone::Dye). Uma borracha não tem cor. */
inline int dyeKind(const Spec& S) {
    if (S.erase) return tone::FLAT;
    if (S.kind == DABS_TIP || S.kind == SHAPES) return S.tip.dye ? S.tip.dye : isLit(S) ? static_cast<int>(tone::LAMP) : static_cast<int>(tone::FLAT);
    return tone::FLAT;
}
/** O mesmo, com os tons da máscara [m] a partir do píxel [from]. */
inline canvas::Layer::Dye dyeOf(const Spec& S, const raster::Mask& m, size_t from = 0) { return {dyeKind(S), m.tone.empty() ? nullptr : m.tone.data() + from}; }

/** Os toques de um traço e como cada um se pinta (a mesma receita para a CPU e para a GPU). */
struct DabRecipe {
    std::vector<float> dabs;  // dabs::kStride valores por toque
    int kind = 0;             // 0 toque liso, 1 cerdas, 2 cerdas com falhas
    float hardness = 1.f, flow = 1.f, bristle = 0.f;
    int variant = 0;
    dabs::detail::TipShape tip;
};
/** [xy]: os pontos de [pts] já no sítio onde se pinta, com a espessura [width] desse sítio. */
inline DabRecipe dabRecipe(const Spec& S, const std::vector<brush::P2>& xy, float width, const std::vector<Pt>& pts) {
    DabRecipe r;
    if (S.kind == DABS_SOFT) {
        r.dabs = brush::dabs(xy, width, S.dabTaper, S.spacing);
        r.hardness = S.hardness; r.flow = S.flow;
    } else if (S.kind == DABS_BRISTLE) {
        r.dabs = brush::dabs(xy, width, 0.f, 0.06f);
        r.kind = 1; r.hardness = 0.5f; r.flow = 0.7f; r.bristle = S.bristle; r.variant = S.variant;
    } else if (S.kind == DABS_PEN) {
        r.dabs = brush::penDabs(xy, width, S.penSpacing, S.penFade, 0.25f, S.penJitter, S.seed);
        r.hardness = S.hardness; r.flow = S.flow;
    } else if (S.kind == DABS_TIP) {
        r.dabs = tip::dabs(xy, width, S.tip, S.seed);
        r.hardness = S.hardness;
        r.tip = {std::min(1.f, std::max(0.02f, S.tip.round)), S.tip.square, true};
        if (S.tip.bristle > 0.f) { r.kind = 2; r.bristle = S.tip.bristle; r.variant = S.variant; r.flow = tip::bristleFlow(S.tip); }
        if (S.tip.path == tip::MOON) { r.kind = 3; r.hardness = 1.f; }
        if (S.tip.path == tip::SILK) r.kind = 4;
    }
    if (S.tune && S.kind == DABS_TIP && S.tip.path == tip::LINE) {
        const float step = std::max(0.35f, width * std::max(0.01f, S.tip.spacing));  // a mesma conta de tip::dabs
        const bool spray = S.tip.count > 1 || S.tip.dot < 0.5f;
        std::vector<float> force(pts.size()), ms(pts.size());
        for (size_t i = 0; i < pts.size(); ++i) { force[i] = pts[i].p; ms[i] = pts[i].t; }
        tune::Track along(xy, force, ms, std::max(0.4f, step * 0.5f), width / std::max(1e-3f, S.width));
        tune::apply(*S.tune, step, std::max(1, S.tip.count), !spray && S.tip.bristle <= 0.f, S.seed, along, &r.dabs);
    }
    return r;
}

/** Ruído por píxel que cada papel leva por cima da sua textura. */
inline float gritOf(int grainKind) { return grainKind >= grain::kFinePapers ? 0.f : 0.3f; }

/** As passagens de um traço de borda suave: espessura e opacidade de cada uma, da mais larga para o miolo. */
struct SoftStack { float width[4], alpha[4]; };
inline SoftStack softStack(const Spec& S) {
    const float w = S.erase ? S.width + S.eraserBleed : S.width;
    const float h = std::min(1.f, std::max(0.f, S.hardness));
    const float core = w * (0.4f + 0.6f * h), span = w - core;
    return {{w, core + span * 0.66f, core + span * 0.33f, core}, {0.14f, 0.2f, 0.3f, 1.f}};
}

/** As peças de um traço de geometria, na folha: polígonos convexos, todos virados para o mesmo lado. */
inline std::vector<float> shapePolys(const Spec& S, const std::vector<Pt>& pts, std::vector<float>* tones = nullptr) {
    std::vector<brush::P2> xy(pts.size());
    for (size_t i = 0; i < pts.size(); ++i) xy[i] = {pts[i].x, pts[i].y};
    return shapes::build(xy, S.width, S.tip, S.taper, static_cast<uint32_t>(S.seed), dyeKind(S) == tone::VOLUME ? tones : nullptr);
}

/** As formas pousadas de um traço que é feito delas ([shapes::scattered]). */
inline std::vector<shapes::Cast> shapeCasts(const Spec& S, const std::vector<Pt>& pts) {
    std::vector<brush::P2> xy(pts.size());
    for (size_t i = 0; i < pts.size(); ++i) xy[i] = {pts[i].x, pts[i].y};
    return shapes::casts(xy, S.width, S.tip, static_cast<uint32_t>(S.seed), dyeKind(S) == tone::VOLUME);
}

/** Quanto um traço se pode afastar da sua linha, em espessuras. */
inline float reachOf(const Spec& S) {
    if (S.kind == STAMPS) return 4.f;
    const float loose = S.tune ? (*S.tune)[tune::Shake] : 0.f;
    if (S.kind == SHAPES || S.kind == DABS_TIP) return loose + 2.f + S.tip.scatter * 1.5f;
    return 1.5f + loose;
}

/** Cobertura final do traço (já com grão e antes da opacidade de grupo), recortada a W x H.
 *  Sem [X] em píxeis da folha; com [X] diretamente em píxeis do ecrã (contornos calculados na folha e transformados). */
inline Cov coverage(const Spec& S, const std::vector<Pt>& pts, int W, int H, const Xform* X = nullptr) {
    using namespace detail;
    Cov cov;
    if (pts.empty()) return cov;
    const float* tex = S.grain > 0.f ? grain::texture(S.grainKind).data() : nullptr;
    std::vector<brush::P2> xy(pts.size());
    for (size_t i = 0; i < pts.size(); ++i) xy[i] = {pts[i].x, pts[i].y};
    const float k = X ? X->scale : 1.f;
    auto outlineAt = [&](float w) {
        std::vector<float> p = inkPolys(S, pts, w, k);
        if (X) X->applyPolys(p);
        return fromPolys(p, W, H);
    };
    // Toques e carimbos são imagens: geram-se já com os pontos e a espessura em píxeis do destino.
    const float width = S.width * k;
    if (X && S.kind != SOLID && S.kind != SOFT_STACK && S.kind != LINES && S.kind != SHAPES)
        for (auto& p : xy) X->apply(p.x, p.y, &p.x, &p.y);
    bool grainInside = false;
    switch (S.kind) {
        case SOLID: {
            const float w = S.erase ? S.width + S.eraserBleed : S.width;
            cov = outlineAt(w);
            break;
        }
        case SOFT_STACK: {
            const SoftStack k = softStack(S);
            for (int i = 0; i < 4; ++i) over(cov, outlineAt(k.width[i]), k.alpha[i]);
            break;
        }
        case DABS_SOFT:
        case DABS_BRISTLE:
        case DABS_PEN:
        case DABS_TIP: {
            DabRecipe r;
            if (X && ((S.kind == DABS_TIP && tip::physical(S.tip)) || X->angle != 0.f || X->flip)) {  // rodado ou espelhado, a pintura vai junto
                for (size_t i = 0; i < pts.size(); ++i) xy[i] = {pts[i].x, pts[i].y};
                r = dabRecipe(S, xy, S.width, pts);
                for (size_t i = 0; i + dabs::kStride <= r.dabs.size(); i += dabs::kStride) {
                    float* d = &r.dabs[i];
                    X->apply(d[0], d[1], &d[0], &d[1]);
                    d[2] *= X->scale;
                    if (dyeKind(S) != tone::VOLUME) d[3] = X->angle + (X->flip ? -d[3] : d[3]);
                }
            } else r = dabRecipe(S, xy, width, pts);
            dabs::detail::Finish finish;
            if (X) { X->inverseLinear(finish.inv); finish.inv[4] = X->ox; finish.inv[5] = X->oy; }
            if (S.kind == DABS_TIP) {
                finish.rubbed = true;
                finish.grit = gritOf(S.grainKind);
                finish.glow = S.tip.glow;
                finish.dye = dyeKind(S);
                finish.relief = S.tip.relief;
                if (S.tip.fleece > 0.f) {
                    finish.fleece = S.tip.fleece; finish.edge = S.tip.edge; finish.wide = std::max(0.01f, S.width);
                    finish.cloud = grain::texture(13).data();
                }
                if (r.kind >= 3) finish.skin = r.kind == 3 ? &face::moon() : &face::hairs();
                finish.fall = tip::kFall / std::max(0.01f, width);
                finish.mirrored = X && X->flip;
                if (X) { finish.up[0] = std::sin(X->angle); finish.up[1] = -std::cos(X->angle); }
                if (S.tip.wet > 0.f) { finish.wet = S.tip.wet; finish.cloud = grain::texture(4).data(); }
            }
            cov = fromDabs(r.dabs, r.kind, r.hardness, r.flow, r.bristle, r.variant, S.grain, tex, W, H, width, r.tip, finish);
            grainInside = true;
            break;
        }
        case SHAPES: {
            std::vector<float> tones, polys = shapePolys(S, pts, &tones);
            if (X) X->applyPolys(polys);
            if (!tones.empty()) {
                const tone::Field f = tone::fill(polys, tones, W, H);
                cov.x0 = f.x0; cov.y0 = f.y0; cov.w = f.w; cov.h = f.h;
                cov.a.resize(f.cov.size()); cov.tone.resize(f.cov.size());
                for (size_t i = 0; i < f.cov.size(); ++i) { cov.a[i] = f.cov[i] / 255.f; cov.tone[i] = f.tone[i] / 255.f; }
                break;
            }
            cov = fromPolys(polys, W, H);
            break;
        }
        case LINES: {
            const std::vector<float> pl = brush::parallel(xy, S.width, S.lines);
            if (pl.size() < 3) break;
            const float lw = pl[0];
            const int np = static_cast<int>(pl[1]), nl = static_cast<int>(pl[2]);
            grain::JRand rnd(S.seed);
            for (int l = 0; l < nl; ++l) {
                std::vector<brush::P2> line(static_cast<size_t>(np));
                for (int i = 0; i < np; ++i) {
                    const size_t k = 3 + (static_cast<size_t>(l) * np + i) * 2;
                    if (k + 1 < pl.size()) line[static_cast<size_t>(i)] = {pl[k], pl[k + 1]};
                }
                std::vector<float> polys;
                lineStroke(polys, line, lw, k);
                if (X) X->applyPolys(polys);
                over(cov, fromPolys(polys, W, H), 1.f - S.lineJitter * rnd.nextFloat());
            }
            break;
        }
        case STAMPS: {
            std::vector<float> flat;
            const size_t n = std::min<size_t>(pts.size(), 6000);
            const size_t step = pts.size() > n ? (pts.size() + n - 1) / n : 1;
            for (size_t i = 0; i < pts.size(); i += step) { flat.push_back(xy[i].x); flat.push_back(xy[i].y); flat.push_back(std::min(1.f, std::max(0.f, pts[i].p))); }
            stamps::Params sp;
            sp.kind = S.stampKind; sp.size = std::max(1.f, width); sp.spacing = std::max(0.02f, S.stampSpacing);
            sp.sizeJitter = S.stampSizeJitter; sp.rotJitter = S.stampRot; sp.scatter = S.stampScatter; sp.alpha = 1.f;
            sp.followPath = S.stampFollow; sp.seed = static_cast<uint32_t>(S.seed) & 0x7FFFFFu;
            const stamps::Raster r = stamps::raster(flat.data(), static_cast<int>(flat.size() / 3), sp);
            if (r.w <= 0 || r.h <= 0) break;
            const int bx0 = std::max(0, static_cast<int>(std::floor(r.x0))), by0 = std::max(0, static_cast<int>(std::floor(r.y0)));
            const int bx1 = std::min(W, static_cast<int>(std::ceil(r.x0 + r.w / r.scale))), by1 = std::min(H, static_cast<int>(std::ceil(r.y0 + r.h / r.scale)));
            if (bx1 <= bx0 || by1 <= by0) break;
            cov.x0 = bx0; cov.y0 = by0; cov.w = bx1 - bx0; cov.h = by1 - by0;
            cov.a.assign(static_cast<size_t>(cov.w) * cov.h, 0.f);
            auto at = [&](int x, int y) { return (x < 0 || y < 0 || x >= r.w || y >= r.h) ? 0.f : static_cast<float>(r.argb[static_cast<size_t>(y) * r.w + x] >> 24) / 255.f; };
            for (int y = 0; y < cov.h; ++y)
                for (int x = 0; x < cov.w; ++x) {
                    const float fx = (bx0 + x + 0.5f - r.x0) * r.scale - 0.5f, fy = (by0 + y + 0.5f - r.y0) * r.scale - 0.5f;
                    const int ix = static_cast<int>(std::floor(fx)), iy = static_cast<int>(std::floor(fy));
                    const float tx = fx - ix, ty = fy - iy;
                    cov.a[static_cast<size_t>(y) * cov.w + x] = (at(ix, iy) * (1 - tx) + at(ix + 1, iy) * tx) * (1 - ty) + (at(ix, iy + 1) * (1 - tx) + at(ix + 1, iy + 1) * tx) * ty;
                }
            break;
        }
        default: break;
    }
    if (cov.empty()) return cov;
    if (S.grain > 0.f && !grainInside && tex) {
        const float g = std::round(std::min(1.f, std::max(0.f, S.grain)) * 20.f) / 20.f;
        for (int y = 0; y < cov.h; ++y)
            for (int x = 0; x < cov.w; ++x) {
                float cx = cov.x0 + x + 0.5f, cy = cov.y0 + y + 0.5f;
                if (X) X->invert(cx, cy, &cx, &cy);  // o grão é do papel: acompanha a folha, não o ecrã
                cov.a[static_cast<size_t>(y) * cov.w + x] *= 1.f - g * dabs::detail::sample(tex, cx, cy);
            }
    }
    // Borracha contínua cheia: o desenho antigo passava duas vezes (tira o fio de anti-aliasing das bordas).
    if (S.erase && S.kind == SOLID && S.alpha >= 0.999f && S.grain <= 0.f)
        for (auto& v : cov.a) v = 1.f - (1.f - v) * (1.f - v);
    return cov;
}

/** true se o traço é de cor lisa (sem textura): o seu contorno rasteriza-se diretamente, até faixa a faixa. */
inline bool isFlat(const Spec& S) { return S.kind == SOLID && S.grain <= 0.f; }

/** Com zoom, um traço todo fora do ecrã nem se calcula. */
inline bool offScreen(const Spec& S, const std::vector<Pt>& pts, int W, int H, const Xform& X) {
    float minX = 1e30f, minY = 1e30f, maxX = -1e30f, maxY = -1e30f;
    if (X.bent) return false;
    float m[4];
    X.linear(m);
    for (const Pt& p : pts) {
        const float x = X.ox + m[0] * p.x + m[2] * p.y, y = X.oy + m[1] * p.x + m[3] * p.y;
        minX = std::min(minX, x); maxX = std::max(maxX, x); minY = std::min(minY, y); maxY = std::max(maxY, y);
    }
    const float reach = (S.width + S.eraserBleed) * X.scale * reachOf(S) + 4.f;
    return maxX < -reach || maxY < -reach || minX > W + reach || minY > H + reach;
}

/** O contorno de um traço liso, no ecrã. [twice]: borracha cheia, a cobertura aplica-se duas vezes. */
inline raster::Shape flatShape(const Spec& S, const std::vector<Pt>& pts, int W, int H, const Xform* X, bool* twice) {
    *twice = S.erase && S.alpha >= 0.999f;
    if (pts.empty() || (X && offScreen(S, pts, W, H, *X))) return raster::Shape{};
    std::vector<float> polys = detail::inkPolys(S, pts, S.erase ? S.width + S.eraserBleed : S.width, X ? X->scale : 1.f);
    if (X) X->applyPolys(polys);
    return raster::shape(polys.data(), polys.size(), W, H);
}

/** Traço já rasterizado, pronto a misturar numa camada. */
inline raster::Mask prepare(const Spec& S, const std::vector<Pt>& pts, int W, int H, const Xform* X = nullptr) {
    raster::Mask m;
    if (pts.empty()) return m;
    if (isFlat(S)) {  // o caso normal vai direto da máscara, sem passar por vírgula flutuante
        bool twice = false;
        const raster::Shape sh = flatShape(S, pts, W, H, X, &twice);
        m = raster::cover(sh, sh.y0, sh.y1);
        if (twice)
            for (auto& v : m.cov) v = static_cast<uint8_t>(255 - ((255 - v) * (255 - v) + 127) / 255);
        return m;
    }
    if (X && offScreen(S, pts, W, H, *X)) return m;
    const Cov c = coverage(S, pts, W, H, X);
    if (c.empty()) return m;
    m.x0 = c.x0; m.y0 = c.y0; m.w = c.w; m.h = c.h;
    m.cov.resize(c.a.size());
    for (size_t i = 0; i < m.cov.size(); ++i) m.cov[i] = static_cast<uint8_t>(std::lround(std::min(1.f, std::max(0.f, c.a[i])) * 255.f));
    m.tone.resize(c.tone.size());
    for (size_t i = 0; i < m.tone.size(); ++i) m.tone[i] = static_cast<uint8_t>(std::lround(std::min(1.f, std::max(0.f, c.tone[i])) * 255.f));
    return m;
}

inline canvas::Rect blend(canvas::Layer& L, const Spec& S, const raster::Mask& m) {
    if (m.empty()) return canvas::Rect{};
    canvas::Layer::Op op = S.erase ? canvas::Layer::ERASE : S.mode == ATOP ? canvas::Layer::ATOP : S.mode == UNDER ? canvas::Layer::UNDER : canvas::Layer::OVER;
    return L.blendCoverage(m.x0, m.y0, m.w, m.h, m.cov.data(), S.rgb, S.alpha, op, dyeOf(S, m));
}

/** Pinta o traço no layer. Devolve o retângulo alterado. */
inline canvas::Rect render(canvas::Layer& L, const Spec& S, const std::vector<Pt>& pts, const Xform* X = nullptr) {
    return blend(L, S, prepare(S, pts, L.width(), L.height(), X));
}

}  // namespace studio::stroke

