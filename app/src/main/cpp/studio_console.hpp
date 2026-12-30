// A mesa de som do editor de vídeo: tratar a voz de um pedaço (vozes prontas, limpar, tom, voz, efeitos), com botões que rodam, a onda e o
// medidor; e as teclas dos efeitos sonoros. Enquanto está aberta fica no lugar da fita e é ela que recebe os dedos.
// Quem faz as contas é o studio_vocal.hpp, noutro fio: ouve-se a voz de antes até a nova estar pronta. O que se ouve é o que se exporta.
#pragma once
#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <future>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "studio_foley.hpp"
#include "studio_painter.hpp"
#include "studio_reel.hpp"
#include "studio_signs.hpp"
#include "studio_vocal.hpp"
#include "studio_voice.hpp"

namespace studio::ui::console {

/** O que se toca na mesa. */
enum class Ctl : int { None, Tab, Pad, Knob, Pauses, Before, Ok, Wave, Join };

class Console {
public:
    enum class Work : int { None, Voice, Sounds };
    using Back = std::function<void(Painter&, const Box&, float)>;
    static constexpr int kTabs = 5;

    Console(const float& density, const font::Font& letters) : d_(density), font_(letters) {}
    ~Console() { if (pauses_.valid()) pauses_.wait(); }

    bool on() const { return work_ != Work::None; }
    Work work() const { return work_; }
    void layout(float w, float h, float top, float bottom) { w_ = w; h_ = h; top_ = top; bottom_ = bottom; }
    bool holding() const { return finger_ >= 0; }
    /** Está à espera de contas de outro fio? */
    bool waiting() const { return on() && (pauses_.valid() || soon_ || cut_); }
    int tab() const { return tab_; }
    /** A tecla de efeito que se está a ouvir, ou -1. */
    int pad() const { return work_ == Work::Sounds ? pad_ : -1; }

    /** O som de um pedaço que se pode tratar: um som, ou a voz de um vídeo; -1 = não tem. */
    static int64_t blobOf(const film::Piece& p) { return p.kind == film::Sound ? p.source : p.kind == film::Video ? p.video.voice : -1; }

    // ---------- começar e acabar ----------
    bool voice(film::Reel& reel, int64_t id) {
        const film::Piece* p = reel.piece(id);
        if (on() || !p || blobOf(*p) < 0) return false;
        work_ = Work::Voice;
        piece_ = id; tab_ = 0; soon_ = cut_ = false; until_ = 0; shown_ = 0.f; told_ = false;
        return true;
    }
    void sounds() { if (on()) return; work_ = Work::Sounds; pad_ = -1; until_ = 0; }
    void close(app::Session& S, film::Reel& reel) {
        if (!on()) return;
        lift(S, reel);
        if (until_) { reel.play(S, false, now_); reel.seek(back_); }
        if (pauses_.valid()) pauses_.wait();
        pauses_ = {};
        S.sound().hush();
        work_ = Work::None; until_ = 0; soon_ = cut_ = false; made_.clear();
    }
    /** O projeto fechou-se: não há nada a acabar. */
    void drop() { if (pauses_.valid()) pauses_.wait(); pauses_ = {}; work_ = Work::None; finger_ = -1; until_ = 0; soon_ = raw_ = cut_ = false; made_.clear(); }

