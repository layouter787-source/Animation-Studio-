// A câmara escura: os dois trabalhos do editor de fotos que tomam conta do ecrã. O retoque, com o dedo por cima da imagem (as contas são de
// studio_retouch.hpp), e o corte da fotografia inteira, com as beiras, o formato e o endireitar. E a lupa: ver mais de perto com dois dedos.
#pragma once
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "studio_app.hpp"
#include "studio_font.hpp"
#include "studio_gesture.hpp"
#include "studio_lang.hpp"
#include "studio_painter.hpp"
#include "studio_reel.hpp"
#include "studio_retouch.hpp"
#include "studio_signs.hpp"
#include "studio_stills.hpp"
#include "studio_trims.hpp"

namespace studio::ui::dark {

/** O filme inteiro dentro de [b], ao meio. */
inline Xform fitted(const Box& b, float w, float h) {
    Xform v;
    v.scale = std::max(1e-3f, std::min(b.w / w, b.h / h));
    v.ox = std::round(b.x + (b.w - w * v.scale) * 0.5f);
    v.oy = std::round(b.y + (b.h - h * v.scale) * 0.5f);
    return v;
}

/** Ver mais de perto: por cima da vista, no ecrã. Só os olhos se aproximam; nada da imagem muda. */
struct Loupe {
    float k = 1.f, x = 0.f, y = 0.f;
    static constexpr float kMost = 24.f;
    bool still() const { return k <= 1.001f; }
    Xform over(Xform v) const { v.ox = v.ox * k + x; v.oy = v.oy * k + y; v.scale *= k; return v; }
    /** O que estava em ([fx], [fy]) passa para ([tx], [ty]), [grow] vezes maior. */
    void pull(float grow, float fx, float fy, float tx, float ty) {
        const float n = std::max(0.6f, std::min(kMost, k * grow)), g = n / k;
        x = tx - (fx - x) * g; y = ty - (fy - y) * g; k = n;
    }
    /** Nunca fica mais pequena do que inteira, nem se perde de vista. [film]: onde estava sem lupa. */
    void settle(const Box& film, const Box& stage) {
        if (k <= 1.02f) { *this = {}; return; }
        const auto side = [&](float at, float size, float from, float room, float* off) {
            const float big = size * k;
            float now = at * k + *off;
            now = big <= room ? from + (room - big) * 0.5f : std::max(from + room - big, std::min(from, now));
            *off = now - at * k;
        };
        side(film.x, film.w, stage.x, stage.w, &x);
        side(film.y, film.h, stage.y, stage.h, &y);
    }
};

class Darkroom {
public:
    enum class Work : int { None, Retouch, Slice };
    using Back = std::function<void(Painter&, const Box&, float)>;
    Loupe loupe;

    Darkroom(const float& density, const font::Font& letters) : d_(density), font_(letters) {}
    ~Darkroom() { if (opening_.valid()) opening_.wait(); if (saving_.valid()) saving_.wait(); if (healing_.valid()) healing_.wait(); }

    bool on() const { return work_ != Work::None; }
    Work work() const { return work_; }
    void layout(float w, float h, float top, float bottom) { w_ = w; h_ = h; top_ = top; bottom_ = bottom; }
    bool holding() const { return !fingers_.empty(); }
    /** Está à espera de contas de outro fio? */
    bool waiting() const { return opening_.valid() || saving_.valid() || healing_.valid(); }

    // ---------- começar e acabar ----------
    /** Retocar a imagem do pedaço [id]. Abre-se noutro fio. */
    bool retouch(app::Session& S, film::Reel& reel, int64_t id) {
        const film::Piece* p = reel.piece(id);
        app::Session::Shot s;
        if (!p || on() || (p->kind != film::Animation && p->kind != film::Picture) || !S.shotOf(p->source, &s)) return false;
        std::vector<uint8_t> now = S.fileOf(s.blob), first = s.first >= 0 ? S.fileOf(s.first) : std::vector<uint8_t>{};
        if (now.empty()) return false;
        work_ = Work::Retouch;
        piece_ = id; shot_ = s; loupe = {}; strip_ = 0.f; aimed_ = false; ended_ = false;
        opening_ = std::async(std::launch::async, [now = std::move(now), first = std::move(first)] {
            Opened o;
            if (!photo::open(now.data(), now.size(), &o.now)) o.now = {};
            if (!first.empty()) { auto f = std::make_shared<png::Image>(); if (photo::open(first.data(), first.size(), f.get())) o.first = std::move(f); }
            return o;
        });
        return true;
    }
    /** Cortar a fotografia inteira. */
    bool slice(const app::Session& S, const film::Reel& reel) {
        if (on() || reel.length() < 1) return false;
        const field::Field f = reel.screen(S);
        W_ = static_cast<float>(f.fw); H_ = static_cast<float>(f.fh);
        cut_ = reel.film().cut;
        if (!cut_.on) cut_ = whole();
        quarter_ = static_cast<int>(std::lround(cut_.angle / kQuarter));
        lean_ = cut_.angle - static_cast<float>(quarter_) * kQuarter;
        ratio_ = 0; strip_ = 0.f; loupe = {};
        work_ = Work::Slice;
        return true;
    }
    /** O visto: fica feito. O que se retocou guarda-se noutro fio, e só aí o ecrã volta ao que era. */
    void accept(app::Session& S, film::Reel& reel) {
        if (work_ == Work::Slice) {
            film::Trimmed c = cut_;
            c.w = std::max(1.f, std::round(c.w)); c.h = std::max(1.f, std::round(c.h));
            if (std::fabs(c.angle) < 1e-4f && c.w >= W_ - 0.5f && c.h >= H_ - 0.5f) c = {};
            reel.edit(S, [&](film::Film& f) { return !(std::exchange(f.cut, c) == c); });
            close(S);
            return;
        }
        if (work_ != Work::Retouch || saving_.valid()) return;
        if (opening_.valid() || healing_.valid()) { ended_ = true; return; }  // quando acabar o que está a meio
        if (!bench_.changed()) { close(S); return; }
        saving_ = std::async(std::launch::async, [im = &bench_.image()] {
            const bool clear = [&] { for (size_t i = 3; i < im->rgba.size(); i += 4) if (im->rgba[i] != 255) return true; return false; }();
            stills::Png one;
            return one.encode(im->rgba.data(), im->w, im->h, clear);
        });
    }
    /** Fecha já, à espera do que houver a meio: a app vai para trás ou o projeto fecha-se. */
    void settle(app::Session& S, film::Reel& reel) {
        if (!on()) return;
        lift();
        if (work_ == Work::Slice) { accept(S, reel); return; }
        if (opening_.valid()) opening_.wait();
        if (healing_.valid()) healing_.wait();
        gather(S);
        accept(S, reel);
        if (saving_.valid()) { saving_.wait(); keep(S, reel); }
        if (on()) close(S);
    }
    /** Fecha sem guardar nada. */
    void drop(app::Session* S) {
        if (opening_.valid()) opening_.wait();
        if (healing_.valid()) healing_.wait();
        if (saving_.valid()) saving_.wait();
        opening_ = {}; healing_ = {}; saving_ = {};
        if (S) close(*S); else { work_ = Work::None; bench_ = {}; fingers_.clear(); }
        loupe = {};
    }
    /** Voltar: o corte larga-se; o retoque fica, e desfaz-se num toque se não era para ficar. */
    void back(app::Session& S, film::Reel& reel) { if (work_ == Work::Slice) close(S); else accept(S, reel); }
    bool canUndo() const { return work_ == Work::Retouch && !waiting() && bench_.canUndo(); }
    bool canRedo() const { return work_ == Work::Retouch && !waiting() && bench_.canRedo(); }
    void undo() { if (canUndo()) bench_.undo(); }
    void redo() { if (canRedo()) bench_.redo(); }

