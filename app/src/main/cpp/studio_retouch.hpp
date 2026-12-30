// O retoque de uma fotografia com o dedo: tirar manchas, copiar um sítio para outro, clarear, desfocar, empurrar, apagar. Só contas, sobre os
// píxeis da imagem; quem mostra e quem tem os dedos está noutro lado.
//
// Quase todos os pincéis são a mesma coisa: há a imagem de antes do traço, há a imagem "toda feita" (toda clareada, toda desfocada...), e o traço diz,
// ponto a ponto, quanto se passa de uma para a outra. Por isso passar duas vezes no mesmo sítio, sem levantar o dedo, não estraga. A imagem parte-se
// em quadrados: só se fazem, e só se guardam para desfazer, aqueles por onde o dedo passou.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <deque>
#include <map>
#include <memory>
#include <random>
#include <utility>
#include <vector>

#include "studio_png.hpp"
#include "studio_pool.hpp"

namespace studio::retouch {

enum Tool : int { Heal, Clone, Smooth, Lighten, Darken, Soften, Sharpen, Vivid, Grey, Eyes, Smudge, Push, Erase, Cut, Restore, kTools };
struct Info { const char* name; const char* icon; bool strength; };
constexpr Info kInfo[kTools] = {
    {"Tirar manchas", "heal", false}, {"Carimbo", "clone", true},     {"Alisar pele", "smooth", true}, {"Clarear", "lighten", true}, {"Escurecer", "darken", true},
    {"Desfocar", "soften", true},     {"Nitidez", "sharpen", true},   {"Avivar", "vivid", true},       {"Tirar cor", "grey", true},  {"Olhos vermelhos", "eyes", false},
    {"Esborratar", "smudge", true},   {"Empurrar", "push", true},     {"Apagar", "erase", true},       {"Tirar fundo", "cut", true}, {"Repor", "restore", true}};

struct Box {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool empty() const { return x1 <= x0 || y1 <= y0; }
    void add(const Box& b) { if (b.empty()) return; if (empty()) { *this = b; return; } x0 = std::min(x0, b.x0); y0 = std::min(y0, b.y0); x1 = std::max(x1, b.x1); y1 = std::max(y1, b.y1); }
    Box in(int w, int h) const { return {std::max(0, x0), std::max(0, y0), std::min(w, x1), std::min(h, y1)}; }
};
/** [size]: o diâmetro, em píxeis da imagem; [hard] e [strength]: de 0 a 1. */
struct Brush { float size = 60.f, hard = 0.5f, strength = 0.6f; };

namespace detail {
constexpr int kTile = 128;
using Tile = std::vector<uint8_t>;

/** Média de um quadrado de lado 2[r]+1, em [n] canais de vírgula flutuante, com as beiras repetidas. */
inline void box(std::vector<float>& v, int w, int h, int n, int r) {
    if (r < 1) return;
    std::vector<float> t(v.size());
    const float k = 1.f / static_cast<float>(2 * r + 1);
    const auto at = [&](std::vector<float>& a, int x, int y) { return &a[(static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * static_cast<size_t>(n)]; };
    for (int y = 0; y < h; ++y) for (int c = 0; c < n; ++c) {
        float s = 0.f;
        for (int i = -r; i <= r; ++i) s += at(v, std::max(0, std::min(w - 1, i)), y)[c];
        for (int x = 0; x < w; ++x) { at(t, x, y)[c] = s * k; s += at(v, std::min(w - 1, x + r + 1), y)[c] - at(v, std::max(0, x - r), y)[c]; }
    }
    std::vector<float> s(static_cast<size_t>(w) * static_cast<size_t>(n), 0.f);
    const size_t row = s.size();
    const auto line = [&](int y) { return &t[static_cast<size_t>(std::max(0, std::min(h - 1, y))) * row]; };
    for (int i = -r; i <= r; ++i) for (size_t x = 0; x < row; ++x) s[x] += line(i)[x];
    for (int y = 0; y < h; ++y) {
        float* o = &v[static_cast<size_t>(y) * row];
        const float *in = line(y + r + 1), *out = line(y - r);
        for (size_t x = 0; x < row; ++x) { o[x] = s[x] * k; s[x] += in[x] - out[x]; }
    }
}
inline uint8_t byte(float v) { return static_cast<uint8_t>(std::max(0.f, std::min(255.f, v + 0.5f))); }
inline float luma(const float* c) { return 0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2]; }
}  // namespace detail

/**
 * Enche o buraco [hole] (1 = por encher) da imagem [px] com o que há à volta, para não se notar: cada bocadinho do buraco procura cá fora o sítio
 * mais parecido e copia-o (Barnes et al., 2009; Wexler et al., 2007). Do pequeno para o grande: primeiro acerta-se o desenho, depois o grão.
 */
inline void fillHole(std::vector<uint8_t>& px, const std::vector<uint8_t>& hole, int w, int h, uint32_t seed = 7) {
    constexpr int R = 3;
    struct Level { int w, h; std::vector<float> c; std::vector<uint8_t> hole; };
    std::vector<Level> levels(1);
    levels[0].w = w; levels[0].h = h; levels[0].hole = hole;
    levels[0].c.resize(static_cast<size_t>(w) * static_cast<size_t>(h) * 3);
    size_t count = 0;
    for (size_t i = 0; i < hole.size(); ++i) { count += hole[i] != 0; for (size_t k = 0; k < 3; ++k) levels[0].c[i * 3 + k] = px[i * 4 + k]; }
    if (!count || count == hole.size()) return;
    const auto wide = [](const Level& l) {  // a grossura do buraco: até quantas vezes se pode comer a beira dele
        std::vector<uint8_t> m = l.hole;
        for (int n = 0;; ++n) {
            std::vector<uint8_t> next = m;
            bool any = false;
            for (int y = 0; y < l.h; ++y) for (int x = 0; x < l.w; ++x) {
                const size_t i = static_cast<size_t>(y) * static_cast<size_t>(l.w) + static_cast<size_t>(x);
                if (m[i] && ((x && !m[i - 1]) || (x + 1 < l.w && !m[i + 1]) || (y && !m[i - static_cast<size_t>(l.w)]) || (y + 1 < l.h && !m[i + static_cast<size_t>(l.w)]))) next[i] = 0;
                any = any || next[i];
            }
            if (!any || n > 4000) return n + 1;
            m.swap(next);
        }
    };
    while (std::min(levels.back().w, levels.back().h) > 24 && wide(levels.back()) > 2) {
        const Level& a = levels.back();
        Level b;
        b.w = a.w / 2; b.h = a.h / 2;
        b.c.assign(static_cast<size_t>(b.w) * static_cast<size_t>(b.h) * 3, 0.f);
        b.hole.assign(static_cast<size_t>(b.w) * static_cast<size_t>(b.h), 0);
        for (int y = 0; y < b.h; ++y) for (int x = 0; x < b.w; ++x) {
            float s[3] = {0, 0, 0}; int good = 0;
            for (int j = 0; j < 2; ++j) for (int i = 0; i < 2; ++i) {
                const size_t q = static_cast<size_t>(y * 2 + j) * static_cast<size_t>(a.w) + static_cast<size_t>(x * 2 + i);
                if (a.hole[q]) continue;
                ++good;
                for (size_t k = 0; k < 3; ++k) s[k] += a.c[q * 3 + k];
            }
            const size_t o = static_cast<size_t>(y) * static_cast<size_t>(b.w) + static_cast<size_t>(x);
            b.hole[o] = good == 0;
            if (good) for (size_t k = 0; k < 3; ++k) b.c[o * 3 + k] = s[k] / static_cast<float>(good);
        }
        levels.push_back(std::move(b));
    }
    std::mt19937 rnd(seed);
    std::vector<int32_t> from, older;  // para cada ponto, o sítio de onde se copia
    int oldW = 0, oldH = 0;
    for (size_t n = levels.size(); n-- > 0;) {
        Level& l = levels[n];
        const int W = l.w, H = l.h;
        const size_t N = static_cast<size_t>(W) * static_cast<size_t>(H);
        // de onde se pode copiar: os sítios em que o quadradinho todo está fora do buraco
        std::vector<uint8_t> near(N, 0);
        std::vector<int32_t> ground, todo;
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
            const size_t i = static_cast<size_t>(y) * static_cast<size_t>(W) + static_cast<size_t>(x);
            bool any = false;
            for (int j = std::max(0, y - R); j <= std::min(H - 1, y + R) && !any; ++j) for (int k = std::max(0, x - R); k <= std::min(W - 1, x + R); ++k) if (l.hole[static_cast<size_t>(j) * static_cast<size_t>(W) + static_cast<size_t>(k)]) { any = true; break; }
            near[i] = any;
            if (any) todo.push_back(static_cast<int32_t>(i));
            else if (x >= R && y >= R && x < W - R && y < H - R) ground.push_back(static_cast<int32_t>(i));
        }
        if (ground.empty()) {  // não há de onde copiar: a cor do que houver
            float s[3] = {0, 0, 0}; float good = 0;
            for (size_t i = 0; i < N; ++i) if (!l.hole[i]) { ++good; for (size_t k = 0; k < 3; ++k) s[k] += l.c[i * 3 + k]; }
            for (size_t i = 0; i < N; ++i) if (l.hole[i]) for (size_t k = 0; k < 3; ++k) l.c[i * 3 + k] = s[k] / std::max(1.f, good);
            from.clear();
            continue;
        }
        std::vector<uint8_t> fair(N, 0);
        for (const int32_t g : ground) fair[static_cast<size_t>(g)] = 1;
        from.assign(N, -1);
        if (!older.empty()) {
            for (const int32_t i : todo) {
                const int x = i % W, y = i / W, ox = std::min(oldW - 1, x / 2), oy = std::min(oldH - 1, y / 2);
                const int32_t o = older[static_cast<size_t>(oy) * static_cast<size_t>(oldW) + static_cast<size_t>(ox)];
                if (o < 0) continue;
                const int sx = std::min(W - 1 - R, (o % oldW) * 2 + (x & 1)), sy = std::min(H - 1 - R, (o / oldW) * 2 + (y & 1));
                if (sx >= R && sy >= R && fair[static_cast<size_t>(sy) * static_cast<size_t>(W) + static_cast<size_t>(sx)]) from[static_cast<size_t>(i)] = sy * W + sx;
            }
            for (size_t i = 0; i < N; ++i) if (l.hole[i] && from[i] >= 0) for (size_t k = 0; k < 3; ++k) l.c[i * 3 + k] = l.c[static_cast<size_t>(from[i]) * 3 + k];
        } else {  // o princípio: alisa-se a cor da beira para dentro
            std::vector<uint8_t> left = l.hole;
            for (bool any = true; any;) {
                any = false;
                std::vector<uint8_t> next = left;
                for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
                    const size_t i = static_cast<size_t>(y) * static_cast<size_t>(W) + static_cast<size_t>(x);
                    if (!left[i]) continue;
                    float s[3] = {0, 0, 0}; int good = 0;
                    for (int j = std::max(0, y - 1); j <= std::min(H - 1, y + 1); ++j) for (int q = std::max(0, x - 1); q <= std::min(W - 1, x + 1); ++q) {
                        const size_t p = static_cast<size_t>(j) * static_cast<size_t>(W) + static_cast<size_t>(q);
                        if (left[p]) continue;
                        ++good;
                        for (size_t k = 0; k < 3; ++k) s[k] += l.c[p * 3 + k];
                    }
                    if (!good) continue;
                    for (size_t k = 0; k < 3; ++k) l.c[i * 3 + k] = s[k] / static_cast<float>(good);
                    next[i] = 0; any = true;
                }
                left.swap(next);
            }
        }
        for (const int32_t i : todo) if (from[static_cast<size_t>(i)] < 0) from[static_cast<size_t>(i)] = ground[rnd() % ground.size()];
        std::vector<float> cost(N, 0.f);
        const auto apart = [&](int32_t a, int32_t b, float most) {
            const int ax = a % W, ay = a / W;
            float s = 0.f;
            int seen = 0;
            for (int j = -R; j <= R; ++j) {
                if (ay + j < 0 || ay + j >= H) continue;
                for (int i = -R; i <= R; ++i) {
                    if (ax + i < 0 || ax + i >= W) continue;
                    const float *p = &l.c[static_cast<size_t>(a + j * W + i) * 3], *q = &l.c[static_cast<size_t>(b + j * W + i) * 3];
                    s += (p[0] - q[0]) * (p[0] - q[0]) + (p[1] - q[1]) * (p[1] - q[1]) + (p[2] - q[2]) * (p[2] - q[2]);
                    ++seen;
                }
                if (s > most * static_cast<float>((2 * R + 1) * (2 * R + 1))) return 1e12f;
            }
            return s / static_cast<float>(seen);
        };
        const int rounds = todo.size() > 60000 ? 2 : n == 0 ? 3 : 6;
        for (int round = 0; round < rounds; ++round) {
            for (const int32_t i : todo) cost[static_cast<size_t>(i)] = apart(i, from[static_cast<size_t>(i)], 1e9f);
            for (int pass = 0; pass < 2; ++pass) {
                const int step = pass ? -1 : 1;
                for (size_t q = 0; q < todo.size(); ++q) {
                    const int32_t i = todo[pass ? todo.size() - 1 - q : q];
                    const size_t at = static_cast<size_t>(i);
                    const auto offer = [&](int sx, int sy) {
                        if (sx < R || sy < R || sx >= W - R || sy >= H - R) return;
                        const int32_t o = sy * W + sx;
                        if (o == from[at] || !fair[static_cast<size_t>(o)]) return;
                        const float c = apart(i, o, cost[at]);
                        if (c < cost[at]) { cost[at] = c; from[at] = o; }
                    };
                    const int x = i % W, y = i / W;
                    if (x - step >= 0 && x - step < W && near[at - static_cast<size_t>(step)]) { const int32_t o = from[at - static_cast<size_t>(step)]; offer(o % W + step, o / W); }
                    if (y - step >= 0 && y - step < H && near[static_cast<size_t>(i - step * W)]) { const int32_t o = from[static_cast<size_t>(i - step * W)]; offer(o % W, o / W + step); }
                    for (int reach = std::max(W, H) / 2; reach >= 1; reach /= 3) {
                        const int bx = from[at] % W, by = from[at] / W;
                        offer(bx + static_cast<int>(rnd() % static_cast<unsigned>(2 * reach + 1)) - reach, by + static_cast<int>(rnd() % static_cast<unsigned>(2 * reach + 1)) - reach);
                    }
                }
            }
            // cada ponto do buraco fica com a média do que os quadradinhos à volta dele querem lá; no fim, só com o que o melhor deles quer: a média tira o grão
            const bool last = n == 0 && round + 1 == rounds;
            std::vector<float> next = l.c;
            for (const int32_t i : todo) {
                if (!l.hole[static_cast<size_t>(i)]) continue;
                const int x = i % W, y = i / W;
                float s[3] = {0, 0, 0}, all = 0.f;
                for (int j = -R; j <= R; ++j) for (int k = -R; k <= R; ++k) {
                    if (x + k < 0 || y + j < 0 || x + k >= W || y + j >= H) continue;
                    const size_t p = static_cast<size_t>((y + j) * W + x + k);
                    if (from[p] < 0) continue;
                    const float d = static_cast<float>(j * j + k * k), near1 = std::exp(-d * (last ? 1.2f : 0.12f)), t = near1 / (1.f + cost[p] * 0.02f);
                    const float* c = &l.c[static_cast<size_t>(from[p] - j * W - k) * 3];
                    for (int z = 0; z < 3; ++z) s[z] += c[z] * t;
                    all += t;
                }
                if (all > 0.f) for (size_t z = 0; z < 3; ++z) next[static_cast<size_t>(i) * 3 + z] = s[z] / all;
            }
            l.c.swap(next);
        }
        older = from; oldW = W; oldH = H;
    }
    for (size_t i = 0; i < hole.size(); ++i) if (hole[i]) for (size_t k = 0; k < 3; ++k) px[i * 4 + k] = detail::byte(levels[0].c[i * 3 + k]);
}