    // ---------- lugares ----------
    Box panel() const {
        const float tall = dp(work_ == Work::Sounds ? 42 : 84) + body();
        return Box{dp(4), h_ - bottom_ - dp(4) - tall, w_ - dp(8), tall};
    }
    /** Onde está um botão da mesa: a tecla [i], o botão que roda [i] (vocal::Knob), a família [i]… */
    Box boxOf(Ctl c, int i = 0) const {
        if (!on()) return {};
        const Box p = panel();
        const float y = p.y + dp(6), k = dp(28);
        switch (c) {
            case Ctl::Ok: return Box{p.x + p.w - dp(44), y - dp(2), dp(40), k + dp(4)};
            case Ctl::Before: return work_ == Work::Voice ? Box{p.x + p.w - dp(84), y, dp(38), k} : Box{};
            case Ctl::Join: return work_ == Work::Sounds ? Box{p.x + p.w - dp(48) - dp(84), y, dp(84), k} : Box{};
            case Ctl::Tab: {
                if (work_ != Work::Voice || i < 0 || i >= kTabs) return {};
                const float room = p.w - dp(94), each = std::min(dp(92), room / static_cast<float>(kTabs));
                return Box{p.x + dp(6) + each * static_cast<float>(i), y, each - dp(4), k};
            }
            case Ctl::Pad: {
                const int n = pads(), rows = wide() ? 2 : 4, across = (n + rows - 1) / rows;
                if (i < 0 || i >= n) return {};
                const Box b = field();
                const float w = b.w / static_cast<float>(across), h = b.h / static_cast<float>(rows);
                return Box{b.x + w * static_cast<float>(i % across), b.y + h * static_cast<float>(i / across), w, h}.inset(dp(2));
            }
            case Ctl::Knob: { const std::vector<int>& v = knobs(); for (size_t q = 0; q < v.size(); ++q) if (v[q] == i) return cell(q, v.size()); return {}; }
            case Ctl::Pauses: { const std::vector<int>& v = knobs(); return !v.empty() && v.back() < 0 ? cell(v.size() - 1, v.size()) : Box{}; }
            case Ctl::Wave: return work_ == Work::Voice ? Box{p.x + dp(8), p.y + p.h - dp(38), p.w - dp(16), dp(32)} : Box{};
            default: return {};
        }
    }

    // ---------- dedos ----------
    void touch(app::Session& S, film::Reel& reel, int action, int id, float x, float y, int64_t t) {
        now_ = t;
        if (action == app::Cancel) { if (ctl_ == Ctl::Knob) trial_ = held_; lift(S, reel); return; }
        if (action == app::Down) {
            if (finger_ >= 0) return;
            finger_ = id; x0_ = lx_ = x; y0_ = y; moved_ = false;
            std::tie(ctl_, which_) = under(x, y);
            if (ctl_ == Ctl::Knob) { trial_ = held_ = recipe(reel); from_ = static_cast<float>(held_[which_]); }
            if (ctl_ == Ctl::Before) { compare(S, reel, true); if (!reel.playing()) start(S, reel); }
            if (ctl_ == Ctl::Wave) { stop(S, reel); seek(S, reel, x); }
            return;
        }
        if (id != finger_) return;
        if (action == app::Move) {
            if (!moved_ && std::hypot(x - x0_, y - y0_) < dp(6)) return;
            if (!moved_) { moved_ = true; if (ctl_ == Ctl::Knob) { x0_ = x; y0_ = y; } }
            if (ctl_ == Ctl::Knob) twist(((x - x0_) - (y - y0_)) / dp(150));
            if (ctl_ == Ctl::Wave) seek(S, reel, x);
            lx_ = x;
            return;
        }
        const Ctl c = ctl_;
        const int i = which_;
        const bool still = !moved_, same = std::make_pair(c, i) == under(x, y);
        if (c == Ctl::Knob) {
            if (still && lastKnob_ == i && t - lastT_ < 400) { trial_[i] = vocal::kRange[i].rest; lastKnob_ = -1; }  // dois toques: como era de origem
            else if (still && vocal::kRange[i].most == 1) trial_[i] = trial_[i] ? 0 : 1;
            else if (still) { lastKnob_ = i; lastT_ = t; }
            const vocal::Recipe r = trial_;
            lift(S, reel);
            wear(S, reel, r);
            return;
        }
        lift(S, reel);
        if (!same || !still) return;
        if (c == Ctl::Tab) tab_ = i;
        else if (c == Ctl::Ok) close(S, reel);
        else if (c == Ctl::Pad && work_ == Work::Voice) wear(S, reel, vocal::recipeOf(i), true);
        else if (c == Ctl::Pad) { pad_ = i; S.sound().sample(soundOf(S, i)); }
        else if (c == Ctl::Join) join(S, reel);
        else if (c == Ctl::Pauses) quiet(S, reel);
    }
    void back(app::Session& S, film::Reel& reel) { close(S, reel); }