    // ---------- onde está cada coisa ----------
    Box panel() const { const float tall = dp(work_ == Work::Slice ? 112 : wide() ? 104 : 136); return Box{dp(4), h_ - bottom_ - dp(4) - tall, w_ - dp(8), tall}; }
    Box stage() const {
        const float y = top_ + dp(8), down = panel().y - dp(8) - (wide() ? 0.f : dp(44)), edge = wide() ? dp(132) : dp(8);
        return Box{edge, y, std::max(1.f, w_ - 2 * edge), std::max(1.f, down - y)};
    }
    /** O filme no ecrã. */
    Xform view(const film::Film& f, const field::Field& screen) const {
        if (work_ != Work::Slice) return loupe.over(fitted(stage(), f.cut.on ? f.cut.w : static_cast<float>(screen.fw), f.cut.on ? f.cut.h : static_cast<float>(screen.fh)).after(f.cut.out()));
        const float c = std::fabs(std::cos(cut_.angle)), s = std::fabs(std::sin(cut_.angle)), w = W_ * c + H_ * s, h = W_ * s + H_ * c;
        const Box b = stage().inset(dp(10));
        film::Trimmed all;
        all.on = true; all.x = W_ * 0.5f; all.y = H_ * 0.5f; all.w = w; all.h = h; all.angle = cut_.angle;
        return fitted(b, w, h).after(all.out());
    }
    Box okBox() const { const Box p = panel(); return Box{p.x + p.w - dp(46), p.y + dp(4), dp(42), dp(30)}; }
    Box sideBox(int i) const { const Box b = okBox(); return Box{b.x + dp(3), b.y + b.h + dp(2) + static_cast<float>(i) * dp(34), dp(36), dp(32)}; }
    Box toolBox(int i) const { const Box in = strip(); return Box{in.x + static_cast<float>(i) * dp(kCell) - strip_, in.y, dp(kCell), in.h}; }
    /** O botão de uma ferramenta, para quem está a aprender: a fita anda até ele se estiver fora do ecrã. */
    Box reach(int i) const {
        const Box in = strip();
        const float x = static_cast<float>(i) * dp(kCell);
        if (fingers_.empty()) strip_ = std::max(0.f, std::min(mostStrip(), std::max(x + dp(kCell) - in.w, std::min(x, strip_))));
        return toolBox(i);
    }
    /** Já se mexeu na imagem com a ferramenta que está na mão? */
    bool fresh() const { return work_ == Work::Retouch && !waiting() && dabs_ == tool_; }
    Box sliderBox(int i) const {
        const Box p = panel();
        const float w = p.w - dp(62), y = p.y + p.h - dp(40);
        if (work_ == Work::Slice) return Box{p.x + dp(6), y, w, dp(36)};
        if (!wide()) return Box{p.x + dp(6), y - dp(retouch::kInfo[tool_].strength ? (1 - i) * 34 : 17), w, dp(36)};  // ao alto, um por cima do outro
        return Box{p.x + dp(6) + static_cast<float>(i) * (w * 0.5f + dp(3)), y, w * 0.5f - dp(3), dp(36)};
    }
    int tool() const { return tool_; }
    int count() const { return work_ == Work::Slice ? trims::kCutCount : retouch::kTools; }
    const retouch::Bench& bench() const { return bench_; }
    const film::Trimmed& cut() const { return cut_; }
    bool ready() const { return work_ == Work::Slice || (bench_.isOpen() && !waiting()); }
    /** As pegas do corte, no ecrã. */
    void gripAt(int grip, float* x, float* y) const {
        const Xform v = view({}, {});
        const Xform back = cut_.out().inverse();
        float a, b;
        back.apply(grip & trims::Left ? 0.f : grip & trims::Right ? cut_.w : cut_.w * 0.5f, grip & trims::Top ? 0.f : grip & trims::Bottom ? cut_.h : cut_.h * 0.5f, &a, &b);
        v.apply(a, b, x, y);
    }

