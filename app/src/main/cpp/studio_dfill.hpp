// Balde de tinta sobre o documento: lê o desenho como o utilizador o vê (tinta, preenchimentos anteriores e linhas de fecho de falhas),
// calcula a região com o algoritmo de studio_fill.hpp (fecha frestas, enche por baixo das linhas) e acrescenta o preenchimento ao
// desenho pelo editor com histórico, por isso desfaz-se como qualquer traço.
//
// Linhas de fecho de falhas (como a ferramenta "Close Gap" do Harmony): traços de modo dpaint::kGapCloser. Nunca se veem, mas aqui
// valem como tinta e fecham uma fresta que nenhum fecho automático tapa. Desenham-se com os mesmos pontos e largura de um traço.
//
// Arrastar para preencher (como no Procreate Dreams): o dedo passa por várias regiões e cada uma é preenchida uma vez, num só passo
// de desfazer.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <chrono>
#include <memory>
#include <set>
#include <vector>

#include "studio_dedit.hpp"
#include "studio_dpaint.hpp"
#include "studio_fill.hpp"
#include "studio_fillaa.hpp"

namespace studio::dfill {

/**
 * O eixo de cada traço de tinta, píxel a píxel (0 = nenhum). É parede mesmo onde a tinta tem opacidade 0: pontas afiladas, linhas de
 * espessura 0,3. Uma borracha posterior abre a parede onde apagou (foi de propósito).
 */
inline std::vector<uint8_t> axes(const pdoc::Drawing& d, int W, int H) {
    std::vector<uint8_t> axis(static_cast<size_t>(W) * H, 0);
    auto stamp = [&](int x, int y, uint8_t v, float radius) {
        const int r = static_cast<int>(std::ceil(radius));
        for (int yy = std::max(0, y - r); yy <= std::min(H - 1, y + r); ++yy)
            for (int xx = std::max(0, x - r); xx <= std::min(W - 1, x + r); ++xx) {
                const float dx = static_cast<float>(xx - x), dy = static_cast<float>(yy - y);
                if (radius <= 0.f || dx * dx + dy * dy <= radius * radius) axis[static_cast<size_t>(yy) * W + xx] = v;
            }
    };
    // as paredes de um conjunto (o que o laço levou) fazem-se à parte: as borrachas dele não abrem as outras
    std::vector<uint8_t> rest;
    uint32_t set = 0;
    auto enter = [&](uint32_t next) {
        if (next == set) return;
        if (set) {
            for (size_t i = 0; i < axis.size(); ++i) if (axis[i]) rest[i] = 1;
            axis.swap(rest);
        }
        if (next) { rest.assign(axis.size(), 0); axis.swap(rest); }
        set = next;
    };
    for (const pdoc::Stroke& s : d.strokes) {
        if (s.fillBlob >= 0 || s.imageBlob >= 0 || s.pts.empty()) continue;
        enter(s.set);
        const bool erase = s.erase && s.mode != dpaint::kGapCloser;
        for (std::vector<pdoc::Pt>& pts : cut::pieces(s)) {
            // no sítio mais fino: apagar de mais aqui abria uma falha na linha
            float thin = pdoc::widthOf(s);
            if (erase && s.place.bent) for (size_t i = 0; i < pts.size(); ++i) thin = std::min(thin, pdoc::widthAt(s, pts, i));
            const float rad = erase ? thin * 0.5f + 0.5f : 0.f;
            for (pdoc::Pt& p : pts) s.place.apply(p.x, p.y, &p.x, &p.y);
            float px = pts[0].x, py = pts[0].y;
            stamp(static_cast<int>(std::floor(px)), static_cast<int>(std::floor(py)), !erase, rad);
            for (size_t i = 1; i < pts.size(); ++i) {
                const float qx = pts[i].x, qy = pts[i].y;
                const int steps = std::max(1, static_cast<int>(std::ceil(std::hypot(qx - px, qy - py) / (erase ? std::max(0.4f, rad * 0.25f) : 0.4f))));
                for (int t = 1; t <= steps; ++t) {
                    const float u = static_cast<float>(t) / static_cast<float>(steps);
                    stamp(static_cast<int>(std::floor(px + (qx - px) * u)), static_cast<int>(std::floor(py + (qy - py) * u)), !erase, rad);
                }
                px = qx; py = qy;
            }
        }
    }
    enter(0);
    return axis;
}

/** Os traços do desenho com geometria (tinta e fechos de falhas): cada pedaço à vista, onde está agora. */
template <class F> void walls(const pdoc::Drawing& d, F each) {
    for (const pdoc::Stroke& s : d.strokes) {
        if (s.fillBlob >= 0 || s.imageBlob >= 0 || s.pts.empty() || (s.erase && s.mode != dpaint::kGapCloser)) continue;
        for (std::vector<pdoc::Pt>& pts : cut::pieces(s)) {
            if (pts.empty()) continue;
            std::vector<float> wide(pts.size(), pdoc::widthOf(s));
            if (s.place.bent) for (size_t i = 0; i < pts.size(); ++i) wide[i] = pdoc::widthAt(s, pts, i);
            for (pdoc::Pt& p : pts) s.place.apply(p.x, p.y, &p.x, &p.y);
            each(s, pts, wide);
        }
    }
}

/** A folha como o balde a vê, e os eixos dos traços com precisão abaixo do píxel. */
struct Sheet {
    Ground ground;
    std::vector<fillaa::Seg> segs, closed;  // [closed]: as linhas que faltam entre pontas
};

/** Até onde a ponta de um traço procura a linha a que devia chegar, sem contar a tinta das duas. */
constexpr float kGap = 24.f;

inline void joinEnds(Sheet& s, const pdoc::Drawing& d) {
    struct Bit { float ax, ay, bx, by, half, from; int line; };
    struct End { float x, y, half, at; int line; };
    std::vector<Bit> bits;
    std::vector<End> ends;
    int line = 0;
    float most = 0.f;
    walls(d, [&](const pdoc::Stroke&, const std::vector<pdoc::Pt>& p, const std::vector<float>& wide) {
        float run = 0.f;
        for (size_t i = 1; i < p.size(); ++i) {
            bits.push_back({p[i - 1].x, p[i - 1].y, p[i].x, p[i].y, wide[i] * 0.5f, run, line});
            run += std::hypot(p[i].x - p[i - 1].x, p[i].y - p[i - 1].y);
            most = std::max(most, wide[i] * 0.5f);
        }
        ends.push_back({p.front().x, p.front().y, wide.front() * 0.5f, 0.f, line});
        ends.push_back({p.back().x, p.back().y, wide.back() * 0.5f, run, line});
        ++line;
    });
    const int W = s.ground.w, H = s.ground.h;
    constexpr float kCell = 32.f;
    const int gw = static_cast<int>(static_cast<float>(W) / kCell) + 1, gh = static_cast<int>(static_cast<float>(H) / kCell) + 1;
    std::vector<std::vector<int>> grid(static_cast<size_t>(gw) * gh);
    const auto span = [&](float lo, float hi, int count, int* a, int* b) { *a = std::max(0, static_cast<int>(std::floor(lo / kCell))); *b = std::min(count - 1, static_cast<int>(std::floor(hi / kCell))); };
    for (size_t i = 0; i < bits.size(); ++i) {
        const Bit& b = bits[i];
        int x0, x1, y0, y1;
        span(std::min(b.ax, b.bx), std::max(b.ax, b.bx), gw, &x0, &x1); span(std::min(b.ay, b.by), std::max(b.ay, b.by), gh, &y0, &y1);
        for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) grid[static_cast<size_t>(y) * gw + x].push_back(static_cast<int>(i));
    }
    for (const End& e : ends) {
        const float reach = kGap + e.half + most;
        int x0, x1, y0, y1;
        span(e.x - reach, e.x + reach, gw, &x0, &x1); span(e.y - reach, e.y + reach, gh, &y0, &y1);
        float best = 1e9f, tx = 0.f, ty = 0.f;
        for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) for (const int i : grid[static_cast<size_t>(y) * gw + x]) {
            const Bit& b = bits[static_cast<size_t>(i)];
            const float ex = b.bx - b.ax, ey = b.by - b.ay, l2 = ex * ex + ey * ey;
            const float t = l2 > 0.f ? std::min(1.f, std::max(0.f, ((e.x - b.ax) * ex + (e.y - b.ay) * ey) / l2)) : 0.f;
            const float qx = b.ax + ex * t, qy = b.ay + ey * t, far = std::hypot(e.x - qx, e.y - qy);
            if (far - e.half - b.half > kGap || far >= best) continue;
            // no próprio traço só conta o que já deu a volta: o resto é a linha a chegar à ponta
            if (b.line == e.line && std::fabs(b.from + std::sqrt(l2) * t - e.at) < far * 2.5f + 4.f) continue;
            best = far; tx = qx; ty = qy;
        }
        if (best > 1e8f || best < 0.5f) continue;
        const float xy[4] = {e.x, e.y, tx, ty};
        std::vector<fillaa::Seg> one;
        fillaa::addPolyline(one, xy, 2, 0.f);
        s.closed.insert(s.closed.end(), one.begin(), one.end());
        const int steps = static_cast<int>(std::ceil(best / 0.4f));
        for (int k = 0; k <= steps; ++k) {
            const float u = static_cast<float>(k) / static_cast<float>(steps);
            const int x = static_cast<int>(std::floor(e.x + (tx - e.x) * u)), y = static_cast<int>(std::floor(e.y + (ty - e.y) * u));
            if (x >= 0 && y >= 0 && x < W && y < H) s.ground.joins.push_back(y * W + x);
        }
    }
}

