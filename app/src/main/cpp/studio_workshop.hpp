// O ecrã de modelar em 3D: a cena (studio_maker.hpp) vista por uma câmara que anda à volta dela, os dedos, as pegas e os botões. Um dedo anda à volta, dois
// levam e aproximam, tocar escolhe, e as pegas mexem no que está escolhido. Sem Android nem OpenGL: diz o que há para pintar (wire::Sight).
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "studio_album.hpp"
#include "studio_app.hpp"
#include "studio_colors.hpp"
#include "studio_dope.hpp"
#include "studio_forge.hpp"
#include "studio_glyphs.hpp"
#include "studio_lang.hpp"
#include "studio_learn.hpp"
#include "studio_maker.hpp"
#include "studio_modelout.hpp"
#include "studio_painter.hpp"
#include "studio_sample.hpp"
#include "studio_sculptor.hpp"
#include "studio_signs.hpp"
#include "studio_solid.hpp"
#include "studio_wire.hpp"

namespace studio::ui::workshop {

using maker::Scene;
using maker::Thing;
using solid::Edge;
using solid::Mesh;
using solid::Pick;
using world::Mat;
using world::Vec;

/** No que se mexe. */
enum class Mode : int { Whole, Point, Line, Side, Sculpt };
enum class Tool : int { Move, Turn, Size };
/** Os botões. De [Add] a [All] são os da tira de baixo. */
enum class Act : int {
    None, Card, Stage, Back, Undo, Redo, Mode, Tool, Many, Magnet, List, Color, Fit, Flat, Look,
    Add, Twin, Soft, Mirror, Extrude, Inset, Bevel, Cut, Loop, Divide, Join, Fill, Flip, Bridge, Melt, Apart, Unite, Ground, Bake, Pivot, Hook, Free, Forge, Chain, Around, Twist, Curl, Taper, Shell, Puff, Trash, All,
    Shape, Row, Eye, Swatch, Square, Hue, Slider, Level, Glow, Axis, Amount, Done,
    Brush, Shelf, Herd, Wide, Force, Invert, Even, Side, Detail, Many2, Remake, Split, Unmask, Remask, Less, More, Way,
    Play, Prev, Mark, Next, Ease, Copy, Paste, Film, Time, Rhythm, Rate, Shorter, Longer, Ruler, Track, Label,  // a linha do tempo
    Stand,  // onde fica o ponto de apoio
    Tab, Fabric, Grain, Light, Mood, Sky, Cinema,  // o material de uma peça; a luz da cena
    Desk, Kin, Gear, Grid,  // o botão do modo; a família de ferramentas; o menu do que se vê; a grelha
    Fetch, Bare, Art, Cast, Rim, Knob,  // uma imagem na peça: ir buscá-la, tirá-la, as que já há, de que lado vem, a beira, os números dela
    Photos, Photo,                      // a galeria, quando o telemóvel não tem a dele
    Send, Format                        // exportar: a linha do menu, e em que formato
};
enum class Open : int { None, Add, Color, List, Soft, Mirror, Work, Detail, Even, Mask, Ease, Time, Pivot, Modes, Kin, Gear, Stuff, Light, Forge, Shelf, Art, Photos, Send };

struct Shape { const char* name; Mesh (*make)(); float up; bool round = false; };  // [up]: quanto sobe para pousar no chão; [round]: as faces curvas veem-se lisas
inline const Shape kShapes[] = {
    {"Cubo", [] { return solid::cube(); }, 0.5f},
    {"Esfera", [] { return solid::ball(24, 12); }, 0.5f, true},
    {"Cilindro", [] { return solid::cylinder(24); }, 0.5f, true},
    {"Cone", [] { return solid::cone(24); }, 0.5f, true},
    {"Argola", [] { return solid::torus(32, 12); }, 0.14f, true},
    {"Cápsula", [] { return forge::capsule(); }, 0.5f, true},
    {"Tubo", [] { return forge::tube(); }, 0.5f, true},
    {"Pirâmide", [] { return forge::pyramid(); }, 0.5f},
    {"Plano", [] { return solid::plane(2.f); }, 0.f},
    {"Disco", [] { return solid::disc(24); }, 0.f},
    {"Hexágono", [] { return forge::hexagon(); }, 0.5f},
    {"Rampa", [] { return forge::ramp(); }, 0.5f},
    {"Escada", [] { return forge::stairs(); }, 0.5f},
    {"Portal", [] { return forge::arch(); }, 0.5f, true},
    {"Estrela", [] { return forge::star(); }, 0.44f},
    {"Coração", [] { return forge::heart(); }, 0.46f, true},
};
constexpr int kShapeCount = 16, kShapeRow = 8;  // em duas filas
/** Os pincéis de esculpir, pela ordem dos botões. */
inline const char* const kBrushNames[sculpt::kBrushes] = {"Barro", "Relevo", "Inchar", "Vinco", "Beliscar", "Achatar", "Alisar", "Agarrar", "Esticar", "Máscara",
    "Raspar", "Encher", "Girar", "Camada", "Corte", "Sulco", "Cordão", "Veias", "Espinhos",
    "Rocha", "Escamas", "Pele", "Casca", "Fendas", "Crateras", "Bolhas", "Areia", "Esponja", "Cristal", "Musgo", "Lava",
    "Corda", "Trança", "Costura", "Corrente", "Fecho", "Rebites", "Pneu", "Tijolos", "Dragão", "Penas", "Pelo", "Músculo", "Dobras"};
inline const char* const kFamilyNames[sculpt::kFamilies] = {"Forma", "Talhar", "Superfície", "Detalhes"};

inline world::Turn times(world::Turn a, world::Turn b) {
    return world::unit(world::Turn{a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z});
}
inline world::Turn about(Vec axis, float a) { const float s = std::sin(a * 0.5f); return {axis.x * s, axis.y * s, axis.z * s, std::cos(a * 0.5f)}; }
// Os eixos com os nomes que ele quer: o Z aponta para cima, o X vem para a frente e o Y vai para o lado. Por dentro a ordem é a dos ficheiros
// GLB (lado, cima, frente): só mudam as letras, as cores (X vermelho, Y verde, Z azul) e a ordem em que se mostram.
constexpr char kAxisName[3] = {'Y', 'Z', 'X'};
constexpr int kAxisRow[3] = {1, 2, 0};  // em que lugar da fila X, Y, Z fica cada um
inline Vec axisOf(int i) { return {i == 0 ? 1.f : 0.f, i == 1 ? 1.f : 0.f, i == 2 ? 1.f : 0.f}; }
inline float& part(Vec& v, int i) { return i == 0 ? v.x : i == 1 ? v.y : v.z; }

/** A câmara, em píxeis do ecrã. */
struct Lens {
    Mat back, place;   // do mundo para diante dela, e o contrário
    float k = 1.f, cx = 0.f, cy = 0.f, far = 1.f;  // [k]: píxeis por unidade a uma unidade de distância
    Vec eye, ahead;
    bool project(Vec p, float* x, float* y) const {
        const Vec q = back.point(p);
        const float d = std::max(1e-4f, -q.z);
        *x = cx + q.x * k / d; *y = cy - q.y * k / d;
        return -q.z > 1e-3f;
    }
    /** Para onde vai o que se vê em (x, y). */
    Vec ray(float x, float y) const { return world::unit(place.way({(x - cx) / k, -(y - cy) / k, -1.f})); }
    /** Quanto mede no mundo um píxel, ao pé de [p]. */
    float unit(Vec p) const { return std::max(1e-4f, -back.point(p).z) / k; }
};
constexpr float kFov = 0.75f, kAfar = 40.f;  // sem perspetiva: vê-se de muito longe, com uma lente muito fechada
inline scenery::View viewOf(const maker::Eye& e, const Mat& back, float yfov, float far) {
    scenery::View v;
    v.back = back; v.eye = world::inverse(back).point({}); v.yfov = yfov; v.plane = far;
    (void)e;
    return v;
}

class Workshop {
public:
    Workshop(const float& density, const font::Font& f) : d_(density), font_(f), coach_(density, f), sheet_(density), album_(density, f) {}
    media::Source* photos = nullptr;  // a galeria do telemóvel

    bool on() const { return on_; }
    // ---------- os tutoriais ----------
    /** Abre uma cena de treino e conduz a lição [i]. */
    void teach(int i) {
        const learn::Lesson* l = learn::find(i);
        maker::Scene s;
        maker::Eye e;
        if (l && l->paper == learn::Paper::SolidCube) put(s, 0, {});
        if (l && l->paper == learn::Paper::SolidArt) {  // um cubo, e ao lado um quadro que já leva a imagem de exemplo
            put(s, 7, {1.7f, 0.6f, -0.6f});
            Thing& q = s.things.back();
            q.place.turn = about({1, 0, 0}, 1.5707963f); q.place.size = {0.6f, 0.6f, 0.6f};
            Mesh m = *q.mesh;
            maker::Paint p;
            p.print.art = example();
            const int n = s.paint(p);
            for (solid::Face& f : m.faces) f.paint = n;
            q.mesh = std::make_shared<const Mesh>(std::move(m));
            put(s, 0, {});
            std::rotate(s.things.begin(), s.things.end() - 1, s.things.end());
        }
        if (l && l->paper == learn::Paper::SolidBall) { put(s, 1, {}); e.to = {0, 0.5f, 0}; e.far = 2.6f; kneader_.tip = {}; }
        open(std::move(s), e);
        if (!bench_.scene().things.empty()) { chosen_ = {bench_.scene().things[0].id}; changed(); }
        coach_.start(i);
    }
    const learn::Coach& coach() const { return coach_; }
    learn::Ask takeLesson() { return coach_.take(); }
    /** O próximo ecrã tem de vir em pouco tempo? */
    bool lively() const { return on_ && (coach_.moving() || raising()); }
    /** Onde está o que uma lição marca. */
    Box spotBox(learn::Spot s) const {
        using P = learn::Spot;
        const auto key = [&](Act a, int i = 0) { return wayTo(a, i).box; };
        const auto spot = [&](Vec p, float r) { float x, y; lens().project(p, &x, &y); return Box{x - r, y - r, 2 * r, 2 * r}; };
        Vec at, ax[3];
        switch (s) {
            case P::SolidAdd: return key(Act::Add);
            case P::SolidShape: return key(Act::Shape, 0);
            case P::SolidArrow: return grip(&at, ax) ? spot(at + ax[0] * (lens().unit(at) * dp(kArm)), dp(13)) : Box{};
            case P::SolidRound: {
                if (!grip(&at, ax)) return Box{};
                const Vec to = lens().eye - at;
                return spot(at + world::unit(Vec{to.x, 0, to.z}) * (lens().unit(at) * dp(kArm)), dp(13));
            }
            case P::SolidTurn: return key(Act::Tool, 1);
            case P::SolidDesk: return key(Act::Desk);
            case P::SolidTab: return key(Act::Tab, 1);
            case P::SolidFabric: return key(Act::Fabric, fabric::Stone);
            case P::SolidPicture: return key(Act::Tab, 2);
            case P::SolidArt: return key(Act::Art, 0);
            case P::SolidCast: return key(Act::Cast, print::Front);
            case P::SolidKnob: { const Box b = key(Act::Knob, 0); return b.w > 0 ? knobTrack(0) : b; }
            case P::SolidGear: return key(Act::Gear);
            case P::SolidSend: return key(Act::Send);
            case P::SolidLight: return key(Act::Light);
            case P::SolidMood: return key(Act::Mood, 2);
            case P::SolidSky: return key(Act::Sky);
            case P::SolidShelf: return key(Act::Shelf);
            case P::SolidSkin: return key(Act::Herd, 2);
            case P::SolidTrim: return key(Act::Herd, 3);
            case P::SolidForge: return key(Act::Forge);
            case P::SolidTwist: return key(Act::Twist);
            case P::SolidChain: return key(Act::Chain);
            case P::SolidFaces: return key(Act::Mode, 3);
            case P::SolidTop: return spot({0, 1, 0}, dp(15));
            case P::SolidExtrude: return key(Act::Extrude);
            case P::SolidAmount: {
                if (open_ != Open::Work) return Box{};
                const Box t = trackBox();
                return Box{t.x + t.w * (amount_ - drive_.least) / (drive_.most - drive_.least) - dp(12), t.y + t.h * 0.5f - dp(12), dp(24), dp(24)};
            }
            case P::SolidDone: return key(Act::Done);
            case P::SolidColor: return key(Act::Color);
            case P::SolidInk: return key(Act::Swatch, 2);
            case P::SolidWhole: return key(Act::Mode, 0);
            case P::SolidSoft: return key(Act::Soft);
            case P::SolidLevel: return key(Act::Level, 2);
            case P::SolidFit: return key(Act::Fit);
            case P::SolidSculpt: return key(Act::Mode, 4);
            case P::SolidClay: return chosen_.empty() ? Box{} : spot(bench_.scene().find(*chosen_.begin())->place.at, dp(15));
            case P::SolidInvert: return key(Act::Invert);
            case P::SolidEven: return key(Act::Even);
            case P::SolidSide: return key(Act::Side, 0);
            case P::SolidSmooth: return key(Act::Brush, 6);
            case P::SolidMould: return key(Act::Brush, 7);
            case P::SolidDetail: return key(Act::Detail);
            case P::SolidRemake: return key(Act::Remake);
            case P::SolidEdges: return key(Act::Mode, 2);
            case P::SolidAll: return key(Act::All);
            case P::SolidBevel: return key(Act::Bevel);
            case P::SolidMore: return key(Act::More);
            case P::SolidFilm: return key(Act::Mode, 5);
            case P::SolidNeedle: { const Box r = sheet_.ruler(); return film_ ? Box{sheet_.x(bench_.scene(), sheet_.now) - dp(13), r.y - dp(4), dp(26), dp(26)} : Box{}; }
            case P::SolidPlay: return key(Act::Play);
            case P::SolidLens: return key(Act::Film);
            default: return Box{};
        }
    }
    void open(maker::Scene s, const maker::Eye& e) {
        bench_.open(std::move(s));
        eye_ = e;
        on_ = true; leaving_ = false;
        mode_ = Mode::Whole; tool_ = Tool::Move; open_ = Open::None; many_ = false; edit_ = Mode::Side;
        chosen_.clear(); pick_.clear(); toast_.clear(); drive_ = {}; work_ = Act::None;
        build_ = {}; is_.reset(); body_.reset(); seen_ = 0;
        film_ = through_ = playing_ = hooking_ = false; copied_.clear(); sheet_.reset(); bench_.pose(0);
        kneader_.stop(); album_.forget(); fetching_ = {}; arts_.clear();
        release();
        ++look_;
    }
    void close() { on_ = false; album_.forget(); fetching_ = {}; arts_.clear(); coach_.stop(); kneader_.stop(); is_.reset(); body_.reset(); build_ = {}; bench_.open({}); }
    void layout(int w, int h) { if (w != w_ || h != h_) { w_ = w; h_ = h; sheet_.layout(w, h); ++look_; } }
    const maker::Bench& bench() const { return bench_; }
    const maker::Eye& eye() const { return eye_; }
    Mode mode() const { return mode_; }
    Open panel() const { return open_; }
    /** Está-se a animar? E a ver pela câmara do filme? */
    bool filming() const { return film_; }
    bool through() const { return through_; }
    bool playing() const { return playing_; }
    /** À espera de que se toque naquele a que se prende o escolhido. */
    bool hooking() const { return hooking_; }
    const dope::Sheet& sheet() const { return sheet_; }
    const std::set<int64_t>& chosen() const { return chosen_; }
    const Pick& picked() const { return pick_; }
    /** Em que formato se quer exportar a cena (modelout::Kind); -1 = não se pediu. Lê-se uma vez. */
    int takeFormat() { return std::exchange(format_, -1); }
    bool takeLeaving() { return std::exchange(leaving_, false); }
    /** Uma mensagem pequena, uns segundos. */
    void say(const std::string& s, int64_t t, int64_t ms = 2600) { toast_ = s; until_ = t + ms; }
    /** true = é preciso voltar a desenhar. */
    bool tick(int64_t t) {
        if (!said_.empty()) say(std::exchange(said_, {}), t);
        const bool gone = !toast_.empty() && t >= until_;
        if (gone) toast_.clear();
        const bool fresh = knead() | roll(t) | fetched(t) | raise(t);
        if (!coach_.on()) return gone || fresh;
        learn::Now n;
        n.solid.things = static_cast<int>(bench_.scene().things.size()); n.solid.mode = film_ ? 5 : static_cast<int>(mode_); n.solid.panel = static_cast<int>(open_);
        n.solid.picked = static_cast<int>(pick_.points.size() + pick_.lines.size() + pick_.sides.size());
        n.solid.brush = static_cast<int>(kneader_.tip.brush); n.solid.even = kneader_.tip.mirror; n.solid.ready = kneader_.ready();
        n.solid.turn = eye_.turn; n.solid.far = eye_.far; n.solid.revision = bench_.revision();
        n.solid.frame = static_cast<int>(sheet_.now); n.solid.playing = playing_; n.solid.through = through_; n.solid.sights = static_cast<int>(bench_.scene().sights.size());
        for (const Thing& i : bench_.scene().things) n.solid.keys += static_cast<int>(i.keys.size());
        n.touching = !fingers_.empty(); n.pressed = coach_.pressed();
        return coach_.tick(n, t) || gone || fresh;
    }
    bool waiting() const { return !toast_.empty() || !said_.empty() || kneader_.busy() || open_ == Open::Photos || album_.waiting() || fetching_.valid() || raising(); }
    const sculpt::Sculptor& sculptor() const { return kneader_; }
    /** Há dedos no ecrã? (não se grava a meio de um gesto) */
    bool busy() const { return !fingers_.empty() || bench_.holding(); }
    /** Acaba o que estiver a meio (vai-se sair, ou a app vai para trás). */
    void rest() { stop(); endStroke(true); finish(true); release(); }

    // ---------- os dedos ----------
    void touch(int action, int id, float x, float y, int64_t t) {
        if (coach_.on()) {
            if (coach_.touch(action, id, x, y)) return;
            coach_.watch(action == app::Down ? 0 : action == app::Move ? 1 : action == app::Up ? 2 : 3, id, x, y, action == app::Down && coach_.now() ? spotBox(coach_.now()->spot) : Box{});
        }
        if (action == app::Cancel) { endStroke(false); if (drag_ != Drag::None) { bench_.end(false); drag_ = Drag::None; } release(); settle(); return; }
        if (action == app::Down) {
            fingers_[id] = {x, y, x, y};
            if (fingers_.size() == 1) { press(x, y, t); return; }
            most_ = std::max(most_, fingers_.size());
            if (drag_ == Drag::Handle || drag_ == Drag::Value || drag_ == Drag::Needle || drag_ == Drag::Key) return;  // está-se a mexer numa pega: o outro dedo não conta
            if (act_ == Act::Track) { drag_ = Drag::Zoom; base(); return; }
            if (act_ != Act::Stage) { act_ = Act::None; return; }
            if (drag_ == Drag::Stroke) endStroke(t - down_ > 260);  // o segundo dedo veio logo: era para andar à volta, não para esculpir
            drag_ = Drag::None;
            base();
            return;
        }
        const auto it = fingers_.find(id);
        if (it == fingers_.end()) return;
        if (drag_ == Drag::Stroke && action == app::Move) { it->second.x = x; it->second.y = y; carve(x, y); return; }
        it->second.x = x; it->second.y = y;
        if (action == app::Move) { move(t); return; }
        const bool last = fingers_.size() == 1, roamed = roamed_, tap = !roamed_ && t - down_ < 350;
        const Finger f = it->second;
        fingers_.erase(it);
        if (!last) { base(); return; }
        const Act act = act_;
        const int i = item_;
        const Drag was = drag_;
        const size_t many = most_;
        if (was == Drag::Stroke) { carve(f.x, f.y); if (!kneader_.stroking()) prod(); endStroke(true); release(); return; }
        release();
        if (was == Drag::Needle || was == Drag::Zoom || was == Drag::Roll) return;
        if (was == Drag::Key) { bench_.end(true); note_.clear(); settle(); return; }
        if (was == Drag::Value && (act == Act::Wide || act == Act::Force || act == Act::Many2)) { note_.clear(); sizing_ = false; ++look_; return; }
        if (was == Drag::Handle || was == Drag::Value) { if (!(was == Drag::Value && open_ == Open::Work)) bench_.end(true); note_.clear(); settle(); return; }
        if (through_ && act == Act::Stage && roamed) { shoot(); return; }
        if (many > 1) { if (tap && act == Act::Stage) { if (many == 2) undo(t); else redo(t); } return; }
        if (act == Act::Stage) { if (tap && mode_ != Mode::Sculpt) { if (open_ == Open::Work) finish(true); choose(f.x, f.y); } return; }  // tocar noutra coisa dá por acabada a ferramenta que estava a meio
        if (act == Act::Track) { if (tap) pin(f.x, f.y); return; }
        if (!roamed_ && act != Act::None) for (const Zone& z : zones()) if (z.act == act && z.i == i && z.box.has(f.x, f.y)) { press(act, i, t); break; }
    }
    /** O botão de voltar do telemóvel. false = não havia nada para fechar. */
    bool back() {
        if (open_ == Open::Work) { finish(false); open_ = Open::None; return true; }
        if (open_ != Open::None && open_ != Open::Mask) { open_ = Open::None; return true; }
        if (hooking_) { hooking_ = false; toast_.clear(); return true; }
        if (through_) { look(false); return true; }
        if (film_) { leaveFilm(); return true; }
        if (mode_ != Mode::Whole) { endStroke(true); turnTo(Mode::Whole); return true; }
        return false;
    }

    // ---------- o que se vê ----------
    Lens lens() const {
        Lens l;
        const float wide = eye_.flat ? kAfar : 1.f, far = eye_.far * wide;
        l.place = scenery::move(eye_.to) * scenery::spin({0, 1, 0}, eye_.turn) * scenery::spin({1, 0, 0}, -eye_.tilt) * scenery::move({0, 0, far});
        l.back = world::inverse(l.place);
        l.k = stage() * 0.5f / std::tan(kFov * 0.5f) * wide;
        l.cx = static_cast<float>(w_) * 0.5f; l.cy = stage() * 0.5f - raised_;
        l.far = far;
        l.eye = l.place.point({});
        l.ahead = world::unit(l.place.way({0, 0, -1}));
        return l;
    }
    const wire::Sight& sight() {
        refresh();
        const uint64_t stir = moulding() ? kneader_.clay()->live().stir : 0;
        if (sight_.is && shownStir_ == stir && shownLook_ == look_ && shownRevision_ == bench_.revision() && shownTones_ == tones()) return sight_;
        const Lens l = lens();
        sight_.is = is_;
        sight_.shot = {};
        sight_.shot.fw = static_cast<float>(w_); sight_.shot.fh = static_cast<float>(h_);
        sight_.view = viewOf(eye_, l.back, 2.f * std::atan(static_cast<float>(h_) * 0.5f / l.k), l.far);
        sight_.shot.frame.oy = l.cy - static_cast<float>(h_) * 0.5f;
        sight_.view.pose = places(who_);
        const float c = cell(), reach = c * 5.f * static_cast<float>(kSpan - 1), ground = std::max(60.f + eye_.far * 4.f, reach * 1.1f);
        sight_.near = eye_.flat ? std::max(l.far * 0.2f, l.far - eye_.far * 6.f - ground) : eye_.far * 0.03f;
        sight_.far = l.far + ground;
        const auto wide = [&](float v) { return static_cast<int64_t>(std::llround(v / (c * 5.f))); };
        const Floor now{tones(), c, static_cast<int>(std::lround(32.f * (1.f - std::log(std::max(1.f, eye_.far / (3.f * c))) / std::log(5.f)))), wide(eye_.to.x), wide(eye_.to.z)};
        if (!ground_ || !(floorOf_ == now)) { ground_ = floor(c, now.thin, now.x, now.z); floorOf_ = now; }
        if (const bool now = crowded(l); now != thick_) { thick_ = now; body_.reset(); }
        if (!body_ || bodyRevision_ != bench_.revision() || bodyPick_ != picks_ || bodyPose_ != posed_) { bodyPose_ = posed_; body_ = wires(); bodyRevision_ = bench_.revision(); bodyPick_ = picks_; }
        sight_.ground = grid_ && !(through_ && playing_) ? ground_ : nullptr; sight_.hub = {eye_.to.x, 0, eye_.to.z}; sight_.reach = reach; sight_.body = body_; sight_.tool = handles(l);
        sight_.veil = mode_ == Mode::Whole ? 0.f : 0.16f;
        sight_.clay = moulding() ? &kneader_.clay()->live() : nullptr;
        sight_.seat = seat_;
        shownStir_ = stir;
        ++sight_.serial;
        shownLook_ = look_; shownRevision_ = bench_.revision(); shownTones_ = tones();
        return sight_;
    }
    /** A cena em imagem, para a capa: pinta-se depois, noutro fio, com o que ela é agora. */
    std::function<std::vector<uint8_t>()> portrait(int w, int h) {
        refresh();
        const std::shared_ptr<const scenery::Ready> all = moulding() ? build_.make(bench_.scene()) : is_;  // a capa leva a peça como está na cena
        scenery::Shot s;
        s.fw = static_cast<float>(w); s.fh = static_cast<float>(h);
        maker::Eye e = eye_;
        const std::set<int64_t> mine = std::exchange(chosen_, {});
        frame(&e, static_cast<float>(w) / static_cast<float>(h));
        chosen_ = mine;
        const Mat place = scenery::move(e.to) * scenery::spin({0, 1, 0}, e.turn) * scenery::spin({1, 0, 0}, -e.tilt) * scenery::move({0, 0, e.far});
        scenery::View v = viewOf(e, world::inverse(place), kFov, e.far);
        v.pose = places(moulding() ? build_.who() : who_);
        return [is = all, s, v, w, h] {
            std::vector<uint8_t> px(static_cast<size_t>(w) * static_cast<size_t>(h) * 4);
            if (!is->world.nodes.empty()) px = scenery::paint(*is, s, w, h, {}, &v);
            constexpr int back[3] = {0x34, 0x38, 0x40};
            for (size_t i = 0; i < px.size(); i += 4) { for (size_t c = 0; c < 3; ++c) px[i + c] = static_cast<uint8_t>(px[i + c] + (back[c] * (255 - px[i + 3]) + 127) / 255); px[i + 3] = 255; }
            return px;
        };
    }