    // ---------- os dedos ----------
    void touch(app::Session& S, film::Reel& reel, int action, int id, float x, float y, int64_t t) {
        if (action == app::Cancel) { lift(); return; }
        if (action == app::Down) {
            const bool first = fingers_.empty();
            if (first) rec_ = gesture::Recognizer(config());
            rec_.down(id, x, y, t);
            fingers_[id] = {x, y, x, y, x, y};
            if (first) press(S, reel, x, y, t);
            else if (mode_ == Mode::Paint) { bench_.cancel(); mode_ = Mode::Near; }  // era para aproximar, não para pintar
            else if (mode_ == Mode::Wait) mode_ = Mode::Near;
            else if (mode_ == Mode::Grip) mode_ = Mode::Idle;
            return;
        }
        const auto f = fingers_.find(id);
        if (f == fingers_.end()) return;
        if (action == app::Move) {
            f->second.x = x; f->second.y = y;
            rec_.move(id, x, y, t);
            drag(S, reel, f->second);
            f->second.lx = x; f->second.ly = y;
            return;
        }
        const gesture::Result g = rec_.up(id, t);
        const Finger last = f->second;
        fingers_.erase(f);
        if (!fingers_.empty()) { if (mode_ == Mode::Paint) stroke(); if (mode_ != Mode::Near) mode_ = Mode::Idle; return; }
        const Mode was = std::exchange(mode_, Mode::Idle);
        if (g.action == gesture::Undo) undo();
        else if (g.action == gesture::Redo) redo();
        else if (was == Mode::Paint) stroke();
        else if (was == Mode::Wait) tap(S, reel, last.x, last.y);
        if (was == Mode::Before) showing_ = false;
        if (was == Mode::Near) calm(S, reel);
        held_ = -1;
    }
    /** true = há algo novo para se ver. */
    bool tick(app::Session& S, film::Reel& reel, int64_t t, std::string* say) {
        if (!on()) return false;
        bool redraw = gather(S);
        if (work_ == Work::Retouch && !opening_.valid() && !bench_.isOpen()) { *say = tr("Não se conseguiu abrir a imagem"); close(S); return true; }
        if (!note_.empty()) { *say = std::exchange(note_, {}); redraw = true; }
        if (saving_.valid() && done(saving_)) { keep(S, reel); if (!failed_.empty()) *say = std::exchange(failed_, {}); redraw = true; }
        else if (ended_ && !waiting()) { ended_ = false; accept(S, reel); redraw = true; }
        if (const gesture::Result g = rec_.tick(t); g.action != gesture::None && fingers_.size() > 1) { if (g.action == gesture::Undo) undo(); else redo(); redraw = true; }
        if (mode_ == Mode::Wait && fingers_.size() == 1 && t - t0_ >= kHoldMs) {
            const Finger& f = fingers_.begin()->second;
            if (held_ >= 0 && work_ == Work::Retouch) { mode_ = Mode::Idle; *say = tr(retouch::kInfo[held_].name); redraw = true; }
            else if (held_ < 0 && tool_ == retouch::Clone && stage().has(f.x, f.y) && ready()) { mode_ = Mode::Idle; aim(S, reel, f.x, f.y); redraw = true; }
        }
        return redraw;
    }
    /** O que mudou na imagem segue para a placa gráfica. Chama-se antes de pintar. */
    void show(app::Session& S) {
        if (work_ != Work::Retouch || !bench_.isOpen()) return;
        app::Session::Live& l = S.live;
        if (healing_.valid()) { l.image = nullptr; return; }  // enquanto outro fio mexe na imagem, a placa não lhe toca
        l.blob = shot_.blob;
        const png::Image* const im = showing_ ? bench_.first() : &bench_.image();
        retouch::Box b = bench_.takeDirty();
        if (l.image && l.image != im) b = {0, 0, im->w, im->h};
        l.image = im;
        l.add(b.x0, b.y0, b.x1, b.y1);
    }

    // ---------- desenhar ----------
    void draw(Painter& g, const app::Session& S, const film::Reel& reel, const Back& card) const {
        const Box p = panel();
        if (work_ == Work::Slice) edges(g); else marks(g, S, reel);
        card(g, p, dp(theme::kPanel));
        sign(g, Sign::Check, okBox(), dp(20), waiting() && work_ == Work::Retouch ? theme::kDim : theme::kInk);
        const Box in = strip();
        g.clip(in);
        for (int i = 0; i < count(); ++i) {
            const Box z = toolBox(i);
            if (z.x > in.x + in.w || z.x + z.w < in.x) continue;
            const bool on = work_ == Work::Slice ? i == ratio_ : i == tool_, down = held_ == i && !fingers_.empty() && mode_ == Mode::Wait;
            const float mid = z.x + z.w * 0.5f, ts = dp(10.5f);
            const Box b{mid - dp(19), z.y + dp(2), dp(38), dp(34)};
            const uint32_t c = on ? theme::kDark : theme::kInk;
            if (on) g.rrect(b, dp(theme::kKey), theme::kAccent);
            if (down) g.rrect(b, dp(theme::kKey), theme::kPress);
            std::string name;
            if (work_ == Work::Slice) {
                name = i ? trims::kCuts[i].name : tr(trims::kCuts[i].name);
                const float q = i ? trims::kCuts[i].ratio : 1.2f, most = dp(22), w = q > 1.f ? most : most * q, h = q > 1.f ? most / q : most, cx = mid, cy = b.y + b.h * 0.5f;
                if (i) g.border(Box{cx - w * 0.5f, cy - h * 0.5f, w, h}, dp(2), dp(1.7f), c);
                else for (const float u : {-0.5f, 0.5f}) for (const float v : {-0.5f, 0.5f}) { const float x = cx + w * u, y = cy + h * v, e = dp(6); g.line(x, y, x + (u > 0.f ? -e : e), y, dp(1.7f), c); g.line(x, y, x, y + (v > 0.f ? -e : e), dp(1.7f), c); }
            } else {
                name = tr(retouch::kInfo[i].name);
                toolSign(g, i, mid, b.y + b.h * 0.5f, c);
            }
            const float k = std::min(ts, ts * (z.w - dp(4)) / std::max(1.f, font_.width(name, ts)));
            g.text(font_, name, mid - font_.width(name, k) * 0.5f, z.y + z.h - dp(4), k, on ? theme::kStrong : theme::kInk);
        }
        g.unclip();
        if (work_ == Work::Slice) {
            const int deg = static_cast<int>(std::lround(-lean_ * 57.29578f * 10.f));
            const std::string n = std::to_string(deg / 10) + (deg % 10 ? "," + std::to_string(std::abs(deg % 10)) : std::string{}) + "°";
            slider(g, sliderBox(0), tr("Endireitar"), 0.5f - lean_ / (2.f * kLeanMost), (deg < 0 && deg > -10 ? "-" : "") + n, true, true);
            side(g, 0, 0); side(g, 1, 1);
            return;
        }
        slider(g, sliderBox(0), tr("Tamanho"), size_, std::to_string(static_cast<int>(std::lround(wideOf(size_)))), false, true);
        if (wide() || retouch::kInfo[tool_].strength) slider(g, sliderBox(1), tr("Força"), force_, std::to_string(static_cast<int>(std::lround(force_ * 100.f))) + "%", false, retouch::kInfo[tool_].strength);
        side(g, 0, 2);
        if (saving_.valid() || opening_.valid()) say(g, opening_.valid() ? tr("A abrir…") : tr("A guardar…"));
        else if (healing_.valid()) say(g, tr("A tirar a mancha…"));
    }

    /** Um retângulo cabe todo no filme? */
    bool fits(const film::Trimmed& c) const {
        const Xform b = c.out().inverse();
        for (const float u : {0.f, c.w}) for (const float v : {0.f, c.h}) { float x, y; b.apply(u, v, &x, &y); if (x < -0.05f || y < -0.05f || x > W_ + 0.05f || y > H_ + 0.05f) return false; }
        return true;
    }

private:
    struct Finger { float x, y, x0, y0, lx, ly; };
    struct Opened { png::Image now; std::shared_ptr<const png::Image> first; };
    enum class Mode : int { Idle, Wait, Paint, Near, Strip, Slide, Grip, Before };
    static constexpr float kCell = 62.f, kQuarter = 1.5707963f, kLeanMost = 0.7853982f;
    static constexpr int64_t kHoldMs = 350;

