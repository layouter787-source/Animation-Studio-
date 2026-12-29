// Os botões da malha: uma tira do lado contrário à barra do movimento, com o que o dedo lhe faz (puxar um ponto, empurrar, inchar,
// encolher, torcer, alisar, repor, prender) e, ao lado, o tamanho e a força do pincel e quantos pontos tem a malha. Antes disso, a fazer
// a malha: sozinha (pela forma do desenho, ou em grade) ou à mão (contornar, pôr, tirar, cortar).
#pragma once
#include <algorithm>
#include <cmath>
#include <functional>
#include <string>

#include "studio_app.hpp"
#include "studio_glyphs.hpp"
#include "studio_lang.hpp"
#include "studio_signs.hpp"

namespace studio::ui::nets {

enum class Key : int { None = -1, Pull, Smudge, Bloat, Pinch, Twirl, Relax, Restore, Hold, Own, kCount, Auto, Grid, Loop, Point, Drop, Cut, Many, Ready, Reach, Force, Points, Below, Name, Above, Card };

class Strip {
public:
    Strip(const float& density, const font::Font& letters) : d_(density), font_(letters) {}
    void layout(const app::Session& S, float w, float h, float top, float bottom, bool below) {
        w_ = w; h_ = h; top_ = top; bottom_ = bottom; below_ = below;
        shown_ = S.moving() == app::Session::Moving::Net && !S.playing();
        knit_ = shown_ && S.knitting();
        parts_ = shown_ && !knit_ && !own_ && S.puppet();
    }
    bool holding() const { return ptr_ >= 0; }
    bool open() const { return own_; }
    void shut() { own_ = false; }
    void release() { ptr_ = -1; key_ = Key::None; told_ = roamed_ = false; }
    bool shown() const { return shown_; }

    Box boxOf(Key k) const {
        if (!shown_) return {};
        const int i = static_cast<int>(k);
        if (knit_ != (k >= Key::Auto && k <= Key::Ready) && (k < Key::kCount || (k >= Key::Auto && k <= Key::Ready))) return {};
        if (k >= Key::Auto && k <= Key::Ready) {
            const Box b = bar();
            float x = b.x + dp(4);
            for (int j = static_cast<int>(Key::Auto); j < i; ++j) x += dp(wide(static_cast<Key>(j)));
            return Box{x, b.y + dp(4), dp(wide(k) - 3), dp(32)};
        }
        if (i >= 0 && k < Key::kCount) { const Box b = bar(); return Box{b.x + dp(4) + static_cast<float>(i) * dp(kKeyW), b.y + dp(4), dp(kKeyW - 3), dp(32)}; }
        const Box c = card();
        if (!knit_ && own_ && k >= Key::Reach && k <= Key::Points) return Box{c.x + dp(4), c.y + dp(4) + static_cast<float>(i - static_cast<int>(Key::Reach)) * dp(kRow), c.w - dp(8), dp(kRow)};
        if (parts_ && k == Key::Below) return Box{c.x + dp(4), c.y + dp(4), dp(33), dp(32)};
        if (parts_ && k == Key::Above) return Box{c.x + c.w - dp(37), c.y + dp(4), dp(33), dp(32)};
        if (parts_ && k == Key::Name) return Box{c.x + dp(40), c.y + dp(4), c.w - dp(80), dp(32)};
        return {};
    }
    /** O que ocupa do lado contrário à barra. */
    Box room() const { if (!shown_) return {}; Box b = bar(); if ((own_ && !knit_) || parts_) { const Box c = card(); b = Box{std::min(b.x, c.x), std::min(b.y, c.y), std::max(b.w, c.w), b.h + c.h + dp(6)}; } return b; }