/**
 * O que o balde já leu de um desenho. Ler uma folha com centenas de traços é pintá-los todos; ora entre dois toques do balde a tinta é a mesma, por isso
 * só se pinta o que entretanto se juntou. [warm] adianta esse trabalho aos bocadinhos, enquanto ninguém mexe, para o primeiro toque também ser logo.
 */
class Memory {
public:
    enum Bit : uint8_t { Ink = 1, Under = 2, Rough = 4 };  // tinta; o que está por baixo dela (baldes, imagens) e o que o apaga; com textura

    /** Lê o que falta. false = acabou-se o tempo ([ms] < 0: sem limite). */
    bool follow(pstore::Project& P, int64_t drawing, int w, int h, double ms = -1) {
        const auto d = P.doc.drawings.find(drawing);
        if (d == P.doc.drawings.end()) return true;
        if (w != w_ || h != h_ || drawing != drawing_) { clear(); w_ = w; h_ = h; drawing_ = drawing; }
        const auto from = std::chrono::steady_clock::now();
        const auto late = [&] { return ms >= 0 && std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count() > ms; };
        std::vector<pdoc::Stroke>& all = d->second.strokes;
        bits.assign(all.size(), 0);
        bool under = false;
        for (size_t i = 0; i < all.size(); ++i) {
            pdoc::Stroke& s = all[i];
            if (s.mode == dpaint::kGapCloser) continue;
            if (!s.uid) s.uid = pdoc::freshUid();
            const bool below = s.fillBlob >= 0 || s.imageBlob >= 0;
            under = under || below;
            bits[i] = static_cast<uint8_t>((below ? 0 : Ink) | (below || s.erase ? Under : 0));
        }
        if (!paint(P, d->second, Ink, ink_, late)) return false;
        if (!under) { paint_ = {}; }
        else if (!paint(P, d->second, Under, paint_, late)) return false;
        for (size_t i = 0; i < all.size(); ++i) if ((bits[i] & Ink) && rough_.count(all[i].uid)) bits[i] |= Rough;
        return true;
    }
    const canvas::Layer* ink() const { return ink_.layer.get(); }
    const canvas::Layer* paint() const { return paint_.layer.get(); }
    void clear() { ink_ = {}; paint_ = {}; rough_.clear(); bits.clear(); drawing_ = -1; }

