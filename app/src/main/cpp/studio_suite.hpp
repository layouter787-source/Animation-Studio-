// O ecrã do modo Studio: o filme em cima e a timeline em baixo. A agulha está parada ao meio e a fita passa por baixo dela. Toca-se num
// pedaço para o escolher (as pegas aparem-no), segura-se para o levar para outro sítio ou outra faixa, e com ele escolhido mexe-se-lhe no
// filme com os dedos. O que o filme é e como muda está em studio_reel.hpp e studio_film.hpp.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "studio_lang.hpp"
#include "studio_app.hpp"
#include "studio_cover.hpp"
#include "studio_gesture.hpp"
#include "studio_glyphs.hpp"
#include "studio_motionbar.hpp"
#include "studio_take.hpp"
#include "studio_reel.hpp"
#include "studio_signs.hpp"
#include "studio_thumbs.hpp"

namespace studio::ui::suite {

enum class Act : int {
    None = -1, Back, Undo, Redo, Export, Play, Add,
    Draw, Move, Cut, Twice, Lift, Prev, Mark, Next, Record, Ease, Fade, Volume, Voice, Reset, Clear, Trash, Done, kKeys,
    New, List, Picture, Sound, Row, Slider, Rhythm, Key, Card, Stage, Tape, Piece, Left, Right
};
constexpr uint32_t kRecord = 0xFFE5483Du;  // o vermelho de gravar, igual em todos os temas
constexpr int kFirstAction = static_cast<int>(Act::Draw), kKeys = static_cast<int>(Act::kKeys);
/** O que o ecrã pede a quem o tem: abrir uma animação para desenhar, voltar ao Desenho, ir buscar uma imagem ou um som. */
enum class Ask : int { None, Draw, Leave, Picture, Sound, Export };

class Suite {
public:
    Suite(const float& density, const font::Font& letters) : d_(density), font_(letters) {}
    using Face = std::function<const thumbs::Thumb&(app::Session&, int64_t)>;
    using Back = std::function<void(Painter&, const Box&, float)>;

    bool on() const { return on_; }
    film::Reel& reel() { return reel_; }
    const film::Reel& reel() const { return reel_; }
    void enter(app::Session& S) { on_ = true; release(); open_ = Open::None; reel_.open(S); }
    void leave(app::Session& S) { if (!on_) return; finish(S, 0, true); live_ = false; release(); reel_.close(S); on_ = false; }
    void drop() { on_ = live_ = false; release(); open_ = Open::None; reel_.drop(); }
    /** A app vai para trás. */
    void rest(app::Session& S, int64_t t) { if (!on_) return; finish(S, t, true); reel_.end(S, true); release(); reel_.play(S, false, t); clip::booth().clear(); }
    Ask take() { const Ask a = ask_; ask_ = Ask::None; return a; }
    /** O botão de voltar. */
    void back(app::Session& S) {
        if (mode_ == Mode::Take) { finish(S, 0, false); release(); return; }
        if (open_ != Open::None) { open_ = Open::None; return; }
        if (live_ && armed_) { armed_ = false; return; }
        if (live_) { reel_.end(S, false); release(); live_ = false; return; }
        if (reel_.chosen) { reel_.end(S, false); release(); reel_.chosen = 0; return; }
        ask_ = Ask::Leave;
    }
    /** Chegaram imagens (cada uma já é uma animação), ou um som. */
    void pictures(app::Session& S, const std::vector<int64_t>& made) {
        for (const int64_t n : made) { if (const film::Piece* p = reel_.picked(); p && made.size() > 1 && n != made[0]) reel_.seek(p->end()); reel_.add(S, n); }
        reveal();
    }
    bool video(app::Session& S, const clip::Came& v, sound::Heard* h) {
        if (const film::Piece* p = reel_.picked(); p && first_ == p->id) reel_.seek(p->end());  // vários de uma vez ficam por ordem
        const bool ok = reel_.add(S, v, h);
        if (ok) first_ = reel_.chosen;
        reveal();
        return ok;
    }
    /** Vão chegar vídeos: o primeiro entra junto à agulha. */
    void expect() { first_ = 0; }
    bool sound(app::Session& S, sound::Heard& h) { const bool ok = reel_.add(S, h); reveal(); return ok; }

    void layout(float w, float h, float top, float bottom) { w_ = w; h_ = h; top_ = top; bottom_ = bottom; }
    bool holding() const { return !fingers_.empty(); }
    /** Está-se a marcar o movimento de um pedaço. */
    bool marking() const { return live_; }
    /** O filme corre e o que o dedo faz fica gravado. */
    bool recording() const { return mode_ == Mode::Take; }
    /** Há algo a andar sozinho. */
    bool moving() const { return on_ && (reel_.playing() || std::fabs(fling_) > 0.f || (mode_ == Mode::Carry || mode_ == Mode::Trim)); }

    /** O filme no ecrã. */
    Xform view(const app::Session& S) const {
        const Box b = stage();
        const float fw = static_cast<float>(S.field().fw), fh = static_cast<float>(S.field().fh);
        Xform v;
        v.scale = std::max(1e-3f, std::min(b.w / fw, b.h / fh));
        v.ox = std::round(b.x + (b.w - fw * v.scale) * 0.5f);
        v.oy = std::round(b.y + (b.h - fh * v.scale) * 0.5f);
        return v;
    }
    film::Scene scene(app::Session& S) const { return reel_.scene(S, eye(), view(S)); }
    std::vector<film::Scene> soon(app::Session& S) const {
        std::vector<film::Scene> v;
        for (const int64_t k : {1, 2}) if (const int64_t t = eye() + sound::atFrame(k, S.fps()); t < reel_.length()) v.push_back(reel_.scene(S, t, view(S)));
        return v;
    }
    /** Onde está um botão, uma linha da lista ([i]) ou um pedaço ([i]: o número dele). */
    Box boxOf(const app::Session& S, Act a, int64_t i = 0) const {
        for (const Zone& z : zones(S)) if (z.act == a && z.id == i) return z.box;
        return {};
    }
    float xOf(int64_t t) const { return std::round(w_ * 0.5f + static_cast<float>(static_cast<double>(t - reel_.needle()) * perSample())); }
    Box tape() const { const Box p = panel(); return Box{p.x, p.y + dp(kRuler), p.w, p.h - dp(kRuler) - dp(4)}; }

    // ---------- toques ----------
    void touch(app::Session& S, int action, int id, float x, float y, int64_t t) {
        if (action == app::Cancel) { finish(S, t, false); reel_.end(S, false); reel_.seek(reel_.needle()); rec_ = gesture::Recognizer(config()); release(); return; }
        if (action == app::Down) {
            const bool first = fingers_.empty();
            if (first) rec_ = gesture::Recognizer(config());
            fingers_[id] = Finger{x, y, x, y};
            rec_.down(id, x, y, t);
            fling_ = 0.f;
            if (first) press(S, x, y, t); else second(S);
            return;
        }
        const auto f = fingers_.find(id);
        if (f == fingers_.end()) return;
        if (action == app::Move) {
            f->second.x = x; f->second.y = y;
            rec_.move(id, x, y, t);
            drag(S, id, t);
            return;
        }
        const gesture::Result g = rec_.up(id, t);
        const Mode was = mode_;
        const bool roamed = roamed_, told = told_;
        fingers_.erase(f);
        if (was == Mode::Take) {
            if (!fingers_.empty()) { hold(); return; }  // ficou um dedo: continua a gravar
            finish(S, t, true);
            release();
            return;
        }
        if (was == Mode::Shape || was == Mode::Carry || was == Mode::Trim || was == Mode::Key) {
            if (was == Mode::Shape && !fingers_.empty()) { reel_.end(S, true); grab(S); return; }  // ficou um dedo: continua a levá-lo
            reel_.end(S, true);
            if (was == Mode::Trim) reel_.seek(reel_.needle());
            hint_ = {};
        }
        if (!fingers_.empty()) { mode_ = Mode::Idle; many_ = true; return; }
        if (g.action == gesture::Undo) reel_.undo(S);
        else if (g.action == gesture::Redo) reel_.redo(S);
        else if (!many_ && !roamed && !told) tap(S, x, y, t);
        else if (was == Mode::Scroll && t - lastT_ < 60) fling_ = speed_;
        if (was == Mode::Slide) reel_.end(S, true);
        release();
    }

    /** true = há algo novo a desenhar. [say]: o nome do que se está a segurar. */
    bool tick(app::Session& S, int64_t t, float dt, std::string* say) {
        bool redraw = reel_.tick(S, t);
        clip::booth().rolling = reel_.playing();
        if (reel_.playing())  // os vídeos que entram daqui a menos de um segundo já se vão abrindo
            for (const film::Lane& l : reel_.film().lanes) for (const film::Piece& p : l.pieces)
                if (p.kind == film::Video && !l.hidden && p.start > reel_.needle() && p.start - reel_.needle() < film::kRate) clip::booth().ready(p.id, p.source, film::microseconds(p.from));
        if (const uint64_t n = clip::stills().news(); n != stills_) { stills_ = n; redraw = true; }
        if (!note_.empty()) { *say = std::exchange(note_, {}); redraw = true; }
        if (mode_ == Mode::Take) { sample(S, t); return true; }
        if (live_ && !reel_.picked()) { live_ = false; open_ = Open::None; redraw = true; }  // desfez-se até ele não existir
        if (const gesture::Result g = rec_.tick(t); g.action != gesture::None && fingers_.size() > 1) { (g.action == gesture::Undo ? reel_.undo(S) : reel_.redo(S)); redraw = true; }
        if (std::fabs(fling_) > 0.f && fingers_.empty()) {
            const int64_t was = reel_.needle();
            reel_.seek(was - static_cast<int64_t>(static_cast<double>(fling_ * dt) / perSample()));
            fling_ *= std::exp(-dt / 180.f);
            if (std::fabs(fling_) < dp(0.02f) || reel_.needle() == was) fling_ = 0.f;
            redraw = true;
        }
        if (fingers_.size() == 1 && mode_ == Mode::Idle && !roamed_ && !told_ && t - t0_ >= kHoldMs) {
            const int a = static_cast<int>(act_);
            if (!live_ && (act_ == Act::Piece || act_ == Act::Left || act_ == Act::Right)) { told_ = true; lift(S); redraw = true; }
            else if (a >= 0 && a < kKeys) { told_ = true; *say = nameOf(act_); redraw = true; }
        }
        if ((mode_ == Mode::Carry || mode_ == Mode::Trim) && !fingers_.empty()) {  // junto à beira a fita anda
            const float x = fingers_.begin()->second.x, edge = dp(36), l = edge - x, r = x - (w_ - edge), push = l > 0 ? -l : r > 0 ? r : 0.f;
            if (push != 0.f) {
                const int64_t was = reel_.needle(), by = static_cast<int64_t>(static_cast<double>(std::max(-1.5f, std::min(1.5f, push / edge)) * dp(0.4f) * dt) / perSample());
                if (mode_ == Mode::Trim) from_ += by; else reel_.seek(was + by);
                if (mode_ == Mode::Trim || reel_.needle() != was) { follow(); redraw = true; }
            }
        }
        return redraw;
    }

