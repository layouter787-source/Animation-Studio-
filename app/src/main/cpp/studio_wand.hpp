// Varinha mágica do laço: um toque numa cor escolhe a mancha dessa cor; arrastar para o lado aceita mais ou menos cores parecidas.
//
// O que a faz mais certa do que uma varinha de imagem: sabe-se de que traço é cada píxel.
//  - A mancha segue pelo mesmo traço mesmo que a tinta dele seja falhada (lápis) ou tenha várias cores (fogo); para passar a outro traço tem de se ver igual.
//  - Escolhem-se traços e não píxeis: o que está todo na mancha vai inteiro, com as suas bordas, sem halo nem corte. O que está tapado por
//    baixo de outra cor fica onde está.
//  - Só se corta um traço que tem partes à vista fora da mancha. O corte é uma linha a meio caminho entre as duas partes, com a mesma forma
//    exata do laço (pdoc::Region), por isso mexe-se sem perder qualidade.
//
// Para cada píxel guarda-se com que semelhança passa a pertencer à mancha ([Field]); mudar a semelhança é só comparar, sem voltar a procurar.
#pragma once
#include <array>

#include "studio_dlasso.hpp"

namespace studio::wand {

/** O desenho visto pela varinha: a cor de cada píxel da folha e os dois traços que mais a fazem. */
struct Sheet {
    int w = 0, h = 0;
    float scale = 1.f;                          // píxeis daqui por píxel da folha
    std::vector<uint8_t> rgba;                  // o que se vê
    std::vector<size_t> strokes;                // os traços que contam, de cima para baixo
    std::vector<uint8_t> painted;               // 1 + posição: é tinta de um pincel (0 = balde ou imagem)
    std::array<std::vector<uint16_t>, 2> own;   // quem faz o píxel (1 + posição em [strokes]; 0 = ninguém)
    std::array<std::vector<uint8_t>, 2> share;  // e quanto dele faz
    bool empty() const { return rgba.empty(); }
    size_t at(int x, int y) const { return static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x); }
};

namespace detail {
template <class F> inline void eachInk(const canvas::Layer& L, F&& f) {
    const int w = L.width(), h = L.height();
    for (int ty = 0; ty * canvas::kTile < h; ++ty)
        for (int tx = 0; tx * canvas::kTile < w; ++tx) {
            const canvas::Tile* t = L.tile(tx, ty);
            if (!t) continue;
            for (int y = 0; y < canvas::kTile && ty * canvas::kTile + y < h; ++y)
                for (int x = 0; x < canvas::kTile && tx * canvas::kTile + x < w; ++x) {
                    const uint8_t* p = t->data() + (static_cast<size_t>(y) * canvas::kTile + static_cast<size_t>(x)) * 4;
                    if (p[3]) f(tx * canvas::kTile + x, ty * canvas::kTile + y, p);
                }
        }
}
}  // namespace detail