    std::vector<uint8_t> bits;  // um por traço do documento

private:
    struct Had {
        uint64_t uid; Xform place; uint32_t set; std::vector<std::shared_ptr<const pdoc::Cut>> cuts;
        bool is(const pdoc::Stroke& s) const { return uid == s.uid && place == s.place && set == s.set && cuts == s.cuts; }
    };
    struct Kept { std::vector<Had> had; std::unique_ptr<canvas::Layer> layer; };

    template <class Late> bool paint(pstore::Project& P, const pdoc::Drawing& d, uint8_t which, Kept& k, const Late& late) {
        std::vector<size_t> list;
        for (size_t i = 0; i < d.strokes.size(); ++i) if (bits[i] & which) list.push_back(i);
        bool same = k.layer && k.had.size() <= list.size();
        for (size_t i = 0; same && i < k.had.size(); ++i) same = k.had[i].is(d.strokes[list[i]]);
        if (same && !k.had.empty() && k.had.size() < list.size()) same = !k.had.back().set || k.had.back().set != d.strokes[list[k.had.size()]].set;  // um conjunto pinta-se inteiro
        if (!same) { k.had.clear(); k.layer = std::make_unique<canvas::Layer>(w_, h_); }
        constexpr size_t kAtOnce = 4;  // um por núcleo: quem toca no ecrã não espera
        while (k.had.size() < list.size()) {
            if (late()) return false;
            std::vector<dpaint::Item> items;
            const size_t first = k.had.size();
            for (size_t n = first; n < list.size() && (n < first + kAtOnce || (d.strokes[list[n]].set && d.strokes[list[n]].set == d.strokes[list[n - 1]].set)); ++n) {
                const pdoc::Stroke& s = d.strokes[list[n]];
                k.had.push_back({s.uid, s.place, s.set, s.cuts});
                dpaint::Item it;
                if (!dpaint::itemAt(P, drawing_, list[n], true, &it)) continue;
                if (which == Ink && !render::isErase(it.el) && it.el.spec.kind != stroke::SOLID && it.el.spec.kind != stroke::SOFT_STACK) rough_.insert(s.uid);
                items.push_back(std::move(it));
            }
            dpaint::paintItems(*k.layer, items, nullptr, [](const dpaint::Item&) { return true; });
        }
        return true;
    }