    // ---------- desenho ----------
    void draw(Painter& g, app::Session& S, const Back& card, const Face& face, uint8_t* dst, int stride) {
        const Box p = panel();
        if (!S.gpu()) {
            for (int y = 0; y < static_cast<int>(h_); ++y) for (int x = 0; x < static_cast<int>(w_); ++x) { uint8_t* d = dst + static_cast<size_t>(y) * static_cast<size_t>(stride) + x * 4; for (int k = 0; k < 3; ++k) d[k] = S.outside[k]; d[3] = 255; }
            cover::paintFilm(cover::shotOf(S, scene(S)), dst, stride, static_cast<int>(w_), static_cast<int>(h_));
        }
        frame(g, S);
        card(g, p, dp(theme::kPanel));
        ruler(g, p);
        g.clip(tape());
        lanes(g, S, face);
        g.unclip();
        needle(g, p);
        for (int i = 0; i < kKeys; ++i) key(g, S, static_cast<Act>(i));
        time(g);
        if (open_ == Open::Fade || open_ == Open::Volume || open_ == Open::Soft) slider(g, card);
        if (open_ == Open::Ease) rhythm(g, card);
        if (open_ == Open::Menu || open_ == Open::List) menu(g, S, card, face);
    }
    bool menuOpen() const { return open_ != Open::None; }

private:
    enum class Mode : int { Idle, Scroll, Zoom, Trim, Carry, Shape, Slide, Roll, Key, Take };
    enum class Open : int { None, Menu, List, Fade, Volume, Ease, Soft };
    struct Finger { float x, y, x0, y0; };
    struct Zone { Box box; Act act; int64_t id = 0; };
    static constexpr float kRow = 33.f, kLine = 30.f, kRuler = 20.f, kKey = 36.f, kGap = 4.f, kSide = 168.f, kGrip = 16.f, kMenuW = 200.f, kMenuRow = 40.f;
    static constexpr int64_t kHoldMs = 350;

    float dp(float v) const { return v * d_; }
    gesture::Config config() const { gesture::Config c; c.slop = dp(8); return c; }
    double perSample() const { return static_cast<double>(pps_ * d_) / static_cast<double>(film::kRate); }
    int64_t timeAt(float x) const { return reel_.needle() + static_cast<int64_t>(std::llround(static_cast<double>(x - w_ * 0.5f) / perSample())); }
    bool wide() const { return w_ > h_; }
    int rowsShown() const { return std::max(1, std::min(static_cast<int>(reel_.film().lanes.size()), wide() ? 4 : 8)); }
    Box panel() const {
        const float tall = dp(kRuler + 4) + static_cast<float>(rowsShown()) * dp(kRow) + dp(2);
        return Box{dp(4), h_ - bottom_ - dp(4) - tall, w_ - dp(8), tall};
    }
    /** O espaço do filme: ao meio, com os botões dos dois lados (de lado) ou por baixo (ao alto). */
    Box stage() const {
        const float y = top_ + dp(8), down = panel().y - dp(8) - (wide() ? 0.f : dp(2 * (kKey + 8)));
        const float side = wide() ? dp(kSide) : dp(8);
        return Box{side, y, std::max(1.f, w_ - 2 * side), std::max(1.f, down - y)};
    }
    /** O instante que se vê no filme: o da agulha ou, a aparar, a ponta que se leva. */
    int64_t eye() const {
        if (mode_ == Mode::Trim) if (const film::Piece* p = reel_.picked()) return act_ == Act::Left ? p->start : std::max(p->start, p->end() - 1);
        return reel_.shown();
    }

    // ---------- faixas ----------
    /** A linha da faixa [l]: as de cima primeiro, a principal, e as de som. */
    static int rowOf(const film::Film& f, size_t l) {
        if (f.lanes[l].sound) return static_cast<int>(l);
        const int over = static_cast<int>(std::count_if(f.lanes.begin(), f.lanes.end(), [](const film::Lane& a) { return !a.sound; }));
        return over - 1 - static_cast<int>(l);
    }
    float rowY(int row) const { return tape().y + dp(1) + static_cast<float>(row) * dp(kRow) - roll_; }
    float mostRoll() const { return std::max(0.f, static_cast<float>(static_cast<int>(reel_.film().lanes.size()) - rowsShown()) * dp(kRow)); }
    size_t laneAt(const film::Film& f, float y) const {
        const int n = static_cast<int>(f.lanes.size()), row = std::max(0, std::min(n - 1, static_cast<int>(std::floor((y - rowY(0)) / dp(kRow)))));
        for (size_t l = 0; l < f.lanes.size(); ++l) if (rowOf(f, l) == row) return l;
        return 0;
    }
    Box boxFor(const film::Film& f, size_t l, const film::Piece& p) const {
        const float a = xOf(p.start), b = xOf(p.end());
        return Box{a, rowY(rowOf(f, l)), std::max(dp(2), b - a - dp(1)), dp(kLine)};
    }
    void reveal() {
        film::Where w;
        if (!film::find(reel_.film(), reel_.chosen, &w)) return;
        const float y = static_cast<float>(rowOf(reel_.film(), w.lane)) * dp(kRow), room = static_cast<float>(rowsShown() - 1) * dp(kRow);
        roll_ = std::max(0.f, std::min(mostRoll(), std::max(y - room, std::min(y, roll_))));
    }

    // ---------- botões ----------
    bool shows(const app::Session& S, Act a) const {
        if (static_cast<int>(a) < kFirstAction) return true;
        const film::Piece* p = reel_.picked();
        if (!p || (reel_.playing() && mode_ != Mode::Take)) return false;
        const bool seen = p->kind == film::Animation || p->kind == film::Picture || p->kind == film::Video;
        if (live_) return a == Act::Prev || a == Act::Mark || a == Act::Next || a == Act::Record || a == Act::Ease || a == Act::Fade || a == Act::Clear || a == Act::Done;
        switch (a) {
            case Act::Prev: case Act::Mark: case Act::Next: case Act::Record: case Act::Ease: case Act::Clear: case Act::Done: return false;
            case Act::Draw: return seen && p->kind != film::Video;
            case Act::Voice: return p->kind == film::Video && p->video.voice >= 0;
            case Act::Move: case Act::Lift: case Act::Fade: return seen;
            case Act::Volume: { const pdoc::Animation* an = seen && p->kind != film::Video ? S.document().animation(p->source) : nullptr; return p->kind == film::Sound || p->video.voice >= 0 || (an && !an->tracks.empty()); }
            case Act::Reset: return seen && (!p->base.still() || p->flip);
            default: return true;
        }
    }
    bool can(Act a) const {
        const film::Piece* p = reel_.picked();
        switch (a) {
            case Act::Undo: return reel_.canUndo();
            case Act::Redo: return reel_.canRedo();
            case Act::Play: case Act::Export: return reel_.length() > 0;
            case Act::Prev: return p && film::keyBeside(*p, reel_.needle(), -1, near_) >= 0;
            case Act::Next: return p && film::keyBeside(*p, reel_.needle(), 1, near_) >= 0;
            case Act::Mark: case Act::Record: return inside();
            case Act::Ease: return easeNow() >= 0;
            case Act::Clear: return p && !p->move.empty();
            case Act::Fade: return !live_ || inside();
            case Act::Cut: return reel_.canCut();
            default: return true;
        }
    }
    Box keyBox(const app::Session& S, Act a) const {
        const float k = dp(kKey), step = k + dp(kGap), base = panel().y - dp(8) - k;
        const int i = static_cast<int>(a);
        if (wide()) {
            if (a <= Act::Export) return Box{dp(8) + static_cast<float>(i) * step, top_ + dp(8), k, k};
            if (a == Act::Play) return Box{dp(8), base, k, k};
            if (a == Act::Add) return Box{w_ - dp(8) - k, base, k, k};
        } else {
            if (a <= Act::Play) return Box{dp(8) + static_cast<float>(i) * step, base, k, k};
            if (a == Act::Add) return Box{w_ - dp(8) - k, base, k, k};
        }
        if (!shows(S, a)) return {};
        int n = 0, all = 0;
        for (int q = kFirstAction; q < kKeys; ++q) if (shows(S, static_cast<Act>(q))) { if (q < i) ++n; ++all; }
        if (wide()) return Box{w_ - dp(kSide) + dp(8) + static_cast<float>(n % 4) * step, top_ + dp(8) + static_cast<float>(n / 4) * step, k, k};
        const float room = std::min(step, (w_ - dp(16) + dp(kGap)) / static_cast<float>(all));
        return Box{(w_ - room * static_cast<float>(all) + dp(kGap)) * 0.5f + static_cast<float>(n) * room, base - dp(kKey + 8), room - dp(kGap), k};
    }
    static const char* nameOf(Act a) {
        static constexpr const char* kNames[kKeys] = {"Voltar ao Desenho", "Desfazer", "Refazer", "Exportar", "Reproduzir", "Juntar ao filme", "Desenhar", "Movimento", "Cortar na agulha", "Duplicar", "Mudar entre a faixa principal e a de cima", "Keyframe anterior", "Marcar ou tirar o keyframe", "Keyframe seguinte", "Gravar o gesto", "Ritmo", "Transparência", "Volume", "Separar o som", "Repor o lugar", "Tirar os keyframes todos", "Apagar", "Pronto"};
        return tr(kNames[static_cast<int>(a)]);
    }
    int menuRows(const app::Session& S) const { return open_ == Open::Menu ? 4 : static_cast<int>(S.document().parked.size()) + 1; }
    Box menuBox(const app::Session& S) const {
        const float tall = std::min(static_cast<float>(menuRows(S)) * dp(kMenuRow) + dp(8), h_ - top_ - bottom_ - dp(48));
        return Box{std::round((w_ - dp(kMenuW)) * 0.5f), std::round(top_ + (h_ - top_ - bottom_ - tall) * 0.5f), dp(kMenuW), tall};
    }
    Box sliderBox() const { const float w = std::min(dp(280), w_ - dp(32)); return Box{std::round((w_ - w) * 0.5f), panel().y - dp(8 + 40) - (wide() ? 0.f : dp(2 * (kKey + 8))), w, dp(40)}; }
    std::vector<const pdoc::Animation*> all(const app::Session& S) const {
        std::vector<const pdoc::Animation*> v;
        S.document().every([&](const pdoc::Animation& a) { v.push_back(&a); });
        std::sort(v.begin(), v.end(), [](const pdoc::Animation* a, const pdoc::Animation* b) { return a->number < b->number; });
        return v;
    }

