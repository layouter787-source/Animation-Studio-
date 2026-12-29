// Os botões dos ossos: uma tira pequena do lado contrário à barra do movimento. A pô-los: osso novo, ajustar as juntas, e o que o osso
// escolhido tem de seu (força, mola, limites, elástico). A mexê-los: IK, FK ou esticar, prender a ponta, virar a dobra, e as poses.
#pragma once
#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "studio_app.hpp"
#include "studio_glyphs.hpp"
#include "studio_lang.hpp"
#include "studio_signs.hpp"

namespace studio::ui::rigs {

enum class Key : int { None = -1, IK, FK, Stretch, Pin, Flip, Copy, Paste, Swap, Mirror, Rest, Mesh, New, Joints, Own, Tie, Person, kCount, Grip, Spring, Limits, Elastic, Below, Name, Above, Auto, Loose, Card };

class Strip {
public:
    Strip(const float& density, const font::Font& letters) : d_(density), font_(letters) {}
    void layout(const app::Session& S, float w, float h, float top, float bottom, bool below) {
        w_ = w; h_ = h; top_ = top; bottom_ = bottom; below_ = below;
        shown_ = S.moving() == app::Session::Moving::Bones && !S.playing();
        build_ = S.building();
        bare_ = S.rig().empty(); puppet_ = S.puppet();
        if (!shown_ || !build_ || !S.chosenBone() || S.tying) own_ = false;
        tie_ = shown_ && build_ && S.tying;
    }
    bool holding() const { return ptr_ >= 0; }
    bool open() const { return own_; }
    void shut() { own_ = false; }
    /** Pediu-se a malha: quem trata disso é o ecrã. */
    bool takeMesh() { return std::exchange(mesh_, false); }
    void release() { ptr_ = -1; key_ = Key::None; told_ = roamed_ = false; }

    Box boxOf(Key k) const {
        if (!shown_) return {};
        const std::vector<Key>& all = keys();
        const auto it = std::find(all.begin(), all.end(), k);
        if (it != all.end()) {
            const Box b = bar();
            return Box{b.x + dp(4) + static_cast<float>(it - all.begin()) * dp(kKeyW), b.y + dp(4), dp(kKeyW - 3), dp(32)};
        }
        if (tie_ && k >= Key::Below && k <= Key::Loose) {
            const Box c = card();
            const float at[] = {4, 40, 164, 200, 238, 274}, *x = &at[static_cast<int>(k) - static_cast<int>(Key::Below)];
            return Box{c.x + dp(x[0]), c.y + dp(4), dp(x[1] - x[0] - (k == Key::Above ? 5 : 3)), c.h - dp(8)};
        }
        if (own_ && k >= Key::Grip && k <= Key::Elastic) { const Box c = card(); return Box{c.x + dp(4), c.y + dp(4) + static_cast<float>(static_cast<int>(k) - static_cast<int>(Key::Grip)) * dp(kRow), c.w - dp(8), dp(kRow)}; }
        return {};
    }

    /** O que ocupa do lado contrário à barra. */
    Box room() const { if (!shown_) return {}; Box b = bar(); if (own_ || tie_) { const Box c = card(); b = Box{std::min(b.x, c.x), std::min(b.y, c.y), std::max(b.w, c.w), b.h + c.h + dp(6)}; } return b; }
    /** true = o toque é da tira. */
    bool touch(app::Session& S, int action, int id, float x, float y, int64_t t) {
        if (action == app::Down) {
            if (!shown_) return false;
            if (ptr_ >= 0) return bar().has(x, y) || ((own_ || tie_) && card().has(x, y));
            const Key k = hit(x, y);
            if (k == Key::None) return false;
            ptr_ = id; key_ = k; x0_ = x; y0_ = y; t0_ = t; told_ = roamed_ = false;
            if (k == Key::Limits) { const bones::Bone* b = S.chosenBone(); high_ = b && std::fabs(x - knob(b->high)) < std::fabs(x - knob(b->low)); }
            if (k == Key::Grip || k == Key::Spring) slide(S, x);
            return true;
        }
        if (id != ptr_) return false;
        if (action == app::Cancel) { S.endMotion(false); release(); return true; }
        if (std::hypot(x - x0_, y - y0_) > dp(8)) roamed_ = true;
        if (action == app::Move) { if (key_ >= Key::Grip && key_ <= Key::Elastic && (roamed_ || key_ != Key::Limits)) slide(S, x); return true; }
        const Key k = key_;
        const bool tap = !roamed_ && !told_ && hit(x, y) == k;
        if (tap && k == Key::Limits) S.previewBone([](bones::Bone& b) { b.limited = !b.limited; });
        if (tap && k == Key::Elastic) S.previewBone([](bones::Bone& b) { b.elastic = !b.elastic; });
        S.endMotion(true);
        release();
        if (tap) press(S, k, t);
        return true;
    }
    bool tick(int64_t t, std::string* say) {
        if (!word_.empty()) { *say = word_; word_.clear(); return true; }
        if (ptr_ < 0 || roamed_ || told_ || t - t0_ < 420 || (key_ >= Key::kCount && key_ != Key::Auto && key_ != Key::Loose)) return false;
        told_ = true;
        static constexpr const char* kNames[] = {"Levar a ponta: dobra a cadeia toda", "Rodar só este osso", "Esticar o osso", "Prender a ponta à folha", "Dobrar para o outro lado", "Copiar a pose", "Colar a pose", "Trocar os lados do corpo", "Espelhar a pose", "Pose de repouso", "Malha: dobrar esta camada", "Osso novo", "Ajustar as juntas", "Definições do osso", "Que ossos mexem cada camada", "Esqueleto de pessoa"};
        *say = key_ == Key::Auto ? tr("Ligar as camadas sozinho") : key_ == Key::Loose ? tr("Camada solta do esqueleto") : tr(kNames[static_cast<int>(key_)]);
        return true;
    }