    int64_t drawing_ = -1;
    int w_ = 0, h_ = 0;
    Kept ink_, paint_;
    std::set<uint64_t> rough_;
};

inline Sheet read(pstore::Project& P, int64_t drawingId, int W, int H, Memory* memory = nullptr) {
    Sheet s;
    Ground& g = s.ground;
    g.w = W; g.h = H;
    g.ink.assign(g.size(), 0);
    const auto found = P.doc.drawings.find(drawingId);
    if (found == P.doc.drawings.end()) return s;
    const pdoc::Drawing& d = found->second;
    Memory own;
    Memory& M = memory ? *memory : own;
    M.follow(P, drawingId, W, H);
    const auto read = [&](const canvas::Layer& L, auto put) {
        for (int ty = 0; ty < L.tileRows(); ++ty) for (int tx = 0; tx * canvas::kTile < W; ++tx) {
            const canvas::Tile* const t = L.tile(tx, ty);
            if (!t) continue;
            const int x0 = tx * canvas::kTile, x1 = std::min(W, x0 + canvas::kTile);
            for (int y = ty * canvas::kTile; y < std::min(H, (ty + 1) * canvas::kTile); ++y) {
                const uint8_t* p = t->data() + (y % canvas::kTile) * canvas::kTile * 4;
                for (int x = x0; x < x1; ++x, p += 4) if (p[3]) put(static_cast<size_t>(y) * W + x, p);
            }
        }
    };
    if (M.ink()) read(*M.ink(), [&](size_t i, const uint8_t* p) { g.ink[i] = p[3]; });
    std::unique_ptr<canvas::Layer> gaps;
    for (const pdoc::Stroke& s0 : d.strokes) {  // as linhas de fecho de falhas: tinta opaca, só para o balde
        if (s0.mode != dpaint::kGapCloser || s0.pts.empty()) continue;
        pdoc::Stroke c = s0;
        c.mode = 0; c.erase = false; c.brush.clear(); c.color = 0xFF000000u; c.hardness = 1.f; c.taper = 0.f;
        c.tune.reset();
        c.fillBlob = c.imageBlob = -1;
        dpaint::Item it;
        if (!gaps) gaps = std::make_unique<canvas::Layer>(W, H);
        if (dpaint::inkItem(c, false, &it)) dpaint::paintItem(*gaps, it);
    }
    if (gaps) read(*gaps, [&](size_t i, const uint8_t* p) { g.ink[i] = static_cast<uint8_t>(p[3] + (g.ink[i] * (255 - p[3]) + 127) / 255); });
    if (M.paint()) {
        g.paint.assign(g.size(), 0u);
        read(*M.paint(), [&](size_t i, const uint8_t* p) {
            const int a = p[3];
            if (a == 255) { g.paint[i] = 0xFF000000u | static_cast<uint32_t>(p[0]) << 16 | static_cast<uint32_t>(p[1]) << 8 | p[2]; return; }
            uint32_t v = static_cast<uint32_t>(a) << 24;
            for (int m = 0; m < 3; ++m) v |= static_cast<uint32_t>(std::min(255, (p[m] * 255 + a / 2) / a)) << (16 - 8 * m);
            g.paint[i] = v;
        });
    }
    g.axis = axes(d, W, H);
    // o corpo dos traços com textura: o papel que se vê lá dentro é grão
    const bool rough = std::any_of(M.bits.begin(), M.bits.end(), [](uint8_t b) { return b & Memory::Rough; });
    if (rough) g.body.assign(g.size(), 0);
    walls(d, [&](const pdoc::Stroke& s0, const std::vector<pdoc::Pt>& p, const std::vector<float>& wide) {
        std::vector<float> xy;
        for (const pdoc::Pt& q : p) { xy.push_back(q.x); xy.push_back(q.y); }
        fillaa::addPolyline(s.segs, xy.data(), p.size(), 0.f, wide.data());
        if (!(M.bits[static_cast<size_t>(&s0 - d.strokes.data())] & Memory::Rough)) return;
        for (size_t i = 0; i < p.size(); ++i) {
            const pdoc::Pt &a = p[i ? i - 1 : 0], &b = p[i];
            const float r = wide[i] * 0.45f, len = std::hypot(b.x - a.x, b.y - a.y);
            const int steps = std::max(1, static_cast<int>(std::ceil(len / std::max(0.5f, r * 0.4f))));
            for (int t = 1; t <= steps; ++t) {
                const float u = static_cast<float>(t) / static_cast<float>(steps), x = a.x + (b.x - a.x) * u, y = a.y + (b.y - a.y) * u;
                for (int yy = std::max(0, static_cast<int>(y - r)); yy <= std::min(H - 1, static_cast<int>(y + r)); ++yy) {
                    const float dy = static_cast<float>(yy) + 0.5f - y, half = r * r - dy * dy;
                    if (half <= 0.f) continue;
                    const float k = std::sqrt(half);
                    const int x0 = std::max(0, static_cast<int>(std::floor(x - k))), x1 = std::min(W - 1, static_cast<int>(std::ceil(x + k)));
                    if (x1 >= x0) std::memset(&g.body[static_cast<size_t>(yy) * W + x0], 1, static_cast<size_t>(x1 - x0 + 1));
                }
            }
        }
    });
    joinEnds(s, d);
    return s;
}