    /** true = o toque é da tira. */
    bool touch(app::Session& S, int action, int id, float x, float y, int64_t t) {
        if (action == app::Down) {
            if (!shown_) return false;
            const Key k = hit(x, y);
            if (ptr_ >= 0) return k != Key::None;
            if (k == Key::None) return false;
            ptr_ = id; key_ = k; x0_ = x; y0_ = y; t0_ = t; told_ = roamed_ = false;
            if ((k >= Key::Reach && k <= Key::Points) || k == Key::Many) slide(S, x);
            return true;
        }
        if (id != ptr_) return false;
        if (action == app::Cancel) { S.endMotion(false); release(); return true; }
        if (std::hypot(x - x0_, y - y0_) > dp(8)) roamed_ = true;
        if (action == app::Move) { if ((key_ >= Key::Reach && key_ <= Key::Points) || key_ == Key::Many) slide(S, x); return true; }
        const Key k = key_;
        const bool tap = !roamed_ && !told_ && hit(x, y) == k;
        S.endMotion(true);
        release();
        if (tap && k < Key::Own) S.kneader = static_cast<net::Brush>(k);
        if (tap && k == Key::Own) own_ = !own_;
        if (tap && k == Key::Auto) S.generate(net::Auto);
        if (tap && k == Key::Grid) S.generate(net::Grid);
        if (tap && k >= Key::Loop && k <= Key::Cut) S.knitter = static_cast<app::Session::Knit>(static_cast<int>(k) - static_cast<int>(Key::Loop));
        if (tap && k == Key::Ready) S.knit(false);
        if (tap && (k == Key::Below || k == Key::Above)) S.stepPart(k == Key::Below ? -1 : 1);
        return true;
    }
    bool tick(int64_t t, std::string* say) {
        if (ptr_ < 0 || roamed_ || told_ || t - t0_ < 420 || !(key_ < Key::kCount || (key_ >= Key::Loop && key_ <= Key::Many))) return false;
        told_ = true;
        static constexpr const char* kNames[] = {"Puxar um ponto da malha", "Empurrar com o dedo", "Inchar", "Encolher", "Torcer", "Alisar", "Repor como era", "Prender ou soltar pontos", "Tamanho, força e pontos"};
        static constexpr const char* kKnits[] = {"Contornar o sítio da malha", "Pôr ou mudar pontos", "Tirar pontos", "Cortar ligações", "Quantos pontos"};
        *say = tr(key_ >= Key::Loop ? kKnits[static_cast<int>(key_) - static_cast<int>(Key::Loop)] : kNames[static_cast<int>(key_)]);
        return true;
    }