    /** Sem placa gráfica: a cena e as linhas, pintadas aqui. */
    void drawPlain(uint8_t* dst, int stride) {
        const wire::Sight& s = sight();
        const std::shared_ptr<const scenery::Ready> is = moulding() ? build_.make(bench_.scene()) : s.is;
        const int w = std::max(1, w_ / 3), h = std::max(1, h_ / 3);
        const std::vector<uint8_t> px = is->world.nodes.empty() ? std::vector<uint8_t>(static_cast<size_t>(w) * static_cast<size_t>(h) * 4) : scenery::paint(*is, [&] { scenery::Shot q = s.shot; q.frame.scale = 1.f / 3.f; q.frame.oy /= 3.f; return q; }(), w, h, {}, &s.view);
        const uint32_t back = theme::kBack;
        for (int y = 0; y < h_; ++y) for (int x = 0; x < w_; ++x) {
            const uint8_t* p = &px[(static_cast<size_t>(std::min(h - 1, y / 3)) * static_cast<size_t>(w) + static_cast<size_t>(std::min(w - 1, x / 3))) * 4];
            uint8_t* o = dst + static_cast<size_t>(y) * static_cast<size_t>(stride) + static_cast<size_t>(x) * 4;
            for (int c = 0; c < 3; ++c) o[c] = static_cast<uint8_t>(p[c] + (static_cast<int>(back >> (16 - 8 * c) & 255) * (255 - p[3]) + 127) / 255);
            o[3] = 255;
        }
        MaskCache once;
        Painter g(dst, stride, w_, h_, &once);
        const Lens l = lens();
        auto ground = std::make_shared<wire::Marks>();  // aqui a grelha perde-se aos bocados, e na placa gráfica ponto a ponto
        if (s.ground) for (const wire::Line& i : s.ground->lines) for (int k = 0; k < 16; ++k) {
            const Vec a = i.a + (i.b - i.a) * (static_cast<float>(k) / 16.f), b = i.a + (i.b - i.a) * (static_cast<float>(k + 1) / 16.f);
            const float f = wire::fade(solid::length((a + b) * 0.5f - s.hub), s.reach);
            if (f > 0.02f) ground->line(a, b, (i.color & 0xFFFFFFu) | static_cast<uint32_t>(static_cast<float>(i.color >> 24) * f) << 24, i.wide);
        }
        for (const std::shared_ptr<const wire::Marks>& m : {std::shared_ptr<const wire::Marks>(ground), s.body, s.tool}) { for (const wire::Line& i : m->lines) {
            float ax, ay, bx, by;
            Vec a = i.a, b = i.b;  // o que passa para trás de quem olha corta-se
            const float e = l.far * 0.03f, p = -l.back.point(a).z - e, q = -l.back.point(b).z - e;
            if (p <= 0 && q <= 0) continue;
            if (p <= 0) a = a + (b - a) * (p / (p - q)); else if (q <= 0) b = b + (a - b) * (q / (q - p));
            l.project(a, &ax, &ay); l.project(b, &bx, &by);
            if (i.a.x == i.b.x && i.a.y == i.b.y && i.a.z == i.b.z) g.circle(ax, ay, i.wide * 0.5f, i.color); else g.line(ax, ay, bx, by, std::max(1.f, i.wide), i.color);
        }
        for (const wire::Tri& i : m->fills) {
            std::vector<float> p{3.f};
            bool ahead = true;
            for (const Vec& v : i.at) { float x, y; ahead = l.project(v, &x, &y) && ahead; p.push_back(x); p.push_back(y); }
            if (ahead) g.polys(p, i.color);
        } }
    }
    void draw(uint8_t* dst, int stride) {
        Painter g(dst, stride, w_, h_, &cache_);
        const Scene& s = bench_.scene();
        if (s.things.empty() && open_ == Open::None) {
            const char* say = tr("Toca em Adicionar para pôr a primeira forma");
            g.text(font_, say, (static_cast<float>(w_) - font_.width(say, dp(14))) * 0.5f, stage() * 0.5f - dp(34), dp(14), theme::kSoft);
        }
        if (through_) {  // o que a câmara apanha num filme deitado
            const float H = stage(), side = (static_cast<float>(w_) - H * 16.f / 9.f) * 0.5f;
            if (side > 0) for (const float x : {0.f, static_cast<float>(w_) - side}) g.rect({x, 0, side, H}, 0x66000000u);
        }
        if (film_) sheet_.draw(g, font_, s, chosen_, through_, drag_ == Drag::Key ? hold_ : 0, holdAt_);
        drawPanel(g);
        std::map<Act, Box> group;
        for (const Zone& z : zones()) button(g, z);
        if (!note_.empty()) label(g, note_, dp(54));
        else if (kneader_.busy()) label(g, tr("A preparar a malha…"), dp(54));
        else if (!toast_.empty()) label(g, toast_, dp(54));
        if (coach_.on()) {
            const learn::Step* const n = coach_.now();
            const Box to = n ? spotBox(n->spot) : Box{};
            coach_.draw(g, static_cast<float>(w_), static_cast<float>(h_), dp(46), dp(54), to, open_ == Open::None ? Box{} : panelBox(), Xform{}, static_cast<float>(w_), static_cast<float>(h_), [](Painter& p, const Box& b, float r) { p.rrect(b, r, theme::kBar); });
        }
    }

    struct Zone { Box box; Act act = Act::None; int i = 0; };
    /** O que se pode tocar, de cima para baixo. */
    std::vector<Zone> zones() const {
        std::vector<Zone> z;
        const auto add = [&](const Box& b, Act a, int i = 0) { z.push_back({b, a, i}); };
        const float k = dp(kKey), W = static_cast<float>(w_);
        const auto corner = [&](std::initializer_list<Act> own) { float x = W - dp(kEdge) - k; for (const Act a : own) { add({x, dp(kEdge), k, k}, a); x -= k; } };
        if (open_ != Open::None) inside(z);
        add({dp(kEdge), dp(kEdge), k, k}, Act::Back);
        add({dp(kEdge) + k + dp(6), dp(kEdge), k, k}, Act::Undo);
        add({dp(kEdge) + 2 * k + dp(6), dp(kEdge), k, k}, Act::Redo);
        if (open_ == Open::Work) return z;  // a meio de uma ferramenta só se acerta a medida
        add(deskBox(), Act::Desk);
        if (editing()) for (int i = 1; i <= 3; ++i) add(partBox(i), Act::Mode, i);
        if (film_) corner({Act::Gear});
        else if (mode_ == Mode::Sculpt) corner({Act::Color, Act::Gear, Act::Detail, Act::Even, Act::Invert});
        else corner({Act::Color, Act::List, Act::Gear});
        if (mode_ == Mode::Sculpt) { add(wideBox(), Act::Wide); add(forceBox(), Act::Force); }
        else { for (int i = 0; i < 3; ++i) add(toolBox(i), Act::Tool, i); add(toolBox(3), Act::Many); }
        if (open_ != Open::Gear && open_ != Open::Send) {  // o menu abre-se por cima deles
            for (int i = 0; i < 6; ++i) add(lookBox(i), Act::Look, i);
            add({W - dp(kEdge) - k, dp(130), k, k}, Act::Fit);
        }
        if (film_) {
            const float y = sheet_.box().y + dp(4), one = dp(36);
            const Act left[] = {Act::Play, Act::Prev, Act::Mark, Act::Next, Act::Ease, Act::Copy, Act::Paste};
            for (int i = 0; i < 7; ++i) add({dp(8) + static_cast<float>(i) * dp(42), y, one, dp(34)}, left[i]);
            add({W - dp(8 + 100), y, dp(100), dp(34)}, Act::Film); add({W - dp(8 + 100 + 6 + 124), y, dp(124), dp(34)}, Act::Time);
            add(sheet_.ruler(), Act::Ruler); add(sheet_.rows(), Act::Track);
            const Box n = sheet_.names();
            for (size_t i = 0; i < bench_.scene().things.size() + 1; ++i) if (const Box b{0, std::max(n.y, sheet_.top(i)), n.w, std::min(n.y + n.h, sheet_.top(i) + dp(dope::Sheet::kRow)) - std::max(n.y, sheet_.top(i))}; b.h > dp(6)) add(b, Act::Label, static_cast<int>(i));
            return z;
        }
        const Box d = dockBox();
        if (mode_ == Mode::Sculpt) {
            const int first = sculpt::kFamilyAt[shelf_], n = sculpt::kFamilyAt[shelf_ + 1] - first;
            const float each = d.w / static_cast<float>(n + 1);
            add({d.x, d.y, each, d.h}, Act::Shelf);
            for (int i = 0; i < n; ++i) add({d.x + static_cast<float>(i + 1) * each, d.y, each, d.h}, Act::Brush, first + i);
            return z;
        }
        const std::vector<Act> keys = strip();
        for (size_t i = 0; i < keys.size(); ++i) add({d.x + static_cast<float>(i) * d.w / static_cast<float>(keys.size()), d.y, d.w / static_cast<float>(keys.size()), d.h}, keys[i]);
        return z;
    }
    /** O que se toca a seguir para chegar a [a]: ele próprio, se está à vista, ou o que o guarda. Sem caixa: agora não se chega lá. */
    Zone wayTo(Act a, int i = 0) const {
        const std::vector<Zone> all = zones();
        const auto seen = [&](Act b, int j) { for (const Zone& z : all) if (z.act == b && z.i == j) return z; return Zone{}; };
        if (const Zone z = seen(a, i); z.box.w > 0) return z;
        if (a == Act::Herd || a == Act::Brush) return mode_ != Mode::Sculpt ? Zone{} : a == Act::Brush && open_ == Open::Shelf ? seen(Act::Herd, sculpt::familyOf(static_cast<sculpt::Brush>(i))) : seen(Act::Shelf, 0);
        if (a == Act::Mode) return i > 0 && i < kModes - 2 && open_ == Open::Modes ? seen(Act::Mode, static_cast<int>(edit_)) : seen(Act::Desk, 0);
        if (a == Act::Magnet || a == Act::Flat || a == Act::Grid || a == Act::Light || a == Act::Send || a == Act::Format) return seen(Act::Gear, 0);
        if (a == Act::Mood || a == Act::Sky || a == Act::Cinema) return seen(open_ == Open::Gear ? Act::Light : Act::Gear, 0);
        if (a == Act::Art || a == Act::Cast || a == Act::Knob || a == Act::Rim || a == Act::Fetch) return painting() ? seen(Act::Tab, 2) : seen(Act::Color, 0);
        if (a == Act::Fabric || a == Act::Grain || a == Act::Tab) return painting() ? seen(Act::Tab, 1) : seen(Act::Color, 0);
        const auto in = [a](const std::vector<Act>& k) { return std::find(k.begin(), k.end(), a) != k.end(); };
        return in(kin()) ? seen(Act::Kin, 0) : in(mold()) ? seen(Act::Forge, 0) : Zone{};
    }

private:
    struct Finger { float x0 = 0, y0 = 0, x = 0, y = 0; };
    enum class Drag : int { None, Orbit, Hands, Handle, Value, Stroke, Needle, Key, Roll, Zoom };
    static constexpr int kModes = 6;
    static constexpr float kKey = 36.f, kEdge = 8.f, kCell = 54.f;  // um botão, a distância à beira, e um da doca
    /** A mexer nos pontos, nas arestas ou nas faces? */
    bool editing() const { return !film_ && (mode_ == Mode::Point || mode_ == Mode::Line || mode_ == Mode::Side); }
    float dp(float v) const { return v * d_; }
    /** Até onde vai a cena, de cima para baixo: a animar, a linha do tempo fica por baixo dela. */
    float stage() const { return static_cast<float>(h_) - (film_ ? dp(dope::Sheet::kTall) : 0.f); }
    /** Onde está agora cada nó. */
    std::vector<Mat> places(const std::vector<int64_t>& who) const { std::vector<Mat> v; for (const int64_t id : who) { const Thing* t = bench_.scene().find(id); v.push_back(t ? t->place.matrix() : Mat{}); } return v; }

    // ---------- animar ----------
    /** Põe tudo onde está no frame da agulha. */
    void settle() {
        bench_.pose(sheet_.now);
        if (through_ && !bench_.scene().sights.empty()) see(key3d::at(bench_.scene().sights, sheet_.now));
        ++posed_; ++look_;
    }
    void see(const key3d::Sight& k) { eye_.to = k.to; eye_.turn = k.turn; eye_.tilt = k.tilt; eye_.far = k.far; eye_.flat = false; }
    void go(float f) { const float to = std::max(0.f, std::min(static_cast<float>(bench_.scene().length), f)); if (to == sheet_.now) return; sheet_.now = to; sheet_.follow(bench_.scene()); settle(); }
    int frame() const { return static_cast<int>(sheet_.now); }
    void stop() { playing_ = false; ++posed_; ++look_; }
    /** A reproduzir: mostra os frames ao ritmo da cena, e volta ao princípio. */
    bool roll(int64_t t) {
        if (!playing_) return false;
        const Scene& s = bench_.scene();
        const int64_t n = (t - played_) * s.fps / 1000 + from_;
        const float to = static_cast<float>(n % (s.length + 1));
        if (to == sheet_.now) return false;
        go(to);
        return true;
    }
    void leaveFilm() { stop(); if (through_) look(false); film_ = false; open_ = Open::None; changed(); }
    /** Passa a ver pela câmara do filme, ou volta a andar à solta. */
    void look(bool on) {
        if (on == through_) return;
        through_ = on;
        if (on) free_ = eye_; else eye_ = free_;
        if (on) eye_.flat = false;
        settle();
    }
    /** O que se vê pela câmara fica marcado no frame da agulha. */
    void shoot() {
        const auto here = [](const maker::Eye& e, int at, int ease) { return key3d::Sight{at, e.to, e.turn, e.tilt, e.far, ease}; };
        bench_.edit([&](Scene& s) {
            const int b = key3d::before(s.sights, sheet_.now);
            if (s.sights.empty() && frame() > 0) key3d::put(s.sights, here(eye0_, 0, motion::Smooth));  // a primeira vez: até aqui estava como se via
            key3d::put(s.sights, here(eye_, frame(), b >= 0 ? s.sights[static_cast<size_t>(b)].ease : static_cast<int>(motion::Smooth)));
            return true;
        });
        settle();
    }
    /** Marca [t], que se mexeu no mundo. */
    void note(Scene& s, Thing* t, Vec axis = {0, 1, 0}, float turned = 0) const {
        const world::Place was = own(*t);
        s.sit(t);
        if (const Thing* p = t->parent ? s.find(t->parent) : nullptr) axis = world::unit(key3d::way(maker::turned(p->place.turn), axis));
        if (t->keys.empty() && frame() > 0) key3d::mark(t->keys, 0, before_(t->id, was));  // a primeira vez: até aqui estava parado onde se via
        key3d::mark(t->keys, frame(), own(*t), axis, turned);
    }
    /** O lugar de que falam os keyframes de [t]: o dele no mundo ou, se está preso, em relação ao outro. */
    static const world::Place& own(const Thing& t) { return t.parent ? t.local : t.place; }
    world::Place before_(int64_t id, const world::Place& other) const { const Thing* t = bench_.before().find(id); return t ? own(*t) : other; }
    /** Os keyframes de quem se está a animar: a câmara, ou os objetos escolhidos; sem nada escolhido, todos. */
    std::set<int> keyed() const {
        std::set<int> v;
        const auto add = [&](int64_t id) { for (const int f : dope::Sheet::marks(bench_.scene(), id)) v.insert(f); };
        if (through_) add(dope::kCamera); else for (const Thing& t : bench_.scene().things) if (chosen_.empty() || chosen_.count(t.id)) add(t.id);
        return v;
    }
    bool aimed() const { return through_ || !chosen_.empty(); }
    /** O troço onde está a agulha: o keyframe que o começa. */
    template <class K> static int stretchOf(const std::vector<K>& keys, float t) { const int n = static_cast<int>(keys.size()), i = std::max(0, key3d::before(keys, t)); return n < 2 ? n - 1 : std::min(i, n - 2); }
    int easeNow() const {
        const Scene& s = bench_.scene();
        if (through_) return s.sights.empty() ? -1 : s.sights[static_cast<size_t>(stretchOf(s.sights, sheet_.now))].ease;
        for (const Thing& t : s.things) if (chosen_.count(t.id) && !t.keys.empty()) return t.keys[static_cast<size_t>(stretchOf(t.keys, sheet_.now))].ease;
        return -1;
    }
    /** Um toque na folha: a agulha vai para o keyframe, e escolhe-se de quem ele é; no vazio, só a agulha. */
    void pin(float x, float y) {
        int64_t id = 0;
        int f = 0;
        const Scene& s = bench_.scene();
        stop();
        if (!sheet_.hit(s, x, y, &id, &f)) { go(static_cast<float>(sheet_.at(s, x))); return; }
        pickRow(id);
        go(static_cast<float>(f));
    }
    void pickRow(int64_t id) {
        look(id == dope::kCamera);
        if (id == dope::kCamera) return;
        if (!many_) chosen_ = {id}; else if (!chosen_.erase(id)) chosen_.insert(id);
        changed();
    }
    static uint32_t tones() { return theme::kBack ^ theme::kBlue * 31u ^ theme::kInk * 7u; }

    // ---------- quem está escolhido ----------
    /** O objeto em que se modela: o único escolhido. */
    const Thing* one() const { return chosen_.size() == 1 ? bench_.scene().find(*chosen_.begin()) : nullptr; }
    /** Depois de desfazer, o que está escolhido pode já não existir. */
    void check() {
        if (sheet_.now > static_cast<float>(bench_.scene().length)) sheet_.now = static_cast<float>(bench_.scene().length);
        settle();
        for (auto it = chosen_.begin(); it != chosen_.end();) if (!bench_.scene().find(*it)) it = chosen_.erase(it); else ++it;
        const Thing* t = one();
        if (t && mode_ == Mode::Sculpt && !kneader_.busy() && sculpt::Sculptor::simple(*t)) turnTo(Mode::Whole);  // desfez-se até antes de se começar a esculpir
        if (!t) { if (mode_ == Mode::Sculpt) { kneader_.stop(); open_ = Open::None; } mode_ = Mode::Whole; pick_.clear(); }
        else {
            const Mesh& m = *t->mesh;
            const int points = static_cast<int>(m.at.size()), sides = static_cast<int>(m.faces.size());
            for (auto it = pick_.points.begin(); it != pick_.points.end();) if (*it >= points) it = pick_.points.erase(it); else ++it;
            for (auto it = pick_.sides.begin(); it != pick_.sides.end();) if (*it >= sides) it = pick_.sides.erase(it); else ++it;
            if (!pick_.lines.empty()) { const solid::Web w(m); for (auto it = pick_.lines.begin(); it != pick_.lines.end();) if (w.of(*it).empty()) it = pick_.lines.erase(it); else ++it; }
        }
        changed();
    }
    void changed() { if (open_ == Open::Pivot && chosen_.size() != 1) open_ = Open::None; ++picks_; ++look_; }
    void turnTo(Mode m) {
        if (m == mode_) return;
        const Thing* t = one();
        if (mode_ == Mode::Sculpt) { kneader_.stop(); if (open_ == Open::Mask) open_ = Open::None; }
        if (m == Mode::Sculpt) { pick_.clear(); open_ = kneader_.tip.brush == sculpt::Brush::Mask ? Open::Mask : Open::None; mode_ = m; if (t) kneader_.start(*t); changed(); return; }
        if (m != Mode::Whole && t && !pick_.empty()) {  // o que estava escolhido passa para o outro modo
            const std::set<int> p = solid::pointsOf(*t->mesh, pick_);
            Pick n;
            if (m == Mode::Point) n.points = p;
            else for (size_t f = 0; f < t->mesh->faces.size(); ++f) {
                const std::vector<int>& v = t->mesh->faces[f].v;
                if (m == Mode::Side) { if (std::all_of(v.begin(), v.end(), [&](int i) { return p.count(i) != 0; })) n.sides.insert(static_cast<int>(f)); }
                else for (size_t i = 0; i < v.size(); ++i) if (p.count(v[i]) && p.count(v[(i + 1) % v.size()])) n.lines.insert(solid::edge(v[i], v[(i + 1) % v.size()]));
            }
            pick_ = n;
        } else if (m == Mode::Whole) pick_.clear();
        mode_ = m;
        changed();
    }