    void draw(Painter& g, const app::Session& S, const std::function<void(Painter&, const Box&, float)>& back) const {
        if (!shown_) return;
        back(g, bar(), dp(theme::kPanel));
        for (const Key k : keys()) {
            const Box b = boxOf(k);
            const bool can = able(S, k), on = lit(S, k);
            g.rrect(b, dp(theme::kKey), on && can ? theme::kAccent : theme::kTint);
            if (ptr_ >= 0 && key_ == k && !roamed_) g.rrect(b, dp(theme::kKey), theme::kPress);
            face(g, font_, d_, k, b, !can ? theme::kDim : on ? theme::kDark : theme::kInk);
        }
        if (tie_) {  // que camada é, e os ossos dela (que se tocam na folha)
            back(g, card(), dp(theme::kPanel));
            for (const Key k : {Key::Below, Key::Above, Key::Auto, Key::Loose}) {
                const Box b = boxOf(k);
                const bool on = k == Key::Loose && S.loose();
                g.rrect(b, dp(theme::kKey), on ? theme::kAccent : theme::kTint);
                if (ptr_ >= 0 && key_ == k && !roamed_) g.rrect(b, dp(theme::kKey), theme::kPress);
                const uint32_t c = on ? theme::kDark : theme::kInk;
                const float cx = b.x + b.w * 0.5f, cy = b.y + b.h * 0.5f, s = k == Key::Below ? -1.f : 1.f;
                if (k == Key::Auto) sign(g, Sign::Wand, b, dp(17), c);
                else if (k == Key::Loose) sign(g, Sign::Lean, b, dp(16), c);
                else { g.line(cx - s * dp(3), cy - dp(6), cx + s * dp(3), cy, dp(1.8f), c); g.line(cx + s * dp(3), cy, cx - s * dp(3), cy + dp(6), dp(1.8f), c); }
            }
            const Box n = boxOf(Key::Name);
            std::string name = S.layerName();
            const float ts = dp(12.5f);
            while (name.size() > 3 && font_.width(name, ts) > n.w - dp(8)) { do name.pop_back(); while (!name.empty() && (static_cast<unsigned char>(name.back()) & 0xC0) == 0x80); }
            g.text(font_, name, n.x + (n.w - font_.width(name, ts)) * 0.5f, n.y + n.h * 0.5f + ts * 0.36f, ts, theme::kStrong);
            return;
        }
        const bones::Bone* bone = S.chosenBone();
        if (!own_ || !bone) return;
        const Box c = card();
        back(g, c, dp(theme::kPanel));
        const float ts = dp(12);
        const auto row = [&](Key k, const std::string& name, const std::string& value) {
            const Box b = boxOf(k);
            g.text(font_, name, b.x + dp(8), b.y + b.h * 0.5f + ts * 0.36f, ts, theme::kStrong);
            g.text(font_, value, b.x + b.w - dp(8) - font_.width(value, ts), b.y + b.h * 0.5f + ts * 0.36f, ts, theme::kSoft);
            return b.y + b.h * 0.5f;
        };
        const auto rail = [&](float cy, float from, float to) { g.line(left(), cy, right(), cy, dp(4), theme::kOutline); g.line(from, cy, to, cy, dp(4), theme::kBlue); };
        const auto percent = [](float v) { return std::to_string(static_cast<int>(std::lround(v * 100.f))) + "%"; };
        float cy = row(Key::Grip, tr("Força"), percent(bone->grip)), at = left() + (right() - left()) * bone->grip / kMostGrip;
        rail(cy, left(), at); g.circle(at, cy, dp(8), theme::kInk);
        cy = row(Key::Spring, tr("Mola"), percent(bone->spring)); at = left() + (right() - left()) * bone->spring;
        rail(cy, left(), at); g.circle(at, cy, dp(8), theme::kInk);
        const auto turned = [](float a) { return std::to_string(static_cast<int>(std::lround(a * 57.29578f))); };
        cy = row(Key::Limits, tr("Limites"), bone->limited ? turned(bone->low) + "° " + turned(bone->high) + "°" : tr("Livre"));
        if (bone->limited) { rail(cy, knob(bone->low), knob(bone->high)); g.circle(knob(bone->low), cy, dp(8), theme::kInk); g.circle(knob(bone->high), cy, dp(8), theme::kInk); }
        else g.line(left(), cy, right(), cy, dp(4), theme::kOutline);
        cy = row(Key::Elastic, tr("Elástico"), "");
        const Box b = boxOf(Key::Elastic), knobs{b.x + b.w - dp(8 + 34), cy - dp(9), dp(34), dp(18)};
        g.rrect(knobs, dp(9), bone->elastic ? theme::kBlue : theme::kOutline);
        g.circle(bone->elastic ? knobs.x + knobs.w - dp(9) : knobs.x + dp(9), cy, dp(7), bone->elastic ? theme::kWhite : theme::kInk);
    }

