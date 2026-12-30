// A barra do movimento: toma o lugar da linha do tempo enquanto se marcam keyframes de uma camada ou da câmara. Em cima os botões, em
// baixo o tempo: o dedo na régua muda de frame (também para lá do fim, e a animação cresce); por baixo da régua estão os keyframes, que
// se arrastam. Na folha mexe-se com o dedo (studio_app.hpp, "movimento por keyframes"), e cada mudança marca-se sozinha.
#pragma once
#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "studio_lang.hpp"
#include "studio_app.hpp"
#include "studio_glyphs.hpp"
#include "studio_thumbs.hpp"

namespace studio::ui::moves {

enum class Act : int { None = -1, Undo, Redo, Prev, Key, Next, Play, Curve, Fade, Reset, Done, kCount, Ruler, Keys, Ease, Slider, Card };
constexpr int kActs = static_cast<int>(Act::kCount);

class Bar {
public:
    Bar(const float& density, const font::Font& letters) : d_(density), font_(letters) {}
    enum class Open : int { None, Curve, Fade };
    using Face = std::function<const thumbs::Thumb&(int64_t)>;
    static constexpr float kTall = 84.f;

    /** Onde cabe; chama-se antes de tudo o resto, quando o ecrã muda. */
    void layout(float w, float h, float top, float bottom, bool below) {
        const float wide = std::min(w - dp(16), dp(660));
        bar_ = Box{std::round((w - wide) * 0.5f), below ? h - bottom - dp(4 + kTall) : top + dp(4), wide, dp(kTall)};
        below_ = below;
        w_ = w;
    }
    /** Abriu-se agora: vê-se a animação toda e um bocado para lá dela. */
    void begin(const app::Session& S) {
        release();
        open_ = Open::None;
        scroll_ = 0.f;
        cell_ = std::max(6.f, std::min(24.f, strip().w / d_ / std::max(30.f, static_cast<float>(S.length()) * 1.25f)));
        follow(S);
    }
    bool holding() const { return ptr_ >= 0; }
    Open open() const { return open_; }
    void shut() { open_ = Open::None; }
    float cell() const { return cell_ * d_; }

    /** Um botão, uma curva ([i]) ou a régua. */
    /** Está-se a escolher o ritmo? */
    bool easing() const { return open_ == Open::Curve; }
    Box boxOf(Act a, int i = 0) const {
        const int n = static_cast<int>(a);
        if (n >= 0 && n < kActs) {
            const float gap = dp(3), room = bar_.w - dp(8), full = dp(38);
            const bool tight = room < dp(92 + 3) + kActs * (full + gap);
            const float w = tight ? room / kActs - gap : full, y = bar_.y + dp(4), step = w + gap, right = bar_.x + bar_.w - dp(4);
            if (tight) return Box{bar_.x + dp(4) + static_cast<float>(n) * step, y, w, dp(32)};
            if (n < 2) return Box{bar_.x + dp(4 + 92) + gap + static_cast<float>(n) * step, y, w, dp(32)};
            if (n >= static_cast<int>(Act::Curve)) return Box{right - static_cast<float>(kActs - n) * step + gap, y, w, dp(32)};
            // o meio fica ao centro do espaço que sobra entre os outros dois grupos
            const float a0 = bar_.x + dp(4 + 92) + gap + 2 * step, b0 = right - 4 * step;
            return Box{std::round((a0 + b0 - 4 * step + gap) * 0.5f) + static_cast<float>(n - 2) * step, y, w, dp(32)};
        }
        const Box s = strip(), c = card();
        if (a == Act::Ruler) return Box{s.x, s.y, s.w, dp(kRuler)};
        if (a == Act::Keys) return Box{s.x, s.y + dp(kRuler), s.w, s.h - dp(kRuler)};
        if (a == Act::Ease && open_ == Open::Curve) return Box{c.x + static_cast<float>(i) * c.w / motion::kEases, c.y, c.w / motion::kEases, c.h};
        if (a == Act::Slider && open_ == Open::Fade) return Box{c.x + dp(8), c.y, c.w - dp(8 + 48), c.h};
        return {};
    }
    /** O meio do frame [f] na fita. */
    float middle(int f) const { return strip().x + (static_cast<float>(f) + 0.5f) * cell() - scroll_; }