    float dp(float v) const { return v * d_; }
    bool wide() const { return w_ > h_; }
    gesture::Config config() const { gesture::Config c; c.slop = dp(8); return c; }
    template <class T> static bool done(const std::future<T>& f) { return f.wait_for(std::chrono::seconds(0)) == std::future_status::ready; }
    Box strip() const { const Box p = panel(); return Box{p.x + dp(6), p.y + dp(5), p.w - dp(62), dp(54)}; }
    float mostStrip() const { return std::max(0.f, static_cast<float>(count()) * dp(kCell) - strip().w); }
    /** O tamanho do pincel no ecrã, em dp: do cursor, com mais finura nos pequenos. */
    static float wideOf(float v) { return 6.f * std::pow(200.f / 6.f, std::max(0.f, std::min(1.f, v))); }
    film::Trimmed whole() const { film::Trimmed c; c.on = true; c.x = W_ * 0.5f; c.y = H_ * 0.5f; c.w = W_; c.h = H_; return c; }

    /** Do ecrã para os píxeis da imagem que se retoca. */
    bool onImage(const app::Session& S, const film::Reel& reel, float x, float y, float* a, float* b, float* scale = nullptr) const {
        const film::Piece* p = reel.piece(piece_);
        if (!p) return false;
        const field::Field f = reel.screen(S);
        const float cx = static_cast<float>(f.fw) * 0.5f, cy = static_cast<float>(f.fh) * 0.5f;
        const Xform home = view(reel.film(), f).after(film::placeAt(*p, 0, cx, cy));
        float u, v;
        home.invert(x, y, &u, &v);
        if (!shot_.from(u + static_cast<float>(f.fx), v + static_cast<float>(f.fy), a, b)) return false;
        if (scale) *scale = std::max(1e-4f, home.scale * shot_.place.scale * std::sqrt(std::fabs(shot_.m[0] * shot_.m[3] - shot_.m[1] * shot_.m[2])));
        return true;
    }
    /** E o contrário. */
    void onScreen(const app::Session& S, const film::Reel& reel, float a, float b, float* x, float* y) const {
        const film::Piece* p = reel.piece(piece_);
        const field::Field f = reel.screen(S);
        shot_.to(a, b, x, y);
        if (p) view(reel.film(), f).after(film::placeAt(*p, 0, static_cast<float>(f.fw) * 0.5f, static_cast<float>(f.fh) * 0.5f)).apply(*x - static_cast<float>(f.fx), *y - static_cast<float>(f.fy), x, y);
    }
    void aim(const app::Session& S, const film::Reel& reel, float x, float y) {
        float a, b;
        if (!onImage(S, reel, x, y, &a, &b)) return;
        bench_.source(a, b);
        aimed_ = true;
        note_ = tr("Agora pinta onde queres a cópia");
    }