    /** true = há algo novo a desenhar. */
    bool tick(app::Session& S, film::Reel& reel, int64_t t, std::string* say) {
        const float dt = static_cast<float>(std::min<int64_t>(100, std::max<int64_t>(0, t - now_)));
        now_ = t;
        if (!note_.empty()) *say = std::exchange(note_, {});
        if (work_ != Work::Voice) return S.sound().sampling();
        const film::Piece* p = reel.piece(piece_);
        if (!p || blobOf(*p) < 0) { close(S, reel); return true; }  // desfez-se até ele não existir
        bool redraw = false;
        const float done = S.sound().treated(blobOf(*p), p->voice);
        if (done != done_) { done_ = done; redraw = true; }
        if (done >= 1.f && !told_ && S.sound().spoilt(blobOf(*p), p->voice)) { told_ = true; *say = tr("Não foi possível tratar a voz: liberta espaço no telemóvel"); }
        if (done >= 1.f && cut_ && finger_ < 0) { cut_ = false; quiet(S, reel); redraw = true; }
        if (done >= 1.f && soon_ && finger_ < 0) {  // já está pronta: ouve-se um bocado
            soon_ = false;
            start(S, reel);
            redraw = true;
        }
        if (until_ && (!reel.playing() || reel.needle() >= until_)) { if (reel.playing()) stop(S, reel); until_ = 0; redraw = true; }
        const float was = shown_;
        shown_ = std::max(reel.playing() ? loud(S, *p, reel.needle()) : 0.f, shown_ - dt * 0.0022f);
        if (shown_ != was) redraw = true;
        if (pauses_.valid()) {
            redraw = true;
            if (pauses_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) shorten(S, reel, pauses_.get(), say);
        }
        return redraw;
    }

    // ---------- desenhar ----------
    void draw(Painter& g, const app::Session& S, const film::Reel& reel, const Back& card) const {
        const Box p = panel();
        card(g, p, dp(theme::kPanel));
        sign(g, Sign::Check, boxOf(Ctl::Ok), dp(20), theme::kInk);
        const float ts = dp(theme::kText);
        if (work_ == Work::Sounds) {
            g.text(font_, tr("Efeitos sonoros"), p.x + dp(12), p.y + dp(20) + ts * 0.36f, ts, theme::kInk);
            const Box b = boxOf(Ctl::Join);
            g.rrect(b, dp(theme::kKey), pad_ >= 0 ? theme::kBlue : theme::kTint);
            press(g, Ctl::Join, 0, b);
            middle(g, tr("Juntar"), b, ts, pad_ >= 0 ? theme::kWhite : theme::kDim);
            for (int i = 0; i < foley::kCount; ++i) key(g, boxOf(Ctl::Pad, i), tr(foley::kNames[i]), i == pad_, i == pad_ && S.sound().sampling(), i);
            return;
        }
        const film::Piece* q = reel.piece(piece_);
        if (!q) return;
        const vocal::Recipe r = ctl_ == Ctl::Knob && finger_ >= 0 ? trial_ : q->voice;
        for (int i = 0; i < kTabs; ++i) {
            const Box b = boxOf(Ctl::Tab, i);
            if (i == tab_) g.rrect(b, dp(theme::kKey), theme::kTintOn);
            press(g, Ctl::Tab, i, b);
            middle(g, tr(tabName(i)), b, ts, i == tab_ ? theme::kStrong : theme::kSoft);
            if (i && used(i, r)) g.circle(b.x + b.w - dp(6), b.y + dp(6), dp(2.2f), theme::kBlue);
        }
        before(g, boxOf(Ctl::Before));
        if (!tab_) { const auto& all = vocal::ready(); for (int i = 0; i < static_cast<int>(all.size()); ++i) { const bool on = i ? r == vocal::recipeOf(i) : !r.any(); key(g, boxOf(Ctl::Pad, i), tr(all[static_cast<size_t>(i)].name), on, on, i); } }
        for (const int k : knobs()) if (k < 0) cutter(g, boxOf(Ctl::Pauses)); else if (vocal::kRange[k].most == 1) toggle(g, k, r[k] != 0); else knob(g, k, r[k]);
        meter(g);
        wave(g, S, reel, *q);
    }