/** Máscara (1 = preencher) -> dados do preenchimento: x, y, w, h, bits da unidade (1.0), corridas alternadas começando por "desligado". Vazio se a máscara está vazia. */
inline std::vector<int32_t> encode(const std::vector<uint8_t>& mask, int W, int H) {
    if (W < 1 || H < 1 || mask.size() != static_cast<size_t>(W) * H) return {};
    int x0 = W, y0 = H, x1 = -1, y1 = -1;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x)
            if (mask[static_cast<size_t>(y) * W + x]) { x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); }
    if (x1 < 0) return {};
    const int bw = x1 - x0 + 1, bh = y1 - y0 + 1;
    std::vector<int32_t> out = {x0, y0, bw, bh, 0};
    const float unit = 1.f;
    std::memcpy(&out[4], &unit, 4);
    bool on = false;
    int32_t run = 0;
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            const bool v = mask[static_cast<size_t>(y) * W + x] != 0;
            if (v == on) { ++run; continue; }
            out.push_back(run);
            run = 1;
            on = v;
        }
    out.push_back(run);
    return out;
}

/** Região que o balde preenche ao tocar em (sx, sy); vazia se não há onde. */
inline std::vector<uint8_t> region(const Sheet& s, int sx, int sy, const FillParams& P = {}) { return computeFill(s.ground, sx, sy, P); }