    void press(app::Session& S, film::Reel& reel, float x, float y, int64_t t) {
        t0_ = t; held_ = -1; mode_ = Mode::Wait;
        roll_ = strip_;
        const Box in = strip();
        if (in.has(x, y)) { for (int i = 0; i < count(); ++i) if (toolBox(i).has(x, y)) held_ = i; return; }
        if (work_ == Work::Slice) {
            if (sliderBox(0).inset(-dp(4)).has(x, y)) { from_ = cut_; mode_ = Mode::Slide; which_ = 0; slide(x); return; }
            if (panel().has(x, y)) return;
            float near = dp(30);
            grip_ = -1;
            for (const int k : trims::kGrips) { float a, b; gripAt(k, &a, &b); if (const float d = std::hypot(a - x, b - y); d < near) { near = d; grip_ = k; } }
            if (grip_ < 0) grip_ = trims::Whole;
            from_ = cut_;
            mode_ = Mode::Grip;
            return;
        }
        for (int i = 0; i < 2; ++i) if (sliderBox(i).has(x, y) && (i == 0 || retouch::kInfo[tool_].strength)) { mode_ = Mode::Slide; which_ = i; slide(x); return; }
        if (sideBox(0).has(x, y) && ready() && bench_.first()) { mode_ = Mode::Before; showing_ = true; return; }
        if (panel().has(x, y) || !stage().inset(-dp(8)).has(x, y) || !ready()) return;
        if (tool_ == retouch::Clone && !aimed_) return;  // o primeiro toque diz de onde se copia
        if (tool_ == retouch::Clone) return;             // só começa quando o dedo anda: parado, escolhe outro sítio
        start(S, reel, x, y);
    }
    void start(app::Session& S, film::Reel& reel, float x, float y) {
        float a, b, k;
        if (!onImage(S, reel, x, y, &a, &b, &k)) return;
        const auto tool = static_cast<retouch::Tool>(tool_);
        retouch::Brush brush;
        brush.size = dp(wideOf(size_)) / k;
        brush.strength = force_;
        brush.hard = tool == retouch::Erase || tool == retouch::Heal || tool == retouch::Cut ? 0.8f : tool == retouch::Clone || tool == retouch::Restore ? 0.55f : 0.25f;
        if (bench_.down(tool, brush, a, b)) { mode_ = Mode::Paint; trail_ = {{a, b}}; across_ = brush.size; }
    }
    void drag(app::Session& S, film::Reel& reel, const Finger& f) {
        const float dx = f.x - f.x0, dy = f.y - f.y0;
        if (fingers_.size() >= 2) {
            if (mode_ != Mode::Near || rec_.pending() || work_ != Work::Retouch || fingers_.size() > 2) return;
            const Finger &a = fingers_.begin()->second, &b = std::next(fingers_.begin())->second;
            loupe.pull(std::hypot(b.x - a.x, b.y - a.y) / std::max(1.f, std::hypot(b.lx - a.lx, b.ly - a.ly)), (a.lx + b.lx) * 0.5f, (a.ly + b.ly) * 0.5f, (a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
            return;
        }
        switch (mode_) {
            case Mode::Wait:
                if (std::hypot(dx, dy) <= dp(8)) break;
                if (held_ >= 0 || strip().has(f.x0, f.y0)) { mode_ = Mode::Strip; drag(S, reel, f); }
                else if (work_ == Work::Retouch && tool_ == retouch::Clone && ready() && !panel().has(f.x0, f.y0)) {
                    if (!aimed_) { note_ = tr("Primeiro toca no sítio de onde queres copiar"); mode_ = Mode::Idle; break; }
                    start(S, reel, f.x0, f.y0);
                    if (mode_ == Mode::Paint) drag(S, reel, f);
                } else mode_ = Mode::Idle;
                break;
            case Mode::Strip: strip_ = std::max(0.f, std::min(mostStrip(), roll_ - dx)); break;
            case Mode::Slide: slide(f.x); break;
            case Mode::Paint: {
                float a, b;
                if (!onImage(S, reel, f.x, f.y, &a, &b)) break;
                bench_.move(a, b);
                if (tool_ == retouch::Heal && std::hypot(a - trail_.back().first, b - trail_.back().second) > across_ * 0.12f) trail_.push_back({a, b});
                break;
            }
            case Mode::Grip: grip(dx, dy); break;
            default: break;
        }
    }
    void tap(app::Session& S, film::Reel& reel, float x, float y) {
        if (okBox().inset(-dp(3)).has(x, y)) { accept(S, reel); return; }
        if (held_ >= 0 && toolBox(held_).has(x, y)) {
            if (work_ == Work::Slice) { shapeTo(held_); return; }
            if (held_ == retouch::Clone && (tool_ != held_ || aimed_)) { aimed_ = false; note_ = tr("Toca no sítio de onde queres copiar"); }
            if (held_ == retouch::Heal && tool_ != held_) note_ = tr("Pinta por cima do que queres tirar");
            if (held_ == retouch::Cut && tool_ != held_) note_ = tr("Passa pelo fundo: só sai o que tem a cor de onde começas");
            tool_ = held_;
            return;
        }
        if (work_ == Work::Slice) {
            if (sideBox(0).has(x, y)) turn();
            else if (sideBox(1).has(x, y)) { cut_ = whole(); quarter_ = 0; lean_ = 0.f; ratio_ = 0; }
            return;
        }
        if (tool_ == retouch::Clone && ready() && stage().has(x, y) && !panel().has(x, y)) {
            if (!aimed_) aim(S, reel, x, y);
            else { start(S, reel, x, y); if (mode_ == Mode::Paint) { mode_ = Mode::Idle; stroke(); } }
        }
    }
    /** O dedo levantou-se. Tirar uma mancha leva o seu tempo: faz-se noutro fio, com ela à vista. */
    void stroke() {
        if (!bench_.busy()) return;
        dabs_ = tool_;
        if (tool_ != retouch::Heal) { bench_.up(); return; }
        healing_ = std::async(std::launch::async, [b = &bench_] { return b->up(); });
    }
    void lift() {
        if (bench_.busy() && !healing_.valid()) bench_.cancel();
        if (mode_ == Mode::Grip || (mode_ == Mode::Slide && work_ == Work::Slice)) { cut_ = from_; lean_ = cut_.angle - static_cast<float>(quarter_) * kQuarter; }
        fingers_.clear(); mode_ = Mode::Idle; held_ = -1; showing_ = false;
    }
    void calm(const app::Session& S, const film::Reel& reel) {
        const field::Field f = reel.screen(S);
        const film::Trimmed& c = reel.film().cut;
        const float w = c.on ? c.w : static_cast<float>(f.fw), h = c.on ? c.h : static_cast<float>(f.fh);
        const Xform v = fitted(stage(), w, h);
        loupe.settle(Box{v.ox, v.oy, w * v.scale, h * v.scale}, stage());
    }
    void slide(float x) {
        const Box b = track(sliderBox(which_));
        float v = std::max(0.f, std::min(1.f, (x - b.x) / b.w));
        if (work_ == Work::Slice) {
            if (std::fabs(v - 0.5f) < 0.02f) v = 0.5f;  // agarra-se ao direito
            lean_ = (0.5f - v) * 2.f * kLeanMost;
            film::Trimmed c = from_;
            c.angle = static_cast<float>(quarter_) * kQuarter + lean_;
            cut_ = inside(c);
            return;
        }
        (which_ ? force_ : size_) = which_ ? std::max(0.05f, v) : v;
    }

    // ---------- o corte ----------
    /** O maior do mesmo feitio e com o mesmo meio que cabe no filme. */
    film::Trimmed inside(film::Trimmed c) const {
        c.x = std::max(0.f, std::min(W_, c.x)); c.y = std::max(0.f, std::min(H_, c.y));
        if (fits(c)) return c;
        const float w = c.w, h = c.h;
        float lo = 0.f, hi = 1.f;
        for (int i = 0; i < 24; ++i) { const float k = (lo + hi) * 0.5f; c.w = w * k; c.h = h * k; if (fits(c)) lo = k; else hi = k; }
        c.w = std::max(1.f, w * lo); c.h = std::max(1.f, h * lo);
        return c;
    }
    /** Uma beira puxada, ou todo levado, [dx] e [dy] no sentido do corte. Só vai até onde há imagem. */
    film::Trimmed pulled(const film::Trimmed& c, int grip, float dx, float dy) const {
        const float q = trims::kCuts[ratio_].ratio, least = std::max(16.f, std::min(W_, H_) * 0.04f);
        float l = 0.f, t = 0.f, r = c.w, b = c.h;
        if (grip == trims::Whole) { l += dx; r += dx; t += dy; b += dy; }
        else {
            if (grip & trims::Left) l = std::min(r - least, l + dx);
            if (grip & trims::Right) r = std::max(l + least, r + dx);
            if (grip & trims::Top) t = std::min(b - least, t + dy);
            if (grip & trims::Bottom) b = std::max(t + least, b + dy);
            if (q > 0.f) {
                const bool across = grip & (trims::Left | trims::Right), down = grip & (trims::Top | trims::Bottom);
                float w = r - l, h = b - t;
                if (across && (!down || w / q >= h)) h = w / q; else w = h * q;
                if (grip & trims::Left) l = r - w; else if (grip & trims::Right) r = l + w; else { const float m = (l + r) * 0.5f; l = m - w * 0.5f; r = m + w * 0.5f; }
                if (grip & trims::Top) t = b - h; else if (grip & trims::Bottom) b = t + h; else { const float m = (t + b) * 0.5f; t = m - h * 0.5f; b = m + h * 0.5f; }
            }
        }
        const Xform back = c.out().inverse();
        const auto at = [&](float k) {
            film::Trimmed o = c;
            const float L = l * k, T = t * k, R = c.w + (r - c.w) * k, B = c.h + (b - c.h) * k;
            back.apply((L + R) * 0.5f, (T + B) * 0.5f, &o.x, &o.y);
            o.w = R - L; o.h = B - T;
            return o;
        };
        if (fits(at(1.f))) return at(1.f);
        float lo = 0.f, hi = 1.f;
        for (int i = 0; i < 24; ++i) { const float k = (lo + hi) * 0.5f; if (fits(at(k))) lo = k; else hi = k; }
        return at(lo);
    }
    void grip(float dx, float dy) {
        const float k = 1.f / view({}, {}).scale;
        dx *= k; dy *= k;
        if (trims::kCuts[ratio_].ratio > 0.f && grip_ != trims::Whole) { cut_ = pulled(from_, grip_, dx, dy); return; }
        cut_ = pulled(pulled(from_, grip_, dx, 0.f), grip_, 0.f, dy);  // um lado de cada vez: encostado a uma beira, continua a andar ao longo dela
    }
    void shapeTo(int i) {
        ratio_ = i;
        const float q = trims::kCuts[i].ratio;
        if (q <= 0.f) return;
        film::Trimmed c = cut_;
        c.h = std::max(c.h, c.w / q); c.w = c.h * q;
        cut_ = inside(c);
    }
    /** Mais um quarto de volta: fica a mesma parte da imagem, deitada ou de pé. */
    void turn() {
        quarter_ = (quarter_ + 3) % 4;
        cut_.angle = static_cast<float>(quarter_) * kQuarter + lean_;
        std::swap(cut_.w, cut_.h);
        ratio_ = 0;
    }

    // ---------- o que chega dos outros fios ----------
    bool gather(app::Session& S) {
        bool news = false;
        if (opening_.valid() && done(opening_)) {
            Opened o = opening_.get();
            if (o.now.w > 0 && o.now.rgba.size() == static_cast<size_t>(o.now.w) * static_cast<size_t>(o.now.h) * 4) { bench_.open(std::move(o.now), std::move(o.first)); bench_.takeDirty(); }
            news = true;
            if (tool_ == retouch::Heal) note_ = tr("Pinta por cima do que queres tirar");
        }
        if (healing_.valid() && done(healing_)) { healing_.get(); trail_.clear(); news = true; }
        (void)S;
        return news;
    }
    /** O que se retocou já está guardado: a camada passa a mostrar a imagem nova, num só passo de desfazer. */
    void keep(app::Session& S, film::Reel& reel) {
        const std::vector<uint8_t> file = saving_.get();
        const film::Piece* p = reel.piece(piece_);
        if (p && !file.empty()) {
            png::Image im = bench_.image();
            const int w = im.w, h = im.h;
            if (const int64_t n = S.reshoot(p->source, shot_, file, w, h, &im); n >= 0)
                reel.edit(S, [&](film::Film& f) { film::Piece* q = film::pieceOf(f, piece_); if (q) q->source = n; return q != nullptr; });
            else failed_ = tr("Não foi possível guardar: liberta espaço no telemóvel");
        }
        close(S);
    }
    void close(app::Session& S) {
        work_ = Work::None;
        S.live = {};
        dabs_ = -1;
        bench_ = {};
        trail_.clear(); fingers_.clear(); mode_ = Mode::Idle; showing_ = ended_ = false;
        loupe = {};
    }

    // ---------- desenhar ----------
    Box track(const Box& b) const { return Box{b.x + dp(70), b.y, std::max(1.f, b.w - dp(70 + 44)), b.h}; }
    void slider(Painter& g, const Box& b, const char* name, float v, const std::string& says, bool both, bool on) const {
        const Box k = track(b);
        const float y = b.y + b.h * 0.5f, ts = dp(theme::kNote), at = k.x + k.w * std::max(0.f, std::min(1.f, v)), from = both ? k.x + k.w * 0.5f : k.x;
        const float small = std::min(ts, ts * dp(58) / std::max(1.f, font_.width(name, ts)));
        g.text(font_, name, b.x + dp(4), y + small * 0.36f, small, on ? theme::kInk : theme::kDim);
        g.rrect(Box{k.x, y - dp(2), k.w, dp(4)}, dp(2), theme::kTintOn);
        if (!on) return;
        g.rrect(Box{std::min(from, at), y - dp(2), std::fabs(at - from), dp(4)}, dp(2), theme::kBlue);
        if (both) g.rrect(Box{from - dp(1), y - dp(6), dp(2), dp(12)}, dp(1), theme::kSoft);
        g.circle(at, y, dp(8), theme::kStrong);
        g.text(font_, says, b.x + b.w - dp(4) - font_.width(says, ts), y + ts * 0.36f, ts, theme::kInk);
    }
    /** Os botões do lado: 0 rodar, 1 repor, 2 ver como era. */
    void side(Painter& g, int i, int what) const {
        const Box b = sideBox(i);
        g.rrect(b, dp(theme::kKey), what == 2 && showing_ ? theme::kAccent : theme::kTint);
        const float x = b.x + b.w * 0.5f, y = b.y + b.h * 0.5f;
        const uint32_t c = what == 2 && showing_ ? theme::kDark : theme::kInk;
        if (what == 1) { sign(g, Sign::Reset, b, dp(18), c); return; }
        if (what == 2) {  // metade antes, metade depois
            g.border(Box{x - dp(9), y - dp(7), dp(18), dp(14)}, dp(2.5f), dp(1.6f), c);
            g.rrect(Box{x - dp(9), y - dp(7), dp(9), dp(14)}, dp(2.5f), c);
            g.line(x, y - dp(10), x, y + dp(10), dp(1.6f), c);
            return;
        }
        g.border(Box{x - dp(9), y - dp(2), dp(11), dp(9)}, dp(2), dp(1.6f), c);  // uma folha e uma seta à volta dela
        for (int k = 0; k < 6; ++k) { const float a = -2.2f + 0.33f * static_cast<float>(k), e = a + 0.33f; g.line(x + dp(9) * std::cos(a), y + dp(9) * std::sin(a), x + dp(9) * std::cos(e), y + dp(9) * std::sin(e), dp(1.6f), c); }
        const float ax = x + dp(9) * std::cos(-0.22f), ay = y + dp(9) * std::sin(-0.22f);
        g.line(ax, ay + dp(1), ax - dp(4), ay - dp(2), dp(1.6f), c); g.line(ax, ay + dp(1), ax + dp(3), ay - dp(3.5f), dp(1.6f), c);
    }
    void say(Painter& g, const std::string& text) const {
        const Box s = stage();
        const float ts = dp(theme::kText), w = font_.width(text, ts) + dp(24);
        const Box b{s.x + (s.w - w) * 0.5f, s.y + s.h - dp(36), w, dp(28)};
        g.rrect(b, dp(14), 0xB3000000u);
        g.text(font_, text, b.x + dp(12), b.y + b.h * 0.5f + ts * 0.36f, ts, theme::kWhite);
    }
    void ring(Painter& g, float x, float y, float r) const {
        g.border(Box{x - r, y - r, 2 * r, 2 * r}, r, dp(2.4f), 0x59000000u);
        g.border(Box{x - r, y - r, 2 * r, 2 * r}, r, dp(1.2f), 0xF2FFFFFFu);
    }
    /** O pincel, o que se vai tirar e de onde se copia. */
    void marks(Painter& g, const app::Session& S, const film::Reel& reel) const {
        const Box s = stage();
        const float r = dp(wideOf(size_)) * 0.5f;
        if (!trail_.empty() && tool_ == retouch::Heal && (mode_ == Mode::Paint || healing_.valid())) {
            float x, y, u, v, k = 0.f, a, b;
            onScreen(S, reel, 0.f, 0.f, &x, &y); onScreen(S, reel, 1000.f, 0.f, &u, &v);
            k = std::hypot(u - x, v - y) / 1000.f;
            std::vector<float> run;
            const auto flush = [&] { if (run.size() > 1) g.polys(run, 0x80FF4D5Eu); };
            run = hull(S, reel, across_ * k * 0.5f, &a, &b);
            flush();
        }
        if (tool_ == retouch::Clone && aimed_ && bench_.sourced()) {
            float a = 0.f, b = 0.f, x, y;
            if (mode_ == Mode::Paint && !fingers_.empty()) onImage(S, reel, fingers_.begin()->second.x, fingers_.begin()->second.y, &a, &b);
            const std::pair<float, float> from = mode_ == Mode::Paint ? bench_.copying(a, b) : aimAt();
            onScreen(S, reel, from.first, from.second, &x, &y);
            for (const uint32_t c : {0x73000000u, 0xFFFFFFFFu}) { const float w = dp(c == 0xFFFFFFFFu ? 1.5f : 3.2f), e = dp(9); g.line(x - e, y, x + e, y, w, c); g.line(x, y - e, x, y + e, w, c); }
            if (mode_ == Mode::Paint) ring(g, x, y, r);
        }
        if (mode_ == Mode::Paint && !fingers_.empty()) ring(g, fingers_.begin()->second.x, fingers_.begin()->second.y, r);
        if (mode_ == Mode::Slide && which_ == 0) ring(g, s.x + s.w * 0.5f, s.y + s.h * 0.5f, r);
    }
    std::pair<float, float> aimAt() const { return bench_.aimed(); }
    /** O caminho do dedo como uma só mancha: rodas e as tiras entre elas, num único desenho, para não escurecer onde se cruzam. */
    std::vector<float> hull(const app::Session& S, const film::Reel& reel, float r, float* a, float* b) const {
        std::vector<float> v;
        const auto disc = [&](float x, float y) { v.push_back(20.f); for (int i = 0; i < 20; ++i) { const float t = 0.3141593f * static_cast<float>(i); v.push_back(x + r * std::cos(t)); v.push_back(y + r * std::sin(t)); } };
        float px = 0.f, py = 0.f;
        for (size_t i = 0; i < trail_.size(); ++i) {
            onScreen(S, reel, trail_[i].first, trail_[i].second, a, b);
            disc(*a, *b);
            if (const float n = std::hypot(*a - px, *b - py); i && n > 1e-3f) {
                const float nx = -(*b - py) / n * r, ny = (*a - px) / n * r;
                for (const float q : {4.f, px - nx, py - ny, *a - nx, *b - ny, *a + nx, *b + ny, px + nx, py + ny}) v.push_back(q);
            }
            px = *a; py = *b;
        }
        return v;
    }
    /** O corte: o que fica de fora escurece, as terças enquanto se mexe, e as pegas. */
    void edges(Painter& g) const {
        float c[4][2];
        gripAt(trims::Left | trims::Top, &c[0][0], &c[0][1]); gripAt(trims::Right | trims::Bottom, &c[2][0], &c[2][1]);
        const Box b{c[0][0], c[0][1], c[2][0] - c[0][0], c[2][1] - c[0][1]}, s = Box{0, 0, w_, panel().y};
        for (const Box& d : {Box{s.x, s.y, s.w, b.y - s.y}, Box{s.x, b.y + b.h, s.w, s.y + s.h - b.y - b.h}, Box{s.x, b.y, b.x - s.x, b.h}, Box{b.x + b.w, b.y, s.x + s.w - b.x - b.w, b.h}}) if (d.w > 0.f && d.h > 0.f) g.rect(d, 0xA6000000u);
        if (mode_ == Mode::Grip || mode_ == Mode::Slide) {
            const int n = mode_ == Mode::Slide ? 6 : 3;  // a endireitar, linhas mais juntas ajudam a ver o horizonte
            for (int i = 1; i < n; ++i) { const float k = static_cast<float>(i) / static_cast<float>(n); g.line(b.x + b.w * k, b.y, b.x + b.w * k, b.y + b.h, dp(0.8f), 0x99FFFFFFu); g.line(b.x, b.y + b.h * k, b.x + b.w, b.y + b.h * k, dp(0.8f), 0x99FFFFFFu); }
        }
        g.border(b, 0, dp(1.4f), theme::kWhite);
        const float e = dp(18), w = dp(3.4f);
        for (const int k : trims::kGrips) {
            float x, y;
            gripAt(k, &x, &y);
            const float u = k & trims::Left ? 1.f : k & trims::Right ? -1.f : 0.f, v = k & trims::Top ? 1.f : k & trims::Bottom ? -1.f : 0.f;
            if (u != 0.f && v != 0.f) { g.line(x, y, x + u * e, y, w, theme::kWhite); g.line(x, y, x, y + v * e, w, theme::kWhite); }
            else if (u != 0.f) g.line(x, y - e * 0.5f, x, y + e * 0.5f, w, theme::kWhite);
            else g.line(x - e * 0.5f, y, x + e * 0.5f, y, w, theme::kWhite);
        }
    }
    /** O sinal de cada ferramenta de retoque. */
    void toolSign(Painter& g, int tool, float x, float y, uint32_t c) const {
        const float w = dp(1.7f);
        const auto arc = [&](float cx, float cy, float r, float a, float b) { const int n = std::max(3, static_cast<int>(std::fabs(b - a) * 5.f)); for (int i = 0; i < n; ++i) { const float p = a + (b - a) * static_cast<float>(i) / static_cast<float>(n), q = a + (b - a) * static_cast<float>(i + 1) / static_cast<float>(n); g.line(cx + r * std::cos(p), cy + r * std::sin(p), cx + r * std::cos(q), cy + r * std::sin(q), w, c); } };
        const auto drop = [&](float cx, float cy, float r, bool full) {
            std::vector<float> v{0.f};
            for (int i = 0; i <= 16; ++i) { const float a = -0.6f + (3.1415927f + 1.2f) * static_cast<float>(i) / 16.f; v.push_back(cx + r * std::cos(a)); v.push_back(cy + r * 0.35f + r * std::sin(a)); }
            v.push_back(cx); v.push_back(cy - r * 1.5f);
            v[0] = static_cast<float>((v.size() - 1) / 2);
            if (full) { g.polys(v, c); return; }
            for (size_t i = 1; i + 1 < v.size(); i += 2) { const size_t n = i + 2 < v.size() ? i + 2 : 1; g.line(v[i], v[i + 1], v[n], v[n + 1], w, c); }
        };
        switch (tool) {
            case retouch::Heal:  // um penso
                g.capsule(x - dp(6), y + dp(6), x + dp(6), y - dp(6), dp(9), c);
                for (const float u : {-1.f, 1.f}) for (const float v : {-1.f, 1.f}) if (u != v) g.circle(x + u * dp(1.6f), y + v * dp(1.6f) + 0.f, dp(0.9f), theme::kPaper); else g.circle(x + u * dp(1.6f), y + v * dp(1.6f), dp(0.9f), theme::kPaper);
                break;
            case retouch::Clone:  // um carimbo
                g.circle(x, y - dp(6), dp(3.4f), c); g.rrect(Box{x - dp(1.6f), y - dp(5), dp(3.2f), dp(8)}, dp(1), c);
                g.rrect(Box{x - dp(7), y + dp(1.5f), dp(14), dp(4.5f)}, dp(1.5f), c); g.line(x - dp(7), y + dp(9), x + dp(7), y + dp(9), w, c);
                break;
            case retouch::Smooth: arc(x, y, dp(8), 0.f, 6.2831853f); arc(x, y + dp(0.5f), dp(4), 0.5f, 2.64f); g.circle(x - dp(3), y - dp(2.4f), dp(1.1f), c); g.circle(x + dp(3), y - dp(2.4f), dp(1.1f), c); break;
            case retouch::Lighten: g.circle(x, y, dp(4), c); for (int i = 0; i < 8; ++i) { const float a = 0.7853982f * static_cast<float>(i); g.line(x + dp(6.4f) * std::cos(a), y + dp(6.4f) * std::sin(a), x + dp(9) * std::cos(a), y + dp(9) * std::sin(a), w, c); } break;
            case retouch::Darken: {  // uma lua
                std::vector<float> v{0.f};
                for (int i = 0; i <= 14; ++i) { const float a = 0.55f + 4.3f * static_cast<float>(i) / 14.f; v.push_back(x + dp(8) * std::cos(a)); v.push_back(y + dp(8) * std::sin(a)); }
                for (int i = 0; i <= 14; ++i) { const float a = 4.25f - 3.1f * static_cast<float>(i) / 14.f; v.push_back(x + dp(3.6f) + dp(6.6f) * std::cos(a)); v.push_back(y - dp(2.4f) + dp(6.6f) * std::sin(a)); }
                v[0] = static_cast<float>((v.size() - 1) / 2);
                g.polys(v, c);
                break;
            }
            case retouch::Soften: drop(x, y, dp(5.6f), true); break;
            case retouch::Sharpen: g.line(x, y - dp(8), x - dp(8), y + dp(7), w, c); g.line(x - dp(8), y + dp(7), x + dp(8), y + dp(7), w, c); g.line(x + dp(8), y + dp(7), x, y - dp(8), w, c); break;
            case retouch::Vivid: g.circle(x, y - dp(3.6f), dp(4.2f), 0xFFE5484Du); g.circle(x - dp(4), y + dp(3.4f), dp(4.2f), 0xFF2F9E62u); g.circle(x + dp(4), y + dp(3.4f), dp(4.2f), 0xFF3B7DE8u); break;
            case retouch::Grey: arc(x, y, dp(8), 0.f, 6.2831853f); { std::vector<float> v{18.f}; for (int i = 0; i < 18; ++i) { const float a = -1.5707963f + 3.1415927f * static_cast<float>(i) / 17.f; v.push_back(x + dp(8) * std::cos(a)); v.push_back(y + dp(8) * std::sin(a)); } g.polys(v, c); } break;
            case retouch::Eyes: arc(x, y + dp(6), dp(11), -2.5f, -0.64f); arc(x, y - dp(6), dp(11), 0.64f, 2.5f); g.circle(x, y, dp(3.4f), 0xFFE5484Du); break;
            case retouch::Smudge: for (int k = 0; k < 3; ++k) { const float o = static_cast<float>(k - 1) * dp(5); for (int i = 0; i < 8; ++i) { const float a = static_cast<float>(i) / 8.f, b = static_cast<float>(i + 1) / 8.f; g.line(x - dp(8) + dp(16) * a, y + o + dp(2.2f) * std::sin(a * 6.283f), x - dp(8) + dp(16) * b, y + o + dp(2.2f) * std::sin(b * 6.283f), w, c); } } break;
            case retouch::Push: arc(x - dp(4), y, dp(4.6f), 0.9f, 5.4f); g.line(x - dp(3), y, x + dp(8), y, w, c); g.line(x + dp(8), y, x + dp(4), y - dp(4), w, c); g.line(x + dp(8), y, x + dp(4), y + dp(4), w, c); break;
            case retouch::Erase: g.capsule(x - dp(3), y + dp(3), x + dp(4), y - dp(4), dp(8), c); g.line(x - dp(8), y + dp(9), x + dp(8), y + dp(9), w, c); break;
            case retouch::Cut:  // o que fica, e o fundo aos quadrados
                for (int j = 0; j < 4; ++j) for (int i = 0; i < 4; ++i) if ((i + j) % 2 == 0) g.rect(Box{x + static_cast<float>(i - 2) * dp(4.5f), y + static_cast<float>(j - 2) * dp(4.5f), dp(4.5f), dp(4.5f)}, (c & 0xFFFFFFu) | 0x59000000u);
                g.circle(x, y - dp(3), dp(3.6f), c); g.rrect(Box{x - dp(6), y + dp(1.4f), dp(12), dp(8)}, dp(4), c);
                break;
            default: arc(x, y, dp(7.4f), -1.2f, 4.1f); g.line(x + dp(2.7f), y - dp(6.9f), x + dp(2.4f), y - dp(2.4f), w, c); g.line(x + dp(2.7f), y - dp(6.9f), x + dp(7), y - dp(6.6f), w, c); break;
        }
    }

    const float& d_;
    const font::Font& font_;
    Work work_ = Work::None;
    float w_ = 1.f, h_ = 1.f, top_ = 0.f, bottom_ = 0.f;
    std::map<int, Finger> fingers_;
    gesture::Recognizer rec_;
    Mode mode_ = Mode::Idle;
    int held_ = -1, which_ = 0;          // a ferramenta debaixo do dedo; o cursor em que se pegou
    int64_t t0_ = 0;
    mutable float strip_ = 0.f;
    float roll_ = 0.f;
    int dabs_ = -1;                      // a última ferramenta com que se mexeu na imagem
    std::string note_, failed_;
    // o retoque
    int64_t piece_ = 0;
    app::Session::Shot shot_;
    retouch::Bench bench_;
    int tool_ = retouch::Heal;
    float size_ = 0.5f, force_ = 0.6f;   // ficam de uma vez para a outra
    float across_ = 1.f;                 // a largura do traço, em píxeis da imagem
    bool aimed_ = false, showing_ = false, ended_ = false;  // já se disse de onde se copia; a ver como era; tocou-se no visto antes de tempo
    std::vector<std::pair<float, float>> trail_;
    std::future<Opened> opening_;
    std::future<std::vector<uint8_t>> saving_;
    std::future<bool> healing_;
    // o corte
    float W_ = 1.f, H_ = 1.f;
    film::Trimmed cut_, from_;
    int quarter_ = 0, ratio_ = 0, grip_ = -1;
    float lean_ = 0.f;
};

}  // namespace studio::ui::dark