    /** A receita do pedaço em que se está. */
    vocal::Recipe recipe(const film::Reel& reel) const { const film::Piece* p = reel.piece(piece_); return p ? p->voice : vocal::Recipe{}; }

private:
    float dp(float v) const { return v * d_; }
    bool wide() const { return w_ > h_; }
    float body() const { return dp(wide() ? 92 : 168); }
    int pads() const { return work_ == Work::Sounds ? foley::kCount : work_ == Work::Voice && !tab_ ? static_cast<int>(vocal::ready().size()) : 0; }
    static const char* tabName(int i) { static constexpr const char* k[kTabs] = {"Vozes", "Limpeza", "Equalizar", "Voz", "Efeitos"}; return k[i]; }
    /** Os botões de cada família; -1 é o de cortar as pausas. */
    static const std::vector<int>& knobsOf(int tab) {
        using namespace vocal;
        static const std::vector<int> k[kTabs] = {{}, {Clean, Rumble, Gate, DeEss, Squeeze, Level, -1}, {Bass, Body, Middle, Presence, Air}, {Pitch, Throat, Robot, Ring}, {Echo, EchoTime, Reverb, Room, Chorus, Flanger, Drive, Narrow}};
        return k[tab];
    }
    const std::vector<int>& knobs() const { return knobsOf(work_ == Work::Voice ? tab_ : 0); }
    static bool used(int tab, const vocal::Recipe& r) { for (const int k : knobsOf(tab)) if (k >= 0 && k != vocal::EchoTime && k != vocal::Room && r[k] != vocal::kRange[k].rest) return true; return false; }
    /** O meio da mesa; ao lado fica o medidor. */
    Box field() const { const Box p = panel(); return Box{p.x + dp(6), p.y + dp(38), p.w - dp(work_ == Work::Voice ? 42 : 12), body()}; }
    Box cell(size_t i, size_t n) const {
        const Box b = field();
        const size_t rows = wide() || n <= 4 ? 1 : 2, across = (n + rows - 1) / rows;
        const float w = std::min(dp(100), b.w / static_cast<float>(across)), h = b.h / static_cast<float>(rows), x = b.x + (b.w - w * static_cast<float>(across)) * 0.5f;
        return Box{x + w * static_cast<float>(i % across), b.y + h * static_cast<float>(i / across), w, h};
    }
    std::pair<Ctl, int> under(float x, float y) const {
        for (const Ctl c : {Ctl::Ok, Ctl::Before, Ctl::Join, Ctl::Pauses, Ctl::Wave}) if (const Box b = boxOf(c); b.w > 0 && b.has(x, y)) return {c, 0};
        if (work_ == Work::Voice) for (int i = 0; i < kTabs; ++i) if (boxOf(Ctl::Tab, i).has(x, y)) return {Ctl::Tab, i};
        for (int i = 0; i < pads(); ++i) if (boxOf(Ctl::Pad, i).has(x, y)) return {Ctl::Pad, i};
        for (const int k : knobs()) if (k >= 0 && boxOf(Ctl::Knob, k).has(x, y)) return {Ctl::Knob, k};
        return {Ctl::None, 0};
    }
    void twist(float by) {
        const vocal::Range& k = vocal::kRange[which_];
        if (k.most == 1) return;
        float v = from_ + by * static_cast<float>(k.most - k.least);
        if (k.least < 0 && std::fabs(v - static_cast<float>(k.rest)) < static_cast<float>(k.most) * 0.04f) v = static_cast<float>(k.rest);  // agarra-se ao meio
        trial_[which_] = static_cast<int16_t>(std::lround(std::max(static_cast<float>(k.least), std::min(static_cast<float>(k.most), v))));
    }
    void lift(app::Session& S, film::Reel& reel) {
        if (raw_) compare(S, reel, false);
        finger_ = -1; ctl_ = Ctl::None; which_ = 0; moved_ = false;
    }
    /** Dá esta voz ao pedaço, e aos outros bocados do mesmo som que estavam como ele: cortar uma fala não a deixa com duas vozes. */
    void wear(app::Session& S, film::Reel& reel, const vocal::Recipe& r, bool again = false) {
        const film::Piece* p = reel.piece(piece_);
        if (!p) return;
        const vocal::Recipe was = p->voice;
        const int64_t blob = blobOf(*p);
        if (was != r) {
            told_ = false;
            reel.edit(S, [&](film::Film& f) { for (film::Lane& l : f.lanes) for (film::Piece& q : l.pieces) if (blobOf(q) == blob && q.voice == was) q.voice = r; return true; });
        } else if (!again) return;
        if (reel.playing()) { if (until_) until_ = reel.needle() + kListen; } else soon_ = true;
    }
    /** Ouve-se um bocado, e depois volta-se ao sítio. */
    void start(app::Session& S, film::Reel& reel) {
        const film::Piece* p = reel.piece(piece_);
        if (!p) return;
        if (!film::holds(*p, reel.needle()) || p->end() - reel.needle() < film::kRate / 2) reel.seek(p->start);
        back_ = reel.needle();
        reel.play(S, true, now_);
        until_ = std::min(p->end(), back_ + kListen);
    }
    void stop(app::Session& S, film::Reel& reel) { if (reel.playing()) reel.play(S, false, now_); if (until_) reel.seek(back_); until_ = 0; }
    /** Enquanto se segura ouve-se a voz como veio. */
    void compare(app::Session& S, film::Reel& reel, bool raw) {
        raw_ = raw;
        const film::Piece* p = reel.piece(piece_);
        reel.hear(S, raw && p ? blobOf(*p) : -1);
    }
    void seek(app::Session& S, film::Reel& reel, float x) {
        const film::Piece* p = reel.piece(piece_);
        if (!p) return;
        const Box b = boxOf(Ctl::Wave);
        const int64_t was = reel.needle();
        reel.seek(p->start + static_cast<int64_t>(static_cast<double>(std::max(0.f, std::min(0.999f, (x - b.x) / b.w))) * static_cast<double>(p->length)));
        S.sound().chase(was, reel.needle(), now_);
    }