/** A região do toque já com a borda suave; vazio se não há onde. */
inline std::vector<int32_t> regionSmooth(const Sheet& s, int sx, int sy, const FillParams& P, FillDetail* d) {
    const int W = s.ground.w, H = s.ground.h;
    if (computeFill(s.ground, sx, sy, P, d).empty()) return {};
    if (!d->closed) return fillaa::encode(*d, W, H, &s.segs, s.ground.paint);
    std::vector<fillaa::Seg> all = s.segs;
    all.insert(all.end(), s.closed.begin(), s.closed.end());
    return fillaa::encode(*d, W, H, &all, s.ground.paint);
}

inline bool addFill(dedit::Editor& ed, pstore::Project& P, int64_t drawingId, const std::vector<int32_t>& data, uint32_t argb, bool inside = false, cut::Cuts cuts = {}) {
    if (data.empty()) return false;
    pstore::StrokeIn in;
    in.color = argb;
    in.fill = data.data();
    in.fillLen = data.size();
    pdoc::Stroke s;
    P.makeStroke(in, &s);
    if (inside) s.mode = 1;  // só onde já há tinta
    s.cuts = std::move(cuts);
    return ed.addStroke(drawingId, std::move(s));
}

/** Os baldes que a tinta nova tapa por inteiro: ficavam por baixo a aparecer na borda, e o desenho a crescer a cada mudança de cor. */
inline std::vector<size_t> buried(pstore::Project& P, int64_t drawingId, int W, int H, const std::vector<int32_t>& data) {
    std::vector<size_t> out;
    const std::vector<pdoc::Stroke>& all = P.doc.drawings[drawingId].strokes;
    render::Element e;
    e.kind = render::Element::FILL;
    e.fill.x = data[0]; e.fill.y = data[1]; e.fill.w = data[2]; e.fill.h = data[3];
    std::memcpy(&e.fill.unit, &data[4], 4);
    e.fill.runs.assign(data.begin() + 5, data.end());
    raster::Mask now;
    for (size_t i = 0; i < all.size(); ++i) {
        if (all[i].fillBlob < 0 || all[i].erase || all[i].set || !all[i].place.identity()) continue;
        dpaint::Item it;
        if (!dpaint::itemAt(P, drawingId, i, true, &it)) continue;
        const raster::Mask was = render::fillMaskCover(it.el, W, H);
        if (was.empty()) continue;
        if (now.empty()) now = render::fillMaskCover(e, W, H);
        bool hidden = !now.empty();
        for (int y = 0; y < was.h && hidden; ++y) for (int x = 0; x < was.w; ++x) {
            const int c = was.cov[static_cast<size_t>(y) * was.w + x], u = was.x0 + x - now.x0, v = was.y0 + y - now.y0;
            if (c && (u < 0 || v < 0 || u >= now.w || v >= now.h || now.cov[static_cast<size_t>(v) * now.w + u] + 1 < c)) { hidden = false; break; }
        }
        if (hidden) out.push_back(i);
    }
    return out;
}