    /** O que se pode tocar; o primeiro que apanha o dedo ganha. */
    std::vector<Zone> zones(const app::Session& S) const {
        std::vector<Zone> z;
        if (open_ == Open::Menu || open_ == Open::List) {
            const Box m = menuBox(S);
            const Box in = m.inset(dp(4));
            for (int i = 0; i < menuRows(S); ++i) {
                Box r{in.x, in.y + static_cast<float>(i) * dp(kMenuRow) - (open_ == Open::List ? list_ : 0.f), in.w, dp(kMenuRow)};
                const float a = std::max(r.y, in.y), b = std::min(r.y + r.h, in.y + in.h);
                if (b <= a) continue;
                r.y = a; r.h = b - a;
                z.push_back(open_ == Open::Menu ? Zone{r, static_cast<Act>(static_cast<int>(Act::New) + i)} : Zone{r, Act::Row, i});
            }
            z.push_back({m, Act::Card});
        }
        if (open_ == Open::Fade || open_ == Open::Volume || open_ == Open::Soft) z.push_back({sliderBox(), Act::Slider});
        if (open_ == Open::Ease) for (int i = 0; i < motion::kEases; ++i) z.push_back({rhythmBox(i), Act::Rhythm, i});
        for (int i = 0; i < kKeys; ++i) if (const Box b = keyBox(S, static_cast<Act>(i)); b.w > 0) z.push_back({b, static_cast<Act>(i)});
        const Box t = tape();
        const film::Film& f = reel_.film();
        film::Where w;
        if (live_ && film::find(f, reel_.chosen, &w)) {  // os keyframes do pedaço; o mais perto do dedo é o que conta (press)
            const film::Piece& p = f.lanes[w.lane].pieces[w.at];
            const Box b = boxFor(f, w.lane, p);
            for (size_t i = 0; i < p.move.keys.size(); ++i) if (const int64_t at = film::timeOf(p, p.move.keys[i].at); shownKey(p, at)) if (const float y = std::max(b.y, t.y), d = std::min(b.y + b.h, t.y + t.h) - y; d > 0) z.push_back({Box{xOf(at) - dp(14), y, dp(28), d}, Act::Key, static_cast<int64_t>(i)});
        }
        if (!live_ && !reel_.playing() && film::find(f, reel_.chosen, &w)) {  // as pegas ficam de fora do pedaço, para se apanharem mesmo num curto
            const Box b = boxFor(f, w.lane, f.lanes[w.lane].pieces[w.at]);
            const float in = std::min(dp(8), b.w * 0.25f), out = dp(kGrip + 12);
            const float y = std::max(b.y - dp(1.5f), t.y), d = std::min(b.y + dp(kRow), t.y + t.h) - y;
            if (d > 0) { z.push_back({Box{b.x - out, y, out + in, d}, Act::Left}); z.push_back({Box{b.x + b.w - in, y, out + in, d}, Act::Right}); }
        }
        for (size_t l = 0; l < f.lanes.size(); ++l) for (const film::Piece& p : f.lanes[l].pieces) {
            const Box b = boxFor(f, l, p);
            if (b.x > t.x + t.w || b.x + b.w < t.x) continue;
            const float y = std::max(b.y, t.y), d = std::min(b.y + b.h, t.y + t.h) - y;
            if (d > 0) z.push_back({Box{b.x, y, b.w, d}, Act::Piece, p.id});
        }
        z.push_back({panel(), Act::Tape});
        z.push_back({stage(), Act::Stage});
        return z;
    }

    // ---------- o que os dedos fazem ----------
    void release() { fingers_.clear(); mode_ = Mode::Idle; act_ = Act::None; actId_ = 0; roamed_ = told_ = many_ = false; hint_ = {}; }
    void press(app::Session& S, float x, float y, int64_t t) {
        act_ = Act::None; actId_ = 0;
        for (const Zone& z : zones(S)) if (z.box.has(x, y)) { act_ = z.act; actId_ = z.id; break; }
        mode_ = Mode::Idle;
        roamed_ = told_ = many_ = false;
        t0_ = lastT_ = t; lastX_ = x; speed_ = 0.f;
        const bool menu = open_ == Open::Menu || open_ == Open::List;
        if (menu && act_ != Act::Card && act_ != Act::Row && (act_ < Act::New || act_ > Act::Sound)) { open_ = Open::None; act_ = Act::Card; return; }  // tocar fora fecha, sem mexer em nada
        if (act_ == Act::Key) {
            float gap = 1e9f;
            for (const Zone& z : zones(S)) if (z.act == Act::Key && z.box.has(x, y)) if (const float d = std::fabs(z.box.x + z.box.w * 0.5f - x); d < gap) { gap = d; actId_ = z.id; }
        }
        middle_[0] = static_cast<float>(S.field().fw) * 0.5f; middle_[1] = static_cast<float>(S.field().fh) * 0.5f;
        near_ = film::kRate / (2 * film::smooth(S.fps()));
        if (open_ == Open::Soft && act_ != Act::Slider && act_ != Act::Play) open_ = Open::None;  // já se passou a outra coisa
        if ((open_ == Open::Fade || open_ == Open::Volume || open_ == Open::Ease) && act_ != Act::Slider && act_ != Act::Rhythm) {
            const bool same = act_ == (open_ == Open::Fade ? Act::Fade : open_ == Open::Ease ? Act::Ease : Act::Volume);
            open_ = Open::None;
            if (same) act_ = Act::Card;
        }
        if (act_ == Act::Slider && !(armed_ && open_ == Open::Fade)) {
            if (open_ == Open::Soft) reel_.play(S, false, t); else if (live_) aim();
            mode_ = Mode::Slide;
            slide(x);
        }
        if (act_ == Act::Tape || act_ == Act::Piece || act_ == Act::Left || act_ == Act::Right || act_ == Act::Key) if (reel_.playing()) { reel_.play(S, false, t); if (act_ != Act::Piece) act_ = Act::Tape; }
        base_ = reel_.needle();
        rollFrom_ = act_ == Act::Row ? list_ : roll_;
    }
    /** Outro dedo: na fita estica o tempo; no filme cresce e roda o pedaço (se não era só um toque para desfazer). */
    void second(app::Session& S) {
        many_ = true;
        if (mode_ == Mode::Take) { hold(); return; }
        if (mode_ == Mode::Trim || mode_ == Mode::Carry || mode_ == Mode::Key) { reel_.end(S, false); hint_ = {}; mode_ = Mode::Idle; act_ = Act::Card; return; }
        if (mode_ == Mode::Shape) { reel_.end(S, true); mode_ = Mode::Idle; }
        if (fingers_.size() != 2) { mode_ = Mode::Idle; return; }
        if (act_ == Act::Tape || act_ == Act::Piece || act_ == Act::Left || act_ == Act::Right || act_ == Act::Key) { mode_ = Mode::Zoom; span_ = std::max(dp(24), spread()); was_ = pps_; }
    }
    float spread() const { const auto a = fingers_.begin(); return std::fabs(a->second.x - std::next(a)->second.x); }

    void drag(app::Session& S, int id, int64_t t) {
        const Finger& f = fingers_[id];
        if (mode_ == Mode::Take) return;  // conta o que se vê a cada imagem (sample)
        if (mode_ == Mode::Zoom) {
            if (fingers_.size() == 2) pps_ = std::max(4.f, std::min(720.f, was_ * std::max(dp(24), spread()) / span_));
            return;
        }
        if (fingers_.size() == 2 && act_ == Act::Stage) {
            if (mode_ != Mode::Shape) { if (rec_.pending() || !(armed_ ? take(S, t, false) : grab(S))) return; }
            if (mode_ == Mode::Shape) shape(S);
            return;
        }
        if (fingers_.size() != 1) return;
        const float dx = f.x - f.x0, dy = f.y - f.y0;
        if (!roamed_) {
            if (std::hypot(dx, dy) <= dp(8)) return;
            roamed_ = true;
            if (mode_ == Mode::Idle && !told_ && !many_) {
                if (act_ == Act::Left || act_ == Act::Right) { mode_ = Mode::Trim; hint_ = {}; }
                else if (act_ == Act::Key) mode_ = Mode::Key;
                else if (act_ == Act::Tape || act_ == Act::Piece) mode_ = std::fabs(dy) > std::fabs(dx) * 1.5f && mostRoll() > 0.f ? Mode::Roll : Mode::Scroll;
                else if (act_ == Act::Row) mode_ = Mode::Roll;
                else if (act_ == Act::Stage) { if (armed_) take(S, t, false); else grab(S); }
                else if (act_ == Act::Slider) take(S, t, true);  // a gravar: a transparência também
                skip_ = mode_ == Mode::Scroll ? dx : 0.f;
                if (mode_ == Mode::Trim) if (const film::Piece* p = reel_.picked()) { from_ = reel_.needle(); grip_ = f.x0 - xOf(act_ == Act::Left ? p->start : p->end()); }
            }
        }
        switch (mode_) {
            case Mode::Scroll: {
                const int64_t was = sound::frameAt(reel_.needle(), S.fps());
                reel_.seek(base_ - static_cast<int64_t>(static_cast<double>(dx - skip_) / perSample()));
                if (t > lastT_) { speed_ = speed_ * 0.6f + 0.4f * (f.x - lastX_) / static_cast<float>(t - lastT_); lastT_ = t; lastX_ = f.x; }
                if (sound::frameAt(reel_.needle(), S.fps()) != was) S.sound().snip(reel_.needle(), film::kRate / 12);
                break;
            }
            case Mode::Roll: {
                const float most = act_ == Act::Row ? std::max(0.f, static_cast<float>(menuRows(S)) * dp(kMenuRow) + dp(8) - menuBox(S).h) : mostRoll();
                (act_ == Act::Row ? list_ : roll_) = std::max(0.f, std::min(most, rollFrom_ - dy));
                break;
            }
            case Mode::Shape: shape(S); break;
            case Mode::Slide: slide(f.x); break;
            case Mode::Trim: case Mode::Carry: follow(); break;
            case Mode::Key: slideKey(S, f.x); break;
            default: break;
        }
    }