class Bench {
public:
    using Tile = detail::Tile;
    static constexpr int kTile = detail::kTile;
    static constexpr size_t kMemory = size_t{96} << 20;  // o que se guarda para desfazer

    /** [first]: a fotografia de quando chegou, para o Repor; sem ela, é esta. */
    void open(png::Image img, std::shared_ptr<const png::Image> first = nullptr) {
        *this = Bench{};
        img_ = std::move(img);
        first_ = first && first->w == img_.w && first->h == img_.h ? std::move(first) : std::make_shared<const png::Image>(img_);
        tw_ = (img_.w + kTile - 1) / kTile; th_ = (img_.h + kTile - 1) / kTile;
        dirty_ = {0, 0, img_.w, img_.h};
    }
    bool isOpen() const { return img_.w > 0; }
    const png::Image& image() const { return img_; }
    int w() const { return img_.w; }
    int h() const { return img_.h; }
    /** O pedaço que mudou desde a última vez que se perguntou. */
    Box takeDirty() { return std::exchange(dirty_, {}); }
    bool changed() const { return !undo_.empty(); }
    bool busy() const { return on_; }

    /** De onde copia o carimbo. O primeiro traço a seguir marca a distância, e ela mantém-se. */
    void source(float x, float y) { sx_ = x; sy_ = y; sourced_ = true; fixed_ = false; }
    bool sourced() const { return sourced_; }
    std::pair<float, float> aimed() const { return {sx_, sy_}; }
    /** A fotografia de quando chegou. */
    const png::Image* first() const { return first_.get(); }
    /** O sítio de onde se está a copiar, com o dedo em ([x], [y]). */
    std::pair<float, float> copying(float x, float y) const { return fixed_ ? std::make_pair(x + ox_, y + oy_) : std::make_pair(sx_, sy_); }