    // ---------- as pausas ----------
    void quiet(app::Session& S, film::Reel& reel) {
        const film::Piece* p = reel.piece(piece_);
        if (!p || pauses_.valid()) return;
        const auto pcm = S.sound().pcm(blobOf(*p), p->voice);
        if (!pcm || S.sound().treated(blobOf(*p), p->voice) < 1.f) { cut_ = true; soon_ = false; return; }  // a voz ainda se está a fazer: corta-se assim que estiver
        stop(S, reel);
        const int64_t late = p->kind == film::Video ? p->video.late : 0, from = p->from - late, to = from + film::passed(*p, p->length);
        pauses_ = std::async(std::launch::async, [pcm, from, to, late] {
            auto v = vocal::spoken(*pcm, std::max<int64_t>(0, from), to);
            for (auto& r : v) { r.first += late; r.second += late; }
            return v;
        });
    }
    void shorten(app::Session& S, film::Reel& reel, const std::vector<std::pair<int64_t, int64_t>>& talk, std::string* say) {
        int64_t out = 0;
        reel.edit(S, [&](film::Film& f) { out = film::dense(f, piece_, talk, [&] { return S.freshId(); }); return out > 0; });
        if (!out) { *say = tr("Não há pausas para cortar"); return; }
        char n[24];
        std::snprintf(n, sizeof n, "%lld,%lld", static_cast<long long>(out / film::kRate), static_cast<long long>(out * 10 / film::kRate % 10));
        *say = lang::with(tr("Saíram % segundos de pausas"), {n});
        if (const film::Piece* p = reel.piece(piece_)) reel.seek(p->start);
    }

    // ---------- os efeitos sonoros ----------
    std::shared_ptr<const sound::Pcm> soundOf(app::Session& S, int i) {
        std::shared_ptr<sound::Pcm>& p = made_[i];
        if (p) return p;
        const std::vector<int16_t> one = foley::make(i);
        std::vector<int16_t> two(one.size() * 2);
        for (size_t k = 0; k < one.size(); ++k) two[k * 2] = two[k * 2 + 1] = one[k];
        p = std::make_shared<sound::Pcm>();
        p->end(p->begin(S.sound().folder()) && p->add(two.data(), static_cast<int64_t>(one.size())));
        return p;
    }
    void join(app::Session& S, film::Reel& reel) {
        if (pad_ < 0) { note_ = tr("Toca primeiro num som"); return; }
        soundOf(S, pad_);
        sound::Heard h;
        h.name = tr(foley::kNames[pad_]);
        h.pcm = made_[pad_];
        h.file = sound::wav(foley::make(pad_));
        if (h.pcm->state() != sound::Pcm::Open || !reel.add(S, h)) { note_ = tr("Não foi possível guardar: liberta espaço no telemóvel"); return; }
        close(S, reel);
    }