/** Tocar em tinta cheia: muda a cor do traço de cima e dos da mesma cor pegados a ele. */
inline bool dye(dedit::Editor& ed, pstore::Project& P, int64_t drawingId, int W, int H, int sx, int sy, uint32_t argb) {
    const std::vector<pdoc::Stroke>& all = P.doc.drawings[drawingId].strokes;
    std::vector<dpaint::Item> items;
    dpaint::loadDrawing(P, drawingId, &items, true);
    const auto ink = [](const dpaint::Item& it) { return !it.isImage && !render::isFill(it.el) && !render::isErase(it.el); };
    uint32_t color = 0;
    bool found = false;
    for (size_t k = items.size(); k-- > 0 && !found;) {
        if (!ink(items[k])) continue;
        canvas::Layer L(W, H);
        dpaint::paintItem(L, items[k]);
        uint8_t p[4];
        L.pixel(sx, sy, p);
        if (p[3] >= 100) { color = all[items[k].stroke].color; found = true; }
    }
    if (!found || color == argb) return false;
    // a mancha dessa cor onde se tocou
    canvas::Layer L(W, H);
    dpaint::paintItems(L, items, nullptr, [&](const dpaint::Item& it) { return ink(it) ? all[it.stroke].color == color : !it.isImage && render::isErase(it.el); });
    std::vector<uint8_t> in(static_cast<size_t>(W) * H, 0);
    std::vector<int> stack{sy * W + sx};
    in[static_cast<size_t>(stack[0])] = 1;
    while (!stack.empty()) {
        const int i = stack.back(), x = i % W, y = i / W;
        stack.pop_back();
        const auto look = [&](int u, int v) {
            if (u < 0 || v < 0 || u >= W || v >= H || in[static_cast<size_t>(v) * W + u]) return;
            uint8_t p[4];
            L.pixel(u, v, p);
            if (p[3] < 16) return;
            in[static_cast<size_t>(v) * W + u] = 1;
            stack.push_back(v * W + u);
        };
        look(x - 1, y); look(x + 1, y); look(x, y - 1); look(x, y + 1);
    }
    std::vector<size_t> which;
    for (size_t i = 0; i < all.size(); ++i) {
        const pdoc::Stroke& s = all[i];
        if (s.color != color || s.erase || s.fillBlob >= 0 || s.imageBlob >= 0 || s.mode == dpaint::kGapCloser) continue;
        bool hit = false;
        for (const std::vector<pdoc::Pt>& pts : cut::pieces(s)) for (const pdoc::Pt& p : pts) {
            float x, y;
            s.place.apply(p.x, p.y, &x, &y);
            const int u = static_cast<int>(std::floor(x)), v = static_cast<int>(std::floor(y));
            hit = hit || (u >= 0 && v >= 0 && u < W && v < H && in[static_cast<size_t>(v) * W + u]);
        }
        if (hit) which.push_back(i);
    }
    if (which.empty()) return false;
    ed.beginGroup();
    for (size_t from = 0, to; from < which.size(); from = to) {  // os seguidos vão juntos: um traço de cada vez era lento em rabiscos
        for (to = from + 1; to < which.size() && which[to] == which[to - 1] + 1;) ++to;
        std::vector<pdoc::Stroke> fresh(all.begin() + static_cast<std::ptrdiff_t>(which[from]), all.begin() + static_cast<std::ptrdiff_t>(which[to - 1] + 1));
        for (pdoc::Stroke& s : fresh) { s.color = argb; s.uid = pdoc::freshUid(); }
        ed.removeStrokes(drawingId, std::vector<size_t>(which.begin() + static_cast<std::ptrdiff_t>(from), which.begin() + static_cast<std::ptrdiff_t>(to)));
        ed.insertStrokes(drawingId, which[from], std::move(fresh));
    }
    ed.endGroup();
    return true;
}