    bool down(Tool tool, const Brush& b, float x, float y) {
        if (!isOpen() || on_ || (tool == Clone && !sourced_)) return false;
        tool_ = tool; b_ = b;
        b_.size = std::max(2.f, b.size); b_.hard = std::max(0.f, std::min(0.98f, b.hard)); b_.strength = std::max(0.02f, std::min(1.f, b.strength));
        on_ = true;
        was_.clear(); made_.clear(); mask_.clear(); touched_ = {};
        if (tool == Clone && !fixed_) { ox_ = sx_ - x; oy_ = sy_ - y; fixed_ = true; }
        x_ = x; y_ = y; left_ = 0.f;
        if (tool == Smudge) load(x, y);
        if (tool == Push) { field_.clear(); return true; }
        dab(x, y, 0.f, 0.f);
        return true;
    }
    void move(float x, float y) {
        if (!on_) return;
        const float dx = x - x_, dy = y - y_, far = std::hypot(dx, dy), gap = std::max(1.f, b_.size * (tool_ == Push ? 0.08f : tool_ == Smudge ? 0.06f : 0.14f));
        if (far < 0.01f) return;
        float at = gap - left_;
        for (; at <= far; at += gap) dab(x_ + dx * at / far, y_ + dy * at / far, dx / far * gap, dy / far * gap);
        left_ = far - (at - gap);
        x_ = x; y_ = y;
    }
    /** Levanta-se o dedo: um passo de desfazer. */
    bool up() {
        if (!on_) return false;
        on_ = false;
        if (tool_ == Heal && !touched_.empty()) heal();
        if (was_.empty()) return false;
        Step s;
        s.tiles = std::move(was_);
        was_.clear(); made_.clear(); mask_.clear(); field_.clear();
        undo_.push_back(std::move(s));
        redo_.clear();
        trim();
        return true;
    }
    /** O traço não conta (era para mexer na vista). */
    void cancel() {
        if (!on_) return;
        on_ = false;
        for (auto& [i, t] : was_) swapTile(i, t);
        was_.clear(); made_.clear(); mask_.clear(); field_.clear();
        dirty_.add(touched_);
    }
    bool canUndo() const { return !undo_.empty(); }
    bool canRedo() const { return !redo_.empty(); }
    bool undo() { return step(undo_, redo_); }
    bool redo() { return step(redo_, undo_); }
    /** Por onde o dedo já passou com "Tirar manchas", de 0 a 1: mostra-se até ele se levantar. */
    float marked(int x, int y) const { const auto m = mask_.find(tileOf(x, y)); return tool_ == Heal && on_ && m != mask_.end() ? static_cast<float>(m->second[inTile(x, y)]) / 255.f : 0.f; }
    Box touched() const { return touched_; }

private:
    struct Step { std::map<int, Tile> tiles; size_t bytes() const { return tiles.size() * kTile * kTile * 4; } };
    int tileOf(int x, int y) const { return y / kTile * tw_ + x / kTile; }
    static size_t inTile(int x, int y) { return static_cast<size_t>(y % kTile) * kTile + static_cast<size_t>(x % kTile); }
    uint8_t* px(int x, int y) { return &img_.rgba[(static_cast<size_t>(y) * static_cast<size_t>(img_.w) + static_cast<size_t>(x)) * 4]; }
    Box tileBox(int i) const { const int x = i % tw_ * kTile, y = i / tw_ * kTile; return Box{x, y, x + kTile, y + kTile}.in(img_.w, img_.h); }
    void swapTile(int i, Tile& t) {
        const Box b = tileBox(i);
        const size_t n = static_cast<size_t>(b.x1 - b.x0) * 4;
        for (int y = b.y0; y < b.y1; ++y) std::swap_ranges(px(b.x0, y), px(b.x0, y) + n, &t[static_cast<size_t>(y - b.y0) * kTile * 4]);
    }
    /** O quadrado [i] como estava antes do traço; guarda-o na primeira vez. */
    Tile& before(int i) {
        const auto it = was_.find(i);
        if (it != was_.end()) return it->second;
        Tile t(kTile * kTile * 4, 0);
        const Box b = tileBox(i);
        for (int y = b.y0; y < b.y1; ++y) std::memcpy(&t[static_cast<size_t>(y - b.y0) * kTile * 4], px(b.x0, y), static_cast<size_t>(b.x1 - b.x0) * 4);
        return was_[i] = std::move(t);
    }
    /** Um ponto como estava antes do traço, com as beiras repetidas. */
    const uint8_t* old(int x, int y) {
        x = std::max(0, std::min(img_.w - 1, x)); y = std::max(0, std::min(img_.h - 1, y));
        const auto it = was_.find(tileOf(x, y));
        return it == was_.end() ? px(x, y) : &it->second[inTile(x, y) * 4];
    }
    bool step(std::vector<Step>& a, std::vector<Step>& b) {
        if (on_ || a.empty()) return false;
        Step s = std::move(a.back());
        a.pop_back();
        for (auto& [i, t] : s.tiles) { swapTile(i, t); dirty_.add(tileBox(i)); }
        b.push_back(std::move(s));
        return true;
    }
    void trim() {
        size_t n = 0;
        for (const Step& s : undo_) n += s.bytes();
        while (undo_.size() > 1 && n > kMemory) { n -= undo_.front().bytes(); undo_.erase(undo_.begin()); }
    }