    void draw(Painter& g, const app::Session& S, const std::function<void(Painter&, const Box&, float)>& back) const {
        if (!shown_) return;
        back(g, bar(), dp(theme::kPanel));
        if (knit_) for (int i = static_cast<int>(Key::Auto); i <= static_cast<int>(Key::Ready); ++i) {
            const Key k = static_cast<Key>(i);
            const Box b = boxOf(k);
            if (k == Key::Many) {  // quantos pontos, ao fazê-la
                const float cy = b.y + b.h * 0.5f, a = b.x + dp(12), e = b.x + b.w - dp(32), at = a + (e - a) * static_cast<float>(std::max(0, S.meshAcross() - kFew)) / static_cast<float>(net::kMost - kFew), ts = dp(12);
                const std::string n = std::to_string(S.meshAcross());
                g.line(a, cy, e, cy, dp(4), theme::kOutline); g.line(a, cy, at, cy, dp(4), theme::kBlue);
                g.circle(at, cy, dp(8), theme::kInk);
                g.text(font_, n, b.x + b.w - dp(5) - font_.width(n, ts), cy + ts * 0.36f, ts, theme::kSoft);
                continue;
            }
            const bool on = k == Key::Auto ? S.meshKind() == net::Auto : k == Key::Grid ? S.meshKind() == net::Grid : k != Key::Ready && i - static_cast<int>(Key::Loop) == static_cast<int>(S.knitter);
            g.rrect(b, dp(theme::kKey), k == Key::Ready ? theme::kBlue : on ? theme::kAccent : theme::kTint);
            if (ptr_ >= 0 && key_ == k && !roamed_) g.rrect(b, dp(theme::kKey), theme::kPress);
            const uint32_t c = k == Key::Ready ? theme::kWhite : on ? theme::kDark : theme::kInk;
            if (k >= Key::Loop && k <= Key::Cut) { face(g, d_, k, b, c); continue; }
            const std::string word = tr(k == Key::Auto ? "Automática" : k == Key::Grid ? "Grade" : "Mexer");
            const float ts = std::min(dp(12), dp(12) * (b.w - dp(6)) / std::max(1.f, font_.width(word, dp(12))));
            g.text(font_, word, b.x + (b.w - font_.width(word, ts)) * 0.5f, b.y + b.h * 0.5f + ts * 0.36f, ts, c);
        }
        if (!knit_) for (int i = 0; i < static_cast<int>(Key::kCount); ++i) {
            const Key k = static_cast<Key>(i);
            const Box b = boxOf(k);
            const bool on = k == Key::Own ? own_ : i == static_cast<int>(S.kneader);
            g.rrect(b, dp(theme::kKey), on ? theme::kAccent : theme::kTint);
            if (ptr_ >= 0 && key_ == k && !roamed_) g.rrect(b, dp(theme::kKey), theme::kPress);
            face(g, d_, k, b, on ? theme::kDark : theme::kInk);
        }
        if (parts_) {
            back(g, card(), dp(theme::kPanel));
            for (const Key k : {Key::Below, Key::Above}) {
                const Box b = boxOf(k);
                g.rrect(b, dp(theme::kKey), ptr_ >= 0 && key_ == k ? theme::kPress : theme::kTint);
                const float cx = b.x + b.w * 0.5f, cy = b.y + b.h * 0.5f, s = k == Key::Below ? -1.f : 1.f;
                g.line(cx - s * dp(3), cy - dp(6), cx + s * dp(3), cy, dp(1.8f), theme::kInk); g.line(cx + s * dp(3), cy, cx - s * dp(3), cy + dp(6), dp(1.8f), theme::kInk);
            }
            const Box n = boxOf(Key::Name);
            const float ts = dp(12.5f);
            g.clip(n);
            const std::string& name = S.layerName();
            g.text(font_, name, n.x + std::max(dp(4), (n.w - font_.width(name, ts)) * 0.5f), n.y + n.h * 0.5f + ts * 0.36f, ts, theme::kStrong);
            g.unclip();
        }
        if (!own_ || knit_) return;
        back(g, card(), dp(theme::kPanel));
        const float ts = dp(12);
        const auto row = [&](Key k, const char* name, const std::string& value, float u) {
            const Box b = boxOf(k);
            const float cy = b.y + b.h * 0.5f, at = left() + (right() - left()) * u;
            g.text(font_, name, b.x + dp(8), cy + ts * 0.36f, ts, theme::kStrong);
            g.text(font_, value, b.x + b.w - dp(8) - font_.width(value, ts), cy + ts * 0.36f, ts, theme::kSoft);
            g.line(left(), cy, right(), cy, dp(4), theme::kOutline); g.line(left(), cy, at, cy, dp(4), theme::kBlue);
            g.circle(at, cy, dp(8), theme::kInk);
        };
        using A = app::Session;
        row(Key::Reach, tr("Tamanho"), std::to_string(static_cast<int>(std::lround(S.netReach))), (S.netReach - A::kLeastReach) / (A::kMostReach - A::kLeastReach));
        row(Key::Force, tr("Força"), std::to_string(static_cast<int>(std::lround(S.netForce * 100.f))) + "%", S.netForce);
        row(Key::Points, tr("Pontos"), std::to_string(S.meshAcross()), static_cast<float>(std::max(0, S.meshAcross() - kFew)) / static_cast<float>(net::kMost - kFew));
    }