inline Sheet read(pstore::Project& P, int64_t drawing, int W, int H) {
    Sheet s;
    const auto d = P.doc.drawings.find(drawing);
    if (d == P.doc.drawings.end() || W < 1 || H < 1) return s;
    s.scale = std::min(2.f, std::sqrt(1.6e6f / (static_cast<float>(W) * static_cast<float>(H))));
    s.w = std::max(1, static_cast<int>(std::ceil(static_cast<float>(W) * s.scale)));
    s.h = std::max(1, static_cast<int>(std::ceil(static_cast<float>(H) * s.scale)));
    const size_t n = static_cast<size_t>(s.w) * static_cast<size_t>(s.h);
    Xform X;
    X.scale = s.scale;
    s.rgba.assign(n * 4, 0);
    {
        canvas::Layer L(s.w, s.h);
        dpaint::paintDrawing(P, drawing, L, true, &X);
        detail::eachInk(L, [&](int x, int y, const uint8_t* p) { std::copy_n(p, 4, &s.rgba[s.at(x, y) * 4]); });
    }
    for (int k = 0; k < 2; ++k) { s.own[k].assign(n, 0); s.share[k].assign(n, 0); }
    dlasso::Box page;
    page.add(0.f, 0.f); page.add(static_cast<float>(W), static_cast<float>(H));
    const auto& v = d->second.strokes;
    for (size_t i = v.size(); i-- > 0;)
        if (dlasso::pickable(v[i]) && s.strokes.size() < 65000 && dlasso::detail::inkBox(P, drawing, i).touches(page)) s.strokes.push_back(i);
    s.painted.assign(s.strokes.size() + 1, 0);
    for (size_t k = 0; k < s.strokes.size(); ++k) s.painted[k + 1] = v[s.strokes[k]].fillBlob < 0 && v[s.strokes[k]].imageBlob < 0;
    std::vector<uint8_t> left(n, 255);  // o que ainda se vê por entre os de cima
    constexpr size_t kTogether = 8;
    for (size_t from = 0; from < s.strokes.size(); from += kTogether) {
        const size_t many = std::min(kTogether, s.strokes.size() - from);
        std::vector<std::unique_ptr<canvas::Layer>> ink(many);
        pool::parallelFor(many, [&](size_t k) {
            ink[k] = std::make_unique<canvas::Layer>(s.w, s.h);
            if (!dlasso::detail::inkOf(P, drawing, s.strokes[from + k], X, *ink[k])) ink[k].reset();
        });
        for (size_t k = 0; k < many; ++k) {
            if (!ink[k]) continue;
            const auto me = static_cast<uint16_t>(from + k + 1);
            detail::eachInk(*ink[k], [&](int x, int y, const uint8_t* p) {
                const size_t q = s.at(x, y);
                const int part = (p[3] * left[q] + 127) / 255;
                if (part < 1) return;
                left[q] = static_cast<uint8_t>(left[q] - part);
                if (part > s.share[0][q]) {
                    s.own[1][q] = s.own[0][q]; s.share[1][q] = s.share[0][q];
                    s.own[0][q] = me; s.share[0][q] = static_cast<uint8_t>(part);
                } else if (part > s.share[1][q]) { s.own[1][q] = me; s.share[1][q] = static_cast<uint8_t>(part); }
            });
        }
    }
    return s;
}

/** A partir de um toque: com que diferença de cor (0..255) cada píxel passa a pertencer à mancha; 256 = nunca. */
struct Field {
    std::vector<uint16_t> level;
    int x = 0, y = 0;     // o píxel da mancha onde começou
    bool empty() const { return level.empty(); }
};