    /** O quadrado [i] todo feito, a partir do que lá estava. */
    const Tile& made(int i) {
        const auto it = made_.find(i);
        if (it != made_.end()) return it->second;
        const Tile was = before(i);
        Tile t = was;
        const Box b = tileBox(i);
        const auto each = [&](auto how) {
            for (int y = b.y0; y < b.y1; ++y) for (int x = b.x0; x < b.x1; ++x) {
                const size_t o = inTile(x, y) * 4;
                float c[3] = {static_cast<float>(was[o]), static_cast<float>(was[o + 1]), static_cast<float>(was[o + 2])};
                how(c, x, y);
                for (size_t k = 0; k < 3; ++k) t[o + k] = detail::byte(c[k]);
            }
        };
        switch (tool_) {
            case Lighten: each([](float* c, int, int) { for (int k = 0; k < 3; ++k) { const float v = c[k] / 255.f; c[k] = 255.f * (1.f - (1.f - v) * (1.f - 0.45f * std::sqrt(v))); } }); break;
            case Darken: each([](float* c, int, int) { for (int k = 0; k < 3; ++k) { const float v = c[k] / 255.f; c[k] = 255.f * v * (0.45f + 0.3f * v); } }); break;
            case Vivid: each([](float* c, int, int) { const float l = detail::luma(c); for (int k = 0; k < 3; ++k) c[k] = l + (c[k] - l) * 2.f; }); break;
            case Grey: each([](float* c, int, int) { const float l = detail::luma(c); for (int k = 0; k < 3; ++k) c[k] = l; }); break;
            case Eyes: each([](float* c, int, int) {
                const float other = std::max(c[1], c[2]), red = std::max(0.f, std::min(1.f, (c[0] - other * 1.35f) / 40.f)), to = (c[1] + c[2]) * 0.4f;
                c[0] += (to - c[0]) * red; c[1] += (to - c[1]) * red * 0.4f; c[2] += (to - c[2]) * red * 0.4f;
            }); break;
            case Restore:
                for (int y = b.y0; y < b.y1; ++y) std::memcpy(&t[static_cast<size_t>(y - b.y0) * kTile * 4], &first_->rgba[(static_cast<size_t>(y) * static_cast<size_t>(img_.w) + static_cast<size_t>(b.x0)) * 4], static_cast<size_t>(b.x1 - b.x0) * 4);
                break;
            case Erase: case Cut: for (size_t o = 3; o < t.size(); o += 4) t[o] = 0; break;
            case Clone: {
                const int dx = static_cast<int>(std::lround(ox_)), dy = static_cast<int>(std::lround(oy_));
                for (int y = b.y0; y < b.y1; ++y) for (int x = b.x0; x < b.x1; ++x) {
                    const size_t o = inTile(x, y) * 4;
                    if (x + dx < 0 || y + dy < 0 || x + dx >= img_.w || y + dy >= img_.h) continue;
                    std::memcpy(&t[o], old(x + dx, y + dy), 4);
                }
                break;
            }
            case Soften: case Sharpen: case Smooth: hazy(b, was, t); break;
            default: break;
        }
        return made_[i] = std::move(t);
    }
    /** Os que precisam do que está à volta: desfocar, dar nitidez e alisar a pele (alisa o que é parecido e respeita as beiras: He et al., 2010). */
    void hazy(const Box& b, const Tile& was, Tile& t) {
        const float span = static_cast<float>(std::max(img_.w, img_.h));
        const int r = std::max(1, static_cast<int>(std::lround(tool_ == Sharpen ? span / 2400.f : tool_ == Soften ? span / 300.f : span / 260.f)));
        const int pad = r * (tool_ == Smooth ? 2 : 3), w = b.x1 - b.x0 + 2 * pad, h = b.y1 - b.y0 + 2 * pad;
        const size_t n = static_cast<size_t>(w) * static_cast<size_t>(h);
        std::vector<float> v(n * 4);
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
            const uint8_t* q = old(b.x0 - pad + x, b.y0 - pad + y);
            float* o = &v[(static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4];
            const float a = static_cast<float>(q[3]) / 255.f;
            for (int k = 0; k < 3; ++k) o[k] = static_cast<float>(q[k]) * a;
            o[3] = a;
        }
        std::vector<float> two;
        if (tool_ == Smooth) {
            two.resize(n * 4);
            for (size_t i = 0; i < v.size(); ++i) two[i] = v[i] * v[i];
            detail::box(v, w, h, 4, r); detail::box(two, w, h, 4, r);
            std::vector<float> k(n * 4), base(n * 4);
            constexpr float kEven = 20.f * 20.f;  // o que varia menos do que isto alisa-se
            for (size_t i = 0; i < v.size(); ++i) { const float var = std::max(0.f, two[i] - v[i] * v[i]); k[i] = i % 4 == 3 ? 0.f : var / (var + kEven); base[i] = v[i] * (1.f - k[i]); }
            detail::box(k, w, h, 4, r); detail::box(base, w, h, 4, r);
            v.swap(base); two.swap(k);
        } else for (int i = 0; i < 3; ++i) detail::box(v, w, h, 4, r);
        for (int y = b.y0; y < b.y1; ++y) for (int x = b.x0; x < b.x1; ++x) {
            const size_t o = inTile(x, y) * 4, q = (static_cast<size_t>(y - b.y0 + pad) * static_cast<size_t>(w) + static_cast<size_t>(x - b.x0 + pad)) * 4;
            const float a = tool_ == Smooth ? static_cast<float>(was[o + 3]) / 255.f : v[q + 3];
            if (a < 0.004f) continue;
            for (size_t k = 0; k < 3; ++k) {
                const float c = static_cast<float>(was[o + k]);
                const float s = tool_ == Smooth ? (two[q + k] * c * a + v[q + k]) / a : v[q + k] / a;
                t[o + k] = detail::byte(tool_ == Sharpen ? c + (c - s) * 2.2f : s);
            }
            if (tool_ == Soften) t[o + 3] = detail::byte(v[q + 3] * 255.f);
        }
    }
    float shape(float d) const {  // d: a distância ao meio, de 0 a 1 na beira
        if (d >= 1.f) return 0.f;
        const float k = b_.hard;
        if (d <= k) return 1.f;
        const float t = 1.f - (d - k) / (1.f - k);
        return t * t * (3.f - 2.f * t);
    }
    template <class F> void around(float cx, float cy, F f) {
        const float r = b_.size * 0.5f;
        const Box b = Box{static_cast<int>(std::floor(cx - r)), static_cast<int>(std::floor(cy - r)), static_cast<int>(std::ceil(cx + r)) + 1, static_cast<int>(std::ceil(cy + r)) + 1}.in(img_.w, img_.h);
        if (b.empty()) return;
        for (int y = b.y0; y < b.y1; ++y) for (int x = b.x0; x < b.x1; ++x) {
            const float k = shape(std::hypot(static_cast<float>(x) + 0.5f - cx, static_cast<float>(y) + 0.5f - cy) / r);
            if (k > 0.f) f(x, y, k);
        }
        touched_.add(b);
        dirty_.add(b);
    }
    void dab(float cx, float cy, float dx, float dy) {
        if (tool_ == Smudge) { drag(cx, cy); return; }
        if (tool_ == Push) { push(cx, cy, dx, dy); return; }
        // "Tirar fundo": só sai o que for da cor do sítio onde está o meio do pincel
        float like[3] = {0, 0, 0};
        if (tool_ == Cut) {
            float n = 0.f;
            for (int j = -2; j <= 2; ++j) for (int i = -2; i <= 2; ++i) { const uint8_t* q = old(static_cast<int>(cx) + i, static_cast<int>(cy) + j); if (q[3] < 8) continue; ++n; for (int k = 0; k < 3; ++k) like[k] += static_cast<float>(q[k]); }
            if (n < 1.f) return;
            for (float& v : like) v /= n;
        }
        int last = -1;
        Tile *m = nullptr, *w = nullptr;
        const Tile* t = nullptr;
        around(cx, cy, [&](int x, int y, float k) {
            const int i = tileOf(x, y);
            if (i != last) {
                last = i;
                auto& slot = mask_[i];
                if (slot.empty()) slot.assign(kTile * kTile, 0);
                m = &slot;
                if (tool_ != Heal) { t = &made(i); w = &before(i); }
            }
            const size_t o = inTile(x, y);
            if (tool_ == Cut) {
                const uint8_t* q = &(*w)[o * 4];
                const float d = std::sqrt((static_cast<float>(q[0]) - like[0]) * (static_cast<float>(q[0]) - like[0]) + (static_cast<float>(q[1]) - like[1]) * (static_cast<float>(q[1]) - like[1]) + (static_cast<float>(q[2]) - like[2]) * (static_cast<float>(q[2]) - like[2]));
                const float most = 20.f + 110.f * b_.strength;
                k *= std::max(0.f, std::min(1.f, (most - d) / (most * 0.4f)));
            }
            const uint8_t now = detail::byte(k * 255.f);
            if (now <= (*m)[o]) return;
            (*m)[o] = now;
            if (tool_ == Heal) return;
            const float s = static_cast<float>(now) / 255.f * (tool_ == Cut || tool_ == Eyes ? 1.f : b_.strength);
            blend(&(*w)[o * 4], &(*t)[o * 4], s, px(x, y));
        });
    }
    /** De [a] para [b], [s] do caminho, com a transparência a contar. */
    static void blend(const uint8_t* a, const uint8_t* b, float s, uint8_t* out) {
        const float wa = static_cast<float>(a[3]) * (1.f - s), wb = static_cast<float>(b[3]) * s, all = wa + wb;
        if (all < 0.5f) { for (int k = 0; k < 3; ++k) out[k] = a[k]; out[3] = 0; return; }
        for (int k = 0; k < 3; ++k) out[k] = detail::byte((static_cast<float>(a[k]) * wa + static_cast<float>(b[k]) * wb) / all);
        out[3] = detail::byte(all);
    }