    /** O desenho de cada botão. */
    static void face(Painter& g, const font::Font& letters, float density, Key k, const Box& b, uint32_t c) {
        const auto dp = [&](float v) { return v * density; };
        const float cx = b.x + b.w * 0.5f, cy = b.y + b.h * 0.5f, t = dp(1.7f), s = dp(17);
        const auto arrow = [&](float x0, float y0, float x1, float y1) {
            g.line(x0, y0, x1, y1, t, c);
            const float n = std::max(1e-3f, std::hypot(x1 - x0, y1 - y0)), ux = (x1 - x0) / n * dp(3.6f), uy = (y1 - y0) / n * dp(3.6f);
            g.line(x1, y1, x1 - ux - uy, y1 - uy + ux, t, c); g.line(x1, y1, x1 - ux + uy, y1 - uy - ux, t, c);
        };
        switch (k) {
            case Key::IK: case Key::FK: {
                const char* n = k == Key::IK ? "IK" : "FK";
                g.text(letters, n, cx - letters.width(n, dp(14)) * 0.5f, cy + dp(5), dp(14), c);
                break;
            }
            case Key::Stretch: arrow(cx, cy, cx - dp(8.5f), cy); arrow(cx, cy, cx + dp(8.5f), cy); break;
            case Key::Pin: g.icon(path::kPin, b, s, c); break;
            case Key::Flip:  // a perna e o joelho dos dois lados
                g.line(cx, cy - dp(8), cx + dp(6), cy, t, c); g.line(cx + dp(6), cy, cx, cy + dp(8), t, c);
                for (int i = 0; i < 3; ++i) { const float u = static_cast<float>(i) / 3.f + 0.06f, v = u + 0.2f; g.line(cx - dp(6) * u, cy - dp(8) * (1 - u), cx - dp(6) * v, cy - dp(8) * (1 - v), t, c); g.line(cx - dp(6) * u, cy + dp(8) * (1 - u), cx - dp(6) * v, cy + dp(8) * (1 - v), t, c); }
                break;
            case Key::Copy: sign(g, Sign::Copy, b, s, c); break;
            case Key::Paste: sign(g, Sign::Paste, b, s, c); break;
            case Key::Swap: arrow(cx - dp(8), cy - dp(4), cx + dp(8), cy - dp(4)); arrow(cx + dp(8), cy + dp(4), cx - dp(8), cy + dp(4)); break;
            case Key::Mirror: sign(g, Sign::FlipH, b, s, c); break;
            case Key::Rest:  // um boneco de braços abertos
                g.circle(cx, cy - dp(6), dp(2.6f), c); g.line(cx - dp(7.5f), cy - dp(1.2f), cx + dp(7.5f), cy - dp(1.2f), t, c); g.line(cx, cy - dp(3), cx, cy + dp(3), t, c);
                g.line(cx, cy + dp(3), cx - dp(4), cy + dp(8.5f), t, c); g.line(cx, cy + dp(3), cx + dp(4), cy + dp(8.5f), t, c);
                break;
            case Key::Mesh:  // uma rede com uma curva
                for (const float v : {-7.f, 0.f, 7.f}) {
                    float px = -8.f, py = v;
                    for (int i = 1; i <= 8; ++i) { const float x = -8.f + 2.f * static_cast<float>(i), y = v + 2.4f * std::sin(static_cast<float>(i) * 0.7854f); g.line(cx + dp(px), cy + dp(py), cx + dp(x), cy + dp(y), t * 0.85f, c); g.line(cx + dp(v + 2.4f * std::sin(static_cast<float>(i - 1) * 0.7854f)), cy + dp(px), cx + dp(v + 2.4f * std::sin(static_cast<float>(i) * 0.7854f)), cy + dp(x), t * 0.85f, c); px = x; py = y; }
                }
                break;
            case Key::New: {
                const float ax = cx - dp(7), ay = cy + dp(7), bx = cx + dp(3), by = cy - dp(3);
                g.line(ax, ay, bx, by, dp(2.6f), c); g.circle(ax, ay, dp(3), c); g.circle(bx, by, dp(3), c);
                g.line(cx + dp(4), cy + dp(5.5f), cx + dp(9), cy + dp(5.5f), t, c); g.line(cx + dp(6.5f), cy + dp(3), cx + dp(6.5f), cy + dp(8), t, c);
                break;
            }
            case Key::Joints: {
                g.border(Box{cx - dp(3.4f), cy - dp(3.4f), dp(6.8f), dp(6.8f)}, dp(3.4f), t, c);
                for (const auto& [x, y] : {std::pair<float, float>{1.f, 0.f}, {-1.f, 0.f}, {0.f, 1.f}, {0.f, -1.f}}) arrow(cx + x * dp(5), cy + y * dp(5), cx + x * dp(9), cy + y * dp(9));
                break;
            }
            case Key::Own: g.icon(path::kTune, b, s, c); break;
            case Key::Tie:  // duas folhas e um osso a prendê-las
                g.border(Box{cx - dp(9), cy - dp(8), dp(11), dp(11)}, dp(2), t, c); g.border(Box{cx - dp(2), cy - dp(3), dp(11), dp(11)}, dp(2), t, c); g.circle(cx, cy, dp(2.6f), c);
                break;
            case Key::Person: {
                const auto d = [&](float x, float y) { g.circle(cx + dp(x), cy + dp(y), dp(1.9f), c); };
                const auto l = [&](float x0, float y0, float x1, float y1) { g.line(cx + dp(x0), cy + dp(y0), cx + dp(x1), cy + dp(y1), dp(1.4f), c); };
                g.circle(cx, cy - dp(7.5f), dp(2.8f), c); l(0, -5, 0, 1); l(0, -3, -5, 0); l(0, -3, 5, 0); l(0, 1, -3.5f, 8.5f); l(0, 1, 3.5f, 8.5f);
                d(-5, 0); d(5, 0); d(0, 1); d(-3.5f, 8.5f); d(3.5f, 8.5f);
                break;
            }
            default: break;
        }
    }

private:
    static constexpr float kKeyW = 38.f, kRow = 30.f, kMostGrip = 3.f;
    float dp(float v) const { return v * d_; }
    const std::vector<Key>& keys() const {
        static const std::vector<Key> first{Key::New, Key::Person}, build{Key::New, Key::Joints, Key::Own}, whole{Key::New, Key::Joints, Key::Own, Key::Tie}, pose{Key::IK, Key::FK, Key::Stretch, Key::Pin, Key::Flip, Key::Copy, Key::Paste, Key::Swap, Key::Mirror, Key::Rest, Key::Mesh};
        return !build_ ? pose : bare_ ? first : puppet_ ? whole : build;
    }
    Box bar() const {
        const float w = static_cast<float>(keys().size()) * dp(kKeyW) + dp(5), h = dp(40);
        return Box{std::round((w_ - w) * 0.5f), below_ ? top_ + dp(4) : h_ - bottom_ - dp(4) - h, w, h};
    }
    Box card() const {
        const Box b = bar();
        const float w = std::min(w_ - dp(8), dp(tie_ ? 312 : 300)), h = tie_ ? dp(40) : dp(8 + kRow * 4);
        return Box{std::round((w_ - w) * 0.5f), below_ ? b.y + b.h + dp(6) : b.y - dp(6) - h, w, h};
    }
    float left() const { return card().x + dp(88); }
    float right() const { return card().x + card().w - dp(92); }
    float knob(float angle) const { return left() + (right() - left()) * (angle + 3.1415927f) / 6.2831853f; }