    /** O desenho de cada botão. */
    static void face(Painter& g, float density, Key k, const Box& b, uint32_t c) {
        const auto dp = [&](float v) { return v * density; };
        const float cx = b.x + b.w * 0.5f, cy = b.y + b.h * 0.5f, t = dp(1.6f);
        const auto arrow = [&](float x0, float y0, float x1, float y1) {
            x0 = cx + dp(x0); y0 = cy + dp(y0); x1 = cx + dp(x1); y1 = cy + dp(y1);
            g.line(x0, y0, x1, y1, t, c);
            const float n = std::max(1e-3f, std::hypot(x1 - x0, y1 - y0)), ux = (x1 - x0) / n * dp(3.f), uy = (y1 - y0) / n * dp(3.f);
            g.line(x1, y1, x1 - ux - uy, y1 - uy + ux, t, c); g.line(x1, y1, x1 - ux + uy, y1 - uy - ux, t, c);
        };
        const auto curve = [&](const std::function<void(float, float*, float*)>& f) {
            float px, py, x, y;
            f(0.f, &px, &py);
            for (int i = 1; i <= 16; ++i) { f(static_cast<float>(i) / 16.f, &x, &y); g.line(cx + dp(px), cy + dp(py), cx + dp(x), cy + dp(y), t, c); px = x; py = y; }
        };
        switch (k) {
            case Key::Pull:  // um canto da malha puxado
                for (const float v : {-8.f, 0.f}) { curve([v](float u, float* x, float* y) { *x = -8.f + 14.f * u; *y = v + (v == 0.f ? 4.f * u * u : 0.f); }); curve([v](float u, float* x, float* y) { *y = -8.f + 14.f * u; *x = v + (v == 0.f ? 4.f * u * u : 0.f); }); }
                g.circle(cx + dp(6), cy + dp(6), dp(3.2f), c);
                break;
            case Key::Smudge:  // linhas empurradas para o lado
                for (const float v : {-5.f, 0.f, 5.f}) curve([v](float u, float* x, float* y) { const float q = 2.f * u - 1.f; *y = q * 8.f; *x = v - 3.f + 6.f * (1.f - q * q) * (1.f - q * q); });
                break;
            case Key::Bloat: case Key::Pinch:
                for (const float a : {0.7854f, 2.3562f, 3.927f, 5.4978f}) { const float x = std::cos(a), y = std::sin(a); if (k == Key::Bloat) arrow(x * 3.f, y * 3.f, x * 9.5f, y * 9.5f); else arrow(x * 10.f, y * 10.f, x * 3.5f, y * 3.5f); }
                break;
            case Key::Twirl:
                curve([](float u, float* x, float* y) { const float a = u * 9.4f, r = 1.f + u * 7.5f; *x = r * std::cos(a); *y = r * std::sin(a); });
                break;
            case Key::Relax:  // do torto para o liso
                curve([](float u, float* x, float* y) { *x = -9.f + 18.f * u; *y = -4.f + 3.2f * std::sin(u * 18.85f) * (1.f - u); });
                g.line(cx - dp(9), cy + dp(5), cx + dp(9), cy + dp(5), t, c);
                break;
            case Key::Restore:  // a malha direita
                for (const float v : {-7.f, 0.f, 7.f}) { g.line(cx - dp(7), cy + dp(v), cx + dp(7), cy + dp(v), t, c); g.line(cx + dp(v), cy - dp(7), cx + dp(v), cy + dp(7), t, c); }
                break;
            case Key::Loop:  // um risco à volta, com pontos
                for (int i = 0; i < 24; ++i) if (i % 3 != 2) { const float a = static_cast<float>(i) * 0.2618f, e = a + 0.2618f; g.line(cx + dp(8.5f) * std::cos(a), cy + dp(7.f) * std::sin(a), cx + dp(8.5f) * std::cos(e), cy + dp(7.f) * std::sin(e), t, c); }
                g.circle(cx + dp(8.5f), cy, dp(2.6f), c);
                break;
            case Key::Point: case Key::Drop:  // um triângulo, e mais ou menos
                g.line(cx - dp(8), cy + dp(6), cx - dp(1), cy - dp(7), t, c); g.line(cx - dp(1), cy - dp(7), cx + dp(3), cy + dp(2), t, c); g.line(cx - dp(8), cy + dp(6), cx + dp(1), cy + dp(6), t, c);
                g.circle(cx - dp(8), cy + dp(6), dp(2.2f), c); g.circle(cx - dp(1), cy - dp(7), dp(2.2f), c);
                g.line(cx + dp(3.5f), cy + dp(6), cx + dp(10), cy + dp(6), dp(1.9f), c);
                if (k == Key::Point) g.line(cx + dp(6.75f), cy + dp(2.75f), cx + dp(6.75f), cy + dp(9.25f), dp(1.9f), c);
                break;
            case Key::Cut:  // uma ligação partida
                g.line(cx - dp(8), cy + dp(5), cx - dp(2.5f), cy + dp(1.6f), t, c); g.line(cx + dp(2.5f), cy - dp(1.6f), cx + dp(8), cy - dp(5), t, c);
                g.circle(cx - dp(8), cy + dp(5), dp(2.4f), c); g.circle(cx + dp(8), cy - dp(5), dp(2.4f), c);
                g.line(cx - dp(3), cy - dp(7.5f), cx + dp(3), cy + dp(7.5f), dp(1.8f), c);
                break;
            case Key::Hold: g.icon(path::kPin, b, dp(17), c); break;
            case Key::Own: g.icon(path::kTune, b, dp(17), c); break;
            default: break;
        }
    }

private:
    static constexpr float kKeyW = 38.f, kRow = 30.f;
    static constexpr int kFew = 3;
    float dp(float v) const { return v * d_; }
    static float wide(Key k) { return k == Key::Auto ? 82.f : k == Key::Many ? 128.f : k == Key::Grid || k == Key::Ready ? 58.f : kKeyW; }
    Box bar() const {
        float w = static_cast<float>(static_cast<int>(Key::kCount)) * dp(kKeyW) + dp(5);
        if (knit_) { w = dp(5); for (int j = static_cast<int>(Key::Auto); j <= static_cast<int>(Key::Ready); ++j) w += dp(wide(static_cast<Key>(j))); }
        const float h = dp(40);
        return Box{std::round((w_ - w) * 0.5f), below_ ? top_ + dp(4) : h_ - bottom_ - dp(4) - h, w, h};
    }
    Box card() const {
        const Box b = bar();
        const float w = std::min(w_ - dp(8), dp(own_ ? 300 : 210)), h = own_ ? dp(8 + kRow * 3) : dp(40);
        return Box{std::round((w_ - w) * 0.5f), below_ ? b.y + b.h + dp(6) : b.y - dp(6) - h, w, h};
    }
    float left() const { return card().x + dp(88); }
    float right() const { return card().x + card().w - dp(74); }
    Key hit(float x, float y) const {
        if (!shown_) return Key::None;
        if (((own_ && !knit_) || parts_) && card().has(x, y)) {
            for (const Key k : {Key::Reach, Key::Force, Key::Points, Key::Below, Key::Name, Key::Above}) if (boxOf(k).has(x, y)) return k;
            return Key::Card;
        }
        if (!bar().has(x, y)) return Key::None;
        for (int i = 0; i <= static_cast<int>(Key::Ready); ++i) if (boxOf(static_cast<Key>(i)).has(x, y)) return static_cast<Key>(i);
        return Key::Card;
    }
    void slide(app::Session& S, float x) {
        using A = app::Session;
        const float u = std::max(0.f, std::min(1.f, (x - left()) / std::max(1.f, right() - left())));
        if (key_ == Key::Reach) S.netReach = std::round(A::kLeastReach + u * (A::kMostReach - A::kLeastReach));
        if (key_ == Key::Force) S.netForce = std::round(u * 20.f) / 20.f;
        const float mu = std::max(0.f, std::min(1.f, (x - boxOf(Key::Many).x - dp(12)) / std::max(1.f, boxOf(Key::Many).w - dp(44))));
        if (key_ == Key::Points || key_ == Key::Many) if (const int n = kFew + static_cast<int>(std::lround((key_ == Key::Many ? mu : u) * static_cast<float>(net::kMost - kFew))); n != S.meshAcross()) S.previewMesh(n);
    }

    const float& d_;
    const font::Font& font_;
    float w_ = 0.f, h_ = 0.f, top_ = 0.f, bottom_ = 0.f, x0_ = 0.f, y0_ = 0.f;
    bool knit_ = false, below_ = false, shown_ = false, own_ = false, parts_ = false, told_ = false, roamed_ = false;
    int ptr_ = -1;
    Key key_ = Key::None;
    int64_t t0_ = 0;
};

}  // namespace studio::ui::nets