    /** Segurou-se num pedaço: vai com o dedo. */
    void lift(app::Session& S) {
        if (act_ == Act::Piece) reel_.chosen = actId_;
        const film::Piece* p = reel_.picked();
        if (!p) return;
        reel_.end(S, true);
        open_ = Open::None;
        mode_ = Mode::Carry;
        roamed_ = true;
        carry_ = timeAt(fingers_.begin()->second.x) - p->start;
        follow();
    }
    /** O pedaço que se apara ou se leva, onde o dedo está agora. */
    void follow() {
        const Finger& f = fingers_.begin()->second;
        const int64_t near = static_cast<int64_t>(static_cast<double>(dp(8)) / perSample()), id = reel_.chosen;
        const film::Film& was = reel_.before();
        hint_ = {};
        const auto stick = [&](int64_t t, int64_t needle) { const int64_t s = film::snap(was, t, near, needle, id); if (s != t) hint_ = {true, s}; return s; };
        if (mode_ == Mode::Trim) {
            film::Where w;
            if (!film::find(was, id, &w)) return;
            const bool left = act_ == Act::Left;
            const int64_t at = stick(from_ + static_cast<int64_t>(static_cast<double>(f.x - grip_ - w_ * 0.5f) / perSample()), from_), long_ = was.lanes[w.lane].pieces[w.at].length;
            reel_.preview([&](film::Film& m) { return film::trim(m, id, left, at); });
            // na principal o princípio do pedaço não sai do sítio: anda a fita, para a ponta ir com o dedo
            const int64_t by = left && w.lane == 0 ? long_ - reel_.picked()->length : 0;
            reel_.place(from_ - by);
            hint_.at -= by;
            return;
        }
        const film::Piece* p = reel_.picked();
        if (!p) return;
        int64_t start = std::max<int64_t>(0, timeAt(f.x) - carry_);
        const int64_t a = stick(start, reel_.needle()), b = stick(start + p->length, reel_.needle()) - p->length;
        const int64_t best = a != start && (b == start || std::llabs(a - start) <= std::llabs(b - start)) ? a : b;
        hint_ = best != start && best >= 0 ? Hint{true, best == a ? a : best + p->length} : Hint{};
        if (best >= 0) start = best;
        const size_t lane = laneAt(was, f.y);
        reel_.preview([&](film::Film& m) {
            size_t to = lane;
            if (p->kind == film::Sound && !m.lanes[to].sound) for (to = 0; to < m.lanes.size() && !m.lanes[to].sound;) ++to;
            if (p->kind != film::Sound && m.lanes[to].sound) to = 0;
            if (to >= m.lanes.size()) return false;
            return film::move(m, id, to, start);
        });
        if (film::Where w; film::find(reel_.film(), id, &w) && w.lane == 0) hint_ = {};  // na principal encaixa entre os outros
    }