/** [x], [y] e [radius] na folha. Vazio se não há tinta a menos de [radius]. */
inline Field grow(const Sheet& s, float x, float y, float radius) {
    Field f;
    if (s.empty()) return f;
    const float cx = x * s.scale, cy = y * s.scale, r = std::max(1.f, radius * s.scale);
    constexpr int kInk = 40;
    const auto alpha = [&](int i, int j) { return i < 0 || j < 0 || i >= s.w || j >= s.h ? 0 : static_cast<int>(s.rgba[s.at(i, j) * 4 + 3]); };
    int bx = static_cast<int>(std::floor(cx)), by = static_cast<int>(std::floor(cy));
    if (alpha(bx, by) < kInk) {  // o dedo caiu ao lado: a tinta mais perto
        float best = r * r;
        int fx = -1, fy = -1;
        for (int j = static_cast<int>(cy - r); j <= static_cast<int>(cy + r); ++j)
            for (int i = static_cast<int>(cx - r); i <= static_cast<int>(cx + r); ++i) {
                const float dx = static_cast<float>(i) + 0.5f - cx, dy = static_cast<float>(j) + 0.5f - cy, d = dx * dx + dy * dy;
                if (d < best && alpha(i, j) >= kInk) { best = d; fx = i; fy = j; }
            }
        if (fx < 0) return f;
        bx = fx; by = fy;
    }
    // a borda de um traço é uma mistura: a cor lê-se onde ele é mais cheio, ali ao pé
    const uint16_t mine = s.own[0][s.at(bx, by)];
    int full = s.share[0][s.at(bx, by)];
    const int ox = bx, oy = by, near = std::max(2, static_cast<int>(std::ceil(s.scale * 1.5f)));
    for (int j = oy - near; j <= oy + near; ++j)
        for (int i = ox - near; i <= ox + near; ++i) {
            if (alpha(i, j) < kInk || s.own[0][s.at(i, j)] != mine) continue;
            if (s.share[0][s.at(i, j)] > full + 12) { full = s.share[0][s.at(i, j)]; bx = i; by = j; }
        }
    f.x = bx; f.y = by;
    const uint8_t* c = &s.rgba[s.at(bx, by) * 4];
    const auto paper = [](const uint8_t* p, int k) { return (p[k] * p[3] + 255 * (255 - p[3])) / 255; };
    const int seen[3] = {paper(c, 0), paper(c, 1), paper(c, 2)};
    const size_t n = static_cast<size_t>(s.w) * static_cast<size_t>(s.h);
    f.level.assign(n, 256);
    std::vector<std::vector<uint32_t>> wait(256);
    f.level[s.at(bx, by)] = 0;
    wait[0].push_back(static_cast<uint32_t>(s.at(bx, by)));
    for (size_t at = 0; at < 256; ++at) {
        auto& now = wait[at];
        for (size_t k = 0; k < now.size(); ++k) {  // cresce enquanto se percorre
            const size_t q = now[k];
            if (f.level[q] != at) continue;
            const int qx = static_cast<int>(q % static_cast<size_t>(s.w)), qy = static_cast<int>(q / static_cast<size_t>(s.w));
            for (int j = std::max(0, qy - 1); j <= std::min(s.h - 1, qy + 1); ++j)
                for (int i = std::max(0, qx - 1); i <= std::min(s.w - 1, qx + 1); ++i) {
                    const size_t p = s.at(i, j);
                    if (f.level[p] <= at) continue;
                    const uint8_t* v = &s.rgba[p * 4];
                    if (v[3] < 3) continue;
                    const uint16_t o = s.own[0][p];
                    int need = 0;  // um pincel pode ter várias cores (fogo, lua): sem nada por cima nem a ver-se por baixo, é tudo ele
                    if (!(o && o == s.own[0][q] && s.painted[o] && s.share[0][p] * 10 >= v[3] * 9)) {
                        int tone = 0, look = 0;
                        for (int m = 0; m < 3; ++m) { tone = std::max(tone, std::abs(v[m] - c[m])); look = std::max(look, std::abs(paper(v, m) - seen[m])); }
                        tone = std::max(0, tone - 160 / v[3]);  // tinta quase transparente não guarda bem a cor
                        need = o == s.own[0][q] ? tone : std::max(tone, look);
                    }
                    const auto to = static_cast<uint16_t>(std::max(static_cast<int>(at), need));
                    if (to >= f.level[p]) continue;
                    f.level[p] = to;
                    wait[to].push_back(static_cast<uint32_t>(p));
                }
        }
        std::vector<uint32_t>().swap(now);
    }
    return f;
}

/** A diferença aceite para uma semelhança de 0 a 1. */
inline int limit(float loose) { return static_cast<int>(std::lround(std::clamp(loose, 0.f, 1.f) * 255.f)); }