    // ---------- esborratar: o pincel leva a tinta que apanhou ----------
    void load(float cx, float cy) {
        const int n = static_cast<int>(std::ceil(b_.size)) + 2;
        held_.assign(static_cast<size_t>(n) * static_cast<size_t>(n) * 4, 0.f);
        side_ = n;
        for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) {
            const uint8_t* q = old(static_cast<int>(std::floor(cx)) - n / 2 + x, static_cast<int>(std::floor(cy)) - n / 2 + y);
            for (size_t k = 0; k < 4; ++k) held_[(static_cast<size_t>(y) * static_cast<size_t>(n) + static_cast<size_t>(x)) * 4 + k] = static_cast<float>(q[k]);
        }
    }
    void drag(float cx, float cy) {
        const int x0 = static_cast<int>(std::floor(cx)) - side_ / 2, y0 = static_cast<int>(std::floor(cy)) - side_ / 2;
        const float keep = 0.55f + 0.42f * b_.strength;
        around(cx, cy, [&](int x, int y, float k) {
            const int u = x - x0, v = y - y0;
            if (u < 0 || v < 0 || u >= side_ || v >= side_) return;
            before(tileOf(x, y));
            float* h = &held_[(static_cast<size_t>(v) * static_cast<size_t>(side_) + static_cast<size_t>(u)) * 4];
            uint8_t* q = px(x, y);
            for (int i = 0; i < 4; ++i) {
                const float c = static_cast<float>(q[i]), to = c + (h[i] - c) * k * keep;
                h[i] = to + (h[i] - to) * keep;
                q[i] = detail::byte(to);
            }
        });
    }

    // ---------- empurrar: a imagem estica como borracha ----------
    void push(float cx, float cy, float dx, float dy) {
        const float r = b_.size * 0.5f;
        const Box b = Box{static_cast<int>(std::floor(cx - r)), static_cast<int>(std::floor(cy - r)), static_cast<int>(std::ceil(cx + r)) + 1, static_cast<int>(std::ceil(cy + r)) + 1}.in(img_.w, img_.h);
        if (b.empty()) return;
        // de onde vem cada ponto: o que já se tinha empurrado, lido um bocadinho mais atrás
        const int w = b.x1 - b.x0, h = b.y1 - b.y0;
        std::vector<float> next(static_cast<size_t>(w) * static_cast<size_t>(h) * 2);
        const auto shift = [&](int x, int y) -> std::pair<float, float> {
            x = std::max(0, std::min(img_.w - 1, x)); y = std::max(0, std::min(img_.h - 1, y));
            const auto it = field_.find(tileOf(x, y));
            if (it == field_.end()) return {0.f, 0.f};
            const size_t o = inTile(x, y) * 2;
            return {it->second[o], it->second[o + 1]};
        };
        pool::parallelFor(static_cast<size_t>(h), [&](size_t j) {
            const int y = b.y0 + static_cast<int>(j);
            for (int x = b.x0; x < b.x1; ++x) {
                const float d = std::hypot(static_cast<float>(x) + 0.5f - cx, static_cast<float>(y) + 0.5f - cy) / r, s = d >= 1.f ? 0.f : (1.f - d * d) * (1.f - d * d) * b_.strength;
                const float u = static_cast<float>(x) - dx * s, v = static_cast<float>(y) - dy * s;
                const int ix = static_cast<int>(std::floor(u)), iy = static_cast<int>(std::floor(v));
                const float fx = u - static_cast<float>(ix), fy = v - static_cast<float>(iy);
                const auto a = shift(ix, iy), c = shift(ix + 1, iy), e = shift(ix, iy + 1), g = shift(ix + 1, iy + 1);
                float* o = &next[(j * static_cast<size_t>(w) + static_cast<size_t>(x - b.x0)) * 2];
                o[0] = (a.first * (1 - fx) + c.first * fx) * (1 - fy) + (e.first * (1 - fx) + g.first * fx) * fy - dx * s;
                o[1] = (a.second * (1 - fx) + c.second * fx) * (1 - fy) + (e.second * (1 - fx) + g.second * fx) * fy - dy * s;
            }
        });
        for (int ty = b.y0 / kTile; ty <= (b.y1 - 1) / kTile; ++ty) for (int tx = b.x0 / kTile; tx <= (b.x1 - 1) / kTile; ++tx) {
            before(ty * tw_ + tx);
            auto& f = field_[ty * tw_ + tx];
            if (f.empty()) f.assign(kTile * kTile * 2, 0.f);
        }
        for (int y = b.y0; y < b.y1; ++y) for (int x = b.x0; x < b.x1; ++x) std::memcpy(&field_[tileOf(x, y)][inTile(x, y) * 2], &next[(static_cast<size_t>(y - b.y0) * static_cast<size_t>(w) + static_cast<size_t>(x - b.x0)) * 2], 8);
        pool::parallelFor(static_cast<size_t>(h), [&](size_t j) {
            const int y = b.y0 + static_cast<int>(j);
            for (int x = b.x0; x < b.x1; ++x) {
                const float* o = &next[(j * static_cast<size_t>(w) + static_cast<size_t>(x - b.x0)) * 2];
                sample(static_cast<float>(x) + o[0], static_cast<float>(y) + o[1], px(x, y));
            }
        });
        touched_.add(b);
        dirty_.add(b);
    }
    /** A imagem de antes do traço num ponto qualquer, com uma curva por 4 x 4 pontos (Catmull-Rom): empurrar muitas vezes não a deixa baça. */
    void sample(float u, float v, uint8_t* out) {
        const int ix = static_cast<int>(std::floor(u)), iy = static_cast<int>(std::floor(v));
        const float fx = u - static_cast<float>(ix), fy = v - static_cast<float>(iy);
        if (fx == 0.f && fy == 0.f) { std::memcpy(out, old(ix, iy), 4); return; }
        const auto rom = [](float t, float* k) { const float t2 = t * t, t3 = t2 * t; k[0] = -0.5f * t3 + t2 - 0.5f * t; k[1] = 1.5f * t3 - 2.5f * t2 + 1.f; k[2] = -1.5f * t3 + 2.f * t2 + 0.5f * t; k[3] = 0.5f * t3 - 0.5f * t2; };
        float kx[4], ky[4], s[4] = {0, 0, 0, 0};
        rom(fx, kx); rom(fy, ky);
        for (int j = 0; j < 4; ++j) for (int i = 0; i < 4; ++i) {
            const uint8_t* q = old(ix + i - 1, iy + j - 1);
            const float k = kx[i] * ky[j], a = static_cast<float>(q[3]) * k;
            for (int c = 0; c < 3; ++c) s[c] += static_cast<float>(q[c]) * a;
            s[3] += a;
        }
        if (s[3] < 0.5f) { out[3] = 0; return; }
        for (int c = 0; c < 3; ++c) out[c] = detail::byte(s[c] / s[3]);
        out[3] = detail::byte(s[3]);
    }

    // ---------- tirar manchas ----------
    void heal() {
        const Box spot = Box{touched_.x0, touched_.y0, touched_.x1, touched_.y1}.in(img_.w, img_.h);
        if (spot.empty()) return;
        const int most = std::max(spot.x1 - spot.x0, spot.y1 - spot.y0), pad = std::max(24, most * 3 / 4);
        const Box all = Box{spot.x0 - pad, spot.y0 - pad, spot.x1 + pad, spot.y1 + pad}.in(img_.w, img_.h);
        const int W = all.x1 - all.x0, H = all.y1 - all.y0;
        // um buraco grande faz-se mais pequeno e traz-se para o tamanho certo: o dedo não pode esperar
        const int k = std::max(1, static_cast<int>(std::ceil(std::sqrt(static_cast<float>(W) * static_cast<float>(H) / 160000.f))));
        const int w = std::max(1, W / k), h = std::max(1, H / k);
        std::vector<uint8_t> small(static_cast<size_t>(w) * static_cast<size_t>(h) * 4), hole(static_cast<size_t>(w) * static_cast<size_t>(h), 0);
        const auto mark = [&](int x, int y) -> uint8_t { const auto m = mask_.find(tileOf(x, y)); return m == mask_.end() ? 0 : m->second[inTile(x, y)]; };
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
            int s[4] = {0, 0, 0, 0}, n = 0;
            uint8_t in = 0;
            for (int j = 0; j < k; ++j) for (int i = 0; i < k; ++i) {
                const int u = std::min(all.x1 - 1, all.x0 + x * k + i), v = std::min(all.y1 - 1, all.y0 + y * k + j);
                in = std::max(in, mark(u, v));
                const uint8_t* q = px(u, v);
                for (int c = 0; c < 4; ++c) s[c] += q[c];
                ++n;
            }
            const size_t o = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
            for (size_t c = 0; c < 4; ++c) small[o * 4 + c] = static_cast<uint8_t>(s[c] / n);
            hole[o] = in > 8;
        }
        fillHole(small, hole, w, h);
        for (int y = spot.y0; y < spot.y1; ++y) for (int x = spot.x0; x < spot.x1; ++x) {
            const float a = std::min(1.f, static_cast<float>(mark(x, y)) / 90.f);
            if (a <= 0.f) continue;
            before(tileOf(x, y));
            const float u = std::max(0.f, std::min(static_cast<float>(w - 1), (static_cast<float>(x - all.x0) + 0.5f) / static_cast<float>(k) - 0.5f)), v = std::max(0.f, std::min(static_cast<float>(h - 1), (static_cast<float>(y - all.y0) + 0.5f) / static_cast<float>(k) - 0.5f));
            const int ix = std::min(w - 1, static_cast<int>(u)), iy = std::min(h - 1, static_cast<int>(v)), jx = std::min(w - 1, ix + 1), jy = std::min(h - 1, iy + 1);
            const float fx = u - static_cast<float>(ix), fy = v - static_cast<float>(iy);
            const auto at = [&](int i, int j, size_t c) { return static_cast<float>(small[(static_cast<size_t>(j) * static_cast<size_t>(w) + static_cast<size_t>(i)) * 4 + c]); };
            uint8_t* q = px(x, y);
            for (size_t c = 0; c < 3; ++c) {
                const float to = (at(ix, iy, c) * (1 - fx) + at(jx, iy, c) * fx) * (1 - fy) + (at(ix, jy, c) * (1 - fx) + at(jx, jy, c) * fx) * fy;
                q[c] = detail::byte(static_cast<float>(q[c]) + (to - static_cast<float>(q[c])) * a);
            }
        }
        dirty_.add(spot);
    }

    png::Image img_;
    std::shared_ptr<const png::Image> first_;
    int tw_ = 0, th_ = 0;
    std::vector<Step> undo_, redo_;
    Box dirty_, touched_;
    bool on_ = false, sourced_ = false, fixed_ = false;
    Tool tool_ = Heal;
    Brush b_;
    float x_ = 0, y_ = 0, left_ = 0, sx_ = 0, sy_ = 0, ox_ = 0, oy_ = 0;
    std::map<int, Tile> was_, made_, mask_;
    std::map<int, std::vector<float>> field_;
    std::vector<float> held_;
    int side_ = 0;
};

}  // namespace studio::retouch