    // ---------- escolher ----------
    /** O triângulo mais perto por onde passa a linha de vista. */
    static float hit(Vec from, Vec to, Vec a, Vec b, Vec c) {
        const Vec u = b - a, v = c - a, p = cross(to, v);
        const float d = dot(u, p);
        if (std::fabs(d) < 1e-12f) return -1.f;
        const Vec s = from - a, q = cross(s, u);
        const float x = dot(s, p) / d, y = dot(to, q) / d, t = dot(v, q) / d;
        return x < -1e-5f || y < -1e-5f || x + y > 1.f + 1e-5f ? -1.f : t;
    }
    /** O que tapa a vista em (x, y): a que distância, e de que objeto. */
    float wall(const Lens& l, float x, float y, int64_t* who) const {
        const Vec to = l.ray(x, y);
        float best = -1.f;
        size_t n = 0;
        for (const Thing& t : bench_.scene().things) {
            if (t.hidden || n >= is_->world.nodes.size()) continue;
            const world::Node& o = is_->world.nodes[n];
            if (o.name != t.name) continue;  // uma peça sem faces não tem lugar aqui
            ++n;
            const Mat m = t.place.matrix(), back = world::inverse(m);
            const Vec a = back.point(l.eye), w = back.way(to);
            for (const world::Part& p : is_->world.meshes[static_cast<size_t>(o.mesh)]->parts) for (size_t i = 0; i + 2 < p.index.size(); i += 3)
                if (const float d = hit(a, w, p.at[p.index[i]], p.at[p.index[i + 1]], p.at[p.index[i + 2]]); d > 0 && (best < 0 || d < best)) { best = d; if (who) *who = t.id; }
        }
        return best;
    }
    bool open(const Lens& l, Vec p) const {  // vê-se, ou está atrás de alguma coisa?
        float x, y;
        if (!l.project(p, &x, &y)) return false;
        const float d = wall(l, x, y, nullptr), far = solid::length(p - l.eye);
        return d < 0 || d > far - std::max(eye_.far * 0.012f, l.unit(p) * dp(3));
    }
    /** Prende o escolhido a [to], sem o tirar do sítio. */
    void hook(int64_t to) {
        hooking_ = false; toast_.clear();
        if (!to || chosen_.count(to)) { changed(); return; }
        bool some = false;
        bench_.edit([&](Scene& s) { for (const int64_t id : chosen_) some = s.attach(id, to) || some; return some; });
        const Thing* t = bench_.scene().find(to);
        said_ = some ? std::string(tr("Preso a")) + " " + t->name : std::string(tr("Não dá: é ele que está preso a este"));
        settle(); changed();
    }
    void choose(float x, float y) {
        refresh();
        const Lens l = lens();
        const Thing* t = one();
        if (mode_ == Mode::Whole || !t) {
            int64_t who = 0;
            wall(l, x, y, &who);
            if (hooking_) { hook(who); return; }
            if (!who) { if (!many_) chosen_.clear(); }
            else if (many_) { if (!chosen_.erase(who)) chosen_.insert(who); }
            else chosen_ = {who};
            if (film_ && who) { look(false); sheet_.reveal(bench_.scene(), who); }
            changed();
            return;
        }
        const Mesh& m = *t->mesh;
        const Mat place = t->place.matrix();
        const float reach = dp(22);
        const auto put = [&](auto& set, const auto& v) { const bool had = set.count(v) != 0; if (!many_) pick_.clear(); if (had && many_) set.erase(v); else set.insert(v); };
        if (mode_ == Mode::Point) {
            std::vector<std::pair<float, int>> near;
            for (size_t i = 0; i < m.at.size(); ++i) { float px, py; if (l.project(place.point(m.at[i]), &px, &py)) if (const float d = std::hypot(px - x, py - y); d < reach) near.push_back({d, static_cast<int>(i)}); }
            std::sort(near.begin(), near.end());
            for (const auto& n : near) if (open(l, place.point(m.p(n.second)))) { put(pick_.points, n.second); changed(); return; }
        } else if (mode_ == Mode::Line) {
            std::vector<std::pair<float, std::pair<Edge, Vec>>> near;
            for (const auto& e : solid::Web(m).sides) {
                const Vec a = place.point(m.p(e.first.first)), b = place.point(m.p(e.first.second));
                float ax, ay, bx, by;
                if (!l.project(a, &ax, &ay) || !l.project(b, &bx, &by)) continue;
                const float ux = bx - ax, uy = by - ay, n = ux * ux + uy * uy, k = n > 0 ? std::max(0.f, std::min(1.f, ((x - ax) * ux + (y - ay) * uy) / n)) : 0.f;
                if (const float d = std::hypot(ax + ux * k - x, ay + uy * k - y); d < reach) near.push_back({d, {e.first, a + (b - a) * k}});
            }
            std::sort(near.begin(), near.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
            for (const auto& n : near) if (open(l, n.second.second)) { put(pick_.lines, n.second.first); changed(); return; }
        } else {
            const Mat back = world::inverse(place);
            const Vec a = back.point(l.eye), w = back.way(l.ray(x, y));
            float best = -1.f;
            int face = -1;
            std::vector<std::array<int, 3>> tri;
            for (size_t f = 0; f < m.faces.size(); ++f) {
                tri.clear();
                solid::triangles(m, m.faces[f], &tri);
                for (const auto& k : tri) if (const float d = hit(a, w, m.p(k[0]), m.p(k[1]), m.p(k[2])); d > 0 && (best < 0 || d < best)) { best = d; face = static_cast<int>(f); }
            }
            if (face >= 0) { put(pick_.sides, face); changed(); return; }
        }
        if (!many_) pick_.clear();
        changed();
    }

    // ---------- as pegas ----------
    /** Há alguma coisa em que mexer? [at]: o meio dela; [axes]: para onde apontam as pegas. */
    bool grip(Vec* at, Vec axes[3]) const {
        for (int i = 0; i < 3; ++i) axes[i] = axisOf(i);
        const Scene& s = bench_.scene();
        if (open_ == Open::Work || mode_ == Mode::Sculpt || playing_) return false;
        if (mode_ == Mode::Whole) {
            if (chosen_.empty()) return false;
            Vec c;
            for (const int64_t id : chosen_) c = c + s.find(id)->place.at;
            *at = c * (1.f / static_cast<float>(chosen_.size()));
        } else {
            const Thing* t = one();
            const std::set<int> p = t ? solid::pointsOf(*t->mesh, pick_) : std::set<int>();
            if (p.empty()) return false;
            Vec c;
            for (const int i : p) c = c + t->mesh->p(i);
            *at = t->place.matrix().point(c * (1.f / static_cast<float>(p.size())));
        }
        if (const Thing* t = one(); t && tool_ == Tool::Size) for (int i = 0; i < 3; ++i) { world::Place q; q.turn = t->place.turn; axes[i] = q.matrix().way(axes[i]); }
        return true;
    }
    static constexpr float kArm = 74.f;  // o tamanho das pegas, em dp
    static constexpr uint32_t kAxis[3] = {0xFF46A758, 0xFF3E7BFA, 0xFFE5484D};
    static uint32_t lit(uint32_t c, float k) {
        const auto part = [&](int s) { return static_cast<uint32_t>(std::min(255.f, static_cast<float>(c >> s & 255) * k)) << s; };
        return (c & 0xFF000000u) | part(16) | part(8) | part(0);
    }
    /** Uma face de uma pega, se está virada para quem olha, com a luz a vir de cima e de lado. */
    static void facet(wire::Marks* m, const Lens& l, Vec a, Vec b, Vec c, Vec out, uint32_t tint) {
        if (dot(out, l.eye - a) <= 0) return;
        m->fills.push_back({{a, b, c}, lit(tint, 0.72f + 0.4f * std::max(0.f, dot(world::unit(out), world::unit(l.place.way({-0.4f, 0.8f, 0.45f})))))});
    }
    /** A ponta de uma seta: um cone de verdade, para se ver de qualquer lado para onde aponta. */
    static void cone(wire::Marks* m, const Lens& l, Vec base, Vec way, float wide, uint32_t c) {
        const Vec n = world::unit(way), u = world::unit(cross(n, std::fabs(n.y) < 0.8f ? Vec{0, 1, 0} : Vec{1, 0, 0})), v = cross(n, u), tip = base + way;
        const float slope = wide / std::max(1e-9f, solid::length(way));
        constexpr int k = 16;
        for (int i = 0; i < k; ++i) {
            const float a = 6.2831853f * static_cast<float>(i) / k, b = 6.2831853f * static_cast<float>(i + 1) / k, h = (a + b) * 0.5f;
            const Vec p = base + (u * std::cos(a) + v * std::sin(a)) * wide, q = base + (u * std::cos(b) + v * std::sin(b)) * wide;
            facet(m, l, base, q, p, n * -1.f, c);
            facet(m, l, p, q, tip, u * std::cos(h) + v * std::sin(h) + n * slope, c);
        }
    }
    /** O cubo na ponta de um eixo: puxa-se para esticar, empurra-se para comprimir. */
    static void block(wire::Marks* m, const Lens& l, Vec at, Vec a, Vec b, Vec c, float half, uint32_t tint) {
        const Vec e[3] = {a * half, b * half, c * half};
        for (int i = 0; i < 3; ++i) for (const float s : {-1.f, 1.f}) {
            const Vec o = at + e[i] * s, u = e[(i + 1) % 3], v = e[(i + 2) % 3];
            facet(m, l, o + u + v, o + u * -1.f + v, o - u - v, e[i] * s, tint);
            facet(m, l, o + u + v, o - u - v, o + u - v, e[i] * s, tint);
        }
    }
    std::shared_ptr<const wire::Marks> handles(const Lens& l) const {
        auto m = std::make_shared<wire::Marks>();
        Vec at, ax[3];
        if (mode_ == Mode::Sculpt) ring(l, m.get());
        if (!grip(&at, ax)) return m;
        const float r = l.unit(at) * dp(kArm);
        const Vec to = world::unit(l.eye - at);
        int order[3] = {0, 1, 2};  // o eixo que aponta para quem olha pinta-se por cima
        std::sort(order, order + 3, [&](int a, int b) { return dot(ax[a], to) < dot(ax[b], to); });
        for (const int i : order) {
            const uint32_t c = drag_ == Drag::Handle && handle_ == i ? 0xFFFFD60A : drag_ == Drag::Handle ? (kAxis[i] & 0xFFFFFFu) | 0x50000000u : kAxis[i];
            if (tool_ == Tool::Turn) {
                const Vec u = ax[(i + 1) % 3], v = ax[(i + 2) % 3];
                constexpr int n = 64;
                for (int k = 0; k < n; ++k) {
                    const float a = 6.2831853f * static_cast<float>(k) / n, b = 6.2831853f * static_cast<float>(k + 1) / n;
                    const Vec p = u * std::cos(a) + v * std::sin(a), q = u * std::cos(b) + v * std::sin(b);
                    const bool behind = back(ax[i], p, to);  // a metade de trás vê-se menos
                    m->line(at + p * r, at + q * r, behind ? (c & 0xFFFFFFu) | 0x38000000u : c, dp(behind ? 1.5f : 3.f));
                }
                const Vec flat = to - ax[i] * dot(ax[i], to);  // duas setas no aro, no sítio mais perto de quem olha: é para os dois lados que ele roda
                if (solid::length(flat) > 0.2f) {
                    const Vec p = world::unit(flat), way = cross(ax[i], p);
                    for (const float s : {-1.f, 1.f}) cone(m.get(), l, at + p * r + way * (r * 0.05f * s), way * (r * 0.24f * s), r * 0.095f, c);
                }
                continue;
            }
            const Vec end = at + ax[i] * r;
            m->line(at, end, c, dp(3.5f));
            if (tool_ == Tool::Size) block(m.get(), l, end + ax[i] * (r * 0.1f), ax[i], ax[(i + 1) % 3], ax[(i + 2) % 3], r * 0.1f, c);
            else cone(m.get(), l, end - ax[i] * (r * 0.02f), ax[i] * (r * 0.36f), r * 0.125f, c);
        }
        if (tool_ != Tool::Turn) { m->dot(at, theme::kNight, dp(17)); m->dot(at, drag_ == Drag::Handle && handle_ == 3 ? 0xFFFFD60A : 0xFFFFFFFF, dp(13)); }
        return m;
    }
    /** O ponto [p] do aro à volta de [axis] fica do lado de trás? Visto de frente, o aro inteiro está à mão. */
    static bool back(Vec axis, Vec p, Vec to) { return std::fabs(dot(axis, to)) < 0.8f && dot(p, to) < -0.05f; }
    /** A pega debaixo do dedo: 0 a 2 os eixos, 3 o meio, -1 nenhuma. */
    int grabbed(float x, float y) const {
        Vec at, ax[3];
        if (!grip(&at, ax)) return -1;
        const Lens l = lens();
        const float r = l.unit(at) * dp(kArm);
        float cx, cy, best = dp(24);
        l.project(at, &cx, &cy);
        int who = -1;
        if (tool_ != Tool::Turn && std::hypot(x - cx, y - cy) < dp(17)) return 3;
        const Vec to = world::unit(l.eye - at);
        for (int i = 0; i < 3; ++i) {
            const auto near = [&](Vec a, Vec b) {
                float px, py, qx, qy;
                l.project(a, &px, &py); l.project(b, &qx, &qy);
                const float ux = qx - px, uy = qy - py, n = ux * ux + uy * uy, k = n > 0 ? std::max(0.f, std::min(1.f, ((x - px) * ux + (y - py) * uy) / n)) : 0.f;
                const float d = std::hypot(px + ux * k - x, py + uy * k - y);
                if (d < best) { best = d; who = i; }
            };
            if (tool_ != Tool::Turn) { near(at + ax[i] * (r * 0.25f), at + ax[i] * (r * 1.32f)); continue; }
            const Vec u = ax[(i + 1) % 3], v = ax[(i + 2) % 3];
            for (int k = 0; k < 48; ++k) {
                const float a = 6.2831853f * static_cast<float>(k) / 48, b = 6.2831853f * static_cast<float>(k + 1) / 48;
                const Vec p = u * std::cos(a) + v * std::sin(a);
                if (!back(ax[i], p, to)) near(at + p * r, at + (u * std::cos(b) + v * std::sin(b)) * r);
            }
        }
        return who;
    }
    /** Onde a linha de vista passa mais perto da reta que sai de [at] por [w]. */
    static float along(const Lens& l, float x, float y, Vec at, Vec w) {
        const Vec to = l.ray(x, y), s = at - l.eye;
        const float b = dot(w, to), q = 1.f - b * b;
        return q < 1e-3f ? 0.f : (b * dot(to, s) - dot(w, s)) / q;
    }
    static float snap(float v, float step, bool on) { return on ? std::round(v / step) * step : v; }
    static std::string number(float v, int digits = 2) {
        char b[32];
        std::snprintf(b, sizeof b, "%.*f", digits, static_cast<double>(std::fabs(v) < 0.005f ? 0.f : v));
        if (lang::now() != lang::kEnglish) for (char& c : b) if (c == '.') c = ',';
        return b;
    }
    /** O dedo na pega: muda-se o que está escolhido, sempre a partir de como estava. */
    void pull(float x, float y) {
        const Lens l = lens();
        Vec by;
        world::Turn turn;
        float size[3] = {1, 1, 1}, swung = 0;
        float cx, cy;
        l.project(hub_, &cx, &cy);
        if (tool_ == Tool::Move) {
            if (handle_ == 3) {
                const float u = l.unit(hub_);
                by = l.place.way({(x - gx_) * u, -(y - gy_) * u, 0});
                for (int i = 0; i < 3; ++i) part(by, i) = snap(part(by, i), kStep, magnet_);
                note_ = "X " + number(by.z) + "   Y " + number(by.x) + "   Z " + number(by.y);
            } else {
                const float d = snap(along(l, x, y, hub_, axes_[handle_]) - along(l, gx_, gy_, hub_, axes_[handle_]), kStep, magnet_);
                by = axes_[handle_] * d;
                note_ = std::string(1, kAxisName[handle_]) + " " + number(d);
            }
        } else if (tool_ == Tool::Turn) {
            const Vec w = axes_[handle_], to = world::unit(l.eye - hub_);
            float a;
            if (const float face = dot(w, to); std::fabs(face) > 0.25f) a = -std::remainder(std::atan2(y - cy, x - cx) - std::atan2(gy_ - cy, gx_ - cx), 6.2831853f) * (face > 0 ? 1.f : -1.f);
            else {  // de lado o aro é uma linha: conta o que se anda ao longo dela
                const Vec go = world::unit(cross(w, to));
                float ex, ey;
                l.project(hub_ + go * (l.unit(hub_) * dp(kArm)), &ex, &ey);
                const float n = std::max(1.f, std::hypot(ex - cx, ey - cy));
                a = ((x - gx_) * (ex - cx) + (y - gy_) * (ey - cy)) / (n * dp(kArm));
            }
            turned_ += std::remainder(a - turned_, 6.2831853f);
            const float q = snap(turned_, 0.2617994f, magnet_);
            turn = about(w, q); swung = q;
            note_ = std::string(1, kAxisName[handle_]) + " " + number(q * 57.29578f, 0) + "°";
        } else {
            float k;
            if (handle_ == 3) k = std::exp(((x - gx_) - (y - gy_)) / dp(120));
            else { const float a = along(l, gx_, gy_, hub_, axes_[handle_]); k = std::fabs(a) > 1e-6f ? along(l, x, y, hub_, axes_[handle_]) / a : 1.f; }
            k = std::max(handle_ == 3 ? 0.01f : mode_ == Mode::Whole ? 0.01f : -20.f, std::min(100.f, snap(k, 0.1f, magnet_)));
            if (magnet_ && std::fabs(k) < 0.05f && mode_ == Mode::Whole) k = 0.1f;
            for (int i = 0; i < 3; ++i) if (handle_ == 3 || handle_ == i) size[i] = k;
            note_ = (handle_ == 3 ? std::string() : std::string(1, kAxisName[handle_]) + " ") + number(k * 100.f, 0) + "%";
        }
        const Vec hub = hub_;
        if (open_ == Open::Pivot) bench_.preview([&](Scene& s) { Thing* t = s.find(*chosen_.begin()); if (t) maker::pivot(&s, t, hub + by); s.follow(); return t != nullptr; });
        else if (mode_ == Mode::Whole) bench_.preview([&](Scene& s) {
            for (const int64_t id : chosen_) {
                Thing* t = s.find(id);
                if (!t || s.under(*t, chosen_)) continue;  // vai com aquele a quem está preso
                world::Place spin;
                spin.turn = turn;
                const Mat round = spin.matrix();
                const auto go = [&](world::Place& p) {
                    if (tool_ == Tool::Move) p.at = p.at + by;
                    else if (tool_ == Tool::Turn) { p.at = hub + round.way(p.at - hub); p.turn = times(turn, p.turn); }
                    else for (int i = 0; i < 3; ++i) { part(p.size, i) *= size[i]; if (chosen_.size() > 1) part(p.at, i) = part(hub_, i) + (part(p.at, i) - part(hub_, i)) * size[i]; }
                };
                if (!film_) s.rework(t, go, turn);  // fora da animação, ela vai toda com o objeto
                else { go(t->place); if (tool_ == Tool::Turn) note(s, t, axes_[handle_], swung); else note(s, t); }
            }
            s.follow();
            return true;
        });
        else shape([&](Mesh& m, const Mat& place) {
            const Mat back = world::inverse(place);
            world::Place q;
            q.turn = turn;
            const Mat spin = q.matrix();
            for (const int i : solid::pointsOf(m, pick_)) {
                Vec v = place.point(m.p(i));
                if (tool_ == Tool::Move) v = v + by;
                else if (tool_ == Tool::Turn) v = hub + spin.way(v - hub);
                else { Vec o = v - hub, n = hub; for (int k = 0; k < 3; ++k) n = n + axes_[k] * (dot(o, axes_[k]) * size[k]); v = n; }
                m.p(i) = back.point(v);
            }
            return true;
        });
        ++look_;
    }
    /** Muda a peça em que se modela, a partir de como estava antes do gesto. */
    template <class F> bool shape(F&& f) {
        const int64_t id = chosen_.empty() ? 0 : *chosen_.begin();
        return bench_.preview([&](Scene& s) {
            Thing* t = s.find(id);
            if (!t) return false;
            Mesh m = *t->mesh;
            if (!f(m, t->place.matrix())) return false;
            t->mesh = std::make_shared<const Mesh>(std::move(m));
            return true;
        });
    }

    // ---------- gestos ----------
    void release() { fingers_.clear(); act_ = Act::None; item_ = 0; drag_ = Drag::None; most_ = 0; handle_ = -1; roamed_ = false; }
    void press(float x, float y, int64_t t) {
        down_ = t; roamed_ = false; most_ = 1; panned_ = y; act_ = Act::None; drag_ = Drag::None;
        for (const Zone& z : zones()) if (z.box.has(x, y)) { act_ = z.act; item_ = z.i; break; }
        if (act_ == Act::None && open_ != Open::None && open_ != Open::Work && panelBox().has(x, y)) act_ = Act::Card;
        if (act_ == Act::None && film_ && sheet_.box().has(x, y)) act_ = Act::Card;
        if (act_ == Act::Ruler || act_ == Act::Track) {
            open_ = Open::None;
            hold_ = 0;
            if (act_ == Act::Ruler) { stop(); drag_ = Drag::Needle; go(static_cast<float>(sheet_.at(bench_.scene(), x))); }
            else if (sheet_.hit(bench_.scene(), x, y, &hold_, &holdAt_)) holdWas_ = holdAt_; else hold_ = 0;
            base();
            return;
        }
        if (act_ == Act::None) {
            if (through_ && playing_) stop();
            if (open_ != Open::None && open_ != Open::Work && !painting() && open_ != Open::Light && open_ != Open::Mask && open_ != Open::Pivot) open_ = Open::None;  // tocar fora fecha; a cor fica, para se ver
            act_ = Act::Stage;
            if (mode_ == Mode::Sculpt && touchClay(x, y)) { drag_ = Drag::Stroke; return; }
            if (const int h = grabbed(x, y); h >= 0) {
                drag_ = Drag::Handle; handle_ = h; gx_ = x; gy_ = y; turned_ = 0;
                grip(&hub_, axes_);
                ++look_;
            } else base();
            return;
        }
        if (act_ == Act::Square || act_ == Act::Hue || act_ == Act::Slider || act_ == Act::Grain || act_ == Act::Knob || act_ == Act::Amount || act_ == Act::Wide || act_ == Act::Force || act_ == Act::Many2) { drag_ = Drag::Value; value(x, y); }
    }
    void base() { eye0_ = eye_; for (auto& f : fingers_) { f.second.x0 = f.second.x; f.second.y0 = f.second.y; } }
    void move(int64_t) {
        const Finger& a = fingers_.begin()->second;
        for (const auto& f : fingers_) if (std::hypot(f.second.x - f.second.x0, f.second.y - f.second.y0) > dp(7)) roamed_ = true;
        if (drag_ == Drag::Value) { value(a.x, a.y); return; }
        if (drag_ == Drag::Needle) { go(static_cast<float>(sheet_.at(bench_.scene(), a.x))); return; }
        if (!roamed_) return;
        if (act_ == Act::Track) { slide(); return; }
        if ((act_ == Act::Photo || act_ == Act::Photos) && open_ == Open::Photos) { album_.pan(photos, panelBox(), panned_ - a.y); panned_ = a.y; ++look_; return; }
        if (drag_ == Drag::Handle) { pull(a.x, a.y); return; }
        if (act_ != Act::Stage) return;
        if (fingers_.size() == 1) {
            if (most_ > 1) return;  // sobrou um dedo de dois: não roda
            if (drag_ != Drag::Orbit) { drag_ = Drag::Orbit; base(); }
            const float whole = 3.1415927f / stage();
            eye_.turn = std::remainder(eye0_.turn - (a.x - a.x0) * whole, 6.2831853f);
            eye_.tilt = std::max(-1.5707f, std::min(1.5707f, eye0_.tilt + (a.y - a.y0) * whole));
            ++look_;
        } else if (fingers_.size() == 2) {
            drag_ = Drag::Hands;
            const Finger& b = std::next(fingers_.begin())->second;
            const float was = std::max(dp(20), std::hypot(b.x0 - a.x0, b.y0 - a.y0)), now = std::max(dp(20), std::hypot(b.x - a.x, b.y - a.y));
            eye_ = eye0_;
            const Lens l0 = lens();
            const float grow = now / was, W = static_cast<float>(w_) * 0.5f, H = l0.cy;
            eye_.far = std::max(0.05f, std::min(400.f, eye0_.far / grow));
            // o que estava entre os dedos continua entre os dedos
            const float mx = (a.x0 + b.x0) * 0.5f - W, my = (a.y0 + b.y0) * 0.5f - H, nx = (a.x + b.x) * 0.5f - W, ny = (a.y + b.y) * 0.5f - H;
            const float u0 = l0.far / l0.k, u1 = u0 * eye_.far / eye0_.far;
            eye_.to = eye0_.to + l0.place.way({mx * u0 - nx * u1, -(my * u0 - ny * u1), 0});
            ++look_;
        }
    }
    /** Os dedos na folha: um leva o keyframe em que pegou, ou a folha; dois aproximam-na. */
    void slide() {
        Finger& a = fingers_.begin()->second;
        const Scene& s = bench_.scene();
        if (fingers_.size() == 2) {
            const Finger& b = std::next(fingers_.begin())->second;
            const float was = std::max(dp(24), std::fabs(b.x0 - a.x0)), now = std::max(dp(24), std::fabs(b.x - a.x)), mid = (a.x + b.x) * 0.5f;
            sheet_.zoom(s, now / was, sheet_.under(s, (a.x0 + b.x0) * 0.5f), mid);
            base(); ++look_;
            return;
        }
        if (most_ > 1) return;
        if (!hold_) { drag_ = Drag::Roll; sheet_.scroll(s, a.x - a.x0, a.y - a.y0); base(); ++look_; return; }
        if (drag_ != Drag::Key) { stop(); pickRow(hold_); drag_ = Drag::Key; }
        const int to = sheet_.at(s, a.x);
        if (to == holdAt_) return;
        holdAt_ = to;
        bench_.preview([&](Scene& n) { if (hold_ == dope::kCamera) return key3d::carry(n.sights, holdWas_, to); Thing* t = n.find(hold_); return t && key3d::carry(t->keys, holdWas_, to); });
        note_ = std::to_string(to);
        sheet_.now = static_cast<float>(to);
        settle();
    }
    void undo(int64_t t) { if (open_ == Open::Work) { back(); check(); return; } if (bench_.undo()) check(); else say(tr("Não há nada para desfazer"), t, 1400); }
    void redo(int64_t t) { if (open_ == Open::Work) return; if (bench_.redo()) check(); else say(tr("Não há nada para refazer"), t, 1400); }

    // ---------- esculpir ----------
    static constexpr float kThin = 5.f, kThick = 120.f;  // o raio do pincel no ecrã, em dp
    /** Há barro na mão, e é o que se vê? */
    bool moulding() const { return mode_ == Mode::Sculpt && kneader_.ready(); }
    /** Põe o objeto [n] na cena, no lugar do que lá estava: um passo de desfazer. */
    const Thing* keepThing(const Thing& n) {
        bench_.edit([&](Scene& s) { Thing* o = s.find(n.id); if (!o) return false; *o = n; return true; });
        return bench_.scene().find(n.id);
    }
    /** Uma volta: o barro acompanha a cena, e o que se preparou noutro fio entra. true = é preciso voltar a desenhar. */
    bool knead() {
        if (mode_ == Mode::Sculpt) if (const Thing* t = one()) { const uint64_t was = kneader_.ready() ? kneader_.clay()->live().stir : 0; kneader_.follow(*t); if (kneader_.ready() && kneader_.clay()->live().stir != was) ++look_; }
        const bool fresh = kneader_.poll([&](int64_t id, const std::shared_ptr<const Mesh>& m) {
            Thing n = *bench_.scene().find(id);
            n.mesh = m; n.soft = 0; n.mirror = 0; n.round = true; n.mask.reset();
            return keepThing(n);
        }, [&](int64_t id) { return bench_.scene().find(id); });
        if (fresh) { detail_ = std::max(sculpt::Sculptor::kLeast, std::min(sculpt::Sculptor::kMost, static_cast<int>(one()->mesh->faces.size()))); changed(); }
        return fresh;
    }
    bool aim(float x, float y, sculpt::Hit* h) const { const Lens l = lens(); const Thing* t = one(); return t && kneader_.look(*t, l.eye, l.ray(x, y), h); }
    /** O dedo pousou no barro? O traço só começa quando ele andar, ou quando sair. */
    bool touchClay(float x, float y) {
        if (!moulding() || kneader_.busy() || !aim(x, y, &hit_)) return false;
        const Lens l = lens();
        kneader_.tip.radius = dp(wide_) * l.unit(sculpt::Sculptor::seat(*one()).point(hit_.at));
        cutX_ = x; cutY_ = y;
        over_ = true;
        ++look_;
        return true;
    }
    /** O dedo andou até (x, y). */
    void carve(float x, float y) {
        if (!kneader_.stroking()) {
            if (std::hypot(x - cutX_, y - cutY_) < dp(3)) return;
            kneader_.begin(hit_);
            if (!sculpt::hauls(kneader_.tip.brush)) kneader_.dab(hit_);
        }
        const Lens l = lens();
        if (sculpt::hauls(kneader_.tip.brush)) {
            const world::Mat at = sculpt::Sculptor::seat(*one());
            const float u = l.unit(at.point(hit_.at));
            const Vec by = l.place.way({(x - cutX_) * u, -(y - cutY_) * u, 0});
            kneader_.haul(*one(), by);
            hit_.at = hit_.at + world::inverse(at).way(by);
            cutX_ = x; cutY_ = y;
        } else {
            const float step = std::max(1.f, dp(wide_) * sculpt::kEvery), far = std::hypot(x - cutX_, y - cutY_);
            const int n = static_cast<int>(far / step);
            const float ux = far > 0 ? (x - cutX_) / far : 0, uy = far > 0 ? (y - cutY_) / far : 0;
            for (int i = 0; i < n; ++i) { cutX_ += ux * step; cutY_ += uy * step; if (sculpt::Hit h; aim(cutX_, cutY_, &h)) { hit_ = h; kneader_.dab(h); } }
        }
        ++look_;
    }
    /** Pega num pincel de esculpir. */
    void wield(sculpt::Brush b, int64_t t) {
        kneader_.tip.brush = b;
        shelf_ = sculpt::familyOf(b);
        last_[static_cast<size_t>(shelf_)] = b;
        open_ = b == sculpt::Brush::Mask ? Open::Mask : Open::None;
        if (sculpt::fine(b) && one() && one()->mesh->faces.size() < 50000 && !std::exchange(hinted_, true)) say(tr("Para a textura sair mais fina, sobe o Detalhe"), t, 2600);
        ++look_;
    }
    /** Só um toque, sem arrastar. */
    void prod() { if (sculpt::hauls(kneader_.tip.brush)) return; kneader_.begin(hit_); for (int i = 0; i < 3; ++i) { if (i && !aim(cutX_, cutY_, &hit_)) break; kneader_.dab(hit_); } }
    void endStroke(bool keep) {
        over_ = false;
        if (!kneader_.stroking()) return;
        if (const Thing* t = one()) kneader_.end(*t, keep, [&](const Thing& n) { return keepThing(n); });
        ++look_;
    }
    /** O aro do pincel: onde está o dedo, deitado na pele; ou ao meio, enquanto se acerta o tamanho. */
    void ring(const Lens& l, wire::Marks* m) const {
        const auto round = [&](Vec c, Vec n, float r, uint32_t color, float w) {
            const Vec u = world::unit(cross(n, std::fabs(n.y) < 0.9f ? Vec{0, 1, 0} : Vec{1, 0, 0})), v = cross(n, u);
            constexpr int k = 48;
            for (int i = 0; i < k; ++i) {
                const float a = 6.2831853f * static_cast<float>(i) / k, b = 6.2831853f * static_cast<float>(i + 1) / k;
                m->line(c + u * (std::cos(a) * r) + v * (std::sin(a) * r), c + u * (std::cos(b) * r) + v * (std::sin(b) * r), color, w);
            }
        };
        if (sizing_) { const Vec c = l.eye + l.ahead * l.far; const float r = dp(wide_) * l.unit(c); round(c, l.ahead, r, 0xC0101318, dp(3)); round(c, l.ahead, r, 0xFFFFFFFF, dp(1.5f)); return; }
        if (!over_ || !moulding()) return;
        const world::Mat at = sculpt::Sculptor::seat(*one());
        for (int s = 0; s < 8; ++s) if ((s & kneader_.tip.mirror) == s) {
            const auto turned = [&](Vec v) { return Vec{s & 1 ? -v.x : v.x, s & 2 ? -v.y : v.y, s & 4 ? -v.z : v.z}; };
            const Vec c = at.point(turned(hit_.at)), n = at.way(turned(hit_.normal));
            round(c, n, kneader_.tip.radius, s ? 0x50101318 : 0xA0101318, dp(3));
            round(c, n, kneader_.tip.radius, s ? 0x80FFFFFF : 0xFFFFFFFF, dp(1.5f));
        }
    }
    /** Os cantos da caixa de uma peça fina: as linhas dela eram tantas que a tapavam. */
    void corners(const Thing& t, uint32_t c, wire::Marks* m) const {
        Vec lo = t.mesh->at[0], hi = lo;
        for (const Vec& p : t.mesh->at) { lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)}; hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)}; }
        for (int a = 0; a < 3; ++a) if (t.mirror >> a & 1) { float& l = a == 0 ? lo.x : a == 1 ? lo.y : lo.z; float& h = a == 0 ? hi.x : a == 1 ? hi.y : hi.z; const float r = std::max(std::fabs(l), std::fabs(h)); l = -r; h = r; }
        const Mat at = t.place.matrix();
        const Vec s = (hi - lo) * 0.18f;
        for (int i = 0; i < 8; ++i) {
            const Vec p{i & 1 ? hi.x : lo.x, i & 2 ? hi.y : lo.y, i & 4 ? hi.z : lo.z};
            for (const Vec d : {Vec{i & 1 ? -s.x : s.x, 0, 0}, Vec{0, i & 2 ? -s.y : s.y, 0}, Vec{0, 0, i & 4 ? -s.z : s.z}}) m->line(at.point(p), at.point(p + d), c, dp(1.75f));
        }
    }
    /** O que cada pincel faz à pele, vista de lado: a linha, e a parte que ele mexeu acesa. */
    void brushSign(Painter& g, sculpt::Brush b, const Box& p, uint32_t c, uint32_t hot) const {
        const float cx = p.x + p.w * 0.5f, cy = p.y + p.h * 0.5f + dp(4), w = dp(1.75f);
        using B = sculpt::Brush;
        if (static_cast<int>(b) >= sculpt::kFamilyAt[1] && b != B::Scrape && b != B::Fill && b != B::Twirl) {  // os que têm relevo mostram-no
            const int sw = static_cast<int>(std::min(p.w - dp(7), dp(43))), sh = static_cast<int>(dp(25));
            std::vector<uint8_t>& pic = swatches_[{static_cast<int>(b), sw}];
            if (pic.empty()) pic = sculpt::relief::swatch(b, sw, sh);
            g.image(pic, sw, sh, {std::round(cx - static_cast<float>(sw) * 0.5f), std::round(p.y + dp(1)), static_cast<float>(sw), static_cast<float>(sh)}, dp(5));
            return;
        }
        std::vector<std::array<float, 2>> v;
        const auto trail = [&](uint32_t base, float from, float to) {
            for (size_t i = 0; i + 1 < v.size(); ++i) g.capsule(cx + dp(v[i][0]), cy - dp(v[i][1]), cx + dp(v[i + 1][0]), cy - dp(v[i + 1][1]), w, v[i][0] >= from && v[i + 1][0] <= to ? hot : base);
        };
        const auto curve = [&](auto&& f) { for (int i = -14; i <= 14; ++i) v.push_back({static_cast<float>(i), f(static_cast<float>(i))}); };
        switch (b) {
            case B::Clay: curve([](float x) { const float k = std::max(0.f, std::min(1.f, (9.f - std::fabs(x)) / 3.f)); return 7.f * k; }); trail(c, -9, 9); break;
            case B::Draw: curve([](float x) { const float d = std::min(1.f, std::fabs(x) / 9.f), q = 1 - d * d; return 10.f * q * q; }); trail(c, -9, 9); break;
            case B::Inflate:
                g.capsule(cx - dp(14), cy, cx - dp(4), cy, w, c); g.capsule(cx + dp(4), cy, cx + dp(14), cy, w, c);
                for (int i = 0; i <= 20; ++i) { const float a = -1.0f + 5.14f * static_cast<float>(i) / 20.f; v.push_back({7.f * std::cos(a), 6.f + 7.f * std::sin(a)}); }
                trail(hot, -20, 20);
                break;
            case B::Crease: curve([](float x) { const float d = std::min(1.f, std::fabs(x) / 5.f), q = 1 - d; return 7.f - 11.f * q * q; }); trail(c, -5, 5); break;
            case B::Pinch:
                curve([](float x) { const float d = std::min(1.f, std::fabs(x) / 8.f), q = 1 - d; return 11.f * q * q * q - 1.f; });
                trail(c, -4, 4);
                for (const float s : {-1.f, 1.f}) { const float x = cx + s * dp(5), y = cy - dp(7); g.capsule(x + s * dp(7), y, x, y, dp(1.25f), hot); g.capsule(x, y, x + s * dp(3), y - dp(3), dp(1.25f), hot); g.capsule(x, y, x + s * dp(3), y + dp(3), dp(1.25f), hot); }
                break;
            case B::Flatten: curve([](float x) { const float d = std::min(1.f, std::fabs(x) / 12.f), q = 1 - d * d; return std::min(5.f, 13.f * q * q); }); trail(c, -8, 8); break;
            case B::Smooth: curve([](float x) { return x < 0 ? 3.f + 4.f * std::sin(x * 1.35f) : 3.f; }); trail(c, 0, 14); break;
            case B::Grab: curve([](float x) { const float d = std::min(1.f, std::fabs(x - 2.f) / 10.f), q = 1 - d * d; return 8.f * q; }); trail(c, -8, 12); g.capsule(cx + dp(2), cy - dp(10), cx + dp(2), cy - dp(16), w, hot); g.capsule(cx + dp(2), cy - dp(16), cx - dp(1.5f), cy - dp(12.5f), w, hot); g.capsule(cx + dp(2), cy - dp(16), cx + dp(5.5f), cy - dp(12.5f), w, hot); break;
            case B::Pull: v = {{-14, 0}, {-7, 0}, {-4, 1}, {-2, 4}, {-1, 8}, {2, 12}, {7, 14}, {10, 13}, {6, 11}, {4, 8}, {4, 4}, {6, 1}, {9, 0}, {14, 0}}; for (size_t i = 0; i + 1 < v.size(); ++i) g.capsule(cx + dp(v[i][0]), cy - dp(v[i][1]), cx + dp(v[i + 1][0]), cy - dp(v[i + 1][1]), w, i > 1 && i < 11 ? hot : c); break;
            case B::Scrape: curve([](float x) { return x > -4 && x < 6 ? 3.f : 3.f + 5.f * std::fabs(std::sin(x * 0.75f)); }); trail(c, -4, 6); break;
            case B::Fill: curve([](float x) { return x > -7 && x < 7 ? 7.f : 7.f - 6.f * std::fabs(std::sin(x * 0.5f)); }); trail(c, -7, 7); break;
            case B::Twirl: for (int i = 0; i <= 40; ++i) { const float a = 0.34f * static_cast<float>(i), q = 10.f * static_cast<float>(i) / 40.f; v.push_back({q * std::cos(a), 4.f + q * std::sin(a) * 0.95f}); } trail(hot, -20, 20); break;
            default: break;
            case B::Mask: {
                const float y = cy - dp(4), r = dp(9);
                std::vector<float> half{26};
                for (int i = 0; i <= 25; ++i) { const float a = 1.5707963f + 3.1415927f * static_cast<float>(i) / 25.f; half.push_back(cx + r * std::cos(a)); half.push_back(y + r * std::sin(a)); }
                g.polys(half, hot);
                for (int i = 0; i < 24; ++i) { const float a = 0.2617994f * static_cast<float>(i), e = a + 0.2617994f; g.capsule(cx + r * std::cos(a), y + r * std::sin(a), cx + r * std::cos(e), y + r * std::sin(e), w, c); }
                break;
            }
        }
    }

    // ---------- ferramentas ----------
    /** Há algum dos escolhidos em que [f] seja verdade? */
    template <class F> bool any(F&& f) const { for (const Thing& o : bench_.scene().things) if (chosen_.count(o.id) && f(o)) return true; return false; }
    /** A doca de baixo: o que se usa mais, à vista; o resto numa família. */
    std::vector<Act> strip() const {
        if (mode_ == Mode::Sculpt) return {};  // os pincéis têm a doca deles
        if (mode_ == Mode::Whole) {
            std::vector<Act> k{Act::Add};
            if (chosen_.empty()) return k;
            k.insert(k.end(), {Act::Twin, Act::Soft, Act::Mirror});
            if (chosen_.size() == 1) k.push_back(Act::Forge);
            k.push_back(Act::Kin);
            if (any([](const Thing& o) { return o.soft || o.mirror; })) k.push_back(Act::Bake);
            if (chosen_.size() > 1) k.push_back(Act::Unite);
            k.push_back(Act::Trash);
            return k;
        }
        if (pick_.empty()) return {Act::All};
        if (mode_ == Mode::Point) return {Act::All, Act::Join, Act::Fill, Act::Melt, Act::Trash};
        if (mode_ == Mode::Line) return {Act::All, Act::Loop, Act::Extrude, Act::Bevel, Act::Cut, Act::Kin, Act::Trash};
        return {Act::All, Act::Extrude, Act::Inset, Act::Bevel, Act::Divide, Act::Kin, Act::Trash};
    }
    /** O que está dentro da família: onde o objeto fica, ou o resto das ferramentas de arestas e de faces. */
    std::vector<Act> kin() const {
        if (film_ || mode_ == Mode::Sculpt) return {};
        if (mode_ == Mode::Whole) {
            if (chosen_.empty()) return {};
            std::vector<Act> k{Act::Ground};
            if (chosen_.size() == 1) k.push_back(Act::Pivot);
            if (bench_.scene().things.size() > chosen_.size()) k.push_back(Act::Hook);
            if (any([](const Thing& o) { return o.parent != 0; })) k.push_back(Act::Free);
            return k;
        }
        if (pick_.empty()) return {};
        if (mode_ == Mode::Line) return {Act::Bridge, Act::Fill, Act::Melt};
        if (mode_ != Mode::Side) return {};
        std::vector<Act> k{Act::Apart, Act::Flip};
        if (pick_.sides.size() > 1) k.insert(k.begin(), {Act::Bridge, Act::Melt});
        return k;
    }
    /** Moldar: o que muda a peça inteira de uma vez. */
    std::vector<Act> mold() const {
        if (film_ || mode_ != Mode::Whole || !one()) return {};
        return {Act::Chain, Act::Around, Act::Twist, Act::Curl, Act::Taper, Act::Shell, Act::Puff};
    }
    /** O botão da doca que guarda a família aberta, e o que ela tem. */
    Act keeper() const { return open_ == Open::Forge ? Act::Forge : Act::Kin; }
    std::vector<Act> family() const { return open_ == Open::Forge ? mold() : kin(); }
    static const char* nameOf(Act a) {
        switch (a) {
            case Act::Add: return tr("Adicionar");
            case Act::Twin: return tr("Duplicar");
            case Act::Soft: return tr("Suavizar");
            case Act::Mirror: return tr("Espelho");
            case Act::Extrude: return tr("Extrudar");
            case Act::Inset: return tr("Moldura");
            case Act::Bevel: return tr("Chanfrar");
            case Act::Cut: return tr("Cortar");
            case Act::Loop: return tr("Em linha");
            case Act::Divide: return tr("Dividir");
            case Act::Join: return tr("Juntar");
            case Act::Fill: return tr("Fechar");
            case Act::Flip: return tr("Virar");
            case Act::Bridge: return tr("Ponte");
            case Act::Melt: return tr("Dissolver");
            case Act::Apart: return tr("Separar");
            case Act::Unite: return tr("Unir");
            case Act::Ground: return tr("No chão");
            case Act::Bake: return tr("Fixar");
            case Act::Pivot: return tr("Pivô");
            case Act::Hook: return tr("Prender");
            case Act::Free: return tr("Soltar");
            case Act::Forge: return tr("Moldar");
            case Act::Chain: return tr("Em fila");
            case Act::Around: return tr("Em roda");
            case Act::Twist: return tr("Torcer");
            case Act::Curl: return tr("Dobrar");
            case Act::Taper: return tr("Afunilar");
            case Act::Shell: return tr("Espessura");
            case Act::Puff: return tr("Inflar");
            case Act::Trash: return tr("Apagar");
            case Act::Magnet: return tr("Encaixar");
            case Act::Flat: return tr("Sem perspetiva");
            case Act::Grid: return tr("Grelha");
            case Act::Light: return tr("Luz");
            case Act::Send: return tr("Exportar");
            case Act::Sky: return tr("Céu");
            case Act::Cinema: return tr("Cinema");
            case Act::All: return tr("Tudo");
            default: return "";
        }
    }
    /** Começa uma ferramenta com medida: vê-se logo, acerta-se no cursor, e ✓ fica. */
    template <class F> void work(Act a, int64_t t, const char* why, F&& f, int fits = 1) {  // [fits]: quantos degraus cabem na peça; 0 = nem um
        if (fits < 1) { say(tr("Esta peça já tem detalhe de mais para isto"), t); return; }
        solid::Drive d;
        Pick next;
        steps_ = a == Act::Bevel ? fits : a == Act::Chain ? 3 : a == Act::Around ? 8 : a == Act::Twist || a == Act::Curl ? 12 : a == Act::Puff ? 6 : 1;
        way_ = a == Act::Chain ? 0 : 1;  // em fila é para o lado; o resto começa ao alto
        raw_ = one()->mesh; again_ = f;
        shape([&](Mesh& m, const Mat&) { d = f(m, &next); if (!d.ok()) return false; d.put(m, d.start); return true; });
        if (!d.ok()) { bench_.end(false); say(why, t); return; }
        drive_ = d; amount_ = d.start; work_ = a; was_ = pick_; after_ = next;
        made_ = one()->mesh;
        pick_ = next;
        open_ = Open::Work;
        changed();
    }
    /** As arestas que se chanfram: as escolhidas, e as que rodeiam as faces escolhidas. */
    static std::set<Edge> bevelled(const Mesh& m, const Pick& p) {
        std::set<Edge> on = p.lines;
        for (const int f : p.sides) { const std::vector<int>& v = m.faces.all()[static_cast<size_t>(f)].v; for (size_t k = 0; k < v.size(); ++k) on.insert(solid::edge(v[k], v[(k + 1) % v.size()])); }
        return on;
    }
    /** Quantos degraus tem o chanfro, ou quantos cortes se fazem: refaz-se a partir da peça como estava, com a mesma medida. */
    void step(int way) {
        static constexpr int round[] = {1, 2, 4, 6, 8, 12};
        int to = steps_;
        if (work_ == Act::Cut) to = std::max(1, std::min(32, steps_ + way));
        else if (work_ == Act::Chain || work_ == Act::Around) to = std::max(2, std::min(forge::fit(*raw_, 60), steps_ + way));
        else if (work_ != Act::Bevel) to = std::max(2, std::min(48, steps_ + 2 * way));
        else { int i = 0; while (i < 5 && round[i] < steps_) ++i; to = solid::bevelFit(*raw_, bevelled(*raw_, was_), round[std::max(0, std::min(5, i + way))]); if (way > 0) to = std::max(to, steps_); }
        if (to != steps_) retry(to, way_);
    }
    /** Outra vez a mesma ferramenta, com outros degraus ou noutro eixo. */
    void retry(int steps, int axis) {
        if (!raw_ || !again_) return;
        const int old = std::exchange(steps_, steps), side = std::exchange(way_, axis);
        Mesh m = *raw_;
        Pick next;
        const Pick now = std::exchange(pick_, was_);  // as contas são com o que estava escolhido antes
        const solid::Drive d = again_(m, &next);
        pick_ = now;
        if (!d.ok()) { steps_ = old; way_ = side; return; }
        const float part = (amount_ - drive_.least) / std::max(1e-9f, drive_.most - drive_.least);
        drive_ = d; pick_ = after_ = next;
        made_ = std::make_shared<const Mesh>(std::move(m));
        amount(work_ == Act::Cut ? d.least + (d.most - d.least) * part : std::max(d.least, std::min(amount_, d.most)));
        if (work_ == Act::Bevel) soften_ = steps_;
        changed();
    }
    void amount(float v) {
        amount_ = v;
        const auto made = made_;
        shape([&](Mesh& m, const Mat&) { m = *made; drive_.put(m, amount_); return true; });
        ++look_;
    }
    void finish(bool keep) {
        if (open_ != Open::Work) { bench_.end(true); return; }
        if (keep) {
            // sem medida nenhuma, o que se criou ficou em cima do que já lá estava: não serve de nada
            const bool same = std::fabs(amount_) < 1e-6f && work_ != Act::Cut;
            if (same) { bench_.end(false); pick_ = was_; } else bench_.end(true);
        } else { bench_.end(false); pick_ = was_; }
        open_ = Open::None; work_ = Act::None; drive_ = {}; made_.reset(); raw_.reset(); again_ = nullptr;
        changed();
    }
    void press(Act a, int i, int64_t t) {
        if (open_ != Open::None && open_ != Open::Work && a < Act::Shape && a != Act::Color && a != Act::List && a != Act::Add && a != Act::Soft && a != Act::Mirror && a != Act::Undo && a != Act::Redo && a != Act::Even && a != Act::Detail && a != Act::Invert && a != Act::Brush && a != Act::Pivot && a != Act::Forge) open_ = Open::None;
        if (hooking_ && a != Act::Label && a != Act::Row && a != Act::Look && a != Act::Fit && a != Act::Flat && a != Act::List) { hooking_ = false; toast_.clear(); if (a == Act::Hook) return; }
        const auto toggle = [&](Open o) { open_ = open_ == o ? Open::None : o; };
        switch (a) {
            case Act::Back: finish(true); open_ = Open::None; leaving_ = true; break;
            case Act::Undo: undo(t); break;
            case Act::Redo: redo(t); break;
            case Act::Mode:
                if (i == kModes - 1) {
                    if (film_) break;
                    turnTo(Mode::Whole);
                    open_ = Open::None; film_ = true;
                    settle(); changed();
                    break;
                }
                if (i && !one()) { say(tr("Escolhe primeiro um objeto"), t); break; }
                if (film_) leaveFilm();
                if (i && i < kModes - 2) edit_ = static_cast<Mode>(i);
                turnTo(static_cast<Mode>(i));
                break;
            case Act::Desk: toggle(Open::Modes); break;
            case Act::Kin: open_ = open_ == Open::Kin || open_ == Open::Pivot ? Open::None : Open::Kin; ++look_; break;
            case Act::Forge: toggle(Open::Forge); ++look_; break;
            case Act::Gear: toggle(Open::Gear); break;
            case Act::Grid: grid_ = !grid_; open_ = Open::None; ++look_; break;
            case Act::Light: open_ = Open::Light; ++look_; break;
            case Act::Send: open_ = Open::Send; ++look_; break;
            case Act::Format: format_ = i; open_ = Open::None; ++look_; break;
            case Act::Mood: case Act::Sky: case Act::Cinema:
                bench_.preview([&](Scene& s) { if (a == Act::Mood) s.mood = i; else if (a == Act::Sky) s.sky = !s.sky; else s.cinema = !s.cinema; return true; });
                bench_.end(true);
                ++look_;
                break;
            case Act::Tab: open_ = i == 2 ? Open::Art : i ? Open::Stuff : Open::Color; ++look_; break;
            case Act::Fetch:
                if (!photos) { say(tr("Só no telemóvel"), t); break; }
                if (fetching_.valid()) break;
                if (album_.open(photos, true) == album::Step::Show) open_ = Open::Photos;
                ++look_;
                break;
            case Act::Photo: if (album_.tap(photos, i) == album::Step::Chosen) fetch(); ++look_; break;
            case Act::Photos: if (static_cast<album::Part>(i) == album::Part::Ask) photos->ask(); else if (static_cast<album::Part>(i) == album::Part::Done) fetch(); ++look_; break;
            case Act::Art: { const auto all = arts(); if (static_cast<size_t>(i) < all.size()) wear(all[static_cast<size_t>(i)]); break; }
            case Act::Bare: { maker::Paint p = paintNow(); p.print = {}; cover(p); bench_.end(true); break; }
            case Act::Cast: case Act::Rim: { maker::Paint p = paintNow(); (a == Act::Cast ? p.print.way : p.print.edge) = i; cover(p); bench_.end(true); break; }
            case Act::Fabric: {
                maker::Paint p = paintNow();
                const fabric::Look& l = fabric::look(i);
                if (i) { p.color = l.color; p.metal = l.metal; p.rough = l.rough; } else if (p.skin) { p.metal = l.metal; p.rough = l.rough; }
                p.skin = i; p.print = {};
                hsv_ = colors::hsv(p.color, hsv_);
                cover(p);
                bench_.end(true);
                break;
            }
            case Act::Brush:
                wield(static_cast<sculpt::Brush>(i), t);
                break;
            case Act::Shelf: toggle(Open::Shelf); ++look_; break;
            case Act::Herd: wield(last_[static_cast<size_t>(i)], t); break;  // cada família lembra-se do pincel com que se ficou
            case Act::Invert: kneader_.tip.invert = !kneader_.tip.invert; say(kneader_.tip.invert ? tr("O pincel faz ao contrário") : tr("O pincel faz o normal"), t, 1400); break;
            case Act::Even: toggle(Open::Even); break;
            case Act::Side: kneader_.tip.mirror ^= 1 << i; ++look_; break;
            case Act::Detail: toggle(Open::Detail); if (open_ == Open::Detail) detail_ = std::max(sculpt::Sculptor::kLeast, std::min(sculpt::Sculptor::kMost, static_cast<int>(one()->mesh->faces.size()))); break;
            case Act::Remake: if (!kneader_.busy()) kneader_.make(*one(), sculpt::Sculptor::Make::Remesh, detail_); break;
            case Act::Split:
                if (one()->mesh->faces.size() * 4 > static_cast<size_t>(sculpt::Sculptor::kMost) * 3 / 2) say(tr("Já tem detalhe de mais para dividir"), t);
                else if (!kneader_.busy()) kneader_.make(*one(), sculpt::Sculptor::Make::Divide, 0);
                break;
            case Act::Unmask: case Act::Remask: if (kneader_.ready()) { kneader_.mask(*one(), a == Act::Remask, [&](const Thing& n) { return keepThing(n); }); ++look_; } break;
            case Act::Pivot: toggle(Open::Pivot); if (open_ == Open::Pivot) tool_ = Tool::Move; ++look_; break;
            case Act::Stand:
                bench_.edit([&](Scene& s) {
                    Thing* o = s.find(*chosen_.begin());
                    const Mesh m = maker::shown(*o);
                    if (m.at.empty()) return false;
                    Vec lo = m.at[0], hi = lo;
                    for (const Vec& p : m.at) for (int k = 0; k < 3; ++k) { part(lo, k) = std::min(part(lo, k), part(const_cast<Vec&>(p), k)); part(hi, k) = std::max(part(hi, k), part(const_cast<Vec&>(p), k)); }
                    Vec to = (lo + hi) * 0.5f;
                    if (i) to.y = i == 1 ? hi.y : lo.y;
                    maker::pivot(&s, o, o->place.matrix().point(to));
                    s.follow();
                    return true;
                });
                settle(); changed();
                break;
            case Act::Hook: hooking_ = true; toast_ = tr("Toca naquele a que ele fica preso"); until_ = t + 60000; break;
            case Act::Free: bench_.edit([&](Scene& s) { for (const int64_t id : chosen_) s.attach(id, 0); return true; }); settle(); changed(); say(tr("Já não está preso a nada"), t, 1600); break;
            case Act::Tool: tool_ = static_cast<Tool>(i); ++look_; break;
            case Act::Many: many_ = !many_; if (many_) say(tr("Cada toque junta ou tira"), t); break;
            case Act::Magnet: magnet_ = !magnet_; if (magnet_) say(tr("Mexe-se aos passos certos"), t); break;
            case Act::List: toggle(Open::List); break;
            case Act::Color: if (chosen_.empty()) say(tr("Escolhe primeiro um objeto"), t); else if (painting()) toggle(open_); else { toggle(Open::Color); if (open_ == Open::Color) hsv_ = colors::hsv(paintNow().color, hsv_); } break;
            case Act::Fit: eye0_ = eye_; frame(&eye_, static_cast<float>(w_) / static_cast<float>(h_)); ++look_; break;
            case Act::Flat: eye_.flat = !eye_.flat; ++look_; break;
            case Act::Look: {
                eye0_ = eye_;
                constexpr float q = 1.5707963f;
                const std::array<float, 2> to[6] = {{{q, 0}}, {{eye_.turn, q}}, {{0, 0}}, {{-q, 0}}, {{eye_.turn, -q}}, {{2 * q, 0}}};
                eye_.turn = i % 3 == 1 ? std::round(eye_.turn / q) * q : to[i][0]; eye_.tilt = to[i][1];
                ++look_;
                break;
            }
            case Act::Add: toggle(Open::Add); break;
            case Act::Shape: {
                int64_t id = 0;
                bench_.edit([&](Scene& s) { id = put(s, i, {snap(eye_.to.x, kStep, magnet_), 0, snap(eye_.to.z, kStep, magnet_)}); return true; });
                open_ = Open::None;
                mode_ = Mode::Whole; pick_.clear();
                chosen_ = {id};
                changed();
                break;
            }
            case Act::Twin: {
                std::set<int64_t> fresh;
                bench_.edit([&](Scene& s) {
                    std::vector<Thing> more;
                    const Vec aside{kStep * 2, 0, kStep * 2};
                    std::map<int64_t, int64_t> twin;
                    for (const Thing& o : s.things) if (chosen_.count(o.id)) { Thing n = o; if (!s.under(o, chosen_)) s.rework(&n, [&](world::Place& p) { p.at = p.at + aside; }); n.id = s.next++; twin[o.id] = n.id; n.name = fresh_(s, o.name.substr(0, o.name.find_last_not_of("0123456789 ") + 1), more.size()); fresh.insert(n.id); more.push_back(std::move(n)); }
                    for (Thing& n : more) if (const auto p = twin.find(n.parent); p != twin.end()) n.parent = p->second;  // a cópia do braço prende-se à cópia do corpo
                    s.things.insert(s.things.end(), more.begin(), more.end());
                    s.follow();
                    return !more.empty();
                });
                chosen_ = fresh;
                changed();
                break;
            }
            case Act::Soft: toggle(Open::Soft); break;
            case Act::Mirror: toggle(Open::Mirror); break;
            case Act::Level: if (i && !any([&](const Thing& o) { return maker::softest(o) >= i; })) { say(tr("Esta peça já tem detalhe de mais para isto"), t); break; } bench_.edit([&](Scene& s) { for (Thing& o : s.things) if (chosen_.count(o.id)) o.soft = i; return true; }); changed(); break;
            case Act::Glow: { const bool on = !first()->round; bench_.edit([&](Scene& s) { for (Thing& o : s.things) if (chosen_.count(o.id)) o.round = on; return true; }); changed(); break; }
            case Act::Axis: { const bool on = !(first()->mirror >> i & 1); bench_.edit([&](Scene& s) { for (Thing& o : s.things) if (chosen_.count(o.id)) o.mirror = on ? o.mirror | 1 << i : o.mirror & ~(1 << i); return true; }); changed(); break; }
            case Act::Row: if (const auto& all = bench_.scene().things; static_cast<size_t>(i) < all.size()) {
                const int64_t id = all[static_cast<size_t>(i)].id;
                if (hooking_) { hook(id); break; }
                if (mode_ != Mode::Whole) turnTo(Mode::Whole);
                if (!many_) chosen_ = {id}; else if (!chosen_.erase(id)) chosen_.insert(id);
                changed();
                break;
            } else break;
            case Act::Eye: bench_.edit([&](Scene& s) { Thing& o = s.things[static_cast<size_t>(i)]; o.hidden = !o.hidden; return true; }); check(); break;
            case Act::Swatch: hsv_ = colors::hsv(colors::kPalettes[0].c[i], hsv_); { maker::Paint p = paintNow(); p.color = colors::kPalettes[0].c[i]; cover(p); bench_.end(true); } break;
            case Act::Trash:
                if (mode_ == Mode::Whole) { bench_.edit([&](Scene& s) { s.erase(chosen_); return true; }); chosen_.clear(); }
                else { const int64_t id = *chosen_.begin(); shape([&](Mesh& m, const Mat&) { solid::erase(m, pick_); return true; }); if (const Thing* o = bench_.scene().find(id); o && o->mesh->faces.empty()) bench_.preview([&](Scene& s) { s.erase({id}); return true; }); bench_.end(true); pick_.clear(); }
                check();
                break;
            case Act::All: {
                const Mesh& m = *one()->mesh;
                const bool had = !pick_.empty();
                pick_.clear();
                if (!had) {
                    if (mode_ == Mode::Point) for (size_t k = 0; k < m.at.size(); ++k) pick_.points.insert(static_cast<int>(k));
                    if (mode_ == Mode::Side) for (size_t k = 0; k < m.faces.size(); ++k) pick_.sides.insert(static_cast<int>(k));
                    if (mode_ == Mode::Line) for (const auto& e : solid::Web(m).sides) pick_.lines.insert(e.first);
                }
                changed();
                break;
            }
            case Act::Extrude:
                if (mode_ == Mode::Side) work(a, t, tr("Escolhe primeiro uma face"), [&](Mesh& m, Pick* n) { *n = pick_; return solid::extrude(m, pick_.sides); });
                else work(a, t, tr("Só se estica uma aresta da beira"), [&](Mesh& m, Pick* n) { return solid::extrude(m, pick_.lines, &n->lines); });
                break;
            case Act::Inset: work(a, t, tr("Estas faces não têm beira"), [&](Mesh& m, Pick* n) { *n = pick_; return solid::inset(m, pick_.sides); }); break;
            case Act::Bevel: work(a, t, tr("Só se chanfra entre duas faces"), [&](Mesh& m, Pick* n) {
                std::set<int> made;
                const solid::Drive d = solid::bevel(m, bevelled(m, pick_), &made, steps_);
                if (mode_ == Mode::Side) n->sides = made;
                return d;
            }, solid::bevelFit(*one()->mesh, bevelled(*one()->mesh, pick_), soften_)); break;
            case Act::Cut: work(a, t, tr("Aqui não dá para cortar em anel"), [&](Mesh& m, Pick* n) { return pick_.lines.empty() ? solid::Drive{} : solid::loopCut(m, *pick_.lines.begin(), &n->lines, steps_); }); break;
            case Act::Loop: pick_.lines = solid::loopsOf(*one()->mesh, pick_.lines); changed(); break;
            case Act::Divide: { std::set<int> n; if (solid::dividedSize(*one()->mesh, pick_.sides) > solid::kRoom) { say(tr("Já tem detalhe de mais para dividir"), t); break; } shape([&](Mesh& m, const Mat&) { solid::divide(m, pick_.sides, &n); return true; }); bench_.end(true); pick_.clear(); pick_.sides = n; changed(); break; }
            case Act::Flip: shape([&](Mesh& m, const Mat&) { solid::flip(m, pick_.sides); return true; }); bench_.end(true); changed(); break;
            case Act::Join: {
                int n = -1;
                const bool ok = shape([&](Mesh& m, const Mat&) { n = solid::merge(m, pick_.points); return n >= 0 && !m.faces.empty(); });
                bench_.end(ok);
                if (!ok) { say(tr("Escolhe primeiro dois ou mais pontos"), t); break; }
                pick_.points = {n};
                check();
                break;
            }
            case Act::Fill: {
                const bool ok = shape([&](Mesh& m, const Mat&) { return solid::fill(m, pick_) >= 0; });
                bench_.end(ok);
                if (!ok) say(tr("Aqui não há nenhum buraco para fechar"), t);
                changed();
                break;
            }
            case Act::Less: case Act::More: step(a == Act::More ? 1 : -1); break;
            case Act::Way: { int k = kAxisRow[way_]; for (int n = 0; n < 3; ++n) if (kAxisRow[n] == (k + 1) % 3) { retry(steps_, n); break; } break; }
            case Act::Chain: case Act::Around: case Act::Twist: case Act::Curl: case Act::Taper: case Act::Shell: case Act::Puff:
                open_ = Open::None;
                work(a, t, a == Act::Shell || a == Act::Chain || a == Act::Around ? tr("Esta peça já tem detalhe de mais para isto") : tr("Esta peça é plana nesse eixo"), [this, a](Mesh& m, Pick*) {
                    return forge::sized(m, one()->place.size, [&](Mesh& o) {
                        switch (a) {
                            case Act::Chain: return forge::chain(o, way_, steps_);
                            case Act::Around: return forge::around(o, way_, steps_);
                            case Act::Twist: return forge::twist(o, way_, steps_);
                            case Act::Curl: return forge::curl(o, way_, steps_);
                            case Act::Taper: return forge::taper(o, way_);
                            case Act::Shell: return forge::shell(o);
                            default: return forge::puff(o, steps_);
                        }
                    });
                });
                break;
            case Act::Bridge: case Act::Melt: {
                std::set<int> made;
                const bool ok = shape([&](Mesh& m, const Mat&) {
                    if (a == Act::Bridge) return solid::bridge(m, pick_, &made);
                    std::set<Edge> on = pick_.lines;
                    const solid::Web web(m);
                    for (const auto& e : web.sides) if (e.second.size() == 2 && (pick_.points.count(e.first.first) || pick_.points.count(e.first.second) || (pick_.sides.count(e.second[0]) && pick_.sides.count(e.second[1])))) on.insert(e.first);
                    return solid::dissolve(m, on, &made);
                });
                bench_.end(ok);
                if (!ok) { say(a == Act::Bridge ? tr("Escolhe duas faces, ou duas beiras, que não se toquem") : tr("Isto não dá para dissolver"), t); break; }
                pick_.clear();
                if (mode_ == Mode::Side) pick_.sides = made;
                changed();
                break;
            }
            case Act::Apart: {
                int64_t id = 0;
                if (pick_.sides.size() >= one()->mesh->faces.size()) { say(tr("Escolhe só uma parte das faces"), t); break; }
                bench_.edit([&](Scene& s) {
                    Thing* o = s.find(*chosen_.begin());
                    Mesh m = *o->mesh;
                    Thing n = *o;
                    n.mesh = std::make_shared<const Mesh>(solid::part(m, pick_.sides));
                    n.id = id = s.next++; n.mask.reset();
                    n.name = fresh_(s, o->name.substr(0, o->name.find_last_not_of("0123456789 ") + 1));
                    o->mesh = std::make_shared<const Mesh>(std::move(m)); o->mask.reset();
                    s.things.push_back(std::move(n));
                    return true;
                });
                turnTo(Mode::Whole);
                chosen_ = {id};
                changed();
                break;
            }
            case Act::Unite: {
                int64_t id = 0;
                bench_.edit([&](Scene& s) { id = maker::unite(&s, chosen_); return id != 0; });
                if (id) chosen_ = {id};
                changed();
                break;
            }
            case Act::Ground: case Act::Bake: bench_.edit([&](Scene& s) { for (Thing& o : s.things) if (chosen_.count(o.id)) { if (a == Act::Ground) maker::ground(&s, &o); else maker::bake(&o); s.follow(); } return true; }); check(); break;
            case Act::Done: finish(true); break;
            case Act::Play:
                open_ = Open::None;
                if (playing_) { stop(); break; }
                if (bench_.scene().animated() && frame() >= bench_.scene().last()) go(0);  // já estava no fim: vê-se do princípio
                playing_ = true; played_ = t; from_ = frame();
                ++posed_; ++look_;
                break;
            case Act::Prev: case Act::Next: {
                stop();
                const std::set<int> k = keyed();
                const auto up = k.upper_bound(frame()), low = k.lower_bound(frame());
                if (a == Act::Next ? up != k.end() : low != k.begin()) go(static_cast<float>(a == Act::Next ? *up : *std::prev(low)));
                break;
            }
            case Act::Mark: {
                stop();
                if (!aimed()) { say(tr("Escolhe primeiro um objeto"), t); break; }
                if (!keyed().count(frame())) {
                    if (through_) { eye0_ = eye_; shoot(); break; }
                    bench_.edit([&](Scene& s) { for (Thing& o : s.things) if (chosen_.count(o.id)) key3d::mark(o.keys, frame(), own(o)); return true; });
                } else bench_.edit([&](Scene& s) { if (through_) return key3d::take(s.sights, frame()); for (Thing& o : s.things) if (chosen_.count(o.id)) key3d::take(o.keys, frame()); return true; });
                settle();
                break;
            }
            case Act::Ease: if (easeNow() < 0) say(tr("Primeiro marca um keyframe"), t); else toggle(Open::Ease); break;
            case Act::Rhythm:
                bench_.edit([&](Scene& s) {
                    const auto set = [&](auto& keys) { if (!keys.empty()) keys[static_cast<size_t>(stretchOf(keys, sheet_.now))].ease = i; };
                    if (through_) set(s.sights); else for (Thing& o : s.things) if (chosen_.count(o.id)) set(o.keys);
                    return true;
                });
                settle();
                break;
            case Act::Copy:
                if (!aimed()) { say(tr("Escolhe primeiro um objeto"), t); break; }
                copied_.clear();
                if (through_) seen0_ = key3d::Sight{0, eye_.to, eye_.turn, eye_.tilt, eye_.far}; else for (const int64_t id : chosen_) copied_[id] = own(*bench_.scene().find(id));
                shot_ = through_;
                say(tr("Pose copiada"), t, 1400);
                break;
            case Act::Paste:
                stop();
                if (shot_) { look(true); eye0_ = eye_; see(seen0_); shoot(); break; }
                if (copied_.empty()) { say(tr("Copia primeiro uma pose"), t); break; }
                bench_.edit([&](Scene& s) { for (const auto& c : copied_) if (Thing* o = s.find(c.first)) { if (o->keys.empty() && frame() > 0) key3d::mark(o->keys, 0, own(*o)); key3d::mark(o->keys, frame(), c.second); } return true; });
                settle();
                break;
            case Act::Film: stop(); look(!through_); break;
            case Act::Time: toggle(Open::Time); break;
            case Act::Rate: bench_.edit([&](Scene& s) { const float at = sheet_.now / static_cast<float>(s.fps); maker::pace(&s, kRates[i]); sheet_.now = std::min(static_cast<float>(s.length), std::round(at * static_cast<float>(s.fps))); return true; }); stop(); settle(); break;
            case Act::Shorter: case Act::Longer:
                bench_.edit([&](Scene& s) { const int half = std::max(1, s.fps / 2), to = (a == Act::Longer ? s.length / half + 1 : (s.length + half - 1) / half - 1) * half; s.length = std::max({1, s.last(), std::min(key3d::kLongest, std::max(half, to))}); return true; });
                stop();
                if (sheet_.now > static_cast<float>(bench_.scene().length)) go(static_cast<float>(bench_.scene().length));
                settle();
                break;
            case Act::Label: if (hooking_) { hook(std::max<int64_t>(0, dope::Sheet::who(bench_.scene())[static_cast<size_t>(i)])); break; } else { const int64_t id = dope::Sheet::who(bench_.scene())[static_cast<size_t>(i)]; if (id == dope::kCamera) { stop(); look(!through_); } else { look(false); pickRow(id); } break; }
            default: break;
        }
        if (through_ && (a == Act::Fit || a == Act::Look)) shoot();
    }
    /** Uma forma nova no chão, em [at] ou no primeiro sítio livre ao lado. Devolve quem é. */
    static int64_t put(Scene& s, int shape, Vec at) {
        const Shape& k = kShapes[shape];
        Thing n;
        n.id = s.next++;
        n.name = fresh_(s, tr(k.name));
        at.y = k.up;
        while (std::any_of(s.things.begin(), s.things.end(), [&](const Thing& o) { return std::hypot(o.place.at.x - at.x, o.place.at.z - at.z) < 0.6f; })) at.x += 1.5f;
        n.place.at = at;
        Mesh m = k.make();
        const int p = s.paint({});
        for (solid::Face& f : m.faces) f.paint = p;
        n.round = k.round;
        n.mesh = std::make_shared<const Mesh>(std::move(m));
        const int64_t id = n.id;
        s.things.push_back(std::move(n));
        return id;
    }
    /** "Cubo 3": o primeiro número livre. [more]: quantos ainda se vão juntar. */
    static std::string fresh_(const Scene& s, const std::string& base, size_t more = 0) {
        for (size_t n = 1;; ++n) {
            const std::string name = base + " " + std::to_string(n);
            if (std::none_of(s.things.begin(), s.things.end(), [&](const Thing& o) { return o.name == name; }) && more-- == 0) return name;
        }
    }
    /** Um objeto escolhido, qualquer: é o dele que se mostra nos painéis. */
    const Thing* first() const { return chosen_.empty() ? nullptr : bench_.scene().find(*chosen_.begin()); }

    // ---------- a cor ----------
    maker::Paint paintNow() const {
        const Thing* t = first();
        if (!t || t->mesh->faces.empty()) return {};
        const int f = mode_ == Mode::Side && !pick_.sides.empty() ? *pick_.sides.begin() : 0;
        return bench_.scene().of(t->mesh->faces[static_cast<size_t>(f)].paint);
    }
    /** Pinta o que está escolhido: as faces, ou os objetos inteiros. */
    void cover(const maker::Paint& p) {
        const bool faces = mode_ == Mode::Side && !pick_.sides.empty();
        bench_.preview([&](Scene& s) {
            const int n = s.paint(p);
            for (Thing& t : s.things) if (chosen_.count(t.id)) {
                Mesh m = *t.mesh;
                for (size_t f = 0; f < m.faces.size(); ++f) if (!faces || pick_.sides.count(static_cast<int>(f))) m.faces[f].paint = n;
                t.mesh = std::make_shared<const Mesh>(std::move(m));
            }
            return true;
        });
        ++look_;
    }
    /** Com o painel da cor aberto, a vista sobe devagar: o que se está a pintar fica no meio do que sobra. */
    bool raise(int64_t t) {
        const float to = painting() ? std::max(0.f, stage() * 0.5f - (tabBox(0).y + dp(kEdge)) * 0.5f) : 0.f;
        const float step = static_cast<float>(std::max<int64_t>(0, std::min<int64_t>(50, t - raisedAt_)));
        raisedAt_ = t;
        if (std::fabs(to - raised_) < 0.5f) { if (raised_ == to) return false; raised_ = to; }
        else raised_ += (to - raised_) * (1.f - std::exp(-step / 70.f));
        ++look_;
        return true;
    }
    bool raising() const { return (painting() || raised_ > 0.f) && raised_ != (painting() ? std::max(0.f, stage() * 0.5f - (tabBox(0).y + dp(kEdge)) * 0.5f) : 0.f); }
    /** Está aberto o painel da cor, do material ou da imagem? */
    bool painting() const { return open_ == Open::Color || open_ == Open::Stuff || open_ == Open::Art; }
    // ---------- uma imagem na peça ----------
    /** As que há para escolher: as que estão na cena, e as que se trouxeram desde que ela se abriu. */
    std::vector<std::shared_ptr<const print::Art>> arts() const {
        std::vector<std::shared_ptr<const print::Art>> all;
        const auto add = [&](const std::shared_ptr<const print::Art>& a) { if (a && std::find(all.begin(), all.end(), a) == all.end()) all.push_back(a); };
        for (const auto& a : arts_) add(a);
        for (const maker::Paint& p : bench_.scene().paints) add(p.print.art);
        if (all.size() > kArts) { const auto on = std::find(all.begin(), all.end(), paintNow().print.art); if (on != all.end() && on - all.begin() >= static_cast<std::ptrdiff_t>(kArts)) std::swap(*on, all[kArts - 1]); all.resize(kArts); }
        return all;
    }
    void wear(const std::shared_ptr<const print::Art>& art) {
        maker::Paint p = paintNow();
        if (!p.print.art) p.print = {};
        p.print.art = art; p.skin = 0;
        cover(p);
        bench_.end(true);
    }
    /** Já se escolheu na galeria: lê-se e abre-se noutro fio. */
    void fetch() {
        open_ = Open::Art;
        if (album_.chosen.empty() || !photos) return;
        fetching_ = std::async(std::launch::async, [from = photos, id = album_.chosen[0].id]() -> std::shared_ptr<const print::Art> { std::vector<uint8_t> file; return from->read(id, &file) ? print::open(std::move(file)) : nullptr; });
        album_.clear();
    }
    bool fetched(int64_t t) {
        bool redraw = false;
        if (on_ && photos && (open_ == Open::Photos || album_.waiting())) {
            const album::Step s = album_.tick(photos, open_ == Open::Photos);
            if (s == album::Step::Show) open_ = Open::Photos;
            if (s == album::Step::Close) open_ = Open::Art;
            if (s == album::Step::Chosen) fetch();
            redraw = s != album::Step::None;
        }
        if (fetching_.valid() && fetching_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            const auto art = fetching_.get();
            if (!art) say(tr("Não foi possível abrir esta imagem"), t, 4000);
            else { arts_.insert(arts_.begin(), art); if (!chosen_.empty() && !bench_.holding()) wear(art); }
            redraw = true;
        }
        if (redraw) ++look_;
        return redraw;
    }
    /** A imagem de exemplo da lição: um pôr do sol, feito por contas. */
    static std::shared_ptr<const print::Art> example() {
        auto a = std::make_shared<print::Art>();
        constexpr int n = 256;
        a->image.w = a->image.h = n; a->image.rgba.resize(static_cast<size_t>(n) * n * 4);
        for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) {
            const float u = (static_cast<float>(x) + 0.5f) / n, v = (static_cast<float>(y) + 0.5f) / n, d = std::hypot(u - 0.5f, v - 0.52f), hill = 0.72f + 0.07f * std::sin(u * 9.f + 0.8f) + 0.03f * std::sin(u * 23.f), far = 0.62f + 0.06f * std::sin(u * 6.f + 2.4f);
            float c[3] = {0.20f + 0.78f * v, 0.16f + 0.52f * v, 0.42f + 0.02f * v};
            const auto over = [&](float k, float r, float g, float b) { k = std::max(0.f, std::min(1.f, k)); c[0] += (r - c[0]) * k; c[1] += (g - c[1]) * k; c[2] += (b - c[2]) * k; };
            over(0.55f - d * 1.6f, 1.f, 0.72f, 0.36f); over((0.17f - d) * n * 0.5f, 1.f, 0.90f, 0.62f);
            over((v - far) * n * 0.5f, 0.46f, 0.24f, 0.42f); over((v - hill) * n * 0.5f, 0.17f, 0.11f, 0.24f);
            uint8_t* o = &a->image.rgba[(static_cast<size_t>(y) * n + static_cast<size_t>(x)) * 4];
            for (int k = 0; k < 3; ++k) o[k] = static_cast<uint8_t>(c[k] * 255.f + 0.5f);
            o[3] = 255;
        }
        stills::Png out;
        a->file = out.encode(a->image.rgba.data(), n, n, false);
        return a;
    }
    static constexpr size_t kArts = 4;
    static constexpr int kKnobs = 5;
    static int& knob(print::Print& p, int i) { return i == 0 ? p.size : i == 1 ? p.turn : i == 2 ? p.deep : i == 3 ? p.x : p.y; }
    static int knobLeast(int i) { return i == 1 ? -180 : i > 2 ? -100 : 0; }
    static int knobMost(int i) { return i == 1 ? 180 : 100; }
    static const char* knobName(int i) { return i == 0 ? tr("Tamanho") : i == 1 ? tr("Rodar") : i == 2 ? tr("Relevo") : i == 3 ? tr("Para o lado") : tr("Para cima"); }
    static const char* castName(int i) { return i == print::Around ? tr("À volta") : i == print::Front ? tr("De frente") : i == print::Roll ? tr("Enrolar") : tr("Esfera"); }
    static const char* rimName(int i) { return i == print::Repeat ? tr("Repetir") : i == print::Mirror ? tr("Espelhar") : tr("Uma vez"); }
    static int& dial(maker::Paint& p, int i) { return i == 0 ? p.metal : i == 1 ? p.rough : i == 2 ? p.glow : p.clear; }
    static const char* dialName(int i) { return i == 0 ? tr("Metal") : i == 1 ? tr("Rugosidade") : i == 2 ? tr("Luz própria") : tr("Transparência"); }
    void value(float x, float y) {
        const auto far = [](float v, float a, float w) { return std::max(0.f, std::min(1.f, (v - a) / w)); };
        if (act_ == Act::Wide || act_ == Act::Force) {
            const Box b = act_ == Act::Wide ? wideBox() : forceBox();
            const float v = 1.f - far(y, b.y + dp(10), b.h - dp(20));
            if (act_ == Act::Wide) wide_ = kThin + (kThick - kThin) * v * v; else kneader_.tip.force = 0.02f + 0.98f * v;
            sizing_ = act_ == Act::Wide;
            note_ = act_ == Act::Wide ? std::string(tr("Tamanho")) + " " + number(wide_ * 2.f, 0) : std::string(tr("Força")) + " " + number(kneader_.tip.force * 100.f, 0) + "%";
            ++look_;
            return;
        }
        if (act_ == Act::Many2) {
            const Box b = detailBox();
            const float a = std::log(static_cast<float>(sculpt::Sculptor::kLeast)), z = std::log(static_cast<float>(sculpt::Sculptor::kMost));
            detail_ = static_cast<int>(std::exp(a + (z - a) * far(x, b.x, b.w)));
            return;
        }
        if (act_ == Act::Amount) {
            const Box b = trackBox();
            float v = drive_.least + (drive_.most - drive_.least) * far(x, b.x, b.w);
            if (drive_.least < 0 && std::fabs(v) < (drive_.most - drive_.least) * 0.015f) v = 0;
            amount(v);
            return;
        }
        maker::Paint p = paintNow();
        if (act_ == Act::Grain) { const Box b = grainBox(); p.size = static_cast<int>(std::lround(100.f * far(x, b.x, b.w))); }
        else if (act_ == Act::Knob) {
            const Box b = knobTrack(item_);
            const float a = static_cast<float>(knobLeast(item_)), z = static_cast<float>(knobMost(item_));
            int v = static_cast<int>(std::lround(a + (z - a) * far(x, b.x, b.w)));
            if (a < 0) for (const int stop : {-90, 0, 90}) if (std::abs(v - stop) <= (item_ == 1 ? 5 : 3) && (item_ == 1 || !stop)) v = stop;  // agarra ao meio, e aos cantos direitos
            knob(p.print, item_) = v;
        }
        else if (act_ == Act::Square) { const Box b = squareBox(); hsv_.s = far(x, b.x, b.w); hsv_.v = 1.f - far(y, b.y, b.h); p.color = colors::rgb(hsv_); }
        else if (act_ == Act::Hue) { const Box b = hueBox(); hsv_.h = std::min(0.9999f, far(x, b.x, b.w)); p.color = colors::rgb(hsv_); }
        else { const Box b = dialBox(item_); dial(p, item_) = static_cast<int>(std::lround(100.f * far(x, b.x, b.w))); }
        cover(p);
    }

    // ---------- a vista ----------
    void refresh() {
        const uint64_t form = moulding() ? kneader_.clay()->live().form : 0;
        if (is_ && seen_ == bench_.revision() && seenForm_ == form) return;
        Vec lo, hi;
        seat_ = -1;
        if (form) kneader_.clay()->box(&lo, &hi);
        is_ = form ? build_.make(bench_.scene(), kneader_.id(), &seat_, lo, hi) : build_.make(bench_.scene());
        seen_ = bench_.revision();
        seenForm_ = form;
        who_ = build_.who();
    }
    /** Mostra tudo, ou o que está escolhido. */
    void frame(maker::Eye* e, float ratio) {
        refresh();
        world::World::Box b;
        size_t n = 0;
        const std::vector<Mat> pose = places(who_);
        for (const Thing& t : bench_.scene().things) {
            if (t.hidden || n >= pose.size() || is_->world.nodes[n].name != t.name) continue;
            const size_t me = n++;
            if (!chosen_.empty() && !chosen_.count(t.id)) continue;
            if (static_cast<int>(me) == seat_ && moulding()) for (const Vec& v : kneader_.clay()->at()) { const Vec q = pose[me].point(v); b.low = {std::min(b.low.x, q.x), std::min(b.low.y, q.y), std::min(b.low.z, q.z)}; b.high = {std::max(b.high.x, q.x), std::max(b.high.y, q.y), std::max(b.high.z, q.z)}; }
            for (const world::Part& p : is_->world.meshes[static_cast<size_t>(is_->world.nodes[me].mesh)]->parts) for (const Vec& v : p.at) {
                const Vec q = pose[me].point(v);
                b.low = {std::min(b.low.x, q.x), std::min(b.low.y, q.y), std::min(b.low.z, q.z)};
                b.high = {std::max(b.high.x, q.x), std::max(b.high.y, q.y), std::max(b.high.z, q.z)};
            }
        }
        if (b.empty()) { const maker::Eye fresh; e->to = fresh.to; e->far = fresh.far; return; }
        e->to = (b.low + b.high) * 0.5f;
        const float narrow = 2.f * std::atan(std::tan(kFov * 0.5f) * std::min(1.f, ratio));
        e->far = std::max(0.2f, solid::length(b.high - e->to) / std::sin(narrow * 0.5f) * 1.12f);
    }
    /** De quanto em quanto é um quadrado da grelha: cresce cinco vezes de cada vez, à medida que se olha de mais longe. */
    float cell() const { return std::pow(5.f, std::floor(std::log(std::max(1e-3f, eye_.far) / 3.f) / std::log(5.f))); }
    /** A grelha vai com quem olha, e perde-se ao longe: parece não ter fim, e são sempre as mesmas poucas linhas. [thin]: a força das finas, de 0 a 32. */
    std::shared_ptr<const wire::Marks> floor(float c, int thin, int64_t mx, int64_t mz) const {
        auto m = std::make_shared<wire::Marks>();
        const uint32_t ink = theme::kInk & 0xFFFFFFu;
        const float x0 = static_cast<float>((mx - kSpan) * 5) * c, x1 = static_cast<float>((mx + kSpan) * 5) * c, z0 = static_cast<float>((mz - kSpan) * 5) * c, z1 = static_cast<float>((mz + kSpan) * 5) * c;
        for (int64_t i = -kSpan * 5; i <= kSpan * 5; ++i) {
            const uint32_t t = ink | static_cast<uint32_t>(i % 5 ? thin * 0x5C / 32 : 0x5C) << 24;
            if (!(t >> 24)) continue;
            const int64_t a = mx * 5 + i, b = mz * 5 + i;
            if (a) m->line({static_cast<float>(a) * c, 0, z0}, {static_cast<float>(a) * c, 0, z1}, t, 1.f);
            if (b) m->line({x0, 0, static_cast<float>(b) * c}, {x1, 0, static_cast<float>(b) * c}, t, 1.f);
        }
        m->line({x0, 0, 0}, {x1, 0, 0}, (kAxis[0] & 0xFFFFFFu) | 0xC0000000u, dp(1));
        m->line({0, 0, z0}, {0, 0, z1}, (kAxis[2] & 0xFFFFFFu) | 0xC0000000u, dp(1));
        return m;
    }
    /**
     * As linhas da peça estão tão juntas que só se via uma mancha escura? Então mostram-se só as escolhidas, e as outras voltam quando se chega mais perto: pintar
     * dezenas de milhares de linhas umas em cima das outras era o que mais pesava ao rodar a vista.
     */
    bool crowded(const Lens& l) const {
        const Thing* t = editing() ? one() : nullptr;
        if (!t || t->mesh->faces.size() < maker::kFine) return false;
        const Mesh& m = *t->mesh;
        const Mat to = t->place.matrix();
        const size_t n = m.faces.size(), each = std::max<size_t>(1, n / 200);
        float sum = 0;
        int many = 0;
        for (size_t f = 0; f < n; f += each) { const std::vector<int>& v = m.faces.all()[f].v; const Vec a = to.point(m.p(v[0])); sum += solid::length(to.point(m.p(v[1])) - a) / l.unit(a); ++many; }
        return sum / static_cast<float>(many) < dp(thick_ ? 5.f : 4.f);  // com folga, para não andar a trocar na fronteira
    }
    /** O contorno do que está escolhido; a modelar, as arestas, os pontos e as faces acesas. */
    std::shared_ptr<const wire::Marks> wires() const {
        auto m = std::make_shared<wire::Marks>();
        const uint32_t lit = 0xFFFF9F2E, faint = 0xB0101318;
        if (mode_ == Mode::Sculpt) return m;  // a esculpir só se vê a peça
        if (playing_) return m;             // a ver o filme, só o filme
        if (film_) paths(m.get());
        for (const Thing& t : bench_.scene().things) if (const Thing* p = t.parent && !t.hidden && (chosen_.count(t.id) || chosen_.count(t.parent)) && mode_ == Mode::Whole ? bench_.scene().find(t.parent) : nullptr) { m->line(t.place.at, p->place.at, 0xFF35C2B0, dp(1.75f)); m->dot(t.place.at, 0xFF35C2B0, dp(6)); }
        for (const Thing& t : bench_.scene().things) {
            if (t.hidden || !chosen_.count(t.id)) continue;
            const Mesh& k = *t.mesh;
            if (mode_ == Mode::Whole && k.faces.size() >= maker::kFine) { corners(t, lit, m.get()); continue; }
            std::vector<Vec> at;
            const Mat place = t.place.matrix();
            for (const Vec& v : k.at) at.push_back(place.point(v));
            const auto p = [&](int i) { return at[static_cast<size_t>(i)]; };
            if (!web_ || !webOf_.same(k.faces) || webAt_ != k.at.size()) { web_ = std::make_shared<const solid::Web>(k); webOf_ = k.faces; webAt_ = k.at.size(); }  // enquanto se arrasta, as arestas são as mesmas
            const solid::Web& web = *web_;
            if (mode_ == Mode::Whole) {
                // só as esquinas: uma bola com todas as linhas não deixava ver a bola
                for (const auto& e : web.sides) {
                    const bool flat = e.second.size() == 2 && dot(solid::normal(k, k.faces[static_cast<size_t>(e.second[0])]), solid::normal(k, k.faces[static_cast<size_t>(e.second[1])])) > (t.round || t.soft ? 0.72f : 0.999f);
                    m->line(p(e.first.first), p(e.first.second), flat ? (lit & 0xFFFFFFu) | 0x48000000u : lit, dp(flat ? 0.75f : 1.75f));
                }
                continue;
            }
            const std::set<int> on = solid::pointsOf(k, pick_);
            m->lines.reserve(m->lines.size() + (thick_ ? 0 : web.sides.size() + (mode_ == Mode::Point ? at.size() : 0)));
            for (const auto& e : web.sides) {
                const bool hot = mode_ == Mode::Line ? pick_.lines.count(e.first) != 0 : mode_ == Mode::Side ? std::any_of(e.second.begin(), e.second.end(), [&](int f) { return pick_.sides.count(f) != 0; }) : on.count(e.first.first) && on.count(e.first.second);
                if (thick_ && !hot) continue;
                m->line(p(e.first.first), p(e.first.second), hot ? lit : faint, dp(hot ? 2.5f : 1.1f));
            }
            std::vector<std::array<int, 3>> tri;
            for (const int f : pick_.sides) solid::triangles(k, k.faces[static_cast<size_t>(f)], &tri);
            for (const auto& c : tri) m->fills.push_back({{p(c[0]), p(c[1]), p(c[2])}, (lit & 0xFFFFFFu) | 0x70000000u});
            if (mode_ == Mode::Point) for (size_t i = 0; i < at.size(); ++i) { const bool hot = pick_.points.count(static_cast<int>(i)) != 0; if (hot || !thick_) m->dot(at[i], hot ? lit : 0xFF101318, dp(hot ? 10 : 7)); }
        }
        return m;
    }

    /** Por onde passam os escolhidos, com um ponto em cada keyframe; e a câmara do filme, vista de fora. */
    void paths(wire::Marks* m) const {
        const Scene& s = bench_.scene();
        constexpr uint32_t way = 0xFF3E7BFA, key = 0xFFFFFFFF, lens = 0xFFFFB02E;
        const auto trail = [&](const auto& keys, uint32_t c, auto&& of) {
            for (size_t i = 0; i + 1 < keys.size(); ++i) {
                if (keys[i].ease == motion::Cut) continue;
                const int a = keys[i].at, n = std::max(1, std::min(24, keys[i + 1].at - a));
                Vec was = of(static_cast<float>(a));
                for (int k = 1; k <= n; ++k) { const Vec p = of(static_cast<float>(a) + static_cast<float>((keys[i + 1].at - a) * k) / static_cast<float>(n)); if (solid::length(p - was) > 1e-4f) m->line(was, p, c, dp(1.75f)); was = p; }
            }
            if (keys.size() > 1) for (const auto& k : keys) { m->dot(of(static_cast<float>(k.at)), theme::kNight, dp(8)); m->dot(of(static_cast<float>(k.at)), k.at == frame() ? lens : key, dp(6)); }
        };
        for (const Thing& t : s.things) if (!t.hidden && chosen_.count(t.id)) trail(t.keys, way, [&](float f) { return s.where(t, f).at; });
        if (through_ || s.sights.empty()) return;
        const auto seat = [&](float f) { const key3d::Sight e = key3d::at(s.sights, f); return maker::seat(e.to, e.turn, e.tilt, e.far); };
        trail(s.sights, (lens & 0xFFFFFFu) | 0x90000000u, [&](float f) { return seat(f).point({}); });
        const Mat at = seat(sheet_.now);
        const float z = 0.55f, h = z * std::tan(maker::kFov * 0.5f), w = h * 16.f / 9.f;
        const Vec c[4] = {at.point({-w, -h, -z}), at.point({w, -h, -z}), at.point({w, h, -z}), at.point({-w, h, -z})}, eye = at.point({});
        for (int i = 0; i < 4; ++i) { m->line(eye, c[i], lens, dp(1.5f)); m->line(c[i], c[(i + 1) % 4], lens, dp(1.5f)); }
        m->line(at.point({-w * 0.4f, h * 1.12f, -z}), at.point({0, h * 1.6f, -z}), lens, dp(1.5f)); m->line(at.point({w * 0.4f, h * 1.12f, -z}), at.point({0, h * 1.6f, -z}), lens, dp(1.5f));  // para que lado é cima
    }

    // ---------- os botões ----------
    /** O botão do modo em que se está: tocar mostra os outros. */
    Box deskBox() const { return {dp(kEdge + 6 + 3 * kKey + 6), dp(kEdge), dp(118), dp(kKey)}; }
    /** Ao lado dele, a editar: pontos, arestas ou faces (1 a 3). */
    Box partBox(int i) const { const Box b = deskBox(); return {b.x + b.w + dp(6) + static_cast<float>(i - 1) * dp(kKey), b.y, dp(kKey), dp(kKey)}; }
    /** A barra da mão, à esquerda: mover, rodar, tamanho; e por baixo escolher vários. */
    Box toolBox(int i) const { return {dp(kEdge), dp(54) + static_cast<float>(i) * dp(kKey), dp(kKey), dp(kKey)}; }
    Box dockBox() const {
        const float n = mode_ == Mode::Sculpt ? static_cast<float>(sculpt::kFamilyAt[shelf_ + 1] - sculpt::kFamilyAt[shelf_] + 1) : static_cast<float>(strip().size()), W = static_cast<float>(w_), w = std::min(W - dp(16), n * dp(mode_ == Mode::Sculpt ? 52 : kCell));
        return {std::round((W - w) * 0.5f), static_cast<float>(h_) - dp(52), w, dp(46)};
    }
    /** As bolas que dizem para que lado se está a olhar; tocar numa olha de lá. 0 a 2: Y, Z, X (kAxisName); 3 a 5: os contrários. */
    Box lookBox(int i) const {
        const Lens l = lens();
        const Vec q = l.back.way(axisOf(i % 3) * (i < 3 ? 1.f : -1.f));
        const float cx = static_cast<float>(w_) - dp(kEdge + 38), cy = dp(88), r = dp(i < 3 ? 9 : 6);
        return {cx + q.x * dp(28) - r, cy - q.y * dp(28) - r, 2 * r, 2 * r};
    }
    Box panelBox() const {
        const float W = static_cast<float>(w_), bottom = film_ ? stage() - dp(6) : static_cast<float>(h_) - dp(58);
        float w = dp(300), h = dp(60);
        switch (open_) {
            case Open::Add: w = dp(66 * kShapeRow + 8); h = dp(6 + 68 * (kShapeCount / kShapeRow)); break;
            case Open::Color: w = dp(452); h = dp(158); break;
            case Open::Stuff: w = dp(724); h = dp(paintNow().skin && !paintNow().print.art ? 158 : 122); break;
            case Open::Art: w = dp(724); h = dp(paintNow().print.art ? 110 : 66); break;
            case Open::Photos: return album_.sheet(0, 0, W, static_cast<float>(h_), false);
            case Open::Light: w = dp(84 * light::kMoods + 118); h = dp(76); break;
            case Open::List: w = dp(250); h = dp(12) + dp(34) * static_cast<float>(std::max<size_t>(1, std::min<size_t>(6, bench_.scene().things.size()))); break;
            case Open::Soft: w = dp(330); h = dp(50); break;
            case Open::Mirror: w = dp(210); h = dp(50); break;
            case Open::Detail: w = dp(486); h = dp(50); break;
            case Open::Even: w = dp(300); h = dp(50); break;
            case Open::Mask: w = dp(330); h = dp(50); break;
            case Open::Pivot: w = dp(66 * 3 + 86); h = dp(50); break;
            case Open::Ease: w = dp(66 * motion::kEases + 8); h = dp(56); break;
            case Open::Time: w = dp(452); h = dp(50); break;
            case Open::Modes: { const Box b = deskBox(); return {b.x, b.y + b.h + dp(6), dp(70 * 4 + 8), dp(58)}; }
            case Open::Gear: { const float wide = dp(188); return {std::max(dp(8), W - dp(kEdge) - wide), dp(kEdge + kKey + 6), wide, dp(static_cast<float>(gear().size()) * 36 + 8)}; }
            case Open::Send: { const float wide = dp(252); return {std::max(dp(8), W - dp(kEdge) - wide), dp(kEdge + kKey + 6), wide, dp(modelout::kKinds * 44 + 8)}; }
            case Open::Shelf: { const Box d = dockBox(); return {d.x, bottom - dp(54), dp(76 * sculpt::kFamilies + 8), dp(54)}; }
            case Open::Kin: case Open::Forge: {
                const float wide = dp(kCell) * static_cast<float>(family().size()) + dp(8);
                const Box d = dockBox();
                const std::vector<Act> k = strip();
                const float each = d.w / static_cast<float>(std::max<size_t>(1, k.size())), mid = d.x + (static_cast<float>(std::find(k.begin(), k.end(), keeper()) - k.begin()) + 0.5f) * each;
                return {std::round(std::max(dp(8), std::min(W - dp(8) - wide, mid - wide * 0.5f))), bottom - dp(54), wide, dp(54)};
            }
            case Open::Work: w = dp((stepped() ? 540 : 430) + (turned() ? 42 : 0)); h = dp(50); return {std::round((W - w) * 0.5f), static_cast<float>(h_) - dp(58), w, h};
            default: break;
        }
        w = std::min(w, W - dp(16));
        return {std::round((W - w) * 0.5f), bottom - h, w, h};
    }
    Box tabBox(int i) const { const Box p = panelBox(); return {std::max(p.x, dp(50)) + static_cast<float>(i) * dp(84), p.y - dp(36), dp(84), dp(30)}; }
    Box fabricBox(int i) const { const Box p = panelBox(); const float each = (p.w - dp(12)) / 14.f; return {p.x + dp(6) + static_cast<float>(i % 14) * each, p.y + dp(6) + static_cast<float>(i / 14) * dp(56), each, dp(54)}; }
    Box artBox(int i) const { const Box p = panelBox(); return {p.x + dp(100) + static_cast<float>(i) * dp(54), p.y + dp(8), dp(50), dp(50)}; }
    Box castBox(int i) const { const Box p = panelBox(); const float each = std::min(dp(76), (p.w - dp(100 + 216 + 84)) / 4.f); return {p.x + p.w - dp(84) - each * static_cast<float>(print::kWays - i), p.y + dp(8), each, dp(25)}; }
    Box rimBox(int i) const { const Box a = castBox(0); const float each = a.w * 4.f / 3.f; return {a.x + static_cast<float>(i) * each, a.y + dp(27), each, dp(25)}; }
    Box knobBox(int i) const { const Box p = panelBox(); const float each = (p.w - dp(16)) / 5.f; return {p.x + dp(8) + static_cast<float>(i) * each, p.y + dp(64), each, dp(42)}; }
    Box knobTrack(int i) const { const Box b = knobBox(i); return {b.x + dp(14), b.y + dp(16), b.w - dp(28), dp(22)}; }
    Box grainBox() const { const Box p = panelBox(); return {p.x + dp(96), p.y + dp(123), p.w - dp(96 + 20), dp(28)}; }
    Box moodBox(int i) const { const Box p = panelBox(); return {p.x + dp(5) + static_cast<float>(i) * dp(84), p.y + dp(5), dp(82), p.h - dp(10)}; }
    Box squareBox() const { const Box p = panelBox(); return {p.x + dp(10), p.y + dp(10), dp(190), dp(82)}; }
    Box hueBox() const { const Box s = squareBox(); return {s.x, s.y + s.h + dp(8), s.w, dp(14)}; }
    Box dialBox(int i) const { const Box p = panelBox(); return {p.x + dp(318), p.y + dp(12) + static_cast<float>(i) * dp(36), p.w - dp(318 + 18), dp(28)}; }
    Box swatchBox(int i) const { const Box p = panelBox(); const float each = dp(190) / 12.f; return {p.x + dp(10) + static_cast<float>(i) * each, p.y + dp(124), each, dp(24)}; }
    Box wideBox() const { return {dp(kEdge), dp(54), dp(34), (static_cast<float>(h_) - dp(54 + 58 + 6)) * 0.5f}; }
    Box forceBox() const { const Box b = wideBox(); return {b.x, b.y + b.h + dp(6), b.w, b.h}; }
    Box detailBox() const { const Box p = panelBox(); return {p.x + dp(82), p.y + dp(5), p.w - dp(82 + 278), p.h - dp(10)}; }
    Box trackBox() const { const Box p = panelBox(); const float side = turned() ? 42.f : 0.f; return {p.x + dp(108 + side), p.y + dp(5), p.w - dp(108 + side + 122 + (stepped() ? 110 : 0)), p.h - dp(10)}; }
    bool stepped() const { return work_ == Act::Bevel || work_ == Act::Cut || work_ == Act::Chain || work_ == Act::Around || work_ == Act::Twist || work_ == Act::Curl || work_ == Act::Puff; }
    /** Esta ferramenta escolhe o eixo? */
    bool turned() const { return work_ >= Act::Chain && work_ <= Act::Taper; }
    /** As linhas do menu dos três pontos. */
    std::vector<Act> gear() const { return through_ ? std::vector<Act>{Act::Magnet, Act::Grid, Act::Light, Act::Send} : std::vector<Act>{Act::Magnet, Act::Flat, Act::Grid, Act::Light, Act::Send}; }
    void inside(std::vector<Zone>& z) const {
        const Box p = panelBox();
        const auto add = [&](const Box& b, Act a, int i = 0) { z.push_back({b, a, i}); };
        const auto cell = [&](float from, float w, int i) { return Box{p.x + dp(from) + static_cast<float>(i) * dp(w), p.y + dp(6), dp(w - 4), p.h - dp(12)}; };
        if (open_ == Open::Modes) { const int own[] = {0, static_cast<int>(edit_), kModes - 2, kModes - 1}; for (int i = 0; i < 4; ++i) add({p.x + dp(4) + static_cast<float>(i) * dp(70), p.y + dp(4), dp(70), p.h - dp(8)}, Act::Mode, own[i]); }
        if (open_ == Open::Gear) { const std::vector<Act> own = gear(); for (size_t i = 0; i < own.size(); ++i) add({p.x + dp(4), p.y + dp(4) + static_cast<float>(i) * dp(36), p.w - dp(8), dp(36)}, own[i]); }
        if (open_ == Open::Send) for (int i = 0; i < modelout::kKinds; ++i) add({p.x + dp(4), p.y + dp(4) + static_cast<float>(i) * dp(44), p.w - dp(8), dp(44)}, Act::Format, i);
        if (open_ == Open::Kin || open_ == Open::Forge) { const std::vector<Act> k = family(); for (size_t i = 0; i < k.size(); ++i) add({p.x + dp(4) + static_cast<float>(i) * dp(kCell), p.y + dp(4), dp(kCell), p.h - dp(8)}, k[i]); }
        if (open_ == Open::Shelf) for (int i = 0; i < sculpt::kFamilies; ++i) add({p.x + dp(4) + static_cast<float>(i) * dp(76), p.y + dp(4), dp(76), p.h - dp(8)}, Act::Herd, i);
        if (open_ == Open::Add) for (int i = 0; i < kShapeCount; ++i) add({p.x + dp(6) + static_cast<float>(i % kShapeRow) * dp(66), p.y + dp(6) + static_cast<float>(i / kShapeRow) * dp(68), dp(62), dp(62)}, Act::Shape, i);
        if (open_ == Open::Soft) { for (int i = 0; i <= maker::kSoftest; ++i) add(cell(6, 48, i), Act::Level, i); add({p.x + dp(204), p.y + dp(6), p.w - dp(210), p.h - dp(12)}, Act::Glow); }
        if (open_ == Open::Mirror) for (int i = 0; i < 3; ++i) add(cell(6, 67, kAxisRow[i]), Act::Axis, i);
        if (open_ == Open::Detail) { add(detailBox().inset(-dp(8)), Act::Many2); add({p.x + p.w - dp(208), p.y + dp(6), dp(98), p.h - dp(12)}, Act::Remake); add({p.x + p.w - dp(104), p.y + dp(6), dp(98), p.h - dp(12)}, Act::Split); }
        if (open_ == Open::Even) for (int i = 0; i < 3; ++i) add({p.x + p.w - dp(6 + 60 * 3) + dp(60) * static_cast<float>(kAxisRow[i]), p.y + dp(6), dp(56), p.h - dp(12)}, Act::Side, i);
        if (open_ == Open::Mask) { add({p.x + p.w - dp(214), p.y + dp(6), dp(102), p.h - dp(12)}, Act::Unmask); add({p.x + p.w - dp(108), p.y + dp(6), dp(102), p.h - dp(12)}, Act::Remask); }
        if (open_ == Open::Pivot) for (int i = 0; i < 3; ++i) add({p.x + dp(80) + dp(67) * static_cast<float>(i), p.y + dp(6), dp(63), p.h - dp(12)}, Act::Stand, i);
        if (open_ == Open::Ease) for (int i = 0; i < motion::kEases; ++i) add(cell(6, 66, i), Act::Rhythm, i);
        if (open_ == Open::Time) {
            add({p.x + dp(76), p.y + dp(6), dp(36), p.h - dp(12)}, Act::Shorter); add({p.x + dp(176), p.y + dp(6), dp(36), p.h - dp(12)}, Act::Longer);
            for (int i = 0; i < kRateCount; ++i) add({p.x + p.w - dp(6 + 44 * kRateCount) + dp(44) * static_cast<float>(i), p.y + dp(6), dp(40), p.h - dp(12)}, Act::Rate, i);
        }
        if (painting()) for (int i = 0; i < 3; ++i) add(tabBox(i), Act::Tab, i);
        if (open_ == Open::Stuff) {
            for (int i = 0; i < fabric::kKinds; ++i) add(fabricBox(i), Act::Fabric, i);
            if (paintNow().skin && !paintNow().print.art) add(grainBox(), Act::Grain);
        }
        if (open_ == Open::Photos) {
            album_.zones(photos, p, [&](const Box& b, album::Part k, int i) { add(b, k == album::Part::Pick ? Act::Photo : Act::Photos, k == album::Part::Pick ? i : static_cast<int>(k)); });
            std::reverse(z.begin(), z.end());
            return;
        }
        if (open_ == Open::Art) {
            add({p.x + dp(8), p.y + dp(8), dp(86), dp(50)}, Act::Fetch);
            const size_t n = arts().size();
            for (size_t i = 0; i < n; ++i) add(artBox(static_cast<int>(i)), Act::Art, static_cast<int>(i));
            if (paintNow().print.art) {
                add({p.x + p.w - dp(8 + 70), p.y + dp(8), dp(70), dp(50)}, Act::Bare);
                for (int i = 0; i < print::kWays; ++i) add(castBox(i), Act::Cast, i);
                for (int i = 0; i < print::kEdges; ++i) add(rimBox(i), Act::Rim, i);
                for (int i = 0; i < kKnobs; ++i) add(knobBox(i), Act::Knob, i);
            }
        }
        if (open_ == Open::Light) {
            for (int i = 0; i < light::kMoods; ++i) add(moodBox(i), Act::Mood, i);
            add({p.x + p.w - dp(110), p.y + dp(4), dp(106), dp(34)}, Act::Sky); add({p.x + p.w - dp(110), p.y + dp(38), dp(106), dp(34)}, Act::Cinema);
        }
        if (open_ == Open::Color) {
            add(squareBox(), Act::Square);
            add(hueBox().inset(-dp(5)), Act::Hue);
            for (int i = 0; i < 12; ++i) add(swatchBox(i), Act::Swatch, i);
            for (int i = 0; i < 4; ++i) add(dialBox(i), Act::Slider, i);
        }
        if (open_ == Open::List) {
            const auto& all = bench_.scene().things;
            for (size_t i = 0; i < std::min<size_t>(6, all.size()); ++i) {
                const Box r{p.x + dp(6), p.y + dp(6) + static_cast<float>(i) * dp(34), p.w - dp(12), dp(32)};
                add({r.x + r.w - dp(36), r.y, dp(36), r.h}, Act::Eye, static_cast<int>(rowAt(i)));
                add(r, Act::Row, static_cast<int>(rowAt(i)));
            }
        }
        if (open_ == Open::Work && turned()) add({p.x + dp(92), p.y + dp(6), dp(34), p.h - dp(12)}, Act::Way);
        if (open_ == Open::Work) { if (stepped()) { add({p.x + p.w - dp(158), p.y + dp(6), dp(34), p.h - dp(12)}, Act::Less); add({p.x + p.w - dp(86), p.y + dp(6), dp(34), p.h - dp(12)}, Act::More); } add(trackBox().inset(-dp(8)), Act::Amount); add({p.x + p.w - dp(48), p.y + dp(6), dp(42), p.h - dp(12)}, Act::Done); }
    }
    /** Que objeto está nesta linha: os mais novos em cima. */
    size_t rowAt(size_t i) const { return bench_.scene().things.size() - 1 - i; }

    // ---------- pintar os botões ----------
    void label(Painter& g, const std::string& s, float y) const {
        const float w = font_.width(s, dp(theme::kText)) + dp(24);
        const Box b{std::round((static_cast<float>(w_) - w) * 0.5f), y, w, dp(28)};
        g.rrect(b, dp(theme::kPanel), theme::kBar);
        g.text(font_, s, b.x + dp(12), b.y + dp(18.5f), dp(theme::kText), theme::kStrong);
    }
    void middle(Painter& g, const std::string& s, const Box& b, float y, float size, uint32_t c) const {
        const float k = std::min(size, size * (b.w - dp(3)) / std::max(1.f, font_.width(s, size)));
        g.text(font_, s, b.x + (b.w - font_.width(s, k)) * 0.5f, y, k, c);
    }
    /** Uma peça em ponto pequeno, vista de cima e de lado; [hot]: as faces de outra cor. */
    void model(Painter& g, const Mesh& m, const Box& b, float size, uint32_t ink, const std::set<int>& hot = {}, uint32_t mark = 0) const {
        const Mat t = scenery::spin({1, 0, 0}, 0.5f) * scenery::spin({0, 1, 0}, -0.62f);
        std::vector<Vec> at;
        Vec lo{1e9f, 1e9f, 0}, hi{-1e9f, -1e9f, 0};
        for (const Vec& v : m.at) { at.push_back(t.point(v)); lo = {std::min(lo.x, at.back().x), std::min(lo.y, at.back().y), 0}; hi = {std::max(hi.x, at.back().x), std::max(hi.y, at.back().y), 0}; }
        const float k = size / std::max(1e-3f, std::max(hi.x - lo.x, hi.y - lo.y)), cx = b.x + b.w * 0.5f, cy = b.y + b.h * 0.5f;
        std::vector<std::pair<float, size_t>> order;
        for (size_t f = 0; f < m.faces.size(); ++f) { float z = 0; for (const int i : m.faces[f].v) z += at[static_cast<size_t>(i)].z; order.push_back({z / static_cast<float>(m.faces[f].v.size()), f}); }
        std::sort(order.begin(), order.end());
        const Vec sun = world::unit(Vec{-0.35f, 0.85f, 0.45f});
        for (const auto& o : order) {
            const solid::Face& f = m.faces[o.second];
            const Vec n = t.way(solid::normal(m, f));
            if (n.z < 0.02f && f.v.size() > 0 && m.faces.size() > 1) continue;
            const uint32_t c = hot.count(static_cast<int>(o.second)) ? mark : ink;
            const float s = 0.45f + 0.55f * std::max(0.f, dot(n, sun));
            const auto mix = [&](int q) { const float back = static_cast<float>(theme::kBar >> q & 255); return static_cast<uint32_t>(back + (static_cast<float>(c >> q & 255) - back) * s) << q; };
            std::vector<float> p{static_cast<float>(f.v.size())};
            for (const int i : f.v) { p.push_back(cx + (at[static_cast<size_t>(i)].x - (lo.x + hi.x) * 0.5f) * k); p.push_back(cy - (at[static_cast<size_t>(i)].y - (lo.y + hi.y) * 0.5f) * k); }
            g.polys(p, 0xFF000000u | mix(16) | mix(8) | mix(0));
        }
    }
    /** O desenho de cada ferramenta: o cubo depois de ela lhe ter mexido, com a parte nova acesa. */
    void icon(Painter& g, Act a, const Box& b, uint32_t ink) const {
        Mesh m = solid::cube();
        std::set<int> hot;
        const float s = dp(22);
        const auto go = [&](solid::Drive d, float k) { d.put(m, k); };
        switch (a) {
            case Act::Extrude: m = solid::cube(); for (Vec& v : m.at) v.y *= 0.55f; go(solid::extrude(m, {4}), 0.42f); hot = {4}; for (int i = 6; i < 10; ++i) hot.insert(i); break;
            case Act::Inset: go(solid::inset(m, {4}), 0.22f); hot = {4}; break;
            case Act::Bevel: go(solid::bevel(m, {{6, 7}, {2, 3}, {2, 6}, {3, 7}}, &hot), 0.24f); break;
            case Act::Cut: go(solid::loopCut(m, {5, 7}), 0.f); hot = {0, 2, 3, 1}; break;
            case Act::Divide: solid::divide(m, {4}, &hot); { std::set<int> two; int n = 0; for (const int f : hot) if (n++ % 2 == 0) two.insert(f); hot = two; } break;
            case Act::Forge: { m = {}; solid::add(m, solid::cube(), {}); for (Vec& v : m.at) v.y *= 1.5f; go(forge::twist(m, 1, 3), 50); for (int i = 0; i < static_cast<int>(m.faces.size()); i += 3) hot.insert(i); break; }
            case Act::Chain: go(forge::chain(m, 0, 3), 1.4f); for (int i = 6; i < 18; ++i) hot.insert(i); break;
            case Act::Around: go(forge::around(m, 1, 6), 1.7f); for (int i = 6; i < 36; ++i) hot.insert(i); break;
            case Act::Twist: for (Vec& v : m.at) v.y *= 1.8f; go(forge::twist(m, 1, 5), 90); break;
            case Act::Curl: for (Vec& v : m.at) v.y *= 3.2f; go(forge::curl(m, 1, 6), -130); break;
            case Act::Taper: go(forge::taper(m, 1), 60); break;
            case Act::Shell: { solid::Pick top; top.sides = {4}; solid::erase(m, top); go(forge::shell(m), 0.16f); for (int i = 5; i < static_cast<int>(m.faces.size()); ++i) hot.insert(i); break; }
            case Act::Puff: go(forge::puff(m, 4), 100); break;
            case Act::Fill: hot = {4}; break;
            case Act::Flip: hot = {4, 0}; break;
            case Act::Soft: m = solid::ball(12, 8); break;
            case Act::Bridge: {
                m = solid::cube(0.8f);
                Mat to; to.m[12] = 1.7f;
                solid::add(m, solid::cube(0.8f), to);
                Pick two;
                for (size_t f = 0; f < m.faces.size(); ++f) { const Vec c = solid::middle(m, m.faces[f]); if (std::fabs(c.x - 0.4f) < 0.01f || std::fabs(c.x - 1.3f) < 0.01f) two.sides.insert(static_cast<int>(f)); }
                solid::bridge(m, two, &hot);
                break;
            }
            case Act::Apart: {
                const Mesh lid = solid::part(m, {4});
                Mat to; to.m[13] = 0.45f;
                hot = {static_cast<int>(m.faces.size())};
                solid::add(m, lid, to);
                break;
            }
            default: break;
        }
        model(g, m, b, s, ink, hot, theme::kBlue);
    }
    static const char* deskName(int m) { return m == 0 ? tr("Objeto") : m == kModes - 1 ? tr("Animar") : m == kModes - 2 ? tr("Esculpir") : tr("Editar"); }
    /** O sinal de cada modo: um cubo; o cubo com uma face acesa; o barro; e keyframes. */
    void deskSign(Painter& g, int m, const Box& b, uint32_t c) const {
        const float cx = b.x + b.w * 0.5f, cy = b.y + b.h * 0.5f;
        if (m == kModes - 1) {
            g.capsule(cx - dp(10), cy, cx + dp(10), cy, dp(1.75f), c);
            for (const float x : {-7.f, 7.f}) moves::Bar::diamond(g, cx + dp(x), cy, dp(5), x < 0 ? c : theme::kBlue);
        } else if (m == kModes - 2) brushSign(g, sculpt::Brush::Clay, b, c, theme::kBlue);
        else model(g, solid::cube(), b, dp(21), c == theme::kDark ? 0xFF7A818Eu : c, m ? std::set<int>{4} : std::set<int>{}, theme::kBlue);
    }
    /** Pontos, arestas ou faces: o mesmo quadrado, com o que se escolhe aceso. */
    void partSign(Painter& g, int i, const Box& b, uint32_t c) const {
        const float cx = b.x + b.w * 0.5f, cy = b.y + b.h * 0.5f, q = dp(7.5f);
        if (i == 3) g.rrect({cx - q, cy - q, 2 * q, 2 * q}, dp(1.5f), theme::kBlue);
        g.border({cx - q, cy - q, 2 * q, 2 * q}, dp(1.5f), dp(1.5f), c);
        if (i == 1) for (const float x : {-1.f, 1.f}) for (const float y : {-1.f, 1.f}) g.circle(cx + x * q, cy + y * q, dp(3), theme::kBlue);
        if (i == 2) g.capsule(cx + q, cy - q, cx + q, cy + q, dp(4), theme::kBlue);
    }
    void key(Painter& g, const Box& b, bool on, bool down) const {
        g.rrect(b, dp(theme::kKey), on ? theme::kAccent : theme::kBar);
        if (down) g.rrect(b, dp(theme::kKey), theme::kPress);
    }
    void drawPanel(Painter& g) const {
        if (open_ != Open::Work && !film_ && dockBox().w > 0) g.rrect(dockBox(), dp(theme::kPanel), theme::kBar);
        // os botões que andam juntos são uma peça só
        const float k = dp(kKey);
        const auto bar = [&](const Box& b) { g.rrect(b, dp(theme::kKey), theme::kBar); };
        bar({dp(kEdge) + k + dp(6), dp(kEdge), 2 * k, k});
        if (open_ != Open::Work) {
            const float n = film_ ? 1.f : mode_ == Mode::Sculpt ? 5.f : 3.f;
            bar({static_cast<float>(w_) - dp(kEdge) - n * k, dp(kEdge), n * k, k});
            if (editing()) bar({partBox(1).x, partBox(1).y, 3 * k, k});
            if (mode_ != Mode::Sculpt) bar({toolBox(0).x, toolBox(0).y, k, 4 * k});
        }
        if (open_ == Open::None) return;
        const Box p = panelBox();
        g.rrect(p, dp(theme::kPanel), theme::kBar);
        const float ts = dp(theme::kText);
        if (open_ == Open::Photos) { album_.draw(photos, g, p); return; }
        if (open_ == Open::Art) {
            print::Print now = paintNow().print;
            if (fetching_.valid()) g.text(font_, tr("A abrir a imagem…"), artBox(static_cast<int>(arts().size())).x + dp(6), p.y + dp(33) + ts * 0.36f, ts, theme::kSoft);
            else if (arts().empty()) g.text(font_, tr("Põe nesta peça uma imagem do telemóvel"), artBox(0).x + dp(8), p.y + dp(33) + ts * 0.36f, ts, theme::kSoft);
            if (now.art) {
                const Box a = castBox(0), b = rimBox(0);
                g.rrect({a.x, a.y, a.w * print::kWays, a.h}, dp(theme::kKey), theme::kTint);
                g.rrect({b.x, b.y, b.w * print::kEdges, b.h}, dp(theme::kKey), theme::kTint);
                for (int i = 0; i < kKnobs; ++i) {
                    const Box d = knobBox(i), t = knobTrack(i);
                    const float y = t.y + t.h * 0.5f, a = static_cast<float>(knobLeast(i)), z = static_cast<float>(knobMost(i)), v = static_cast<float>(knob(now, i)), zero = t.x + t.w * (-a / (z - a)), at = t.x + t.w * (v - a) / (z - a);
                    g.text(font_, knobName(i), d.x + dp(6), d.y + dp(13), std::min(dp(12), dp(12) * dp(100) / std::max(1.f, font_.width(knobName(i), dp(12)))), theme::kInk);
                    g.rrect({t.x, y - dp(2), t.w, dp(4)}, dp(2), theme::kTintOn);
                    g.rrect({std::min(zero, at), y - dp(2), std::fabs(at - zero), dp(4)}, dp(2), theme::kBlue);
                    g.circle(at, y, dp(8), theme::kStrong);
                    const std::string n = number(v, 0) + (i == 1 ? "°" : "");
                    g.text(font_, n, d.x + d.w - dp(8) - font_.width(n, dp(12)), d.y + dp(13), dp(12), theme::kStrong);
                }
            }
        }
        if (painting()) bar({tabBox(0).x, tabBox(0).y, 3 * tabBox(0).w, tabBox(0).h});
        if (open_ == Open::Stuff && paintNow().skin && !paintNow().print.art) {
            const Box t = grainBox();
            const float y = t.y + t.h * 0.5f, at = t.x + t.w * static_cast<float>(paintNow().size) / 100.f;
            g.text(font_, tr("Tamanho"), p.x + dp(14), y + ts * 0.36f, std::min(ts, ts * dp(74) / std::max(1.f, font_.width(tr("Tamanho"), ts))), theme::kInk);
            g.rrect({t.x, y - dp(2), t.w, dp(4)}, dp(2), theme::kTintOn);
            g.rrect({t.x, y - dp(2), at - t.x, dp(4)}, dp(2), theme::kBlue);
            g.circle(at, y, dp(8), theme::kStrong);
        }
        if (open_ == Open::List && bench_.scene().things.empty()) middle(g, tr("Ainda não há objetos"), p, p.y + p.h * 0.5f + ts * 0.36f, ts, theme::kSoft);
        if (open_ == Open::Work) {
            const Box t = trackBox();
            const float y = t.y + t.h * 0.5f, zero = drive_.least < 0 ? t.x + t.w * (-drive_.least / (drive_.most - drive_.least)) : t.x, at = t.x + t.w * (amount_ - drive_.least) / (drive_.most - drive_.least);
            g.text(font_, nameOf(work_), p.x + dp(16), y + ts * 0.36f, ts, theme::kStrong);
            g.rrect({t.x, y - dp(2), t.w, dp(4)}, dp(2), theme::kTintOn);
            g.rrect({std::min(zero, at), y - dp(2), std::fabs(at - zero), dp(4)}, dp(2), theme::kBlue);
            g.circle(at, y, dp(9), theme::kStrong);
            const std::string n = work_ == Act::Cut ? number((amount_ + 1.f) * 50.f, 0) + "%" : work_ == Act::Taper || work_ == Act::Puff ? number(amount_, 0) + "%" : work_ == Act::Twist || work_ == Act::Curl ? number(amount_, 0) + "°" : number(amount_);
            g.text(font_, n, p.x + p.w - dp(stepped() ? 168 : 58) - font_.width(n, ts), y + ts * 0.36f, ts, theme::kInk);
            if (stepped()) { const std::string s = std::to_string(steps_); g.text(font_, s, p.x + p.w - dp(105) - font_.width(s, ts) * 0.5f, y + ts * 0.36f, ts, theme::kStrong); }
        }
        if (open_ == Open::Even || open_ == Open::Mask || open_ == Open::Pivot) g.text(font_, open_ == Open::Even ? tr("Simetria") : open_ == Open::Mask ? tr("Máscara") : tr("Pivô"), p.x + dp(16), p.y + p.h * 0.5f + ts * 0.36f, ts, theme::kStrong);
        if (open_ == Open::Time) {
            const float y = p.y + p.h * 0.5f + ts * 0.36f;
            g.text(font_, tr("Duração"), p.x + dp(12), y, std::min(ts, ts * dp(60) / std::max(1.f, font_.width(tr("Duração"), ts))), theme::kStrong);
            const std::string n = number(static_cast<float>(bench_.scene().length) / static_cast<float>(bench_.scene().fps), 1) + " s";
            g.text(font_, n, p.x + dp(144) - font_.width(n, ts) * 0.5f, y, ts, theme::kStrong);
            g.text(font_, "fps", p.x + p.w - dp(14 + 44 * kRateCount) - font_.width("fps", ts), y, ts, theme::kInk);
        }
        if (open_ == Open::Detail) {
            const Box t = detailBox();
            const float y = t.y + t.h * 0.5f, a = std::log(static_cast<float>(sculpt::Sculptor::kLeast)), z = std::log(static_cast<float>(sculpt::Sculptor::kMost)), at = t.x + t.w * (std::log(static_cast<float>(detail_)) - a) / (z - a);
            g.text(font_, tr("Detalhe"), p.x + dp(14), y + ts * 0.36f, std::min(ts, ts * dp(58) / std::max(1.f, font_.width(tr("Detalhe"), ts))), theme::kStrong);
            g.rrect({t.x, y - dp(2), t.w, dp(4)}, dp(2), theme::kTintOn);
            g.rrect({t.x, y - dp(2), at - t.x, dp(4)}, dp(2), theme::kBlue);
            g.circle(at, y, dp(9), theme::kStrong);
            const std::string n = number(static_cast<float>(detail_) / 1000.f, detail_ < 10000 ? 1 : 0) + "k";
            g.text(font_, n, p.x + p.w - dp(218) - font_.width(n, ts), y + ts * 0.36f, ts, theme::kInk);
        }
        if (open_ == Open::Color) {
            const Box s = squareBox(), h = hueBox();
            const int w = static_cast<int>(s.w), H = static_cast<int>(s.h), hh = static_cast<int>(h.h);
            std::vector<uint32_t> px(static_cast<size_t>(w) * static_cast<size_t>(H)), bar(static_cast<size_t>(w) * static_cast<size_t>(hh));
            for (int y = 0; y < H; ++y) for (int x = 0; x < w; ++x) px[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)] = 0xFF000000u | colors::rgb({hsv_.h, static_cast<float>(x) / s.w, 1.f - static_cast<float>(y) / s.h});
            for (int x = 0; x < w; ++x) { const uint32_t c = 0xFF000000u | colors::rgb({static_cast<float>(x) / s.w, 1, 1}); for (int y = 0; y < hh; ++y) bar[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)] = c; }
            g.pixels(px, w, H, static_cast<int>(s.x), static_cast<int>(s.y));
            g.pixels(bar, w, hh, static_cast<int>(h.x), static_cast<int>(h.y));
            const float sx = s.x + hsv_.s * s.w, sy = s.y + (1.f - hsv_.v) * s.h, hx = h.x + hsv_.h * h.w;
            g.circle(sx, sy, dp(8), theme::kNight); g.circle(sx, sy, dp(7), theme::kWhite); g.circle(sx, sy, dp(5), 0xFF000000u | colors::rgb(hsv_));
            g.rrect({hx - dp(4), h.y - dp(3), dp(8), h.h + dp(6)}, dp(3), theme::kNight); g.rrect({hx - dp(3), h.y - dp(2), dp(6), h.h + dp(4)}, dp(2), theme::kWhite);
            maker::Paint now = paintNow();
            for (int i = 0; i < 4; ++i) {
                const Box d = dialBox(i);
                const float y = d.y + d.h * 0.5f, at = d.x + d.w * static_cast<float>(dial(now, i)) / 100.f;
                g.text(font_, dialName(i), p.x + dp(216), y + dp(12) * 0.36f, std::min(dp(12), dp(12) * dp(92) / std::max(1.f, font_.width(dialName(i), dp(12)))), theme::kInk);
                g.rrect({d.x, y - dp(2), d.w, dp(4)}, dp(2), theme::kTintOn);
                g.rrect({d.x, y - dp(2), at - d.x, dp(4)}, dp(2), theme::kBlue);
                g.circle(at, y, dp(8), theme::kStrong);
            }
        }
    }
    void button(Painter& g, const Zone& z) const {
        const Box& b = z.box;
        const bool down = act_ == z.act && item_ == z.i && !fingers_.empty() && !roamed_;
        const float cx = b.x + b.w * 0.5f, cy = b.y + b.h * 0.5f, ts = dp(theme::kText);
        const auto plain = [&](const char* d, bool on, bool able = true) { key(g, b, on, down); g.icon(d, b, dp(21), !able ? theme::kDim : on ? theme::kDark : theme::kInk); };
        switch (z.act) {
            case Act::Back: plain("M20 11H7.83l5.59-5.59L12 4l-8 8 8 8 1.41-1.41L7.83 13H20v-2z", false); break;
            case Act::Undo: plain(path::kUndo, false, bench_.canUndo()); break;
            case Act::Redo: plain(path::kRedo, false, bench_.canRedo()); break;
            case Act::Desk: {
                const bool on = open_ == Open::Modes;
                const int m = film_ ? kModes - 1 : static_cast<int>(mode_);
                const uint32_t c = on ? theme::kDark : theme::kStrong;
                key(g, b, on, down);
                deskSign(g, m, {b.x + dp(5), b.y, dp(28), b.h}, on ? theme::kDark : theme::kInk);
                middle(g, deskName(m), {b.x + dp(33), b.y, b.w - dp(33 + 20), b.h}, cy + ts * 0.36f, ts, c);
                const float x = b.x + b.w - dp(12), y = cy + dp(on ? -1.5f : 1.5f), h = dp(on ? -3.5f : 3.5f);
                g.capsule(x - dp(4), y - h, x, y, dp(1.75f), c); g.capsule(x + dp(4), y - h, x, y, dp(1.75f), c);
                break;
            }
            case Act::Mode: {
                const int m = film_ ? kModes - 1 : static_cast<int>(mode_);
                const bool list = b.h > dp(kKey + 2), on = list && editing() ? z.i > 0 && z.i < kModes - 2 : m == z.i, able = !z.i || z.i == kModes - 1 || one();
                if (on || down) g.rrect(b.inset(dp(list ? 1 : 3)), dp(theme::kKey), on ? theme::kAccent : theme::kPress);
                else if (!list) key(g, b, false, false);
                const uint32_t c = on ? theme::kDark : able ? theme::kInk : theme::kDim;
                if (!list) { partSign(g, z.i, b, c); break; }
                deskSign(g, z.i, {b.x, b.y + dp(4), b.w, dp(27)}, c);
                middle(g, deskName(z.i), b, b.y + b.h - dp(7), dp(11), on ? theme::kDark : able ? theme::kStrong : theme::kSoft);
                break;
            }
            case Act::Gear: {
                const bool on = open_ == Open::Gear;
                key(g, b, on, down);
                for (const float y : {-6.f, 0.f, 6.f}) g.circle(cx, cy + dp(y), dp(2), on ? theme::kDark : theme::kInk);
                break;
            }
            case Act::Light: {
                if (down) g.rrect(b, dp(theme::kKey), theme::kPress);
                const float x = b.x + dp(18);
                g.circle(x, cy, dp(4), theme::kInk);
                for (int k = 0; k < 8; ++k) { const float a = static_cast<float>(k) * 0.7853982f; g.capsule(x + std::cos(a) * dp(6.5f), cy + std::sin(a) * dp(6.5f), x + std::cos(a) * dp(9), cy + std::sin(a) * dp(9), dp(1.6f), theme::kInk); }
                g.text(font_, tr("Luz"), b.x + dp(40), cy + ts * 0.36f, ts, theme::kStrong);
                const std::string now = tr(light::mood(bench_.scene().mood).name);
                g.text(font_, now, b.x + b.w - dp(8) - font_.width(now, ts), cy + ts * 0.36f, ts, theme::kSoft);
                break;
            }
            case Act::Mood: {
                const bool on = bench_.scene().mood == z.i;
                if (on) g.rrect(b, dp(theme::kKey), theme::kAccent); else if (down) g.rrect(b, dp(theme::kKey), theme::kPress);
                const int w = static_cast<int>(b.w - dp(8)), h = static_cast<int>(b.h - dp(23));
                g.pixels(samples_.mood(z.i, w, h, dp(4)), w, h, static_cast<int>(b.x + dp(4)), static_cast<int>(b.y + dp(4)));
                middle(g, tr(light::mood(z.i).name), b, b.y + b.h - dp(6), dp(11.5f), on ? theme::kDark : theme::kStrong);
                break;
            }
            case Act::Tab: {
                const bool on = z.i == (open_ == Open::Art ? 2 : open_ == Open::Stuff ? 1 : 0);
                if (on) g.rrect(b, dp(theme::kKey), theme::kAccent); else if (down) g.rrect(b, dp(theme::kKey), theme::kPress);
                middle(g, z.i == 2 ? tr("Imagem") : z.i ? tr("Material") : tr("Cor"), b, cy + ts * 0.36f, ts, on ? theme::kDark : theme::kStrong);
                break;
            }
            case Act::Fetch: case Act::Bare: {
                g.rrect(b, dp(theme::kKey), down ? theme::kPress : theme::kTint);
                g.icon(z.act == Act::Fetch ? "M19 7v2.99s-1.99.01-2 0V7h-3s.01-1.99 0-2h3V2h2v3h3v2h-3zm-3 4V8h-3V5H5c-1.1 0-2 .9-2 2v12c0 1.1.9 2 2 2h12c1.1 0 2-.9 2-2v-8h-3zM5 19l3-4 2 3 3-4 4 5H5z"
                                           : "M19 6.41L17.59 5 12 10.59 6.41 5 5 6.41 10.59 12 5 17.59 6.41 19 12 13.41 17.59 19 19 17.59 13.41 12z", {b.x, b.y + dp(4), b.w, dp(26)}, dp(21), theme::kInk);
                middle(g, z.act == Act::Fetch ? tr("Adicionar") : tr("Tirar"), b, b.y + b.h - dp(7), dp(12), theme::kStrong);
                break;
            }
            case Act::Art: {
                const auto all = arts();
                if (static_cast<size_t>(z.i) >= all.size()) break;
                const png::Image& i = thumb(all[static_cast<size_t>(z.i)]);
                g.cover(i.rgba, i.w, i.h, b, dp(theme::kCel));
                if (paintNow().print.art == all[static_cast<size_t>(z.i)]) g.border(b, dp(theme::kCel), dp(3), theme::kBlue);
                break;
            }
            case Act::Cast: case Act::Rim: {
                const print::Print now = paintNow().print;
                const bool on = (z.act == Act::Cast ? now.way : now.edge) == z.i;
                if (on || down) g.rrect(b, dp(theme::kKey), on ? theme::kAccent : theme::kPress);
                middle(g, z.act == Act::Cast ? castName(z.i) : rimName(z.i), b, cy + dp(12.5f) * 0.36f, dp(12.5f), on ? theme::kDark : theme::kStrong);
                break;
            }
            case Act::Knob: case Act::Photo: case Act::Photos: break;  // já se pintaram com o painel
            case Act::Fabric: {
                const bool on = paintNow().skin == z.i && !paintNow().print.art;
                if (on) g.rrect(b, dp(theme::kKey), theme::kAccent); else if (down) g.rrect(b, dp(theme::kKey), theme::kPress);
                const int s = static_cast<int>(dp(35));
                g.pixels(samples_.fabric(z.i, s), s, s, static_cast<int>(cx - static_cast<float>(s) * 0.5f), static_cast<int>(b.y + dp(3)));
                middle(g, tr(fabric::look(z.i).name), b, b.y + b.h - dp(5), dp(11.5f), on ? theme::kDark : theme::kStrong);
                break;
            }
            case Act::Send: {
                if (down) g.rrect(b, dp(theme::kKey), theme::kPress);
                const float x = b.x + dp(18), w = dp(1.7f), q = dp(7);
                g.capsule(x, cy - q, x, cy + q * 0.35f, w, theme::kInk); g.capsule(x, cy - q, x - q * 0.55f, cy - q * 0.45f, w, theme::kInk); g.capsule(x, cy - q, x + q * 0.55f, cy - q * 0.45f, w, theme::kInk);
                g.capsule(x - q, cy + q * 0.3f, x - q, cy + q, w, theme::kInk); g.capsule(x - q, cy + q, x + q, cy + q, w, theme::kInk); g.capsule(x + q, cy + q, x + q, cy + q * 0.3f, w, theme::kInk);
                g.text(font_, nameOf(z.act), b.x + dp(40), cy + ts * 0.36f, ts, theme::kStrong);
                break;
            }
            case Act::Format: {  // o nome do formato e o que ele leva
                if (down) g.rrect(b, dp(theme::kKey), theme::kPress);
                const modelout::Info& f = modelout::kInfo[z.i];
                const std::string what = tr(f.what);
                const float small = dp(12), room = b.w - dp(24);
                g.text(font_, f.name, b.x + dp(12), b.y + dp(18), dp(15), theme::kStrong);
                g.text(font_, what, b.x + dp(12), b.y + dp(35), std::min(small, small * room / std::max(1.f, font_.width(what, small))), theme::kSoft);
                break;
            }
            case Act::Magnet: case Act::Flat: case Act::Grid: case Act::Sky: case Act::Cinema: {  // as linhas do menu: o desenho, o nome e se está ligado
                const bool on = z.act == Act::Magnet ? magnet_ : z.act == Act::Flat ? eye_.flat : z.act == Act::Sky ? bench_.scene().sky : z.act == Act::Cinema ? bench_.scene().cinema : grid_;
                if (down) g.rrect(b, dp(theme::kKey), theme::kPress);
                const float x = b.x + dp(18), w = dp(1.6f), q = dp(8);
                const uint32_t c = on ? theme::kStrong : theme::kInk;
                const bool bare = z.act == Act::Sky || z.act == Act::Cinema;  // estas só têm o nome
                if (bare) {}
                else if (z.act == Act::Magnet) g.icon("M3 7v6c0 4.97 4.03 9 9 9s9-4.03 9-9V7h-6v6c0 1.66-1.34 3-3 3s-3-1.34-3-3V7H3zm0-5h6v3H3V2zm12 0h6v3h-6V2z", {b.x, b.y, dp(36), b.h}, dp(18), c);
                else if (z.act == Act::Grid) for (const float k : {-0.9f, 0.f, 0.9f}) { g.capsule(x - q, cy + k * q, x + q, cy + k * q, w, c); g.capsule(x + k * q, cy - q, x + k * q, cy + q, w, c); }
                else { g.border({x - q, cy - q * 0.4f, q * 1.4f, q * 1.4f}, dp(1), w, c); g.capsule(x - q * 0.4f, cy - q, x + q, cy - q, w, c); g.capsule(x + q, cy - q, x + q, cy + q * 0.4f, w, c); g.capsule(x - q, cy - q * 0.4f, x - q * 0.4f, cy - q, w, c); g.capsule(x + q * 0.4f, cy - q * 0.4f, x + q, cy - q, w, c); g.capsule(x + q * 0.4f, cy + q, x + q, cy + q * 0.4f, w, c); }
                g.text(font_, nameOf(z.act), b.x + dp(bare ? 8 : 40), cy + ts * 0.36f, std::min(ts, ts * (b.w - dp((bare ? 8 : 40) + 44)) / std::max(1.f, font_.width(nameOf(z.act), ts))), theme::kStrong);
                const Box t{b.x + b.w - dp(38), cy - dp(8), dp(30), dp(16)};
                g.rrect(t, dp(8), on ? theme::kBlue : theme::kTintOn);
                g.circle(on ? t.x + t.w - dp(8) : t.x + dp(8), cy, dp(6), theme::kWhite);
                break;
            }
            case Act::Tool: {
                const bool on = static_cast<int>(tool_) == z.i;
                key(g, b, on, down);
                const uint32_t c = on ? theme::kDark : theme::kInk;
                const float r = dp(9), w = dp(1.75f), a = dp(3.5f);
                if (z.i == 0) for (int k = 0; k < 4; ++k) {  // quatro setas
                    const float ux = k == 0 ? 1.f : k == 1 ? -1.f : 0.f, uy = k == 2 ? 1.f : k == 3 ? -1.f : 0.f, ex = cx + ux * r, ey = cy + uy * r;
                    g.capsule(cx, cy, ex, ey, w, c); g.capsule(ex, ey, ex - ux * a + uy * a, ey - uy * a + ux * a, w, c); g.capsule(ex, ey, ex - ux * a - uy * a, ey - uy * a - ux * a, w, c);
                } else if (z.i == 1) g.icon("M12 6v3l4-4-4-4v3c-4.42 0-8 3.58-8 8 0 1.57.46 3.03 1.24 4.26L6.7 14.8c-.45-.83-.7-1.79-.7-2.8 0-3.31 2.69-6 6-6zm6.76 1.74L17.3 9.2c.44.84.7 1.79.7 2.8 0 3.31-2.69 6-6 6v-3l-4 4 4 4v-3c4.42 0 8-3.58 8-8 0-1.57-.46-3.03-1.24-4.26z", b, dp(22), c);
                else { g.border({cx - r, cy - dp(1), r + dp(1), r + dp(1)}, dp(1.5f), w, c); g.capsule(cx + dp(1), cy - dp(1), cx + r, cy - r, w, c); g.capsule(cx + r, cy - r, cx + r - dp(5.5f), cy - r, w, c); g.capsule(cx + r, cy - r, cx + r, cy - r + dp(5.5f), w, c); }
                break;
            }
            case Act::Many: plain("M18 7l-1.41-1.41-6.34 6.34 1.41 1.41L18 7zm4.24-1.41L11.66 16.17 7.48 12l-1.41 1.41L11.66 19l12-12-1.42-1.41zM.41 13.41L6 19l1.41-1.41L1.83 12 .41 13.41z", many_); break;
            case Act::List: plain("M4 5h2v2H4V5zm4 0h12v2H8V5zM4 11h2v2H4v-2zm4 0h12v2H8v-2zM4 17h2v2H4v-2zm4 0h12v2H8v-2z", open_ == Open::List); break;
            case Act::Color: {
                key(g, b, painting() || open_ == Open::Photos, down);
                g.circle(cx, cy, dp(12), theme::kStrong);
                g.circle(cx, cy, dp(10.5f), chosen_.empty() ? theme::kCell : 0xFF000000u | paintNow().color);
                break;
            }
            case Act::Fit: plain(path::kFit, false); break;
            case Act::Look: {
                const float mx = static_cast<float>(w_) - dp(kEdge + 38), my = dp(88);
                const uint32_t c = kAxis[z.i % 3];
                if (z.i < 3) { g.capsule(mx, my, cx, cy, dp(2), c); g.circle(cx, cy, b.w * 0.5f, c); const char s[2] = {kAxisName[z.i % 3], 0}; middle(g, s, b, cy + dp(3.6f), dp(10), theme::kWhite); }
                else g.circle(cx, cy, b.w * 0.5f, (c & 0xFFFFFFu) | 0x60000000u);
                break;
            }
            case Act::Shape: {
                if (down) g.rrect(b, dp(theme::kKey), theme::kPress);
                static const Mesh small[kShapeCount] = {solid::cube(), solid::ball(14, 8), solid::cylinder(16), solid::cone(16), solid::torus(18, 8), forge::capsule(14, 3), forge::tube(16), forge::pyramid(),
                                                        solid::plane(), solid::disc(18), forge::hexagon(), forge::ramp(), forge::stairs(4), forge::arch(8), forge::star(), forge::heart(20)};
                const bool low = z.i == 4 || z.i == 8 || z.i == 9;
                model(g, small[z.i], {b.x, b.y + dp(2), b.w, dp(38)}, dp(low ? 36 : 28), theme::kInk);
                middle(g, tr(kShapes[z.i].name), b, b.y + b.h - dp(7), dp(11), theme::kStrong);
                break;
            }
            case Act::Level: case Act::Axis: case Act::Glow: {
                const Thing* t = first();
                if (!t) break;
                const bool on = z.act == Act::Level ? t->soft == z.i : z.act == Act::Axis ? t->mirror >> z.i & 1 : t->round;
                g.rrect(b, dp(theme::kKey), on ? theme::kAccent : theme::kTint);
                if (down) g.rrect(b, dp(theme::kKey), theme::kPress);
                const char s[2] = {kAxisName[z.i % 3], 0};
                middle(g, z.act == Act::Level ? (z.i ? "× " + std::to_string(z.i) : std::string(tr("Nada"))) : z.act == Act::Axis ? std::string(s) : std::string(tr("Liso")), b, cy + ts * 0.36f, ts, on ? theme::kDark : theme::kStrong);
                break;
            }
            case Act::Way: {
                g.rrect(b, dp(theme::kKey), down ? theme::kPress : kAxis[way_]);
                const char n[2] = {kAxisName[way_], 0};
                middle(g, n, b, cy + ts * 0.36f, ts, theme::kWhite);
                break;
            }
            case Act::Less: case Act::More: case Act::Shorter: case Act::Longer:
                g.rrect(b, dp(theme::kKey), down ? theme::kPress : theme::kTint);
                g.capsule(cx - dp(5), cy, cx + dp(5), cy, dp(2), theme::kInk);
                if (z.act == Act::More || z.act == Act::Longer) g.capsule(cx, cy - dp(5), cx, cy + dp(5), dp(2), theme::kInk);
                break;
            case Act::Brush: {
                const bool on = static_cast<int>(kneader_.tip.brush) == z.i;
                if (on || down) g.rrect(b.inset(dp(2)), dp(theme::kKey), on ? theme::kAccent : theme::kPress);
                brushSign(g, static_cast<sculpt::Brush>(z.i), {b.x, b.y + dp(3), b.w, dp(27)}, on ? theme::kDark : theme::kInk, on ? theme::kDark : theme::kBlue);
                middle(g, tr(kBrushNames[z.i]), b, b.y + b.h - dp(6.5f), dp(10.5f), on ? theme::kDark : theme::kStrong);
                break;
            }
            case Act::Shelf: case Act::Herd: {
                const int f = z.act == Act::Shelf ? shelf_ : z.i;
                const bool on = z.act == Act::Shelf ? open_ == Open::Shelf : f == shelf_;
                if (on || down) g.rrect(b.inset(dp(2)), dp(theme::kKey), on ? theme::kAccent : theme::kPress);
                brushSign(g, last_[static_cast<size_t>(f)], {b.x, b.y + dp(3), b.w, dp(27)}, on ? theme::kDark : theme::kInk, on ? theme::kDark : theme::kBlue);
                if (z.act == Act::Shelf) { const float x = b.x + b.w - dp(7), y = b.y + dp(9), q = dp(2.6f); g.capsule(x - q, y + q * 0.5f, x, y - q * 0.5f, dp(1.5f), on ? theme::kDark : theme::kStrong); g.capsule(x, y - q * 0.5f, x + q, y + q * 0.5f, dp(1.5f), on ? theme::kDark : theme::kStrong); }
                middle(g, tr(kFamilyNames[f]), b, b.y + b.h - dp(6.5f), dp(10.5f), on ? theme::kDark : theme::kStrong);
                break;
            }
            case Act::Wide: case Act::Force: {
                key(g, b, false, false);
                const float v = z.act == Act::Wide ? std::sqrt((wide_ - kThin) / (kThick - kThin)) : (kneader_.tip.force - 0.02f) / 0.98f, top = b.y + dp(10), len = b.h - dp(20), at = top + len * (1.f - v);
                g.rrect({cx - dp(2), top, dp(4), len}, dp(2), theme::kTintOn);
                g.rrect({cx - dp(2), at, dp(4), top + len - at}, dp(2), theme::kBlue);
                g.circle(cx, at, dp(10), theme::kStrong);
                if (z.act == Act::Wide) g.circle(cx, at, dp(1.5f) + dp(5.5f) * v, theme::kBar);  // uma bola que cresce; na força, uma que enche
                else { g.circle(cx, at, dp(6), theme::kBar); g.circle(cx, at, dp(4.5f), theme::kStrong); if (v > 0.05f) g.circle(cx, at, dp(4.5f) * v, theme::kBar); }
                break;
            }
            case Act::Invert: {
                const bool on = kneader_.tip.invert;
                key(g, b, on, down);
                const uint32_t c = on ? theme::kDark : theme::kInk;
                g.capsule(cx - dp(8), cy - dp(4), cx, cy - dp(4), dp(2), c); g.capsule(cx - dp(4), cy - dp(8), cx - dp(4), cy, dp(2), c); g.capsule(cx + dp(1), cy + dp(6), cx + dp(8), cy + dp(6), dp(2), c);
                g.capsule(cx + dp(7), cy - dp(8), cx - dp(7), cy + dp(8), dp(1.25f), c);
                break;
            }
            case Act::Even: { const bool on = open_ == Open::Even; key(g, b, on, down); sign(g, Sign::FlipH, b, dp(20), on ? theme::kDark : kneader_.tip.mirror ? theme::kBlue : theme::kInk); break; }
            case Act::Detail: {
                const bool on = open_ == Open::Detail;
                key(g, b, on, down);
                const uint32_t c = on ? theme::kDark : theme::kInk;
                const float r = dp(9);
                g.border({cx - r, cy - r, 2 * r, 2 * r}, dp(2), dp(1.5f), c);
                g.capsule(cx, cy - r, cx, cy + r, dp(1.25f), c); g.capsule(cx - r, cy, cx + r, cy, dp(1.25f), c);
                g.capsule(cx + r * 0.5f, cy - r, cx + r * 0.5f, cy, dp(1.25f), c); g.capsule(cx, cy - r * 0.5f, cx + r, cy - r * 0.5f, dp(1.25f), c);
                break;
            }
            case Act::Side: case Act::Remake: case Act::Split: case Act::Unmask: case Act::Remask: {
                const bool on = z.act == Act::Side && (kneader_.tip.mirror >> z.i & 1);
                g.rrect(b, dp(theme::kKey), on ? theme::kAccent : theme::kTint);
                if (down) g.rrect(b, dp(theme::kKey), theme::kPress);
                const char s[2] = {kAxisName[z.i % 3], 0};
                middle(g, z.act == Act::Side ? std::string(s) : std::string(z.act == Act::Remake ? tr("Nova malha") : z.act == Act::Split ? tr("Dividir") : z.act == Act::Unmask ? tr("Limpar") : tr("Inverter")), b, cy + ts * 0.36f, ts, on ? theme::kDark : theme::kStrong);
                break;
            }
            case Act::Row: {
                const Thing& t = bench_.scene().things[static_cast<size_t>(z.i)];
                const bool on = chosen_.count(t.id) != 0;
                if (on) g.rrect(b, dp(theme::kKey), theme::kAccent);
                if (down) g.rrect(b, dp(theme::kKey), theme::kPress);
                g.circle(b.x + dp(16), cy, dp(8), on ? theme::kDark : theme::kOutline);
                g.circle(b.x + dp(16), cy, dp(7), 0xFF000000u | (t.mesh->faces.empty() ? 0u : bench_.scene().of(t.mesh->faces[0].paint).color));
                g.text(font_, t.name, b.x + dp(32) + dp(t.parent ? 10 : 0), cy + ts * 0.36f, ts, on ? theme::kDark : t.hidden ? theme::kSoft : theme::kStrong);
                eyeSign(g, {b.x + b.w - dp(36), b.y, dp(36), b.h}, !t.hidden, on ? theme::kDark : theme::kInk);
                break;
            }
            case Act::Swatch: g.circle(cx, cy, std::min(b.w * 0.5f - dp(1), dp(8)), 0xFF000000u | colors::kPalettes[0].c[z.i]); break;
            case Act::Done: g.rrect(b, dp(theme::kKey), theme::kBlue); sign(g, Sign::Check, b, dp(20), theme::kWhite); break;
            case Act::Play: if (down) g.rrect(b, dp(theme::kKey), theme::kPress); glyph(g, ui::Tool::Play, b, dp(24), d_, theme::kStrong, playing_); break;
            case Act::Prev: case Act::Next: {
                if (down) g.rrect(b, dp(theme::kKey), theme::kPress);
                const std::set<int> k = keyed();
                const float s = z.act == Act::Next ? 1.f : -1.f, u = dp(5);
                const uint32_t c = !k.empty() && (z.act == Act::Next ? *k.rbegin() > frame() : *k.begin() < frame()) ? theme::kInk : theme::kDim;
                g.capsule(cx - s * dp(6), cy - u, cx - s * dp(1), cy, dp(2), c); g.capsule(cx - s * dp(6), cy + u, cx - s * dp(1), cy, dp(2), c);
                moves::Bar::diamond(g, cx + s * dp(6), cy, dp(4.5f), c);
                break;
            }
            case Act::Mark: {
                const bool here = aimed() && keyed().count(frame());
                g.rrect(b, dp(theme::kKey), here ? theme::kAccent : theme::kTint);
                if (down) g.rrect(b, dp(theme::kKey), theme::kPress);
                moves::Bar::diamond(g, cx - dp(4), cy, dp(7), here ? 0xFFFFB02Eu : aimed() ? theme::kStrong : theme::kDim);
                const uint32_t c = here ? theme::kDark : aimed() ? theme::kStrong : theme::kDim;
                g.capsule(cx + dp(6), cy + dp(5), cx + dp(12), cy + dp(5), dp(1.75f), c);
                if (!here) g.capsule(cx + dp(9), cy + dp(2), cx + dp(9), cy + dp(8), dp(1.75f), c);
                break;
            }
            case Act::Ease: { const bool on = open_ == Open::Ease; const int e = easeNow(); if (on) g.rrect(b, dp(theme::kKey), theme::kAccent); if (down) g.rrect(b, dp(theme::kKey), theme::kPress); moves::Bar::curve(g, std::max(0, e), b, dp(17), e < 0 ? theme::kDim : on ? theme::kDark : theme::kInk); break; }
            case Act::Rhythm: {
                const bool on = easeNow() == z.i;
                if (on) g.rrect(b, dp(theme::kKey), theme::kAccent);
                if (down) g.rrect(b, dp(theme::kKey), theme::kPress);
                moves::Bar::curve(g, z.i, {b.x, b.y + dp(4), b.w, dp(20)}, dp(17), on ? theme::kDark : theme::kInk);
                middle(g, tr(motion::kEaseNames[z.i]), b, b.y + b.h - dp(6), dp(11), on ? theme::kDark : theme::kStrong);
                break;
            }
            case Act::Copy: case Act::Paste: if (down) g.rrect(b, dp(theme::kKey), theme::kPress); sign(g, z.act == Act::Copy ? Sign::Copy : Sign::Paste, b, dp(19), (z.act == Act::Copy ? aimed() : shot_ || !copied_.empty()) ? theme::kInk : theme::kDim); break;
            case Act::Film: {
                g.rrect(b, dp(theme::kKey), through_ ? theme::kAccent : theme::kTint);
                if (down) g.rrect(b, dp(theme::kKey), theme::kPress);
                g.icon(path::kVideocam, {b.x + dp(8), b.y, dp(22), b.h}, dp(18), through_ ? theme::kDark : theme::kInk);
                middle(g, tr("Câmara"), {b.x + dp(28), b.y, b.w - dp(34), b.h}, cy + ts * 0.36f, ts, through_ ? theme::kDark : theme::kStrong);
                break;
            }
            case Act::Time: {
                const bool on = open_ == Open::Time;
                if (on) g.rrect(b, dp(theme::kKey), theme::kAccent);
                if (down) g.rrect(b, dp(theme::kKey), theme::kPress);
                const float f = static_cast<float>(bench_.scene().fps);
                middle(g, number(sheet_.now / f, 1) + " / " + number(static_cast<float>(bench_.scene().length) / f, 1) + " s", b, cy + ts * 0.36f, ts, on ? theme::kDark : theme::kStrong);
                break;
            }
            case Act::Stand: {
                g.rrect(b, dp(theme::kKey), down ? theme::kPress : theme::kTint);
                middle(g, z.i == 0 ? tr("Centro") : z.i == 1 ? tr("Em cima") : tr("Em baixo"), b, cy + ts * 0.36f, ts, theme::kStrong);
                break;
            }
            case Act::Rate: {
                const bool on = bench_.scene().fps == kRates[z.i];
                g.rrect(b, dp(theme::kKey), on ? theme::kAccent : theme::kTint);
                if (down) g.rrect(b, dp(theme::kKey), theme::kPress);
                middle(g, std::to_string(kRates[z.i]), b, cy + ts * 0.36f, ts, on ? theme::kDark : theme::kStrong);
                break;
            }
            case Act::Ruler: case Act::Track: case Act::Label: break;  // já se pintaram com a folha
            case Act::Eye: case Act::Square: case Act::Hue: case Act::Slider: case Act::Grain: case Act::Amount: case Act::Many2: break;  // já se pintaram com o painel
            default: {
                const bool on = (z.act == Act::Add && open_ == Open::Add) || (z.act == Act::Soft && open_ == Open::Soft) || (z.act == Act::Mirror && open_ == Open::Mirror) || (z.act == Act::Pivot && open_ == Open::Pivot) || (z.act == Act::Forge && open_ == Open::Forge) || (z.act == Act::Hook && hooking_) || (z.act == Act::Kin && (open_ == Open::Kin || open_ == Open::Pivot));
                if (on || down) g.rrect(b.inset(dp(2)), dp(theme::kKey), on ? theme::kAccent : theme::kPress);
                const Box pic{b.x, b.y + dp(3), b.w, dp(27)};
                const uint32_t c = on ? theme::kDark : theme::kInk;
                switch (z.act) {
                    case Act::Add: g.icon(path::kAdd, pic, dp(24), c); break;
                    case Act::Twin: sign(g, Sign::Twice, pic, dp(20), c); break;
                    case Act::Mirror: sign(g, Sign::FlipH, pic, dp(20), c); break;
                    case Act::Trash: sign(g, Sign::Trash, pic, dp(20), c); break;
                    case Act::All: sign(g, pick_.empty() ? Sign::All : Sign::None_, pic, dp(20), c); break;
                    case Act::Join: {
                        const float y = pic.y + pic.h * 0.5f, x = pic.x + pic.w * 0.5f;
                        for (const float s : {-1.f, 1.f}) { g.capsule(x + s * dp(12), y, x + s * dp(6), y, dp(1.75f), c); g.capsule(x + s * dp(6), y, x + s * dp(9), y - dp(3), dp(1.75f), c); g.capsule(x + s * dp(6), y, x + s * dp(9), y + dp(3), dp(1.75f), c); }
                        g.circle(x, y, dp(3.5f), theme::kBlue);
                        break;
                    }
                    case Act::Loop: {
                        const float y = pic.y + pic.h * 0.5f, x = pic.x + pic.w * 0.5f;
                        for (const float s : {-1.f, 0.f, 1.f}) g.capsule(x + s * dp(8), y - dp(9), x + s * dp(8), y + dp(9), dp(1.25f), c);
                        g.capsule(x - dp(12), y, x + dp(12), y, dp(3), theme::kBlue);
                        break;
                    }
                    case Act::Melt: {  // a linha do meio desaparece
                        const float y = pic.y + pic.h * 0.5f, x = pic.x + pic.w * 0.5f, q = dp(9);
                        g.border({x - q, y - q, 2 * q, 2 * q}, dp(2), dp(1.75f), c);
                        for (const float s : {-0.55f, 0.f, 0.55f}) g.capsule(x, y + q * s - dp(1.2f), x, y + q * s + dp(1.2f), dp(2), theme::kBlue);
                        break;
                    }
                    case Act::Unite: {
                        const float y = pic.y + pic.h * 0.5f, x = pic.x + pic.w * 0.5f, q = dp(13);
                        g.rrect({x - dp(10), y - dp(10), q, q}, dp(2), c); g.rrect({x - dp(3), y - dp(3), q, q}, dp(2), c); g.rrect({x - dp(3), y - dp(3), dp(6), dp(6)}, dp(1), theme::kBlue);
                        break;
                    }
                    case Act::Ground: {
                        const float y = pic.y + pic.h * 0.5f, x = pic.x + pic.w * 0.5f;
                        g.rrect({x - dp(5.5f), y - dp(3), dp(11), dp(10)}, dp(2), c);
                        g.capsule(x - dp(12), y + dp(9.5f), x + dp(12), y + dp(9.5f), dp(2), theme::kBlue);
                        g.capsule(x, y - dp(11), x, y - dp(6), dp(1.75f), theme::kBlue); g.capsule(x, y - dp(5.5f), x - dp(3), y - dp(8.5f), dp(1.75f), theme::kBlue); g.capsule(x, y - dp(5.5f), x + dp(3), y - dp(8.5f), dp(1.75f), theme::kBlue);
                        break;
                    }
                    case Act::Pivot: {
                        const float y = pic.y + pic.h * 0.5f, x = pic.x + pic.w * 0.5f, q = dp(10);
                        g.border({x - q * 0.62f, y - q * 0.62f, q * 1.24f, q * 1.24f}, q * 0.62f, dp(1.75f), c);
                        for (const float s : {-1.f, 1.f}) { g.capsule(x + s * q * 0.62f, y, x + s * q * 1.1f, y, dp(1.75f), c); g.capsule(x, y + s * q * 0.62f, x, y + s * q * 1.1f, dp(1.75f), c); }
                        g.circle(x, y, dp(2.75f), theme::kBlue);
                        break;
                    }
                    case Act::Hook: case Act::Free: {  // dois elos: juntos, ou afastados
                        const float y = pic.y + pic.h * 0.5f, x = pic.x + pic.w * 0.5f, far = z.act == Act::Hook ? dp(5) : dp(8.5f);
                        for (const float s : {-1.f, 1.f}) g.border({x + s * far - dp(7.5f), y - dp(4.5f), dp(15), dp(9)}, dp(4.5f), dp(1.9f), s > 0 ? theme::kBlue : c);
                        break;
                    }
                    case Act::Kin:
                        if (mode_ != Mode::Whole) { for (const float x : {-7.f, 0.f, 7.f}) g.circle(pic.x + pic.w * 0.5f + dp(x), pic.y + pic.h * 0.5f, dp(2.25f), c); break; }
                        g.icon("M12 2C8.13 2 5 5.13 5 9c0 5.25 7 13 7 13s7-7.75 7-13c0-3.87-3.13-7-7-7zm0 9.5c-1.38 0-2.5-1.12-2.5-2.5s1.12-2.5 2.5-2.5 2.5 1.12 2.5 2.5-1.12 2.5-2.5 2.5z", pic, dp(20), c);
                        break;
                    case Act::Bake: g.icon("M18 8h-1V6c0-2.76-2.24-5-5-5S7 3.24 7 6v2H6c-1.1 0-2 .9-2 2v10c0 1.1.9 2 2 2h12c1.1 0 2-.9 2-2V10c0-1.1-.9-2-2-2zM9 6c0-1.66 1.34-3 3-3s3 1.34 3 3v2H9V6z", pic, dp(20), c); break;
                    default: icon(g, z.act, pic, on ? 0xFF7A818Eu : c);
                }
                middle(g, z.act == Act::All && !pick_.empty() ? tr("Largar") : z.act == Act::Kin ? (mode_ == Mode::Whole ? tr("Posição") : tr("Mais")) : nameOf(z.act), b, b.y + b.h - dp(6.5f), dp(10.5f), on ? theme::kDark : theme::kStrong);
            }
        }
    }
    void eyeSign(Painter& g, const Box& b, bool on, uint32_t c) const {
        g.icon(on ? "M12 4.5C7 4.5 2.73 7.61 1 12c1.73 4.39 6 7.5 11 7.5s9.27-3.11 11-7.5c-1.73-4.39-6-7.5-11-7.5zM12 17c-2.76 0-5-2.24-5-5s2.24-5 5-5 5 2.24 5 5-2.24 5-5 5zm0-8c-1.66 0-3 1.34-3 3s1.34 3 3 3 3-1.34 3-3-1.34-3-3-3z"
                  : "M12 9c-1.66 0-3 1.34-3 3s1.34 3 3 3 3-1.34 3-3-1.34-3-3-3z", b, dp(18), on ? c : theme::kSoft);
    }

    static constexpr float kStep = 0.1f;
    static constexpr int kRates[] = {12, 24, 30, 60}, kRateCount = 4;
    const float& d_;
    const font::Font& font_;
    mutable MaskCache cache_;
    learn::Coach coach_;
    // a animação
    dope::Sheet sheet_;
    bool film_ = false, through_ = false, playing_ = false, shot_ = false, hooking_ = false;
    int64_t played_ = 0, from_ = 0, hold_ = 0;  // quando se carregou em reproduzir, e em que frame; de quem é o keyframe em que se pegou
    int holdAt_ = 0, holdWas_ = 0;
    maker::Eye free_;                           // por onde se andava antes de se ver pela câmara
    std::map<int64_t, world::Place> copied_;
    key3d::Sight seen0_;
    std::vector<int64_t> who_;                  // de que objeto é cada nó
    uint64_t posed_ = 0, bodyPose_ = 0;
    maker::Bench bench_;
    maker::Builder build_;
    mutable fabric::Samples samples_;
    album::Album album_;                                              // a galeria, para pôr uma imagem numa peça
    std::future<std::shared_ptr<const print::Art>> fetching_;         // a que se está a abrir
    std::vector<std::shared_ptr<const print::Art>> arts_;             // as que se trouxeram
    mutable std::map<std::shared_ptr<const print::Art>, png::Image> thumbs_;
    const png::Image& thumb(const std::shared_ptr<const print::Art>& a) const {
        if (thumbs_.size() > 24) thumbs_.clear();
        const auto it = thumbs_.emplace(a, png::Image{});
        if (it.second) it.first->second = print::fitted(a->image, 128);
        return it.first->second;
    }
    float panned_ = 0, raised_ = 0;
    int64_t raisedAt_ = 0;
    mutable std::map<std::pair<int, int>, std::vector<uint8_t>> swatches_;  // a amostra de cada pincel com relevo
    maker::Eye eye_, eye0_;
    bool on_ = false, leaving_ = false;
    int format_ = -1;
    int w_ = 1, h_ = 1;
    Mode mode_ = Mode::Whole;
    Tool tool_ = Tool::Move;
    Open open_ = Open::None;
    bool many_ = false, magnet_ = false, grid_ = true;
    Mode edit_ = Mode::Side;         // pontos, arestas ou faces: o último em que se esteve
    sculpt::Sculptor kneader_;
    float wide_ = 28.f;              // o raio do pincel no ecrã, em dp
    int detail_ = sculpt::Sculptor::kStart;
    sculpt::Hit hit_;                // onde está o dedo no barro
    float cutX_ = 0, cutY_ = 0;
    bool over_ = false, sizing_ = false;
    std::set<int64_t> chosen_;
    Pick pick_;
    // o que se pinta, e de quando é
    std::shared_ptr<const scenery::Ready> is_;
    std::shared_ptr<const wire::Marks> ground_, body_;
    mutable std::shared_ptr<const solid::Web> web_;  // as arestas da última peça que se mostrou
    mutable solid::Faces webOf_;
    mutable size_t webAt_ = 0;
    bool thick_ = false;
    wire::Sight sight_;
    int seat_ = -1;                  // que nó é o que se está a esculpir
    uint64_t seenForm_ = 0, shownStir_ = 0;
    uint64_t seen_ = 0, look_ = 1, picks_ = 1, shownLook_ = 0, shownRevision_ = 0, bodyRevision_ = 0, bodyPick_ = 0;
    uint32_t shownTones_ = 0;
    static constexpr int kSpan = 12;  // quantos quadrados grandes há do meio até à beira da grelha
    struct Floor { uint32_t tones = 0; float cell = 0; int thin = 0; int64_t x = 0, z = 0; bool operator==(const Floor& o) const { return tones == o.tones && cell == o.cell && thin == o.thin && x == o.x && z == o.z; } };
    Floor floorOf_;                  // que grelha é a que está feita
    // os dedos
    std::map<int, Finger> fingers_;
    Act act_ = Act::None;
    int item_ = 0;
    Drag drag_ = Drag::None;
    size_t most_ = 0;                // quantos dedos já estiveram neste gesto
    bool roamed_ = false;
    int64_t down_ = 0;
    int handle_ = -1;
    float gx_ = 0, gy_ = 0, turned_ = 0;
    Vec hub_, axes_[3];
    // a ferramenta a meio
    solid::Drive drive_;
    float amount_ = 0;
    Act work_ = Act::None;
    int shelf_ = 0;  // a família de pincéis à vista
    std::array<sculpt::Brush, sculpt::kFamilies> last_{sculpt::Brush::Clay, sculpt::Brush::Scrape, sculpt::Brush::Rock, sculpt::Brush::Rope};
    bool hinted_ = false;
    int way_ = 1;  // o eixo da ferramenta de moldar
    int steps_ = 1, soften_ = 1;  // os degraus de agora; os do último chanfro
    std::shared_ptr<const Mesh> raw_;  // a peça antes da ferramenta, para a refazer com outros degraus
    std::function<solid::Drive(Mesh&, Pick*)> again_;
    std::shared_ptr<const Mesh> made_;
    Pick was_, after_;
    colors::Hsv hsv_;
    std::string note_, toast_, said_;
    int64_t until_ = 0;
};

}  // namespace studio::ui::workshop