namespace detail {
/** Tira os pontos que não fazem falta: nenhum fica a mais de [slack]. */
inline void thin(std::vector<float>* xy, float slack) {
    const size_t n = xy->size() / 2;
    if (n < 8) return;
    std::vector<uint8_t> keep(n, 0);
    const size_t half = n / 2;
    keep[0] = keep[half] = 1;
    std::vector<std::pair<size_t, size_t>> todo = {{0, half}, {half, n}};
    const auto px = [&](size_t i) { return (*xy)[2 * (i % n)]; };
    const auto py = [&](size_t i) { return (*xy)[2 * (i % n) + 1]; };
    while (!todo.empty()) {
        const auto [a, b] = todo.back();
        todo.pop_back();
        const float dx = px(b) - px(a), dy = py(b) - py(a), len = std::hypot(dx, dy);
        float far = slack;
        size_t at = 0;
        for (size_t i = a + 1; i < b; ++i) {
            const float ex = px(i) - px(a), ey = py(i) - py(a), d = len > 1e-6f ? std::abs(ex * dy - ey * dx) / len : std::hypot(ex, ey);
            if (d > far) { far = d; at = i; }
        }
        if (at) { keep[at] = 1; todo.push_back({a, at}); todo.push_back({at, b}); }
    }
    std::vector<float> out;
    for (size_t i = 0; i < n; ++i) if (keep[i]) { out.push_back(px(i)); out.push_back(py(i)); }
    xy->swap(out);
}

/**
 * O contorno de onde [f] passa de metade, numa grelha de w x h (o píxel (i, j) está em i + 0,5, j + 0,5), do maior para o menor; os que
 * tiram são os buracos. [open] > 0: o que toca na beira da grelha continua para fora dela essa distância.
 */
inline std::vector<pdoc::Loop> outline(const std::vector<float>& f, int w, int h, float slack, float open = 0.f) {
    const int gw = w + 2, gh = h + 2;
    const auto val = [&](int i, int j) { return i < 1 || j < 1 || i > w || j > h ? 0.f : f[static_cast<size_t>(j - 1) * static_cast<size_t>(w) + static_cast<size_t>(i - 1)]; };
    const auto id = [&](int i, int j, int down) { return 2 * (j * gw + i) + down; };
    std::vector<int> next(static_cast<size_t>(gw) * static_cast<size_t>(gh) * 2, -1);
    std::vector<int> starts;
    for (int j = 0; j + 1 < gh; ++j)
        for (int i = 0; i + 1 < gw; ++i) {
            const bool in[4] = {val(i, j) > 0.5f, val(i + 1, j) > 0.5f, val(i + 1, j + 1) > 0.5f, val(i, j + 1) > 0.5f};
            if (in[0] == in[1] && in[1] == in[2] && in[2] == in[3]) continue;
            const int edge[4] = {id(i, j, 0), id(i + 1, j, 1), id(i, j + 1, 0), id(i, j, 1)};  // de cada canto para o seguinte
            for (int k = 0; k < 4; ++k) {
                if (!in[k] || in[(k + 1) % 4]) continue;  // aqui sai-se; entrou-se atrás
                int b = k;
                while (in[(b + 3) % 4]) b = (b + 3) % 4;
                next[static_cast<size_t>(edge[k])] = edge[(b + 3) % 4];
                starts.push_back(edge[k]);
            }
        }
    std::vector<std::pair<float, std::vector<float>>> loops;
    for (const int s : starts) {
        if (next[static_cast<size_t>(s)] < 0) continue;
        std::vector<float> xy;
        for (int e = s; next[static_cast<size_t>(e)] >= 0;) {
            const int cell = e / 2, i = cell % gw, j = cell / gw, i2 = i + (e % 2 ? 0 : 1), j2 = j + (e % 2 ? 1 : 0);
            const float a = val(i, j), b = val(i2, j2), t = std::clamp((0.5f - a) / (b - a), 0.f, 1.f);
            float x = static_cast<float>(i) + t * static_cast<float>(i2 - i) - 0.5f, y = static_cast<float>(j) + t * static_cast<float>(j2 - j) - 0.5f;
            if (open > 0.f) {
                if (i == 0) x = -open; else if (i2 == gw - 1) x = static_cast<float>(w) + open;
                if (j == 0) y = -open; else if (j2 == gh - 1) y = static_cast<float>(h) + open;
            }
            xy.push_back(x); xy.push_back(y);
            const int to = next[static_cast<size_t>(e)];
            next[static_cast<size_t>(e)] = -1;
            e = to;
        }
        float area = 0.f;
        const size_t n = xy.size() / 2;
        for (size_t i = 0, j = n - 1; i < n; j = i++) area += xy[2 * j] * xy[2 * i + 1] - xy[2 * i] * xy[2 * j + 1];
        thin(&xy, slack);
        if (xy.size() >= 6) loops.push_back({area * 0.5f, std::move(xy)});
    }
    std::sort(loops.begin(), loops.end(), [](const auto& a, const auto& b) { return std::abs(a.first) > std::abs(b.first); });
    std::vector<pdoc::Loop> out;
    for (auto& l : loops) out.push_back({l.first * loops[0].first < 0.f, std::move(l.second)});
    return out;
}

/** Média 3 x 3: o contorno deixa de ter os degraus dos píxeis. */
inline std::vector<float> soften(const std::vector<uint8_t>& in, int w, int h) {
    std::vector<float> a(in.size()), b(in.size());
    const auto q = [&](int x, int y) { return static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x); };
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) a[q(x, y)] = (in[q(std::max(0, x - 1), y)] + 2.f * in[q(x, y)] + in[q(std::min(w - 1, x + 1), y)]) * 0.25f;
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) b[q(x, y)] = (a[q(x, std::max(0, y - 1))] + 2.f * a[q(x, y)] + a[q(x, std::min(h - 1, y + 1))]) * 0.25f;
    return b;
}
}  // namespace detail