    /** true = o toque é da barra. */
    bool touch(app::Session& S, int action, int id, float x, float y, int64_t t) {
        if (action == app::Down) {
            if (ptr_ >= 0) {  // segundo dedo na fita: estica ou comprime o tempo
                if (two_ >= 0 || !onStrip() || !strip().has(x, y)) return bar_.has(x, y);
                if (act_ == Act::Keys) S.endMotion(false);
                two_ = id; x2_ = x; span_ = std::max(dp(24), std::fabs(x - x_)); was_ = cell_;
                mid_ = ((x + x_) * 0.5f - strip().x + scroll_) / cell();
                return true;
            }
            const std::pair<Act, int> h = hit(x, y);
            if (open_ != Open::None && h.first != Act::Ease && h.first != Act::Slider && h.first != Act::Card) {  // tocar fora fecha, sem mexer em nada
                const bool same = h.first == (open_ == Open::Curve ? Act::Curve : Act::Fade);
                open_ = Open::None;
                if (same || h.first == Act::None) { take(id, Act::Card, x, y, t); return true; }
            }
            if (h.first == Act::None) return false;
            take(id, h.first, x, y, t);
            index_ = h.second;
            if (S.playing() && act_ != Act::Play && act_ != Act::Done && !(act_ == Act::Fade && S.shoot() == app::Session::Shoot::Rolling)) act_ = Act::Card;
            if (act_ == Act::Ruler) S.setFrame(frameAt(x));
            if (act_ == Act::Slider) slide(S, x);
            return true;
        }
        if (id != ptr_ && id != two_) return false;
        if (action == app::Cancel) { S.endMotion(false); release(); return true; }
        if (two_ >= 0) {
            if (action == app::Up) { release(); return true; }
            (id == two_ ? x2_ : x_) = x;
            cell_ = std::max(3.f, std::min(48.f, was_ * std::max(dp(24), std::fabs(x2_ - x_)) / span_));
            scroll_ = std::max(0.f, mid_ * cell() - ((x_ + x2_) * 0.5f - strip().x));
            return true;
        }
        if (!roamed_ && std::hypot(x - x0_, y - y0_) > dp(8)) roamed_ = true;
        x_ = x;
        if (action == app::Move) { move(S); return true; }
        const Act a = act_;
        const bool tap = !roamed_ && !told_, inside = hit(x, y).first == a;
        const int i = index_;
        S.endMotion(true);
        release();
        if (a == Act::Keys && tap && i >= 0) { const motion::Motion m = S.motionNow(); if (static_cast<size_t>(i) < m.keys.size()) S.setFrame(m.keys[static_cast<size_t>(i)].at); }
        else if (a == Act::Keys && tap) S.setFrame(frameAt(x));
        else if (tap && inside) press(S, a, i, t);
        return true;
    }

    /** true = há algo novo a desenhar. [say]: o nome do que se está a segurar. */
    bool tick(app::Session& S, int64_t t, float dt, std::string* say) {
        follow(S);
        if (hint_) { hint_ = false; *say = tr("Arrasta para mover, dois dedos para aproximar"); return true; }
        if (ptr_ < 0) return false;
        const int a = static_cast<int>(act_);
        if (!roamed_ && !told_ && t - t0_ >= 420 && a >= 0 && a < kActs) {
            static constexpr const char* kNames[kActs] = {"Desfazer", "Refazer", "Keyframe anterior", "Marcar ou tirar o keyframe", "Keyframe seguinte", "Reproduzir", "Ritmo", "Transparência", "Tirar os keyframes todos", "Pronto"};
            told_ = true;
            *say = act_ == Act::Fade && S.moving() == app::Session::Moving::Camera ? tr("Câmara em tempo real") : act_ == Act::Fade && S.moving() == app::Session::Moving::Bones ? tr("Pôr ou tirar ossos") : act_ == Act::Fade && S.moving() == app::Session::Moving::Net ? tr("Fazer ou mudar a malha") : act_ == Act::Reset && S.knitting() ? tr("Tirar a malha") : act_ == Act::Reset && S.building() ? tr("Tirar este osso") : tr(kNames[a]);
            return true;
        }
        if (two_ < 0 && roamed_ && onStrip()) {  // junto à beira a fita anda
            const Box s = strip();
            const float edge = dp(26), l = s.x + edge - x_, r = x_ - (s.x + s.w - edge), push = l > 0 ? -l : r > 0 ? r : 0.f;
            const float to = std::max(0.f, scroll_ + std::max(-1.5f, std::min(1.5f, push / edge)) * dp(0.35f) * dt);
            if (to == scroll_) return false;
            scroll_ = to;
            move(S);
            return true;
        }
        return false;
    }

