// A linha do tempo da cena 3D: em cima os botões, no meio a régua com a agulha, em baixo uma linha por objeto com os keyframes dele.
// A primeira linha é a câmara. Aqui estão as medidas, onde o dedo cai e o desenho; o que cada toque faz decide-se em studio_workshop.hpp.
#pragma once
#include <algorithm>
#include <cmath>
#include <set>
#include <string>
#include <vector>

#include "studio_lang.hpp"
#include "studio_maker.hpp"
#include "studio_motionbar.hpp"
#include "studio_painter.hpp"

namespace studio::ui::dope {

using maker::Scene;
constexpr int64_t kCamera = -1;  // a linha da câmara

class Sheet {
public:
    float now = 0;     // a agulha, em frames
    static constexpr float kTall = 129.f, kKeys = 42.f, kRuler = 18.f, kRow = 23.f, kNames = 108.f, kEdge = 9.f;

    explicit Sheet(const float& density) : d_(density) {}
    void layout(int w, int h) { w_ = static_cast<float>(w); h_ = static_cast<float>(h); }
    void reset() { now = 0; first_ = 0; span_ = 0; roll_ = 0; }

    // ---------- onde ----------
    Box box() const { return {0, h_ - dp(kTall), w_, dp(kTall)}; }
    Box ruler() const { return {dp(kNames), h_ - dp(kTall - kKeys), w_ - dp(kNames), dp(kRuler)}; }
    Box rows() const { return {dp(kNames), h_ - dp(kTall - kKeys - kRuler), w_ - dp(kNames), dp(kTall - kKeys - kRuler)}; }
    Box names() const { const Box r = rows(); return {0, r.y, dp(kNames), r.h}; }
    /** Quantos frames se veem. */
    float span(const Scene& s) const { return span_ > 0 ? std::min(span_, static_cast<float>(s.length)) : static_cast<float>(s.length); }
    float cell(const Scene& s) const { return (ruler().w - 2 * dp(kEdge)) / span(s); }
    float x(const Scene& s, float f) const { return ruler().x + dp(kEdge) + (f - first(s)) * cell(s); }
    /** O frame debaixo de [x], dentro da cena. */
    int at(const Scene& s, float px) const { return std::max(0, std::min(s.length, static_cast<int>(std::lround(first(s) + (px - ruler().x - dp(kEdge)) / cell(s))))); }
    /** De quem é cada linha: a câmara, e os objetos do mais novo para o mais velho. */
    static std::vector<int64_t> who(const Scene& s) { std::vector<int64_t> w{kCamera}; for (auto i = s.things.rbegin(); i != s.things.rend(); ++i) w.push_back(i->id); return w; }
    float top(size_t row) const { return rows().y + static_cast<float>(row) * dp(kRow) - roll_; }
    /** A linha debaixo de [y]; -1 = nenhuma. */
    int row(const Scene& s, float y) const {
        const Box r = rows();
        if (y < r.y || y >= r.y + r.h) return -1;
        const int i = static_cast<int>((y - r.y + roll_) / dp(kRow));
        return i < static_cast<int>(s.things.size()) + 1 ? i : -1;
    }
    static std::vector<int> marks(const Scene& s, int64_t id) {
        std::vector<int> v;
        if (id == kCamera) for (const auto& k : s.sights) v.push_back(k.at);
        else if (const maker::Thing* t = s.find(id)) for (const auto& k : t->keys) v.push_back(k.at);
        return v;
    }
    /** O keyframe debaixo do dedo. */
    bool hit(const Scene& s, float px, float py, int64_t* id, int* frame) const {
        const int r = row(s, py);
        if (r < 0) return false;
        *id = who(s)[static_cast<size_t>(r)];
        float best = dp(15);
        for (const int f : marks(s, *id)) if (const float d = std::fabs(x(s, static_cast<float>(f)) - px); d < best) { best = d; *frame = f; }
        return best < dp(15);
    }

    // ---------- andar por ela ----------
    void scroll(const Scene& s, float dx, float dy) { first_ = first(s) - dx / cell(s); first_ = first(s); roll_ = std::max(0.f, std::min(dp(kRow) * static_cast<float>(s.things.size() + 1) - rows().h, roll_ - dy)); roll_ = std::max(0.f, roll_); }
    /** Aproxima [k] vezes, com o frame [under] sempre em [px]. */
    void zoom(const Scene& s, float k, float under, float px) {
        const float least = std::min(static_cast<float>(s.length), (ruler().w - 2 * dp(kEdge)) / dp(26));
        const float to = std::max(least, span(s) / k);
        span_ = to >= static_cast<float>(s.length) ? 0 : to;
        first_ = under - (px - ruler().x - dp(kEdge)) / cell(s);
        first_ = first(s);
    }
    float under(const Scene& s, float px) const { return first(s) + (px - ruler().x - dp(kEdge)) / cell(s); }
    /** A agulha não sai da vista. */
    void follow(const Scene& s) { const float n = span(s); if (now < first(s) || now > first(s) + n) first_ = now < first(s) ? now : now - n * 0.1f; first_ = first(s); }
    void reveal(const Scene& s, int64_t id) {
        const auto w = who(s);
        for (size_t i = 0; i < w.size(); ++i) if (w[i] == id) { const float a = static_cast<float>(i) * dp(kRow); roll_ = std::max(a + dp(kRow) - rows().h, std::min(a, roll_)); roll_ = std::max(0.f, roll_); }
    }

