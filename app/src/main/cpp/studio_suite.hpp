// O ecrã do modo Studio: o filme em cima e a timeline em baixo. A agulha está parada ao meio e a fita passa por baixo dela. Toca-se num
// pedaço para o escolher (as pegas aparem-no), segura-se para o levar para outro sítio ou outra faixa, e com ele escolhido mexe-se-lhe no
// filme com os dedos. O que o filme é e como muda está em studio_reel.hpp e studio_film.hpp.
#pragma once
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <future>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "studio_lang.hpp"
#include "studio_app.hpp"
#include "studio_beat.hpp"
#include "studio_cover.hpp"
#include "studio_console.hpp"
#include "studio_darkroom.hpp"
#include "studio_gesture.hpp"
#include "studio_glyphs.hpp"
#include "studio_motionbar.hpp"
#include "studio_take.hpp"
#include "studio_reel.hpp"
#include "studio_trims.hpp"
#include "studio_signs.hpp"
#include "studio_text.hpp"
#include "studio_thumbs.hpp"
#include "studio_typing.hpp"

namespace studio::ui::suite {

enum class Act : int {
    None = -1, Back, Undo, Redo, Export, Play, Add,
    Draw, Write, Style, Move, Cut, Twice, Lift, Many, Group, Prev, Mark, Next, Record, Carry, Grow, Turn, Ease, Fade, Filter, Adjust, Effects, Enliven, Crop, Mask, Flip, Curves, Blend, Freeze, Fold, Walk, Rise, Sink, Depth, Volume, Speed, Voice, Beats, Vocal, Reset, Clear, Trash, Done, kKeys,
    New, List, Words, Picture, World, Sound, Camera, Over, Format, Ground, Row, Sheet, Ratio, Shade, Seat, Slider, Rhythm, Pick, Swap, All, Tab, Dial, Stamp, Run, Joint, Face, Ink, Field, Key, Card, Stage, Tape, Piece, Left, Right, Graph, Channel, Coat, Shape,
    Sounds, Tints, Motions, Others, Canvas, Kinds, Audio, Mic, Foley, Shut,  // no editor: as famílias de ferramentas, e a seta que volta à fila principal
    Retouch, Slice, Eye, Up, Down, Loose, Outline, Stack  // nas fotografias: retocar, cortar, e as camadas
};
constexpr uint32_t kWritten = 0xFF7A5CC8u;  // os pedaços de texto na fita
constexpr uint32_t kCoat = 0xFF1F9E8Fu;     // as camadas de ajuste
constexpr uint32_t kRecord = 0xFFE5483Du;  // o vermelho de gravar, igual em todos os temas
constexpr int kFirstAction = static_cast<int>(Act::Draw), kKeys = static_cast<int>(Act::kKeys);
/** O que o ecrã pede a quem o tem: abrir uma animação para desenhar, voltar ao Desenho, ir buscar uma imagem ou um som. */
enum class Ask : int { None, Draw, Leave, Picture, World, Sound, Voice, Export, Depth };

class Suite {
public:
    Suite(const float& density, const font::Font& letters) : d_(density), font_(letters), dark_(density, letters), desk_(density, letters) {}
    using Face = std::function<const thumbs::Thumb&(app::Session&, int64_t)>;
    /** Os desenhos vistos de perto, para as amostras dos filtros, efeitos e passagens: as da fita são pequenas demais e ficavam desfocadas. */
    mutable thumbs::Thumbs close;
    using Back = std::function<void(Painter&, const Box&, float)>;

    bool on() const { return on_; }
    /** Está a ouvir uma música, à procura das batidas. */
    bool listening() const { return on_ && (asked_ || !hearing_.empty() || dark_.waiting() || desk_.waiting()); }
    film::Reel& reel() { return reel_; }
    const film::Reel& reel() const { return reel_; }
    /** [edits]: é o editor de vídeo, com as ferramentas à vista e os nomes por baixo; senão, o Studio de uma animação. [photo]: é uma fotografia, e em vez da fita há camadas. */
    void enter(app::Session& S, bool edits = false, bool photo = false) { photo_ = reel_.still = photo; loose_ = false; pile_ = 0.f; dark_.drop(nullptr); desk_.drop(); faces_.clear(); S.live = {}; on_ = true; edits_ = edits; over_ = false; live_ = false; if (onCamera()) reel_.chosen = 0; choosing_ = false; until_ = 0; release(); open_ = Open::None; reel_.open(S); if (photo_) { reel_.seek(0); if (!reel_.picked()) reel_.chosen = ground(); } }
    void leave(app::Session& S) { if (!on_) return; dark_.settle(S, reel_); desk_.close(S, reel_); endWriting(S); finish(S, 0, true); live_ = false; release(); reel_.close(S); on_ = false; }
    void drop() { dark_.drop(nullptr); desk_.drop(); on_ = live_ = false; release(); open_ = Open::None; reel_.drop(); }
    /** O projeto vai fechar-se. */
    void part(app::Session& S) { reel_.leave(S); }
    /** A app vai para trás. */
    void rest(app::Session& S, int64_t t) { if (!on_) return; dark_.settle(S, reel_); desk_.close(S, reel_); endWriting(S); finish(S, t, true); reel_.end(S, true); release(); reel_.play(S, false, t); clip::booth().clear(); }
    Ask take() { const Ask a = ask_; ask_ = Ask::None; return a; }
    /** O botão de voltar. */
    void back(app::Session& S) {
        if (dark_.on()) { dark_.back(S, reel_); return; }
        if (desk_.on()) { desk_.back(S, reel_); return; }
        if (mode_ == Mode::Take) { finish(S, 0, false); release(); return; }
        if (open_ == Open::Words) { endWriting(S); return; }
        if (open_ != Open::None) { open_ = Open::None; return; }
        if (choosing()) { choosing_ = false; reel_.more.clear(); return; }
        if (live_ && armed_) { armed_ = false; return; }
        if (live_) { reel_.end(S, false); release(); done(); return; }
        if (edits_ && opened() != Act::None) { family_ = Act::None; return; }
        if (reel_.chosen && !photo_) { reel_.end(S, false); release(); reel_.chosen = 0; return; }
        ask_ = Ask::Leave;
    }
    /** Chegaram imagens (cada uma já é uma animação), ou um som. */
    void pictures(app::Session& S, const std::vector<int64_t>& made) {
        if (photo_) { for (const int64_t n : made) reel_.add(S, n, true, reel_.length() > 0 ? 0.6f : 1.f); reveal(); return; }
        for (const int64_t n : made) { if (const film::Piece* p = reel_.picked(); p && made.size() > 1 && n != made[0]) reel_.seek(p->end()); reel_.add(S, n, over_, over_ ? 0.5f : 1.f); }
        reveal();
    }
    bool video(app::Session& S, const clip::Came& v, sound::Heard* h) {
        if (const film::Piece* p = reel_.picked(); p && first_ == p->id) reel_.seek(p->end());  // vários de uma vez ficam por ordem
        const bool ok = reel_.add(S, v, h, over_, over_ ? 0.5f : 1.f);
        if (ok) first_ = reel_.chosen;
        reveal();
        return ok;
    }
    /** Vão chegar vídeos: o primeiro entra junto à agulha. */
    void expect() { first_ = 0; }
    /** Um vídeo novo já tem tudo o que se escolheu: começa-se do princípio. */
    void begun() { if (photo_) reel_.anew(); reel_.seek(0); reel_.chosen = photo_ ? ground() : 0; }
    /** É uma fotografia? */
    bool photo() const { return photo_; }
    /** O retoque e o corte, para quem está a aprender e para os testes. */
    dark::Darkroom& dark() { return dark_; }
    const dark::Darkroom& dark() const { return dark_; }
    bool edits() const { return edits_; }
    /** O quadro do filme, na folha. */
    field::Field screen(const app::Session& S) const { return reel_.screen(S); }
    bool sound(app::Session& S, sound::Heard& h) { const bool ok = reel_.add(S, h); reveal(); return ok; }
    /** Uma voz acabada de gravar: entra já limpa, e abre-se a mesa para quem a quiser mudar. */
    bool spoke(app::Session& S, sound::Heard& h) {
        const bool ok = reel_.add(S, h, vocal::recipeOf(1));
        reveal();
        if (ok) { open_ = Open::None; desk_.voice(reel_, reel_.chosen); }
        return ok;
    }
    /** A mesa de som, para quem está a aprender e para os testes. */
    const console::Console& desk() const { return desk_; }

    /** Um cenário 3D, já aberto. */
    bool space(app::Session& S, const std::string& name, std::vector<uint8_t> file, std::shared_ptr<const scenery::Ready> ready) { const bool ok = reel_.add(S, name, std::move(file), std::move(ready)); reveal(); if (ok) { walks_ = true; note_ = tr("Um dedo olha à volta. Afasta dois dedos para andares em frente"); } return ok; }

    // ---------- escrever ----------
    /** O campo em que se escreve um texto do filme, ou nulo. */
    bool writing() const { return open_ == Open::Words; }
    typing::Field* typing() { return open_ == Open::Words ? &words_ : nullptr; }
    /** O que se vai escrevendo vê-se logo no filme. Um texto novo entra por cima do resto, na agulha. */
    void typed() {
        if (open_ != Open::Words) return;
        reel_.preview([&](film::Film& f) {
            film::Piece p = writing_;
            p.name = words_.text;
            if (film::Piece* q = film::pieceOf(f, p.id)) { q->name = p.name; return true; }
            return photo_ ? film::layers::put(f, p) : film::insert(f, film::laneFor(f, film::Text, p.start, p.length), p);
        });
        reel_.chosen = writing_.id;
    }
    /** Acabou-se de escrever: fica tudo num passo de desfazer. Vazio, fica como estava. */
    void endWriting(app::Session& S) {
        if (open_ != Open::Words) return;
        open_ = Open::None;
        reel_.end(S, !words_.value().empty());
        if (!reel_.picked()) reel_.chosen = 0;
        reveal();
    }
    /** Quanto do ecrã o teclado tapa, em píxeis. */
    void covered(float px) { keyboard_ = px; }

    void layout(float w, float h, float top, float bottom) { w_ = w; h_ = h; top_ = top; bottom_ = bottom; dark_.layout(w, h, top, bottom); desk_.layout(w, h, top, bottom); }
    bool holding() const { return !fingers_.empty() || dark_.holding() || desk_.holding(); }
    /** Está-se a marcar o movimento de um pedaço. */
    bool marking() const { return live_; }
    bool armed() const { return live_ && armed_; }
    /** Está-se a escolher a distância de um pedaço. */
    bool deep() const { return open_ == Open::Depth; }
    /** Que aspeto se está a dar: 1 os filtros, 2 os ajustes, 3 os efeitos, 4 as animações, 5 o recorte, 6 a máscara, 7 as curvas, 8 a mistura, 0 nenhum. */
    int tinting() const { return open_ == Open::Filter ? 1 : open_ == Open::Adjust ? 2 : open_ == Open::Effects ? 3 : open_ == Open::Lively ? 4 : open_ == Open::Crop ? 5 : open_ == Open::Mask ? 6 : open_ == Open::Curves ? 7 : open_ == Open::Blend ? 8 : open_ == Open::Dress ? 9 : open_ == Open::Rise ? 10 : open_ == Open::Sink ? 11 : open_ == Open::Fold ? 12 : open_ == Open::Speed ? 13 : 0; }
    /** A curva em que se está: 0 todas as cores, 1 a 3 cada uma. */
    int channel() const { return open_ == Open::Curves ? channel_ : 0; }
    /** O fundo do filme, de uma vez. */
    void paint(app::Session& S, int32_t rgb) { reel_.edit(S, [&](film::Film& f) { return std::exchange(f.back, rgb) != rgb; }); }
    /** Onde está o ponto [i] da dobra, para quem está a aprender e para os testes. */
    Box foldDot(const app::Session& S, int i) const { const film::Piece* p = reel_.picked(); if (!p || open_ != Open::Fold) return {}; float x, y; dotAt(sightOf(S, *p), warp::netAt(p->warp, static_cast<float>(fxTick())), i, &x, &y); return Box{x - dp(16), y - dp(16), dp(32), dp(32)}; }
    /** Onde pegar no recorte (o meio do lado esquerdo), e o meio do filme: para quem está a aprender. */
    Box corner(const app::Session& S) const { const film::Piece* p = reel_.picked(); if (!p || open_ != Open::Crop) return {}; const Sight q = sightOf(S, *p); const Box b = cropped(q.box, p->crop); float x, y; q.to(b.x, b.y + b.h * 0.5f, &x, &y); return Box{x - dp(16), y - dp(16), dp(32), dp(32)}; }
    Box middle(const app::Session& S) const { if (open_ != Open::Mask) return {}; const Xform v = view(S); float x, y; v.apply(static_cast<float>(screen(S).fw) * 0.5f, static_cast<float>(screen(S).fh) * 0.5f, &x, &y); return Box{x - dp(20), y - dp(20), dp(40), dp(40)}; }
    /** O filme corre e o que o dedo faz fica gravado. */
    bool recording() const { return mode_ == Mode::Take; }
    /** Há algo a andar sozinho. */
    bool moving() const { return on_ && (reel_.playing() || std::fabs(fling_) > 0.f || (mode_ == Mode::Carry || mode_ == Mode::Trim)); }

    /** O filme no ecrã. */
    Xform view(const app::Session& S) const {
        const field::Field now = screen(S);
        if (dark_.on()) return dark_.view(reel_.film(), now);
        const Box b = stage();
        if (photo_) {
            const film::Trimmed& c = reel_.film().cut;
            const Xform whole = dark::fitted(b, c.on ? c.w : static_cast<float>(now.fw), c.on ? c.h : static_cast<float>(now.fh)).after(c.out());
            return open_ == Open::Words ? whole : dark_.loupe.over(whole);
        }
        const float fw = static_cast<float>(now.fw), fh = static_cast<float>(now.fh);
        Xform v;
        v.scale = std::max(1e-3f, std::min(b.w / fw, b.h / fh));
        v.ox = std::round(b.x + (b.w - fw * v.scale) * 0.5f);
        v.oy = std::round(b.y + (b.h - fh * v.scale) * 0.5f);
        return v;
    }
    film::Scene scene(app::Session& S) const {
        dark_.show(S);
        film::Scene c = reel_.scene(S, eye(), view(S));
        if (dark_.work() == dark::Darkroom::Work::Slice) c.cut = {};  // a cortar vê-se tudo
        if (open_ == Open::Crop && !reel_.playing()) for (film::Part& p : c.parts) if (p.piece == reel_.chosen) p.effects.erase(std::remove_if(p.effects.begin(), p.effects.end(), [](const fx::Live& l) { return l.kind == fx::kCropping; }), p.effects.end());
        if (bare_) for (film::Part& p : c.parts) if (p.piece == reel_.chosen) { p.grade = {}; p.effects.clear(); }
        return c;
    }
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
    /** A família onde esta ferramenta está arrumada, se há mais do que ela lá dentro; ou nenhuma. */
    Act homeOf(const app::Session& S, Act a) const { for (const Family& f : families()) if (const auto in = within(S, f.act); edits_ && in.size() > 1 && std::find(in.begin(), in.end(), a) != in.end()) return f.act; return Act::None; }
    /** Onde tocar para chegar a esta ferramenta: ela própria; se está arrumada, a família dela; e antes disso a seta que fecha a que estiver aberta. */
    Box wayTo(const app::Session& S, Act a) const {
        if (const Box b = boxOf(S, a); b.w > 0) return b;
        const Act home = homeOf(S, a);
        if (home != Act::None) if (const Box b = boxOf(S, home); b.w > 0) return b;
        return home != Act::None || (edits_ && opened() != Act::None) ? boxOf(S, Act::Shut) : Box{};
    }
    /** Onde está a fita. */
    Box band() const { return panel(); }
    /** A régua do tempo, onde se desliza sem apanhar nenhum pedaço (o meio dela). */
    Box ruler() const { const Box p = panel(); return Box{std::round(w_ * 0.5f - dp(110)), p.y, dp(220), dp(kRuler)}; }
    float xOf(int64_t t) const { return std::round(w_ * 0.5f + static_cast<float>(static_cast<double>(t - reel_.needle()) * perSample())); }
    Box tape() const { const Box p = panel(); return Box{p.x, p.y + dp(kRuler), p.w, p.h - dp(kRuler) - dp(4)}; }