/** O contorno da mancha na folha, para a mostrar enquanto se escolhe a semelhança. */
inline std::vector<pdoc::Loop> outline(const Sheet& s, const Field& f, float loose) {
    if (f.empty()) return {};
    const int top = limit(loose);
    std::vector<float> in(f.level.size());
    for (size_t i = 0; i < in.size(); ++i) in[i] = f.level[i] <= top ? 1.f : 0.f;
    std::vector<pdoc::Loop> out = detail::outline(in, s.w, s.h, 0.7f);
    for (pdoc::Loop& l : out) for (float& c : l.xy) c /= s.scale;
    return out;
}

/** O traço [i] já está escolhido no ponto (x, y) da folha? */
inline bool has(const dlasso::Picked& p, size_t i, float x, float y) {
    const auto at = std::lower_bound(p.seen.begin(), p.seen.end(), i);
    if (at == p.seen.end() || *at != i) return false;
    const pdoc::Region* r = p.partOf(static_cast<size_t>(at - p.seen.begin()));
    return !r || cut::inside(*r, x, y);
}
/** A mancha começou em cima de alguma coisa que já está escolhida? */
inline bool has(const Sheet& s, const Field& f, const dlasso::Picked& p) {
    const uint16_t o = f.empty() ? 0 : s.own[0][s.at(f.x, f.y)];
    return o && has(p, s.strokes[o - 1u], (static_cast<float>(f.x) + 0.5f) / s.scale, (static_cast<float>(f.y) + 0.5f) / s.scale);
}