/** Pinta a região [data]: o que ela tapa por inteiro sai. Um só passo de desfazer. */
inline bool lay(dedit::Editor& ed, pstore::Project& P, int64_t drawingId, int W, int H, const std::vector<int32_t>& data, uint32_t argb, bool inside, cut::Cuts cuts) {
    if (data.empty()) return false;
    std::vector<size_t> old;
    if ((argb >> 24) == 255 && !inside && cuts.empty()) old = buried(P, drawingId, W, H, data);
    if (old.empty()) return addFill(ed, P, drawingId, data, argb, inside, std::move(cuts));
    ed.beginGroup();
    ed.removeStrokes(drawingId, old);
    const bool done = addFill(ed, P, drawingId, data, argb);
    ed.endGroup();
    return done;
}

/**
 * Um toque: preenche a região de (sx, sy) com [argb]; em tinta cheia, muda-lhe a cor. false se não há onde. Com uma área marcada
 * ([cuts]) nunca se muda a cor de um traço, que sairia dela.
 */
inline bool bucket(dedit::Editor& ed, pstore::Project& P, int64_t drawingId, int W, int H, int sx, int sy, uint32_t argb, const FillParams& params = FillParams{}, bool inside = false, cut::Cuts cuts = {}, Memory* memory = nullptr) {
    if (sx < 0 || sy < 0 || sx >= W || sy >= H || P.doc.drawings.find(drawingId) == P.doc.drawings.end()) return false;
    const Sheet s = read(P, drawingId, W, H, memory);
    FillDetail d;
    const std::vector<int32_t> data = regionSmooth(s, sx, sy, params, &d);
    if (d.onInk && cuts.empty()) return dye(ed, P, drawingId, W, H, sx, sy, argb);
    return lay(ed, P, drawingId, W, H, data, argb, inside, std::move(cuts));
}

/**
 * Arrastar: os pontos do dedo (xy, n pares) preenchem cada região que atravessam, uma só vez, num só passo de desfazer.
 * Devolve quantas regiões foram preenchidas.
 */
inline int bucketDrag(dedit::Editor& ed, pstore::Project& P, int64_t drawingId, int W, int H, const float* xy, size_t n, uint32_t argb,
                      const FillParams& params = FillParams{}) {
    if (!xy || n == 0 || P.doc.drawings.find(drawingId) == P.doc.drawings.end()) return 0;
    const Sheet s = read(P, drawingId, W, H);
    std::vector<uint8_t> covered(s.ground.size(), 0);
    int count = 0;
    ed.beginGroup();
    auto visit = [&](int x, int y) {
        if (x < 0 || y < 0 || x >= W || y >= H) return;
        const size_t at = static_cast<size_t>(y) * W + x;
        if (covered[at] || s.ground.ink[at] > params.inkAlpha || s.ground.axis[at]) return;  // em cima de uma linha: nada
        FillDetail d;
        const std::vector<int32_t> data = regionSmooth(s, x, y, params, &d);
        covered[at] = 1;
        for (size_t i = 0; i < d.mask.size(); ++i) if (d.mask[i]) covered[i] = 1;
        if (lay(ed, P, drawingId, W, H, data, argb, false, {})) ++count;
    };
    int px = static_cast<int>(std::floor(xy[0])), py = static_cast<int>(std::floor(xy[1]));
    visit(px, py);
    for (size_t i = 1; i < n; ++i) {
        const int x = static_cast<int>(std::floor(xy[2 * i])), y = static_cast<int>(std::floor(xy[2 * i + 1]));
        // pontos intermédios, para um arrasto rápido não saltar por cima de uma região fina
        const int steps = std::max(std::abs(x - px), std::abs(y - py));
        for (int k = 1; k <= steps; ++k) visit(px + (x - px) * k / steps, py + (y - py) * k / steps);
        px = x; py = y;
    }
    ed.endGroup();
    return count;
}

}  // namespace studio::dfill