    void draw(Painter& g, app::Session& S, const std::function<void(Painter&, const Box&, float)>& back, const Face& face) const {
        back(g, bar_, dp(14));
        const motion::Motion m = S.motionNow();
        const bool idle = !S.playing(), camera = S.moving() == app::Session::Moving::Camera, bones = S.moving() == app::Session::Moving::Bones, build = S.building() || S.knitting(), mesh = S.moving() == app::Session::Moving::Net, here = m.find(S.frame()) >= 0;
        if (boxOf(Act::Undo).x > bar_.x + dp(40)) {
            const Box n{bar_.x + dp(4), bar_.y + dp(4), dp(92), dp(32)};
            const std::string name = camera ? tr("Câmara do desenho") : bones ? tr("Ossos") : S.moving() == app::Session::Moving::Net ? tr("Malha") : S.document().layers[static_cast<size_t>(S.layer())].name;
            const float ts = std::min(dp(12), dp(12) * (camera ? (n.w - dp(12)) / std::max(1.f, font_.width(name, dp(12))) : 1.f));
            g.clip(n);
            g.text(font_, name, n.x + dp(8), n.y + n.h * 0.5f + ts * 0.36f, ts, theme::kStrong);
            g.unclip();
        }
        for (int i = 0; i < kActs; ++i) {
            const Act a = static_cast<Act>(i);
            const Box b = boxOf(a);
            const bool live = a == Act::Fade && camera, ready = S.shoot() != app::Session::Shoot::Off;  // a câmara não fica transparente: ali grava-se em tempo real
            const bool can = a == Act::Fade && mesh ? idle : mesh && build && a == Act::Reset ? S.meshed() : build && (a == Act::Key || a == Act::Curve) ? false : bones && a == Act::Fade ? idle && !S.rig().empty() : build && a == Act::Reset ? S.bone() >= 0 : a == Act::Play || a == Act::Done || (live && ready) ? true : !idle ? false : a == Act::Undo ? S.canUndo() : a == Act::Redo ? S.canRedo() : a == Act::Prev ? beside(m, S.frame(), -1) :
                             a == Act::Next ? beside(m, S.frame(), 1) : a == Act::Curve ? S.easeNow() >= 0 : a == Act::Reset ? !m.empty() : true;
            const bool on = (a == Act::Key && here && !build) || (a == Act::Fade && (bones || mesh) && build) || (a == Act::Play && !idle) || a == Act::Done || (a == Act::Curve && open_ == Open::Curve) || (a == Act::Fade && open_ == Open::Fade) || (live && ready);
            g.rrect(b, dp(theme::kKey), on && can ? theme::kAccent : theme::kTint);
            if (ptr_ >= 0 && act_ == a && !roamed_) g.rrect(b, dp(theme::kKey), theme::kPress);
            const uint32_t c = !can ? theme::kDim : on ? theme::kDark : theme::kInk;
            const float s = dp(16), cx = b.x + b.w * 0.5f, cy = b.y + b.h * 0.5f;
            if (live) {  // o botão de gravar: uma bola, que a gravar é um quadrado de parar
                const uint32_t red = can ? 0xFFE5483Du : theme::kDim;
                g.border(Box{cx - dp(9), cy - dp(9), dp(18), dp(18)}, dp(9), dp(1.6f), c);
                if (S.shoot() == app::Session::Shoot::Rolling) g.rrect(Box{cx - dp(4), cy - dp(4), dp(8), dp(8)}, dp(1.5f), red);
                else g.circle(cx, cy, dp(5.5f), red);
                continue;
            }
            if (a == Act::Fade && mesh) {  // três pontos ligados
                const float px[] = {cx - dp(7), cx + dp(1), cx + dp(7)}, py[] = {cy + dp(5), cy - dp(7), cy + dp(4)};
                for (int k = 0; k < 3; ++k) { g.line(px[k], py[k], px[(k + 1) % 3], py[(k + 1) % 3], dp(1.6f), c); g.circle(px[k], py[k], dp(2.6f), c); }
                continue;
            }
            if (a == Act::Fade && bones) {  // pôr ossos: um osso
                const float ax = cx - dp(6), ay = cy + dp(6), bx = cx + dp(6), by = cy - dp(6);
                g.line(ax, ay, bx, by, dp(2.6f), c);
                for (const float k : {-1.f, 1.f}) { g.circle(ax + k * dp(1.7f), ay + k * dp(1.7f), dp(2.6f), c); g.circle(bx + k * dp(1.7f), by + k * dp(1.7f), dp(2.6f), c); }
                continue;
            }
            switch (a) {
                case Act::Undo: glyph(g, Tool::Undo, b, s, d_, c); break;
                case Act::Redo: glyph(g, Tool::Redo, b, s, d_, c); break;
                case Act::Play: glyph(g, Tool::Play, b, s, d_, c, !idle); break;
                case Act::Reset: sign(g, Sign::Trash, b, s, c); break;
                case Act::Done: sign(g, Sign::Check, b, dp(18), c); break;
                case Act::Curve: curve(g, std::max(0, S.easeNow()), b, dp(17), c); break;
                case Act::Fade:  // metade cheia, metade a desaparecer
                    g.border(Box{cx - dp(8), cy - dp(8), dp(16), dp(16)}, dp(8), dp(1.6f), c);
                    for (int k = 0; k < 4; ++k) { const float o = dp(1.f + 2.f * static_cast<float>(k)), hh = std::sqrt(std::max(0.f, dp(7) * dp(7) - o * o)); g.line(cx + o, cy - hh, cx + o, cy + hh, dp(1), c); }
                    break;
                case Act::Key:
                    diamond(g, cx, cy, dp(8.5f), c);
                    if (!here) { diamond(g, cx, cy, dp(6.6f), theme::kTint); g.line(cx - dp(3), cy, cx + dp(3), cy, dp(1.5f), c); g.line(cx, cy - dp(3), cx, cy + dp(3), dp(1.5f), c); }
                    break;
                case Act::Prev: case Act::Next: {
                    const float way = a == Act::Prev ? -1.f : 1.f, tip = cx + way * dp(8);
                    diamond(g, cx - way * dp(4), cy, dp(4.5f), c);
                    g.line(tip - way * dp(4), cy - dp(4.5f), tip, cy, dp(1.8f), c);
                    g.line(tip - way * dp(4), cy + dp(4.5f), tip, cy, dp(1.8f), c);
                    break;
                }
                default: break;
            }
        }
        time(g, S, m, face);
        if (open_ == Open::Curve) {
            for (int i = 0; i < motion::kEases; ++i) {  // botões soltos, como os das ações dos frames
                const Box z = boxOf(Act::Ease, i), b{z.x + dp(2), z.y, z.w - dp(4), z.h};
                const bool on = i == S.easeNow();
                back(g, b, dp(theme::kKey));
                if (on) g.rrect(b, dp(theme::kKey), theme::kAccent);
                if (ptr_ >= 0 && act_ == Act::Ease && index_ == i) g.rrect(b, dp(theme::kKey), theme::kPress);
                const uint32_t c = on ? theme::kDark : theme::kInk;
                curve(g, i, Box{b.x, b.y + dp(4), b.w, dp(22)}, dp(19), c);
                g.text(font_, tr(motion::kEaseNames[i]), b.x + (b.w - font_.width(tr(motion::kEaseNames[i]), dp(9.5f))) * 0.5f, b.y + dp(37), dp(9.5f), c);
            }
        } else if (open_ == Open::Fade) {
            const Box c = card(), z = boxOf(Act::Slider);
            back(g, c, dp(theme::kPanel));
            const float a = S.poseNow().alpha, x0 = z.x + dp(12), x1 = z.x + z.w - dp(12), cy = z.y + z.h * 0.5f, at = x0 + (x1 - x0) * a, ts = dp(12);
            g.line(x0, cy, x1, cy, dp(4), theme::kOutline);
            g.line(x0, cy, at, cy, dp(4), theme::kBlue);
            g.circle(at, cy, dp(9), theme::kInk);
            const std::string n = std::to_string(static_cast<int>(std::lround(a * 100.f))) + "%";
            g.text(font_, n, c.x + c.w - dp(12) - font_.width(n, ts), cy + ts * 0.36f, ts, theme::kInk);
        }
    }

private:
    static constexpr float kRuler = 15.f;
    float dp(float v) const { return v * d_; }
    Box strip() const { return Box{bar_.x + dp(5), bar_.y + dp(39), bar_.w - dp(10), dp(41)}; }
    /** O que se abriu, ao centro, encostado à barra. */
    Box card() const {
        if (open_ == Open::None) return {};
        const float w = std::min(w_ - dp(8), open_ == Open::Curve ? dp(56 * motion::kEases) : dp(250)), h = open_ == Open::Curve ? dp(45) : dp(40);
        return Box{std::round((w_ - w) * 0.5f), below_ ? bar_.y - h - dp(8) : bar_.y + bar_.h + dp(8), w, h};
    }
    bool onStrip() const { return act_ == Act::Ruler || act_ == Act::Keys; }
    int frameAt(float x) const { return std::max(0, static_cast<int>(std::floor((x - strip().x + scroll_) / cell()))); }
    static bool beside(const motion::Motion& m, int frame, int way) { return std::any_of(m.keys.begin(), m.keys.end(), [&](const motion::Key& k) { return k.at >= 0 && (way > 0 ? k.at > frame : k.at < frame); }); }