namespace detail {
/** A parte do traço [me] que vai com a mancha, junta a (ou tirada de) o que dele já estava escolhido. false = nada; [part] nulo = inteiro. */
inline bool partOf(pstore::Project& P, int64_t drawing, const Sheet& s, const Field& f, int top, size_t me, bool was, const dlasso::Picked::Part& had, bool take, dlasso::Picked::Part* part) {
    const size_t i = s.strokes[me - 1];
    // a mesma grelha da folha, à volta do traço; o que estiver muito longe da folha segue o que está mais perto
    const dlasso::Box b = dlasso::detail::inkBox(P, drawing, i);
    const int x0 = std::max(-s.w, static_cast<int>(std::floor(b.x0 * s.scale)) - 2), y0 = std::max(-s.h, static_cast<int>(std::floor(b.y0 * s.scale)) - 2);
    const int w = std::min(2 * s.w, static_cast<int>(std::ceil(b.x1 * s.scale)) + 2) - x0, h = std::min(2 * s.h, static_cast<int>(std::ceil(b.y1 * s.scale)) + 2) - y0;
    if (w < 1 || h < 1) return false;
    Xform X;
    X.scale = s.scale;
    X.ox = static_cast<float>(-x0); X.oy = static_cast<float>(-y0);
    canvas::Layer L(w, h);
    if (!dlasso::detail::inkOf(P, drawing, i, X, L)) return false;
    const size_t n = static_cast<size_t>(w) * static_cast<size_t>(h);
    std::vector<uint8_t> ink(n, 0);
    wand::detail::eachInk(L, [&](int x, int y, const uint8_t* p) { ink[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)] = p[3]; });
    enum : uint8_t { None, In, Out };
    std::vector<uint8_t> side(n, None);
    std::vector<uint32_t> queue;
    size_t ins = 0, outs = 0;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const size_t q = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
            const int sx = x + x0, sy = y + y0;
            if (!ink[q] || sx < 0 || sy < 0 || sx >= s.w || sy >= s.h) continue;
            const size_t p = s.at(sx, sy);
            const int share = s.own[0][p] == me ? s.share[0][p] : s.own[1][p] == me ? s.share[1][p] : 0;
            if (!share) continue;
            if (f.level[p] <= top) {
                if (share * 4 < ink[q]) continue;
                side[q] = In; ++ins;
            } else {
                // fora da mancha só conta o que está destapado e não é borda: as bordas e o que está por baixo seguem o que têm ao lado
                if (share * 5 < ink[q] * 4) continue;
                int most = 0;
                for (int j = std::max(0, y - 1); j <= std::min(h - 1, y + 1); ++j)
                    for (int k = std::max(0, x - 1); k <= std::min(w - 1, x + 1); ++k) most = std::max<int>(most, ink[static_cast<size_t>(j) * static_cast<size_t>(w) + static_cast<size_t>(k)]);
                if (ink[q] + 6 < most) continue;
                side[q] = Out; ++outs;
            }
            queue.push_back(static_cast<uint32_t>(q));
        }
    if (!ins) { *part = had; return was; }
    // o que fica encostado à mancha é a passagem para outra cor ou o grão do pincel, não é outra parte do traço
    const int rim = static_cast<int>(std::ceil((P.doc.drawings[drawing].strokes[i].brush.empty() ? 2.f : 8.f) * s.scale));
    queue.erase(std::remove_if(queue.begin(), queue.end(), [&](uint32_t q) {
        if (side[q] != Out) return false;
        const int x = static_cast<int>(q % static_cast<uint32_t>(w)), y = static_cast<int>(q / static_cast<uint32_t>(w));
        for (int j = std::max(0, y - rim); j <= std::min(h - 1, y + rim); ++j)
            for (int k = std::max(0, x - rim); k <= std::min(w - 1, x + rim); ++k)
                if (side[static_cast<size_t>(j) * static_cast<size_t>(w) + static_cast<size_t>(k)] == In) { side[q] = None; --outs; return true; }
        return false;
    }), queue.end());
    size_t weight = 0;
    for (const uint32_t q : queue) if (side[q] == Out) weight += ink[q];
    if (weight * 1000 < ins * 255) {  // só salpicos soltos: são dele
        queue.erase(std::remove_if(queue.begin(), queue.end(), [&](uint32_t q) { return side[q] == Out && (side[q] = None, true); }), queue.end());
        outs = 0;
    }
    if (!outs && !take) { part->reset(); return true; }
    if (!outs && take && !had) return false;
    for (const bool dry : {false, true}) {  // primeiro pela tinta, depois pelo resto
        if (dry) { queue.clear(); for (size_t q = 0; q < n; ++q) if (side[q]) queue.push_back(static_cast<uint32_t>(q)); }
        for (size_t k = 0; k < queue.size(); ++k) {
            const size_t q = queue[k];
            const int x = static_cast<int>(q % static_cast<size_t>(w)), y = static_cast<int>(q / static_cast<size_t>(w));
            for (int j = std::max(0, y - 1); j <= std::min(h - 1, y + 1); ++j)
                for (int m = std::max(0, x - 1); m <= std::min(w - 1, x + 1); ++m) {
                    const size_t p = static_cast<size_t>(j) * static_cast<size_t>(w) + static_cast<size_t>(m);
                    if (side[p] || (!dry && !ink[p])) continue;
                    side[p] = side[q];
                    queue.push_back(static_cast<uint32_t>(p));
                }
        }
    }
    const std::vector<uint8_t> old = was && had ? cut::shown(cut::trim(*had, true, X, w, h), 0, 0, w, h) : std::vector<uint8_t>();
    size_t any = 0;
    for (size_t q = 0; q < n; ++q) {
        const bool before = was && (old.empty() || old[q] >= 128), now = side[q] == In, in = take ? before && !now : before || now;
        side[q] = in;
        any += in && ink[q];
    }
    if (!any) return false;
    pdoc::Region r;
    r.loops = outline(soften(side, w, h), w, h, 0.12f, 8.f * static_cast<float>(std::max(s.w, s.h)));
    for (pdoc::Loop& l : r.loops) for (size_t k = 0; k + 1 < l.xy.size(); k += 2) X.invert(l.xy[k], l.xy[k + 1], &l.xy[k], &l.xy[k + 1]);
    *part = std::make_shared<const pdoc::Region>(std::move(r));
    return true;
}
}  // namespace detail