    // ---------- toques ----------
    void touch(app::Session& S, int action, int id, float x, float y, int64_t t) {
        if (desk_.holding() || (desk_.on() && fingers_.empty() && (action != app::Down || desk_.panel().has(x, y)))) { desk_.touch(S, reel_, action, id, x, y, t); return; }
        if (desk_.on() && action == app::Down && fingers_.empty() && std::none_of(std::begin(kBeside), std::end(kBeside), [&](Act a) { return keyBox(S, a).has(x, y); })) return;
        if (dark_.holding() || (dark_.on() && fingers_.empty() && (action != app::Down || !(keyBox(S, Act::Back).has(x, y) || keyBox(S, Act::Undo).has(x, y) || keyBox(S, Act::Redo).has(x, y))))) { dark_.touch(S, reel_, action, id, x, y, t); return; }
        if (action == app::Cancel) { finish(S, t, false); reel_.end(S, false); reel_.seek(reel_.needle()); rec_ = gesture::Recognizer(config()); release(); return; }
        if (action == app::Down) {
            const bool first = fingers_.empty();
            if (first) rec_ = gesture::Recognizer(config());
            fingers_[id] = Finger{x, y, x, y, x, y};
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
            f->second.lx = x; f->second.ly = y;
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
        if (was == Mode::Curve) { reel_.end(S, true); loosen(); }
        if (was == Mode::Order) reel_.end(S, true);
        if (was == Mode::Near) calm(S);
        if (was == Mode::Shape || was == Mode::Fit || was == Mode::Carry || was == Mode::Trim || was == Mode::Key) {
            if ((was == Mode::Shape || was == Mode::Fit) && !fingers_.empty()) { reel_.end(S, true); for (auto& f : fingers_) { f.second.x0 = f.second.x; f.second.y0 = f.second.y; } grab(S); return; }  // ficou um dedo: continua a levá-lo
            reel_.end(S, true);
            if (was == Mode::Trim) reel_.seek(reel_.needle());
            hint_ = {};
        }
        if (!fingers_.empty()) { mode_ = Mode::Idle; many_ = true; return; }
        if (g.action == gesture::Undo) back(S, false);
        else if (g.action == gesture::Redo) back(S, true);
        else if (!many_ && !roamed && !told) tap(S, x, y, t);
        else if (was == Mode::Scroll && t - lastT_ < 60) fling_ = speed_;
        if (was == Mode::Slide) { reel_.end(S, true); if (open_ == Open::Joint || (open_ == Open::Lively && tab_ < 2)) watch(S, t); }
        release();
    }

    /** true = há algo novo a desenhar. [say]: o nome do que se está a segurar. */
    bool tick(app::Session& S, int64_t t, float dt, std::string* say) {
        bool redraw = reel_.tick(S, t);
        if (dark_.on()) redraw = dark_.tick(S, reel_, t, say) || redraw;
        if (desk_.on()) redraw = desk_.tick(S, reel_, t, say) || redraw;
        for (auto h = hearing_.begin(); h != hearing_.end();) if (h->second.wait_for(std::chrono::seconds(0)) == std::future_status::ready) { heard_[h->first] = h->second.get(); h = hearing_.erase(h); redraw = true; } else ++h;
        if (asked_) {
            const film::Piece* p = reel_.piece(asked_);
            bool all = true, any = false;
            if (p && p->beats) for (const auto& c : songs(S, *p)) for (const pdoc::Clip& k : c.clips) { listen(S, k.blob); const auto v = heard_.find(k.blob); all = all && v != heard_.end(); any = any || (v != heard_.end() && !v->second.empty()); }
            if (all) { if (p && p->beats && !any) note_ = tr("Não se ouve um ritmo certo nesta música"); asked_ = 0; }
        }
        if (until_ && (!reel_.playing() || reel_.needle() >= until_)) {  // já se viu a passagem
            if (reel_.playing()) { reel_.play(S, false, t); reel_.seek(back_); redraw = true; }
            until_ = 0;
        }
        clip::booth().rolling = reel_.playing() || S.sound().calm(t) > 0;
        if (reel_.playing())  // os vídeos que entram daqui a menos de um segundo já se vão abrindo
            for (const film::Lane& l : reel_.film().lanes) for (const film::Piece& p : l.pieces)
                if (p.kind == film::Video && !l.hidden && p.start > reel_.needle() && p.start - reel_.needle() < film::kRate) clip::booth().ready(p.id, p.source, film::microseconds(p.from));
        if (const uint64_t n = clip::stills().news(); n != stills_) { stills_ = n; redraw = true; }
        if (const uint64_t n = scenery::cabinet().news(); n != solid_) { solid_ = n; redraw = true; }
        if (!note_.empty()) { *say = std::exchange(note_, {}); redraw = true; }
        if (mode_ == Mode::Take) { sample(S, t); return true; }
        if (open_ == Open::Depth && !shows(S, Act::Depth) && !reel_.playing()) { open_ = Open::None; redraw = true; }
        if (open_ == Open::Joint ? !joined() : dyeing() && !shows(S, open_ == Open::Adjust ? Act::Filter : toolOf(open_)) && !reel_.playing()) { open_ = Open::None; redraw = true; }
        if (const int64_t n = t / 125; showing() && n != beat_ && !reel_.playing()) { beat_ = n; redraw = true; }  // as miniaturas mexem-se
        if (live_ && !reel_.picked()) { live_ = false; open_ = Open::None; redraw = true; }  // desfez-se até ele não existir
        if (const gesture::Result g = rec_.tick(t); g.action != gesture::None && fingers_.size() > 1) { (g.action == gesture::Undo ? reel_.undo(S) : reel_.redo(S)); redraw = true; }
        if (std::fabs(fling_) > 0.f && fingers_.empty()) {
            const int64_t was = reel_.needle();
            reel_.seek(was - static_cast<int64_t>(static_cast<double>(fling_ * dt) / perSample()));
            S.sound().chase(was, reel_.needle(), t);
            fling_ *= std::exp(-dt / 180.f);
            if (std::fabs(fling_) < dp(0.02f) || reel_.needle() == was) fling_ = 0.f;
            redraw = true;
        }
        if (fingers_.size() == 1 && mode_ == Mode::Idle && !roamed_ && !told_ && t - t0_ >= kHoldMs) {
            const int a = static_cast<int>(act_);
            if (act_ == Act::Stage && tinting() > 0 && tinting() < 4 && !reel_.playing()) { told_ = bare_ = true; redraw = true; }  // enquanto se segura vê-se como era
            else if (photo_ && act_ == Act::Piece) { told_ = true; pluck(S); redraw = true; }
            else if (!live_ && (act_ == Act::Piece || act_ == Act::Left || act_ == Act::Right)) { told_ = true; lift(S); redraw = true; }
            else if (act_ == Act::Face) { told_ = true; *say = tr(actId_ < text::Faces::kCount ? text::Faces::kNames[actId_] : actId_ == text::Faces::kCount ? "Contorno" : "Letra a letra"); redraw = true; }
            else if (a >= 0 && a < kKeys) { told_ = true; *say = nameOf(act_); redraw = true; }
        }
        if ((mode_ == Mode::Carry || mode_ == Mode::Trim) && !fingers_.empty()) {  // junto à beira a fita anda
            const float x = fingers_.begin()->second.x, edge = dp(36), l = edge - x, r = x - (w_ - edge), push = l > 0 ? -l : r > 0 ? r : 0.f;
            if (push != 0.f) {
                const int64_t was = reel_.needle(), by = static_cast<int64_t>(static_cast<double>(std::max(-1.5f, std::min(1.5f, push / edge)) * dp(0.4f) * dt) / perSample());
                if (mode_ == Mode::Trim) from_ += by; else reel_.seek(was + by);
                if (mode_ == Mode::Trim || reel_.needle() != was) { follow(S); redraw = true; }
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
        if (dark_.on()) {
            dark_.draw(g, S, reel_, card);
            for (const Act a : {Act::Back, Act::Undo, Act::Redo}) key(g, S, a);
            return;
        }
        if (desk_.on()) {
            desk_.draw(g, S, reel_, card);
            for (const Act a : kBeside) key(g, S, a);
            return;
        }
        frame(g, S);
        card(g, p, dp(theme::kPanel));
        if (photo_ && !below()) { g.clip(p.inset(dp(3))); pile(g, S, face); g.unclip(); }
        else if (below()) sign(g, Sign::Check, readyBox(), dp(18), theme::kInk);
        else {
            ruler(g, p);
            g.clip(tape());
            lanes(g, S, face);
            g.unclip();
            needle(g, p);
        }
        for (int i = 0; i < kKeys; ++i) key(g, S, static_cast<Act>(i));
        if (edits_) tools(g, S);
        if (edits_ && reel_.length() < 1 && open_ == Open::None) empty(g);
        if (!photo_) time(g);
        if (sliding()) slider(g, card);
        if (open_ == Open::Depth) sheets(g, S);
        if (dyeing()) dyes(g, S, face);
        if (open_ == Open::Look) looks(g, S);
        if (open_ == Open::Format) ratios(g);
        if (open_ == Open::Ground) shades(g);
        if (open_ == Open::Words) words_.draw(g, font_, fieldBox(), d_, tr("Escreve o texto"));
        if (open_ == Open::Ease) rhythm(g, card);
        if (open_ == Open::Menu || open_ == Open::List) menu(g, S, card, face);
    }
    bool menuOpen() const { return open_ != Open::None; }

private:
    enum class Mode : int { Idle, Scroll, Zoom, Trim, Carry, Shape, Slide, Roll, Strip, Key, Take, Run, Fit, Curve, Near, Pile, Order };
    enum class Open : int { None, Menu, List, Fade, Volume, Ease, Soft, Words, Look, Joint, Depth, Format, Ground, Filter, Adjust, Effects, Lively, Crop, Mask, Curves, Blend, Rise, Sink, Dress, Fold, Speed };
    struct Finger { float x, y, x0, y0; float lx = 0.f, ly = 0.f; };  // agora, onde pousou e onde estava antes deste passo
    struct Zone { Box box; Act act; int64_t id = 0; };
    static constexpr float kRow = 33.f, kLine = 30.f, kRuler = 20.f, kKey = 36.f, kGap = 4.f, kSide = 168.f, kGrip = 16.f, kMenuW = 200.f, kMenuRow = 40.f, kFxTall = 160.f, kShowTall = 134.f;
    static constexpr int64_t kHoldMs = 350;

    float dp(float v) const { return v * d_; }
    gesture::Config config() const { gesture::Config c; c.slop = dp(8); return c; }
    double perSample() const { return static_cast<double>(pps_ * d_) / static_cast<double>(film::kRate); }
    int64_t timeAt(float x) const { return reel_.needle() + static_cast<int64_t>(std::llround(static_cast<double>(x - w_ * 0.5f) / perSample())); }
    bool wide() const { return w_ > h_; }
    /** Mexe-se na câmara, e não num pedaço? */
    bool onCamera() const { return reel_.chosen == film::kCamera; }
    /** A câmara tem uma linha só dela, por cima das faixas, enquanto se mexe nela e depois de ter movimento. */
    int lensRow() const { return onCamera() || !reel_.film().camera.move.empty() ? 1 : 0; }
    int rows() const { return static_cast<int>(reel_.film().lanes.size()) + lensRow(); }
    int rowsShown() const { return std::max(1, std::min(rows(), wide() ? 4 : 8)); }
    // no editor de vídeo as ferramentas têm o nome por baixo: à direita, com o ecrã deitado; em baixo de tudo, numa fila, com ele ao alto
    static constexpr float kCell = 46.f;
    float side() const { return dp(edits_ ? 192.f : kSide); }
    float foot() const { return edits_ && !wide() ? dp(kCell + 6) : 0.f; }
    Box cellBox(int n, int all) const {
        if (wide()) { const float w = (side() - dp(12)) / 4.f; return Box{w_ - side() + dp(6) + static_cast<float>(n % 4) * w, top_ + dp(6) + static_cast<float>(n / 4) * dp(kCell), w, dp(kCell)}; }
        const float w = std::min(dp(72), (w_ - dp(8)) / static_cast<float>(std::max(1, all))), x = (w_ - w * static_cast<float>(all)) * 0.5f;
        return Box{x + static_cast<float>(n) * w, h_ - bottom_ - dp(2 + kCell), w, dp(kCell)};
    }
    /** As ferramentas do editor quando não há nada escolhido. */
    struct Gadget { Act act; const char* name; };
    /** O que fica à vista ao lado da mesa de som. */
    static constexpr Act kBeside[] = {Act::Back, Act::Undo, Act::Redo, Act::Play};
    static constexpr Gadget kTools[] = {{Act::Words, "Texto"}, {Act::Sound, "Música"}, {Act::Mic, "Gravar voz"}, {Act::Foley, "Sons"}, {Act::Over, "Sobrepor"}, {Act::Format, "Formato"}, {Act::Ground, "Fundo"}, {Act::Coat, "Camada de ajuste"}, {Act::Shape, "Formas"}, {Act::New, "Desenho"}, {Act::World, "Cenário 3D"}, {Act::Camera, "Câmara"}, {Act::List, "Desenhos"}};
    /** As ferramentas que têm a ver umas com as outras: um botão só, que abre a fila delas. */
    struct Family { Act act; const char* name; std::vector<Act> has; };
    static const std::vector<Family>& families() {
        static const std::vector<Family> all = {
            {Act::Sounds, "Som", {Act::Vocal, Act::Volume, Act::Rise, Act::Sink, Act::Beats, Act::Voice}},
            {Act::Tints, "Cor", {Act::Filter, Act::Adjust, Act::Curves, Act::Blend, Act::Fade}},
            {Act::Motions, "Movimento", {Act::Walk, Act::Enliven, Act::Move, Act::Depth, Act::Flip, Act::Fold, Act::Reset}},
            {Act::Others, "Mais", {Act::Crop, Act::Mask, Act::Freeze, Act::Twice, Act::Lift, Act::Many, Act::Group}},
            {Act::Canvas, "Tela", {Act::Shape, Act::Format, Act::Ground, Act::Coat}},
            {Act::Kinds, "Animação", {Act::New, Act::World, Act::Camera, Act::List}},
            {Act::Audio, "Áudio", {Act::Sound, Act::Mic, Act::Foley}},
            {Act::Outline, "Forma", {Act::Crop, Act::Mask, Act::Flip, Act::Fold, Act::Loose, Act::Reset}},
            {Act::Stack, "Camada", {Act::Eye, Act::Up, Act::Down, Act::Twice, Act::Trash}}};
        return all;
    }
    static const Family* family(Act a) { for (const Family& f : families()) if (f.act == a) return &f; return nullptr; }
    /** Há esta ferramenta agora, esteja à vista ou dentro da família dela? */
    bool offers(const app::Session& S, Act a) const {
        if (static_cast<int>(a) < kKeys) return shows(S, a);
        if (a >= Act::Retouch) {
            const film::Piece* p = reel_.picked();
            if (!photo_ || open_ == Open::Words) return false;
            const bool several = film::layers::list(reel_.film()).size() > 1;
            switch (a) {
                case Act::Retouch: return p && (p->kind == film::Animation || p->kind == film::Picture) && !film::layers::hidden(reel_.film(), p->id);
                case Act::Slice: return !p || beneathAll();
                case Act::Loose: return p && beneathAll();
                default: return p && several;
            }
        }
        return tooling() && (a != Act::List || !S.document().parked.empty());  // os desenhos guardados só aparecem se os houver
    }
    std::vector<Act> kin(const app::Session& S, Act a) const { std::vector<Act> v; if (const Family* f = family(a)) for (const Act q : f->has) if (offers(S, q) && !(photo_ && a == Act::Tints && (q == Act::Filter || q == Act::Adjust))) v.push_back(q); return v; }
    /** As ferramentas de uma família. Com o ecrã ao alto não cabem mais de oito na fila: aí o Desenhar é o primeiro do "Mais". */
    std::vector<Act> within(const app::Session& S, Act a) const {
        std::vector<Act> v = kin(S, a);
        if (a == Act::Others && crowded(S) && shows(S, Act::Draw)) v.insert(v.begin(), Act::Draw);
        return v;
    }
    static constexpr size_t kInRow = 8;
    bool crowded(const app::Session& S) const { return !wide() && reel_.chosen && forPiece(S).size() > kInRow; }
    /** O que se pode fazer ao pedaço escolhido: cada família num botão só. */
    std::vector<Act> forPiece(const app::Session& S) const {
        std::vector<Act> v;
        static const std::vector<Act> film{Act::Cut, Act::Speed, Act::Write, Act::Style, Act::Draw, Act::Sounds, Act::Tints, Act::Effects, Act::Motions, Act::Others, Act::Trash}, photo{Act::Retouch, Act::Slice, Act::Write, Act::Style, Act::Filter, Act::Adjust, Act::Tints, Act::Effects, Act::Outline, Act::Stack};
        for (const Act q : photo_ ? photo : film) {
            if (!family(q)) { if (offers(S, q)) v.push_back(q); continue; }
            const std::vector<Act> in = kin(S, q);
            if (in.size() == 1) v.push_back(in[0]); else if (!in.empty()) v.push_back(q);  // uma família de um só não precisa de se abrir
        }
        return v;
    }
    /** A família aberta; escolher outra coisa fecha-a. */
    Act opened() const { return family_ != Act::None && familyOf_ == reel_.chosen && !live_ && !choosing() && !reel_.several() ? family_ : Act::None; }
    /** A fila de ferramentas que se vê no editor. */
    std::vector<Act> row(const app::Session& S) const {
        if (!edits_) return {};
        std::vector<Act> v;
        if (const std::vector<Act> in = within(S, opened()); in.size() > 1) { v = {Act::Shut}; v.insert(v.end(), in.begin(), in.end()); return v; }
        if (tooling() && photo_) v = {Act::Slice, Act::Words, Act::Shape, Act::Coat, Act::Format, Act::Ground};
        else if (tooling()) v = {Act::Words, Act::Audio, Act::Over, Act::Canvas, Act::Kinds};
        else if (live_ || choosing() || reel_.several()) {
            for (const Act q : {Act::Walk, Act::Prev, Act::Mark, Act::Next, Act::Record, Act::Carry, Act::Grow, Act::Turn, Act::Fade, Act::Ease, Act::Clear, Act::Many, Act::Group, Act::Twice, Act::Trash, Act::Done}) if (shows(S, q)) v.push_back(q);
        } else {
            v = forPiece(S);
            if (crowded(S)) v.erase(std::remove(v.begin(), v.end(), Act::Draw), v.end());
        }
        return v;
    }
    bool tooling() const { return edits_ && !reel_.chosen && open_ != Open::Words && !(reel_.playing() && mode_ != Mode::Take); }
    Box panel() const {
        if (dark_.on()) return dark_.panel();
        if (desk_.on()) return desk_.panel();
        const float tall = std::max(open_ == Open::Effects || open_ == Open::Curves ? dp(kFxTall) : showing() || open_ == Open::Dress ? dp(kShowTall) : 0.f, photo_ ? dp(kPile + 8) : dp(kRuler + 4) + static_cast<float>(rowsShown()) * dp(kRow) + dp(2)) , low = !edits_ ? 0.f : dyeing() ? dp(132) : open_ == Open::Format || open_ == Open::Ground ? dp(92) : 0.f;
        return Box{dp(4), h_ - bottom_ - dp(4) - foot() - std::max(tall, low), w_ - dp(8), std::max(tall, low)};
    }
    /** O espaço do filme: ao meio, com os botões dos dois lados (de lado) ou por baixo (ao alto). */
    Box stage() const {
        if (open_ == Open::Words) {  // entre o campo e o teclado
            const Box f = fieldBox();
            const float edge = wide() ? side() : dp(8), y = f.y + f.h + dp(6);
            return Box{edge, y, std::max(1.f, w_ - 2 * edge), std::max(dp(40), h_ - typing::covered(keyboard_, h_) - dp(6) - y)};
        }
        const float y = top_ + dp(8), down = panel().y - dp(8) - (wide() ? 0.f : dp((edits_ ? 1 : 2) * (kKey + 8)));
        const float edge = wide() ? side() : dp(8);
        return Box{edge, y, std::max(1.f, w_ - 2 * edge), std::max(1.f, down - y)};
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
    float rowY(int row) const { return tape().y + dp(1) + static_cast<float>(row + lensRow()) * dp(kRow) - roll_; }
    float mostRoll() const { return std::max(0.f, static_cast<float>(rows() - rowsShown()) * dp(kRow)); }
    size_t laneAt(const film::Film& f, float y) const {
        const int n = static_cast<int>(f.lanes.size()), row = std::max(0, std::min(n - 1, static_cast<int>(std::floor((y - rowY(0)) / dp(kRow)))));
        for (size_t l = 0; l < f.lanes.size(); ++l) if (rowOf(f, l) == row) return l;
        return 0;
    }
    Box boxFor(const film::Film& f, size_t l, const film::Piece& p) const {
        const float a = xOf(p.start), b = xOf(p.end());
        return Box{a, rowY(rowOf(f, l)), std::max(dp(2), b - a - dp(1)), dp(kLine)};
    }
    Box lensBox() const { const film::Piece& c = reel_.film().camera; return Box{xOf(0), rowY(-1), std::max(dp(2), xOf(c.end()) - xOf(0) - dp(1)), dp(kLine)}; }
    /** Onde está, na fita, aquilo em que se mexe: o pedaço escolhido ou a câmara. */
    bool boxOfPicked(Box* b) const {
        film::Where w;
        const film::Film& f = reel_.film();
        if (onCamera()) *b = lensBox();
        else if (film::find(f, reel_.chosen, &w)) *b = boxFor(f, w.lane, f.lanes[w.lane].pieces[w.at]);
        else return false;
        return true;
    }
    void reveal() {
        film::Where w;
        if (photo_) { const int at = placeOf(reel_.chosen); if (at >= 0) pile_ = std::max(0.f, std::min(mostPile(), std::max(static_cast<float>(at + 1) * dp(kPile) - pileStrip().w, std::min(static_cast<float>(at) * dp(kPile), pile_)))); return; }
        if (onCamera()) { roll_ = 0.f; return; }
        if (!film::find(reel_.film(), reel_.chosen, &w)) return;
        const float y = static_cast<float>(rowOf(reel_.film(), w.lane) + lensRow()) * dp(kRow), room = static_cast<float>(rowsShown() - 1) * dp(kRow);
        roll_ = std::max(0.f, std::min(mostRoll(), std::max(y - room, std::min(y, roll_))));
    }

    // ---------- botões ----------
    bool shows(const app::Session& S, Act a) const {
        if (static_cast<int>(a) < kFirstAction) return true;
        const film::Piece* p = reel_.picked();
        if (!p || (reel_.playing() && mode_ != Mode::Take)) return false;
        if (photo_) switch (a) {  // uma fotografia não tem tempo
            case Act::Write: case Act::Style: case Act::Fade: case Act::Filter: case Act::Adjust: case Act::Effects: case Act::Crop: case Act::Mask: case Act::Flip: case Act::Curves: case Act::Blend: case Act::Fold: case Act::Reset: case Act::Twice: break;
            case Act::Trash: return open_ != Open::Words && film::layers::list(reel_.film()).size() > 1;
            default: return false;
        }
        const bool words = p->kind == film::Text, seen = p->kind == film::Animation || p->kind == film::Picture || p->kind == film::Video || p->kind == film::World || words, solid = p->kind == film::World, coat = p->kind == film::Coat;
        if (open_ == Open::Words) return false;
        if (live_ && a == Act::Fade) return !onCamera();
        if (live_ && armed_) return a == Act::Record || a == Act::Carry || a == Act::Grow || a == Act::Turn || a == Act::Done;  // o que se grava
        if (live_) return a == Act::Prev || a == Act::Mark || a == Act::Next || a == Act::Record || a == Act::Ease || a == Act::Clear || a == Act::Done || (a == Act::Walk && solid);
        if (choosing() || reel_.several()) return a == Act::Many || a == Act::Group || a == Act::Twice || a == Act::Trash;
        switch (a) {
            case Act::Prev: case Act::Mark: case Act::Next: case Act::Record: case Act::Carry: case Act::Grow: case Act::Turn: case Act::Ease: case Act::Clear: case Act::Done: return false;
            case Act::Draw: return seen && !words && !solid;
            case Act::Write: return words && p->look.figure < 0;
            case Act::Style: return words;
            case Act::Group: return false;
            case Act::Many: return many();
            case Act::Voice: return p->kind == film::Video && p->video.voice >= 0;
            case Act::Beats: return edits_ && shows(S, Act::Volume);
            case Act::Vocal: return edits_ && console::Console::blobOf(*p) >= 0;
            case Act::Move: case Act::Lift: return seen;
            case Act::Fade: return seen || coat;
            case Act::Crop: return seen && !words && edits_;
            case Act::Mask: return (seen || coat) && edits_;
            case Act::Flip: case Act::Blend: return seen && edits_;
            case Act::Curves: return ((seen && !words) || coat) && edits_;
            case Act::Freeze: return edits_ && p->still < 0 && (p->kind == film::Video || p->kind == film::Animation);
            case Act::Depth: return seen && !solid;
            case Act::Filter: return (seen && !words) || coat;
            case Act::Adjust: return ((seen && !words) || coat) && edits_;  // no Studio chega-se lá pelos filtros
            case Act::Effects: return seen || coat;
            case Act::Enliven: return seen;
            case Act::Speed: return p->total > 0;
            case Act::Walk: return solid;
            case Act::Fold: return edits_ && (p->kind == film::Animation || p->kind == film::Picture || p->kind == film::Video);
            case Act::Rise: case Act::Sink: return edits_ && shows(S, Act::Volume);
            case Act::Volume: { const pdoc::Animation* an = seen && !solid && p->kind != film::Video ? S.document().animation(p->source) : nullptr; return p->kind == film::Sound || p->video.voice >= 0 || (an && !an->tracks.empty()); }
            case Act::Reset: return seen && (!p->base.still() || p->flip || p->turn != 0.f || p->tilt != 0.f || !p->walk.still());
            default: return true;
        }
    }
    bool can(Act a) const {
        const film::Piece* p = reel_.picked();
        switch (a) {
            case Act::Undo: return dark_.on() ? dark_.canUndo() : reel_.canUndo();
            case Act::Redo: return dark_.on() ? dark_.canRedo() : reel_.canRedo();
            case Act::Play: case Act::Export: return reel_.length() > 0;
            case Act::Prev: return p && film::keyBeside(*p, reel_.needle(), -1, near_) >= 0;
            case Act::Next: return p && film::keyBeside(*p, reel_.needle(), 1, near_) >= 0;
            case Act::Mark: case Act::Record: return inside();
            case Act::Ease: return easeNow() >= 0;
            case Act::Clear: return p && !p->move.empty();
            case Act::Fade: return !live_ || inside();
            case Act::Cut: return reel_.canCut();
            case Act::Freeze: return p && film::holds(*p, reel_.needle());
            case Act::Group: return reel_.several();
            default: return true;
        }
    }
    Box keyBox(const app::Session& S, Act a) const {
        const float k = dp(kKey), step = k + dp(kGap), base = panel().y - dp(8) - k;
        const int i = static_cast<int>(a);
        if ((dark_.on() && a != Act::Back && a != Act::Undo && a != Act::Redo) || (photo_ && a == Act::Play)) return {};
        if (desk_.on() && std::find(std::begin(kBeside), std::end(kBeside), a) == std::end(kBeside)) return {};
        if (wide()) {
            if (a <= Act::Export) return Box{dp(8) + static_cast<float>(i) * step, top_ + dp(8), k, k};
            if (a == Act::Play) return Box{dp(8), base, k, k};
            if (a == Act::Add) return Box{w_ - dp(8) - k, base, k, k};
        } else {
            if (a <= Act::Play) return Box{dp(8) + static_cast<float>(i) * step, base, k, k};
            if (a == Act::Add) return Box{w_ - dp(8) - k, base, k, k};
        }
        if (!shows(S, a)) return {};
        if (edits_) {
            const std::vector<Act> v = row(S);
            const auto at = std::find(v.begin(), v.end(), a);
            return at == v.end() ? Box{} : cellBox(static_cast<int>(at - v.begin()), static_cast<int>(v.size()));
        }
        int n = 0, all = 0;
        for (int q = kFirstAction; q < kKeys; ++q) if (shows(S, static_cast<Act>(q))) { if (q < i) ++n; ++all; }
        if (wide()) return Box{w_ - dp(kSide) + dp(8) + static_cast<float>(n % 4) * step, top_ + dp(8) + static_cast<float>(n / 4) * step, k, k};
        const float room = std::min(step, (w_ - dp(16) + dp(kGap)) / static_cast<float>(all));
        return Box{(w_ - room * static_cast<float>(all) + dp(kGap)) * 0.5f + static_cast<float>(n) * room, base - dp(kKey + 8), room - dp(kGap), k};
    }
    /** Há mais do que um pedaço no filme? */
    bool many() const { size_t n = 0; for (const film::Lane& l : reel_.film().lanes) n += l.pieces.size(); return n > 1; }
    bool choosing() const { return choosing_ && reel_.chosen; }
    static const char* nameOf(Act a) {
        static constexpr const char* kNames[kKeys] = {"Voltar ao Desenho", "Desfazer", "Refazer", "Exportar", "Reproduzir", "Juntar ao filme", "Desenhar", "Escrever", "Aspeto do texto", "Movimento", "Cortar na agulha", "Duplicar", "Mudar entre a faixa principal e a de cima", "Escolher vários", "Agrupar", "Keyframe anterior", "Marcar ou tirar o keyframe", "Keyframe seguinte", "Gravar o gesto", "Gravar o lugar", "Gravar o tamanho", "Gravar a rotação", "Ritmo", "Transparência", "Filtros e ajustes", "Ajustes de cor", "Efeitos", "Animações", "Recortar", "Máscara", "Espelhar", "Curvas de cor", "Misturar com o que está por baixo", "Congelar a imagem", "Dobrar a imagem", "Andar no cenário", "O som entra a pouco e pouco", "O som sai a pouco e pouco", "Distância à câmara", "Volume", "Velocidade", "Separar o som", "Marcar as batidas", "Tratar a voz", "Repor o lugar", "Tirar os keyframes todos", "Apagar", "Pronto"};
        static_assert(kNames[kKeys - 1] != nullptr, "falta um nome");
        return tr(kNames[static_cast<int>(a)]);
    }
    /** O mesmo numa palavra, para caber por baixo do botão. */
    static const char* briefOf(Act a) {
        switch (a) {
            case Act::Cut: return tr("Dividir");
            case Act::Speed: return tr("Velocidade");
            case Act::Volume: return tr("Volume");
            case Act::Write: return tr("Escrever");
            case Act::Style: return tr("Aspeto");
            case Act::Draw: return tr("Desenhar");
            case Act::Move: return tr("Keyframes");
            case Act::Twice: return tr("Duplicar");
            case Act::Fade: return tr("Opacidade");
            case Act::Lift: return tr("Faixa");
            case Act::Voice: return tr("Separar som");
            case Act::Beats: return tr("Batidas");
            case Act::Vocal: return tr("Editar voz");
            case Act::Filter: return tr("Filtros");
            case Act::Adjust: return tr("Ajustes");
            case Act::Effects: return tr("Efeitos");
            case Act::Enliven: return tr("Animações");
            case Act::Crop: return tr("Recortar");
            case Act::Mask: return tr("Máscara");
            case Act::Flip: return tr("Espelhar");
            case Act::Curves: return tr("Curvas");
            case Act::Blend: return tr("Misturar");
            case Act::Freeze: return tr("Congelar");
            case Act::Walk: return tr("Andar");
            case Act::Fold: return tr("Dobrar");
            case Act::Rise: return tr("Som a entrar");
            case Act::Sink: return tr("Som a sair");
            case Act::Depth: return tr("Distância");
            case Act::Many: return tr("Vários");
            case Act::Group: return tr("Agrupar");
            case Act::Reset: return tr("Repor");
            case Act::Prev: return tr("Anterior");
            case Act::Mark: return tr("Marcar");
            case Act::Next: return tr("Seguinte");
            case Act::Record: return tr("Gravar");
            case Act::Carry: return tr("Lugar");
            case Act::Grow: return tr("Tamanho");
            case Act::Turn: return tr("Rotação");
            case Act::Ease: return tr("Ritmo");
            case Act::Clear: return tr("Limpar");
            case Act::Trash: return tr("Apagar");
            case Act::Done: return tr("Pronto");
            default: return "";
        }
    }
    // formato e fundo, no lugar da fita
    Box ratioBox(int i) const {
        const float each = std::min(dp(64), (w_ - dp(12)) / film::kRatioCount), x = std::round((w_ - each * film::kRatioCount) * 0.5f);
        return Box{x + static_cast<float>(i) * each, panel().y + dp(28), each, dp(58)};
    }
    static constexpr int kShades = 12;
    static uint32_t shadeAt(int i) {
        static constexpr uint32_t kAll[kShades] = {0x000000u, 0xFFFFFFu, 0x2B2F36u, 0x8A8F98u, 0xE5383Bu, 0xFF8A1Eu, 0xFFD23Fu, 0x3DBE5Au, 0x22B8CFu, 0x2F6FEBu, 0x8B5CF6u, 0xF062A6u};
        return kAll[std::max(0, std::min(kShades - 1, i))];
    }
    Box shadeBox(int i) const {
        const float each = std::min(dp(44), (w_ - dp(12)) / kShades), x = std::round((w_ - each * kShades) * 0.5f);
        return Box{x + static_cast<float>(i) * each, panel().y + dp(34), each, dp(44)};
    }
    /** O que se pode juntar, por ordem. */
    const std::vector<Act>& adding() const {
        static const std::vector<Act> film{Act::New, Act::List, Act::Words, Act::Picture, Act::World, Act::Sound, Act::Camera}, photo{Act::Picture, Act::Words, Act::Shape, Act::Coat};
        return photo_ ? photo : film;
    }
    int menuRows(const app::Session& S) const { return open_ == Open::Menu ? static_cast<int>(adding().size()) : static_cast<int>(S.document().parked.size()) + 1; }
    Box menuBox(const app::Session& S) const {
        const float tall = std::min(static_cast<float>(menuRows(S)) * dp(kMenuRow) + dp(8), h_ - top_ - bottom_ - dp(48));
        return Box{std::round((w_ - dp(kMenuW)) * 0.5f), std::round(top_ + (h_ - top_ - bottom_ - tall) * 0.5f), dp(kMenuW), tall};
    }
    /** A distância está aberta e há um cenário 3D onde pôr o desenho? */
    bool solid() const {
        if (open_ != Open::Depth) return false;
        for (const film::Lane& l : reel_.film().lanes) for (const film::Piece& p : l.pieces) if (p.kind == film::World) return true;
        return false;
    }
    Box seatBox() const { const Box s = sliderBox(); return Box{s.x + s.w + dp(8), s.y, dp(40), dp(40)}; }
    Box sliderBox() const { if (dyeing()) { const Box p = panel(); const float w = std::min(dp(360), p.w - dp(68)); return Box{std::round(p.x + dp(4) + (p.w - dp(60) - w) * 0.5f), p.y + dyeTop() + (shelved() ? dp(94) : dyeTall() - dp(42)), w, dp(shelved() ? 36 : 40)}; } if (open_ == Open::Depth) { const Box p = panel(); const float w = std::min(dp(340), p.w - dp(solid() ? 112 : 16)); return Box{std::round((w_ - w) * 0.5f), p.y + (single_ ? std::round((p.h - dp(40)) * 0.5f) : dp(26 + 34 + 8)), w, dp(40)}; } const float w = std::min(dp(280), w_ - dp(32)); return Box{std::round((w_ - w) * 0.5f), panel().y - dp(8 + 40) - (wide() ? 0.f : dp((edits_ ? 1 : 2) * (kKey + 8))), w, dp(40)}; }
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
                z.push_back(open_ == Open::Menu ? Zone{r, adding()[static_cast<size_t>(i)]} : Zone{r, Act::Row, i});
            }
            z.push_back({m, Act::Card});
        }
        if ((open_ == Open::Effects && effect()) || looping() || (open_ == Open::Dress && tab_ == 1 && !figured())) z.push_back({dialBox(), Act::Dial});
        if (sliding()) z.push_back({sliderBox(), Act::Slider});
        if (solid()) z.push_back({seatBox(), Act::Seat});
        if (open_ == Open::Depth) { const Box p = panel(); const size_t n = sheetList(S).size(); if (n > 1) for (size_t i = 0; i < n; ++i) if (const Box b = sheetBox(static_cast<int>(i), static_cast<int>(n)); b.x < p.x + p.w && b.x + b.w > p.x) z.push_back({b, Act::Sheet, static_cast<int64_t>(i)}); }
        if (dyeing()) {
            for (int i = 0; i < picks(); ++i) if (const Box b = pickBox(i), in = pickStrip(); b.x < in.x + in.w && b.x + b.w > in.x) { const float l = std::max(b.x, in.x), e = std::min(b.x + b.w, in.x + in.w); z.push_back({Box{l, b.y, e - l, b.h}, Act::Pick, i}); }
            if (shelved()) {
                const Box in = tabStrip();
                for (int i = 0; i < tabCount(); ++i) if (const Box b = tabBox(i); b.x < in.x + in.w && b.x + b.w > in.x) { const float l = std::max(b.x, in.x), e = std::min(b.x + b.w, in.x + in.w); z.push_back({Box{l, b.y, e - l, b.h}, Act::Tab, i}); }
                if (open_ == Open::Effects && effect()) z.push_back({stampBox(), Act::Stamp});
                if (open_ == Open::Effects) z.push_back({runBox(), Act::Run});
            }
            if (open_ == Open::Fold) { z.push_back({stampBox(), Act::Stamp}); z.push_back({runBox(), Act::Run}); }
            if (open_ == Open::Curves) { for (int i = 0; i < grade::kChannels; ++i) z.push_back({channelBox(i), Act::Channel, i}); z.push_back({graphBox().inset(-dp(8)), Act::Graph}); }
            z.push_back({sideBox(0), Act::Swap});
            if (open_ != Open::Blend && open_ != Open::Fold && open_ != Open::Speed) z.push_back({sideBox(1), Act::All});
        }
        if (open_ == Open::Look) {
            const std::vector<int> f = faceList();
            for (size_t i = 0; i < f.size(); ++i) z.push_back({lookBox(static_cast<int>(i), static_cast<int>(f.size()), 0), Act::Face, f[i]});
            for (int i = 0; i < kInks; ++i) z.push_back({lookBox(i, kInks, 1), Act::Ink, i});
        }
        if (open_ == Open::Format) for (int i = 0; i < film::kRatioCount; ++i) z.push_back({ratioBox(i), Act::Ratio, i});
        if (open_ == Open::Ground) for (int i = 0; i < kShades; ++i) z.push_back({shadeBox(i), Act::Shade, i});
        if (below()) { z.push_back({readyBox(), Act::Done}); z.push_back({panel(), Act::Card}); }
        if (open_ == Open::Words) z.push_back({fieldBox(), Act::Field});
        if (open_ == Open::Ease) for (int i = 0; i < motion::kEases; ++i) z.push_back({rhythmBox(i), Act::Rhythm, i});
        for (int i = 0; i < kKeys; ++i) if (const Box b = keyBox(S, static_cast<Act>(i)); b.w > 0) z.push_back({b, static_cast<Act>(i)});
        if (const std::vector<Act> v = row(S); !v.empty()) for (size_t i = 0; i < v.size(); ++i) if (static_cast<int>(v[i]) >= kKeys) z.push_back({cellBox(static_cast<int>(i), static_cast<int>(v.size())), v[i]});
        if (photo_) {
            const Box in = pileStrip();
            const auto all = film::layers::list(reel_.film());
            for (size_t i = 0; i < all.size(); ++i) {
                const Box b = pileBox(static_cast<int>(i));
                const float l = std::max(b.x, in.x), e = std::min(b.x + b.w, in.x + in.w);
                if (e > l) z.push_back({Box{l, b.y, e - l, b.h}, Act::Piece, reel_.film().lanes[all[i]].pieces.front().id});
            }
            z.push_back({panel(), Act::Tape});
            z.push_back({stage(), Act::Stage});
            return z;
        }
        const Box t = tape();
        const film::Film& f = reel_.film();
        film::Where w;
        if (Box b; live_ && boxOfPicked(&b)) {  // os keyframes do pedaço; o mais perto do dedo é o que conta (press)
            const film::Piece& p = *reel_.picked();
            for (size_t i = 0; i < p.move.keys.size(); ++i) if (const int64_t at = film::timeOf(p, p.move.keys[i].at); shownKey(p, at)) if (const float y = std::max(b.y, t.y), d = std::min(b.y + b.h, t.y + t.h) - y; d > 0) z.push_back({Box{xOf(at) - dp(14), y, dp(28), d}, Act::Key, static_cast<int64_t>(i)});
        }
        if (!live_ && !reel_.playing() && !choosing() && !reel_.several() && film::find(f, reel_.chosen, &w)) {  // as pegas ficam de fora do pedaço, para se apanharem mesmo num curto
            const Box b = boxFor(f, w.lane, f.lanes[w.lane].pieces[w.at]);
            const float in = std::min(dp(8), b.w * 0.25f), out = dp(kGrip + 12);
            const float y = std::max(b.y - dp(1.5f), t.y), d = std::min(b.y + dp(kRow), t.y + t.h) - y;
            if (d > 0) { z.push_back({Box{b.x - out, y, out + in, d}, Act::Left}); z.push_back({Box{b.x + b.w - in, y, out + in, d}, Act::Right}); }
        }
        if (lensRow()) { const Box b = lensBox(); const float y = std::max(b.y, t.y), d = std::min(b.y + b.h, t.y + t.h) - y; if (d > 0) z.push_back({Box{b.x, y, b.w, d}, Act::Piece, film::kCamera}); }
        if (!reel_.chosen && !reel_.playing()) for (size_t l = 0; l < f.lanes.size(); ++l) for (size_t i = 1; i < f.lanes[l].pieces.size(); ++i) if (const Box b = jointBox(f, l, i, dp(24)); b.w > 0) z.push_back({b, Act::Joint, f.lanes[l].pieces[i].id});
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
    void release() { fingers_.clear(); mode_ = Mode::Idle; act_ = Act::None; actId_ = 0; roamed_ = told_ = many_ = bare_ = false; hint_ = {}; }
    void press(app::Session& S, float x, float y, int64_t t) {
        act_ = Act::None; actId_ = 0;
        for (const Zone& z : zones(S)) if (z.box.has(x, y)) { act_ = z.act; actId_ = z.id; break; }
        if (open_ == Open::Words) {
            if (act_ != Act::Field) endWriting(S);
            else if (!words_.text.empty() && typing::Field::clearBox(fieldBox(), d_).has(x, y)) { words_.clear(); typed(); }
            else ++words_.serial;
            act_ = Act::Card;
        }
        mode_ = Mode::Idle;
        roamed_ = told_ = many_ = false;
        t0_ = lastT_ = t; lastX_ = x; speed_ = 0.f;
        const bool menu = open_ == Open::Menu || open_ == Open::List;
        if (menu && act_ != Act::Card && act_ != Act::Row && (act_ < Act::New || act_ > Act::Camera) && !(photo_ && (act_ == Act::Shape || act_ == Act::Coat))) { open_ = Open::None; act_ = Act::Card; return; }  // tocar fora fecha, sem mexer em nada
        if (act_ == Act::Key) {
            float gap = 1e9f;
            for (const Zone& z : zones(S)) if (z.act == Act::Key && z.box.has(x, y)) if (const float d = std::fabs(z.box.x + z.box.w * 0.5f - x); d < gap) { gap = d; actId_ = z.id; }
        }
        middle_[0] = static_cast<float>(screen(S).fw) * 0.5f; middle_[1] = static_cast<float>(screen(S).fh) * 0.5f;
        near_ = film::kRate / (2 * film::smooth(S.fps()));
        if (open_ == Open::Soft && act_ != Act::Slider && act_ != Act::Play) open_ = Open::None;  // já se passou a outra coisa
        if ((open_ == Open::Fade || open_ == Open::Volume || open_ == Open::Ease || rising()) && act_ != Act::Slider && act_ != Act::Rhythm) {
            const bool same = act_ == (open_ == Open::Fade ? Act::Fade : open_ == Open::Ease ? Act::Ease : rising() ? toolOf(open_) : Act::Volume);
            open_ = Open::None;
            if (same) act_ = Act::Card;
        }
        if (open_ == Open::Depth && act_ != Act::Sheet && act_ != Act::Seat && act_ != Act::Slider && act_ != Act::Card && act_ != Act::Play && act_ != Act::Stage) { open_ = Open::None; if (act_ == Act::Depth || act_ == Act::Done) act_ = Act::Card; }
        if (dyeing() && open_ != Open::Joint && act_ != Act::Enliven && act_ != Act::Pick && act_ != Act::Swap && act_ != Act::All && act_ != Act::Slider && act_ != Act::Card && act_ != Act::Play && act_ != Act::Stage && act_ != Act::Undo && act_ != Act::Redo && act_ != Act::Filter && act_ != Act::Adjust && act_ != Act::Effects && act_ != Act::Tab && act_ != Act::Dial && act_ != Act::Stamp && act_ != Act::Run && act_ != Act::Graph && act_ != Act::Channel && act_ != Act::Crop && act_ != Act::Mask && act_ != Act::Curves && act_ != Act::Blend && act_ != Act::Flip && act_ != Act::Style && act_ != Act::Fold && act_ != Act::Speed) { open_ = Open::None; if (act_ == Act::Done) act_ = Act::Card; }
        if (open_ == Open::Look && act_ != Act::Face && act_ != Act::Ink && act_ != Act::Card && act_ != Act::Play && act_ != Act::Stage) { open_ = Open::None; if (act_ == Act::Style) act_ = Act::Card; }
        if ((open_ == Open::Format || open_ == Open::Ground) && act_ != Act::Ratio && act_ != Act::Shade && act_ != Act::Card && act_ != Act::Play && act_ != Act::Undo && act_ != Act::Redo) {
            const Act mine = open_ == Open::Format ? Act::Format : Act::Ground;
            open_ = Open::None;
            if (act_ == mine || act_ == Act::Done || act_ == Act::Stage) act_ = Act::Card;
        }
        if (open_ == Open::Joint && act_ != Act::Pick && act_ != Act::Tab && act_ != Act::Swap && act_ != Act::All && act_ != Act::Undo && act_ != Act::Redo && act_ != Act::Slider && act_ != Act::Card && act_ != Act::Play) { open_ = Open::None; act_ = Act::Card; }
        if (act_ == Act::Slider && !(armed_ && open_ == Open::Fade)) {
            if (open_ == Open::Soft) reel_.play(S, false, t); else if (live_) aim();
            mode_ = Mode::Slide;
            slide(x);
        }
        if (act_ == Act::Tape || act_ == Act::Piece || act_ == Act::Left || act_ == Act::Right || act_ == Act::Key) if (reel_.playing()) { reel_.play(S, false, t); if (act_ != Act::Piece) act_ = Act::Tape; }
        if (act_ == Act::Run) { reel_.play(S, false, t); until_ = 0; mode_ = Mode::Run; run(x); }
        if (act_ == Act::Graph) { mode_ = Mode::Curve; seize(x, y); }
        base_ = reel_.needle();
        rollFrom_ = photo_ && (act_ == Act::Piece || act_ == Act::Tape) ? pile_ : act_ == Act::Tab ? tabs_ : act_ == Act::Row ? list_ : act_ == Act::Sheet || act_ == Act::Pick ? strip_ : roll_;
    }
    /** Outro dedo: na fita estica o tempo; no filme cresce e roda o pedaço (se não era só um toque para desfazer). */
    void second(app::Session& S) {
        many_ = true;
        if (mode_ == Mode::Take) { hold(); return; }
        if (mode_ == Mode::Trim || mode_ == Mode::Carry || mode_ == Mode::Key) { reel_.end(S, false); hint_ = {}; mode_ = Mode::Idle; act_ = Act::Card; return; }
        if (mode_ == Mode::Curve) { reel_.end(S, false); loosen(); mode_ = Mode::Idle; return; }
        if (mode_ == Mode::Shape || mode_ == Mode::Fit) { reel_.end(S, true); mode_ = Mode::Idle; }
        if (mode_ == Mode::Order) { reel_.end(S, false); mode_ = Mode::Idle; return; }
        if (fingers_.size() != 2) { mode_ = Mode::Idle; return; }
        if (photo_ && act_ != Act::Stage) { mode_ = Mode::Idle; return; }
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
        if (fingers_.size() == 2 && act_ == Act::Stage && roams()) {
            if (rec_.pending()) return;
            mode_ = Mode::Near;
            const Finger &a = fingers_.begin()->second, &b = std::next(fingers_.begin())->second;
            dark_.loupe.pull(std::hypot(b.x - a.x, b.y - a.y) / std::max(1.f, std::hypot(b.lx - a.lx, b.ly - a.ly)), (a.lx + b.lx) * 0.5f, (a.ly + b.ly) * 0.5f, (a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
            return;
        }
        if (fingers_.size() == 2 && act_ == Act::Stage) {
            if (mode_ != Mode::Shape && mode_ != Mode::Fit) { if (rec_.pending() || !(armed_ ? take(S, t, false) : grab(S))) return; }
            if (mode_ == Mode::Shape) shape(S); else if (mode_ == Mode::Fit) fit(S);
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
                else if (photo_ && (act_ == Act::Tape || act_ == Act::Piece)) mode_ = Mode::Pile;
                else if (act_ == Act::Stage && roams()) mode_ = Mode::Near;
                else if (act_ == Act::Tape || act_ == Act::Piece) mode_ = std::fabs(dy) > std::fabs(dx) * 1.5f && mostRoll() > 0.f ? Mode::Roll : Mode::Scroll;
                else if (act_ == Act::Row) mode_ = Mode::Roll;
                else if (act_ == Act::Sheet || act_ == Act::Pick || act_ == Act::Tab) mode_ = Mode::Strip;
                else if (act_ == Act::Stage) { if (armed_) take(S, t, false); else grab(S); }
                else if (act_ == Act::Slider) take(S, t, true);  // a gravar: a transparência também
                skip_ = mode_ == Mode::Scroll ? dx : 0.f;
                if (mode_ == Mode::Trim) if (const film::Piece* p = reel_.picked()) { from_ = reel_.needle(); grip_ = f.x0 - xOf(act_ == Act::Left ? p->start : p->end()); }
            }
        }
        switch (mode_) {
            case Mode::Scroll: {
                const int64_t was = reel_.needle();
                reel_.seek(base_ - static_cast<int64_t>(static_cast<double>(dx - skip_) / perSample()));
                if (t > lastT_) { speed_ = speed_ * 0.6f + 0.4f * (f.x - lastX_) / static_cast<float>(t - lastT_); lastT_ = t; lastX_ = f.x; }
                S.sound().chase(was, reel_.needle(), t);
                break;
            }
            case Mode::Roll: {
                const float most = act_ == Act::Row ? std::max(0.f, static_cast<float>(menuRows(S)) * dp(kMenuRow) + dp(8) - menuBox(S).h) : mostRoll();
                (act_ == Act::Row ? list_ : roll_) = std::max(0.f, std::min(most, rollFrom_ - dy));
                break;
            }
            case Mode::Run: run(f.x); break;
            case Mode::Pile: pile_ = std::max(0.f, std::min(mostPile(), rollFrom_ - dx)); break;
            case Mode::Order: sort(); break;
            case Mode::Near: if (!dark_.loupe.still()) dark_.loupe.pull(1.f, f.lx, f.ly, f.x, f.y); break;
            case Mode::Strip:
                if (act_ == Act::Tab) { tabs_ = std::max(0.f, std::min(mostTabs(), rollFrom_ - dx)); break; }
                strip_ = std::max(0.f, std::min(act_ == Act::Pick ? mostPicks() : mostStrip(static_cast<int>(sheetList(S).size())), rollFrom_ - dx)); break;
            case Mode::Shape: shape(S); break;
            case Mode::Fit: fit(S); break;
            case Mode::Curve: bend(f.x, f.y); break;
            case Mode::Slide: slide(f.x); break;
            case Mode::Trim: case Mode::Carry: follow(S); break;
            case Mode::Key: slideKey(S, f.x); break;
            default: break;
        }
    }

    /** Segurou-se num pedaço: vai com o dedo. */
    void lift(app::Session& S) {
        if (act_ == Act::Piece && actId_ == film::kCamera) return;  // a câmara não muda de sítio na fita
        if (act_ == Act::Piece) reel_.chosen = actId_;
        const film::Piece* p = reel_.picked();
        if (!p) return;
        reel_.end(S, true);
        open_ = Open::None;
        mode_ = Mode::Carry;
        roamed_ = true;
        carry_ = timeAt(fingers_.begin()->second.x) - p->start;
        follow(S);
    }
    /** O pedaço que se apara ou se leva, onde o dedo está agora. */
    void follow(const app::Session& S) {
        const Finger& f = fingers_.begin()->second;
        const int64_t near = static_cast<int64_t>(static_cast<double>(dp(8)) / perSample()), id = reel_.chosen;
        const film::Film& was = reel_.before();
        const std::set<int64_t> all = reel_.picks();
        hint_ = {};
        const std::vector<int64_t> marked = beats(S, was, all);
        const auto stick = [&](int64_t t, int64_t needle) { const int64_t s = film::snap(was, t, near, needle, all, marked); if (s != t) hint_ = {true, s}; return s; };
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
        if (all.size() > 1) { reel_.preview([&](film::Film& m) { return film::moveAll(m, all, id, start); }); return; }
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
        if (p->kind == film::Coat && !fitting()) return false;  // não tem imagem para levar
        if (fitting() && !live_) return hold(S, *p);
        if (live_) aim();
        from0_ = *p;
        eye_ = eye();
        for (auto& f : fingers_) { f.second.x0 = f.second.x; f.second.y0 = f.second.y; }
        view_ = view(S);
        went_ = look0_ = here();
        pace_ = 0.f;
        mode_ = Mode::Shape;
        roamed_ = true;
        if (open_ != Open::Look && open_ != Open::Depth && (!dyeing() || open_ == Open::Joint)) open_ = Open::None;
        return true;
    }
    /**
     * O que os dedos fizeram desde que pegaram no pedaço, como transformação do filme, aplicado ao que se via dele nesse instante. A marcar o
     * movimento, fica no keyframe da agulha; senão, vai o pedaço inteiro, com os keyframes que tiver.
     */
    void shape(app::Session& S) {
        if (walks_ && from0_.kind == film::World) { held_ = {}; roam(S); stroll(S); return; }
        if (rounding()) {
            held_ = {};
            motion::Pose p = live_ ? film::poseAt(from0_, eye_) : motion::Pose{};
            around(&p);
            if (live_) mark([&](motion::Motion& q) { motion::put(q, tick_, p); }, middle_[0], middle_[1]);
            else reel_.preview([&](film::Film& m) {
                film::Piece* q = film::pieceOf(m, from0_.id);
                if (q) { q->turn = std::remainder(from0_.turn + p.turn, 6.2831853f); q->tilt = from0_.tilt + p.tilt; }
                return q != nullptr;
            });
            return;
        }
        const float cx = static_cast<float>(screen(S).fw) * 0.5f, cy = static_cast<float>(screen(S).fh) * 0.5f, k = 1.f / view_.scale;
        const motion::Pose was = film::poseAt(from0_, eye_);
        const motion::Motion* m = live_ && reel_.held() ? now() : nullptr;
        const int at = m ? m->find(tick_) : -1;
        float turn = 0.f;
        Xform by = reach(was, at >= 0 ? m->keys[static_cast<size_t>(at)].pose.angle : was.angle, true, 7, &turn);
        const Xform lens = lensOf(from0_, eye_);
        held_ = {};
        float x, y;
        by.after(lens).after(film::placeAt(from0_, eye_, cx, cy)).apply(cx, cy, &x, &y);
        const float near = dp(6) * k;  // agarra-se ao meio do filme
        float tx, ty;
        hub(S, &tx, &ty);
        if (std::fabs(x - tx) < near) { by.ox += tx - x; held_.x = true; }
        if (std::fabs(y - ty) < near) { by.oy += ty - y; held_.y = true; }
        if (live_) {
            mark([&](motion::Motion& q) { motion::Pose p = motion::poseOf(within(by, lens).after(motion::xform(was, q.px, q.py)), q.px, q.py, was.angle + turn, was.alpha); p.turn = was.turn; p.tilt = was.tilt; p.walk = was.walk; motion::put(q, tick_, p); }, cx, cy);
            return;
        }
        const std::set<int64_t> all = reel_.picks();
        reel_.preview([&](film::Film& f) { for (const int64_t id : all) if (film::Piece* q = film::pieceOf(f, id); q && q->kind != film::Sound) film::carry(*q, within(by, lensOf(*q, eye_)), turn, cx, cy); return true; });
    }
    // ---------- recortar e máscaras, com os dedos no filme ----------
    /** Onde está um pedaço no ecrã, agora: da imagem dele para lá, e de volta. */
    struct Sight { bool deep = false; Xform flat, home, view; Bend bend; Box box; bool ok = false;
        void to(float x, float y, float* a, float* b) const { if (!deep) { flat.apply(x, y, a, b); return; } home.apply(x, y, a, b); bend.apply(*a, *b, a, b); view.apply(*a, *b, a, b); }
        void from(float x, float y, float* a, float* b) const { if (!deep) { flat.invert(x, y, a, b); return; } view.plain().after(bend).inverse().apply(x, y, a, b); home.invert(*a, *b, a, b); }
    };
    Sight sightOf(const app::Session& S, const film::Piece& o) const {
        Sight q;
        const float w = static_cast<float>(screen(S).fw), h = static_cast<float>(screen(S).fh);
        q.view = view(S);
        q.deep = o.kind != film::Coat && seat::seenAt(reel_.film(), o, eye(), w, h, &q.bend);
        q.home = film::placeAt(o, eye(), w * 0.5f, h * 0.5f);
        q.flat = o.kind == film::World || o.kind == film::Coat ? q.view : q.view.after(film::lensAt(reel_.film(), o.depth, eye(), w * 0.5f, h * 0.5f)).after(q.home);
        q.box = Box{0, 0, w, h};
        if (o.kind == film::Video && o.video.w > 0 && o.video.h > 0) { const clip::Spot b = clip::spotIn(o.video.w, o.video.h, w, h); q.box = Box{b.x, b.y, b.w, b.h}; }  // um vídeo cabe inteiro no quadro
        q.ok = eye() >= o.start && eye() < o.end();
        return q;
    }
    static Box cropped(const Box& b, const film::Crop& c) { return Box{b.x + b.w * c.l, b.y + b.h * c.t, b.w * (1.f - c.l - c.r), b.h * (1.f - c.t - c.b)}; }
    /** As pegas da máscara: 0 a largura, 1 a altura, 2 rodar. [x], [y] no ecrã. */
    bool gripAt(const Sight& q, const film::Mask& m, int i, float* x, float* y) const {
        if (!m.shape || (i == 0 && !trims::broad(m.shape)) || (i == 1 && !trims::sized(m.shape))) return false;
        const float unit = std::min(q.box.w, q.box.h), c = std::cos(m.angle), s = std::sin(m.angle);
        const float tall = trims::sized(m.shape) ? m.h : 0.f, u = (i == 0 ? m.w : 0.f) * unit, v = (i == 1 ? m.h : i == 2 ? -tall : 0.f) * unit;
        const float cx = q.box.x + q.box.w * 0.5f + m.x * unit, cy = q.box.y + q.box.h * 0.5f + m.y * unit;
        q.to(cx + u * c - v * s, cy + u * s + v * c, x, y);
        if (i < 2) return true;
        float a, b;  // a de rodar fica sempre à mesma distância da forma
        q.to(cx, cy, &a, &b);
        float du = *x - a, dv = *y - b, n = std::hypot(du, dv);
        if (n < 1.f) { float e, f; q.to(cx + s * unit, cy - c * unit, &e, &f); du = e - a; dv = f - b; n = std::max(1.f, std::hypot(du, dv)); *x = a; *y = b; }
        *x += du / n * dp(26); *y += dv / n * dp(26);
        const Box in = stage().inset(dp(12));  // e nunca sai do ecrã
        *x = std::max(in.x, std::min(in.x + in.w, *x)); *y = std::max(in.y, std::min(in.y + in.h, *y));
        return true;
    }
    /** Onde se vê, no ecrã, o ponto [i] da dobra. */
    static void dotAt(const Sight& q, const warp::Net& n, int i, float* x, float* y) {
        const size_t k = static_cast<size_t>(i) * 2;
        const float u = static_cast<float>(i % warp::kSide) / (warp::kSide - 1) + n[k], v = static_cast<float>(i / warp::kSide) / (warp::kSide - 1) + n[k + 1];
        q.to(q.box.x + u * q.box.w, q.box.y + v * q.box.h, x, y);
    }
    /** Pega na forma: numa das pegas dela, ou nela toda. */
    bool hold(const app::Session& S, const film::Piece& p) {
        const Finger down = fingers_.empty() ? Finger{} : fingers_.begin()->second;  // a pega é a de onde o dedo pousou, não a de onde já vai
        for (auto& f : fingers_) { f.second.x0 = f.second.x; f.second.y0 = f.second.y; }
        if (open_ == Open::Mask && !p.mask.shape) return false;
        if (open_ == Open::Fold) {
            net0_ = warp::netAt(p.warp, static_cast<float>(fxTick()));
            when_ = fxTick();
        }
        from0_ = p;
        sight_ = sightOf(S, p);
        grip_at_ = -1;
        if (fingers_.size() == 1) {
            float near = dp(26);
            if (open_ == Open::Crop) {
                const Box b = cropped(sight_.box, p.crop);
                for (const int k : trims::kGrips) {
                    float x, y;
                    sight_.to(k & trims::Left ? b.x : k & trims::Right ? b.x + b.w : b.x + b.w * 0.5f, k & trims::Top ? b.y : k & trims::Bottom ? b.y + b.h : b.y + b.h * 0.5f, &x, &y);
                    if (const float d = std::hypot(down.x0 - x, down.y0 - y); d < near) { near = d; grip_at_ = k; }
                }
            } else if (open_ == Open::Fold) {
                for (int i = 0; i < warp::kDots; ++i) { float x, y; dotAt(sight_, net0_, i, &x, &y); if (const float d = std::hypot(down.x0 - x, down.y0 - y); d < near) { near = d; grip_at_ = i; } }
            } else for (int i = 0; i < 3; ++i) { float x, y; if (gripAt(sight_, p.mask, i, &x, &y)) if (const float d = std::hypot(down.x0 - x, down.y0 - y); d < near) { near = d; grip_at_ = i; } }
        }
        mode_ = Mode::Fit;
        roamed_ = true;
        return true;
    }
    void fit(app::Session& S) {
        (void)S;
        float at[2][4] = {};  // cada dedo na imagem: onde estava e onde está
        int n = 0;
        for (const auto& f : fingers_) if (n < 2) { sight_.from(f.second.x0, f.second.y0, &at[n][0], &at[n][1]); sight_.from(f.second.x, f.second.y, &at[n][2], &at[n][3]); ++n; }
        const Box& b = sight_.box;
        const int64_t id = from0_.id;
        if (open_ == Open::Crop) {
            const float u = (n > 1 ? (at[0][2] + at[1][2] - at[0][0] - at[1][0]) * 0.5f : at[0][2] - at[0][0]) / b.w, v = (n > 1 ? (at[0][3] + at[1][3] - at[0][1] - at[1][1]) * 0.5f : at[0][3] - at[0][1]) / b.h;
            const film::Crop c = trims::pulled(from0_.crop, grip_at_ < 0 ? trims::Whole : grip_at_, u, v, trims::kCuts[cut_].ratio, b.w / b.h);
            reel_.preview([&](film::Film& f) { film::Piece* p = film::pieceOf(f, id); if (p) p->crop = c; return p != nullptr; });
            return;
        }
        if (open_ == Open::Fold) {
            const float u = (at[0][2] - at[0][0]) / b.w, v = (at[0][3] - at[0][1]) / b.h;
            const warp::Net net = warp::pulled(net0_, grip_at_, (at[0][0] - b.x) / b.w, (at[0][1] - b.y) / b.h, u, v);
            const int32_t near = fxNear();
            reel_.preview([&](film::Film& f) { film::Piece* p = film::pieceOf(f, id); if (p) warp::set(p->warp, net, when_, near); return p != nullptr; });
            return;
        }
        film::Mask m = from0_.mask;
        const float unit = std::min(b.w, b.h), cx = b.x + b.w * 0.5f + m.x * unit, cy = b.y + b.h * 0.5f + m.y * unit;
        if (n > 1) {
            const float ax = at[1][0] - at[0][0], ay = at[1][1] - at[0][1], bx = at[1][2] - at[0][2], by = at[1][3] - at[0][3];
            const float k = std::hypot(bx, by) / std::max(1e-3f, std::hypot(ax, ay)), turn = std::atan2(by, bx) - std::atan2(ay, ax);
            m.w *= k; m.h *= k; m.angle += turn;
            m.x += (at[0][2] + at[1][2] - at[0][0] - at[1][0]) * 0.5f / unit; m.y += (at[0][3] + at[1][3] - at[0][1] - at[1][1]) * 0.5f / unit;
        } else if (grip_at_ == 2) {
            m.angle += std::atan2(at[0][3] - cy, at[0][2] - cx) - std::atan2(at[0][1] - cy, at[0][0] - cx);
            const float square = std::round(m.angle / 0.7853982f) * 0.7853982f;
            if (std::fabs(m.angle - square) < 0.05f) m.angle = square;  // agarra-se aos cantos certos
        } else if (grip_at_ >= 0) {
            const float c = std::cos(m.angle), s = std::sin(m.angle), dx = (at[0][2] - at[0][0]) / unit, dy = (at[0][3] - at[0][1]) / unit;
            if (grip_at_ == 0) m.w += dx * c + dy * s; else m.h += dy * c - dx * s;
        } else {
            m.x += (at[0][2] - at[0][0]) / unit; m.y += (at[0][3] - at[0][1]) / unit;
            if (std::fabs(m.x) < 0.02f) m.x = 0.f;
            if (std::fabs(m.y) < 0.02f) m.y = 0.f;
        }
        m = film::tidy(m);
        reel_.preview([&](film::Film& f) { film::Piece* p = film::pieceOf(f, id); if (p) p->mask = m; return p != nullptr; });
    }
    /** O que se vê por cima do filme a recortar ou a pôr uma máscara. */
    void fitted(Painter& g, const app::Session& S, const film::Piece& p) const {
        const Sight q = sightOf(S, p);
        if (!q.ok) return;
        const auto line = [&](const float (&v)[4], uint32_t c, float w) { float a, b, d, e; q.to(v[0], v[1], &a, &b); q.to(v[2], v[3], &d, &e); g.capsule(a, b, d, e, w, c); };
        const auto knob = [&](float x, float y) { g.circle(x, y, dp(8), 0x66000000u); g.circle(x, y, dp(6.5f), theme::kWhite); };
        if (open_ == Open::Crop) {
            const Box all = q.box, b = cropped(all, p.crop);
            const Box dark[4] = {{all.x, all.y, all.w, b.y - all.y}, {all.x, b.y + b.h, all.w, all.y + all.h - b.y - b.h}, {all.x, b.y, b.x - all.x, b.h}, {b.x + b.w, b.y, all.x + all.w - b.x - b.w, b.h}};
            for (const Box& d : dark) if (d.w > 0.5f && d.h > 0.5f) {
                std::vector<float> v(9, 4.f);  // quantos pontos, e eles
                q.to(d.x, d.y, &v[1], &v[2]); q.to(d.x + d.w, d.y, &v[3], &v[4]); q.to(d.x + d.w, d.y + d.h, &v[5], &v[6]); q.to(d.x, d.y + d.h, &v[7], &v[8]);
                g.polys(v, 0xA6000000u);
            }
            if (mode_ == Mode::Fit) for (int i = 1; i < 3; ++i) { const float k = static_cast<float>(i) / 3.f; line({b.x + b.w * k, b.y, b.x + b.w * k, b.y + b.h}, 0x99FFFFFFu, dp(0.8f)); line({b.x, b.y + b.h * k, b.x + b.w, b.y + b.h * k}, 0x99FFFFFFu, dp(0.8f)); }
            line({b.x, b.y, b.x + b.w, b.y}, theme::kWhite, dp(1.6f)); line({b.x + b.w, b.y, b.x + b.w, b.y + b.h}, theme::kWhite, dp(1.6f)); line({b.x + b.w, b.y + b.h, b.x, b.y + b.h}, theme::kWhite, dp(1.6f)); line({b.x, b.y + b.h, b.x, b.y}, theme::kWhite, dp(1.6f));
            for (const int k : trims::kGrips) {
                float x, y;
                q.to(k & trims::Left ? b.x : k & trims::Right ? b.x + b.w : b.x + b.w * 0.5f, k & trims::Top ? b.y : k & trims::Bottom ? b.y + b.h : b.y + b.h * 0.5f, &x, &y);
                knob(x, y);
            }
            return;
        }
        if (open_ == Open::Fold) {
            const warp::Net n = warp::netAt(p.warp, static_cast<float>(fxTick()));
            for (int way = 0; way < 2; ++way) for (int i = 0; i < warp::kSide; ++i) {
                float was[2] = {0.f, 0.f};
                for (int k = 0; k <= 18; ++k) {
                    const float a = static_cast<float>(i) / (warp::kSide - 1), b = static_cast<float>(k) / 18.f;
                    float u, v, x, y;
                    warp::point(n, way ? a : b, way ? b : a, &u, &v);
                    q.to(q.box.x + u * q.box.w, q.box.y + v * q.box.h, &x, &y);
                    if (k) { g.capsule(was[0], was[1], x, y, dp(2.2f), 0x55000000u); g.capsule(was[0], was[1], x, y, dp(1.1f), 0xD9FFFFFFu); }
                    was[0] = x; was[1] = y;
                }
            }
            for (int i = 0; i < warp::kDots; ++i) {
                float x, y;
                dotAt(q, n, i, &x, &y);
                const bool held = mode_ == Mode::Fit && grip_at_ == i;
                g.circle(x, y, dp(held ? 9 : 6.5f), 0x66000000u); g.circle(x, y, dp(held ? 7.5f : 5), held ? theme::kBlue : theme::kWhite);
            }
            return;
        }
        const film::Mask& m = p.mask;
        if (!m.shape) return;
        const float unit = std::min(q.box.w, q.box.h), c = std::cos(m.angle), s = std::sin(m.angle), cx = q.box.x + q.box.w * 0.5f + m.x * unit, cy = q.box.y + q.box.h * 0.5f + m.y * unit;
        const float far = 4.f, w = trims::broad(m.shape) ? m.w : far, h = trims::sized(m.shape) ? m.h : 0.f;
        const auto side = [&](float u0, float v0, float u1, float v1) { line({cx + (u0 * c - v0 * s) * unit, cy + (u0 * s + v0 * c) * unit, cx + (u1 * c - v1 * s) * unit, cy + (u1 * s + v1 * c) * unit}, theme::kWhite, dp(1.4f)); };
        side(-w, -h, w, -h);
        if (trims::sized(m.shape)) side(-w, h, w, h);
        if (trims::broad(m.shape)) { side(-w, -h, -w, h); side(w, -h, w, h); }
        float x, y;
        if (gripAt(q, m, 2, &x, &y)) {  // rodar: uma seta às voltas
            g.circle(x, y, dp(10), 0x66000000u); g.circle(x, y, dp(8.5f), theme::kWhite);
            for (int k = 0; k < 9; ++k) { const float a = 0.6f + 0.5f * static_cast<float>(k), e = a + 0.5f; g.line(x + dp(4) * std::cos(a), y + dp(4) * std::sin(a), x + dp(4) * std::cos(e), y + dp(4) * std::sin(e), dp(1.3f), 0xFF20242Au); }
        }
        for (int i = 0; i < 2; ++i) if (gripAt(q, m, i, &x, &y)) knob(x, y);
    }

    // ---------- curvas ----------
    Box graphBox() const { const Box p = panel(); const float t = dyeTall() - dp(16), w = std::min(dp(330), p.w - dp(62 + 58)); return Box{std::round(p.x + dp(52) + (p.w - dp(62 + 52) - w) * 0.5f), std::round(p.y + dyeTop() + dp(8)), w, t}; }
    Box channelBox(int i) const { const Box b = graphBox(); const float each = b.h / grade::kChannels; return Box{b.x - dp(50), b.y + static_cast<float>(i) * each, dp(42), each}; }
    const grade::Bend& bendNow() const { static const grade::Bend none; const film::Piece* p = reel_.picked(); return p ? p->grade.curves[static_cast<size_t>(channel_)] : none; }
    void dotXY(const grade::Dot& d, float* x, float* y) const { const Box b = graphBox(); *x = b.x + b.w * static_cast<float>(d.x) / 255.f; *y = b.y + b.h * (1.f - static_cast<float>(d.y) / 255.f); }
    /** O dedo pousou no gráfico: pega no ponto que lá está, ou põe um. */
    void seize(float x, float y) {
        bent0_ = trims::dots(bendNow());
        dot_ = -1; fresh_ = false;
        float near = dp(24);
        for (size_t i = 0; i < bent0_.size(); ++i) { float a, b; dotXY(bent0_[i], &a, &b); if (const float d = std::hypot(a - x, b - y); d < near) { near = d; dot_ = static_cast<int>(i); } }
        if (dot_ >= 0) { float a, b; dotXY(bent0_[static_cast<size_t>(dot_)], &a, &b); off_[0] = a - x; off_[1] = b - y; return; }
        const Box g = graphBox();
        const int u = static_cast<int>(std::lround(255.f * (x - g.x) / g.w)), v = static_cast<int>(std::lround(255.f * (1.f - (y - g.y) / g.h)));
        off_[0] = off_[1] = 0.f;
        dot_ = trims::add(bent0_, std::max(1, std::min(254, u)), v);
        fresh_ = dot_ >= 0;
        if (dot_ >= 0) bend(x, y); else note_ = tr("Já não cabem mais pontos aqui");
    }
    /** O ponto vai com o dedo; levado para longe do gráfico, sai. */
    void bend(float x, float y) {
        if (dot_ < 0) return;
        const Box g = graphBox();
        const size_t k = static_cast<size_t>(dot_);
        grade::Bend b = bent0_;
        gone_ = k > 0 && k + 1 < b.size() && (y < g.y - dp(34) || y > g.y + g.h + dp(34));
        if (gone_) b.erase(b.begin() + static_cast<std::ptrdiff_t>(k));
        else b = trims::moved(std::move(b), dot_, static_cast<int>(std::lround(255.f * (x + off_[0] - g.x) / g.w)), static_cast<int>(std::lround(255.f * (1.f - (y + off_[1] - g.y) / g.h))));
        const int64_t id = reel_.chosen;
        const size_t c = static_cast<size_t>(channel_);
        reel_.preview([&](film::Film& f) { film::Piece* p = film::pieceOf(f, id); if (p) p->grade.curves[c] = b; return p != nullptr; });
    }
    void loosen() { if (gone_) dot_ = -1; gone_ = false; }
    void curves(Painter& g, app::Session& S, const film::Piece& p, const Face& face) const {
        shrink(S, p, face, swatch_);
        const Box b = graphBox();
        static constexpr uint32_t kInks[grade::kChannels] = {0, 0xFFE5484Du, 0xFF30A46Cu, 0xFF3E7BFAu};
        const uint32_t ink = channel_ ? kInks[channel_] : theme::kStrong;
        g.rrect(b, dp(6), theme::kTint);
        // por trás, quanto há de cada luz na imagem
        constexpr int kBars = 48;
        std::array<int, kBars> bars{};
        for (size_t i = 0; i + 3 < swatch_.px.size(); i += 4) {
            const int v = channel_ ? swatch_.px[i + static_cast<size_t>(channel_ - 1)] : (swatch_.px[i] * 54 + swatch_.px[i + 1] * 183 + swatch_.px[i + 2] * 19) >> 8;
            ++bars[static_cast<size_t>(std::min(kBars - 1, v * kBars / 256))];
        }
        std::array<int, kBars> order = bars;
        std::sort(order.begin(), order.end());
        const float most = static_cast<float>(std::max(1, order[kBars - 4]));  // uma cor lisa não esmaga o resto
        for (int i = 0; i < kBars; ++i) { const float h = b.h * 0.8f * std::min(1.f, static_cast<float>(bars[static_cast<size_t>(i)]) / most), w = b.w / kBars; if (h > 0.5f) g.rect(Box{b.x + w * static_cast<float>(i), b.y + b.h - h, w + 0.5f, h}, (ink & 0xFFFFFFu) | 0x24000000u); }
        for (int i = 1; i < 4; ++i) { const float k = static_cast<float>(i) * 0.25f; g.rect(Box{b.x + b.w * k, b.y, dp(0.7f), b.h}, theme::kTintOn); g.rect(Box{b.x, b.y + b.h * k, b.w, dp(0.7f)}, theme::kTintOn); }
        const grade::Bend dots = trims::dots(p.grade.curves[static_cast<size_t>(channel_)]);
        g.clip(b.inset(-dp(1)));
        float lx = 0.f, ly = 0.f;
        for (int i = 0; i <= 64; ++i) { const float u = static_cast<float>(i) / 64.f, x = b.x + b.w * u, y = b.y + b.h * (1.f - std::max(0.f, std::min(1.f, grade::bent(dots, u)))); if (i) g.capsule(lx, ly, x, y, dp(2), ink); lx = x; ly = y; }
        g.unclip();
        for (size_t i = 0; i < dots.size(); ++i) { float x, y; dotXY(dots[i], &x, &y); const bool on = static_cast<int>(i) == dot_ && !gone_; g.circle(x, y, dp(on ? 7.5f : 6), ink); g.circle(x, y, dp(on ? 3.f : 4.f), theme::kWhite); }
        for (int i = 0; i < grade::kChannels; ++i) {
            const Box c = channelBox(i);
            const float x = c.x + c.w * 0.5f, y = c.y + c.h * 0.5f, r = std::min(dp(11), c.h * 0.36f);
            if (i == channel_) g.circle(x, y, r + dp(3), theme::kAccent);
            if (i) g.circle(x, y, r, kInks[i]);
            else for (int k = 0; k < 3; ++k) { const float a = 6.2832f * static_cast<float>(k) / 3.f - 1.5708f; g.circle(x + r * 0.42f * std::cos(a), y + r * 0.42f * std::sin(a), r * 0.56f, kInks[k + 1]); }
            if (!p.grade.curves[static_cast<size_t>(i)].empty()) g.circle(x + r, y - r, dp(3), theme::kBlue);  // já foi mexida
        }
    }
    /** Num cenário 3D um dedo anda à volta dele; dois levam a câmara. */
    bool rounding() const { return from0_.kind == film::World && fingers_.size() == 1; }
    /** O que esse dedo andou, por cima de [p]: de um lado ao outro do filme é meia volta. */
    void around(motion::Pose* p) const {
        const Finger& f = fingers_.begin()->second;
        const float whole = 3.1415927f / (view_.scale * middle_[0] * 2.f);
        p->turn -= (f.x - f.x0) * whole;
        p->tilt = std::max(-film::kSteep, std::min(film::kSteep, from0_.tilt + p->tilt - (f.y - f.y0) * whole)) - from0_.tilt;
    }
    /** A folha do pedaço vista pela câmara, em [t]. */
    Xform lensOf(const film::Piece& p, int64_t t) const { return lensOf(p, t, middle_[0], middle_[1]); }
    Xform lensOf(const film::Piece& p, int64_t t, float cx, float cy) const {
        Bend b;
        if (p.seat.on && seat::seenAt(reel_.film(), p, t, cx * 2.f, cy * 2.f, &b)) {
            float x, y;
            film::placeAt(p, t, cx, cy).apply(cx, cy, &x, &y);
            return seat::nearby(b, x, y);
        }
        return p.id == film::kCamera ? Xform{} : film::lensAt(reel_.film(), p.depth, t, cx, cy);
    }
    /** O que se fez no que se vê, passado para o que está por trás da câmara. */
    static Xform within(const Xform& by, const Xform& lens) { return lens.identity() ? by : lens.inverse().after(by).after(lens); }
    /**
     * O que os dedos fizeram desde que pousaram, como transformação do filme, e quanto rodou ([turn]). [was]: a pose de onde se partiu; [seen]: o ângulo
     * que ela já leva (dá as voltas que se derem); [stick]: agarra-se aos ângulos direitos; [what]: o que os dedos mudam (1 lugar,
     * 2 tamanho, 4 rotação). Sem o lugar, um só dedo aumenta e roda à volta do meio, como quem pega na beira.
     */
    Xform reach(const motion::Pose& was, float seen, bool stick, int what, float* turned) const {
        const float k = 1.f / view_.scale;
        float& turn = *turned;
        turn = 0.f;
        const Finger& a = fingers_.begin()->second;
        const bool grows = what & 2, turns = what & 4;
        if (fingers_.size() == 1 && !(what & 1)) {
            const float ux = a.x0 - hub_[0], uy = a.y0 - hub_[1], vx = a.x - hub_[0], vy = a.y - hub_[1], soft = dp(24);
            const float size = from0_.base.scale * was.scale;
            const float grow = grows ? std::max(0.05f, std::min(20.f, size * (std::hypot(vx, vy) + soft) / (std::hypot(ux, uy) + soft))) / size : 1.f;
            if (turns && std::hypot(ux, uy) > dp(4) && std::hypot(vx, vy) > dp(4)) turn = std::remainder(std::atan2(vy, vx) - std::atan2(uy, ux), 6.2831853f);
            if (turns) turn += 6.2831853f * std::round((seen - was.angle - turn) / 6.2831853f);
            float mx, my;
            view_.invert(hub_[0], hub_[1], &mx, &my);
            return Xform::around(mx, my, grow, turn);
        }
        if (fingers_.size() == 1 && view_.angle != 0.f) { float px, py, qx, qy; view_.invert(a.x0, a.y0, &px, &py); view_.invert(a.x, a.y, &qx, &qy); return Xform::shift(qx - px, qy - py); }  // uma fotografia endireitada
        if (fingers_.size() == 1) return Xform::shift((a.x - a.x0) * k, (a.y - a.y0) * k);
        const Finger& b = std::next(fingers_.begin())->second;
        const float ux = b.x0 - a.x0, uy = b.y0 - a.y0, vx = b.x - a.x, vy = b.y - a.y, size = from0_.base.scale * was.scale, angle = from0_.base.angle + was.angle;
        const float grow = grows ? std::max(0.05f, std::min(20.f, size * std::max(dp(8), std::hypot(vx, vy)) / std::max(dp(8), std::hypot(ux, uy)))) / size : 1.f;
        if (turns) turn = std::remainder(std::atan2(vy, vx) - std::atan2(uy, ux), 6.2831853f);
        if (live_ && turns) turn += 6.2831853f * std::round((seen - was.angle - turn) / 6.2831853f);
        const float quarter = std::round((angle + turn) / 1.5707963f) * 1.5707963f;
        if (stick && turns && std::fabs(angle + turn - quarter) < 0.05f) turn = quarter - angle;
        float mx, my, nx, ny;  // o ponto do pedaço que estava entre os dedos continua entre os dedos
        view_.invert((a.x0 + b.x0) * 0.5f, (a.y0 + b.y0) * 0.5f, &mx, &my);
        view_.invert((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f, &nx, &ny);
        Xform by = Xform::around(mx, my, grow, turn);
        by.ox += nx - mx; by.oy += ny - my;
        return by;
    }

    // ---------- andar por dentro de um cenário 3D ----------
    // Um dedo vira a cabeça; dois andam: afastá-los vai em frente, juntá-los volta atrás, arrastá-los leva para os lados, para cima e para baixo.
    /** Está-se a andar, e o cenário vê-se? */
    bool strolls() const { const film::Piece* p = reel_.picked(); return walks_ && p && p->kind == film::World && !choosing() && !reel_.several() && inside() && (open_ == Open::None || open_ == Open::Soft) && (!reel_.playing() || mode_ == Mode::Take); }
    /** O que já se andou, no sítio onde isso se guarda: no keyframe, ou no pedaço todo. */
    motion::Walk here() const { const film::Piece* p = reel_.picked(); return !p ? motion::Walk{} : live_ ? film::poseAt(*p, eye()).walk : p->walk; }
    /** Para onde os dedos levam, desde que pousaram. */
    void roam(app::Session& S) {
        if (fingers_.size() == 1) {  // de um lado ao outro do filme é um quarto de volta
            const Finger& f = fingers_.begin()->second;
            const float whole = 1.5707963f / (view_.scale * middle_[0] * 2.f);
            went_ = look0_;
            went_.yaw = look0_.yaw - (f.x - f.x0) * whole;
            went_.pitch = std::max(-film::kSteep, std::min(film::kSteep, look0_.pitch - (f.y - f.y0) * whole));
            return;
        }
        if (fingers_.size() != 2 || (pace_ <= 0.f && !step(S))) return;
        const Finger &a = fingers_.begin()->second, &b = std::next(fingers_.begin())->second;
        const float k = pace_ / dp(60), ahead = (std::hypot(a.x - b.x, a.y - b.y) - std::hypot(a.x0 - b.x0, a.y0 - b.y0)) * k;
        const float side = -(a.x + b.x - a.x0 - b.x0) * 0.25f * k, up = (a.y + b.y - a.y0 - b.y0) * 0.25f * k;  // o que se vê segue os dedos
        const float hand = turned_ ? -1.f : 1.f, fx = way_[1] * hand, fz = -way_[0] * hand;  // em frente é a direito, mesmo a olhar para o chão
        went_ = look0_;
        went_.x += way_[0] * side + fx * ahead; went_.z += way_[1] * side + fz * ahead; went_.y += up;
        went_ = motion::sane(went_);
    }
    /** Mede o passo ao pousar os dedos, pelo que está perto, e assim fica até os levantar: um passeio gravado não anda aos solavancos. */
    bool step(app::Session& S) {
        const film::Scene c = reel_.scene(S, eye(), {});
        const film::Part* part = nullptr;
        for (const film::Part& q : c.parts) if (q.piece == reel_.chosen) part = &q;
        const auto ready = part && part->world >= 0 ? scenery::cabinet().look(part->world, nullptr) : nullptr;
        if (!ready) return false;
        scenery::Shot shot = sightOfPart(*part, static_cast<float>(c.w), static_cast<float>(c.h));
        shot.walk = live_ ? reel_.picked()->walk + look0_ : look0_;
        const scenery::View seen = scenery::view(*ready, shot);
        const world::Mat eye = world::inverse(seen.back);
        const float n = std::max(1e-4f, std::hypot(eye.m[0], eye.m[2]));
        way_[0] = eye.m[0] / n; way_[1] = eye.m[2] / n;
        turned_ = shot.place.flip;
        shot.walk = {};
        pace_ = std::min(scenery::pace(*ready, seen), scenery::pace(*ready, scenery::view(*ready, shot)) * 1.5f);  // num campo aberto não se dispara para longe
        return true;
    }
    void stroll(app::Session& S) {
        const motion::Walk to = went_;
        const int64_t id = reel_.chosen;
        if (!live_) { reel_.preview([&](film::Film& f) { film::Piece* q = film::pieceOf(f, id); if (q) q->walk = to; return q != nullptr; }); return; }
        const film::Piece* p = reel_.picked();
        if (!p) return;
        motion::Pose at = film::poseAt(*p, reel_.shown());
        at.walk = to;
        mark([&](motion::Motion& m) { motion::put(m, tick_, at); }, static_cast<float>(screen(S).fw) * 0.5f, static_cast<float>(screen(S).fh) * 0.5f);
    }
    static scenery::Shot sightOfPart(const film::Part& p, float w, float h) { return seat::sightOf(p, w, h); }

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
        Xform lens;                    // e a câmara nesse instante
        float size = 1.f, slack = 1.f;
    };
    /** Os dedos que estão pousados passam a contar a partir daqui. */
    void hold() {
        look0_ = went_;
        pace_ = 0.f;
        for (auto& f : fingers_) { f.second.x0 = f.second.x; f.second.y0 = f.second.y; }
        took_.was = took_.pose;
        took_.lens = lensOf(from0_, reel_.shown());
        Xform home = Xform::around(middle_[0], middle_[1], from0_.base.scale, from0_.base.angle, from0_.flip);
        home.ox += from0_.base.dx; home.oy += from0_.base.dy;
        view_.after(took_.lens).after(motion::xform(took_.pose, took_.before.px, took_.before.py)).after(home).apply(middle_[0], middle_[1], &hub_[0], &hub_[1]);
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
        went_ = took_.pose.walk;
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
        const int64_t end = p->end(), seen = std::min(reel_.needle(), end - 1);  // [p] só serve até se mostrar o gesto: aí o filme passa a ser outro
        const double at = static_cast<double>(film::sourceAt(*p, seen)) / static_cast<double>(film::kStep);
        if (at <= took_.all.front().at) {
            if (!took_.fade) hold();  // o filme ainda não andou: o que o dedo já fez não conta, senão o pedaço dava um salto
        } else if (at > took_.last) {
            motion::Pose pose = motion::at(took_.before, static_cast<float>(at));
            if (took_.fade) pose.alpha = static_cast<float>(valueAt(fingers_.begin()->second.x)) / 100.f;
            else if (strolls()) { roam(S); pose.walk = went_; }
            else if (rounding() && (what_ & 1)) {
                motion::Pose p = took_.was;
                around(&p);
                pose.turn = p.turn; pose.tilt = p.tilt;
            } else {
                float turn = 0.f;
                const Xform by = reach(took_.was, took_.pose.angle, false, what_, &turn), lens = lensOf(*p, seen);
                const motion::Motion& m = took_.before;
                const motion::Pose now = motion::poseOf(lens.inverse().after(by).after(took_.lens).after(motion::xform(took_.was, m.px, m.py)), m.px, m.py, took_.was.angle + turn, pose.alpha);
                took_.spun = took_.spun || fingers_.size() > 1 || !(what_ & 1);
                // só muda o que está aceso: o resto fica como se gravou antes, e assim se grava por passagens
                if (what_ & 1) { pose.dx = now.dx; pose.dy = now.dy; }
                if (took_.spun && (what_ & 2)) pose.scale = took_.was.scale * by.scale;
                if (took_.spun && (what_ & 4)) pose.angle = took_.was.angle + turn;
            }
            // as imagens não caem em instantes certos: guarda-se onde o dedo ia no instante, e não na imagem a seguir, senão o gesto sai aos soluços
            if (const int32_t tick = static_cast<int32_t>(std::floor(at)); tick > took_.all.back().at)
                took_.all.push_back({tick, motion::between(took_.pose, pose, static_cast<float>((tick - took_.last) / (at - took_.last))), motion::Linear});
            took_.last = at;
            took_.pose = pose;
            const std::vector<motion::Key> all = whole(*p, seen);
            show([&](motion::Motion& m) { motion::replace(m, all); }, false);
        }
        if (!reel_.playing() || reel_.needle() >= end) { finish(S, t, true); mode_ = Mode::Idle; act_ = Act::Card; many_ = true; }  // acabou o pedaço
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
    /** Vai-se para a câmara do filme. */
    void film() {
        if (reel_.length() < 1) return;
        choosing_ = false;
        reel_.more.clear();
        reel_.chosen = film::kCamera;
        begin();
        note_ = tr("Câmara do filme: mexe tudo o que está no filme");
    }
    /** Acabou-se de marcar movimento. */
    void done() { live_ = armed_ = false; open_ = Open::None; if (onCamera()) reel_.chosen = 0; }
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
    float sliderRight() const { return shelved() ? dp(54) : open_ == Open::Depth ? dp(30) + font_.width(tr("Longe"), dp(theme::kText)) : dp(64); }
    bool sliding() const { return open_ == Open::Adjust || open_ == Open::Blend || (open_ == Open::Mask && reel_.picked() && reel_.picked()->mask.shape > 0) || (open_ == Open::Effects && effect()) || (open_ == Open::Filter && reel_.picked() && reel_.picked()->grade.look > 0) || open_ == Open::Fade || open_ == Open::Volume || open_ == Open::Speed || rising() || (open_ == Open::Dress && dressDial()) || open_ == Open::Soft || open_ == Open::Depth || (open_ == Open::Joint && blendNow() > 0) || (open_ == Open::Lively && livelyNow() > 0); }
    float sliderLeft() const { return shelved() ? dp(96) : dp(16) + (open_ == Open::Depth ? font_.width(tr("Perto"), dp(theme::kText)) + dp(14) : 0.f) + (open_ == Open::Soft || open_ == Open::Mask ? font_.width(tr("Suavizar"), dp(theme::kText)) + dp(14) : open_ == Open::Blend ? font_.width(tr("Opacidade"), dp(theme::kText)) + dp(14) : open_ == Open::Speed ? font_.width(tr("Velocidade"), dp(theme::kText)) + dp(14) : 0.f); }
    /** Os segundos de uma passagem no cursor: os curtos ficam com mais espaço. */
    static int64_t blendOf(int v) { const double k = v / 100.; return film::kShortJoint + static_cast<int64_t>(static_cast<double>(film::kLongJoint - film::kShortJoint) * k * k); }
    static int blendAt(int64_t t) { return static_cast<int>(std::lround(100. * std::sqrt(std::max(0., static_cast<double>(t - film::kShortJoint) / static_cast<double>(film::kLongJoint - film::kShortJoint))))); }
    /** A velocidade no cursor: no meio a normal, a um décimo numa ponta e dez vezes na outra. */
    static int32_t speedOf(int v) {
        if (std::abs(v - 100) < 6) return 1000;
        const double k = 1000. * std::pow(10., (v - 100) / 100.);
        const int step = k < 2000. ? 50 : k < 5000. ? 100 : 500;
        return std::max(film::kSlowest, std::min(film::kFastest, static_cast<int32_t>(std::lround(k / step)) * step));
    }
    static int speedAt(int32_t s) { return static_cast<int>(std::lround(100. + 100. * std::log10(std::max(1, s) / 1000.))); }
    static std::string times(int32_t s) {
        char b[16];
        const int c = (s + 5) / 10;
        if (c % 10) std::snprintf(b, sizeof b, "%d,%02dx", c / 100, c % 100); else std::snprintf(b, sizeof b, "%d,%dx", c / 100, c / 10 % 10);
        return b;
    }
    /** Quanto tempo o som leva a entrar ou a sair, no cursor: até cinco segundos ou metade do pedaço, e os curtos com mais espaço. */
    static int64_t mostRise(const film::Piece& p) { return std::max<int64_t>(1, std::min(film::kRate * 5, p.length / 2)); }
    static int64_t riseOf(const film::Piece& p, int v) { return v < 3 ? 0 : static_cast<int64_t>(static_cast<double>(mostRise(p)) * v * v / 10000.); }
    static int riseAt(const film::Piece& p, int64_t t) { return static_cast<int>(std::lround(100. * std::sqrt(static_cast<double>(std::min(t, mostRise(p))) / static_cast<double>(mostRise(p))))); }
    bool rising() const { return open_ == Open::Rise || open_ == Open::Sink; }
    int valueAt(float x) const {
        const Box b = sliderBox();
        if (open_ == Open::Adjust && !grade::oneWay(knob_)) return static_cast<int>(std::lround(std::max(0.f, std::min(1.f, (x - b.x - sliderLeft()) / (b.w - sliderLeft() - sliderRight()))) * 200.f)) - 100;
        return static_cast<int>(std::lround(std::max(0.f, std::min(1.f, (x - b.x - sliderLeft()) / (b.w - sliderLeft() - sliderRight()))) * (open_ == Open::Volume || open_ == Open::Depth || open_ == Open::Speed ? 200.f : 100.f))) - (open_ == Open::Depth ? 100 : 0);
    }
    void slide(float x) {
        const bool fade = open_ == Open::Fade;
        const int v = valueAt(x);
        if (open_ == Open::Soft) { soft_ = static_cast<float>(v) / 100.f; settle(true); return; }
        if (open_ == Open::Joint) { reel_.preview([&](film::Film& f) { film::Piece* p = film::pieceOf(f, joint_); if (p) p->blend = blendOf(v); return p != nullptr; }); return; }
        const int64_t id = reel_.chosen;
        if (open_ == Open::Effects) { turn(v); return; }
        if (open_ == Open::Dress) { reel_.preview([&](film::Film& f) { film::Piece* p = film::pieceOf(f, id); if (p) dressTo(p->look, v); return p != nullptr; }); return; }
        if (rising()) { reel_.preview([&](film::Film& f) { film::Piece* p = film::pieceOf(f, id); if (!p) return false; const bool in = open_ == Open::Rise; (in ? p->fadeIn : p->fadeOut) = std::min(riseOf(*p, v), p->length - (in ? p->fadeOut : p->fadeIn)); return true; }); return; }
        if (open_ == Open::Lively) { reel_.preview([&](film::Film& f) { film::Piece* p = film::pieceOf(f, id); if (p) { if (tab_ < 2) (tab_ ? p->lively.goFor : p->lively.comeFor) = blendOf(v); else (dial_ == 2 ? p->lively.pace : p->lively.reach) = v; } return p != nullptr; }); return; }
        if (open_ == Open::Speed) { reel_.preview([&](film::Film& f) { return film::setSpeed(f, id, speedOf(v)); }); return; }
        if (dyeing()) {
            reel_.preview([&](film::Film& f) {
                film::Piece* p = film::pieceOf(f, id);
                if (!p) return false;
                if (open_ == Open::Filter) p->grade.strength = v; else if (open_ == Open::Mask) p->mask.soft = v; else if (open_ == Open::Blend) p->opacity = v; else p->grade.v[static_cast<size_t>(knob_)] = std::abs(v) < 4 ? 0 : v;  // agarra-se ao meio
                return true;
            });
            return;
        }
        if (open_ == Open::Depth) {
            const int32_t to = std::abs(v) < 6 ? 0 : v;  // agarra-se ao plano da câmara
            reel_.preview([&](film::Film& f) {
                film::Piece* p = film::pieceOf(f, id);
                if (!p) return false;
                if (!sheet_) p->depth = to; else if (to == p->depth) p->depths.erase(sheet_); else p->depths[sheet_] = to - p->depth;
                return true;
            });
            return;
        }
        if (live_) {
            const film::Piece* p = reel_.picked();
            if (!p || !inside()) return;
            const motion::Pose at = film::poseAt(*p, reel_.shown());
            mark([&](motion::Motion& m) { motion::Pose q = at; q.alpha = static_cast<float>(v) / 100.f; motion::put(m, tick_, q); }, middle_[0], middle_[1]);
            return;
        }
        reel_.preview([&](film::Film& f) { film::Piece* q = film::pieceOf(f, id); if (q) (fade ? q->opacity : q->volume) = !fade && std::abs(v - 100) < 5 ? 100 : v; return q != nullptr; });
    }
    /** Onde o pedaço [p] assenta: o meio do ponto mais baixo do que nele se vê, no filme. Falso se enche o quadro: um fundo não tem pés. */
    bool feet(app::Session& S, const film::Piece& p, const film::Part& q, float w, float h, float* x, float* y) const {
        const Xform home = film::placeAt(p, eye(), w * 0.5f, h * 0.5f);
        float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f;
        if (!q.sheets.empty()) {
            constexpr float kSide = 320.f;
            const float k = kSide / std::max(w, h);
            Xform small;
            small.scale = k;
            canvas::Layer L(std::max(1, static_cast<int>(w * k)), std::max(1, static_cast<int>(h * k)));
            for (const film::Sheet& s : q.sheets) {
                if (s.drawing < 0 || s.opacity <= 0) continue;
                const Xform X = small.after(home).after(q.frame.inverse()).after(s.view);
                dpaint::paintDrawing(*S.project(), s.drawing, L, true, &X);
            }
            int low = -1, high = 1 << 30;
            wand::detail::eachInk(L, [&](int, int v, const uint8_t* c) { if (c[3] > 60) { low = std::max(low, v); high = std::min(high, v); } });
            if (low < 0) return false;
            wand::detail::eachInk(L, [&](int u, int v, const uint8_t* c) { if (c[3] > 60 && v >= low - 3) { x0 = std::min(x0, static_cast<float>(u)); x1 = std::max(x1, static_cast<float>(u + 1)); } });
            x0 /= k; x1 /= k; *y = static_cast<float>(low + 1) / k; y0 = static_cast<float>(high) / k;
        } else {
            Box b = cropped(sightOf(S, p).box, p.crop);
            if (q.written) { const text::Lines l = text::arrange(q.words, q.look, w, h); b = Box{l.x, l.y, l.w, l.h}; }
            y0 = 1e9f; *y = -1e9f;
            for (int i = 0; i < 4; ++i) {
                float u, v;
                home.apply(b.x + (i & 1 ? b.w : 0.f), b.y + (i & 2 ? b.h : 0.f), &u, &v);
                x0 = std::min(x0, u); x1 = std::max(x1, u); y0 = std::min(y0, v); *y = std::max(*y, v);
            }
        }
        *x = (x0 + x1) * 0.5f;
        return !(x0 < w * 0.02f && x1 > w * 0.98f && y0 < h * 0.02f && *y > h * 0.98f) && *x >= 0.f && *x <= w;
    }
    /** Põe o pedaço escolhido dentro do cenário 3D que se vê por trás dele, de frente para quem o vê agora; ou tira-o de lá. */
    void plant(app::Session& S) {
        const film::Piece* p = reel_.picked();
        if (!p) return;
        film::Seat to;
        int32_t deep = p->depth;
        if (!p->seat.on) {
            const film::Scene c = reel_.scene(S, eye(), {});
            for (const film::Part& q : c.parts) {
                if (q.piece == p->id) break;
                const film::Piece* w = q.world >= 0 ? reel_.piece(q.piece) : nullptr;
                if (!w) continue;
                to.on = true; to.world = w->id; to.us = q.us; to.turn = q.turn; to.tilt = q.tilt; to.walk = q.walk;
                to.at = film::placeAt(*w, eye(), c.w * 0.5f, c.h * 0.5f);
            }
            if (!to.on) { note_ = tr("Aqui não há cenário 3D por trás dele"); return; }
            const film::Piece* w = reel_.piece(to.world);
            const auto ready = w ? scenery::cabinet().look(w->source, nullptr) : nullptr;
            float x, y;
            if (ready) for (const film::Part& q : c.parts) if (q.piece == p->id && feet(S, *p, q, c.w, c.h, &x, &y)) seat::standing(*ready, to, x, std::min(y, c.h), c.w, c.h, &deep);
        }
        const int64_t id = p->id;
        reel_.edit(S, [&](film::Film& f) { film::Piece* q = film::pieceOf(f, id); if (q) { q->seat = to; q->depth = deep; } return q != nullptr; });
        note_ = tr(to.on ? "Dentro do cenário 3D" : "Fora do cenário 3D");
    }

    /** O pedaço de cima que está neste ponto do ecrã. */
    int64_t under(app::Session& S, float x, float y) const {
        const film::Scene c = scene(S);
        for (size_t i = c.parts.size(); i-- > 0;) {
            float u, v;
            if (c.parts[i].plain || c.parts[i].coat) continue;
            const film::Piece* o = c.parts[i].host >= 0 ? reel_.piece(c.parts[i].piece) : nullptr;
            Bend b;
            if (o && seat::seenAt(reel_.film(), *o, eye(), c.w, c.h, &b)) {
                const Bend back = view(S).plain().after(b).inverse();
                if (back.m[6] * x + back.m[7] * y + back.m[8] <= 0.f) continue;  // para lá do horizonte
                back.apply(x, y, &u, &v);
                film::placeAt(*o, eye(), c.w * 0.5f, c.h * 0.5f).invert(u, v, &u, &v);
            } else c.parts[i].frame.invert(x, y, &u, &v);
            if (c.parts[i].written) {
                const text::Lines l = text::arrange(c.parts[i].words, c.parts[i].look, c.w, c.h);
                if (u >= l.x && v >= l.y && u < l.x + l.w && v < l.y + l.h) return c.parts[i].piece;
                continue;
            }
            const film::Piece* q = reel_.piece(c.parts[i].piece);
            if (q && !q->crop.none()) {  // no que se cortou já não se apanha
                const Box b = cropped(sightOf(S, *q).box, q->crop);
                if (u < b.x || v < b.y || u >= b.x + b.w || v >= b.y + b.h) continue;
            }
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
            case Act::Undo: case Act::Redo: back(S, act_ == Act::Redo); break;
            case Act::Play: 
                if (open_ == Open::Soft && !reel_.playing()) replay();  // acabou-se de gravar: vê-se o que ficou
                else if (open_ != Open::Soft && !below()) open_ = Open::None;
                reel_.play(S, !reel_.playing(), t);
                break;
            case Act::Add: reel_.play(S, false, t); if (edits_ && !photo_) { open_ = Open::None; over_ = false; ask_ = Ask::Picture; } else open_ = Open::Menu; break;
            case Act::Over: open_ = Open::None; over_ = true; ask_ = Ask::Picture; break;
            case Act::Format: open_ = Open::Format; break;
            case Act::Ground: open_ = Open::Ground; break;
            case Act::Ratio: reel_.edit(S, [&](film::Film& f) { const auto was = std::make_pair(f.w, f.h); film::reshape(f, S.field().fw, S.field().fh, film::kRatios[id]); const bool cut = std::exchange(f.cut, film::Trimmed{}).on; return cut || was != std::make_pair(f.w, f.h); }); dark_.loupe = {}; break;
            case Act::Shade: reel_.edit(S, [&](film::Film& f) { const int32_t c = static_cast<int32_t>(shadeAt(static_cast<int>(id))); return std::exchange(f.back, c) != c; }); break;
            case Act::Draw: if (const film::Piece* p = reel_.picked(); p && (p->kind != film::Video || reel_.sketch(S, p->id))) ask_ = Ask::Draw; break;  // num vídeo desenha-se por cima dele
            case Act::Write: write(S, reel_.picked()); break;
            case Act::Words: write(S, nullptr); break;
            case Act::Style: if (!edits_) open_ = Open::Look; else if (open_ == Open::Dress) open_ = Open::None; else show(Open::Dress); break;
            case Act::Face: case Act::Ink: {
                const int k = static_cast<int>(id);
                const bool ink = act_ == Act::Ink;
                const uint32_t rgb = ink ? inkAt(S, k) : 0;
                reel_.edit(S, [&](film::Film& f) {
                    film::Piece* p = film::pieceOf(f, reel_.chosen);
                    if (!p) return false;
                    const text::Look was = p->look;
                    if (ink) p->look.rgb = rgb;
                    else if (k < text::Faces::kCount) p->look.face = k;
                    else (k == text::Faces::kCount ? p->look.line : p->look.typed) ^= true;
                    return !(p->look == was);
                });
                if (!ink && k > text::Faces::kCount) if (const film::Piece* p = reel_.picked(); p && p->look.typed) { back_ = reel_.needle(); reel_.seek(p->start); reel_.play(S, true, t); until_ = std::min(p->end(), p->start + (text::lettersIn(p->name) + 8) * film::kRate / text::kPerSecond); }
                break;
            }
            case Act::Sounds: case Act::Tints: case Act::Motions: case Act::Others: case Act::Canvas: case Act::Kinds: case Act::Audio: case Act::Outline: case Act::Stack: family_ = act_; familyOf_ = reel_.chosen; break;
            case Act::Shut: family_ = Act::None; break;
            case Act::Retouch: open_ = Open::None; if (!dark_.retouch(S, reel_, reel_.chosen)) note_ = tr("Esta camada não tem uma fotografia para retocar"); break;
            case Act::Slice: open_ = Open::None; if (!dark_.slice(S, reel_)) note_ = tr("Junta primeiro uma foto"); break;
            case Act::Eye: reel_.edit(S, [&](film::Film& f) { return film::layers::hide(f, reel_.chosen); }); break;
            case Act::Up: case Act::Down: reel_.edit(S, [&](film::Film& f) { return film::layers::move(f, reel_.chosen, placeOf(reel_.chosen) + (act_ == Act::Up ? 1 : -1)); }); reveal(); break;
            case Act::Loose: loose_ = !loose_; note_ = tr(loose_ ? "Agora os dedos levam a foto" : "Agora os dedos só aproximam a vista"); break;
            case Act::Many:
                if (choosing()) { choosing_ = false; if (!reel_.grouped()) reel_.more.clear(); break; }
                choosing_ = true;
                reel_.more = reel_.picks();
                note_ = tr("Toca nos pedaços que queres juntar");
                break;
            case Act::Group: reel_.group(S); choosing_ = false; note_ = tr(reel_.grouped() ? "Agrupados: andam juntos" : "Já não andam juntos"); break;
            case Act::Joint: joint_ = id; open_ = Open::None; show(Open::Joint); break;
            case Act::Cut: reel_.cut(S); break;
            case Act::Twice: reel_.twice(S); reveal(); break;
            case Act::Lift: reel_.lift(S); reveal(); break;
            case Act::Fade: open_ = Open::Fade; break;
            case Act::Volume: open_ = Open::Volume; break;
            case Act::Rise: open_ = Open::Rise; break;
            case Act::Sink: open_ = Open::Sink; break;
            case Act::Voice: reel_.part(S); reveal(); break;
            case Act::Beats: {
                reel_.edit(S, [&](film::Film& f) { film::Piece* q = film::pieceOf(f, reel_.chosen); if (q) q->beats = !q->beats; return q != nullptr; });
                const film::Piece* p = reel_.picked();
                if (p && p->beats) { note_ = tr("Os cortes agarram-se às batidas"); asked_ = p->id; }
                break;
            }
            case Act::Reset: reel_.edit(S, [&](film::Film& f) {
                film::Piece* p = film::pieceOf(f, reel_.chosen);
                if (!p) return false;
                p->turn = p->tilt = 0.f; p->walk = {};
                Xform home = Xform::around(middle_[0], middle_[1], p->base.scale, p->base.angle);
                home.ox += p->base.dx; home.oy += p->base.dy;
                if (!p->flip) film::carry(*p, home.inverse(), -p->base.angle, middle_[0], middle_[1]);
                p->base = photo_ && p->id != ground() ? reel_.upright(S) : motion::Pose{}; p->flip = false;
                return true;
            }); break;
            case Act::Export: reel_.play(S, false, t); ask_ = Ask::Export; break;
            case Act::Walk: walks_ = !walks_; if (walks_) { open_ = Open::None; if (!inside()) if (const film::Piece* p = reel_.picked()) reel_.seek(reel_.needle() < p->start ? p->start : p->end() - 1); note_ = tr("Um dedo olha à volta. Afasta dois dedos para andares em frente"); } break;
            case Act::Move: begin(); break;
            case Act::Done: done(); break;
            case Act::Camera: film(); break;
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
                if (armed_) { what_ = 7; open_ = Open::None; note_ = tr("Arrasta na folha: grava enquanto mexes"); }
                break;
            case Act::Carry: case Act::Grow: case Act::Turn: {
                const int bit = 1 << (static_cast<int>(act_) - static_cast<int>(Act::Carry));
                what_ = what_ == 7 ? bit : what_ ^ bit;  // com tudo aceso, tocar num é querer só esse
                if (!what_) what_ = 7;
                break;
            }
            case Act::Depth:
                if (!pro::may()) { ask_ = Ask::Depth; break; }
                open_ = Open::Depth;
                sheet_ = 0; strip_ = 0.f;
                single_ = sheetList(S).size() < 2;
                if (reel_.film().camera.move.empty() && !(reel_.picked() && reel_.picked()->seat.on)) note_ = tr("Vê-se quando a câmara andar");
                break;
            case Act::Flip: reel_.edit(S, [&](film::Film& f) { film::Piece* p = film::pieceOf(f, reel_.chosen); if (p) p->flip = !p->flip; return p != nullptr; }); break;
            case Act::Freeze: if (reel_.freeze(S, middle_[0], middle_[1])) note_ = tr("Imagem parada. Puxa a ponta para durar mais"); reveal(); break;
            case Act::Shape: {  // junta uma forma e deixa logo escolher qual
                const int64_t id = S.freshId();
                film::Piece q;
                q.id = id; q.kind = film::Text; q.name = "-"; q.start = reel_.needle(); q.length = film::Reel::kStill;
                q.look.rgb = 0xFFC24Bu; q.look.figure = figure::Star; q.base = reel_.upright(S);
                if (!reel_.edit(S, [&](film::Film& f) { return photo_ ? film::layers::put(f, q) : film::insert(f, film::laneFor(f, film::Text, q.start, q.length), q); })) break;
                reel_.chosen = id; family_ = Act::None; reveal();
                show(Open::Dress); tab_ = 1; strip_ = 0.f;
                break;
            }
            case Act::Coat: reel_.coat(S); open_ = Open::None; family_ = Act::None; reveal(); note_ = tr("A cor e os efeitos dela são para tudo o que está por baixo"); break;
            case Act::Channel: channel_ = static_cast<int>(id); dot_ = -1; break;
            case Act::Filter: case Act::Adjust: case Act::Effects: case Act::Enliven: case Act::Crop: case Act::Mask: case Act::Fold: case Act::Curves: case Act::Blend: case Act::Speed: {
                const Open to = act_ == Act::Speed ? Open::Speed : act_ == Act::Crop ? Open::Crop : act_ == Act::Mask ? Open::Mask : act_ == Act::Fold ? Open::Fold : act_ == Act::Curves ? Open::Curves : act_ == Act::Blend ? Open::Blend : act_ == Act::Filter ? Open::Filter : act_ == Act::Adjust ? Open::Adjust : act_ == Act::Effects ? Open::Effects : Open::Lively;
                if (open_ == to) open_ = Open::None; else show(to);
                if (const film::Piece* p = reel_.picked(); open_ == Open::Blend && p && !beneath(*p)) note_ = tr(photo_ ? "Por baixo só há o fundo. Põe esta camada por cima de outra" : "Por baixo só há o fundo. Noutra faixa mistura-se com o vídeo de baixo");
                break;
            }
            case Act::Tab: tab_ = static_cast<int>(id); dial_ = 0; show(open_); break;
            case Act::Dial: dial_ = open_ == Open::Lively || open_ == Open::Dress ? 2 - dial_ : nextDial(); break;
            case Act::Stamp: stamp(S); break;
            case Act::Swap: if (open_ == Open::Dress) { dressEdit(S, [&](text::Look& l) { undressed(l); }); break; }
                if (open_ == Open::Effects) { undress(S); break; } if (showing()) { choose(S, 0, t); break; }
                if (fitting() || open_ == Open::Curves || open_ == Open::Blend || open_ == Open::Speed) { plain(S); break; }
                show(open_ == Open::Filter ? Open::Adjust : Open::Filter); break;
            case Act::Pick:
                if (open_ == Open::Dress) { dressPick(S, static_cast<int>(id), t); break; }
                if (open_ == Open::Effects) { wear(S, static_cast<int>(id), t); break; }
                if (showing()) { choose(S, choiceAt(static_cast<int>(id)), t); break; }
                if (fitting() || open_ == Open::Blend || open_ == Open::Speed) { form(S, static_cast<int>(id)); break; }
                if (open_ == Open::Adjust && id < grade::kKnobs) { knob_ = static_cast<int>(id); break; }
                reel_.edit(S, [&](film::Film& f) {
                    film::Piece* p = film::pieceOf(f, reel_.chosen);
                    if (!p) return false;
                    const grade::Grade was = p->grade;
                    if (open_ == Open::Adjust) p->grade.v = {};
                    else if (p->grade.look != id) { p->grade.look = static_cast<int32_t>(id); p->grade.strength = 100; }
                    return p->grade != was;
                });
                break;
            case Act::All: {
                if (open_ == Open::Dress) { dressAll(S); break; }
                if (showing()) { alike(S); break; }
                if (fitting()) { reel_.edit(S, [&](film::Film& f) { film::Piece* q = film::pieceOf(f, reel_.chosen); if (!q || (open_ == Open::Mask && !q->mask.shape)) return false; if (open_ == Open::Crop) q->flip = !q->flip; else q->mask.out = !q->mask.out; return true; }); break; }
                const film::Piece* p = reel_.picked();
                if (!p) break;
                if (open_ == Open::Effects) { everywhere(S); break; }
                const grade::Grade mine = p->grade;
                reel_.edit(S, [&](film::Film& f) {
                    bool any = false;
                    for (film::Lane& l : f.lanes) for (film::Piece& q : l.pieces) if (q.kind != film::Sound && q.kind != film::Text && q.kind != film::Coat && q.grade != mine) { q.grade = mine; any = true; }
                    return any;
                });
                note_ = tr(photo_ ? "A mesma cor em todas as camadas" : "A mesma cor no filme todo");
                break;
            }
            case Act::Seat: plant(S); break;
            case Act::Sheet: { const auto v = sheetList(S); if (static_cast<size_t>(id) < v.size()) sheet_ = v[static_cast<size_t>(id)].first; break; }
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
            case Act::Trash: reel_.erase(S); if (photo_) { family_ = Act::None; reel_.chosen = ground(); reveal(); } roll_ = std::min(roll_, mostRoll()); break;
            case Act::New:
                open_ = Open::None;
                if (const film::Piece* v = edits_ ? reel_.video() : nullptr) { if (reel_.sketch(S, v->id)) ask_ = Ask::Draw; break; }
                if (const int64_t n = S.newAnimation(); n >= 0 && reel_.add(S, n, edits_)) ask_ = Ask::Draw;
                break;
            case Act::List: open_ = Open::List; list_ = 0.f; break;
            case Act::Picture: open_ = Open::None; ask_ = Ask::Picture; break;
            case Act::World: open_ = Open::None; ask_ = Ask::World; break;
            case Act::Sound: open_ = Open::None; ask_ = Ask::Sound; break;
            case Act::Mic: open_ = Open::None; reel_.play(S, false, t); ask_ = Ask::Voice; break;
            case Act::Foley: open_ = Open::None; reel_.play(S, false, t); desk_.sounds(); break;
            case Act::Vocal: open_ = Open::None; desk_.voice(reel_, reel_.chosen); break;
            case Act::Row: { const auto v = all(S); open_ = Open::None; if (static_cast<size_t>(id) < v.size()) { reel_.add(S, v[static_cast<size_t>(id)]->number); reveal(); } break; }
            case Act::Piece:
                if (id == film::kCamera) { if (!choosing() && !(live_ && onCamera())) film(); }
                else if (live_ && onCamera()) { done(); reel_.chosen = id; }
                else if (choosing()) reel_.toggle(id);
                else if (!live_) reel_.chosen = reel_.picks().count(id) ? 0 : id;
                else if (const film::Piece* p = reel_.piece(id); p && id != reel_.chosen && p->kind != film::Sound) { reel_.chosen = id; begin(); }
                break;
            case Act::Tape: if (!live_) { reel_.chosen = 0; choosing_ = false; } break;
            case Act::Stage: if (fitting() && !reel_.playing()) break; if (reel_.playing()) reel_.play(S, false, t); else if (!live_) { const int64_t p = under(S, x, y); if (choosing()) { if (p) reel_.toggle(p); } else { reel_.chosen = reel_.picks().count(p) ? 0 : p; reveal(); if (deep()) { sheet_ = 0; strip_ = 0.f; single_ = sheetList(S).size() < 2; } } } break;
            default: break;
        }
    }

    /** Escolheu-se um formato de recorte, uma forma ou um modo de misturar. */
    void form(app::Session& S, int i) {
        const film::Piece* now = reel_.picked();
        if (!now) return;
        if (open_ == Open::Crop) {
            cut_ = i;
            const Box b = sightOf(S, *now).box;
            const film::Crop c = trims::framed(now->crop, trims::kCuts[i].ratio, b.w / b.h);
            if (c == now->crop) return;
            reel_.edit(S, [&](film::Film& f) { film::Piece* p = film::pieceOf(f, reel_.chosen); if (p) p->crop = c; return p != nullptr; });
            return;
        }
        reel_.edit(S, [&](film::Film& f) {
            film::Piece* p = film::pieceOf(f, reel_.chosen);
            if (!p) return false;
            if (open_ == Open::Blend) return std::exchange(p->mode, static_cast<int32_t>(i)) != i;
            if (open_ == Open::Speed) { film::Ramp to; to.kind = i; return std::exchange(p->ramp, to) != to; }
            if (open_ != Open::Fold && !p->mask.shape && i) { p->mask = {}; p->mask.w = p->mask.h = i == 5 ? 0.22f : 0.35f; }
            if (open_ == Open::Fold) { const film::Piece was = *p; warp::set(p->warp, warp::ready(i), fxTick(), fxNear()); return was.warp != p->warp; }
            return std::exchange(p->mask.shape, static_cast<int32_t>(i)) != i;
        });
    }
    /** O caixote destes painéis: volta tudo a como era. */
    void plain(app::Session& S) {
        cut_ = open_ == Open::Crop ? 0 : cut_; dot_ = -1;
        reel_.edit(S, [&](film::Film& f) {
            film::Piece* p = film::pieceOf(f, reel_.chosen);
            if (!p) return false;
            if (open_ == Open::Crop) return !std::exchange(p->crop, film::Crop{}).none();
            if (open_ == Open::Mask) return std::exchange(p->mask, film::Mask{}).shape != 0;
            if (open_ == Open::Fold) return !std::exchange(p->warp, warp::Warp{}).none();
            if (open_ == Open::Blend) return std::exchange(p->mode, 0) != 0;
            if (open_ == Open::Speed) { const bool bent = std::exchange(p->ramp, film::Ramp{}).kind != 0; return (p->speed != 1000 && film::setSpeed(f, p->id, 1000)) || bent; }
            return !std::exchange(p->grade.curves[static_cast<size_t>(channel_)], grade::Bend{}).empty();
        });
    }

    // ---------- pintar ----------
    /** À volta do pedaço escolhido, no filme, e as linhas do meio quando ele lá se agarra. */
    void frame(Painter& g, app::Session& S) const {
        const film::Piece* p = reel_.picked();
        if (!p || (reel_.playing() && mode_ != Mode::Take) || roams()) return;
        if (armed_ && live_) { const Box s = stage(); const Xform q = view(S); const Box in{q.ox, q.oy, static_cast<float>(screen(S).fw) * q.scale, static_cast<float>(screen(S).fh) * q.scale}; g.clip(Box{s.x - dp(3), s.y - dp(3), s.w + dp(6), s.h + dp(6)}); g.border(Box{in.x - dp(2), in.y - dp(2), in.w + dp(4), in.h + dp(4)}, 0.f, dp(2), kRecord); g.unclip(); }
        const float w = static_cast<float>(screen(S).fw), h = static_cast<float>(screen(S).fh);
        const Xform v = view(S);
        const Box s = stage();
        const float edge = dp(fitting() ? 9 : 2);  // as pegas das beiras veem-se inteiras
        g.clip(Box{s.x - edge, s.y - edge, s.w + 2 * edge, s.h + 2 * edge});
        for (const int64_t id : reel_.picks()) {
            const film::Piece* o = reel_.piece(id);
            if (!o || o->kind == film::Sound || eye() < o->start || eye() >= o->end()) continue;
            Bend deep;
            const bool in = seat::seenAt(reel_.film(), *o, eye(), w, h, &deep);
            const Xform home = film::placeAt(*o, eye(), w * 0.5f, h * 0.5f);
            const Xform X = o->kind == film::World ? v : v.after(film::lensAt(reel_.film(), o->depth, eye(), w * 0.5f, h * 0.5f)).after(film::placeAt(*o, eye(), w * 0.5f, h * 0.5f));
            if (id == reel_.chosen && fitting()) { fitted(g, S, *o); continue; }
            if (o->kind == film::Coat) continue;
            Box box{0, 0, w, h};
            if (o->kind == film::Video && o->video.w > 0 && o->video.h > 0) {  // só à volta da imagem: um vídeo cabe inteiro no quadro
                const float vw = static_cast<float>(o->video.w), vh = static_cast<float>(o->video.h), k = std::min(w / vw, h / vh);
                box = Box{(w - vw * k) * 0.5f, (h - vh * k) * 0.5f, vw * k, vh * k};
            }
            box = cropped(box, o->crop);
            if (Box z; photo_ && (o->kind == film::Animation || o->kind == film::Picture) && spotOf(S, o->source, &z)) {  // à volta da fotografia, e não da folha
                const float x0 = std::max(box.x, z.x), y0 = std::max(box.y, z.y), x1 = std::min(box.x + box.w, z.x + z.w), y1 = std::min(box.y + box.h, z.y + z.h);
                if (x1 > x0 && y1 > y0) box = Box{x0, y0, x1 - x0, y1 - y0};
            }
            if (o->kind == film::Text) {
                const text::Lines l = text::arrange(o->name, o->look, w, h);
                if (l.w <= 0.f) continue;
                const float m = l.size * 0.15f;
                box = Box{l.x - m, l.y, l.w + 2 * m, l.h};
            }
            const float at[8] = {box.x, box.y, box.x + box.w, box.y, box.x + box.w, box.y + box.h, box.x, box.y + box.h};
            float q[8];
            for (int i = 0; i < 4; ++i) {
                float *a = &q[2 * i], *b = &q[2 * i + 1];
                if (!in) { X.apply(at[2 * i], at[2 * i + 1], a, b); continue; }
                home.apply(at[2 * i], at[2 * i + 1], a, b); deep.apply(*a, *b, a, b); v.apply(*a, *b, a, b);
            }
            for (int i = 0; i < 4; ++i) { const int j = (i + 1) % 4; g.capsule(q[2 * i], q[2 * i + 1], q[2 * j], q[2 * j + 1], dp(1.5f), theme::kBlue); }
        }
        if (p->kind == film::Sound || eye() < p->start || eye() >= p->end()) { g.unclip(); return; }
        if (live_ && !onCamera() && p->kind != film::World) path(g, *p, v.after(lensOf(*p, eye(), w * 0.5f, h * 0.5f)), w * 0.5f, h * 0.5f);
        if (mode_ == Mode::Shape) {
            float ax, ay, bx, by;
            v.apply(0, 0, &ax, &ay); v.apply(w, h, &bx, &by);
            float mx, my, hx, hy;
            hub(S, &hx, &hy);
            v.apply(hx, hy, &mx, &my);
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
    // ---------- as camadas de uma fotografia ----------
    static constexpr float kPile = 58.f;
    /** A camada de baixo de todas, ou 0. */
    int64_t ground() const { const auto v = film::layers::list(reel_.film()); return v.empty() ? 0 : reel_.film().lanes[v.front()].pieces.front().id; }
    int placeOf(int64_t id) const { const auto v = film::layers::list(reel_.film()); for (size_t i = 0; i < v.size(); ++i) if (reel_.film().lanes[v[i]].pieces.front().id == id) return static_cast<int>(i); return -1; }
    /** A escolhida é a fotografia do fundo, que enche tudo? */
    bool beneathAll() const { const film::Piece* p = reel_.picked(); return photo_ && p && p->id == ground() && (p->kind == film::Animation || p->kind == film::Picture); }
    /** Os dedos aproximam a vista, em vez de levarem a camada? */
    bool roams() const { return photo_ && !fitting() && !live_ && (!reel_.picked() || (beneathAll() && !loose_) || reel_.picked()->kind == film::Coat); }
    void calm(const app::Session& S) {
        const field::Field now = screen(S);
        const film::Trimmed& c = reel_.film().cut;
        const float w = c.on ? c.w : static_cast<float>(now.fw), h = c.on ? c.h : static_cast<float>(now.fh);
        const Xform v = dark::fitted(stage(), w, h);
        dark_.loupe.settle(Box{v.ox, v.oy, w * v.scale, h * v.scale}, stage());
    }
    /** O meio do que se vê, no filme: é aí que uma camada se agarra. */
    void hub(const app::Session& S, float* x, float* y) const {
        const film::Trimmed& c = reel_.film().cut;
        *x = c.on ? c.x : static_cast<float>(screen(S).fw) * 0.5f; *y = c.on ? c.y : static_cast<float>(screen(S).fh) * 0.5f;
    }
    void back(app::Session& S, bool again) {
        if (dark_.on()) { if (again) dark_.redo(); else dark_.undo(); return; }
        if (again) reel_.redo(S); else reel_.undo(S);
        if (photo_ && !reel_.picked()) reel_.chosen = ground();
    }
    Box pileStrip() const { const Box p = panel(); return Box{p.x + dp(4), p.y + dp(3), p.w - dp(8), dp(kPile + 2)}; }
    Box pileBox(int i) const { const Box in = pileStrip(); return Box{in.x + static_cast<float>(i) * dp(kPile) - pile_, in.y, dp(kPile), in.h}; }
    float mostPile() const { return std::max(0.f, static_cast<float>(film::layers::list(reel_.film()).size()) * dp(kPile) - pileStrip().w); }
    /** Segurou-se numa camada: vai com o dedo para outro lugar da pilha. */
    void pluck(app::Session& S) { reel_.end(S, true); reel_.chosen = actId_; open_ = Open::None; mode_ = Mode::Order; roamed_ = true; }
    void sort() {
        const int64_t id = reel_.chosen;
        const int to = static_cast<int>(std::floor((fingers_.begin()->second.x - pileStrip().x + pile_) / dp(kPile)));
        reel_.preview([&](film::Film& f) { film::layers::move(f, id, to); return true; });
    }
    /** Onde está a fotografia da animação [source], no quadro dela. */
    static bool spotOf(app::Session& S, int64_t source, Box* out) {
        app::Session::Shot shot;
        if (!S.shotOf(source, &shot)) return false;
        const field::Field s = S.field();
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
        for (const float u : {0.f, shot.w}) for (const float v : {0.f, shot.h}) {
            float x, y;
            shot.to(u, v, &x, &y);
            x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y);
        }
        *out = Box{x0 - static_cast<float>(s.fx), y0 - static_cast<float>(s.fy), x1 - x0, y1 - y0};
        return true;
    }
    /** A miniatura de uma fotografia sem o papel à volta dela. Guarda-se: só se volta a fazer quando o desenho muda. */
    struct Face1 { uint32_t version = 0; int w = 0, h = 0; std::vector<uint8_t> px; };
    const Face1& bare(app::Session& S, int64_t source, int64_t drawing, const thumbs::Thumb& f) const {
        Face1& c = faces_[{drawing, f.w}];
        if (c.version == f.version && !c.px.empty()) return c;
        c.version = f.version; c.w = f.w; c.h = f.h; c.px = f.px;
        Box z;
        if (!spotOf(S, source, &z)) return c;
        const field::Field s = S.field();
        const auto cell = [](float v, int size, int n) { return v * static_cast<float>(n) / static_cast<float>(std::max(1, size)); };
        const int a = std::max(0, static_cast<int>(std::ceil(cell(z.x, s.fw, f.w)))), e = std::min(f.w, static_cast<int>(std::floor(cell(z.x + z.w, s.fw, f.w))));
        const int b = std::max(0, static_cast<int>(std::ceil(cell(z.y, s.fh, f.h)))), d = std::min(f.h, static_cast<int>(std::floor(cell(z.y + z.h, s.fh, f.h))));
        if (e - a < 2 || d - b < 2) return c;
        c.w = e - a; c.h = d - b;
        c.px.resize(static_cast<size_t>(c.w) * static_cast<size_t>(c.h) * 4);
        for (int y = 0; y < c.h; ++y) std::copy_n(&f.px[static_cast<size_t>((y + b) * f.w + a) * 4], static_cast<size_t>(c.w) * 4, &c.px[static_cast<size_t>(y * c.w) * 4]);
        return c;
    }
    mutable std::map<std::pair<int64_t, int>, Face1> faces_;
    /** A pilha das camadas, a de baixo à esquerda. */
    void pile(Painter& g, app::Session& S, const Face& face) const {
        const auto all = film::layers::list(reel_.film());
        const Box in = pileStrip();
        std::set<int64_t> now;
        for (size_t i = 0; i < all.size(); ++i) {
            const film::Lane& l = reel_.film().lanes[all[i]];
            const film::Piece& p = l.pieces.front();
            Box z = pileBox(static_cast<int>(i));
            const bool mine = p.id == reel_.chosen, held = mine && mode_ == Mode::Order;
            now.insert(p.id);
            if (z.x > in.x + in.w || z.x + z.w < in.x) continue;
            const Box b{z.x + dp(4), z.y + dp(4) - (held ? dp(3) : 0.f), z.w - dp(8), z.h - dp(8)};
            g.rrect(b, dp(5), theme::kTrack);
            if (p.kind == film::Coat) { g.rrect(b, dp(5), kCoat); spark(g, b.x + b.w * 0.5f, b.y + b.h * 0.5f, theme::kWhite); }
            else if (p.kind == film::Text) {
                g.rrect(b, dp(5), 0xFF33363Du);
                const uint32_t ink = 0xFF000000u | p.look.rgb;
                if (p.look.figure >= 0) shapes(g, b.x + b.w * 0.5f, b.y + b.h * 0.5f, ink);
                else { const float ts = std::min(dp(16), dp(16) * (b.w - dp(8)) / std::max(1.f, font_.width(p.name, dp(16)))); const bool fits = ts > dp(7); const std::string n = fits ? p.name : "T"; const float k = fits ? ts : dp(20); g.text(font_, n, b.x + (b.w - font_.width(n, k)) * 0.5f, b.y + b.h * 0.5f + k * 0.36f, k, ink); }
            } else {
                const pdoc::Animation* a = S.document().animation(p.source);
                if (const int64_t id = a ? faceOf(S.document(), *a, 0) : -1; id >= 0) if (const thumbs::Thumb& f = face(S, id); !f.empty) { const Face1& c = bare(S, p.source, id, f); g.cover(c.px, c.w, c.h, b, dp(5)); }
            }
            if (l.hidden) { g.rrect(b, dp(5), 0x99000000u); eye(g, b.x + b.w * 0.5f, b.y + b.h * 0.5f, theme::kWhite, true); }
            if (mine) g.border(b.inset(-dp(1.5f)), dp(6), dp(2.2f), held ? theme::kBlue : theme::kAccent);
        }
    }
    void eye(Painter& g, float x, float y, uint32_t c, bool shut) const {
        for (const float u : {-1.f, 1.f}) for (int i = 0; i < 8; ++i) {
            const float a = -1.f + 0.25f * static_cast<float>(i), b = a + 0.25f;
            g.line(x + dp(9) * a, y + u * dp(5.5f) * (1.f - a * a), x + dp(9) * b, y + u * dp(5.5f) * (1.f - b * b), dp(1.6f), c);
        }
        g.circle(x, y, dp(2.6f), c);
        if (shut) g.line(x - dp(7), y + dp(7), x + dp(7), y - dp(7), dp(1.9f), c);
    }
    void shapes(Painter& g, float cx, float cy, uint32_t c) const {  // um quadrado e uma roda
        g.border(Box{cx - dp(9), cy - dp(9), dp(12), dp(12)}, dp(2), dp(1.7f), c);
        g.circle(cx + dp(3.5f), cy + dp(3.5f), dp(5.5f), c);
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
        const std::set<int64_t> all = reel_.picks();
        for (size_t l = 0; l < f.lanes.size(); ++l) {
            const float y = rowY(rowOf(f, l));
            if (y + dp(kLine) < t.y || y > t.y + t.h) continue;
            g.rect(Box{t.x + dp(4), y, t.w - dp(8), dp(kLine)}, theme::kTrack);
            for (const film::Piece& p : f.lanes[l].pieces) {
                const Box b = boxFor(f, l, p);
                if (b.x > t.x + t.w || b.x + b.w < t.x) continue;
                piece(g, S, p, b, face, mode_ == Mode::Carry && all.count(p.id) ? 1 : 0);
                dots(g, S, p, b);
            }
            for (size_t i = 1; i < f.lanes[l].pieces.size(); ++i) {  // onde um pedaço passa para o seguinte
                const film::Piece& p = f.lanes[l].pieces[i];
                const Box b = jointBox(f, l, i, dp(15));
                if (b.w <= 0 || mode_ == Mode::Carry || mode_ == Mode::Trim || (p.joint == film::Straight && (reel_.chosen || reel_.playing()))) continue;
                const bool on = p.joint != film::Straight, open = open_ == Open::Joint && joint_ == p.id;
                g.rrect(b, dp(4), open ? theme::kBlue : on ? theme::kAccent : theme::kBar);
                g.border(b, dp(4), dp(1), 0xFF202226u);
                passage(g, p.joint, Box{b.x + dp(3), b.y + dp(4), b.w - dp(6), b.h - dp(8)}, open ? theme::kWhite : on ? theme::kDark : theme::kInk);
            }
        }
        if (lensRow()) {
            const film::Piece& c = f.camera;
            const Box b = lensBox();
            if (b.y + b.h > t.y && b.y < t.y + t.h) {
                g.rect(Box{t.x + dp(4), b.y, t.w - dp(8), b.h}, theme::kTrack);
                const float x0 = std::max(b.x, t.x + dp(4)), x1 = std::min(b.x + b.w, t.x + t.w - dp(4));
                if (x1 > x0) {
                    g.rect(Box{x0, b.y, x1 - x0, b.h}, theme::kBar);
                    if (x1 - x0 > dp(34)) glyph(g, Tool::Camera, Box{x0 + dp(4), b.y, dp(24), b.h}, dp(16), d_, theme::kSoft);
                    keys(g, c, b, onCamera());
                    if (onCamera()) g.border(b, 0.f, dp(2), theme::kBlue);
                }
            }
        }
        film::Where w;
        if ((reel_.playing() && mode_ != Mode::Take) || !film::find(f, reel_.chosen, &w)) return;
        const film::Piece& p = f.lanes[w.lane].pieces[w.at];
        const Box b = boxFor(f, w.lane, p);
        if (mode_ == Mode::Carry && !fingers_.empty()) {  // o que vai no dedo
            const Finger& q = fingers_.begin()->second;
            for (const auto& o : film::pick(f, all)) {
                const Box c{xOf(timeAt(q.x) - carry_ + o.second.start - p.start), q.y - dp(kLine) * 0.6f + static_cast<float>(rowOf(f, o.first) - rowOf(f, w.lane)) * dp(kRow), boxFor(f, o.first, o.second).w, dp(kLine)};
                piece(g, S, o.second, c, face, 0);
                dots(g, S, o.second, c);
                g.border(c, 0.f, dp(2), theme::kBlue);
            }
            return;
        }
        if (choosing() || all.size() > 1) {
            for (const auto& o : film::pick(f, all)) g.border(boxFor(f, o.first, o.second), 0.f, dp(2), theme::kBlue);
            return;
        }
        g.border(b, 0.f, dp(2), theme::kBlue);
        if (live_) { keys(g, p, b, true); return; }
        for (const float x : {b.x - dp(kGrip), b.x + b.w}) {  // as pegas, como as dos frames
            g.rrect(Box{x, b.y, dp(kGrip), b.h}, dp(5), theme::kBlue);
            for (int k = -1; k <= 1; k += 2) g.rrect(Box{x + dp(kGrip) * 0.5f + static_cast<float>(k) * dp(2) - dp(0.75f), b.y + b.h * 0.3f, dp(1.5f), b.h * 0.4f}, dp(0.75f), theme::kWhite);
        }
    }
    // ---------- as batidas ----------
    /** Os sons que se ouvem num pedaço, já no tempo do filme: um som, a voz de um vídeo, a música de uma animação. */
    sound::Tracks songs(const app::Session& S, const film::Piece& p) const { film::Film f; f.lanes.resize(1); f.lanes[0].pieces.push_back(p); return film::tracksOf(f, S.document()); }
    /** Põe-se a ouvir a música, se ainda não a ouviu. */
    void listen(const app::Session& S, int64_t blob) const {
        if (heard_.count(blob) || hearing_.count(blob)) return;
        const auto pcm = S.sound().pcm(blob);
        if (!pcm || pcm->state() != sound::Pcm::Open) return;  // ainda se está a abrir
        hearing_[blob] = std::async(std::launch::async, [pcm] { return beat::find(*pcm); });
    }
public:
    /** Onde calham no filme as do pedaço. */
    std::vector<int64_t> beatsOf(const app::Session& S, const film::Piece& p) const {
        std::vector<int64_t> out;
        if (!p.beats) return out;
        for (const auto& t : songs(S, p)) for (const pdoc::Clip& c : t.clips) {
            listen(S, c.blob);
            const auto v = heard_.find(c.blob);
            if (v == heard_.end()) continue;
            const int64_t until = c.from + film::toSource(c.length, c.speed);
            for (auto b = std::lower_bound(v->second.begin(), v->second.end(), c.from); b != v->second.end() && *b < until; ++b) out.push_back(c.start + film::toFilm(*b - c.from, c.speed));
        }
        std::sort(out.begin(), out.end());
        return out;
    }
private:
    std::vector<int64_t> beats(const app::Session& S, const film::Film& f, const std::set<int64_t>& but) const {
        std::vector<int64_t> out;
        for (const film::Lane& l : f.lanes) for (const film::Piece& p : l.pieces) if (p.beats && !but.count(p.id)) { const std::vector<int64_t> v = beatsOf(S, p); out.insert(out.end(), v.begin(), v.end()); }
        return out;
    }
    void dots(Painter& g, const app::Session& S, const film::Piece& p, const Box& b) const {
        if (!p.beats) return;
        const Box t = tape();
        float last = -1e9f;
        for (const int64_t at : beatsOf(S, p)) {
            const float x = b.x + static_cast<float>(static_cast<double>(at - p.start) * perSample());
            if (x < t.x || x > t.x + t.w || x - last < dp(5)) continue;  // muito juntas, vê-se uma sim e outra não
            last = x;
            g.circle(x, b.y + b.h - dp(5), dp(2.6f), 0x80000000u); g.circle(x, b.y + b.h - dp(5), dp(2.1f), 0xFFFFD23Fu);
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
            if (const auto pcm = S.sound().pcm(p.source, p.voice); pcm && pcm->ready() > 0) {
                const float step = dp(2), mid = b.y + b.h * 0.5f, tall = b.h * 0.5f - dp(2.5f);
                const double each = static_cast<double>(step) / per;
                for (int64_t k = std::max<int64_t>(0, static_cast<int64_t>((x0 - b.x) / step)); ; ++k) {
                    const float x = b.x + static_cast<float>(k) * step;
                    if (x >= x1) break;
                    const int64_t on = static_cast<int64_t>(static_cast<double>(k) * each), a = p.from + film::passed(p, on);
                    const float swell = (on < p.fadeIn ? static_cast<float>(on) / static_cast<float>(p.fadeIn) : 1.f) * (p.length - on < p.fadeOut ? std::max(0.f, static_cast<float>(p.length - on) / static_cast<float>(p.fadeOut)) : 1.f);  // vê-se o som a entrar e a sair
                    const float h = static_cast<float>(pcm->peak(a, std::max(a + 1, p.from + film::passed(p, on + static_cast<int64_t>(each))))) * swell * static_cast<float>(p.volume) / 100.f / 255.f, half = std::max(dp(0.5f), std::min(1.f, h) * tall);
                    g.rect(Box{x, mid - half, dp(1.3f), 2 * half}, 0xF0F1F2F5u);
                }
            }
            return;
        }
        if (p.kind == film::Text || p.kind == film::Coat) {
            const bool coat = p.kind == film::Coat;
            const float ts = dp(theme::kText), x = std::max(b.x, t.x) + dp(7);
            g.rect(Box{x0, b.y, x1 - x0, b.h}, coat ? kCoat : kWritten);
            const float y = std::max(t.y, b.y);
            if (x1 - x > dp(4)) {
                g.clip(Box{x, y, x1 - x - dp(4), std::min(t.y + t.h, b.y + b.h) - y});
                g.text(font_, coat ? std::string(tr("Camada de ajuste")) : p.look.figure >= 0 ? std::string(tr(figure::kNames[p.look.figure])) : p.name, x, b.y + b.h * 0.5f + ts * 0.36f, ts, theme::kWhite);
                g.clip(t);
            }
            if (b.w > dp(6)) g.border(b, 0.f, dp(1), theme::kCell);
            if (!p.move.empty() && !(live_ && p.id == reel_.chosen)) keys(g, p, b, false);
            return;
        }
        g.rect(Box{x0, b.y, x1 - x0, b.h}, theme::kWhite);
        if (p.kind == film::World) {
            const Box in{t.x, std::max(t.y, b.y), t.w, std::min(t.y + t.h, b.y + b.h) - std::max(t.y, b.y)};
            const auto ready = scenery::cabinet().look(p.source, nullptr);
            const float cell = std::max(dp(12), b.h * 16.f / 9.f);
            if (ready && in.h > 0) for (int64_t k = static_cast<int64_t>((x0 - b.x) / cell); b.x + static_cast<float>(k) * cell < x1; ++k) {
                const float x = b.x + static_cast<float>(k) * cell, l = std::max(x, x0);
                g.clip(Box{l, in.y, std::min(x + cell, x1) - l, in.h});
                g.thumbnail(ready->face, scenery::Ready::kFaceW, scenery::Ready::kFaceH, Box{x, b.y, cell, b.h}, 0.f);
            }
            g.clip(t);
            if (b.w > dp(6)) g.border(b, 0.f, dp(1), theme::kCell);
            if (!p.move.empty() && !(live_ && p.id == reel_.chosen)) keys(g, p, b, false);
            return;
        }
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
                const std::vector<uint8_t>* px = clip::stills().at(clip::booth().folder + clip::nameOf(p.source), film::microseconds(film::shownAt(p, std::min(at, p.end() - 1))), &w, &h);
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
    /** Um cubo, só com as arestas que se veem. */
    void cube(Painter& g, const Box& b, float s) const {
        const float cx = b.x + b.w * 0.5f, cy = b.y + b.h * 0.5f, r = s * 0.5f, k = r * 0.866f, w = dp(1.7f);
        const float at[6][2] = {{cx, cy - r}, {cx + k, cy - r * 0.5f}, {cx + k, cy + r * 0.5f}, {cx, cy + r}, {cx - k, cy + r * 0.5f}, {cx - k, cy - r * 0.5f}};
        for (int i = 0; i < 6; ++i) g.line(at[i][0], at[i][1], at[(i + 1) % 6][0], at[(i + 1) % 6][1], w, theme::kInk);
        for (const int i : {1, 3, 5}) g.line(cx, cy, at[i][0], at[i][1], w, theme::kInk);
    }
    void key(Painter& g, const app::Session& S, Act a) const {
        const Box whole = keyBox(S, a);
        if (whole.w <= 0) return;
        const bool named = edits_ && static_cast<int>(a) >= kFirstAction;
        const Box b = named ? Box{whole.x + (whole.w - dp(36)) * 0.5f, whole.y + dp(1), dp(36), dp(30)} : whole;
        const bool main = a == Act::Add, on = (static_cast<int>(open_) >= static_cast<int>(Open::Crop) && a == toolOf(open_)) || (a == Act::Fade && open_ == Open::Fade) || (a == Act::Filter && open_ == Open::Filter) || (a == Act::Adjust && open_ == Open::Adjust) || (a == Act::Effects && open_ == Open::Effects) || (a == Act::Enliven && open_ == Open::Lively) || (a == Act::Volume && open_ == Open::Volume) || (a == Act::Speed && open_ == Open::Speed) || (a == Act::Ease && open_ == Open::Ease) || a == Act::Done || (a == Act::Many && choosing()) || (a == Act::Group && reel_.grouped()) || (a == Act::Style && open_ == Open::Look) || (a == Act::Record && armed_) || (a == Act::Walk && walks_) || (a == Act::Depth && open_ == Open::Depth) || (a == Act::Carry && (what_ & 1)) || (a == Act::Grow && (what_ & 2)) || (a == Act::Turn && (what_ & 4)) || (a == Act::Mark && inside() && film::keyNear(*reel_.picked(), reel_.shown(), near_) >= 0);
        g.rrect(b, dp(theme::kKey), theme::kBar);
        if (main || on) g.rrect(b, dp(theme::kKey), main ? theme::kBlue : a == Act::Record ? kRecord : theme::kAccent);
        if (act_ == a && !fingers_.empty() && !roamed_) g.rrect(b, dp(theme::kKey), theme::kPress);
        const uint32_t c = !can(a) ? theme::kDim : main ? theme::kWhite : on ? theme::kDark : theme::kInk;
        if (a == Act::Depth) proMark(g, font_, b.x + b.w + dp(4), b.y + dp(2), d_);
        if (named) label(g, briefOf(a), whole, !can(a) ? theme::kDim : theme::kInk);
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
            case Act::Carry:  // quatro setas
                for (int k = 0; k < 4; ++k) {
                    const float u = k == 0 ? 1.f : k == 1 ? -1.f : 0.f, v = k == 2 ? 1.f : k == 3 ? -1.f : 0.f, x = cx + u * dp(9), y = cy + v * dp(9);
                    g.line(cx, cy, x, y, dp(1.5f), c);
                    g.line(x, y, x - u * dp(3) + v * dp(3), y - v * dp(3) + u * dp(3), dp(1.5f), c); g.line(x, y, x - u * dp(3) - v * dp(3), y - v * dp(3) - u * dp(3), dp(1.5f), c);
                }
                break;
            case Act::Grow:  // de pequeno a grande
                g.border(Box{cx - dp(8), cy - dp(1), dp(9), dp(9)}, dp(1), dp(1.5f), c);
                g.line(cx + dp(1), cy - dp(1), cx + dp(8), cy - dp(8), dp(1.5f), c);
                g.line(cx + dp(8), cy - dp(8), cx + dp(3), cy - dp(8), dp(1.5f), c); g.line(cx + dp(8), cy - dp(8), cx + dp(8), cy - dp(3), dp(1.5f), c);
                break;
            case Act::Turn: {
                const float r = dp(7.5f);
                for (int k = 0; k < 14; ++k) { const float u = 0.5f + 0.35f * static_cast<float>(k), v = u + 0.35f; g.line(cx + r * std::cos(u), cy + r * std::sin(u), cx + r * std::cos(v), cy + r * std::sin(v), dp(1.5f), c); }
                const float e = 0.5f + 0.35f * 14.f, x = cx + r * std::cos(e), y = cy + r * std::sin(e);
                g.line(x, y, x - dp(4.5f), y - dp(0.5f), dp(1.5f), c); g.line(x, y, x + dp(0.5f), y - dp(4.8f), dp(1.5f), c);
                break;
            }
            case Act::Filter: rings(g, cx, cy, c); break;
            case Act::Adjust: faders(g, cx, cy, c); break;
            case Act::Effects: spark(g, cx, cy, c); break;
            case Act::Enliven:  // um quadro que chega depressa
                g.border(Box{cx - dp(1), cy - dp(6.5f), dp(11), dp(13)}, dp(2.5f), w, c);
                for (int i = -1; i < 2; ++i) g.line(cx - dp(i ? 7 : 10), cy + dp(4.5f) * static_cast<float>(i), cx - dp(4), cy + dp(4.5f) * static_cast<float>(i), w, c);
                break;
            case Act::Crop:  // dois esquadros cruzados
                g.line(cx - dp(5), cy - dp(9), cx - dp(5), cy + dp(5), w, c); g.line(cx - dp(5), cy + dp(5), cx + dp(9), cy + dp(5), w, c);
                g.line(cx - dp(9), cy - dp(5), cx + dp(5), cy - dp(5), w, c); g.line(cx + dp(5), cy - dp(5), cx + dp(5), cy + dp(9), w, c);
                break;
            case Act::Walk:  // duas pegadas
                for (int k = 0; k < 2; ++k) { const float x = cx + dp(k ? 4.5f : -4.5f), y = cy + dp(k ? -3.5f : 3.5f); g.capsule(x, y - dp(3), x + dp(k ? -0.6f : 0.6f), y + dp(0.5f), dp(5.6f), c); g.circle(x + dp(k ? -0.8f : 0.8f), y + dp(5.2f), dp(2.2f), c); }
                break;
            case Act::Fold: {  // uma folha a ondular, com as linhas dela
                const auto wave = [&](float u) { return dp(2.6f) * std::sin(u * 6.2831853f); };
                for (int k = 0; k < 3; ++k) for (int i = 0; i < 10; ++i) { const float u0 = static_cast<float>(i) / 10.f, u1 = static_cast<float>(i + 1) / 10.f, y = cy + dp(7) * static_cast<float>(k - 1); g.capsule(cx + dp(20) * (u0 - 0.5f), y + wave(u0), cx + dp(20) * (u1 - 0.5f), y + wave(u1), dp(1.6f), c); }
                for (int k = 0; k < 3; ++k) { const float u = 0.5f * static_cast<float>(k), x = cx + dp(20) * (u - 0.5f); g.capsule(x, cy - dp(7) + wave(u), x, cy + dp(7) + wave(u), dp(1.6f), c); }
                break;
            }
            case Act::Mask: g.border(Box{cx - dp(9), cy - dp(8), dp(18), dp(16)}, dp(3), dp(1.5f), c); g.circle(cx, cy, dp(5), c); break;
            case Act::Flip: mirror(g, cx, cy, c); break;
            case Act::Curves: {
                g.border(Box{cx - dp(8.5f), cy - dp(8.5f), dp(17), dp(17)}, dp(2.5f), dp(1.3f), c);
                float lx = cx - dp(6), ly = cy + dp(6);
                for (int k = 1; k <= 10; ++k) { const float u = static_cast<float>(k) / 10.f, v = u * u * (3.f - 2.f * u), x = cx - dp(6) + dp(12) * u, y = cy + dp(6) - dp(12) * v; g.line(lx, ly, x, y, dp(1.6f), c); lx = x; ly = y; }
                break;
            }
            case Act::Blend: g.border(Box{cx - dp(9), cy - dp(6), dp(12), dp(12)}, dp(6), dp(1.5f), c); g.circle(cx + dp(3), cy, dp(6), (c & 0xFFFFFFu) | 0x99000000u); break;
            case Act::Freeze:  // um floco
                for (int k = 0; k < 3; ++k) { const float u = 1.0472f * static_cast<float>(k) + 0.5236f, x = std::cos(u), y = std::sin(u); g.line(cx - x * dp(9), cy - y * dp(9), cx + x * dp(9), cy + y * dp(9), dp(1.5f), c);
                    for (const float e : {-1.f, 1.f}) for (const float q : {-0.7f, 0.7f}) g.line(cx + e * x * dp(5.5f), cy + e * y * dp(5.5f), cx + e * dp(9) * std::cos(u + q * 0.55f), cy + e * dp(9) * std::sin(u + q * 0.55f), dp(1.3f), c); }
                break;
            case Act::Depth:  // três folhas, umas atrás das outras
                g.rrect(Box{cx - dp(9), cy - dp(1), dp(12), dp(9)}, dp(1.5f), c);
                g.line(cx - dp(5), cy - dp(4), cx + dp(6), cy - dp(4), dp(1.4f), c); g.line(cx + dp(6), cy - dp(4), cx + dp(6), cy + dp(4), dp(1.4f), c);
                g.line(cx - dp(1.5f), cy - dp(7.5f), cx + dp(9), cy - dp(7.5f), dp(1.4f), c); g.line(cx + dp(9), cy - dp(7.5f), cx + dp(9), cy + dp(0.5f), dp(1.4f), c);
                break;
            case Act::Prev: case Act::Next: {
                const float way = a == Act::Prev ? -1.f : 1.f, tip = cx + way * dp(8);
                moves::Bar::diamond(g, cx - way * dp(4), cy, dp(4.5f), c);
                g.line(tip - way * dp(4), cy - dp(4.5f), tip, cy, w, c);
                g.line(tip - way * dp(4), cy + dp(4.5f), tip, cy, w, c);
                break;
            }
            case Act::Write: { const float z = dp(19); g.text(font_, "T", cx - font_.width("T", z) * 0.5f, cy + z * 0.36f, z, c); g.line(cx + dp(8), cy - dp(7), cx + dp(8), cy + dp(7), dp(1.5f), c); break; }
            case Act::Style: { const float z = dp(16); g.text(font_, "Aa", cx - font_.width("Aa", z) * 0.5f, cy + dp(3), z, c); if (p) { g.rrect(Box{cx - dp(9), cy + dp(6.5f), dp(18), dp(4.5f)}, dp(2), 0xFF000000u | p->look.rgb); g.border(Box{cx - dp(9), cy + dp(6.5f), dp(18), dp(4.5f)}, dp(2), dp(0.8f), c); } break; }
            case Act::Many:  // um escolhido e outro por escolher
                g.rrect(Box{cx - dp(8.5f), cy - dp(7.5f), dp(11), dp(6.5f)}, dp(1.5f), c);
                g.border(Box{cx - dp(2.5f), cy + dp(1.5f), dp(11), dp(6.5f)}, dp(1.5f), dp(1.4f), c);
                g.line(cx + dp(5.5f), cy - dp(4.2f), cx + dp(10.5f), cy - dp(4.2f), dp(1.4f), c); g.line(cx + dp(8), cy - dp(6.7f), cx + dp(8), cy - dp(1.7f), dp(1.4f), c);
                break;
            case Act::Group:  // dois pedaços dentro da mesma moldura
                g.border(Box{cx - dp(9), cy - dp(8), dp(18), dp(16)}, dp(3), dp(1.4f), c);
                g.rrect(Box{cx - dp(6), cy - dp(5), dp(8), dp(4)}, dp(1), c); g.rrect(Box{cx - dp(2), cy + dp(1), dp(8), dp(4)}, dp(1), c);
                break;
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
            case Act::Rise: case Act::Sink: {  // o som a crescer, ou a morrer
                for (int k = 0; k < 5; ++k) { const float tall = dp(3.5f) + dp(3.4f) * static_cast<float>(a == Act::Rise ? k : 4 - k); g.rrect(Box{cx - dp(9.5f) + dp(4.2f) * static_cast<float>(k), cy + dp(8.5f) - tall, dp(2.4f), tall}, dp(1.2f), c); }
                break;
            }
            case Act::Volume: sign(g, p && p->volume == 0 ? Sign::Muted : Sign::Speaker, b, s, c); break;
            case Act::Speed: {  // um conta-quilómetros
                const float r = dp(8);
                for (int k = 0; k < 12; ++k) { const float u = 2.6f + 0.342f * static_cast<float>(k), v2 = u + 0.342f; g.line(cx + r * std::cos(u), cy + dp(1.5f) + r * std::sin(u), cx + r * std::cos(v2), cy + dp(1.5f) + r * std::sin(v2), dp(1.6f), c); }
                g.line(cx, cy + dp(1.5f), cx + dp(4), cy - dp(3), dp(1.8f), c);
                g.circle(cx, cy + dp(1.5f), dp(1.8f), c);
                break;
            }
            case Act::Beats: {  // a onda com um ponto em cada batida
                const uint32_t on = p && p->beats ? 0xFFFFD23Fu : c;
                for (int k = 0; k < 5; ++k) { const float tall = dp(k % 2 ? 5.f : 12.f), x = cx + dp(4.f) * static_cast<float>(k - 2); g.rrect(Box{x - dp(1.f), cy + dp(3) - tall * 0.5f, dp(2), tall}, dp(1), c); if (k % 2 == 0) g.circle(x, cy - dp(8), dp(1.9f), on); }
                break;
            }
            case Act::Vocal: mic(g, cx - dp(3), cy, c); for (const float k : {0.f, 1.f}) { const float h = dp(k > 0.f ? 7.f : 12.f), x = cx + dp(6.5f + 3.6f * k); g.rrect(Box{x - dp(1), cy - h * 0.5f, dp(2), h}, dp(1), c); } break;
            case Act::Voice:  // a nota a sair para baixo
                sign(g, Sign::Music, Box{b.x, b.y - dp(3), b.w, b.h}, dp(15), c);
                g.line(cx - dp(8), cy + dp(9), cx + dp(8), cy + dp(9), w, c);
                break;
            case Act::Reset: sign(g, Sign::Reset, b, s, c); break;
            case Act::Trash: sign(g, Sign::Trash, b, s, c); break;
            default: break;
        }
    }
    void mic(Painter& g, float x, float y, uint32_t c) const {
        g.rrect(Box{x - dp(3), y - dp(9), dp(6), dp(11)}, dp(3), c);
        for (int k = 0; k < 8; ++k) { const float a = 0.3927f * static_cast<float>(k), b = a + 0.3927f; g.line(x + dp(5.6f) * std::cos(a), y - dp(1) + dp(5.6f) * std::sin(a), x + dp(5.6f) * std::cos(b), y - dp(1) + dp(5.6f) * std::sin(b), dp(1.5f), c); }
        g.line(x, y + dp(4.6f), x, y + dp(8.5f), dp(1.5f), c); g.line(x - dp(3.5f), y + dp(8.5f), x + dp(3.5f), y + dp(8.5f), dp(1.5f), c);
    }
    /** O nome por baixo de um botão, sempre inteiro. */
    void label(Painter& g, const char* name, const Box& b, uint32_t c) const {
        const float ts = std::min(dp(9.f), dp(9.f) * (b.w - dp(3)) / std::max(1.f, font_.width(name, dp(9.f))));
        g.text(font_, name, b.x + (b.w - font_.width(name, ts)) * 0.5f, b.y + dp(41), ts, c);
    }
    static const char* titleOf(Act a) {
        if (a == Act::Shut) return "Voltar";
        if (const Family* f = family(a)) return f->name;
        switch (a) { case Act::Retouch: return "Retocar"; case Act::Slice: return "Cortar"; case Act::Eye: return "Ver"; case Act::Up: return "Subir"; case Act::Down: return "Descer"; case Act::Loose: return "Mover"; default: break; }
        for (const Gadget& t : kTools) if (t.act == a) return t.name;
        return "";
    }
    void tools(Painter& g, const app::Session& S) const {
        const std::vector<Act> v = row(S);
        for (size_t i = 0; i < v.size(); ++i) {
            if (static_cast<int>(v[i]) < kKeys) continue;  // esses já se pintaram (key)
            const struct { Act act; } t{v[i]};
            const Box z = cellBox(static_cast<int>(i), static_cast<int>(v.size())), b{z.x + (z.w - dp(36)) * 0.5f, z.y + dp(1), dp(36), dp(30)};
            const bool on = (t.act == Act::Loose && loose_) || (t.act == Act::Format && open_ == Open::Format) || (t.act == Act::Ground && open_ == Open::Ground), dim = (t.act == Act::Camera && reel_.length() < 1) || (t.act == Act::Up && placeOf(reel_.chosen) + 1 >= static_cast<int>(film::layers::list(reel_.film()).size())) || (t.act == Act::Down && placeOf(reel_.chosen) < 1);
            g.rrect(b, dp(theme::kKey), on ? theme::kAccent : theme::kBar);
            if (act_ == t.act && !fingers_.empty() && !roamed_) g.rrect(b, dp(theme::kKey), theme::kPress);
            const uint32_t c = on ? theme::kDark : dim ? theme::kDim : theme::kInk;
            const float cx = b.x + b.w * 0.5f, cy = b.y + b.h * 0.5f, s = dp(18);
            switch (t.act) {
                case Act::Words: g.text(font_, "T", cx - font_.width("T", dp(19)) * 0.5f, cy + dp(7), dp(19), c); break;
                case Act::Sound: case Act::Audio: sign(g, Sign::Music, b, s, c); break;
                case Act::Mic: mic(g, cx, cy, c); break;
                case Act::Foley: for (int k = 0; k < 6; ++k) g.rrect(Box{cx + dp(6.2f) * static_cast<float>(k % 3 - 1) - dp(2.5f), cy + dp(k < 3 ? -6.f : 0.8f), dp(5), dp(5)}, dp(1.3f), c); break;  // as teclas
                case Act::Over:  // uma imagem por cima de outra
                    g.border(Box{cx - dp(9), cy - dp(8), dp(14), dp(11)}, dp(2), dp(1.5f), c);
                    g.rrect(Box{cx - dp(2), cy - dp(1), dp(11), dp(9)}, dp(2), c);
                    break;
                case Act::Format:  // os cantos de um quadro
                    for (const float u : {-1.f, 1.f}) for (const float v : {-1.f, 1.f}) {
                        const float x = cx + u * dp(8), y = cy + v * dp(7);
                        g.line(x, y, x - u * dp(5), y, dp(1.7f), c); g.line(x, y, x, y - v * dp(5), dp(1.7f), c);
                    }
                    break;
                case Act::Ground: sign(g, Sign::Bucket, b, s, c); break;
                case Act::Shape: shapes(g, cx, cy, c); break;
                case Act::Retouch:  // um penso
                    g.capsule(cx - dp(5.5f), cy + dp(5.5f), cx + dp(5.5f), cy - dp(5.5f), dp(8.5f), c);
                    for (const float u : {-1.f, 1.f}) for (const float v : {-1.f, 1.f}) g.circle(cx + u * dp(1.6f), cy + v * dp(1.6f), dp(0.9f), on ? theme::kAccent : theme::kBar);
                    break;
                case Act::Slice:
                    g.line(cx - dp(5), cy - dp(9), cx - dp(5), cy + dp(5), dp(1.8f), c); g.line(cx - dp(5), cy + dp(5), cx + dp(9), cy + dp(5), dp(1.8f), c);
                    g.line(cx - dp(9), cy - dp(5), cx + dp(5), cy - dp(5), dp(1.8f), c); g.line(cx + dp(5), cy - dp(5), cx + dp(5), cy + dp(9), dp(1.8f), c);
                    break;
                case Act::Eye: eye(g, cx, cy, c, film::layers::hidden(reel_.film(), reel_.chosen)); break;
                case Act::Up: case Act::Down: { const float u = t.act == Act::Up ? -1.f : 1.f; g.line(cx, cy - u * dp(7), cx, cy + u * dp(7), dp(1.8f), c); g.line(cx, cy + u * dp(7), cx - dp(5), cy + u * dp(2), dp(1.8f), c); g.line(cx, cy + u * dp(7), cx + dp(5), cy + u * dp(2), dp(1.8f), c); break; }
                case Act::Loose:
                    for (int k = 0; k < 4; ++k) {
                        const float u = k == 0 ? 1.f : k == 1 ? -1.f : 0.f, v = k == 2 ? 1.f : k == 3 ? -1.f : 0.f, x = cx + u * dp(9), y = cy + v * dp(9);
                        g.line(cx, cy, x, y, dp(1.5f), c);
                        g.line(x, y, x - u * dp(3) + v * dp(3), y - v * dp(3) + u * dp(3), dp(1.5f), c); g.line(x, y, x - u * dp(3) - v * dp(3), y - v * dp(3) - u * dp(3), dp(1.5f), c);
                    }
                    break;
                case Act::Outline: g.border(Box{cx - dp(7), cy - dp(7), dp(14), dp(14)}, dp(1), dp(1.5f), c); for (const float u : {-1.f, 1.f}) for (const float v : {-1.f, 1.f}) g.circle(cx + u * dp(7), cy + v * dp(7), dp(2.6f), c); break;
                case Act::Stack:  // três folhas em pilha
                    for (int k = 0; k < 3; ++k) { const float y = cy + dp(4.5f) * static_cast<float>(1 - k); std::vector<float> q{4.f, cx - dp(9), y, cx, y - dp(4.5f), cx + dp(9), y, cx, y + dp(4.5f)}; if (k == 2) g.polys(q, c); else { g.line(cx - dp(9), y, cx, y + dp(4.5f), dp(1.5f), c); g.line(cx, y + dp(4.5f), cx + dp(9), y, dp(1.5f), c); } }
                    break;
                case Act::Coat: spark(g, cx, cy - dp(2), c); g.line(cx - dp(8), cy + dp(8), cx + dp(8), cy + dp(8), dp(1.8f), c); break;
                case Act::New: glyph(g, Tool::Brush, b, s, d_, c); break;
                case Act::List: sign(g, Sign::Many, b, s, c); break;
                case Act::World: cube(g, b, s); break;
                case Act::Shut: g.line(cx + dp(3), cy - dp(6), cx - dp(3), cy, dp(1.8f), c); g.line(cx - dp(3), cy, cx + dp(3), cy + dp(6), dp(1.8f), c); break;
                case Act::Sounds: sign(g, Sign::Speaker, b, s, c); break;
                case Act::Tints:
                    if (!photo_) { rings(g, cx, cy, c); break; }
                    g.border(Box{cx - dp(8.5f), cy - dp(8.5f), dp(17), dp(17)}, dp(8.5f), dp(1.7f), c);  // meia roda cheia: aqui os filtros já têm os três círculos
                    for (float y = -6.5f; y <= 6.5f; y += 0.5f) { const float w = std::sqrt(46.f - y * y); g.rect(Box{cx, cy + dp(y), dp(w), dp(0.55f)}, c); }
                    break;
                case Act::Motions:
                    moves::Bar::diamond(g, cx - dp(6), cy + dp(5), dp(3.6f), c); moves::Bar::diamond(g, cx + dp(6), cy - dp(5), dp(3.6f), c);
                    for (int k = -1; k <= 1; ++k) g.circle(cx + static_cast<float>(k) * dp(2.6f), cy - static_cast<float>(k) * dp(2.2f), dp(0.9f), c);
                    break;
                case Act::Others: for (const float u : {-1.f, 0.f, 1.f}) g.circle(cx + u * dp(6), cy, dp(2), c); break;
                case Act::Canvas:
                    g.border(Box{cx - dp(9), cy - dp(7), dp(18), dp(14)}, dp(2.5f), dp(1.6f), c);
                    g.line(cx - dp(5), cy + dp(3), cx - dp(1), cy - dp(1), dp(1.5f), c); g.line(cx - dp(1), cy - dp(1), cx + dp(5), cy + dp(3), dp(1.5f), c);
                    break;
                case Act::Kinds: glyph(g, Tool::Brush, b, s, d_, c); break;
                default: glyph(g, Tool::Camera, b, s, d_, c); break;
            }
            if (t.act == Act::World || t.act == Act::Mic) proMark(g, font_, b.x + b.w + dp(4), b.y + dp(2), d_);
            label(g, tr(titleOf(t.act)), z, dim ? theme::kDim : theme::kInk);
        }
    }
    /** Ainda não há nada: diz-se por onde começar. */
    void empty(Painter& g) const {
        const Box s = stage();
        const char* n = tr(photo_ ? "Toca em + para juntar uma foto" : "Toca em + para juntar vídeos e fotos");
        const float ts = std::min(dp(13), dp(13) * (s.w - dp(16)) / std::max(1.f, font_.width(n, dp(13))));
        g.text(font_, n, s.x + (s.w - font_.width(n, ts)) * 0.5f, s.y + s.h * 0.5f + ts * 0.36f, ts, 0xFFB9BDC6u);
    }
    void ratios(Painter& g) const {
        const int now = film::ratioOf(reel_.film());
        for (int i = 0; i < film::kRatioCount; ++i) {
            const Box z = ratioBox(i), b{z.x + dp(2), z.y, z.w - dp(4), z.h};
            const bool on = i == now;
            g.rrect(b, dp(theme::kKey), on ? theme::kAccent : theme::kTint);
            if (act_ == Act::Ratio && actId_ == i && !fingers_.empty()) g.rrect(b, dp(theme::kKey), theme::kPress);
            const uint32_t c = on ? theme::kDark : theme::kInk;
            const film::Ratio r = film::kRatios[i];
            const float w = r.w ? static_cast<float>(r.w) : 1.3f, h = r.h ? static_cast<float>(r.h) : 1.f, k = dp(24) / std::max(w, h);
            const Box in{b.x + (b.w - w * k) * 0.5f, b.y + dp(7) + (dp(24) - h * k) * 0.5f, w * k, h * k};
            if (i) g.border(in, dp(2), dp(1.6f), c); else g.rrect(in, dp(2), c);
            const std::string n = i ? std::to_string(r.w) + ":" + std::to_string(r.h) : tr("Original");
            const float ts = std::min(dp(11), dp(11) * (b.w - dp(4)) / std::max(1.f, font_.width(n, dp(11))));
            g.text(font_, n, b.x + (b.w - font_.width(n, ts)) * 0.5f, b.y + dp(49), ts, c);
        }
    }
    void shades(Painter& g) const {
        for (int i = 0; i < kShades; ++i) {
            const Box b = shadeBox(i);
            const float r = std::min(dp(14), b.w * 0.5f - dp(4)), x = b.x + b.w * 0.5f, y = b.y + b.h * 0.5f;
            if (static_cast<int32_t>(shadeAt(i)) == reel_.film().back) g.circle(x, y, r + dp(3), theme::kAccent);
            g.circle(x, y, r + dp(1), theme::kSoft);
            g.circle(x, y, r, 0xFF000000u | shadeAt(i));
        }
    }
    void slider(Painter& g, const Back& card) const {
        const film::Piece* p = subject();
        if (!p) return;
        const bool fade = open_ == Open::Fade;
        const Box b = sliderBox();
        if (!below()) card(g, b, dp(theme::kPanel));
        if (open_ == Open::Depth) {  // o meio é o plano da câmara
            const float x = b.x + sliderLeft(), w = b.w - sliderLeft() - sliderRight(), y = b.y + b.h * 0.5f, ts = dp(theme::kText), mid = x + w * 0.5f;
            const float at = mid + w * 0.5f * static_cast<float>(sheet_ ? film::depthOf(*p, sheet_) : p->depth) / 100.f;
            g.text(font_, tr("Perto"), b.x + dp(16), y + ts * 0.36f, ts, theme::kInk);
            g.text(font_, tr("Longe"), x + w + dp(16), y + ts * 0.36f, ts, theme::kInk);
            g.rrect(Box{x, y - dp(2), w, dp(4)}, dp(2), theme::kTintOn);
            g.rrect(Box{std::min(mid, at), y - dp(2), std::fabs(at - mid), dp(4)}, dp(2), theme::kBlue);
            g.rrect(Box{mid - dp(1), y - dp(6), dp(2), dp(12)}, dp(1), theme::kSoft);
            g.circle(at, y, dp(8), theme::kStrong);
            if (solid()) {
                const Box k = seatBox();
                g.rrect(k, dp(theme::kKey), p->seat.on ? theme::kAccent : theme::kTint);
                if (act_ == Act::Seat && !fingers_.empty() && !roamed_) g.rrect(k, dp(theme::kKey), theme::kPress);
                const uint32_t ink = p->seat.on ? theme::kDark : theme::kInk;  // uma folha de pé dentro de um canto
                const float cx = k.x + k.w * 0.5f, cy = k.y + k.h * 0.5f, e = dp(1.5f);
                g.line(cx - dp(11), cy + dp(9), cx - dp(4), cy + dp(3), e, ink); g.line(cx - dp(4), cy + dp(3), cx + dp(11), cy + dp(3), e, ink); g.line(cx - dp(4), cy + dp(3), cx - dp(4), cy - dp(10), e, ink);
                g.rrect(Box{cx, cy - dp(6), dp(7), dp(13)}, dp(1.5f), ink);
            }
            return;
        }
        if (shelved()) { dials(g, b); return; }
        if (dyeing()) {
            const bool both = open_ == Open::Adjust && !grade::oneWay(knob_);
            const int v = open_ == Open::Speed ? speedAt(p->speed) : open_ == Open::Filter ? p->grade.strength : open_ == Open::Mask ? p->mask.soft : open_ == Open::Blend ? p->opacity : p->grade.v[static_cast<size_t>(knob_)];
            const char* says = open_ == Open::Mask ? tr("Suavizar") : open_ == Open::Blend ? tr("Opacidade") : open_ == Open::Speed ? tr("Velocidade") : nullptr;
            if (says) g.text(font_, says, b.x + dp(12), b.y + b.h * 0.5f + dp(theme::kText) * 0.36f, dp(theme::kText), theme::kInk);
            const float x = b.x + sliderLeft(), w = b.w - sliderLeft() - sliderRight(), y = b.y + b.h * 0.5f, ts = dp(theme::kText), from = both ? x + w * 0.5f : x;
            const float at = both ? from + w * static_cast<float>(v) / 200.f : x + w * static_cast<float>(v) / (open_ == Open::Speed ? 200.f : 100.f);
            g.rrect(Box{x, y - dp(2), w, dp(4)}, dp(2), theme::kTintOn);
            g.rrect(Box{std::min(from, at), y - dp(2), std::fabs(at - from), dp(4)}, dp(2), theme::kBlue);
            if (both) g.rrect(Box{from - dp(1), y - dp(6), dp(2), dp(12)}, dp(1), theme::kSoft);
            g.circle(at, y, dp(8), theme::kStrong);
            const std::string n = open_ == Open::Speed ? times(p->speed) : open_ != Open::Adjust ? std::to_string(v) + "%" : (v > 0 && both ? "+" : "") + std::to_string(v);
            g.text(font_, n, b.x + b.w - dp(14) - font_.width(n, ts), y + ts * 0.36f, ts, theme::kInk);
            return;
        }
        const bool soft = open_ == Open::Soft;
        const int v = soft ? static_cast<int>(std::lround(soft_ * 100.f)) : fade && live_ ? static_cast<int>(std::lround(film::poseAt(*p, eye()).alpha * 100.f)) : fade ? p->opacity : rising() ? riseAt(*p, open_ == Open::Rise ? p->fadeIn : p->fadeOut) : p->volume;
        const float x = b.x + sliderLeft(), w = b.w - sliderLeft() - dp(64), y = b.y + b.h * 0.5f, at = x + w * static_cast<float>(v) / (open_ == Open::Volume ? 200.f : 100.f), ts = dp(theme::kText);
        if (soft) g.text(font_, tr("Suavizar"), b.x + dp(16), y + ts * 0.36f, ts, theme::kInk);
        g.rrect(Box{x, y - dp(2), w, dp(4)}, dp(2), theme::kTintOn);
        g.rrect(Box{x, y - dp(2), at - x, dp(4)}, dp(2), theme::kBlue);
        g.circle(at, y, dp(8), theme::kStrong);
        const std::string n = rising() ? seconds(open_ == Open::Rise ? p->fadeIn : p->fadeOut) : std::to_string(v) + "%";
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
            const Act a = open_ == Open::Menu ? adding()[static_cast<size_t>(i)] : Act::Row;
            if (act_ == a && !fingers_.empty() && !roamed_ && (a != Act::Row || actId_ == i)) g.rrect(r, dp(theme::kKey), theme::kPress);
            const float mid = r.y + r.h * 0.5f + ts * 0.36f;
            if (open_ == Open::Menu) {
                static constexpr const char* kNames[] = {"Nova animação", "Animações", "Texto", "Imagem ou vídeo", "Cenário 3D", "Som", "Câmara do filme"};
                const Box k{r.x + dp(6), r.y, dp(32), r.h};
                if (a == Act::Shape) { shapes(g, k.x + k.w * 0.5f, k.y + k.h * 0.5f, theme::kInk); g.text(font_, tr("Formas"), r.x + dp(48), mid, ts, theme::kInk); continue; }
                if (a == Act::Coat) { spark(g, k.x + k.w * 0.5f, k.y + k.h * 0.5f, theme::kInk); g.text(font_, tr("Camada de ajuste"), r.x + dp(48), mid, ts, theme::kInk); continue; }
                const int n = static_cast<int>(a) - static_cast<int>(Act::New);
                if (n == 0) glyph(g, Tool::Brush, k, dp(18), d_, theme::kInk);
                else if (n == 1) sign(g, Sign::Many, k, dp(18), theme::kInk);
                else if (n == 2) g.text(font_, "T", k.x + (k.w - font_.width("T", dp(19))) * 0.5f, k.y + k.h * 0.5f + dp(7), dp(19), theme::kInk);
                else if (n == 4) cube(g, k, dp(18));
                else if (n == 6) glyph(g, Tool::Camera, k, dp(18), d_, theme::kInk);
                else sign(g, n == 3 ? Sign::Picture : Sign::Music, k, dp(18), theme::kInk);
                g.text(font_, tr(photo_ && n == 3 ? "Imagem" : kNames[n]), r.x + dp(48), mid, ts, theme::kInk);
                if (n == 4) proMark(g, font_, r.x + r.w - dp(8), r.y + r.h * 0.5f, d_);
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

    // ---------- cor ----------
    bool dyeing() const { return open_ == Open::Filter || open_ == Open::Adjust || open_ == Open::Curves || open_ == Open::Blend || open_ == Open::Speed || fitting() || shelved(); }
    /** Os painéis em que os dedos mexem na forma, em cima do filme. */
    bool fitting() const { return open_ == Open::Crop || open_ == Open::Mask || open_ == Open::Fold; }
    static Act toolOf(Open o) {
        switch (o) {
            case Open::Effects: return Act::Effects;
            case Open::Lively: return Act::Enliven;
            case Open::Crop: return Act::Crop;
            case Open::Mask: return Act::Mask;
            case Open::Curves: return Act::Curves;
            case Open::Blend: return Act::Blend;
            case Open::Fold: return Act::Fold;
            case Open::Speed: return Act::Speed;
            case Open::Rise: return Act::Rise;
            case Open::Sink: return Act::Sink;
            case Open::Dress: return Act::Style;
            case Open::Adjust: return Act::Adjust;
            default: return Act::Filter;
        }
    }
    /** Painéis com famílias em cima, miniaturas ao meio e um cursor em baixo. */
    bool shelved() const { return open_ == Open::Effects || open_ == Open::Dress || showing(); }
    /** Os que mostram as miniaturas a mexer: as passagens e as animações. */
    bool showing() const { return open_ == Open::Joint || open_ == Open::Lively; }
    /** O pedaço de que o painel trata. */
    const film::Piece* subject() const { return open_ == Open::Joint ? reel_.piece(joint_) : reel_.picked(); }
    bool joined() const { film::Where w; if (!film::find(reel_.film(), joint_, &w) || w.at < 1) return false; const auto& v = reel_.film().lanes[w.lane].pieces; return v[w.at - 1].end() == v[w.at].start; }
    void show(Open what) {
        const bool fresh = open_ != what;
        open_ = what;
        const film::Piece *p = reel_.picked(), *p0 = subject();
        if (what == Open::Effects) {
            if (fresh) {
                tab_ = p && !p->effects.empty() ? 0 : tab_ > 0 ? tab_ : 1;
                worn_ = p && !p->effects.empty() ? 0 : -1; dial_ = 0;
                if (p && !film::holds(*p, reel_.needle())) reel_.seek(p->start);  // sem o pedaço à vista não se via nada mudar
            }
            const Box in = tabStrip(), b = tabBox(tab_);
            tabs_ = std::max(0.f, std::min(mostTabs(), std::max(tabs_ + b.x + b.w - in.x - in.w, std::min(tabs_ + b.x - in.x, tabs_))));
            strip_ = 0.f;
            for (int i = 0; i < picks(); ++i) if (const fx::Effect* e = effect(); e && kindOf(i) == e->kind) { const Box q = pickBox(i), k = pickStrip(); strip_ = std::max(0.f, std::min(mostPicks(), q.x + q.w * 0.5f - k.x - k.w * 0.5f)); break; }
            return;
        }
        if (what == Open::Dress) {
            if (fresh) { dial_ = 0; tab_ = 0; tabs_ = 0.f; if (p && !film::holds(*p, reel_.needle())) reel_.seek(p->start); }
            const Box in = tabStrip(), b = tabBox(tab_);
            tabs_ = std::max(0.f, std::min(mostTabs(), std::max(tabs_ + b.x + b.w - in.x - in.w, std::min(tabs_ + b.x - in.x, tabs_))));
            strip_ = 0.f;
            for (int i = 0; p && i < picks(); ++i) if (dressOn(p->look, i)) { const Box q = pickBox(i), k = pickStrip(); strip_ = std::max(0.f, std::min(mostPicks(), q.x + q.w * 0.5f - k.x - k.w * 0.5f)); break; }
            return;
        }
        if (showing()) {
            if (fresh) { dial_ = 0; tabs_ = 0.f; tab_ = what == Open::Joint && p0 ? film::kJointList[p0->joint].group : what == Open::Lively && p && !p->lively.come ? p->lively.go ? 1 : p->lively.loop ? 2 : 0 : 0; }
            strip_ = 0.f;
            for (int i = 0; i < picks(); ++i) if (choiceAt(i) == choice()) { const Box q = pickBox(i), k = pickStrip(); strip_ = std::max(0.f, std::min(mostPicks(), q.x + q.w * 0.5f - k.x - k.w * 0.5f)); break; }
            if (fresh && what == Open::Lively && p && !film::holds(*p, reel_.needle())) reel_.seek(p->start);
            return;
        }
        if (fresh && p && (fitting() || what == Open::Curves || what == Open::Blend) && !film::holds(*p, reel_.needle())) reel_.seek(p->start);
        if (fresh) { cut_ = 0; dot_ = -1; }
        strip_ = 0.f;
        if (what == Open::Curves) return;
        const Box in = pickStrip(), b = pickBox(what == Open::Filter ? (p ? p->grade.look : 0) : what == Open::Mask ? (p ? p->mask.shape : 0) : what == Open::Fold ? 0 : what == Open::Blend ? (p ? p->mode : 0) : what == Open::Speed ? (p ? p->ramp.kind : 0) : what == Open::Crop ? cut_ : knob_);  // o que está posto fica à vista
        strip_ = std::max(0.f, std::min(mostPicks(), b.x + b.w * 0.5f - in.x - in.w * 0.5f));
    }
    /** Os filtros; ou os ajustes e, no fim, repô-los. */
    int picks() const { if (open_ == Open::Dress) return dressPicks(); if (showing()) return choices(); return open_ == Open::Effects ? (tab_ > 0 ? static_cast<int>(shelf(tab_ - 1).size()) : reel_.picked() ? static_cast<int>(reel_.picked()->effects.size()) : 0) : open_ == Open::Filter ? grade::kLookCount : open_ == Open::Crop ? trims::kCutCount : open_ == Open::Speed ? film::kRampCount : open_ == Open::Mask ? film::kMasks : open_ == Open::Fold ? warp::kReadyCount : open_ == Open::Blend ? style::kModes : open_ == Open::Curves ? 0 : grade::kKnobs + 1; }
    /** O que o painel usa, ao meio dele: com muitas faixas ele é mais alto do que é preciso. */
    float dyeTall() const { return std::min(panel().h, dp(open_ == Open::Effects || open_ == Open::Curves ? kFxTall : shelved() ? kShowTall : 132.f)); }
    float dyeTop() const { return std::round((panel().h - dyeTall()) * 0.5f); }
    Box pickStrip() const { const Box p = panel(); if (shelved()) return Box{p.x + dp(6), p.y + dyeTop() + dp(30), p.w - dp(62), dp(64)}; return Box{p.x + dp(6), p.y + dyeTop() + dp(5), p.w - dp(62), dyeTall() - dp(48)}; }
    float mostPicks() const { return std::max(0.f, static_cast<float>(picks()) * dp(66) - pickStrip().w); }
    Box pickBox(int i) const {
        const Box in = pickStrip();
        const float all = static_cast<float>(picks()) * dp(66);
        return Box{(all > in.w ? in.x - strip_ : std::round(in.x + (in.w - all) * 0.5f)) + static_cast<float>(i) * dp(66), in.y, dp(66), in.h};
    }
    Box sideBox(int i) const { const Box p = panel(), r = readyBox(); const float each = std::min(dp(48), (p.h - dp(32)) * 0.5f); return Box{r.x, r.y + r.h + static_cast<float>(i) * each, r.w, each}; }
    /** Três círculos a sobrepor-se. */
    void rings(Painter& g, float x, float y, uint32_t c) const {
        for (int i = 0; i < 3; ++i) { const float u = 6.2832f * static_cast<float>(i) / 3.f - 1.5708f, a = x + dp(4) * std::cos(u), b = y + dp(0.8f) + dp(4) * std::sin(u); g.border(Box{a - dp(5.2f), b - dp(5.2f), dp(10.4f), dp(10.4f)}, dp(5.2f), dp(1.4f), c); }
        g.circle(x, y + dp(0.8f), dp(1.6f), c);
    }
    /** Duas metades iguais, uma de cada lado de um espelho. */
    void mirror(Painter& g, float x, float y, uint32_t c) const {
        for (int i = -1; i < 2; ++i) g.line(x, y + dp(6) * static_cast<float>(i) - dp(1.8f), x, y + dp(6) * static_cast<float>(i) + dp(1.8f), dp(1.4f), c);
        for (const float u : {-1.f, 1.f}) {
            const float a = x + u * dp(3), b = x + u * dp(10);
            g.line(a, y - dp(6), a, y + dp(6), dp(1.5f), c); g.line(a, y + dp(6), b, y + dp(6), dp(1.5f), c); g.line(b, y + dp(6), a, y - dp(6), dp(1.5f), c);
        }
    }
    /** Três cursores. */
    void faders(Painter& g, float x, float y, uint32_t c) const {
        static constexpr float kAt[] = {4.f, -4.f, 1.f};
        for (int i = 0; i < 3; ++i) { const float v = y + dp(5.5f) * static_cast<float>(i - 1); g.line(x - dp(8.5f), v, x + dp(8.5f), v, dp(1.5f), c); g.circle(x + dp(kAt[i]), v, dp(2.7f), c); }
    }
    /** A imagem a encher [cw] x [ch], cortada ao meio e sobre branco. */
    static std::vector<uint8_t> filled(const std::vector<uint8_t>& px, int w, int h, int cw, int ch) {
        std::vector<uint8_t> out(static_cast<size_t>(cw) * static_cast<size_t>(ch) * 4, 255);
        const float k = std::min(static_cast<float>(w) / static_cast<float>(cw), static_cast<float>(h) / static_cast<float>(ch));
        const int taps = std::max(1, static_cast<int>(std::ceil(k)));  // a encolher, a média do que cabe em cada ponto
        const float ox = (static_cast<float>(w) - static_cast<float>(cw) * k) * 0.5f, oy = (static_cast<float>(h) - static_cast<float>(ch) * k) * 0.5f;
        for (int y = 0; y < ch; ++y) for (int x = 0; x < cw; ++x) {
            float sum[3] = {};
            for (int q = 0; q < taps * taps; ++q) {
                const float fx = (static_cast<float>(q % taps) + 0.5f) / static_cast<float>(taps), fy = (static_cast<float>(q / taps) + 0.5f) / static_cast<float>(taps);
                const float u = std::max(0.f, ox + (static_cast<float>(x) + fx) * k - 0.5f), v = std::max(0.f, oy + (static_cast<float>(y) + fy) * k - 0.5f);
                const int i = std::min(w - 1, static_cast<int>(u)), j = std::min(h - 1, static_cast<int>(v)), i1 = std::min(w - 1, i + 1), j1 = std::min(h - 1, j + 1);
                const float a = u - static_cast<float>(i), b = v - static_cast<float>(j);
                const auto at = [&](int m, int n, int c) { const uint8_t* o = &px[(static_cast<size_t>(n) * static_cast<size_t>(w) + static_cast<size_t>(m)) * 4]; return 255.f + (static_cast<float>(o[c]) - 255.f) * static_cast<float>(o[3]) / 255.f; };
                for (int c = 0; c < 3; ++c) sum[c] += (at(i, j, c) * (1.f - a) + at(i1, j, c) * a) * (1.f - b) + (at(i, j1, c) * (1.f - a) + at(i1, j1, c) * a) * b;
            }
            for (int c = 0; c < 3; ++c) out[(static_cast<size_t>(y) * static_cast<size_t>(cw) + static_cast<size_t>(x)) * 4 + static_cast<size_t>(c)] = static_cast<uint8_t>(std::max(0.f, std::min(255.f, sum[c] / static_cast<float>(taps * taps) + 0.5f)));
        }
        return out;
    }
    /** O que uma camada de ajuste tem logo por baixo, onde se está. */
    const film::Piece* beneath(const film::Piece& p) const {
        const film::Film& f = reel_.film();
        film::Where w;
        if (!film::find(f, p.id, &w)) return nullptr;
        for (size_t l = w.lane; l-- > 0;) if (const film::Piece* q = film::pieceAt(f.lanes[l], std::max(p.start, std::min(p.end() - 1, eye()))); q && (q->kind == film::Video || q->kind == film::Animation || q->kind == film::Picture || q->kind == film::World)) return q;
        return nullptr;
    }
    static constexpr int kMaskFace = 8000, kBlendFace = 9000, kRampFace = 10000, kFoldFace = 7900;
    static constexpr int kFxFace = 1000;  // daqui para cima as miniaturas são de efeitos
    struct Swatch { int64_t id = 0; int w = 0, h = 0; std::vector<uint8_t> from, px; std::map<int, std::vector<uint8_t>> made; };
    /** A imagem do pedaço, com um ponto por cada um do ecrã. true = mudou. */
    bool shrink(app::Session& S, const film::Piece& p, const Face& face, Swatch& s) const {
        if (p.kind == film::Coat) if (const film::Piece* q = beneath(p)) return shrink(S, *q, face, s);
        bool fresh = false;
        if (!reel_.playing() || s.px.empty() || (showing() && s.id != p.id)) {
            const int64_t at = std::max(p.start, std::min(p.end() - 1, eye()));
            const std::vector<uint8_t>* px = nullptr;
            int w = 0, h = 0;
            const Box in = pickStrip();
            const int cw = std::max(8, static_cast<int>(std::lround(dp(66 - 8)))), ch = std::max(8, static_cast<int>(std::lround(in.h - dp(21))));
            const auto cells = [&](float fw, float fh) { return std::max(static_cast<float>(cw) / std::max(1.f, fw), static_cast<float>(ch) / std::max(1.f, fh)); };  // para encher o quadradinho
            if (p.kind == film::Video) {
                const std::string path = clip::booth().folder + clip::nameOf(p.source);
                const int64_t us = film::microseconds(film::shownAt(p, at));
                px = clip::stills().at(path, us, &w, &h);
                int W = 0, H = 0;
                if (px && !reel_.playing() && !holding()) if (const std::vector<uint8_t>* one = clip::stills().close(path, us, static_cast<int>(std::ceil(static_cast<float>(h) * cells(static_cast<float>(w), static_cast<float>(h)) * 1.5f)), &W, &H)) { px = one; w = W; h = H; }
            } else if (p.kind == film::World) { if (const auto ready = scenery::cabinet().look(p.source, nullptr)) { px = &ready->face; w = scenery::Ready::kFaceW; h = scenery::Ready::kFaceH; } }
            else if (const pdoc::Animation* a = S.document().animation(p.source)) if (const int64_t id = faceOf(S.document(), *a, film::frameOf(p, *a, S.fps(), at)); id >= 0) {
                const field::Field f = S.field();
                const float k = cells(static_cast<float>(f.fw), static_cast<float>(f.fh)) * 1.5f;
                close.keep(24);
                const thumbs::Thumb* m = &close.get(S, id, static_cast<int>(std::ceil(static_cast<float>(f.fw) * k)), static_cast<int>(std::ceil(static_cast<float>(f.fh) * k)));
                if (m->empty) m = &face(S, id);  // enquanto a de perto não chega
                if (!m->empty) { if (photo_) { const Face1& c = bare(S, p.source, id, *m); px = &c.px; w = c.w; h = c.h; } else { px = &m->px; w = m->w; h = m->h; } }
            }
            std::vector<uint8_t> sky;
            if (!px || px->size() != static_cast<size_t>(w) * static_cast<size_t>(h) * 4 || w < 1 || h < 1) {
                if (s.id == p.id && !s.px.empty()) px = nullptr;  // fica a que havia
                else {  // ainda não a há: um céu, uma pele e uma relva
                    w = 64; h = 48; sky.assign(64 * 48 * 4, 255);
                    for (int y = 0; y < 48; ++y) for (int x = 0; x < 64; ++x) {
                        const float v = static_cast<float>(y) / 47.f, r = std::hypot(static_cast<float>(x) - 32.f, static_cast<float>(y) - 26.f);
                        const float c[3] = {r < 12.f ? 232.f : v < 0.65f ? 96.f + 130.f * v : 70.f, r < 12.f ? 178.f : v < 0.65f ? 160.f + 80.f * v : 134.f, r < 12.f ? 146.f : v < 0.65f ? 226.f : 62.f};
                        for (int i = 0; i < 3; ++i) sky[static_cast<size_t>((y * 64 + x) * 4 + i)] = static_cast<uint8_t>(c[i]);
                    }
                    px = &sky;
                }
            }
            if (px && (*px != s.from || s.w != cw || s.h != ch)) { s.from = *px; s.px = filled(*px, w, h, cw, ch); s.w = cw; s.h = ch; s.made.clear(); fresh = true; }
            s.id = p.id;
        }
        return fresh;
    }
    /** Com cada filtro ou efeito. Só se volta a fazer quando a imagem muda. */
    const std::vector<uint8_t>& sample(app::Session& S, const film::Piece& p, const Face& face, int look) const {
        shrink(S, p, face, swatch_);
        const film::Piece* under = look >= kBlendFace && look < kRampFace ? beneath(p) : nullptr;  // a mistura vê-se com o que está mesmo por baixo
        if (look >= kBlendFace && look < kRampFace) {
            const int64_t was = before_.id;
            if (under ? shrink(S, *under, face, before_) || was != under->id : !before_.px.empty()) { if (!under) before_ = {}; swatch_.made.clear(); }
        }
        const auto had = swatch_.made.find(look);
        if (had != swatch_.made.end()) return had->second;
        if (look >= kRampFace) return swatch_.made[look] = trims::ramped(look - kRampFace, swatch_.w, swatch_.h);
        if (look >= kBlendFace) return swatch_.made[look] = trims::blended(look - kBlendFace, swatch_.px, swatch_.w, swatch_.h, before_.px, reel_.film().back);
        if (look >= kMaskFace) return swatch_.made[look] = trims::masked(look - kMaskFace, swatch_.px, swatch_.w, swatch_.h);
        if (look >= kFoldFace) return swatch_.made[look] = trims::bent(warp::ready(look - kFoldFace), swatch_.px, swatch_.w, swatch_.h);
        if (look >= kFxFace) return swatch_.made[look] = fx::tinted(look - kFxFace, 1.3f, swatch_.px, swatch_.w, swatch_.h);
        grade::Grade one;
        one.look = look;
        return swatch_.made[look] = grade::tinted(one, swatch_.px, swatch_.w, swatch_.h);
    }
    void dyes(Painter& g, app::Session& S, const Face& face) const {
        const film::Piece* p = subject();
        if (!p) return;
        if (open_ == Open::Curves) curves(g, S, *p, face);
        if (shelved()) shelves(g);
        int budget = 3;  // miniaturas novas por imagem: as outras ficam para as seguintes, e o ecrã nunca espera por elas
        const Box in = pickStrip();
        g.clip(in);
        for (int i = 0; i < picks(); ++i) {
            const Box z = pickBox(i);
            if (z.x > in.x + in.w || z.x + z.w < in.x) continue;
            const bool pressed = act_ == Act::Pick && actId_ == i && !fingers_.empty() && !roamed_;
            const float mid = z.x + z.w * 0.5f, ts = dp(11);
            const char* name = nullptr;
            bool on = false;
            if (open_ == Open::Crop) {  // a forma do quadro
                name = i ? trims::kCuts[i].name : tr(trims::kCuts[i].name);
                on = i == cut_;
                const float q = i ? trims::kCuts[i].ratio : 1.2f, most = dp(34), w = q > 1.f ? most : most * q, h = q > 1.f ? most / q : most, y = z.y + dp(4) + most * 0.5f + dp(2);
                const Box b{std::round(mid - w * 0.5f), std::round(y - h * 0.5f), std::round(w), std::round(h)};
                if (pressed) g.rrect(b, dp(3), theme::kPress);
                if (i) g.border(b, dp(3), dp(on ? 2.4f : 1.5f), on ? theme::kBlue : theme::kInk);
                else for (const float u : {0.f, 1.f}) for (const float v : {0.f, 1.f}) { const float x = b.x + b.w * u, e = b.y + b.h * v, k = dp(9); g.line(x, e, x + (u > 0.f ? -k : k), e, dp(on ? 2.4f : 1.6f), on ? theme::kBlue : theme::kInk); g.line(x, e, x, e + (v > 0.f ? -k : k), dp(on ? 2.4f : 1.6f), on ? theme::kBlue : theme::kInk); }
            } else if (open_ == Open::Dress) {
                on = dressOn(p->look, i);
                name = dressTile(g, p->look, i, Box{z.x + dp(4), z.y + dp(3), z.w - dp(8), z.h - dp(21)}, on, pressed);
            } else if (open_ != Open::Adjust) {
                const bool fancy = open_ == Open::Effects, moving = showing();
                const int kind = fancy ? kindOf(i) : moving ? choiceAt(i) : i;
                name = tr(fancy ? fx::kEntries[kind].name : open_ == Open::Joint ? film::kJointList[kind].name : moving ? (tab_ == 2 ? film::kLoopNames[kind] : film::kComeNames[kind]) : open_ == Open::Mask ? film::kMaskNames[i] : open_ == Open::Fold ? warp::kReady[i] : open_ == Open::Blend ? style::kNames[i] : open_ == Open::Speed ? film::kRamps[i].name : grade::kLooks[i].name);
                on = moving ? kind == choice() : fancy ? effect() && effect()->kind == kind : open_ == Open::Mask ? p->mask.shape == i : open_ == Open::Fold ? warp::netAt(p->warp, static_cast<float>(fxTick())) == warp::ready(i) : open_ == Open::Blend ? p->mode == i : open_ == Open::Speed ? p->ramp.kind == i : p->grade.look == i;
                const Box b{std::round(z.x + dp(4)), std::round(z.y + dp(3)), std::round(z.w - dp(8)), std::round(z.h - dp(21))};  // em pontos certos: a meio de dois ficava desfocada
                const std::vector<uint8_t>& px = moving ? lively(S, *p, face, kind, &budget) : sample(S, *p, face, fancy ? kFxFace + kind : open_ == Open::Mask ? kMaskFace + i : open_ == Open::Fold ? kFoldFace + i : open_ == Open::Blend ? kBlendFace + i : open_ == Open::Speed ? kRampFace + i : i);
                if (on) g.rrect(Box{b.x - dp(2.5f), b.y - dp(2.5f), b.w + dp(5), b.h + dp(5)}, dp(theme::kKey), theme::kBlue);
                g.rrect(b, dp(5), theme::kWhite);
                g.thumbnail(px, swatch_.w, swatch_.h, b, dp(5));
                if (pressed) g.rrect(b, dp(5), theme::kPress);
                if (fancy && wornAt(kind) >= 0) { g.circle(b.x + b.w - dp(8), b.y + dp(8), dp(6), theme::kBlue); sign(g, Sign::Check, Box{b.x + b.w - dp(14), b.y + dp(2), dp(12), dp(12)}, dp(9), theme::kWhite); }
            } else {
                const bool reset = i == grade::kKnobs;
                name = reset ? tr("Repor") : tr(grade::kKnobNames[i]);
                on = !reset && i == knob_;
                const int v = reset ? 0 : p->grade.v[static_cast<size_t>(i)];
                const float r = dp(17), y = z.y + dp(4) + r;
                g.circle(mid, y, r, on ? theme::kAccent : theme::kTint);
                if (v) {  // à volta, quanto tem: para a direita o que soma, para a esquerda o que tira
                    const float end = 6.2832f * static_cast<float>(v) / 100.f * (grade::oneWay(i) ? 1.f : 0.5f);
                    const int n = std::max(2, static_cast<int>(std::fabs(end) * 6.f));
                    for (int k = 0; k < n; ++k) { const float a = end * static_cast<float>(k) / static_cast<float>(n) - 1.5708f, b = end * static_cast<float>(k + 1) / static_cast<float>(n) - 1.5708f; g.capsule(mid + (r - dp(1)) * std::cos(a), y + (r - dp(1)) * std::sin(a), mid + (r - dp(1)) * std::cos(b), y + (r - dp(1)) * std::sin(b), dp(2.4f), theme::kBlue); }
                }
                if (pressed) g.circle(mid, y, r, theme::kPress);
                const uint32_t c = on ? theme::kDark : reset && !std::any_of(p->grade.v.begin(), p->grade.v.end(), [](int32_t q) { return q != 0; }) ? theme::kDim : theme::kInk;
                knobSign(g, i, mid, y, c);
            }
            const float w = font_.width(name, ts), k = std::min(ts, ts * (z.w - dp(4)) / std::max(1.f, w));
            g.text(font_, name, mid - font_.width(name, k) * 0.5f, z.y + z.h - dp(5), k, on ? theme::kStrong : theme::kInk);
        }
        g.unclip();
        if (open_ == Open::Fold) { std::vector<int32_t> marks; for (const warp::Knot& k : p->warp.knots) marks.push_back(k.at); strip(g, *p, marks, true); }
        const bool shaping = fitting() || open_ == Open::Curves || open_ == Open::Blend || open_ == Open::Speed;
        for (int i = 0; i < (open_ == Open::Blend || open_ == Open::Fold || open_ == Open::Speed ? 1 : 2); ++i) {
            const Box z = sideBox(i), b{z.x + dp(4), z.y + (z.h - dp(34)) * 0.5f, dp(34), dp(34)};
            g.rrect(b, dp(theme::kKey), theme::kTint);
            if (act_ == (i ? Act::All : Act::Swap) && !fingers_.empty()) g.rrect(b, dp(theme::kKey), theme::kPress);
            const float cx = b.x + b.w * 0.5f, cy = b.y + b.h * 0.5f;
            if (!i && shaping) { sign(g, Sign::Reset, b, dp(18), open_ == Open::Crop ? (p->crop.none() ? theme::kDim : theme::kInk) : open_ == Open::Mask ? (p->mask.shape ? theme::kInk : theme::kDim) : open_ == Open::Fold ? (p->warp.none() ? theme::kDim : theme::kInk) : open_ == Open::Blend ? (p->mode ? theme::kInk : theme::kDim) : open_ == Open::Speed ? (p->ramp.kind || p->speed != 1000 ? theme::kInk : theme::kDim) : bendNow().empty() ? theme::kDim : theme::kInk); continue; }
            if (i && open_ == Open::Crop) { mirror(g, cx, cy, theme::kInk); continue; }
            if (i && open_ == Open::Mask) {  // ver o que está fora em vez do que está dentro
                const uint32_t c = p->mask.shape ? theme::kInk : theme::kDim;
                if (p->mask.out) { g.rrect(Box{cx - dp(9), cy - dp(8), dp(18), dp(16)}, dp(3), c); g.circle(cx, cy, dp(5), theme::kTint); }
                else { g.border(Box{cx - dp(9), cy - dp(8), dp(18), dp(16)}, dp(3), dp(1.5f), c); g.circle(cx, cy, dp(5), c); }
                continue;
            }
            if (!i && shelved()) { sign(g, open_ == Open::Dress ? Sign::Reset : Sign::Trash, b, dp(18), (open_ == Open::Dress ? dressUsed(p->look, tab_) : showing() ? choice() != 0 : effect() != nullptr) ? theme::kInk : theme::kDim); continue; }
            if (!i) { if (open_ == Open::Filter) faders(g, cx, cy, theme::kInk); else rings(g, cx, cy, theme::kInk); continue; }
            for (int k = 0; k < 3; ++k) g.rrect(Box{cx - dp(10) + dp(7) * static_cast<float>(k), cy - dp(5), dp(6), dp(10)}, dp(1.5f), theme::kInk);  // a fita toda da mesma cor
        }
    }
    void knobSign(Painter& g, int k, float x, float y, uint32_t c) const {
        const float e = dp(1.5f);
        const auto half = [&](float r) { for (int i = -8; i < 8; ++i) { const float a = 3.1416f * static_cast<float>(i) / 16.f, b = 3.1416f * static_cast<float>(i + 1) / 16.f; g.capsule(x + r * 0.5f * std::cos(a), y + r * std::sin(a), x + r * 0.5f * std::cos(b), y + r * std::sin(b), r * 0.5f, c); } };
        const auto sun = [&](float r, float ray) { for (int i = 0; i < 8; ++i) { const float a = 0.7854f * static_cast<float>(i); g.line(x + (r + dp(2)) * std::cos(a), y + (r + dp(2)) * std::sin(a), x + (r + dp(2) + ray) * std::cos(a), y + (r + dp(2) + ray) * std::sin(a), e, c); } };
        const auto drop = [&](float r) { for (int i = 0; i <= 12; ++i) { const float t = static_cast<float>(i) / 12.f; g.circle(x, y + r * 0.6f - 2.1f * r * t, std::max(dp(0.6f), r * (1.f - t)), c); } };
        switch (k) {
            case grade::Light: g.circle(x, y, dp(3.6f), c); sun(dp(3.6f), dp(2.6f)); break;
            case grade::Contrast: g.border(Box{x - dp(8), y - dp(8), dp(16), dp(16)}, dp(8), e, c); half(dp(7)); break;
            case grade::High: g.border(Box{x - dp(4), y - dp(4), dp(8), dp(8)}, dp(4), e, c); sun(dp(4), dp(2.6f)); break;
            case grade::Low: g.circle(x, y, dp(7.5f), c); g.circle(x + dp(4), y - dp(3), dp(6.2f), k == knob_ ? theme::kAccent : theme::kTint); break;
            case grade::Colour: drop(dp(5.4f)); break;
            case grade::Warm: g.border(Box{x - dp(2.6f), y - dp(9), dp(5.2f), dp(13)}, dp(2.6f), e, c); g.circle(x, y + dp(5), dp(4), c); g.line(x, y + dp(4), x, y - dp(4), e, c); break;
            case grade::Tint: rings(g, x, y, c); break;
            case grade::Fade: for (int i = 0; i < 4; ++i) g.line(x - dp(7), y - dp(6) + dp(4) * static_cast<float>(i), x + dp(7), y - dp(6) + dp(4) * static_cast<float>(i), dp(2.6f - 0.65f * static_cast<float>(i)), c); break;
            case grade::Sharp: g.line(x, y - dp(8), x - dp(8), y + dp(6), e, c); g.line(x, y - dp(8), x + dp(8), y + dp(6), e, c); g.line(x - dp(8), y + dp(6), x + dp(8), y + dp(6), e, c); break;
            case grade::Edge: g.border(Box{x - dp(9), y - dp(7), dp(18), dp(14)}, dp(2), e, c); g.border(Box{x - dp(5.5f), y - dp(4), dp(11), dp(8)}, dp(4), e, c); break;
            case grade::Grain: for (int i = 0; i < 9; ++i) g.circle(x + dp(5) * static_cast<float>(i % 3 - 1) + dp(i / 3 == 1 ? 1.5f : -1.f), y + dp(5) * static_cast<float>(i / 3 - 1), dp(i % 2 ? 1.7f : 1.1f), c); break;
            default: for (int i = 0; i < 12; ++i) { const float a = 0.42f * static_cast<float>(i), b = a + 0.42f; g.line(x + dp(6.5f) * std::cos(a), y + dp(6.5f) * std::sin(a), x + dp(6.5f) * std::cos(b), y + dp(6.5f) * std::sin(b), e, c); } g.line(x + dp(6.5f), y, x + dp(9.5f), y + dp(3), e, c); g.line(x + dp(6.5f), y, x + dp(3.2f), y + dp(3), e, c); break;
        }
    }

    // ---------- efeitos ----------
    static constexpr int kTabs = 1 + fx::kGroups;  // os que o pedaço tem, e cada família
    static const std::vector<int>& shelf(int group) {
        static const std::vector<std::vector<int>> all = [] { std::vector<std::vector<int>> v; for (int i = 0; i < fx::kGroups; ++i) v.push_back(fx::inGroup(i)); return v; }();
        return all[static_cast<size_t>(group)];
    }
    /** O efeito em que os cursores mexem, ou nulo. */
    const fx::Effect* effect() const { const film::Piece* p = reel_.picked(); return p && worn_ >= 0 && static_cast<size_t>(worn_) < p->effects.size() ? &p->effects[static_cast<size_t>(worn_)] : nullptr; }
    int kindOf(int i) const { return tab_ > 0 ? shelf(tab_ - 1)[static_cast<size_t>(i)] : reel_.picked()->effects[static_cast<size_t>(i)].kind; }
    int wornAt(int kind) const { if (const film::Piece* p = reel_.picked()) for (size_t i = 0; i < p->effects.size(); ++i) if (p->effects[i].kind == kind) return static_cast<int>(i); return -1; }
    const char* tabName(int i) const {
        static constexpr const char* kLively[] = {"Entrar", "Sair", "Sem parar"};
        return tr(open_ == Open::Dress ? i == 1 && figured() ? "Forma" : kDress[i] : open_ == Open::Joint ? film::kJointGroupNames[i] : open_ == Open::Lively ? kLively[i] : i ? fx::kGroupNames[i - 1] : "Em uso");
    }
    int tabCount() const { return open_ == Open::Dress ? (figured() ? 7 : kDressTabs) : open_ == Open::Joint ? static_cast<int>(film::kJointGroups) : open_ == Open::Lively ? 3 : kTabs; }
    Box tabStrip() const { const Box p = panel(); return Box{p.x + dp(6), p.y + dyeTop() + dp(3), p.w - dp(56), dp(26)}; }
    float tabWidth(int i) const { return font_.width(tabName(i), dp(theme::kNote)) + dp(20); }
    float mostTabs() const { float all = 0.f; for (int i = 0; i < tabCount(); ++i) all += tabWidth(i); return std::max(0.f, all - tabStrip().w); }
    Box tabBox(int i) const { const Box in = tabStrip(); float x = in.x - tabs_; for (int k = 0; k < i; ++k) x += tabWidth(k); return Box{x, in.y, tabWidth(i), in.h}; }
    Box dialBox() const { const Box b = sliderBox(); return Box{b.x, b.y + dp(3), dp(84), b.h - dp(6)}; }
    /** O tempo do pedaço, por baixo dos cursores, e o losango que marca. */
    Box runBox() const { if (open_ == Open::Fold) { const Box b = sliderBox(); return Box{b.x, b.y + dp(6), b.w - dp(40), dp(28)}; } const Box p = panel(); return Box{p.x + dp(8), p.y + dyeTop() + dp(130), p.w - dp(106), dp(28)}; }
    Box stampBox() const { const Box r = runBox(); return Box{r.x + r.w, r.y, dp(40), r.h}; }
    void run(float x) {
        const film::Piece* p = reel_.picked();
        if (!p) return;
        const Box r = runBox();
        const double u = std::max(0., std::min(1., static_cast<double>((x - r.x - dp(8)) / (r.w - dp(16)))));
        reel_.seek(std::min(p->end() - 1, p->start + static_cast<int64_t>(u * static_cast<double>(p->end() - p->start))));
    }
    /** Os cursores que este efeito tem: 0 a força, 1 o dele, 2 a rapidez. */
    static const char* dialName(int kind, int dial) { return dial == 0 ? tr("Força") : dial == 1 ? (fx::kEntries[kind].what ? tr(fx::kEntries[kind].what) : nullptr) : fx::kEntries[kind].moves ? tr("Rapidez") : nullptr; }
    int nextDial() const { const fx::Effect* e = effect(); if (e) for (int k = 1; k <= 3; ++k) if (dialName(e->kind, (dial_ + k) % 3)) return (dial_ + k) % 3; return 0; }
    /** O instante da fonte onde se está, e a folga para se estar num keyframe. */
    int32_t fxTick() const { const film::Piece* p = reel_.picked(); return p ? film::tickAt(*p, std::max(p->start, std::min(p->end() - 1, reel_.shown()))) : 0; }
    int32_t fxNear() const { const film::Piece* p = reel_.picked(); return p ? static_cast<int32_t>(near_ * p->speed / 1000 / film::kStep) : 0; }
    int dialNow() const {
        const fx::Effect* e = effect();
        if (!e) return 0;
        return dial_ == 2 ? e->speed : static_cast<int>(std::lround(fx::valueAt(*e, dial_, static_cast<float>(fxTick()))));
    }
    /** O cursor mexeu. Com keyframes, muda-se o que está na agulha, ou nasce um aí. */
    void turn(int v) {
        const int64_t id = reel_.chosen;
        const int32_t at = fxTick(), near = fxNear();
        reel_.preview([&](film::Film& f) {
            film::Piece* p = film::pieceOf(f, id);
            if (!p || worn_ < 0 || static_cast<size_t>(worn_) >= p->effects.size()) return false;
            fx::Effect& e = p->effects[static_cast<size_t>(worn_)];
            if (dial_ == 2) { e.speed = v; return true; }
            if (e.knots.empty()) { (dial_ ? e.size : e.force) = v; return true; }
            const int had = fx::knotNear(e, at, near);
            fx::Knot& k = had >= 0 ? e.knots[static_cast<size_t>(had)] : fx::mark(e, at);
            (dial_ ? k.size : k.force) = v;
            return true;
        });
    }
    void stamp(app::Session& S) {
        const int32_t at = fxTick(), near = fxNear();
        reel_.edit(S, [&](film::Film& f) {
            film::Piece* p = film::pieceOf(f, reel_.chosen);
            if (p && open_ == Open::Fold) { if (const int had = warp::knotNear(p->warp, at, near); had >= 0) warp::unmark(p->warp, static_cast<size_t>(had)); else warp::mark(p->warp, at); return true; }
            if (!p || worn_ < 0 || static_cast<size_t>(worn_) >= p->effects.size()) return false;
            fx::Effect& e = p->effects[static_cast<size_t>(worn_)];
            if (const int had = fx::knotNear(e, at, near); had >= 0) fx::unmark(e, static_cast<size_t>(had)); else fx::mark(e, at);
            return true;
        });
    }
    /** Põe-se o efeito [i] da fila; se já lá está, é nele que se passa a mexer. */
    void wear(app::Session& S, int i, int64_t t) {
        const film::Piece* p = reel_.picked();
        if (!p || i < 0 || i >= picks()) return;
        const int kind = kindOf(i);
        dial_ = 0;
        if (reel_.playing()) { reel_.play(S, false, t); if (until_) reel_.seek(back_); }
        until_ = 0;
        if (tab_ == 0) { worn_ = i; return; }
        if (const int had = wornAt(kind); had >= 0) { worn_ = had; return; }
        if (p->effects.size() >= fx::kMost) { note_ = tr("Já tem seis efeitos: tira um primeiro"); return; }
        reel_.edit(S, [&](film::Film& f) { film::Piece* q = film::pieceOf(f, reel_.chosen); if (q) q->effects.push_back(fx::fresh(kind)); return q != nullptr; });
        p = reel_.picked();
        worn_ = p ? static_cast<int>(p->effects.size()) - 1 : -1;
        if (!p || !fx::kEntries[kind].moves) return;
        back_ = std::max(p->start, std::min(p->end() - 1, reel_.needle()));  // os que mexem veem-se logo um bocado
        const int64_t end = std::min(p->end(), back_ + film::kRate * 3 / 2);
        if (end - back_ < film::kRate / 4) return;
        reel_.play(S, true, t);
        until_ = end - 1;
    }
    void undress(app::Session& S) {
        if (!effect()) return;
        reel_.edit(S, [&](film::Film& f) { film::Piece* p = film::pieceOf(f, reel_.chosen); if (p) p->effects.erase(p->effects.begin() + worn_); return p != nullptr; });
        const film::Piece* p = reel_.picked();
        worn_ = p ? std::min(worn_, static_cast<int>(p->effects.size()) - 1) : -1;
        dial_ = 0;
        if (tab_ == 0 && worn_ < 0) tab_ = 1;
        strip_ = std::min(strip_, mostPicks());
    }
    void everywhere(app::Session& S) {
        const fx::List mine = reel_.picked()->effects;
        reel_.edit(S, [&](film::Film& f) {
            bool any = false;
            for (film::Lane& l : f.lanes) for (film::Piece& q : l.pieces) if (q.kind != film::Sound && q.kind != film::Text && q.effects != mine) { q.effects = mine; any = true; }
            return any;
        });
        note_ = tr("Os mesmos efeitos no filme todo");
    }
    /** Uma estrela de quatro pontas e outra pequena. */
    void spark(Painter& g, float x, float y, uint32_t c) const {
        const auto star = [&](float cx, float cy, float r) { const float k = r * 0.24f; g.polys({8.f, cx, cy - r, cx + k, cy - k, cx + r, cy, cx + k, cy + k, cx, cy + r, cx - k, cy + k, cx - r, cy, cx - k, cy - k}, c); };
        star(x - dp(1.5f), y + dp(1.5f), dp(9)); star(x + dp(6.5f), y - dp(6), dp(4));
    }
    void shelves(Painter& g) const {
        const film::Piece* p = subject();
        const Box in = tabStrip();
        const float ts = dp(theme::kNote);
        g.clip(in);
        for (int i = 0; i < tabCount(); ++i) {
            const Box b = tabBox(i);
            if (b.x > in.x + in.w || b.x + b.w < in.x) continue;
            const Box k = b.inset(dp(2));
            if (i == tab_) g.rrect(k, k.h * 0.5f, theme::kAccent);
            else if (act_ == Act::Tab && actId_ == i && !fingers_.empty() && !roamed_) g.rrect(k, k.h * 0.5f, theme::kPress);
            g.text(font_, tabName(i), b.x + dp(10), b.y + b.h * 0.5f + ts * 0.36f, ts, i == tab_ ? theme::kDark : i || showing() || open_ == Open::Dress || !p->effects.empty() ? theme::kInk : theme::kDim);
            if (open_ == Open::Dress ? i != 2 && i && dressUsed(p->look, i) : open_ == Open::Lively && (i == 0 ? p->lively.come : i == 1 ? p->lively.go : p->lively.loop)) g.circle(b.x + b.w - dp(6), b.y + dp(7), dp(2.5f), theme::kBlue);  // já tem uma
        }
        g.unclip();
        if (showing() || open_ == Open::Dress) return;
        const auto quiet = [&](const char* say, const Box& b) { const float w = font_.width(say, dp(theme::kText)); g.text(font_, say, b.x + (b.w - w) * 0.5f, b.y + b.h * 0.5f + dp(theme::kText) * 0.36f, dp(theme::kText), theme::kSoft); };
        if (!picks()) quiet(tr("Ainda sem efeitos"), pickStrip());
        std::vector<int32_t> marks;
        if (const fx::Effect* e = effect()) for (const fx::Knot& k : e->knots) marks.push_back(k.at);
        strip(g, *p, marks, effect() != nullptr);
    }
    /** O pedaço de ponta a ponta, com a agulha e os keyframes [marks]; e, se [can], o losango que marca. */
    void strip(Painter& g, const film::Piece& piece, const std::vector<int32_t>& marks, bool can) const {
        const film::Piece* p = &piece;
        const Box r = runBox();
        const float x0 = r.x + dp(8), w = r.w - dp(16), y = r.y + r.h * 0.5f, span = static_cast<float>(std::max<int64_t>(1, p->end() - p->start));
        const auto at = [&](int64_t t) { return x0 + w * std::max(0.f, std::min(1.f, static_cast<float>(t - p->start) / span)); };
        g.rrect(Box{x0, y - dp(1.5f), w, dp(3)}, dp(1.5f), theme::kTintOn);
        for (const int32_t k : marks) if (const int64_t t = film::timeOf(*p, k); t >= p->start && t < p->end()) moves::Bar::diamond(g, at(t), y, dp(5.5f), theme::kAccent);
        g.rrect(Box{at(reel_.shown()) - dp(1.25f), y - dp(10), dp(2.5f), dp(20)}, dp(1.25f), theme::kStrong);
        if (!can) return;
        const Box m = stampBox();
        const float cx = m.x + m.w * 0.5f;
        const int32_t now = fxTick(), near = fxNear();
        const bool on = std::any_of(marks.begin(), marks.end(), [&](int32_t k) { return std::abs(k - now) <= near; });
        if (act_ == Act::Stamp && !fingers_.empty()) g.rrect(m, dp(theme::kKey), theme::kPress);
        moves::Bar::diamond(g, cx, y, dp(8), on ? theme::kAccent : theme::kInk);
        if (!on) { moves::Bar::diamond(g, cx, y, dp(6.2f), theme::kBar); g.line(cx - dp(2.6f), y, cx + dp(2.6f), y, dp(1.4f), theme::kInk); g.line(cx, y - dp(2.6f), cx, y + dp(2.6f), dp(1.4f), theme::kInk); }
    }
    void dials(Painter& g, const Box& b) const {
        const fx::Effect* e = effect();
        const film::Piece* p = subject();
        const bool worded = open_ == Open::Dress;
        if (!p || (!e && !showing() && !worded)) return;
        const Box d = dialBox();
        const char* name = worded ? dressDial() : showing() ? looping() ? dial_ == 2 ? tr("Rapidez") : tr("Força") : tr("Duração") : dialName(e->kind, dial_);
        if (!name) name = dialName(e->kind, 0);
        const bool more = worded ? tab_ == 1 && !figured() : showing() ? looping() : dialName(e->kind, 1) || dialName(e->kind, 2);
        if (more) g.rrect(d, dp(theme::kKey), theme::kTint);
        if (more && act_ == Act::Dial && !fingers_.empty()) g.rrect(d, dp(theme::kKey), theme::kPress);
        const float room = d.w - dp(more ? 24 : 10), ts = std::min(dp(theme::kText), dp(theme::kText) * room / std::max(1.f, font_.width(name, dp(theme::kText)))), cy = d.y + d.h * 0.5f, ax = d.x + d.w - dp(11);
        g.text(font_, name, d.x + dp(8), cy + ts * 0.36f, ts, theme::kInk);
        if (more) for (const float u : {-1.f, 1.f}) { g.line(ax - dp(3), cy + u * dp(2.5f), ax, cy + u * dp(5.5f), dp(1.3f), theme::kSoft); g.line(ax, cy + u * dp(5.5f), ax + dp(3), cy + u * dp(2.5f), dp(1.3f), theme::kSoft); }
        const int64_t lasts = open_ == Open::Joint ? p->blend : tab_ == 0 ? p->lively.comeFor : p->lively.goFor;
        const int v = worded ? dressNow(p->look) : looping() ? dial_ == 2 ? p->lively.pace : p->lively.reach : showing() ? blendAt(lasts) : dialNow();
        const float x = b.x + sliderLeft(), w = b.w - sliderLeft() - sliderRight(), y = b.y + b.h * 0.5f, to = x + w * static_cast<float>(v) / 100.f;
        g.rrect(Box{x, y - dp(2), w, dp(4)}, dp(2), theme::kTintOn);
        const float from = worded ? x + w * static_cast<float>(dressMiddle()) / 100.f : x;
        g.rrect(Box{std::min(from, to), y - dp(2), std::fabs(to - from), dp(4)}, dp(2), theme::kBlue);
        if (from > x) g.rrect(Box{from - dp(1), y - dp(6), dp(2), dp(12)}, dp(1), theme::kSoft);
        g.circle(to, y, dp(8), theme::kStrong);
        const std::string n = worded && dressMiddle() ? std::to_string(tab_ == 8 ? p->look.arch : figured() ? p->look.stretch : dial_ ? p->look.leading : p->look.apart) : showing() && !looping() ? seconds(lasts) : std::to_string(v);
        g.text(font_, n, b.x + b.w - dp(8) - font_.width(n, dp(theme::kText)), y + dp(theme::kText) * 0.36f, dp(theme::kText), theme::kInk);
    }

    // ---------- vestir um texto ----------
    static constexpr const char* kDress[] = {"Estilos", "Letra", "Cor", "Degradê", "Contorno", "Sombra", "Brilho", "Placa", "Linhas"};
    static constexpr int kDressTabs = 9;
    /** O escolhido é uma forma e não um texto? As famílias são as mesmas, só a da letra passa a ser a da forma. */
    bool figured() const { const film::Piece* p = reel_.picked(); return p && p->kind == film::Text && p->look.figure >= 0; }
    static constexpr uint32_t kPaints[] = {0xFFFFFFu, 0x000000u, 0x8A8F98u, 0xE5383Bu, 0xFF5C5Cu, 0xFF8A1Eu, 0xFFC24Bu, 0xFFE94Au, 0xB6E33Bu, 0x3DBE5Au, 0x16A085u, 0x22B8CFu, 0x6CC7FFu, 0x2F6FEBu, 0x1B2A6Bu, 0x8B5CF6u, 0xC77DFFu, 0xF062A6u, 0xFF9AC8u, 0x8A5A34u, 0xE8CDA8u};
    static constexpr int kPaintCount = static_cast<int>(sizeof kPaints / sizeof kPaints[0]);
    /** A cor de que trata cada família, das que podem não estar lá. */
    static int32_t text::Look::* dressInk(int tab) { return tab == 3 ? &text::Look::second : tab == 4 ? &text::Look::edge : tab == 5 ? &text::Look::shade : tab == 6 ? &text::Look::halo : tab == 7 ? &text::Look::board : nullptr; }
    int dressPicks() const { return tab_ == 0 ? text::kStyleCount : tab_ == 1 ? figured() ? static_cast<int>(figure::kKinds) : static_cast<int>(faceList().size()) - 2 : tab_ == 2 ? kPaintCount : tab_ == 8 ? 4 : kPaintCount + 1; }
    bool dressOn(const text::Look& l, int i) const {
        if (tab_ == 0) return text::styled(l, i) == l;
        if (tab_ == 1) return l.figure >= 0 ? i == l.figure : faceList()[static_cast<size_t>(i)] == l.face;
        if (tab_ == 2) return kPaints[i] == l.rgb;
        if (tab_ == 8) return i == 3 ? l.typed : l.side == (i == 0 ? 1 : i == 1 ? 0 : 2);
        if (tab_ == 4) return i ? l.line && l.edge == static_cast<int32_t>(kPaints[i - 1]) : !l.line;
        return l.*dressInk(tab_) == (i ? static_cast<int32_t>(kPaints[i - 1]) : -1);
    }
    /** Há nesta família alguma coisa para tirar? */
    static bool dressUsed(const text::Look& l, int tab) {
        switch (tab) {
            case 0: return !(text::styled(l, 0) == l);
            case 1: return l.face || l.apart || l.leading || l.stretch;
            case 2: return l.rgb != 0xFFFFFFu;
            case 4: return l.line;
            case 8: return l.side || l.arch || l.typed;
            default: return l.*dressInk(tab) >= 0;
        }
    }
    void undressed(text::Look& l) const {
        switch (tab_) {
            case 0: l = text::styled(l, 0); break;
            case 1: l.face = l.apart = l.leading = l.stretch = 0; break;
            case 2: l.rgb = 0xFFFFFFu; break;
            case 4: l.line = false; l.edge = -1; break;
            case 8: l.side = l.arch = 0; l.typed = false; break;
            default: l.*dressInk(tab_) = -1; break;
        }
    }
    void dressEdit(app::Session& S, const std::function<void(text::Look&)>& how) {
        reel_.edit(S, [&](film::Film& f) { film::Piece* p = film::pieceOf(f, reel_.chosen); if (!p) return false; const text::Look was = p->look; how(p->look); return !(p->look == was); });
    }
    void dressPick(app::Session& S, int i, int64_t t) {
        if (i < 0 || i >= dressPicks()) return;
        dressEdit(S, [&](text::Look& l) {
            if (tab_ == 0) l = text::styled(l, i);
            else if (tab_ == 1 && l.figure >= 0) l.figure = i;
            else if (tab_ == 1) l.face = faceList()[static_cast<size_t>(i)];
            else if (tab_ == 2) l.rgb = kPaints[i];
            else if (tab_ == 8) { if (i == 3) l.typed = !l.typed; else l.side = i == 0 ? 1 : i == 1 ? 0 : 2; }
            else { l.*dressInk(tab_) = i ? static_cast<int32_t>(kPaints[i - 1]) : -1; if (tab_ == 4) l.line = i > 0; }
        });
        if (const film::Piece* p = reel_.picked(); tab_ == 8 && i == 3 && p && p->look.typed) { back_ = reel_.needle(); reel_.seek(p->start); reel_.play(S, true, t); until_ = std::min(p->end(), p->start + (text::lettersIn(p->name) + 2) * film::kRate / text::kPerSecond) - 1; }
    }
    void dressAll(app::Session& S) {
        const text::Look mine = reel_.picked()->look;
        reel_.edit(S, [&](film::Film& f) { bool any = false; for (film::Lane& l : f.lanes) for (film::Piece& q : l.pieces) if (q.kind == film::Text && (q.look.figure < 0) == (mine.figure < 0)) {
            text::Look l = mine;
            if (l.figure >= 0) { l.figure = q.look.figure; l.stretch = q.look.stretch; }  // cada uma continua a ser a forma que é
            if (!(q.look == l)) { q.look = l; any = true; }
        }
            return any;
        });
        note_ = mine.figure >= 0 ? tr("Todas as formas ficaram com as mesmas cores") : tr("Todos os textos ficaram iguais");
    }
    /** O nome do cursor desta família, ou nulo se não há nada para graduar. */
    const char* dressDial() const {
        const film::Piece* p = reel_.picked();
        if (!p) return nullptr;
        switch (tab_) {
            case 1: return p->look.figure >= 0 ? tr("Largura") : dial_ ? tr("Linhas") : tr("Espaço");
            case 4: return p->look.line ? tr("Grossura") : nullptr;
            case 5: return p->look.shade >= 0 ? tr("Distância") : nullptr;
            case 6: return p->look.halo >= 0 ? tr("Força") : nullptr;
            case 7: return p->look.board >= 0 ? tr("Opacidade") : nullptr;
            case 8: return tr("Arco");
            default: return nullptr;
        }
    }
    /** Onde fica o zero no cursor, quando não é na ponta. */
    int dressMiddle() const { return tab_ == 8 || (tab_ == 1 && figured()) ? 50 : tab_ == 1 ? -text::kTight : 0; }
    int dressNow(const text::Look& l) const { return tab_ == 1 && l.figure >= 0 ? (l.stretch + 100) / 2 : tab_ == 1 ? (dial_ ? l.leading : l.apart) - text::kTight : tab_ == 4 ? l.thick : tab_ == 5 ? l.drop : tab_ == 6 ? l.glow : tab_ == 7 ? l.cover : (l.arch + 100) / 2; }
    void dressTo(text::Look& l, int v) const {
        if (dressMiddle() && std::abs(v - dressMiddle()) < 3) v = dressMiddle();  // agarra-se ao zero
        if (tab_ == 1 && l.figure >= 0) { l.stretch = v * 2 - 100; return; }
        (tab_ == 1 ? dial_ ? l.leading : l.apart : tab_ == 4 ? l.thick : tab_ == 5 ? l.drop : tab_ == 6 ? l.glow : tab_ == 7 ? l.cover : l.arch) = tab_ == 1 ? v + text::kTight : tab_ == 4 ? std::max(5, v) : tab_ == 8 ? v * 2 - 100 : v;
    }
    /** Uma escolha do painel; devolve o nome que leva por baixo. */
    const char* dressTile(Painter& g, const text::Look& l, int i, const Box& b, bool on, bool pressed) const {
        const float cx = b.x + b.w * 0.5f, cy = b.y + b.h * 0.5f;
        if (tab_ < 2) {
            const bool drawn = l.figure >= 0;
            const int k = drawn || !tab_ ? i : faceList()[static_cast<size_t>(i)], w = static_cast<int>(std::lround(b.w)), h = static_cast<int>(std::lround(b.h));
            text::Look one = tab_ ? text::styled({}, 0) : text::styled(l, i);
            if (drawn) { one.figure = tab_ ? k : l.figure; one.stretch = 0; }
            else if (tab_) one.face = k;
            one.apart = one.leading = one.arch = one.side = 0; one.typed = false;
            if (tiled_ != std::make_pair(w, h)) { tiled_ = {w, h}; tiles_.clear(); }
            std::vector<uint8_t>& px = tiles_[(tab_ ? 1000 + k : i * 64 + (drawn ? 32 + one.figure : one.face)) + (drawn && tab_ ? 5000 : 0)];
            if (px.empty()) {
                const float fh = static_cast<float>(h) * (drawn ? 0.36f / text::kFigure : 0.56f / text::kBody), fw = fh * 2.f;
                const text::Painted q = text::paint("Aa", one, -1, fw, fh, Xform::shift((static_cast<float>(w) - fw) * 0.5f, (static_cast<float>(h) - fh) * 0.5f), w, h);
                px.resize(static_cast<size_t>(w) * static_cast<size_t>(h) * 4);
                for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {  // um fundo a meio tom: o branco e o preto leem-se os dois
                    uint8_t* d = &px[(static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4];
                    const int up = 34 * (h - y) / h;
                    d[0] = static_cast<uint8_t>(66 + up); d[1] = static_cast<uint8_t>(78 + up); d[2] = static_cast<uint8_t>(104 + up); d[3] = 255;
                    if (x < q.x || y < q.y || x >= q.x + q.w || y >= q.y + q.h) continue;
                    const uint8_t* s = &q.px[(static_cast<size_t>(y - q.y) * static_cast<size_t>(q.w) + static_cast<size_t>(x - q.x)) * 4];
                    for (int c = 0; c < 3; ++c) d[c] = static_cast<uint8_t>(s[c] + d[c] * (255 - s[3]) / 255);
                }
            }
            if (on) g.rrect(Box{b.x - dp(2.5f), b.y - dp(2.5f), b.w + dp(5), b.h + dp(5)}, dp(theme::kKey), theme::kBlue);
            g.thumbnail(px, w, h, b, dp(5));
            if (pressed) g.rrect(b, dp(5), theme::kPress);
            return tr(tab_ && drawn ? figure::kNames[k] : tab_ ? text::Faces::kNames[k] : text::kStyles[i].name);
        }
        if (tab_ == 8) {
            g.rrect(b, dp(theme::kKey), on ? theme::kAccent : theme::kTint);
            if (pressed) g.rrect(b, dp(theme::kKey), theme::kPress);
            const uint32_t c = on ? theme::kDark : theme::kInk;
            if (i == 3) { const float ts = dp(18), w = font_.width("Ab", ts); g.text(font_, "Ab", cx - w * 0.5f - dp(2), cy + ts * 0.36f, ts, c); g.rrect(Box{cx + w * 0.5f, cy - dp(9), dp(1.6f), dp(18)}, 0.f, c); return tr("Letra a letra"); }
            for (int k = 0; k < 3; ++k) { const float w = dp(k == 1 ? 13 : 22), x = i == 0 ? cx - dp(11) : i == 1 ? cx - w * 0.5f : cx + dp(11) - w; g.rrect(Box{x, cy - dp(8) + dp(6.5f) * static_cast<float>(k), w, dp(2.4f)}, dp(1.2f), c); }
            return tr(i == 0 ? "À esquerda" : i == 1 ? "Ao meio" : "À direita");
        }
        const bool none = tab_ != 2 && !i;
        const float r = dp(17);
        if (on) g.circle(cx, cy, r + dp(4), theme::kBlue);
        g.circle(cx, cy, r + dp(1), theme::kBar);
        if (none) { g.circle(cx, cy, r, theme::kTint); g.line(cx - r * 0.5f, cy + r * 0.5f, cx + r * 0.5f, cy - r * 0.5f, dp(2), theme::kSoft); }
        else g.circle(cx, cy, r, 0xFF000000u | kPaints[tab_ == 2 ? i : i - 1]);
        if (pressed) g.circle(cx, cy, r, theme::kPress);
        return none ? tr("Sem") : "";
    }

    // ---------- distância ----------
    /** O que se pode pôr a outra distância: o pedaço todo (0) e, se for um desenho de várias camadas, cada uma, da frente para trás. As presas vão com a de baixo. */
    std::vector<std::pair<int64_t, std::string>> sheetList(const app::Session& S) const {
        std::vector<std::pair<int64_t, std::string>> v{{0, tr("Tudo")}};
        const film::Piece* p = reel_.picked();
        const pdoc::Animation* a = p && (p->kind == film::Animation || p->kind == film::Picture) ? S.document().animation(p->source) : nullptr;
        if (!a) return v;
        style::visible(a->layers, [](const pdoc::Layer& l) { return l.visible; }, [&](const pdoc::Layer& l, bool held) { if (!held) v.insert(v.begin() + 1, {l.id, l.name}); });
        if (v.size() == 2) v.pop_back();  // uma só camada é o mesmo que tudo
        return v;
    }
    float sheetWide(int n) const { return std::max(dp(64), std::min(dp(96), (panel().w - dp(16)) / static_cast<float>(n))); }
    float mostStrip(int n) const { return std::max(0.f, sheetWide(n) * static_cast<float>(n) - (panel().w - dp(16))); }
    Box sheetBox(int i, int n) const {
        const Box p = panel();
        const float each = sheetWide(n), room = p.w - dp(16), all = each * static_cast<float>(n);
        return Box{(all > room ? p.x + dp(8) - strip_ : std::round((w_ - all) * 0.5f)) + static_cast<float>(i) * each, p.y + dp(28), each, dp(34)};
    }
    void sheets(Painter& g, const app::Session& S) const {
        const auto v = sheetList(S);
        const int n = static_cast<int>(v.size());
        if (n < 2) return;
        const Box p = panel();
        const Box in{p.x + dp(4), p.y, p.w - dp(8), p.h};
        const float ts = dp(theme::kText);
        for (int i = 0; i < n; ++i) {
            const Box z = sheetBox(i, n), b{z.x + dp(2), z.y, z.w - dp(4), z.h};
            if (b.x > in.x + in.w || b.x + b.w < in.x) continue;
            const bool on = v[static_cast<size_t>(i)].first == sheet_;
            g.clip(in);
            g.rrect(b, dp(theme::kKey), on ? theme::kAccent : theme::kTint);
            if (act_ == Act::Sheet && actId_ == i && !fingers_.empty() && !roamed_) g.rrect(b, dp(theme::kKey), theme::kPress);
            const std::string& name = v[static_cast<size_t>(i)].second;
            const float w = font_.width(name, ts), x0 = std::max(in.x, b.x + dp(5)), x1 = std::min(in.x + in.w, b.x + b.w - dp(5));
            g.unclip();
            if (x1 <= x0) continue;
            g.clip(Box{x0, b.y, x1 - x0, b.h});
            g.text(font_, name, w < b.w - dp(10) ? b.x + (b.w - w) * 0.5f : b.x + dp(5), b.y + b.h * 0.5f + ts * 0.36f, ts, on ? theme::kDark : theme::kInk);
            g.unclip();
        }
    }

    // ---------- texto e passagens ----------
    static constexpr int kInks = 12;
    /** As cores de um texto: a do pincel e as mais usadas. */
    static uint32_t inkAt(const app::Session& S, int i) {
        static constexpr uint32_t kAll[kInks] = {0, 0x000000u, 0xFFFFFFu, 0x8A8F98u, 0xE5383Bu, 0xFF8A1Eu, 0xFFD23Fu, 0x3DBE5Au, 0x22B8CFu, 0x2F6FEBu, 0x8B5CF6u, 0xF062A6u};
        return i <= 0 || i >= kInks ? S.color & 0xFFFFFFu : kAll[i];
    }
    /** As letras que este telemóvel tem; no fim, o contorno e o letra a letra. */
    static std::vector<int> faceList() {
        std::vector<int> v;
        for (int i = 0; i < text::Faces::kCount; ++i) if (text::faces().has(i)) v.push_back(i);
        v.push_back(text::Faces::kCount); v.push_back(text::Faces::kCount + 1);
        return v;
    }
    Box lookCard() const { const float w = std::min(dp(400), w_ - dp(16)); return Box{std::round((w_ - w) * 0.5f), panel().y + dp(28), w, dp(84)}; }
    /** O aspeto e as passagens ficam no lugar da fita, para não taparem o filme. */
    bool below() const { return open_ == Open::Look || open_ == Open::Joint || open_ == Open::Depth || open_ == Open::Format || open_ == Open::Ground || dyeing(); }
    Box readyBox() const { const Box p = panel(); return Box{p.x + p.w - dp(44), p.y + dp(2), dp(42), dp(26)}; }
    Box lookBox(int i, int n, int row) const { const Box c = lookCard().inset(dp(4)); const float each = c.w / static_cast<float>(n); return Box{c.x + static_cast<float>(i) * each, c.y + static_cast<float>(row) * dp(40), each, dp(36)}; }
    void looks(Painter& g, const app::Session& S) const {
        const film::Piece* p = reel_.picked();
        if (!p || p->kind != film::Text) return;
        const std::vector<int> all = faceList();
        for (size_t i = 0; i < all.size(); ++i) {
            const int k = all[i];
            const Box z = lookBox(static_cast<int>(i), static_cast<int>(all.size()), 0), b{z.x + dp(2), z.y + dp(1), z.w - dp(4), z.h - dp(2)};
            const bool on = k < text::Faces::kCount ? k == p->look.face : k == text::Faces::kCount ? p->look.line : p->look.typed;
            if (on) g.rrect(b, dp(theme::kKey), theme::kAccent);
            if (act_ == Act::Face && actId_ == k && !fingers_.empty()) g.rrect(b, dp(theme::kKey), theme::kPress);
            const uint32_t c = on ? theme::kDark : theme::kInk;
            const float ts = dp(18), y = b.y + b.h * 0.5f + ts * 0.36f;
            const auto own = text::faces().get(k);
            const font::Font& f = k < text::Faces::kCount && own ? *own : font_;
            const char* s = k > text::Faces::kCount ? "Ab" : k == text::Faces::kCount ? "A" : "Aa";
            const float x = b.x + (b.w - f.width(s, ts)) * 0.5f;
            std::vector<float> body, thick;
            f.outline(s, x, y, ts, &body);
            if (k == 1) { text::thicken(body, ts * 0.03f, &thick); g.polys(thick, c); }
            if (k == text::Faces::kCount) { text::thicken(body, dp(1.8f), &thick); g.polys(thick, c); g.polys(body, on ? theme::kAccent : theme::kBar); continue; }
            g.polys(body, c);
            if (k > text::Faces::kCount) g.rrect(Box{x + f.width(s, ts) + dp(1.5f), b.y + dp(8), dp(1.5f), b.h - dp(16)}, 0.f, c);
        }
        for (int i = 0; i < kInks; ++i) {
            const Box b = lookBox(i, kInks, 1);
            const float r = std::min(dp(11), b.w * 0.5f - dp(3)), x = b.x + b.w * 0.5f, y = b.y + b.h * 0.5f;
            const uint32_t rgb = inkAt(S, i);
            if (rgb == p->look.rgb) g.circle(x, y, r + dp(3), theme::kAccent);
            g.circle(x, y, r + dp(0.8f), theme::kBar);
            g.circle(x, y, r, 0xFF000000u | rgb);
        }
    }
    Box fieldBox() const { const float w = std::min(dp(320), w_ - dp(wide() ? 2 * kSide + 16 : 16)); return Box{std::round((w_ - w) * 0.5f), top_ + dp(8), w, dp(36)}; }
    /** Escreve no texto [p], ou num novo. */
    void write(app::Session& S, const film::Piece* p) {
        reel_.end(S, true);
        if (p) writing_ = *p;
        else {
            writing_ = {};
            writing_.id = S.freshId();
            writing_.kind = film::Text;
            writing_.start = reel_.needle();
            writing_.length = film::Reel::kStill;
            writing_.base = reel_.upright(S);
            writing_.look.rgb = edits_ ? 0xFFFFFFu : S.color & 0xFFFFFFu;  // por cima de um vídeo, o branco é o que se lê
        }
        choosing_ = false;
        words_.limit = text::kLongest;
        words_.set(writing_.name);
        open_ = Open::Words;
        typed();
    }
    /** A marca entre o pedaço [i] e o anterior, com [side] de lado; vazia se não estão colados ou não há espaço. */
    Box jointBox(const film::Film& f, size_t l, size_t i, float side) const {
        const std::vector<film::Piece>& v = f.lanes[l].pieces;
        if (f.lanes[l].sound || v[i - 1].end() != v[i].start) return {};
        const Box t = tape(), b = boxFor(f, l, v[i]);
        if (std::min(b.w, boxFor(f, l, v[i - 1]).w) < dp(24) || b.y < t.y - dp(1) || b.y + b.h > t.y + t.h + dp(1) || b.x < t.x || b.x > t.x + t.w) return {};
        return Box{b.x - side * 0.5f, b.y + (b.h - side) * 0.5f, side, side};
    }
    int64_t blendNow() const { const film::Piece* p = reel_.piece(joint_); return p && p->joint != film::Straight ? p->blend : 0; }
    /** Vê-se a passagem, com um pouco antes e depois, e a agulha fica no corte. Numa animação, vê-se o pedaço a entrar, a sair ou a mexer. */
    void watch(app::Session& S, int64_t t) {
        film::Where w;
        const film::Piece* p = subject();
        if (!p || !film::find(reel_.film(), p->id, &w)) return;
        int64_t from, to;
        reel_.play(S, false, t);
        until_ = 0;
        if (open_ == Open::Joint) {
            const int64_t half = film::halfOf(reel_.film().lanes[w.lane], w.at), cut = p->start;
            back_ = cut;
            if (half < 1) { reel_.seek(cut); return; }
            from = cut - half - film::kRate / 3; to = cut + half + film::kRate / 3;
        } else {
            if (!choice()) return;
            back_ = std::max(p->start, std::min(p->end() - 1, reel_.needle()));
            from = tab_ == 0 ? p->start : tab_ == 1 ? std::max(p->start, p->end() - p->lively.goFor - film::kRate / 3) : back_;
            to = tab_ == 0 ? std::min(p->end(), p->start + p->lively.comeFor + film::kRate / 3) : tab_ == 1 ? p->end() : std::min(p->end(), from + film::kRate * 5 / 2);
            if (to - from < film::kRate / 4) { from = p->start; to = p->end(); }
        }
        reel_.seek(std::max<int64_t>(0, from));
        reel_.play(S, true, t);
        until_ = std::min(reel_.length() - 1, to);
    }
    static std::string seconds(int64_t t) { char b[16]; const int n = static_cast<int>((t * 10 + film::kRate / 2) / film::kRate); std::snprintf(b, sizeof b, "%d,%d s", n / 10, n % 10); return b; }
    // ---------- passagens e animações ----------
    static const std::vector<int>& jointsOf(int group) {
        static const std::vector<std::vector<int>> all = [] { std::vector<std::vector<int>> v(film::kJointGroups); for (int i = 0; i < film::kJoints; ++i) v[static_cast<size_t>(film::kJointList[i].group)].push_back(i); return v; }();
        return all[static_cast<size_t>(group)];
    }
    int choices() const { return open_ == Open::Joint ? static_cast<int>(jointsOf(tab_).size()) : tab_ == 2 ? static_cast<int>(film::kLoops) : static_cast<int>(film::kComes); }
    int choiceAt(int i) const { return open_ == Open::Joint ? jointsOf(tab_)[static_cast<size_t>(i)] : i; }
    /** O que está posto. */
    int choice() const { const film::Piece* p = subject(); return !p ? 0 : open_ == Open::Joint ? p->joint : tab_ == 0 ? p->lively.come : tab_ == 1 ? p->lively.go : p->lively.loop; }
    int livelyNow() const { return open_ == Open::Lively ? choice() : 0; }
    bool looping() const { return open_ == Open::Lively && tab_ == 2 && livelyNow() > 0; }
    void choose(app::Session& S, int kind, int64_t t) {
        const int64_t id = open_ == Open::Joint ? joint_ : reel_.chosen;
        reel_.play(S, false, t);
        if (until_) { reel_.seek(back_); until_ = 0; }
        reel_.edit(S, [&](film::Film& f) {
            film::Piece* p = film::pieceOf(f, id);
            if (!p) return false;
            if (open_ == Open::Joint) { p->joint = kind; p->blend = kind == film::Straight ? 0 : p->blend > 0 ? p->blend : film::kUsualJoint; return true; }
            (tab_ == 0 ? p->lively.come : tab_ == 1 ? p->lively.go : p->lively.loop) = kind;
            return true;
        });
        watch(S, t);
    }
    /** O mesmo em todos os cortes, ou em todos os pedaços. */
    void alike(app::Session& S) {
        const film::Piece* p = subject();
        if (!p) return;
        const film::Piece mine = *p;
        const bool joint = open_ == Open::Joint;
        reel_.edit(S, [&](film::Film& f) {
            bool any = false;
            for (film::Lane& l : f.lanes) for (size_t i = 0; i < l.pieces.size() && !l.sound; ++i) {
                film::Piece& q = l.pieces[i];
                if (!joint) { any = any || q.lively != mine.lively; q.lively = mine.lively; continue; }
                if (!i || l.pieces[i - 1].end() != q.start || (q.joint == mine.joint && q.blend == mine.blend)) continue;
                q.joint = mine.joint; q.blend = mine.blend; any = true;
            }
            return any;
        });
        note_ = tr(joint ? "A mesma passagem no filme todo" : "As mesmas animações no filme todo");
    }
    /** A marca de um corte: um traço a direito, ou duas pontas que se cruzam se tiver passagem. */
    static void passage(Painter& g, int32_t joint, const Box& b, uint32_t c) {
        const float x = b.x + b.w * 0.5f, y = b.y + b.h * 0.5f;
        if (joint == film::Straight) { g.capsule(x, b.y, x, b.y + b.h, std::max(1.f, b.h * 0.1f), c); return; }
        g.polys({3.f, b.x, b.y, b.x + b.w * 0.62f, y, b.x, b.y + b.h}, c);
        g.polys({3.f, b.x + b.w, b.y, b.x + b.w * 0.38f, y, b.x + b.w, b.y + b.h}, c);
    }
    static constexpr int kPoses = 8;  // quantas imagens tem uma miniatura que se mexe
    /** A miniatura de uma passagem ou de uma animação, à altura em que vai. */
    const std::vector<uint8_t>& lively(app::Session& S, const film::Piece& p, const Face& face, int kind, int* budget) const {
        film::Where w;
        if (open_ == Open::Joint && film::find(reel_.film(), joint_, &w) && w.at > 0 && shrink(S, reel_.film().lanes[w.lane].pieces[w.at - 1], face, before_)) swatch_.made.clear();
        if (shrink(S, p, face, swatch_) || swatch_.made.empty()) {  // num vídeo cortado ao meio os dois lados são iguais: o que sai fica escuro, para se ver a passagem
            leaving_ = before_.px.size() == swatch_.px.size() ? before_.px : swatch_.px;
            double apart = 0.;
            for (size_t i = 0; i < leaving_.size(); ++i) apart += std::abs(leaving_[i] - swatch_.px[i]);
            if (apart < 30. * static_cast<double>(leaving_.size())) for (size_t i = 0; i < leaving_.size(); i += 4) { leaving_[i] = static_cast<uint8_t>(leaving_[i] * 2 / 7); leaving_[i + 1] = static_cast<uint8_t>(leaving_[i + 1] * 3 / 8); leaving_[i + 2] = static_cast<uint8_t>(leaving_[i + 2] * 5 / 9); }
        }
        const bool loop = open_ == Open::Lively && tab_ == 2;
        const int at = static_cast<int>(beat_ % (loop ? kPoses : kPoses + 5)), pose = loop ? at : std::max(0, std::min(kPoses - 1, at - 1));
        const int base = kFxFace * (open_ == Open::Joint ? 2 : 3 + tab_) + kind * kPoses;
        auto had = swatch_.made.find(base + pose);
        if (had != swatch_.made.end()) return had->second;
        if (*budget <= 0) for (int i = 0; i < kPoses; ++i) if ((had = swatch_.made.find(base + i)) != swatch_.made.end()) return had->second;
        --*budget;
        const float u = static_cast<float>(pose) / static_cast<float>(loop ? kPoses : kPoses - 1);
        const int W = swatch_.w, H = swatch_.h;
        return swatch_.made[base + pose] = open_ == Open::Joint ? film::crossed(kind, u, leaving_, swatch_.px, W, H) : film::enlivened(loop ? 2 : tab_, kind, u, swatch_.px, W, H);
    }

    struct Hint { bool on = false; int64_t at = 0; };
    struct Held { bool x = false, y = false, turned = false; };
    const float& d_;
    const font::Font& font_;
    film::Reel reel_;
    gesture::Recognizer rec_;
    bool on_ = false, edits_ = false, over_ = false;  // [over_]: o que vem da galeria fica por cima
    Open open_ = Open::None;
    Ask ask_ = Ask::None;
    int64_t first_ = 0;                // o último vídeo que chegou desta vez
    uint64_t stills_ = 0;
    uint64_t solid_ = 0;     // e quantos cenários 3D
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
    int what_ = 7;                     // o que o gesto grava: 1 o lugar, 2 o tamanho, 4 a rotação
    float hub_[2] = {0.f, 0.f};        // no ecrã, o meio do que se está a gravar
    int64_t sheet_ = 0;                // a camada a que se dá distância; 0 = o pedaço todo
    float strip_ = 0.f;
    float tabs_ = 0.f;                 // quanto se andou nas famílias de efeitos
    int tab_ = 1, worn_ = -1, dial_ = 0;  // a família à vista, o efeito em que se mexe e com que cursor
    int cut_ = 0, channel_ = 0, dot_ = -1, grip_at_ = -1;  // o formato do recorte; a curva e o ponto dela; a pega
    bool turned_ = false;             // o cenário está espelhado
    bool walks_ = false;              // andar por dentro do cenário, em vez de à volta dele
    float pace_ = 0.f, way_[2] = {0.f, 0.f};  // o passo que se dá por segundo, e para que lado é a direita
    motion::Walk went_, look0_;       // onde se vai, e para onde se olhava quando o dedo pousou
    warp::Net net0_{};  // a dobra quando o dedo pousou, e em que instante da fonte
    int32_t when_ = 0;
    bool fresh_ = false, gone_ = false;                    // o ponto acabou de nascer; levou-se para fora
    float off_[2] = {0.f, 0.f};
    grade::Bend bent0_;
    Sight sight_;
    int knob_ = grade::Light;          // o ajuste em que o cursor mexe
    bool bare_ = false;                // a segurar no filme: vê-se sem a cor
    mutable Swatch swatch_, before_;   // a imagem do painel; numa passagem, também a do pedaço que sai
    mutable std::vector<uint8_t> leaving_;
    mutable std::map<int, std::vector<uint8_t>> tiles_;  // os estilos de texto, já pintados, e a medida deles
    mutable std::pair<int, int> tiled_{0, 0};
    int64_t beat_ = 0;                 // a que altura vão as miniaturas que se mexem
    bool single_ = false;              // o pedaço não tem camadas para escolher
    Took took_;
    float soft_ = 0.f;                 // quanto se alisa um gesto; fica para o seguinte
    Act family_ = Act::None;           // a família de ferramentas aberta, e com que pedaço
    int64_t familyOf_ = 0;
    bool photo_ = false, loose_ = false;  // é uma fotografia; os dedos levam a do fundo, em vez de aproximarem a vista
    float pile_ = 0.f;                 // quanto se andou na pilha das camadas
    mutable dark::Darkroom dark_;      // retocar e cortar
    console::Console desk_;            // a mesa de som
    bool choosing_ = false;            // cada toque junta ou tira um pedaço
    typing::Field words_;              // o que se escreve num texto
    film::Piece writing_;
    float keyboard_ = 0.f;
    int64_t joint_ = 0;                // o pedaço cuja entrada se está a escolher
    int64_t until_ = 0, back_ = 0;     // a ver só um bocado: onde pára e para onde volta a agulha
    std::string note_;                 // o que há para dizer na próxima imagem
    int32_t tick_ = 0, came_ = 0;      // o keyframe em que se mexe; onde a agulha estava ao entrar
    Xform view_;
    Hint hint_;
    mutable std::map<int64_t, std::future<std::vector<int64_t>>> hearing_;  // as músicas que se estão a ouvir, e as batidas das que já se ouviram
    std::map<int64_t, std::vector<int64_t>> heard_;
    int64_t asked_ = 0;                // o pedaço a que se pediram agora as batidas
    Held held_;
};

}  // namespace studio::ui::suite