    std::pair<Act, int> hit(float x, float y) const {
        if (card().has(x, y)) {
            if (open_ == Open::Fade) return {Act::Slider, 0};
            for (int i = 0; i < motion::kEases; ++i) if (boxOf(Act::Ease, i).has(x, y)) return {Act::Ease, i};
            return {Act::Card, 0};
        }
        if (!bar_.has(x, y)) return {Act::None, 0};
        for (int i = 0; i < kActs; ++i) if (boxOf(static_cast<Act>(i)).has(x, y)) return {static_cast<Act>(i), 0};
        if (y >= strip().y - dp(2)) return {y < strip().y + dp(kRuler) ? Act::Ruler : Act::Keys, -1};
        return {Act::Card, 0};
    }
    void take(int id, Act a, float x, float y, int64_t t) { ptr_ = id; act_ = a; index_ = -1; x_ = x0_ = x; y0_ = y; t0_ = t; roamed_ = told_ = found_ = false; }
    void release() { ptr_ = two_ = -1; act_ = Act::None; index_ = -1; roamed_ = told_ = false; }

    void move(app::Session& S) {
        if (act_ == Act::Slider) { slide(S, x_); return; }
        if (act_ == Act::Ruler) { S.setFrame(frameAt(x_)); return; }
        if (act_ != Act::Keys) return;
        if (!found_) {  // o keyframe debaixo do dedo, com folga; onde não há nenhum, é como na régua
            found_ = true;
            const motion::Motion m = S.motionNow();
            float near = dp(16);
            for (size_t i = 0; i < m.keys.size(); ++i) if (const float d = std::fabs(middle(m.keys[i].at) - x0_); m.keys[i].at >= 0 && d < near) { near = d; index_ = static_cast<int>(i); }
        }
        if (index_ < 0) { if (roamed_) S.setFrame(frameAt(x_)); }
        else if (roamed_) S.previewSlide(index_, frameAt(x_));
    }
    void slide(app::Session& S, float x) {
        const Box z = boxOf(Act::Slider);
        const float u = (x - z.x - dp(12)) / std::max(1.f, z.w - dp(24));
        S.previewFade(std::round(std::max(0.f, std::min(1.f, u)) * 100.f) / 100.f);
    }
    void press(app::Session& S, Act a, int i, int64_t t) {
        switch (a) {
            case Act::Undo: S.undo(); break;
            case Act::Redo: S.redo(); break;
            case Act::Prev: S.jumpKey(-1); break;
            case Act::Next: S.jumpKey(1); break;
            case Act::Key: if (!S.building() && !S.knitting()) S.toggleKey(); break;
            case Act::Play: open_ = Open::None; S.play(!S.playing(), t); break;
            case Act::Curve: if (S.easeNow() >= 0 && !S.building() && !S.knitting()) open_ = Open::Curve; break;
            case Act::Ease: S.setEase(i); open_ = Open::None; break;
            case Act::Fade:
                if (S.moving() == app::Session::Moving::Layer) { open_ = Open::Fade; break; }
                if (S.moving() == app::Session::Moving::Bones) { S.build(!S.building()); break; }
                if (S.moving() == app::Session::Moving::Net) { S.knit(!S.knitting()); break; }
                if (S.moving() != app::Session::Moving::Camera) break;
                S.aim(S.shoot() == app::Session::Shoot::Off);
                hint_ = S.shoot() == app::Session::Shoot::Ready;
                break;
            case Act::Reset: if (S.building()) S.removeBone(); else if (S.knitting()) S.dropMesh(); else S.resetMotion(); break;
            case Act::Done: open_ = Open::None; if (S.playing()) S.play(false, t); S.endMoving(); break;
            default: break;
        }
    }
    /** O frame atual fica à vista; não se mexe na fita com o dedo nela. */
    void follow(const app::Session& S) {
        if (ptr_ >= 0 && onStrip()) return;
        const float w = strip().w, left = static_cast<float>(S.frame()) * cell(), right = left + cell();
        if (S.playing() ? left < scroll_ || right > scroll_ + w : left < scroll_) scroll_ = S.playing() ? left : std::max(0.f, left - w * 0.3f);
        else if (right > scroll_ + w) scroll_ = right - w * 0.7f;
        scroll_ = std::max(0.f, scroll_);
    }

public:  // também os usa o modo Studio
    static void diamond(Painter& g, float x, float y, float r, uint32_t c) { g.polys({4.f, x, y - r, x + r, y, x, y + r, x - r, y}, c); }
    /** O ritmo [ease] em desenho: o tempo para a direita, o caminho para cima. É a própria conta que o desenha. */
    static void curve(Painter& g, int ease, const Box& b, float s, uint32_t c) {
        motion::Motion m;
        m.keys.resize(2);
        m.keys[0].ease = ease;
        m.keys[1].at = 100; m.keys[1].pose.dx = 1.f;
        const float x = b.x + (b.w - s) * 0.5f, y = b.y + (b.h + s) * 0.5f, up = ease == motion::Overshoot ? 0.82f : 1.f, w = std::max(1.f, s * 0.11f);
        float px = x, py = y;
        for (int i = 1; i <= 20; ++i) {
            const float u = static_cast<float>(i) / 20.f, nx = x + s * u, ny = y - s * up * motion::at(m, 100.f * u).dx;
            if (ease == motion::Cut && i == 20) { g.line(px, py, nx, py, w, c); px = nx; }
            g.line(px, py, nx, ny, w, c);
            px = nx; py = ny;
        }
        g.circle(x, y, s * 0.12f, c);
        g.circle(px, py, s * 0.12f, c);
    }

private:
    /** O desenho que o frame [f] mostra: o da camada, ou o de cima para a câmara. Para lá do fim, o último: é o que lá fica se a animação crescer. */
    static int64_t faceOf(const app::Session& S, int f) {
        const pdoc::Doc& doc = S.document();
        const auto of = [&](const pdoc::Layer& l, bool last) {
            int64_t id = doc.drawingAt(l, f);
            if (id < 0 && last && f >= S.length() && !l.frames.empty()) id = l.frames.back();
            const auto d = doc.drawings.find(id);
            return id >= 0 && d != doc.drawings.end() && !d->second.strokes.empty() ? id : -1;
        };
        if (S.moving() != app::Session::Moving::Camera) return of(doc.layers[static_cast<size_t>(S.layer())], true);
        for (const bool last : {false, true}) for (size_t i = doc.layers.size(); i-- > 0;) if (doc.layers[i].visible) if (const int64_t id = of(doc.layers[i], last); id >= 0) return id;
        return -1;
    }
    void time(Painter& g, const app::Session& S, const motion::Motion& m, const Face& face) const {
        const Box s = strip();
        const float ruler = dp(kRuler), c = cell(), low = s.y + ruler, tall = s.h - ruler, ts = dp(8.5f);
        g.rrect(s, dp(theme::kKey), theme::kTint);
        g.clip(s);
        const int first = std::max(0, frameAt(s.x)), last = frameAt(s.x + s.w);
        // as miniaturas, seguidas, da primeira à última: uma por frame, ou de tantos em tantos quando não cabem
        const int each = std::max(1, static_cast<int>(std::ceil(tall * static_cast<float>(S.field().fw) / static_cast<float>(std::max(1, S.field().fh)) / c - 0.01f)));
        for (int f = first / each * each; f <= last; f += each) {
            const Box b{s.x + static_cast<float>(f) * c - scroll_, low, static_cast<float>(each) * c, tall};
            g.rect(b, theme::kWhite);
            if (const int64_t id = faceOf(S, f); id >= 0) if (const thumbs::Thumb& t = face(id); !t.empty) g.thumbnail(t.px, t.w, t.h, b, 0.f);
            g.rect(Box{b.x + b.w - dp(0.5f), b.y, dp(0.5f), b.h}, theme::kCell);
        }
        if (const float end = s.x + static_cast<float>(S.length()) * c - scroll_; end < s.x + s.w) g.rect(Box{std::max(s.x, end), low, s.x + s.w - std::max(s.x, end), tall}, (theme::kTrack & 0xFFFFFFu) | 0x99000000u);  // ainda não há animação aqui
        static constexpr int kSteps[] = {1, 2, 5, 10, 20, 50, 100, 200};
        int every = 200;
        for (const int k : kSteps) if (static_cast<float>(k) * c >= dp(24)) { every = k; break; }
        for (int f = first; f <= last; ++f) {
            const bool named = (f + 1) % every == 0 || f == 0;
            const float x = middle(f);
            if (named) { const std::string n = std::to_string(f + 1); g.text(font_, n, x - font_.width(n, ts) * 0.5f, s.y + dp(10.5f), ts, f < S.length() ? theme::kStrong : theme::kSoft); }
            else if (c >= dp(5) || (f + 1) % std::max(1, every / 5) == 0) g.rrect(Box{x - dp(0.5f), s.y + dp(8), dp(1), dp(3)}, 0.f, theme::kSoft);
        }
        const float x = middle(S.frame());  // a agulha, com uma cabeça para o dedo
        g.rect(Box{x - dp(1), s.y + dp(2), dp(2), s.h - dp(2)}, theme::kBlue);
        g.rrect(Box{x - dp(5), s.y, dp(10), dp(5)}, dp(2.5f), theme::kBlue);
        if (S.shoot() == app::Session::Shoot::Rolling) { const float from = middle(S.shootFrom()); g.rect(Box{from, low, std::max(0.f, x - from), tall}, 0x80E5483Du); }
        const float cy = low + tall - dp(9);
        for (size_t i = 0; i + 1 < m.keys.size(); ++i) g.line(middle(m.keys[i].at), cy, middle(m.keys[i + 1].at), cy, dp(2), m.keys[i].ease == motion::Cut ? theme::kOutline : theme::kBlue);
        for (const motion::Key& k : m.keys) {
            const float at = middle(k.at);
            if (at < s.x - dp(12) || at > s.x + s.w + dp(12)) continue;
            const bool on = k.at == S.frame();
            diamond(g, at, cy, dp(on ? 8.5f : 7.f), theme::kBar);
            diamond(g, at, cy, dp(on ? 6.5f : 5.2f), on ? theme::kBlue : theme::kInk);
        }
        g.unclip();
    }

    const float& d_;
    const font::Font& font_;
    Box bar_;
    float w_ = 0.f, scroll_ = 0.f, cell_ = 16.f;  // [cell_]: a largura de um frame, em dp
    bool below_ = false;
    Open open_ = Open::None;
    int ptr_ = -1, two_ = -1, index_ = -1;
    Act act_ = Act::None;
    float x_ = 0.f, x0_ = 0.f, y0_ = 0.f, x2_ = 0.f, span_ = 1.f, was_ = 1.f, mid_ = 0.f;
    int64_t t0_ = 0;
    bool roamed_ = false, told_ = false, found_ = false, hint_ = false;
};

}  // namespace studio::ui::moves