/**
 * O que fica escolhido: a mancha [f] com a semelhança [loose], sozinha, junta ao que já estava ([had]) ou tirada dele. [whole]: não corta.
 * [box] fica com a caixa do que se vê do que está escolhido.
 */
inline dlasso::Picked select(pstore::Project& P, int64_t drawing, const Sheet& s, const Field& f, float loose, const dlasso::Picked& had = {}, dlasso::Join join = dlasso::Join::New, bool whole = false, dlasso::Box* box = nullptr) {
    const int top = limit(loose);
    std::vector<size_t> count(s.strokes.size() + 1, 0);
    if (!f.empty())
        for (size_t q = 0; q < f.level.size(); ++q) {
            if (f.level[q] > top) continue;
            for (int k = 0; k < 2; ++k) if (s.share[k][q] >= 64 || (k == 0 && s.own[0][q])) ++count[s.own[k][q]];
        }
    struct Try { size_t i = 0, me = 0; bool was = false, keep = false; dlasso::Picked::Part part; dlasso::Box box; };
    std::vector<Try> all;
    const bool fresh = join == dlasso::Join::New, take = join == dlasso::Join::Take;
    if (!fresh) for (size_t k = 0; k < had.seen.size(); ++k) all.push_back({had.seen[k], 0, true, true, k < had.part.size() ? had.part[k] : nullptr, {}});
    for (size_t me = 1; me < count.size(); ++me) {
        if (count[me] < 3 && !(f.level.size() && s.own[0][s.at(f.x, f.y)] == me)) continue;
        const size_t i = s.strokes[me - 1];
        const auto at = std::find_if(all.begin(), all.end(), [&](const Try& t) { return t.i == i; });
        if (at != all.end()) at->me = me;
        else if (!take) all.push_back({i, me, false, false, nullptr, {}});
    }
    std::sort(all.begin(), all.end(), [](const Try& a, const Try& b) { return a.i < b.i; });
    pool::parallelFor(all.size(), [&](size_t k) {
        Try& t = all[k];
        if (t.me && !(t.was && !t.part && !take)) {
            if (whole) { t.keep = !take; t.part = nullptr; }
            else { const auto before = t.part; t.keep = detail::partOf(P, drawing, s, f, top, t.me, t.was, before, take, &t.part); }
        }
        if (!t.keep) return;
        const dlasso::Look l = dlasso::look(P, drawing, t.i, t.part.get());
        t.keep = l.any() || !t.part;
        t.box = l.box.empty() ? dlasso::detail::boxOf(P, drawing, t.i) : l.box;
        if (l.any() && l.whole()) t.part = nullptr;
    });
    dlasso::Picked out;
    dlasso::Box seen;
    for (Try& t : all) {
        if (!t.keep) continue;
        out.seen.push_back(t.i);
        out.part.push_back(t.part);
        if (!t.box.empty()) { seen.add(t.box.x0, t.box.y0); seen.add(t.box.x1, t.box.y1); }
    }
    if (!out.split()) out.part.clear();
    if (box) *box = seen;
    return out;
}

}  // namespace studio::wand