    // ---------- o desenho ----------
    void draw(Painter& g, const font::Font& font, const Scene& s, const std::set<int64_t>& chosen, bool through, int64_t held, int heldAt) const {
        const Box all = box(), r = ruler(), t = rows();
        const float ts = dp(12);
        g.rect(all, theme::kBar);
        g.rect({0, t.y, w_, t.h}, theme::kCell);
        // a régua: os números que couberem, em passos redondos
        static constexpr int steps[] = {1, 2, 5, 10, 20, 25, 50, 100, 200, 500, 1000, 2000};
        int step = steps[0];
        for (const int k : steps) { step = k; if (static_cast<float>(k) * cell(s) >= dp(38)) break; }
        const int a = static_cast<int>(first(s)), z = static_cast<int>(std::ceil(first(s) + span(s)));
        const int small = std::max(1, step / 5);
        for (int f = a / small * small; f <= z; f += small) {
            const float px = x(s, static_cast<float>(f));
            if (px < r.x) continue;
            const bool big = f % step == 0;
            g.rect({px - dp(0.5f), r.y + r.h - dp(big ? 5 : 3), dp(1), dp(big ? 5 : 3)}, theme::kSoft);
            if (big) { g.rect({px - dp(0.5f), t.y, dp(1), t.h}, theme::kTint); const std::string n = std::to_string(f); g.text(font, n, px - font.width(n, dp(10)) * 0.5f, r.y + dp(10), dp(10), theme::kSoft); }
        }
        const std::vector<int64_t> w = who(s);
        g.clip(Box{0, t.y, w_, t.h});
        for (size_t i = 0; i < w.size(); ++i) {
            const float y = top(i), mid = y + dp(kRow) * 0.5f;
            if (y > t.y + t.h || y + dp(kRow) < t.y) continue;
            const bool on = w[i] == kCamera ? through : !through && chosen.count(w[i]) != 0;
            const maker::Thing* o = w[i] == kCamera ? nullptr : s.find(w[i]);
            if (on) g.rect({dp(kNames), y, w_, dp(kRow)}, theme::kTint);
            const std::vector<int> m = marks(s, w[i]);
            for (size_t k = 0; k + 1 < m.size(); ++k) {
                const int ease = o ? o->keys[k].ease : s.sights[k].ease;
                const float px = std::max(x(s, static_cast<float>(m[k])), dp(kNames)), to = x(s, static_cast<float>(m[k + 1]));
                if (to > px) g.rrect({px, mid - dp(1.5f), to - px, dp(3)}, dp(1.5f), ease == motion::Cut ? theme::kTintOn : (theme::kBlue & 0xFFFFFFu) | 0x90000000u);
            }
            for (const int f : m) {
                const float px = x(s, static_cast<float>(f));
                if (px < dp(kNames)) continue;
                const bool here = f == static_cast<int>(now) || (held == w[i] && heldAt == f);
                moves::Bar::diamond(g, px, mid, dp(on || here ? 7.5f : 6.f), theme::kCell);
                moves::Bar::diamond(g, px, mid, dp(on || here ? 6.f : 4.5f), here ? 0xFFFFB02Eu : on ? theme::kBlue : theme::kInk);
            }
            g.rect({0, y, dp(kNames), dp(kRow)}, on ? theme::kAccent : theme::kBar);
            const uint32_t c = on ? theme::kDark : o && o->hidden ? theme::kSoft : theme::kStrong;
            if (o) { g.circle(dp(16), mid, dp(6), on ? theme::kDark : theme::kOutline); g.circle(dp(16), mid, dp(5), 0xFF000000u | (o->mesh->faces.empty() ? 0u : s.of(o->mesh->faces[0].paint).color)); }
            else g.icon(path::kVideocam, {dp(6), mid - dp(10), dp(20), dp(20)}, dp(16), c);
            const std::string name = o ? o->name : std::string(tr("Câmara"));
            const float in = dp(o && o->parent ? 36 : 28);
            g.text(font, name, in, mid + ts * 0.36f, std::min(ts, ts * (dp(kNames - 6) - in) / std::max(1.f, font.width(name, ts))), c);
        }
        g.clip(Box{0, 0, w_, h_});
        // a agulha: o número anda com ela
        const float px = x(s, now);
        if (px >= r.x) {
            g.rect({px - dp(0.75f), r.y + r.h - dp(2), dp(1.5f), t.h + dp(2)}, theme::kBlue);
            const std::string n = std::to_string(static_cast<int>(now));
            const float wide = std::max(dp(20), font.width(n, dp(11)) + dp(10));
            const Box b{std::max(r.x, std::min(w_ - wide, px - wide * 0.5f)), r.y, wide, r.h - dp(1)};
            g.rrect(b, dp(5), theme::kBlue);
            g.text(font, n, b.x + (wide - font.width(n, dp(11))) * 0.5f, b.y + b.h * 0.5f + dp(4), dp(11), theme::kWhite);
        }
    }

private:
    float dp(float v) const { return v * d_; }
    float first(const Scene& s) const { return std::max(0.f, std::min(static_cast<float>(s.length) - span(s), first_)); }
    const float& d_;
    float w_ = 1, h_ = 1, first_ = 0, span_ = 0, roll_ = 0;
};

}  // namespace studio::ui::dope