    Key hit(float x, float y) const {
        if (!shown_) return Key::None;
        if (own_ && card().has(x, y)) {
            for (const Key k : {Key::Grip, Key::Spring, Key::Limits, Key::Elastic}) if (boxOf(k).has(x, y)) return k;
            return Key::Card;
        }
        if (tie_ && card().has(x, y)) {
            for (const Key k : {Key::Below, Key::Name, Key::Above, Key::Auto, Key::Loose}) if (boxOf(k).has(x, y)) return k;
            return Key::Card;
        }
        if (!bar().has(x, y)) return Key::None;
        for (const Key k : keys()) if (boxOf(k).has(x, y)) return k;
        return Key::Card;
    }
    void slide(app::Session& S, float x) {
        const float u = std::max(0.f, std::min(1.f, (x - left()) / std::max(1.f, right() - left())));
        if (key_ == Key::Grip) S.previewBone([&](bones::Bone& b) { b.grip = std::round(u * kMostGrip * 20.f) / 20.f; });
        if (key_ == Key::Spring) S.previewBone([&](bones::Bone& b) { b.spring = std::round(u * 20.f) / 20.f; });
        if (key_ == Key::Limits) S.previewBone([&](bones::Bone& b) {
            const float a = std::round((u * 360.f - 180.f) / 5.f) * 5.f * 0.0174532925f;
            b.limited = true;
            if (high_) b.high = std::max(std::max(0.f, b.low), std::min(3.1415f, a)); else b.low = std::min(std::min(0.f, b.high), std::max(-3.1415f, a));  // o repouso cabe sempre
        });
    }
    bool able(const app::Session& S, Key k) const {
        if (k == Key::Pin || k == Key::Own) return S.bone() >= 0;
        if (k == Key::Flip) return S.canFlip();
        if (k == Key::Paste) return S.canPastePose();
        return true;
    }
    bool lit(const app::Session& S, Key k) const {
        using R = app::Session::Rigging;
        switch (k) {
            case Key::IK: return S.rigging == R::IK;
            case Key::FK: return S.rigging == R::FK;
            case Key::Stretch: return S.rigging == R::Stretch;
            case Key::Pin: return S.pinnedHere();
            case Key::New: return !S.jointing && !S.tying;
            case Key::Joints: return S.jointing && !S.tying;
            case Key::Tie: return S.tying;
            case Key::Own: return own_;
            default: return false;
        }
    }
    void press(app::Session& S, Key k, int64_t) {
        using R = app::Session::Rigging;
        if ((k == Key::Pin || k == Key::Flip || k == Key::Own) && !able(S, k)) { word_ = tr("Toca primeiro num osso"); return; }
        switch (k) {
            case Key::IK: S.rigging = R::IK; break;
            case Key::FK: S.rigging = R::FK; break;
            case Key::Stretch: S.rigging = R::Stretch; break;
            case Key::Pin: S.togglePin(); break;
            case Key::Flip: S.flipBend(); break;
            case Key::Copy: if (S.copyPose()) word_ = tr("Pose copiada"); break;
            case Key::Paste: S.pastePose(); break;
            case Key::Swap: S.swapPose(false); break;
            case Key::Mirror: S.swapPose(true); break;
            case Key::Rest: S.restPose(); break;
            case Key::Mesh: mesh_ = true; break;
            case Key::New: S.jointing = S.tying = false; break;
            case Key::Joints: S.jointing = true; S.tying = false; break;
            case Key::Tie: S.tying = !S.tying; if (S.tying) word_ = tr("Toca nos ossos que mexem esta camada"); break;
            case Key::Person: if (S.addPerson()) word_ = tr("Arrasta as juntas para o sítio certo"); break;
            case Key::Below: S.stepPart(-1); break;
            case Key::Above: S.stepPart(1); break;
            case Key::Auto: word_ = S.autoTie() ? tr("Cada camada ficou com os ossos que tem em cima") : tr("Desenha cada parte do corpo na sua camada"); break;
            case Key::Loose: S.toggleLoose(); break;
            case Key::Own: own_ = !own_; break;
            default: break;
        }
    }
    const float& d_;
    const font::Font& font_;
    float w_ = 0.f, h_ = 0.f, top_ = 0.f, bottom_ = 0.f, x0_ = 0.f, y0_ = 0.f;
    bool below_ = false, shown_ = false, build_ = false, own_ = false, bare_ = false, puppet_ = false, tie_ = false, mesh_ = false, told_ = false, roamed_ = false, high_ = false;
    int ptr_ = -1;
    Key key_ = Key::None;
    int64_t t0_ = 0;
    std::string word_;  // o que há para dizer
};

}  // namespace studio::ui::rigs