    // ---------- desenho ----------
    void middle(Painter& g, const std::string& s, const Box& b, float size, uint32_t c) const {
        const float ts = std::min(size, size * (b.w - dp(4)) / std::max(1.f, font_.width(s, size)));
        g.text(font_, s, b.x + (b.w - font_.width(s, ts)) * 0.5f, b.y + b.h * 0.5f + ts * 0.36f, ts, c);
    }
    void press(Painter& g, Ctl c, int i, const Box& b) const { if (finger_ >= 0 && ctl_ == c && which_ == i) g.rrect(b, dp(theme::kKey), theme::kPress); }
    /** Uma tecla da mesa, com a sua luz. */
    void key(Painter& g, const Box& b, const std::string& name, bool on, bool lit, int i) const {
        g.rrect(b, dp(theme::kKey), on ? theme::kAccent : theme::kTint);
        press(g, Ctl::Pad, i, b);
        g.rrect(Box{b.x + b.w * 0.5f - dp(7), b.y + dp(5), dp(14), dp(2.5f)}, dp(1.2f), lit ? theme::kBlue : on ? theme::kSoft : theme::kTintOn);
        middle(g, name, Box{b.x, b.y + dp(6), b.w, b.h - dp(6)}, dp(theme::kNote), on ? theme::kDark : theme::kInk);
    }
    static float angleOf(int k, float v) { const vocal::Range& r = vocal::kRange[k]; return 2.35619f + 4.71239f * (v - static_cast<float>(r.least)) / static_cast<float>(r.most - r.least); }
    void knob(Painter& g, int k, int v) const {
        const Box c = boxOf(Ctl::Knob, k);
        const vocal::Range& r = vocal::kRange[k];
        const bool held = finger_ >= 0 && ctl_ == Ctl::Knob && which_ == k, on = v != r.rest;
        const float x = c.x + c.w * 0.5f, R = std::min(dp(21), std::min(c.w * 0.36f, c.h * 0.29f)), y = c.y + R + dp(7), ts = dp(theme::kNote);
        const float a = angleOf(k, static_cast<float>(v)), z = angleOf(k, static_cast<float>(r.least < 0 ? r.rest : r.least));
        const auto arc = [&](float from, float to, float rad, float wide, uint32_t ink) {
            const int n = std::max(1, static_cast<int>(std::ceil(std::fabs(to - from) / 0.2f)));
            for (int i = 0; i < n; ++i) { const float u = from + (to - from) * static_cast<float>(i) / static_cast<float>(n), q = from + (to - from) * static_cast<float>(i + 1) / static_cast<float>(n); g.line(x + rad * std::cos(u), y + rad * std::sin(u), x + rad * std::cos(q), y + rad * std::sin(q), wide, ink); }
        };
        arc(2.35619f, 7.06858f, R, dp(3), theme::kTintOn);
        if (on) arc(std::min(a, z), std::max(a, z), R, dp(3), theme::kBlue);
        const float in = R - dp(5);
        g.circle(x, y + dp(1.2f), in + dp(0.6f), 0x40000000u);
        g.circle(x, y, in, held ? theme::kActive : theme::kCell);
        g.circle(x, y, in - dp(3), theme::kBar);
        g.capsule(x + in * 0.35f * std::cos(a), y + in * 0.35f * std::sin(a), x + (in - dp(2)) * std::cos(a), y + (in - dp(2)) * std::sin(a), dp(2.6f), theme::kStrong);
        middle(g, held || on ? says(k, v) : "", Box{c.x, y + R - dp(5), c.w, dp(14)}, dp(10), held ? theme::kStrong : theme::kSoft);
        middle(g, tr(r.name), Box{c.x, y + R + dp(8), c.w, dp(14)}, ts, on ? theme::kStrong : theme::kInk);
    }
    static std::string says(int k, int v) {
        if (k == vocal::Pitch) { char b[16]; std::snprintf(b, sizeof b, "%s%d,%d", v < 0 ? "-" : v > 0 ? "+" : "", std::abs(v) / 10, std::abs(v) % 10); return b; }  // em meios-tons
        return (vocal::kRange[k].least < 0 && v > 0 ? "+" : "") + std::to_string(v);
    }
    void toggle(Painter& g, int k, bool on) const {
        const Box c = boxOf(Ctl::Knob, k), b{c.x + c.w * 0.5f - dp(17), c.y + c.h * 0.29f - dp(3), dp(34), dp(20)};
        g.rrect(b, dp(10), on ? theme::kBlue : theme::kTintOn);
        g.circle(on ? b.x + b.w - dp(10) : b.x + dp(10), b.y + b.h * 0.5f, dp(7.5f), theme::kWhite);
        const float R = std::min(dp(21), std::min(c.w * 0.36f, c.h * 0.29f));
        middle(g, tr(vocal::kRange[k].name), Box{c.x, c.y + 2 * R + dp(15), c.w, dp(14)}, dp(theme::kNote), on ? theme::kStrong : theme::kInk);
    }
    /** Cortar as pausas: a onda com o meio calado a fechar-se. */
    void cutter(Painter& g, const Box& c) const {
        const float R = std::min(dp(21), std::min(c.w * 0.36f, c.h * 0.29f)), x = c.x + c.w * 0.5f, y = c.y + R + dp(7);
        const Box b{x - dp(21), y - dp(14), dp(42), dp(28)};
        g.rrect(b, dp(theme::kKey), theme::kTint);
        press(g, Ctl::Pauses, 0, b);
        const uint32_t ink = pauses_.valid() ? theme::kDim : theme::kInk;
        for (const float s : {-1.f, 1.f}) {
            for (int i = 0; i < 3; ++i) { const float h = dp(i == 1 ? 14.f : 8.f); g.rrect(Box{x + s * dp(9.f + 3.6f * static_cast<float>(i)) - dp(1), y - h * 0.5f, dp(2), h}, dp(1), ink); }
            g.line(x + s * dp(5.5f), y - dp(3), x + s * dp(2), y, dp(1.5f), ink); g.line(x + s * dp(2), y, x + s * dp(5.5f), y + dp(3), dp(1.5f), ink);
        }
        middle(g, tr("Cortar pausas"), Box{c.x, y + R + dp(8), c.w, dp(14)}, dp(theme::kNote), ink);
    }
    void before(Painter& g, const Box& b) const {
        g.rrect(b, dp(theme::kKey), raw_ ? theme::kAccent : theme::kTint);
        const uint32_t c = raw_ ? theme::kDark : theme::kInk;
        const float x = b.x + b.w * 0.5f, y = b.y + b.h * 0.5f;
        for (int i = -3; i <= 3; ++i) { const float h = dp(4.f + 9.f * std::fabs(std::sin(1.7f * static_cast<float>(i) + 0.8f))); if (i) g.rrect(Box{x + dp(3.4f) * static_cast<float>(i) - dp(1), y - h * 0.5f, dp(2), h}, dp(1), i < 0 ? c : (c & 0xFFFFFFu) | 0x80000000u); }
        g.line(x, y - dp(9), x, y + dp(9), dp(1.5f), c);
    }
    /** O medidor: verde, amarelo perto do limite, vermelho no limite. */
    void meter(Painter& g) const {
        const Box b = field(), p = panel();
        constexpr int kLights = 14;
        const float x = p.x + p.w - dp(28), each = (b.h - dp(6)) / kLights;
        const int lit = static_cast<int>(std::ceil(shown_ * kLights - 0.01f));
        for (int i = 0; i < kLights; ++i) {
            const uint32_t c = i >= kLights - 1 ? 0xFFE5483Du : i >= kLights - 4 ? 0xFFFFC23Du : 0xFF43C57Bu;
            for (const float s : {0.f, 1.f}) g.rrect(Box{x + s * dp(9.5f), b.y + b.h - dp(3) - each * static_cast<float>(i + 1) + dp(1), dp(8), each - dp(1.6f)}, dp(1), i < lit ? c : theme::kTintOn);
        }
    }
    void wave(Painter& g, const app::Session& S, const film::Reel& reel, const film::Piece& p) const {
        const Box b = boxOf(Ctl::Wave);
        g.rrect(b, dp(theme::kKey), theme::kDark);
        const auto pcm = S.sound().pcm(blobOf(p), raw_ ? vocal::Recipe{} : p.voice);
        const float step = dp(2.4f), mid = b.y + b.h * 0.5f, tall = b.h * 0.5f - dp(3);
        const int64_t late = p.kind == film::Video ? p.video.late : 0;
        const double each = static_cast<double>(p.length) * static_cast<double>(step) / static_cast<double>(b.w);
        const float done = b.x + b.w * done_, head = b.x + b.w * static_cast<float>(static_cast<double>(reel.needle() - p.start) / static_cast<double>(std::max<int64_t>(1, p.length)));
        if (pcm && pcm->ready() > 0) for (int i = 0; ; ++i) {
            const float x = b.x + dp(1) + step * static_cast<float>(i);
            if (x > b.x + b.w - dp(2)) break;
            const int64_t a = p.from - late + film::passed(p, static_cast<int64_t>(i * each)), z = p.from - late + film::passed(p, static_cast<int64_t>((i + 1) * each));
            const float h = std::max(dp(0.6f), tall * static_cast<float>(z > 0 ? pcm->peak(std::max<int64_t>(0, a), std::max<int64_t>(1, z)) : 0) / 255.f);
            g.rect(Box{x, mid - h, dp(1.5f), 2 * h}, x > done ? theme::kDim : x < head ? theme::kStrong : theme::kBlue);
        }
        if (head >= b.x && head <= b.x + b.w) g.rect(Box{head - dp(0.8f), b.y, dp(1.6f), b.h}, theme::kStrong);
        const std::string n = raw_ ? std::string(tr("Original")) : pauses_.valid() ? std::string(tr("À procura das pausas…")) : done_ < 1.f ? lang::with(tr("A preparar a voz… %"), {std::to_string(static_cast<int>(done_ * 100.f)) + "%"}) : std::string{};
        if (n.empty()) return;
        const float ts = dp(theme::kNote), w = font_.width(n, ts) + dp(16);
        const Box q{b.x + (b.w - w) * 0.5f, mid - dp(10), w, dp(20)};
        g.rrect(q, dp(10), 0xCC000000u);
        g.text(font_, n, q.x + dp(8), mid + ts * 0.36f, ts, theme::kWhite);
    }
    /** O nível que se ouve em [t], de 0 a 1. */
    static float loud(app::Session& S, const film::Piece& p, int64_t t) {
        const auto pcm = film::holds(p, t) ? S.sound().pcm(blobOf(p), p.voice) : nullptr;
        if (!pcm) return 0.f;
        const int64_t at = p.from - (p.kind == film::Video ? p.video.late : 0) + film::passed(p, t - p.start);
        if (at < 0 || at >= pcm->ready()) return 0.f;
        const float v = static_cast<float>(pcm->peak(std::max<int64_t>(0, at - film::kRate / 25), at + 1)) / 255.f * static_cast<float>(p.volume) / 100.f;
        return std::max(0.f, std::min(1.f, 1.f + 20.f * std::log10(std::max(1e-4f, v)) / 48.f));
    }

    static constexpr int64_t kListen = film::kRate * 6;
    const float& d_;
    const font::Font& font_;
    float w_ = 0.f, h_ = 0.f, top_ = 0.f, bottom_ = 0.f;
    Work work_ = Work::None;
    int64_t piece_ = 0;
    int tab_ = 0, pad_ = -1;
    int finger_ = -1, which_ = 0;
    Ctl ctl_ = Ctl::None;
    float x0_ = 0.f, y0_ = 0.f, lx_ = 0.f, from_ = 0.f;
    bool moved_ = false, raw_ = false, soon_ = false, told_ = false, cut_ = false;  // [soon_], [cut_]: ouvir, e cortar as pausas, quando a voz estiver pronta
    vocal::Recipe trial_, held_;
    int lastKnob_ = -1;
    int64_t lastT_ = 0, now_ = 0, until_ = 0, back_ = 0;
    float shown_ = 0.f, done_ = 1.f;
    std::string note_;
    std::future<std::vector<std::pair<int64_t, int64_t>>> pauses_;
    std::map<int, std::shared_ptr<sound::Pcm>> made_;
};

}  // namespace studio::ui::console