    // ---------- mexer no filme ----------
    /** Pega no pedaço escolhido, se ele se vê agora. */
    bool grab(app::Session& S) {
        const film::Piece* p = reel_.picked();
        mode_ = Mode::Idle;
        if (!p || reel_.playing() || p->kind == film::Sound || eye() < p->start || eye() >= p->end()) return false;
        if (live_) aim();
        from0_ = *p;
        eye_ = eye();
        for (auto& f : fingers_) { f.second.x0 = f.second.x; f.second.y0 = f.second.y; }
        view_ = view(S);
        mode_ = Mode::Shape;
        roamed_ = true;
        open_ = Open::None;
        return true;
    }
    /**
     * O que os dedos fizeram desde que pegaram no pedaço, como transformação do filme, aplicado ao que se via dele nesse instante. A marcar o
     * movimento, fica no keyframe da agulha; senão, vai o pedaço inteiro, com os keyframes que tiver.
     */
    void shape(app::Session& S) {
        const float cx = static_cast<float>(S.field().fw) * 0.5f, cy = static_cast<float>(S.field().fh) * 0.5f, k = 1.f / view_.scale;
        const motion::Pose was = film::poseAt(from0_, eye_);
        const motion::Motion* m = live_ && reel_.held() ? now() : nullptr;
        const int at = m ? m->find(tick_) : -1;
        float turn = 0.f;
        Xform by = reach(was, at >= 0 ? m->keys[static_cast<size_t>(at)].pose.angle : was.angle, true, &turn);
        held_ = {};
        float x, y;
        by.after(film::placeAt(from0_, eye_, cx, cy)).apply(cx, cy, &x, &y);
        const float near = dp(6) * k;  // agarra-se ao meio do filme
        if (std::fabs(x - cx) < near) { by.ox += cx - x; held_.x = true; }
        if (std::fabs(y - cy) < near) { by.oy += cy - y; held_.y = true; }
        if (live_) {
            mark([&](motion::Motion& q) { motion::put(q, tick_, motion::poseOf(by.after(motion::xform(was, q.px, q.py)), q.px, q.py, was.angle + turn, was.alpha)); }, cx, cy);
            return;
        }
        const int64_t id = reel_.chosen;
        reel_.preview([&](film::Film& f) { film::Piece* q = film::pieceOf(f, id); if (q) film::carry(*q, by, turn, cx, cy); return q != nullptr; });
    }
    /**
     * O que os dedos fizeram desde que pousaram, como transformação do filme, e quanto rodou ([turn]). [was]: a pose de onde se partiu; [seen]: o ângulo
     * que ela já leva (dá as voltas que se derem); [stick]: agarra-se aos ângulos direitos.
     */
    Xform reach(const motion::Pose& was, float seen, bool stick, float* turned) const {
        const float k = 1.f / view_.scale;
        float& turn = *turned;
        turn = 0.f;
        const Finger& a = fingers_.begin()->second;
        if (fingers_.size() == 1) return Xform::shift((a.x - a.x0) * k, (a.y - a.y0) * k);
        const Finger& b = std::next(fingers_.begin())->second;
        const float ux = b.x0 - a.x0, uy = b.y0 - a.y0, vx = b.x - a.x, vy = b.y - a.y, size = from0_.base.scale * was.scale, angle = from0_.base.angle + was.angle;
        const float grow = std::max(0.05f, std::min(20.f, size * std::max(dp(8), std::hypot(vx, vy)) / std::max(dp(8), std::hypot(ux, uy)))) / size;
        turn = std::remainder(std::atan2(vy, vx) - std::atan2(uy, ux), 6.2831853f);
        if (live_) turn += 6.2831853f * std::round((seen - was.angle - turn) / 6.2831853f);
        const float quarter = std::round((angle + turn) / 1.5707963f) * 1.5707963f;
        if (stick && std::fabs(angle + turn - quarter) < 0.05f) turn = quarter - angle;
        float mx, my, nx, ny;  // o ponto do pedaço que estava entre os dedos continua entre os dedos
        view_.invert((a.x0 + b.x0) * 0.5f, (a.y0 + b.y0) * 0.5f, &mx, &my);
        view_.invert((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f, &nx, &ny);
        Xform by = Xform::around(mx, my, grow, turn);
        by.ox += nx - mx; by.oy += ny - my;
        return by;
    }

    // ---------- gravar o gesto ----------
    /** O que se está a gravar, e o que se gravou por último (para o cursor Suavizar). */
    struct Took {
        int64_t piece = 0;
        bool fade = false;             // só a transparência
        bool spun = false;             // já houve dois dedos: o tamanho e o ângulo também são os do gesto
        motion::Motion before;         // o movimento que havia
        std::vector<motion::Key> all;  // uma pose por instante
        double last = 0.;              // a imagem mais recente: a hora certa dela, em instantes, e a pose
        motion::Pose pose;
        motion::Pose was;              // de onde partiram os dedos que estão pousados
        float size = 1.f, slack = 1.f;
    };
    /** Os dedos que estão pousados passam a contar a partir daqui. */
    void hold() {
        for (auto& f : fingers_) { f.second.x0 = f.second.x; f.second.y0 = f.second.y; }
        took_.was = took_.pose;
    }
    /** Começa: o filme corre a partir da agulha enquanto houver um dedo pousado. */
    bool take(app::Session& S, int64_t t, bool fade) {
        const film::Piece* p = reel_.picked();
        if (!armed_ || !p || reel_.playing() || !inside()) return false;
        if (film::tickAt(*p, p->end() - 1) <= film::tickAt(*p, reel_.shown())) return false;  // já não há filme à frente
        reel_.end(S, true);
        from0_ = *p;
        view_ = view(S);
        took_ = {};
        took_.piece = p->id;
        took_.fade = fade;
        took_.before = p->move;
        if (took_.before.empty()) { took_.before.px = middle_[0] + p->base.dx; took_.before.py = middle_[1] + p->base.dy; }
        const float w = middle_[0] * 2.f, h = middle_[1] * 2.f;
        took_.size = std::hypot(w, h) * 0.5f * p->base.scale;
        took_.slack = std::min(w, h) * 0.004f;
        const int32_t at = film::tickAt(*p, reel_.shown());
        took_.all.push_back({at, motion::at(took_.before, static_cast<float>(at)), motion::Linear});
        took_.last = at;
        took_.pose = took_.all.back().pose;
        reel_.play(S, true, t);
        if (!reel_.playing()) return false;
        hold();
        if (!fade) open_ = Open::None;
        roamed_ = true;
        mode_ = Mode::Take;
        return true;
    }
    /** Onde os dedos estão nesta imagem. */
    void sample(app::Session& S, int64_t t) {
        const film::Piece* p = reel_.picked();
        if (!p || p->id != took_.piece || fingers_.empty()) { finish(S, t, true); mode_ = Mode::Idle; return; }
        const int64_t seen = std::min(reel_.needle(), p->end() - 1);
        const double at = static_cast<double>(film::sourceAt(*p, seen)) / static_cast<double>(film::kStep);
        if (at <= took_.all.front().at) {
            if (!took_.fade) hold();  // o filme ainda não andou: o que o dedo já fez não conta, senão o pedaço dava um salto
        } else if (at > took_.last) {
            motion::Pose pose = motion::at(took_.before, static_cast<float>(at));
            if (took_.fade) pose.alpha = static_cast<float>(valueAt(fingers_.begin()->second.x)) / 100.f;
            else {
                float turn = 0.f;
                const Xform by = reach(took_.was, took_.pose.angle, false, &turn);
                const motion::Motion& m = took_.before;
                const motion::Pose now = motion::poseOf(by.after(motion::xform(took_.was, m.px, m.py)), m.px, m.py, took_.was.angle + turn, pose.alpha);
                took_.spun = took_.spun || fingers_.size() > 1;
                pose.dx = now.dx; pose.dy = now.dy;
                if (took_.spun) { pose.scale = now.scale; pose.angle = now.angle; }
            }
            // as imagens não caem em instantes certos: guarda-se onde o dedo ia no instante, e não na imagem a seguir, senão o gesto sai aos soluços
            if (const int32_t tick = static_cast<int32_t>(std::floor(at)); tick > took_.all.back().at)
                took_.all.push_back({tick, motion::between(took_.pose, pose, static_cast<float>((tick - took_.last) / (at - took_.last))), motion::Linear});
            took_.last = at;
            took_.pose = pose;
            const std::vector<motion::Key> all = whole(*p, seen);
            show([&](motion::Motion& m) { motion::replace(m, all); }, false);
        }
        if (!reel_.playing() || reel_.needle() >= p->end()) { finish(S, t, true); mode_ = Mode::Idle; act_ = Act::Card; many_ = true; }  // acabou o pedaço
    }
    /** Tudo o que se gravou, até à imagem mais recente. */
    std::vector<motion::Key> whole(const film::Piece& p, int64_t seen) const {
        std::vector<motion::Key> v = took_.all;
        if (const int32_t next = film::tickAt(p, seen); next > v.back().at) v.push_back({next, took_.pose, motion::Linear});
        return v;
    }
    /** O movimento que havia, com o gesto posto por [how]. */
    void show(const std::function<void(motion::Motion&)>& how, bool same) {
        reel_.preview([&](film::Film& f) {
            film::Piece* q = film::pieceOf(f, took_.piece);
            if (!q) return false;
            q->move = took_.before;
            how(q->move);
            return true;
        }, same);
    }
    void settle(bool same) { show([&](motion::Motion& m) { motion::record(m, took_.all, soft_, took_.size, took_.slack); }, same); }
    /** Levantou-se o dedo: o gesto fica com poucos keyframes, num só passo de desfazer. Voltar a arrastar continua daqui. */
    void finish(app::Session& S, int64_t t, bool keep) {
        if (mode_ != Mode::Take) return;
        mode_ = Mode::Idle;
        reel_.play(S, false, t);
        if (const film::Piece* p = reel_.piece(took_.piece); p && !took_.all.empty()) took_.all = whole(*p, std::min(reel_.needle(), p->end() - 1));
        keep = keep && took_.all.size() > 1;
        if (keep) settle(false);
        reel_.end(S, keep);
        if (!keep) replay();
        else if (const film::Piece* p = reel_.piece(took_.piece)) { reel_.seek(std::min(reel_.needle(), p->end() - 1)); open_ = Open::Soft; }
    }
    /** A agulha volta a onde se começou a gravar. */
    void replay() { if (const film::Piece* p = reel_.piece(took_.piece); p && !took_.all.empty()) reel_.seek(std::max(p->start, film::timeOf(*p, took_.all.front().at))); }

    // ---------- marcar o movimento ----------
    const motion::Motion* now() const { const film::Piece* p = reel_.picked(); return p ? &p->move : nullptr; }
    /** A agulha está em cima do pedaço escolhido? */
    bool inside() const { const film::Piece* p = reel_.picked(); return p && film::holds(*p, reel_.shown()); }
    /** Um keyframe em [at] vê-se na fita? O que está mesmo no fim do pedaço também. */
    static bool shownKey(const film::Piece& p, int64_t at) { return at >= p.start && at <= p.end(); }
    /** Como se anda no troço em que a agulha está; -1 = ainda não há dois keyframes. */
    int easeNow() const {
        const film::Piece* p = reel_.picked();
        const int i = p && inside() ? p->move.segment(film::tickAt(*p, reel_.shown())) : -1;
        return i < 0 ? -1 : p->move.keys[static_cast<size_t>(i)].ease;
    }
    /** Põe a agulha no keyframe em que se vai mexer: o que está debaixo dela, ou um novo. */
    void aim() {
        const film::Piece* p = reel_.picked();
        if (!p) return;
        const int i = film::keyNear(*p, reel_.shown(), near_);
        tick_ = i >= 0 ? p->move.keys[static_cast<size_t>(i)].at : film::tickAt(*p, reel_.shown());
        reel_.seek(std::max(p->start, std::min(p->end() - 1, film::timeOf(*p, tick_))));
    }
    /** Muda os keyframes do pedaço escolhido. O primeiro de todos marca-se sozinho onde se estava ao entrar: basta andar com a agulha e mexer. */
    void mark(const std::function<void(motion::Motion&)>& how, float cx, float cy, bool start = true) {
        const int64_t id = reel_.chosen;
        reel_.preview([&](film::Film& f) {
            film::Piece* q = film::pieceOf(f, id);
            if (!q) return false;
            if (q->move.empty()) {
                q->move.px = cx + q->base.dx; q->move.py = cy + q->base.dy;
                if (start && came_ != tick_) motion::put(q->move, came_, {});
            }
            how(q->move);
            return true;
        });
    }
    void begin() {
        const film::Piece* p = reel_.picked();
        if (!p) return;
        if (!film::holds(*p, reel_.shown())) reel_.seek(reel_.needle() < p->start ? p->start : p->end() - 1);
        open_ = Open::None;
        live_ = true;
        armed_ = false;
        aim();
        came_ = tick_;
        reveal();
    }
    /** O keyframe que se leva pela fita: anda de frame em frame e não passa pelos vizinhos. */
    void slideKey(app::Session& S, float x) {
        const int64_t id = reel_.chosen;
        const int i = static_cast<int>(actId_);
        reel_.preview([&](film::Film& f) {
            film::Piece* q = film::pieceOf(f, id);
            if (!q || static_cast<size_t>(i) >= q->move.keys.size()) return false;
            const int64_t at = std::max(q->start, std::min(q->end() - 1, timeAt(x)));
            motion::slide(q->move, i, film::tickAt(*q, std::max(q->start, sound::atFrame(sound::frameAt(at, S.fps()), S.fps()))));
            return true;
        });
    }
    void jump(int i) {
        const film::Piece* p = reel_.picked();
        if (p && i >= 0 && static_cast<size_t>(i) < p->move.keys.size()) reel_.seek(std::max(p->start, std::min(p->end() - 1, film::timeOf(*p, p->move.keys[static_cast<size_t>(i)].at))));
    }
    Box rhythmBox(int i) const {
        const float each = std::min(dp(56), (w_ - dp(8)) / motion::kEases), x = std::round((w_ - each * motion::kEases) * 0.5f);
        return Box{x + static_cast<float>(i) * each, sliderBox().y - dp(5), each, dp(45)};
    }
    /** Onde começa o traço do cursor: Suavizar leva o nome, os outros dois já o dizem no botão aceso. */
    float sliderLeft() const { return dp(16) + (open_ == Open::Soft ? font_.width(tr("Suavizar"), dp(theme::kText)) + dp(14) : 0.f); }
    int valueAt(float x) const {
        const Box b = sliderBox();
        return static_cast<int>(std::lround(std::max(0.f, std::min(1.f, (x - b.x - sliderLeft()) / (b.w - sliderLeft() - dp(64)))) * (open_ == Open::Volume ? 200.f : 100.f)));
    }
    void slide(float x) {
        const bool fade = open_ == Open::Fade;
        const int v = valueAt(x);
        if (open_ == Open::Soft) { soft_ = static_cast<float>(v) / 100.f; settle(true); return; }
        const int64_t id = reel_.chosen;
        if (live_) {
            const film::Piece* p = reel_.picked();
            if (!p || !inside()) return;
            const motion::Pose at = film::poseAt(*p, reel_.shown());
            mark([&](motion::Motion& m) { motion::Pose q = at; q.alpha = static_cast<float>(v) / 100.f; motion::put(m, tick_, q); }, middle_[0], middle_[1]);
            return;
        }
        reel_.preview([&](film::Film& f) { film::Piece* q = film::pieceOf(f, id); if (q) (fade ? q->opacity : q->volume) = !fade && std::abs(v - 100) < 5 ? 100 : v; return q != nullptr; });
    }
    /** O pedaço de cima que está neste ponto do ecrã. */
    int64_t under(app::Session& S, float x, float y) const {
        const film::Scene c = scene(S);
        for (size_t i = c.parts.size(); i-- > 0;) {
            float u, v;
            c.parts[i].frame.invert(x, y, &u, &v);
            if (u >= 0 && v >= 0 && u < c.w && v < c.h) return c.parts[i].piece;
        }
        return 0;
    }

    void tap(app::Session& S, float x, float y, int64_t t) {
        Act now = Act::None;
        int64_t id = 0;
        for (const Zone& z : zones(S)) if (z.box.has(x, y)) { now = z.act; id = z.id; break; }
        if (act_ == Act::Left || act_ == Act::Right) {  // um toque na pega vale o que está por baixo dela
            for (const Zone& z : zones(S)) if ((z.act == Act::Piece || z.act == Act::Tape) && z.box.has(x, y)) { act_ = now = z.act; id = z.id; break; }
        } else if (now != act_ || id != actId_) return;
        const int i = static_cast<int>(act_);
        if (i >= 0 && i < kKeys && !can(act_)) return;
        switch (act_) {
            case Act::Back: ask_ = Ask::Leave; break;
            case Act::Undo: reel_.undo(S); break;
            case Act::Redo: reel_.redo(S); break;
            case Act::Play: 
                if (open_ == Open::Soft && !reel_.playing()) replay();  // acabou-se de gravar: vê-se o que ficou
                else if (open_ != Open::Soft) open_ = Open::None;
                reel_.play(S, !reel_.playing(), t);
                break;
            case Act::Add: reel_.play(S, false, t); open_ = Open::Menu; break;
            case Act::Draw: ask_ = Ask::Draw; break;
            case Act::Cut: reel_.cut(S); break;
            case Act::Twice: reel_.twice(S); reveal(); break;
            case Act::Lift: reel_.lift(S); reveal(); break;
            case Act::Fade: open_ = Open::Fade; break;
            case Act::Volume: open_ = Open::Volume; break;
            case Act::Voice: reel_.part(S); reveal(); break;
            case Act::Reset: reel_.edit(S, [&](film::Film& f) {
                film::Piece* p = film::pieceOf(f, reel_.chosen);
                if (!p) return false;
                Xform home = Xform::around(middle_[0], middle_[1], p->base.scale, p->base.angle);
                home.ox += p->base.dx; home.oy += p->base.dy;
                if (!p->flip) film::carry(*p, home.inverse(), -p->base.angle, middle_[0], middle_[1]);
                p->base = {}; p->flip = false;
                return true;
            }); break;
            case Act::Export: reel_.play(S, false, t); ask_ = Ask::Export; break;
            case Act::Move: begin(); break;
            case Act::Done: live_ = false; break;
            case Act::Prev: case Act::Next: if (const film::Piece* p = reel_.picked()) jump(film::keyBeside(*p, reel_.needle(), act_ == Act::Next ? 1 : -1, near_)); break;
            case Act::Key: jump(static_cast<int>(id)); break;
            case Act::Mark: {
                aim();
                const film::Piece* p = reel_.picked();
                if (!p) break;
                const motion::Pose at = film::poseAt(*p, reel_.shown());
                mark([&](motion::Motion& m) { if (!motion::remove(m, tick_)) motion::put(m, tick_, at); }, middle_[0], middle_[1], false);
                reel_.end(S, true);
                break;
            }
            case Act::Record:
                armed_ = !armed_;
                if (armed_) note_ = tr("Arrasta na folha: grava enquanto mexes");
                break;
            case Act::Slider: if (armed_ && open_ == Open::Fade) { aim(); slide(x); reel_.end(S, true); } break;
            case Act::Ease: open_ = Open::Ease; break;
            case Act::Rhythm:
                open_ = Open::None;
                reel_.edit(S, [&](film::Film& f) {
                    film::Piece* p = film::pieceOf(f, reel_.chosen);
                    const int i = p ? p->move.segment(film::tickAt(*p, reel_.shown())) : -1;
                    if (i < 0) return false;
                    p->move.keys[static_cast<size_t>(i)].ease = static_cast<int32_t>(id);
                    return true;
                });
                break;
            case Act::Clear:
                if (const film::Piece* p = reel_.picked()) came_ = film::tickAt(*p, reel_.shown());
                reel_.edit(S, [&](film::Film& f) { film::Piece* p = film::pieceOf(f, reel_.chosen); if (p) p->move = {}; return p != nullptr; });
                break;
            case Act::Trash: reel_.erase(S); roll_ = std::min(roll_, mostRoll()); break;
            case Act::New: open_ = Open::None; if (const int64_t n = S.newAnimation(); n >= 0 && reel_.add(S, n)) ask_ = Ask::Draw; break;
            case Act::List: open_ = Open::List; list_ = 0.f; break;
            case Act::Picture: open_ = Open::None; ask_ = Ask::Picture; break;
            case Act::Sound: open_ = Open::None; ask_ = Ask::Sound; break;
            case Act::Row: { const auto v = all(S); open_ = Open::None; if (static_cast<size_t>(id) < v.size()) { reel_.add(S, v[static_cast<size_t>(id)]->number); reveal(); } break; }
            case Act::Piece:
                if (!live_) reel_.chosen = reel_.chosen == id ? 0 : id;
                else if (const film::Piece* p = reel_.piece(id); p && id != reel_.chosen && p->kind != film::Sound) { reel_.chosen = id; begin(); }
                break;
            case Act::Tape: if (!live_) reel_.chosen = 0; break;
            case Act::Stage: if (reel_.playing()) reel_.play(S, false, t); else if (!live_) { const int64_t p = under(S, x, y); reel_.chosen = p == reel_.chosen ? 0 : p; reveal(); } break;
            default: break;
        }
    }

    // ---------- pintar ----------
    /** À volta do pedaço escolhido, no filme, e as linhas do meio quando ele lá se agarra. */
    void frame(Painter& g, app::Session& S) const {
        const film::Piece* p = reel_.picked();
        if (!p || (reel_.playing() && mode_ != Mode::Take) || p->kind == film::Sound || eye() < p->start || eye() >= p->end()) return;
        const float w = static_cast<float>(S.field().fw), h = static_cast<float>(S.field().fh);
        const Xform v = view(S), X = v.after(film::placeAt(*p, eye(), w * 0.5f, h * 0.5f));
        const Box s = stage();
        g.clip(Box{s.x - dp(2), s.y - dp(2), s.w + dp(4), s.h + dp(4)});
        const float at[8] = {0, 0, w, 0, w, h, 0, h};
        float q[8];
        for (int i = 0; i < 4; ++i) X.apply(at[2 * i], at[2 * i + 1], &q[2 * i], &q[2 * i + 1]);
        for (int i = 0; i < 4; ++i) { const int j = (i + 1) % 4; g.capsule(q[2 * i], q[2 * i + 1], q[2 * j], q[2 * j + 1], dp(1.5f), theme::kBlue); }
        if (live_) path(g, *p, v, w * 0.5f, h * 0.5f);
        if (mode_ == Mode::Shape) {
            float ax, ay, bx, by;
            v.apply(0, 0, &ax, &ay); v.apply(w, h, &bx, &by);
            const float mx = (ax + bx) * 0.5f, my = (ay + by) * 0.5f;
            if (held_.x) g.capsule(mx, ay, mx, by, dp(1), theme::kBlue);
            if (held_.y) g.capsule(ax, my, bx, my, dp(1), theme::kBlue);
        }
        g.unclip();
    }
    /** Por onde passa o meio do pedaço: os pontos dizem a velocidade (juntos, devagar) e as bolas são os keyframes. */
    void path(Painter& g, const film::Piece& p, const Xform& v, float cx, float cy) const {
        const std::vector<motion::Key>& K = mode_ == Mode::Take ? took_.all : p.move.keys;  // a gravar, só o rasto do gesto
        if (K.size() < 2) return;
        Xform home = Xform::around(cx, cy, p.base.scale, p.base.angle, p.flip);
        home.ox += p.base.dx; home.oy += p.base.dy;
        const auto spot = [&](float at, float* x, float* y) { v.after(motion::xform(motion::at(p.move, at), p.move.px, p.move.py)).after(home).apply(cx, cy, x, y); };
        const float from = static_cast<float>(K.front().at), to = static_cast<float>(K.back().at);
        const int n = static_cast<int>(std::max(2.f, std::min(240.f, to - from)));
        std::vector<float> xy;
        for (int i = 0; i <= n; ++i) { float x, y; spot(from + (to - from) * static_cast<float>(i) / static_cast<float>(n), &x, &y); xy.push_back(x); xy.push_back(y); }
        for (const bool under : {true, false}) for (size_t i = 0; i + 3 < xy.size(); i += 2) g.capsule(xy[i], xy[i + 1], xy[i + 2], xy[i + 3], dp(under ? 2.2f : 1.f), under ? 0x66000000u : theme::kWhite);
        float wx = -1e9f, wy = -1e9f;
        for (size_t i = 0; i + 1 < xy.size(); i += 2) if (std::hypot(xy[i] - wx, xy[i + 1] - wy) >= dp(4)) { wx = xy[i]; wy = xy[i + 1]; g.capsule(wx, wy, wx, wy, dp(3.8f), 0x99000000u); g.capsule(wx, wy, wx, wy, dp(2.4f), theme::kWhite); }
        if (mode_ == Mode::Take) return;
        const int here = film::keyNear(p, reel_.shown(), near_);
        for (size_t i = 0; i < K.size(); ++i) {
            float x, y;
            spot(static_cast<float>(K[i].at), &x, &y);
            g.capsule(x, y, x, y, dp(10.0f), 0xCC202226u);
            g.capsule(x, y, x, y, dp(7.6f), static_cast<int>(i) == here ? theme::kBlue : theme::kWhite);
        }
    }
    /** Os keyframes por cima do pedaço, na fita. */
    void keys(Painter& g, const film::Piece& p, const Box& b, bool big) const {
        if (mode_ == Mode::Take && p.id == took_.piece) {  // o que já se gravou
            const float x = xOf(film::timeOf(p, took_.all.front().at));
            g.rrect(Box{x, b.y, std::max(0.f, w_ * 0.5f - x), b.h}, 0.f, (kRecord & 0xFFFFFFu) | 0x80000000u);
            return;
        }
        const int here = big ? film::keyNear(p, reel_.shown(), near_) : -1;
        const float y = big ? b.y + b.h * 0.5f : b.y + b.h - dp(6);
        for (size_t i = 0; i < p.move.keys.size(); ++i) {
            const int64_t at = film::timeOf(p, p.move.keys[i].at);
            if (!shownKey(p, at)) continue;
            const float x = xOf(at);
            const bool on = static_cast<int>(i) == here;
            moves::Bar::diamond(g, x, y, dp(big ? 8.5f : 4.5f), 0xFF202226u);
            moves::Bar::diamond(g, x, y, dp(big ? 6.f : 3.f), on ? theme::kBlue : theme::kWhite);
        }
    }
    void rhythm(Painter& g, const Back& card) const {
        for (int i = 0; i < motion::kEases; ++i) {
            const Box z = rhythmBox(i), b{z.x + dp(2), z.y, z.w - dp(4), z.h};
            const bool on = i == easeNow();
            card(g, b, dp(theme::kKey));
            if (on) g.rrect(b, dp(theme::kKey), theme::kAccent);
            if (act_ == Act::Rhythm && actId_ == i && !fingers_.empty()) g.rrect(b, dp(theme::kKey), theme::kPress);
            const uint32_t c = on ? theme::kDark : theme::kInk;
            moves::Bar::curve(g, i, Box{b.x, b.y + dp(4), b.w, dp(22)}, dp(19), c);
            g.text(font_, tr(motion::kEaseNames[i]), b.x + (b.w - font_.width(tr(motion::kEaseNames[i]), dp(9.5f))) * 0.5f, b.y + dp(37), dp(9.5f), c);
        }
    }
    static std::string clock(int64_t t) {
        char b[32];
        const int64_t tenth = t * 10 / film::kRate;
        std::snprintf(b, sizeof b, "%d:%02d,%d", static_cast<int>(tenth / 600), static_cast<int>(tenth / 10 % 60), static_cast<int>(tenth % 10));
        return b;
    }
    void time(Painter& g) const {
        const float ts = dp(theme::kText), ns = dp(theme::kNote);
        const std::string a = clock(reel_.needle()), b = " / " + clock(reel_.length());
        const float k = dp(kKey), base = panel().y - dp(8) - k;
        if (wide()) {
            const float x = dp(8 + kKey + 10), y = base + k * 0.5f + ts * 0.36f;
            g.text(font_, a, x, y, ts, theme::kStrong);
            g.text(font_, b, x + font_.width(a, ts), y, ns, theme::kSoft);
        } else {
            g.text(font_, a, dp(8 + 5 * (kKey + kGap) + 4), base + k * 0.5f + ts * 0.36f, ts, theme::kStrong);
        }
    }
    void ruler(Painter& g, const Box& p) const {
        static constexpr float kSteps[] = {0.1f, 0.2f, 0.5f, 1, 2, 5, 10, 15, 30, 60, 120, 300, 600, 1800, 3600};
        float step = kSteps[14];
        for (const float s : kSteps) if (s * pps_ >= 52.f) { step = s; break; }
        g.clip(Box{p.x + dp(4), p.y, p.w - dp(8), dp(kRuler)});
        const double left = std::max(0., static_cast<double>(timeAt(p.x)) / film::kRate), right = static_cast<double>(timeAt(p.x + p.w)) / film::kRate;
        const float ns = dp(9);
        for (int64_t i = static_cast<int64_t>(left / step); static_cast<double>(i) * step <= right; ++i) {
            const double at = static_cast<double>(i) * step;
            const float x = xOf(static_cast<int64_t>(at * film::kRate));
            char b[24];
            if (step < 1.f) std::snprintf(b, sizeof b, "%d,%d", static_cast<int>(at + 1e-3), static_cast<int>(std::lround(at * 10)) % 10);
            else if (at < 60) std::snprintf(b, sizeof b, "%d", static_cast<int>(at + 0.5));
            else std::snprintf(b, sizeof b, "%d:%02d", static_cast<int>(at + 0.5) / 60, static_cast<int>(at + 0.5) % 60);
            g.text(font_, b, x - font_.width(b, ns) * 0.5f, p.y + dp(12), ns, theme::kSoft);
            g.rect(Box{x, p.y + dp(16), std::max(1.f, dp(0.75f)), dp(3)}, theme::kDim);
        }
        g.unclip();
    }
    void needle(Painter& g, const Box& p) const {
        const float x = std::round(w_ * 0.5f);
        const uint32_t c = mode_ == Mode::Take ? kRecord : theme::kStrong;
        g.rrect(Box{x - dp(1), p.y + dp(3), dp(2), p.h - dp(5)}, dp(1), c);
        g.rrect(Box{x - dp(4), p.y + dp(1), dp(8), dp(5)}, dp(2), c);
        if (hint_.on) if (const float h = xOf(hint_.at); h > p.x && h < p.x + p.w) g.rect(Box{h - dp(0.75f), p.y + dp(kRuler), dp(1.5f), p.h - dp(kRuler + 2)}, theme::kBlue);
    }
    /** O desenho que representa a animação neste frame: o da camada mais acima que tenha alguma coisa. */
    static int64_t faceOf(const pdoc::Doc& doc, const pdoc::Animation& a, int64_t frame) {
        for (size_t i = a.layers.size(); i-- > 0;) {
            const pdoc::Layer& l = a.layers[i];
            const int64_t id = pdoc::Doc::opacityAt(l, frame) > 0 ? a.drawingAt(l, frame) : -1;
            const auto d = doc.drawings.find(id);
            if (id >= 0 && d != doc.drawings.end() && !d->second.strokes.empty()) return id;
        }
        return -1;
    }
    void lanes(Painter& g, app::Session& S, const Face& face) const {
        const Box t = tape();
        const film::Film& f = reel_.film();
        for (size_t l = 0; l < f.lanes.size(); ++l) {
            const float y = rowY(rowOf(f, l));
            if (y + dp(kLine) < t.y || y > t.y + t.h) continue;
            g.rect(Box{t.x + dp(4), y, t.w - dp(8), dp(kLine)}, theme::kTrack);
            for (const film::Piece& p : f.lanes[l].pieces) {
                const Box b = boxFor(f, l, p);
                if (b.x > t.x + t.w || b.x + b.w < t.x) continue;
                piece(g, S, p, b, face, mode_ == Mode::Carry && p.id == reel_.chosen ? 1 : 0);
            }
        }
        film::Where w;
        if ((reel_.playing() && mode_ != Mode::Take) || !film::find(f, reel_.chosen, &w)) return;
        const film::Piece& p = f.lanes[w.lane].pieces[w.at];
        const Box b = boxFor(f, w.lane, p);
        if (mode_ == Mode::Carry && !fingers_.empty()) {  // o que vai no dedo
            const Finger& q = fingers_.begin()->second;
            const Box c{xOf(timeAt(q.x) - carry_), q.y - dp(kLine) * 0.6f, b.w, dp(kLine)};
            piece(g, S, p, c, face, 0);
            g.border(c, 0.f, dp(2), theme::kBlue);
            return;
        }
        g.border(b, 0.f, dp(2), theme::kBlue);
        if (live_) { keys(g, p, b, true); return; }
        for (const float x : {b.x - dp(kGrip), b.x + b.w}) {  // as pegas, como as dos frames
            g.rrect(Box{x, b.y, dp(kGrip), b.h}, dp(5), theme::kBlue);
            for (int k = -1; k <= 1; k += 2) g.rrect(Box{x + dp(kGrip) * 0.5f + static_cast<float>(k) * dp(2) - dp(0.75f), b.y + b.h * 0.3f, dp(1.5f), b.h * 0.4f}, dp(0.75f), theme::kWhite);
        }
    }
    void piece(Painter& g, app::Session& S, const film::Piece& p, const Box& b, const Face& face, int ghost) const {
        const Box t = tape();
        const float x0 = std::max(b.x, t.x), x1 = std::min(b.x + b.w, t.x + t.w);
        if (x1 <= x0) return;
        if (ghost) { g.rect(Box{x0, b.y, x1 - x0, b.h}, theme::kTintOn); return; }
        const double per = perSample();
        if (p.kind == film::Sound) {
            g.rect(Box{x0, b.y, x1 - x0, b.h}, (theme::kBlue & 0xFFFFFFu) | 0x80000000u);
            if (const auto pcm = S.sound().pcm(p.source); pcm && pcm->ready() > 0) {
                const float step = dp(2), mid = b.y + b.h * 0.5f, tall = b.h * 0.5f - dp(2.5f);
                const double each = static_cast<double>(step) / per;
                for (int64_t k = std::max<int64_t>(0, static_cast<int64_t>((x0 - b.x) / step)); ; ++k) {
                    const float x = b.x + static_cast<float>(k) * step;
                    if (x >= x1) break;
                    const int64_t a = p.from + static_cast<int64_t>(static_cast<double>(k) * each);
                    const float h = static_cast<float>(pcm->peak(a, a + static_cast<int64_t>(each))) * static_cast<float>(p.volume) / 100.f / 255.f, half = std::max(dp(0.5f), std::min(1.f, h) * tall);
                    g.rect(Box{x, mid - half, dp(1.3f), 2 * half}, 0xF0F1F2F5u);
                }
            }
            return;
        }
        g.rect(Box{x0, b.y, x1 - x0, b.h}, theme::kWhite);
        const bool filmed = p.kind == film::Video;
        const pdoc::Animation* a = filmed ? nullptr : S.document().animation(p.source);
        if (!a && !filmed) return;
        const float cell = std::max(dp(12), b.h * static_cast<float>(filmed ? std::max(1, p.video.w) : S.field().fw) / static_cast<float>(std::max(1, filmed ? p.video.h : S.field().fh)));
        const Box in{t.x, std::max(t.y, b.y), t.w, std::min(t.y + t.h, b.y + b.h) - std::max(t.y, b.y)};
        if (in.h <= 0) return;
        for (int64_t k = static_cast<int64_t>((x0 - b.x) / cell); ; ++k) {
            const float x = b.x + static_cast<float>(k) * cell;
            if (x >= x1) break;
            const int64_t at = p.start + static_cast<int64_t>(static_cast<double>(static_cast<float>(k) * cell) / per);
            if (filmed) {
                int w = 0, h = 0;
                const std::vector<uint8_t>* px = clip::stills().at(clip::booth().folder + clip::nameOf(p.source), film::microseconds(film::sourceAt(p, std::min(at, p.end() - 1))), &w, &h);
                if (!px) continue;
                const float r = std::min(x + cell, x1);
                g.clip(Box{std::max(x, x0), in.y, r - std::max(x, x0), in.h});
                g.thumbnail(*px, w, h, Box{x, b.y, cell, b.h}, 0.f);
                continue;
            }
            const int64_t id = faceOf(S.document(), *a, film::frameOf(p, *a, S.fps(), std::min(at, p.end() - 1)));
            if (id < 0) continue;
            const thumbs::Thumb& m = face(S, id);
            if (m.empty) continue;
            const float r = std::min(x + cell, x1);
            g.clip(Box{std::max(x, x0), in.y, r - std::max(x, x0), in.h});
            g.thumbnail(m.px, m.w, m.h, Box{x, b.y, cell, b.h}, 0.f);
        }
        g.clip(t);
        if (b.w > dp(6)) g.border(b, 0.f, dp(1), theme::kCell);
        if (!p.move.empty() && !(live_ && p.id == reel_.chosen)) keys(g, p, b, false);
    }
    void key(Painter& g, const app::Session& S, Act a) const {
        const Box b = keyBox(S, a);
        if (b.w <= 0) return;
        const bool main = a == Act::Add, on = (a == Act::Fade && open_ == Open::Fade) || (a == Act::Volume && open_ == Open::Volume) || (a == Act::Ease && open_ == Open::Ease) || a == Act::Done || (a == Act::Record && armed_) || (a == Act::Mark && inside() && film::keyNear(*reel_.picked(), reel_.shown(), near_) >= 0);
        g.rrect(b, dp(theme::kKey), theme::kBar);
        if (main || on) g.rrect(b, dp(theme::kKey), main ? theme::kBlue : a == Act::Record ? kRecord : theme::kAccent);
        if (act_ == a && !fingers_.empty() && !roamed_) g.rrect(b, dp(theme::kKey), theme::kPress);
        const uint32_t c = !can(a) ? theme::kDim : main ? theme::kWhite : on ? theme::kDark : theme::kInk;
        const float s = dp(18), cx = b.x + b.w * 0.5f, cy = b.y + b.h * 0.5f, w = dp(1.8f);
        const film::Piece* p = reel_.picked();
        switch (a) {
            case Act::Back: g.line(cx + dp(3), cy - dp(6), cx - dp(3), cy, w, c); g.line(cx - dp(3), cy, cx + dp(3), cy + dp(6), w, c); break;
            case Act::Undo: glyph(g, Tool::Undo, b, s, d_, c); break;
            case Act::Redo: glyph(g, Tool::Redo, b, s, d_, c); break;
            case Act::Play: glyph(g, Tool::Play, b, dp(22), d_, c, reel_.playing()); break;
            case Act::Add: glyph(g, Tool::AddFrame, b, dp(22), d_, c); break;
            case Act::Draw: glyph(g, Tool::Brush, b, s, d_, c); break;
            case Act::Export: sign(g, Sign::Out, b, s, c); break;
            case Act::Done: sign(g, Sign::Check, b, s, c); break;
            case Act::Clear: sign(g, Sign::Trash, b, s, c); break;
            case Act::Ease: moves::Bar::curve(g, std::max(0, easeNow()), b, dp(17), c); break;
            case Act::Move:  // de um keyframe a outro, por um caminho
                moves::Bar::diamond(g, cx - dp(6), cy + dp(5), dp(3.6f), c);
                moves::Bar::diamond(g, cx + dp(6), cy - dp(5), dp(3.6f), c);
                for (int k = -1; k <= 1; ++k) g.circle(cx + static_cast<float>(k) * dp(2.6f), cy - static_cast<float>(k) * dp(2.2f), dp(0.9f), c);
                break;
            case Act::Mark:
                moves::Bar::diamond(g, cx, cy, dp(8.5f), c);
                if (!on) { moves::Bar::diamond(g, cx, cy, dp(6.6f), theme::kBar); g.line(cx - dp(3), cy, cx + dp(3), cy, dp(1.5f), c); g.line(cx, cy - dp(3), cx, cy + dp(3), dp(1.5f), c); }
                break;
            case Act::Record: g.border(Box{cx - dp(8.5f), cy - dp(8.5f), dp(17), dp(17)}, dp(8.5f), dp(1.6f), on ? theme::kWhite : c); g.circle(cx, cy, dp(5), on ? theme::kWhite : can(a) ? kRecord : c); break;
            case Act::Prev: case Act::Next: {
                const float way = a == Act::Prev ? -1.f : 1.f, tip = cx + way * dp(8);
                moves::Bar::diamond(g, cx - way * dp(4), cy, dp(4.5f), c);
                g.line(tip - way * dp(4), cy - dp(4.5f), tip, cy, w, c);
                g.line(tip - way * dp(4), cy + dp(4.5f), tip, cy, w, c);
                break;
            }
            case Act::Cut: sign(g, Sign::Split, b, s, c); break;
            case Act::Twice: sign(g, Sign::Twice, b, s, c); break;
            case Act::Lift: {  // o pedaço cheio é a faixa para onde vai
                const bool up = reel_.onMain();
                for (const bool high : {true, false}) {
                    const Box r{cx - dp(high ? 3 : 8), cy + dp(high ? -8 : 1.5f), dp(11), dp(6.5f)};
                    if (high == up) g.rrect(r, dp(1.5f), c); else g.border(r, dp(1.5f), dp(1.4f), c);
                }
                break;
            }
            case Act::Fade: {  // metade cheia, metade a desaparecer
                const float r = dp(8);
                g.border(Box{cx - r, cy - r, 2 * r, 2 * r}, r, dp(1.5f), c);
                g.clip(Box{cx - r, cy - r, r, 2 * r});
                g.circle(cx, cy, r, c);
                g.unclip();
                break;
            }
            case Act::Volume: sign(g, p && p->volume == 0 ? Sign::Muted : Sign::Speaker, b, s, c); break;
            case Act::Voice:  // a nota a sair para baixo
                sign(g, Sign::Music, Box{b.x, b.y - dp(3), b.w, b.h}, dp(15), c);
                g.line(cx - dp(8), cy + dp(9), cx + dp(8), cy + dp(9), w, c);
                break;
            case Act::Reset: sign(g, Sign::Reset, b, s, c); break;
            case Act::Trash: sign(g, Sign::Trash, b, s, c); break;
            default: break;
        }
    }
    void slider(Painter& g, const Back& card) const {
        const film::Piece* p = reel_.picked();
        if (!p) return;
        const bool fade = open_ == Open::Fade;
        const Box b = sliderBox();
        card(g, b, dp(theme::kPanel));
        const bool soft = open_ == Open::Soft;
        const int v = soft ? static_cast<int>(std::lround(soft_ * 100.f)) : fade && live_ ? static_cast<int>(std::lround(film::poseAt(*p, eye()).alpha * 100.f)) : fade ? p->opacity : p->volume;
        const float x = b.x + sliderLeft(), w = b.w - sliderLeft() - dp(64), y = b.y + b.h * 0.5f, at = x + w * static_cast<float>(v) / (open_ == Open::Volume ? 200.f : 100.f), ts = dp(theme::kText);
        if (soft) g.text(font_, tr("Suavizar"), b.x + dp(16), y + ts * 0.36f, ts, theme::kInk);
        g.rrect(Box{x, y - dp(2), w, dp(4)}, dp(2), theme::kTintOn);
        g.rrect(Box{x, y - dp(2), at - x, dp(4)}, dp(2), theme::kBlue);
        g.circle(at, y, dp(8), theme::kStrong);
        const std::string n = std::to_string(v) + "%";
        g.text(font_, n, b.x + b.w - dp(14) - font_.width(n, ts), y + ts * 0.36f, ts, theme::kInk);
    }
    void menu(Painter& g, app::Session& S, const Back& card, const Face& face) const {
        const Box m = menuBox(S), in = m.inset(dp(4));
        card(g, m, dp(theme::kPanel));
        const float ts = dp(theme::kText), ns = dp(theme::kNote);
        g.clip(in);
        const std::vector<const pdoc::Animation*> v = open_ == Open::List ? all(S) : std::vector<const pdoc::Animation*>{};
        for (int i = 0; i < menuRows(S); ++i) {
            const Box r{in.x, in.y + static_cast<float>(i) * dp(kMenuRow) - (open_ == Open::List ? list_ : 0.f), in.w, dp(kMenuRow)};
            if (r.y > in.y + in.h || r.y + r.h < in.y) continue;
            const Act a = open_ == Open::Menu ? static_cast<Act>(static_cast<int>(Act::New) + i) : Act::Row;
            if (act_ == a && !fingers_.empty() && !roamed_ && (a != Act::Row || actId_ == i)) g.rrect(r, dp(theme::kKey), theme::kPress);
            const float mid = r.y + r.h * 0.5f + ts * 0.36f;
            if (open_ == Open::Menu) {
                static constexpr const char* kNames[] = {"Nova animação", "Animações", "Imagem ou vídeo", "Som"};
                const Box k{r.x + dp(6), r.y, dp(32), r.h};
                if (i == 0) glyph(g, Tool::Brush, k, dp(18), d_, theme::kInk);
                else if (i == 1) sign(g, Sign::Many, k, dp(18), theme::kInk);
                else sign(g, i == 2 ? Sign::Picture : Sign::Music, k, dp(18), theme::kInk);
                g.text(font_, tr(kNames[i]), r.x + dp(48), mid, ts, theme::kInk);
                continue;
            }
            const pdoc::Animation& n = *v[static_cast<size_t>(i)];
            const Box k{r.x + dp(6), r.y + dp(5), dp(44), dp(30)};
            g.rrect(k, dp(theme::kCel), theme::kWhite);
            if (const int64_t id = faceOf(S.document(), n, 0); id >= 0) if (const thumbs::Thumb& f = face(S, id); !f.empty) g.thumbnail(f.px, f.w, f.h, k, dp(theme::kCel));
            g.text(font_, n.title.empty() ? lang::with(tr("Animação %"), i + 1) : n.title, r.x + dp(60), mid, ts, theme::kInk);
            const std::string d = std::to_string(n.length());
            g.text(font_, d, r.x + r.w - dp(8) - font_.width(d, ns), mid, ns, theme::kSoft);
        }
        g.unclip();
    }

    struct Hint { bool on = false; int64_t at = 0; };
    struct Held { bool x = false, y = false, turned = false; };
    const float& d_;
    const font::Font& font_;
    film::Reel reel_;
    gesture::Recognizer rec_;
    bool on_ = false;
    Open open_ = Open::None;
    Ask ask_ = Ask::None;
    int64_t first_ = 0;                // o último vídeo que chegou desta vez
    uint64_t stills_ = 0;
    float w_ = 1.f, h_ = 1.f, top_ = 0.f, bottom_ = 0.f;
    float pps_ = 64.f;                 // dp por segundo na fita
    float roll_ = 0.f, list_ = 0.f, rollFrom_ = 0.f;
    std::map<int, Finger> fingers_;
    Mode mode_ = Mode::Idle;
    Act act_ = Act::None;
    int64_t actId_ = 0, t0_ = 0, lastT_ = 0, base_ = 0;
    bool roamed_ = false, told_ = false, many_ = false;
    float lastX_ = 0.f, speed_ = 0.f, fling_ = 0.f, skip_ = 0.f, span_ = 1.f, was_ = 1.f;
    int64_t from_ = 0, carry_ = 0;  // a agulha ao começar a aparar; de onde se pegou no pedaço
    float grip_ = 0.f;
    film::Piece from0_;                // o pedaço em que se pegou, tal como estava
    int64_t eye_ = 0, near_ = 1000;    // o instante em que se pegou nele; a folga para se estar num keyframe
    float middle_[2] = {0.f, 0.f};
    bool live_ = false;                // a marcar o movimento do pedaço escolhido
    bool armed_ = false;               // e o dedo na folha grava enquanto o filme corre
    Took took_;
    float soft_ = 0.f;                 // quanto se alisa um gesto; fica para o seguinte
    std::string note_;                 // o que há para dizer na próxima imagem
    int32_t tick_ = 0, came_ = 0;      // o keyframe em que se mexe; onde a agulha estava ao entrar
    Xform view_;
    Hint hint_;
    Held held_;
};

}  // namespace studio::ui::suite
