// Interface do estúdio em C++: a do desenho original (barra da linha do tempo, painel de ferramentas, pegas azuis para os
// mover e a aba que abre as camadas), com as mesmas medidas em dp e as mesmas cores. Desenha-se por cima do buffer final da
// janela, nunca no buffer da folha.
//
//   barra:  menu e ⋮ | nomes das camadas | frames | câmara e ajustar / Studio e referência
//   painel: cor | pincel borracha | laço novo-frame | desfazer refazer | reproduzir | anterior seguinte
#pragma once
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>
#include "studio_lang.hpp"
#include "studio_album.hpp"
#include "studio_app.hpp"
#include "studio_voice.hpp"
#include "studio_painter.hpp"
#include "studio_typing.hpp"
#include "studio_brushlist.hpp"
#include "studio_colors.hpp"
#include "studio_dropper.hpp"
#include "studio_frames.hpp"
#include "studio_learn.hpp"
#include "studio_library.hpp"
#include "studio_media.hpp"
#include "studio_motionbar.hpp"
#include "studio_rigbar.hpp"
#include "studio_netbar.hpp"
#include "studio_organize.hpp"
#include "studio_reference.hpp"
#include "studio_glyphs.hpp"
#include "studio_signs.hpp"
#include "studio_space.hpp"
#include "studio_suite.hpp"
#include "studio_tuning.hpp"
#include "studio_tones.hpp"
#include "studio_solidrow.hpp"
#include "studio_thumbs.hpp"
#include "studio_tracks.hpp"

namespace studio::ui {

enum class Btn : int {
    None, Blank, Menu, More, Layer, LayerGrip, Frame, Hold, Camera, Fit, Studio, Reference, BarTab, Expand,
    PanelTab, Swatch, Brush, Eraser, Lasso, AddFrame, Undo, Redo, Play, Prev, Next, Item, Slider, OpenLibrary, Category, BrushItem, Swallow,
    Photo, PhotoDone, PhotoAsk, PhotoStop, ZipFiles, OwnScene, FilmLayer, FilmProject, ExportKind, ExportSide, ExportRate, ExportGuides, ExportClear, ExportGo, ExportStop,
    LibraryTab, Search, SearchClear, Done, KeepBrush, MyBrush, ForgetBrush,
    ColorTab, Wheel, ColorBack, KeepColor, RecentColor, MyColor, Picked,
    Sound, SoundAct, SoundFollow, Song, SongAsk, SongStop, VoiceGo, VoiceQuit, Mouth, Between,
    Time, Frames, StyleRow, StyleMode, SizeStep, Advanced, Tune, TuneStep, TuneTab, TuneReset, DrawMode, Loose, Rig, Solid
};
/** As três vistas da biblioteca. */
enum class LibraryTab : int { All, Recent, Mine };
/** As vistas da cor. */
enum class ColorTab : int { Wheel, Harmony, Hsb, Rgb, Palettes };
enum class Popup : int { None, Main, LayerMenu, FrameMenu, Colors, Size, Onion, Library, LayerProps, Rename, Photos, Zip, Film, Export, Exporting, Sound, Sounds, Hearing, Voice, Tune, LayerStyle, LayerMode, Dropper };

struct Hit {
    Btn b = Btn::None;
    int layer = -1, frame = -1;
    bool operator==(const Hit& o) const { return b == o.b && layer == o.layer && frame == o.frame; }
};

class Ui {
public:
    float density = 2.f;        // píxeis por dp
    bool timelineBottom = false;  // barra em baixo (arrasta-se pela pega)
    bool toolsRight = false;      // painel à direita
    int panelOpacity = 90;        // dos painéis, em %
    std::array<int, organize::kSlots> places = organize::Look{}.places;  // que botão está em cada lugar
    tones::Tone tone;             // a cor da interface
    void setTone(const tones::Tone& t) { tone = t; tones::wear(t); }
    organize::Look look() const { organize::Look l; l.bottom = timelineBottom; l.right = toolsRight; l.opacity = panelOpacity; l.places = places; return l; }
    void setLook(const organize::Look& l) { timelineBottom = l.bottom; toolsRight = l.right; panelOpacity = std::max(organize::kLeast, std::min(100, l.opacity)); places = l.places; }
    static constexpr float kMinSize = 0.3f, kMaxSize = 100.f;
    static constexpr int64_t kLongPressMs = 420, kToastMs = 1600;
    /** Largura (dp) de cada frame na linha do tempo: dois dedos na barra esticam ou comprimem. Não muda o número de frames. */
    static constexpr float kCellMin = 14.f, kCellDefault = 34.f, kCellMax = 96.f;
    float frameWidth = kCellDefault;

    bool loadFont(const std::string& path) { const bool ok = font_.load(path); if (ok) text::faces().base(font_); return ok; }
    void layout(int w, int h, float insetTop = 0.f, float insetBottom = 0.f) {
        w_ = w; h_ = h; insetTop_ = insetTop; insetBottom_ = insetBottom;
    }
    /** Espaço que a barra (recolhida) ocupa em cima ou em baixo; a folha ajusta-se fora dele. */
    float topReserve() const { return timelineBottom ? insetTop_ : insetTop_ + dp(79) + heard_; }
    float bottomReserve() const { return timelineBottom ? insetBottom_ + dp(79) + heard_ : insetBottom_; }
    bool ready() const { return w_ > 0; }
    void fit(app::Session& S) { heard_ = under(S, false); S.fitView(dp(8), bottomReserve(), topReserve()); }

    /** De onde o conta-gotas lê o ecrã (a GPU); sem isto pinta-o ele. */
    void readsScreen(std::function<bool(app::Session&, cover::Picture*)> how) { dropper_.shot = std::move(how); }
    Popup popup() const { return popup_; }
    bool popoverOpen() const { return popup_ != Popup::None; }
    bool holding() const { return ptr_ >= 0 || suite_.holding() || ref_.holding() || moves_.holding() || rigs_.holding() || nets_.holding(); }
    const moves::Bar& moves() const { return moves_; }
    const rigs::Strip& rigs() const { return rigs_; }
    /** O modo Studio. Enquanto está ligado, o ecrã é dele. */
    suite::Suite& studio() { return suite_; }
    const suite::Suite& studio() const { return suite_; }
    /** A app vai para trás. */
    void rest(app::Session& S, int64_t t) { if (voice_.on()) endVoice(S, t); S.endBetween(); suite_.rest(S, t); halt(); clip::booth().clear(); }
    /** Há algo que muda com o tempo (um aviso para apagar). */
    bool busy() const { return !toast_.empty() || tuning_ || album_.waiting() || ref_.loading() || popup_ == Popup::Photos || popup_ == Popup::Film || popup_ == Popup::Exporting || popup_ == Popup::Sounds || popup_ == Popup::Hearing || popup_ == Popup::Voice || ear_.busy() || filling_ || opening_; }
    /** Há mais para mostrar já na próxima imagem: amostras de pincéis por fazer (poucas de cada vez, para nada parar) ou a lista a deslizar. */
    bool pending() const { return (pending_ && popup_ == Popup::Library) || settling_; }
    const std::string& message() const { return toast_; }

    // ---------- tutoriais (studio_learn.hpp) ----------
    const learn::Coach& coach() const { return coach_; }
    /** Começa a lição [i] na folha de treino que está aberta. */
    void teach(app::Session& S, int i) {
        const learn::Lesson* l = learn::find(i);
        if (!l || !S.isOpen()) return;
        pro::lesson() = true;
        mine_ = habits(S);
        mine_.on = true;
        S.tool = app::Tool::Pen;
        S.lassoWand = S.lassoRect = S.lassoLean = false;
        S.drawMode = 0;
        S.onion = true;
        S.onionBefore = S.onionAfter = 1;
        tab_ = LibraryTab::All; colorTab_ = ColorTab::Wheel; tuneTab_ = tune::Stroke; exportKind = Out::Film;
        if (std::string(l->id) == "afinar") choose(S, indexOf("tinta.tecnica"));  // um que tem muito para afinar
        prepare(S, l->paper);
        coach_.start(i);
    }
    /** Acabou a lição: o pincel, a cor e o resto voltam a ser os que a pessoa tinha. */
    void unteach(app::Session& S) {
        pro::lesson() = false;
        coach_.stop();
        if (mine_.on) wear(S, mine_);
        mine_ = {};
    }
    /** Corre [what] com as preferências da pessoa, mesmo a meio de uma lição (para se guardarem as dela e não as do treino). */
    template <class What> void owned(app::Session& S, What&& what) {
        if (!mine_.on) { what(); return; }
        const Habits now = habits(S), own = mine_;
        wear(S, own);
        what();
        wear(S, now);
    }
    learn::Ask takeLesson() { return coach_.take(); }
    /** O botão que uma lição marca, onde está agora (sem largura: não se vê). */
    Box spotBox(const app::Session& S, learn::Spot s) const {
        using P = learn::Spot;
        const auto when = [&](Popup p, Btn b, int layer, int frame) { return popup_ == p ? boxOf(S, b, layer, frame) : Box{}; };
        const auto desk = [&](console::Ctl c, int i) { return suite_.on() ? suite_.desk().boxOf(c, i) : Box{}; };
        const auto film = [&](suite::Act a) { return suite_.on() ? suite_.wayTo(S, a) : Box{}; };
        const auto move = [&](moves::Act a) { return S.moving() != app::Session::Moving::Off ? moves_.boxOf(a) : Box{}; };
        switch (s) {
            case P::None: return {};
            case P::AddLayer: return when(Popup::LayerMenu, Btn::Item, -1, 0);
            case P::Voice: return when(Popup::LayerMenu, Btn::Item, -1, kLayerVoice);
            case P::RigGo: return S.moving() == app::Session::Moving::Off ? boxOf(S, Btn::Rig) : Box{};
            case P::RigFK: return rigs_.boxOf(rigs::Key::FK);
            case P::RigPin: return rigs_.boxOf(rigs::Key::Pin);
            case P::RigMirror: return rigs_.boxOf(rigs::Key::Mirror);
            case P::RigTie: return rigs_.boxOf(rigs::Key::Tie);
            case P::RigAuto: return rigs_.boxOf(rigs::Key::Auto);
            case P::VoiceGo: return when(Popup::Voice, Btn::VoiceGo, -1, -1);
            case P::AddSound: return when(Popup::LayerMenu, Btn::Item, -1, 2);
            case P::Effects: return when(Popup::LayerProps, Btn::Item, -1, kPropStyle);
            case P::Bones: return when(Popup::LayerProps, Btn::Item, -1, kPropBones);
            case P::Mesh: return when(Popup::LayerProps, Btn::Item, -1, kPropNet);
            case P::SolidCell: return boxOf(S, Btn::Solid, 1, S.frame());
            case P::NetAuto: return nets_.boxOf(nets::Key::Auto);
            case P::NetCut: return nets_.boxOf(nets::Key::Cut);
            case P::NetLoop: return nets_.boxOf(nets::Key::Loop);
            case P::NetReady: return nets_.boxOf(nets::Key::Ready);
            case P::NetSmudge: return nets_.boxOf(nets::Key::Smudge);
            case P::NetBloat: return nets_.boxOf(nets::Key::Bloat);
            case P::NetHold: return nets_.boxOf(nets::Key::Hold);
            case P::NetRestore: return nets_.boxOf(nets::Key::Restore);
            case P::Motion: return when(Popup::LayerProps, Btn::Item, -1, kPropMove);
            case P::Clip: return when(Popup::LayerStyle, Btn::StyleRow, -1, 2);
            case P::Export: return when(Popup::Main, Btn::Item, -1, kMainOut);
            case P::FilmAdd: return film(suite::Act::Add);
            case P::FilmList: { const Box l = film(suite::Act::List); return l.w > 0 ? l : film(suite::Act::Row); }
            case P::FilmRow: return film(suite::Act::Row);
            case P::FilmPlay: return film(suite::Act::Play);
            case P::FilmBack: return film(suite::Act::Back);
            case P::FilmCamera: return film(suite::Act::Camera);
            case P::FilmRecord: return film(suite::Act::Record);
            case P::FilmDone: return film(suite::Act::Done);
            case P::FilmPiece: {  // a primeira animação do filme
                if (suite_.on()) for (const film::Lane& l : suite_.reel().film().lanes) for (const film::Piece& p : l.pieces) if (p.kind != film::World && !l.sound) return suite_.boxOf(S, suite::Act::Piece, p.id);
                return {};
            }
            case P::FilmDepth: return film(suite::Act::Depth);
            case P::FilmFilter: return film(suite::Act::Filter);
            case P::FilmLook: return suite_.on() ? suite_.boxOf(S, suite::Act::Pick, 3) : Box{};
            case P::FilmSwap: return film(suite::Act::Swap);
            case P::FilmSlider: return film(suite::Act::Slider);
            case P::FilmEffects: return film(suite::Act::Effects);
            case P::FilmShelf: return suite_.on() ? suite_.boxOf(S, suite::Act::Tab, 1 + fx::Glitches) : Box{};
            case P::FilmEnliven: return film(suite::Act::Enliven);
            case P::FilmLeave: return suite_.on() ? suite_.boxOf(S, suite::Act::Tab, 1) : Box{};
            case P::FilmCrop: return film(suite::Act::Crop);
            case P::FilmCorner: return suite_.on() ? suite_.corner(S) : Box{};
            case P::FilmMask: return film(suite::Act::Mask);
            case P::FilmRound: return suite_.on() ? suite_.boxOf(S, suite::Act::Pick, 3) : Box{};
            case P::FilmShape: return suite_.on() ? suite_.middle(S) : Box{};
            case P::FilmCurves: return film(suite::Act::Curves);
            case P::FilmGraph: { const Box b = suite_.on() ? suite_.boxOf(S, suite::Act::Graph) : Box{}; return b.w > 0 ? Box{b.x + b.w * 0.4f, b.y + b.h * 0.4f, b.w * 0.2f, b.h * 0.2f} : b; }
            case P::FilmChannel: return suite_.on() ? suite_.boxOf(S, suite::Act::Channel, 3) : Box{};
            case P::FilmBlend: return film(suite::Act::Blend);
            case P::FilmFreeze: return film(suite::Act::Freeze);
            case P::FilmCoat: return film(suite::Act::Coat);
            case P::FilmRise: return film(suite::Act::Rise);
            case P::FilmSink: return film(suite::Act::Sink);
            case P::FilmKeep: return film(suite::Act::Mark);
            case P::FilmPunch: return suite_.on() ? suite_.boxOf(S, suite::Act::Pick, 1) : Box{};
            case P::FilmBeats: return film(suite::Act::Beats);
            case P::FilmSpeed: return film(suite::Act::Speed);
            case P::FilmFold: return film(suite::Act::Fold);
            case P::FilmDot: return suite_.on() ? suite_.foldDot(S, 5) : Box{};
            case P::FilmMark: return suite_.on() ? suite_.boxOf(S, suite::Act::Stamp) : Box{};
            case P::FilmFigure: return film(suite::Act::Shape);
            case P::FilmHeart: return suite_.on() ? suite_.boxOf(S, suite::Act::Pick, figure::Heart) : Box{};
            case P::FilmNeon: return suite_.on() ? suite_.boxOf(S, suite::Act::Pick, 7) : Box{};
            case P::FilmStyles: return suite_.on() ? suite_.boxOf(S, suite::Act::Tab, 0) : Box{};
            case P::FilmShadow: return suite_.on() ? suite_.boxOf(S, suite::Act::Tab, 5) : Box{};
            case P::FilmStamp: return film(suite::Act::Stamp);
            case P::FilmRun: return film(suite::Act::Run);
            case P::Category: return when(Popup::Library, Btn::Category, -1, 2);
            case P::TabRecent: return when(Popup::Library, Btn::LibraryTab, -1, 1);
            case P::TabMine: return when(Popup::Library, Btn::LibraryTab, -1, 2);
            case P::KeepBrush: return when(Popup::Library, Btn::KeepBrush, -1, -1);
            case P::MyBrush: return when(Popup::Library, Btn::MyBrush, -1, -1);
            case P::PenOpacity: return when(Popup::Size, Btn::Slider, 1, -1);
            case P::PenEven: return when(Popup::Size, Btn::Slider, kEven, -1);
            case P::PenRope: return when(Popup::Size, Btn::Slider, kRope, -1);
            case P::ModeInside: return when(Popup::Size, Btn::DrawMode, -1, 1);
            case P::ModeBehind: return when(Popup::Size, Btn::DrawMode, -1, 2);
            case P::Advanced: return when(Popup::Size, Btn::Advanced, -1, -1);
            case P::TuneSlider: return when(Popup::Tune, Btn::Tune, -1, -1);
            case P::TuneReset: return when(Popup::Tune, Btn::TuneReset, -1, -1);
            case P::ColorHarmony: return when(Popup::Colors, Btn::ColorTab, -1, 1);
            case P::ColorHsb: return when(Popup::Colors, Btn::ColorTab, -1, 2);
            case P::ColorRgb: return when(Popup::Colors, Btn::ColorTab, -1, 3);
            case P::ColorPalettes: return when(Popup::Colors, Btn::ColorTab, -1, 4);
            case P::ColorSlider: return when(Popup::Colors, Btn::Slider, 0, -1);
            case P::ColorBack: return when(Popup::Colors, Btn::ColorBack, -1, -1);
            case P::ColorKeep: return when(Popup::Colors, Btn::KeepColor, -1, -1);
            case P::ColorDrop: return when(Popup::Colors, Btn::Item, -1, -1);
            case P::AddScenery: return when(Popup::LayerMenu, Btn::Item, -1, 1);
            case P::OnionMenu: return when(Popup::LayerMenu, Btn::Item, -1, 3);
            case P::DropperMenu: return when(Popup::LayerMenu, Btn::Item, -1, 4);
            case P::World3D: return when(Popup::LayerMenu, Btn::Item, -1, 5);
            case P::LayerName: return when(Popup::LayerProps, Btn::Item, -1, 0);
            case P::LayerHide: return when(Popup::LayerProps, Btn::Item, -1, 1);
            case P::LayerTwin: return when(Popup::LayerProps, Btn::Item, -1, 2);
            case P::LayerErase: return when(Popup::LayerProps, Btn::Item, -1, 4);
            case P::LayerOpacity: return when(Popup::LayerProps, Btn::Slider, 2, -1);
            case P::LoopOn: return when(Popup::LayerProps, Btn::Time, -1, 0);
            case P::LoopMore: return when(Popup::LayerProps, Btn::Time, -1, 2);
            case P::LoopEnd: return when(Popup::LayerProps, Btn::Time, -1, 3);
            case P::Keep: return when(Popup::LayerProps, Btn::Time, -1, kKeep);
            case P::NameDone: return when(Popup::Rename, Btn::Done, -1, -1);
            case P::Blend: return when(Popup::LayerStyle, Btn::StyleRow, -1, 0);
            case P::BlendMode: return when(Popup::LayerMode, Btn::StyleMode, -1, 1);
            case P::LockAlpha: return when(Popup::LayerStyle, Btn::StyleRow, -1, 1);
            case P::Pixels: return when(Popup::LayerStyle, Btn::Slider, kPixels, -1);
            case P::Glow: return when(Popup::LayerStyle, Btn::StyleRow, -1, 4);
            case P::GlowSize: return when(Popup::LayerStyle, Btn::Slider, kSize, -1);
            case P::GlowInk: return when(Popup::LayerStyle, Btn::StyleRow, -1, 5);
            case P::OnionOn: return when(Popup::Onion, Btn::Item, -1, 0);
            case P::OnionBefore: return when(Popup::Onion, Btn::Slider, 0, -1);
            case P::OnionAfter: return when(Popup::Onion, Btn::Slider, 1, -1);
            case P::OnionDone: return when(Popup::Onion, Btn::Item, -1, 1);
            case P::DropperSlider: return when(Popup::Dropper, Btn::Slider, 0, -1);
            case P::DropperDone: return when(Popup::Dropper, Btn::Item, -1, 2);
            case P::FrameTwice: return when(Popup::FrameMenu, Btn::Item, -1, frames::Twice);
            case P::FrameCopy: return when(Popup::FrameMenu, Btn::Item, -1, frames::Copy);
            case P::FramePaste: return when(Popup::FrameMenu, Btn::Item, -1, frames::PasteRight);
            case P::FrameNew: return when(Popup::FrameMenu, Btn::Item, -1, frames::NewRight);
            case P::FrameErase: return when(Popup::FrameMenu, Btn::Item, -1, frames::Erase);
            case P::FrameMany: return when(Popup::FrameMenu, Btn::Item, -1, frames::Many);
            case P::Import: return when(Popup::Main, Btn::Item, -1, 0);
            case P::ImportZip: return when(Popup::Main, Btn::Item, -1, 1);
            case P::Guides: return when(Popup::Main, Btn::Item, -1, 2);
            case P::ExportGif: return when(Popup::Export, Btn::ExportKind, -1, 1);
            case P::ExportPng: return when(Popup::Export, Btn::ExportKind, -1, 2);
            case P::ExportClear: return when(Popup::Export, Btn::ExportClear, -1, -1);
            case P::SoundVolume: return when(Popup::Sound, Btn::Slider, 6, -1);
            case P::SoundFade: return when(Popup::Sound, Btn::Slider, 7, -1);
            case P::SoundFollow: return when(Popup::Sound, Btn::SoundFollow, -1, -1);
            case P::Between: return when(Popup::FrameMenu, Btn::Item, -1, frames::Between);
            case P::BetweenMore: return boxOf(S, Btn::Between, -1, kMore);
            case P::BetweenMake: return boxOf(S, Btn::Between, -1, kMake);
            case P::SoundMouth: return when(Popup::Sound, Btn::SoundAct, -1, 3);
            case P::MouthPick: return boxOf(S, Btn::Mouth, -1, S.mouthNow() == mouth::O ? mouth::A : mouth::O);
            case P::SoundSplit: return when(Popup::Sound, Btn::SoundAct, -1, 0);
            case P::SoundTwin: return when(Popup::Sound, Btn::SoundAct, -1, 1);
            case P::SoundErase: return when(Popup::Sound, Btn::SoundAct, -1, 2);
            case P::TuneTab: { if (popup_ != Popup::Tune) return {}; const brushspec::Knobs k = knobs(S); const std::vector<int> v = tuning::tabs(k.can, tuneNow(S, k), rubberOf(S)); return v.size() > 2 ? boxOf(S, Btn::TuneTab, -1, v[2]) : Box{}; }
            case P::MovePrev: return move(moves::Act::Prev);
            case P::MoveCurve: return move(moves::Act::Curve);
            case P::MoveEase: return moves_.easing() ? moves_.boxOf(moves::Act::Ease, motion::Overshoot) : Box{};
            case P::MoveFade: return move(moves::Act::Fade);
            case P::MoveSlider: return move(moves::Act::Slider);
            case P::FilmRuler: return suite_.on() ? suite_.ruler() : Box{};
            case P::FilmOther: { if (!suite_.on()) return {}; for (const film::Lane& l : suite_.reel().film().lanes) for (const film::Piece& p : l.pieces) if (p.id != suite_.reel().chosen && !l.sound) return suite_.boxOf(S, suite::Act::Piece, p.id); return {}; }
            case P::FilmJoint: { if (!suite_.on()) return {}; for (const film::Lane& l : suite_.reel().film().lanes) for (const film::Piece& p : l.pieces) if (const Box b = suite_.boxOf(S, suite::Act::Joint, p.id); b.w > 0) return b; return {}; }
            case P::FilmPassage: return suite_.on() ? suite_.boxOf(S, suite::Act::Pick, 1) : Box{};
            case P::FilmRhythm: return suite_.on() ? suite_.boxOf(S, suite::Act::Rhythm, motion::Overshoot) : Box{};
            case P::FilmFace: return suite_.on() ? suite_.boxOf(S, suite::Act::Face, 1) : Box{};
            case P::FilmInk: return suite_.on() ? suite_.boxOf(S, suite::Act::Ink, 4) : Box{};
            case P::FilmTyped: return suite_.on() ? suite_.boxOf(S, suite::Act::Face, text::Faces::kCount + 1) : Box{};
            case P::PhotoRetouch: return film(suite::Act::Retouch);
            case P::PhotoSlice: return film(suite::Act::Slice);
            case P::PhotoEye: return film(suite::Act::Eye);
            case P::PhotoDown: return film(suite::Act::Down);
            case P::PhotoOut: return film(suite::Act::Export);
            case P::PhotoOk: return suite_.on() && suite_.dark().on() ? suite_.dark().okBox() : Box{};
            case P::PhotoVivid: return suite_.on() && suite_.dark().on() ? suite_.dark().reach(retouch::Vivid) : Box{};
            case P::PhotoSquare: return suite_.on() && suite_.dark().on() ? suite_.dark().reach(1) : Box{};
            case P::PhotoTurn: case P::PhotoBefore: return suite_.on() && suite_.dark().on() ? suite_.dark().sideBox(0) : Box{};
            case P::PhotoLean: return suite_.on() && suite_.dark().on() ? suite_.dark().sliderBox(0) : Box{};
            case P::FilmMove: return film(suite::Act::Move);
            case P::FilmCut: return film(suite::Act::Cut);
            case P::FilmTwice: return film(suite::Act::Twice);
            case P::FilmLift: return film(suite::Act::Lift);
            case P::FilmMany: return film(suite::Act::Many);
            case P::FilmGroup: return film(suite::Act::Group);
            case P::FilmTrash: return film(suite::Act::Trash);
            case P::FilmUndo: return film(suite::Act::Undo);
            case P::FilmPrev: return film(suite::Act::Prev);
            case P::FilmEase: return film(suite::Act::Ease);
            case P::FilmFade: return film(suite::Act::Fade);
            case P::FilmVolume: return film(suite::Act::Volume);
            case P::FilmReset: return film(suite::Act::Reset);
            case P::FilmEnd: return film(suite::Act::Right);
            case P::FilmWords: return film(suite::Act::Words);
            case P::FilmStyle: return film(suite::Act::Style);
            case P::FilmPicture: return film(suite::Act::Picture);
            case P::FilmSound: return film(suite::Act::Sound);
            case P::FilmWorld: return film(suite::Act::World);
            case P::FilmMic: return film(suite::Act::Mic);
            case P::FilmFoley: return film(suite::Act::Foley);
            case P::FilmVocal: return film(suite::Act::Vocal);
            case P::FilmVoice: if (suite_.on()) for (const film::Lane& l : suite_.reel().film().lanes) for (const film::Piece& p : l.pieces) if (p.kind == film::Sound) return suite_.boxOf(S, suite::Act::Piece, p.id); return {};
            case P::DeskReady: return desk(console::Ctl::Pad, 3);
            case P::DeskClean: return desk(console::Ctl::Tab, 1);
            case P::DeskNoise: return desk(console::Ctl::Knob, vocal::Clean);
            case P::DeskPauses: return desk(console::Ctl::Pauses, 0);
            case P::DeskPad: return desk(console::Ctl::Pad, 0);
            case P::DeskJoin: return desk(console::Ctl::Join, 0);
            case P::DeskOk: return desk(console::Ctl::Ok, 0);
            case P::FilmSeat: return film(suite::Act::Seat);
            case P::MoveNext: return move(moves::Act::Next);
            case P::MoveKey: return move(moves::Act::Ruler);
            case P::MovePlay: return move(moves::Act::Play);
            case P::MoveDone: return move(moves::Act::Done);
            default: break;
        }
        if (suite_.on() || S.moving() != app::Session::Moving::Off) return {};
        switch (s) {
            case P::Brush: return boxOf(S, Btn::Brush);
            case P::Eraser: return boxOf(S, Btn::Eraser);
            case P::Lasso: return boxOf(S, Btn::Lasso);
            case P::Swatch: return boxOf(S, Btn::Swatch);
            case P::Fit: return boxOf(S, Btn::Fit);
            case P::More: return boxOf(S, Btn::More);
            case P::Layer: return boxOf(S, Btn::Layer, S.layer());
            case P::AddFrame: return boxOf(S, Btn::AddFrame);
            case P::Play: return boxOf(S, Btn::Play);
            case P::Hold: return boxOf(S, Btn::Hold);
            case P::Menu: return boxOf(S, Btn::Menu);
            case P::Wand: return boxOf(S, Btn::Picked, -1, kWand);
            case P::AreaFill: return boxOf(S, Btn::Picked, -1, kFill);
            case P::Prev: return boxOf(S, Btn::Prev);
            case P::Next: return boxOf(S, Btn::Next);
            case P::Undo: return boxOf(S, Btn::Undo);
            case P::Redo: return boxOf(S, Btn::Redo);
            case P::Camera: return boxOf(S, Btn::Camera);
            case P::Reference: return boxOf(S, Btn::Reference);
            case P::BarTab: return boxOf(S, Btn::BarTab);
            case P::PanelTab: return boxOf(S, Btn::PanelTab);
            case P::Expand: return boxOf(S, Btn::Expand);
            case P::Loose: return boxOf(S, Btn::Loose);
            case P::RectPick: return boxOf(S, Btn::Picked, -1, kRect);
            case P::CopyPick: return boxOf(S, Btn::Picked, -1, kCopy);
            case P::PastePick: return boxOf(S, Btn::Picked, -1, kPaste);
            case P::AllPick: return boxOf(S, Btn::Picked, -1, kAll);
            case P::NonePick: return boxOf(S, Btn::Picked, -1, kNone);
            case P::LeanPick: return boxOf(S, Btn::Picked, -1, kLean);
            case P::FlipAcross: return boxOf(S, Btn::Picked, -1, kFlipH);
            case P::FlipDown: return boxOf(S, Btn::Picked, -1, kFlipV);
            case P::AreaErase: return boxOf(S, Btn::Picked, -1, kErase);
            case P::AreaInvert: return boxOf(S, Btn::Picked, -1, kInvert);
            case P::Cell: return boxOf(S, Btn::Frame, S.layer(), S.frame());
            case P::Chosen: return boxOf(S, Btn::Frames);
            case P::Strip: return arrange(S).strip;
            case P::LayerGrip: return boxOf(S, Btn::LayerGrip, S.layer());
            case P::SoundMute: return boxOf(S, Btn::Sound, static_cast<int>(tracks::Part::Mute));
            case P::SoundClip: {  // o pedaço escolhido, ou o primeiro
                Box first{};
                for (int i = 0; const pdoc::Clip* c = tracks::Rows::nth(S, i); ++i) if (const Box b = boxOf(S, Btn::Sound, static_cast<int>(tracks::Part::Clip), i); b.w > dp(12)) { if (c->id == rows_.chosen) return b; if (first.w <= 0) first = b; }
                return first;
            }
            case P::Studio: return boxOf(S, Btn::Studio);
            default: return {};
        }
    }
    const reference::Window& reference() const { return ref_; }
    const font::Font& letters() const { return font_; }
    /** O projeto está gravado e vai fechar-se: nada do que ainda vinha a caminho interessa. */
    void part(app::Session& S) { listener_.drop(); suite_.part(S); }
    /** Abriu-se outro projeto: nada do que estava a meio passa para ele. */
    void enter(app::Session& S) {
        release();
        coach_.stop();
        suite_.drop();
        came_.reset();
        films_.clear();
        fresh_ = false;
        loader_.stop();
        listener_.drop();
        rows_.leave();
        framed_ = false;
        film_.reset();
        ref_.drop();
        album_.forget();
        tuning_ = false;
        reading_ = false;
        popup_ = Popup::None;
        keys_ = leaving_ = false;
        scroll_ = 0;
        seenFrame_ = seenLength_ = seenLayer_ = seenLayers_ = -1;
        vpos_ = vgoal_ = vspeed_ = 0;
        settling_ = false;
        if (w_ > 0) fit(S);
    }
    /** Pediu-se para voltar aos projetos? Lê-se uma vez. */
    /** A ferramenta do Pro que se quis usar sem o ter; -1 = nenhuma. Lê-se uma vez. */
    int takeLocked() { return std::exchange(locked_, -1); }
    bool takeLeaving() { const bool l = leaving_; leaving_ = false; return l; }
    /** O botão de voltar do telemóvel: fecha o que estiver aberto. false = não havia nada. */
    bool back(app::Session& S) {
        if (keys_) { keys_ = false; return true; }
        if (popup_ == Popup::Exporting) { stop_ = true; popup_ = Popup::None; return true; }
        if (loader_.active()) { cancelImport(S); return true; }
        if (popup_ == Popup::Hearing) { quitHearing(); return true; }
        if (popup_ == Popup::Voice) { quitVoice(S); return true; }
        if (S.betweening()) return true;
        if (between_.on) { between_ = {}; return true; }
        if (popup_ != Popup::None) { release(); popup_ = Popup::None; return true; }
        if (suite_.on()) { suite_.back(S); serveStudio(S, tickT_); return true; }
        if (S.moving() != app::Session::Moving::Off) {
            if (rigs_.open()) rigs_.shut();
            else if (nets_.open()) nets_.shut();
            else if (moves_.open() != moves::Bar::Open::None) moves_.shut();
            else { if (S.playing()) S.play(false, tickT_); S.endMoving(); unframe(S); }
            return true;
        }
        if (S.picked()) { S.unpick(); return true; }
        if (cutting(S) && !coach_.on()) { openStudio(S, tickT_); return true; }
        return false;
    }
    sound::Recorder& voice() { return voice_; }
    void stopImport(app::Session& S) { if (loader_.active()) cancelImport(S); listener_.finish(); }

    // ---------- exportar ----------
    enum class Out : int { None, Film, Gif, Images, Project, Png, Jpg };
    Out exportKind = Out::Film;
    int exportSide = 1080;  // o tamanho escolhido, 480, 720 ou 1080: o lado menor da imagem
    int exportRate = 0;     // no Studio, as imagens por segundo; 0 = as que o filme pede
    bool exportGuides = false, exportClear = false;  // com as guias por cima; sem o papel (só nas imagens)
    bool guidesOut() const { return exportGuides && !justVideo(); }
    bool clearOut() const { return exportClear && (!justVideo() || exportKind == Out::Png); }
    /** O lado maior de uma fotografia que se exporta; 0 = tal como está. */
    int photoOut() const { return photoSides()[static_cast<size_t>(std::min(photoSide_, sides() - 1))]; }
    /** O lado menor do que se exporta. Um GIF não comprime como um vídeo: os dois tamanhos dele são mais pequenos. */
    static constexpr int sideOf(int i) { return i == 0 ? 480 : i == 1 ? 720 : 1080; }
    int sides() const { return photo() ? static_cast<int>(photoSides().size()) : exportKind == Out::Gif ? 2 : 3; }  // um GIF não passa dos 720
    int exportHeight() const { return std::min(exportSide, sideOf(sides() - 1)); }
    /** Mostra o que se pode exportar. */
    void askExport(app::Session& S) {
        release(); S.unpick(); popup_ = Popup::Export;
        const bool still = exportKind == Out::Png || exportKind == Out::Jpg;
        if (photo() != still) exportKind = photo() ? Out::Jpg : Out::Film;
        if (!photo()) return;
        const film::Trimmed& c = suite_.reel().film().cut;
        const field::Field f = suite_.screen(S);
        photoW_ = c.on ? std::max(1, static_cast<int>(std::lround(c.w))) : f.fw; photoH_ = c.on ? std::max(1, static_cast<int>(std::lround(c.h))) : f.fh;
        photoSide_ = 0;
    }
    /** O que se pediu; lê-se uma vez. Quem exporta responde com [exporting] e, no fim, [exported]. */
    Out takeExport() { return std::exchange(out_, Out::None); }
    bool takeStop() { return std::exchange(stop_, false); }
    /** [total] 0 = não se conta. */
    void exporting(int done, int total) { popup_ = Popup::Exporting; outDone_ = done; outTotal_ = total; }
    /** Acabou (bem ou mal): o painel fecha-se sozinho e fica só a mensagem pequena. */
    void exported(const std::string& text, int64_t t) { popup_ = Popup::None; announce(text, t, 3000); }

    bool waitingImport() const { return loader_.active() || reading_ || popup_ == Popup::Hearing; }
    const tracks::Rows& sounds() const { return rows_; }

    /** Pediu-se um vídeo da galeria: alguém o tem de abrir (noutro fio) e responder com [offer]. Lê-se uma vez. */
    media::Finder::Open takeSeek() { media::Finder::Open s = std::move(seek_); seek_ = nullptr; return s; }
    bool seeking() const { return static_cast<bool>(seek_); }
    /** Está-se a abrir um vídeo ou um ZIP: mostra-se isso, até ao [offer]. */
    void reading(app::Session& S) { closeStudio(S); release(); S.unpick(); film_.reset(); reading_ = true; popup_ = Popup::Film; }
    /** Já se abriu: pergunta para onde vai. Nulo = não se conseguiu. */
    void offer(app::Session& S, std::shared_ptr<media::Reel> reel, int64_t t) {
        if (!reading_) return;  // entretanto desistiu-se
        reading_ = false;
        film_ = std::move(reel);
        if (!film_) { popup_ = Popup::None; announce(tr("Não se conseguiu ler este ficheiro"), t, 4000); }
        else if (film_->space()) {  // um cenário também não: vai para o Studio
            popup_ = Popup::None;
            const std::shared_ptr<media::Reel> all = std::exchange(film_, nullptr);
            auto& s = static_cast<media::Space&>(*all);
            if (locked(pro::Solid)) return;
            if (!s.opened.ready) { announce(tr(scenery::why(s.opened.trouble)), t, 5000); return; }
            openStudio(S, t);
            if (!suite_.on() || !suite_.space(S, s.name, std::move(s.file), s.opened.ready)) announce(tr("Não se conseguiu ler este cenário"), t, 4000);
        }
        else if (film_->tune()) {  // um som não se pergunta: vai para a timeline
            std::string name = film_->name;
            hearSong(S, std::move(name), 0, [reel = std::exchange(film_, nullptr)](std::vector<uint8_t>* f) { int64_t late; return reel->sound(f, &late); });
        }
    }
    /** Quer-se um projeto novo com isto? Lê-se uma vez. */
    std::shared_ptr<media::Reel> takeProject() { return wantsProject_ ? (wantsProject_ = false, std::move(film_)) : nullptr; }
    /** Começa a importar para uma camada nova. [room]: quanto espaço livre há (negativo = não se sabe). */
    void bring(app::Session& S, std::shared_ptr<media::Reel> reel, int64_t t, int64_t room = -1) {
        std::vector<media::Loader::Want> what = reel->plan(S.fps());
        // uma imagem ocupa perto de 1 byte por cada 4 píxeis, e há sempre uma cópia de segurança do projeto
        const int64_t need = reel->video() ? static_cast<int64_t>(what.size()) * reel->w * reel->h / 2 : 0;
        if (what.empty() || (room >= 0 && need + (int64_t{100} << 20) > room)) {
            popup_ = Popup::None;
            announce(tr("Não há espaço no telemóvel para importar isto"), t, 5000);
            return;
        }
        layerName_ = reel->name;
        S.beginImages();
        if (reel->video()) {  // o som do vídeo vem com ele, numa faixa
            auto h = std::make_shared<sound::Heard>();
            h->name = reel->name;
            listener_.start(h, S.sound().folder(), [reel, raw = h.get()](std::vector<uint8_t>* f) { return reel->sound(f, &raw->late); });
        }
        loader_.start([reel](int64_t i, media::Loaded* out) { return reel->load(static_cast<size_t>(i), out); }, std::move(what));
        popup_ = Popup::Photos;
    }
    /** Quanto espaço livre há no telemóvel (quem trata do disco diz). */
    std::function<int64_t()> room;
    /** As cenas 3D feitas na app (quem é e como se chama), e como se abre uma. */
    std::function<std::vector<std::pair<std::string, std::string>>()> scenes;
    std::function<media::Finder::Open(const std::string& id, const std::string& name)> scene;
    /** Há miniaturas a fazer noutro fio: vale a pena voltar daqui a pouco. */
    bool waiting() const { return coach_.moving() || rolling_ || heeding_ || loader_.active() || (suite_.on() && clip::stills().working()) || suite_.listening() || thumbs_.working() || thumbs_.ready() || solids_.working() || (suite_.on() && (suite_.close.working() || suite_.close.ready())); }
    /** Espera por elas (para os testes). */
    void finishThumbs() { thumbs_.wait(); solids_.wait(); suite_.close.wait(); }
    /** Está uma camada levantada, à espera de lugar. */
    bool lifting() const { return lifted_ >= 0; }
    bool expanded() const { return expanded_; }
    /** Os pincéis usados há pouco e os guardados: vivem num ficheiro à parte ([brushlist::save]). */
    brushlist::Lists penLists, rubberLists;
    /** De onde vêm as imagens do telemóvel (nulo: não há). */
    media::Source* photos = nullptr;
    const std::string& query() const { return find_.text; }
    /** O campo onde se está a escrever, ou nulo: enquanto houver um, o teclado do telemóvel está aberto. */
    typing::Field* typing() { if (suite_.on()) if (typing::Field* f = suite_.typing()) return f; return popup_ == Popup::Rename ? &name_ : popup_ == Popup::Library && keys_ ? &find_ : nullptr; }
    void typed(const app::Session& S, const std::string& text, size_t caret, bool all) {
        typing::Field* f = typing();
        if (!f) return;
        const bool changed = f->text != text;
        f->receive(text, caret, all);
        if (changed && f == suite_.typing()) suite_.typed();
        if (changed && f == &find_) { listScroll_ = 0.f; scrollLibrary(S, false, 0.f); }
    }
    /** Acabou-se de escrever: a tecla do teclado, o botão OK, ou o teclado fechou-se. */
    void endTyping(app::Session& S) {
        if (suite_.on() && suite_.typing()) { suite_.endWriting(S); return; }
        if (popup_ == Popup::Rename) { applyName(S); popup_ = Popup::None; }
        else if (keys_) { keys_ = false; scrollLibrary(S, false, 0.f); }
    }
    /** Quanto do ecrã o teclado tapa, em píxeis (0 = não se sabe). */
    void covered(float px) { keyboard_ = px; suite_.covered(px); }
    /** As cores usadas há pouco e as guardadas: vivem num ficheiro à parte ([colors::save]). */
    colors::Lists inks;
    /** Onde está um comando (para os testes). */
    Box boxOf(const app::Session& S, Btn b, int layer = -1, int frame = -1) const {
        const Layout L = arrange(S);
        for (const Zone& z : L.zones)
            if (z.hit.b == b && (layer < 0 || z.hit.layer == layer) && (frame < 0 || z.hit.frame == frame)) return z.box;
        return {};
    }

    /** Devolve true se há algo novo a desenhar (toque longo, aviso que expira). */
    bool tick(app::Session& S, int64_t tMs) {
        const bool taught = coach_.on() && coach_.tick(learnNow(S), tMs);
        return ticking(S, tMs) || taught;
    }
    bool ticking(app::Session& S, int64_t tMs) {
        bool redraw = false;
        S.dp = density;
        const float dt = static_cast<float>(std::max<int64_t>(0, std::min<int64_t>(50, tMs - tickT_)));
        tickT_ = tMs;
        tintGlow(S);
        if (std::exchange(waking_, false) && !suite_.on() && pro::may()) {
            if (S.rig().empty()) announce(tr("Desenha cada parte do corpo na sua camada e toca em Animar"), tMs, 6000);
            else startMoving(S, app::Session::Moving::Bones, tMs);
            redraw = true;
        }
        if (suite_.on()) {
            std::string name;
            suite_.layout(static_cast<float>(w_), static_cast<float>(h_), insetTop_, insetBottom_);
            redraw = suite_.tick(S, tMs, dt, &name);
            if (!name.empty()) announce(name, tMs, kToastMs);
            if (popup_ == Popup::Photos || album_.waiting()) redraw = tickPhotos(S, tMs) || redraw;
            redraw = tickSound(S, tMs) || redraw;
            if (!suite_.holding() && (thumbs_.ready() || suite_.close.ready())) redraw = true;
            if (!toast_.empty() && tMs >= toastUntil_) { toast_.clear(); redraw = true; }
            return redraw;
        }
        redraw = glideOn(S, dt, tMs);
        { const int way = S.sound().calm(tMs); heeding_ = way != 0; clip::booth().rolling = S.playing() || way > 0; }
        if (S.moving() != app::Session::Moving::Off) {
            std::string name;
            place(S);
            redraw = moves_.tick(S, tMs, dt, &name) || redraw;
            redraw = rigs_.tick(tMs, &name) || redraw;
            redraw = nets_.tick(tMs, &name) || redraw;
            redraw = S.kneading() || redraw;
            if (!name.empty()) announce(name, tMs, kToastMs);
            if (S.takeRefused()) { announce(S.refusal(), tMs, kToastMs); redraw = true; }
            if (!toast_.empty() && tMs >= toastUntil_) { toast_.clear(); redraw = true; }
            return redraw;
        }
        if (ptr_ >= 0 && !dragging_ && !longDone_ && tMs - downT_ >= kLongPressMs && (down_.b == Btn::Layer || down_.b == Btn::LayerGrip)) {
            longDone_ = true;
            lift(S, down_.layer);
            redraw = true;
        }
        if (lifted_ >= 0) redraw = carry(S, dt) || redraw;
        else if (settling_) settle(dt);
        if (!S.strokeActive() && !S.navigating() && (thumbs_.ready() || solids_.ready(S))) redraw = true;  // mostram-se quando a mão levanta
        if (dropper_.tick(S, [&](uint32_t was, uint32_t now) { inks.used(was); inks.used(now); })) redraw = true;
        if (S.takeMissed()) { say(S.lassoWand ? tr("Toca dentro da folha") : tr("O laço não apanhou nada"), tMs); redraw = true; }
        if (S.wandTuning()) {
            const std::string s = looseness(S);
            if (toast_ != s) redraw = true;
            say(s, tMs);
        }
        if (S.takeRefused()) { announce(S.refusal(), tMs, kToastMs); redraw = true; }
        if (ptr_ >= 0 && !dragging_ && !longDone_ && tMs - downT_ >= kLongPressMs && (down_.b == Btn::Brush || down_.b == Btn::Eraser)) {
            longDone_ = true;
            S.tool = down_.b == Btn::Brush ? app::Tool::Pen : app::Tool::Eraser;
            openLibrary(S);
            lastTap_ = down_.b; lastTapT_ = tMs - kTwiceMs;
            redraw = true;
        }
        if (ptr_ >= 0 && ptr2_ < 0 && !dragging_ && !longDone_ && tMs - downT_ >= kLongPressMs && (down_.b == Btn::Frame || down_.b == Btn::Hold) && !S.playing() && popup_ == Popup::None) {  // segurar num frame: levanta-o
            if (const Hit under = hitAt(arrange(S), dx0_, dy0_, Btn::Hold); under.b == Btn::Frame) down_ = under;  // a pega está por cima do frame atual
        }
        if (ptr_ >= 0 && ptr2_ < 0 && !dragging_ && !longDone_ && tMs - downT_ >= kLongPressMs && down_.b == Btn::Frame && !S.playing() && popup_ == Popup::None) {
            longDone_ = true;
            if (frames::Pick::real(S, down_.layer, down_.frame)) {
                holdBarX_ = arrange(S).bar.x;
                S.setLayer(down_.layer);
                carried_ = false;
                frames_.lift(S, framesView(S, arrange(S)), down_.frame, dx0_, dy0_);
                vpos_ = listAt(S, vpos_);  // a lista abre-se, para se ver onde pousar
            }
            else { frames_.clear(); say(pdoc::Doc::loops(S.document().layers[static_cast<size_t>(down_.layer)]) ? tr("Só se mexe nos frames originais do loop") : tr("Esta camada não tem um frame aqui"), tMs); }
            redraw = true;
        }
        if (ptr_ >= 0 && !dragging_ && !longDone_ && tMs - downT_ >= kLongPressMs && down_.b == Btn::Frames && !frames_.armed()) {
            longDone_ = true;
            holdBarX_ = arrange(S).bar.x;
            carried_ = false;
            frames_.grab(S, framesView(S, arrange(S)), dx0_, dy0_, true);
            vpos_ = listAt(S, vpos_);
            redraw = true;
        }
        if (ptr_ >= 0 && !dragging_ && !longDone_ && tMs - downT_ >= kLongPressMs && down_.b == Btn::Reference) {  // segurar: escolher outra
            longDone_ = true;
            openPhotos(S, tMs, true);
            redraw = true;
        }
        if (const reference::Window::Loaded l = ref_.poll(); l != reference::Window::Loaded::No) {
            if (l == reference::Window::Loaded::Failed) say(tr("Não se conseguiu abrir a imagem"), tMs);
            redraw = true;
        }
        if (ptr_ >= 0 && !dragging_ && !longDone_ && tMs - downT_ >= kLongPressMs) {
            if (const char* const n = nameOf(down_)) { longDone_ = true; announce(n, tMs, kToastMs); redraw = true; }  // segurar num desenho diz o que ele é
        }
        if (popup_ == Popup::Photos || album_.waiting()) redraw = tickPhotos(S, tMs) || redraw;
        redraw = tickSound(S, tMs) || redraw;
        if (rows_.holding() || (frames_.holding() && dragging_)) redraw = pull(S, dt) || redraw;
        if (popup_ != Popup::Film) reading_ = false;
        if (pending()) redraw = true;
        if (!toast_.empty() && tMs >= toastUntil_) { toast_.clear(); redraw = true; }
        return redraw;
    }

    /** Volta aos pincéis da última vez ("-" = os de base); um id desconhecido fica no de base. */
    void restoreBrushes(app::Session& S, const char* pen, float w, float o, const char* rubber, float ew, float eo) {
        const app::Tool was = S.tool;
        for (const bool er : {false, true}) {
            const library::Brush* b = library::find(er ? rubber : pen);
            S.tool = er ? app::Tool::Eraser : app::Tool::Pen;
            choose(S, b ? static_cast<int>(b - library::kBrushes) : -1);
            const float size = er ? ew : w, strength = er ? eo : o;
            if (size >= kMinSize && size <= kMaxSize) (er ? S.eraserWidth : S.width) = size;
            if (strength > 0.f && strength <= 1.f) (er ? S.eraserOpacity : S.opacity) = strength;
        }
        S.tool = was;
    }

    /** Mensagem curta em baixo, que desaparece sozinha ao fim de [ms]. */
    /** Um projeto Boneco abre-se já no esqueleto; sem ele, diz-se por onde se começa. */
    void wake() { waking_ = true; }
    void announce(const std::string& text, int64_t tMs, int64_t ms) { toast_ = text; toastUntil_ = tMs + ms; }

    /** Toque. Devolve true se a interface consumiu o evento (a sessão não o vê). */
    bool touch(app::Session& S, int action, int id, float x, float y, int64_t tMs) {
        if (coach_.touch(action, id, x, y)) return true;
        if (coach_.on()) coach_.watch(action == app::Down ? 0 : action == app::Move ? 1 : action == app::Up ? 2 : 3, id, x, y, action == app::Down && coach_.now() ? spotBox(S, coach_.now()->spot) : Box{});
        const bool mine = touching(S, action, id, x, y, tMs);
        tintGlow(S);
        return mine;
    }
    bool touching(app::Session& S, int action, int id, float x, float y, int64_t tMs) {
        if (suite_.on() && (suite_.holding() || (popup_ == Popup::None && ptr_ < 0 && !loader_.active()))) {
            suite_.layout(static_cast<float>(w_), static_cast<float>(h_), insetTop_, insetBottom_);
            suite_.touch(S, action, id, x, y, tMs);
            serveStudio(S, tMs);
            return true;
        }
        if (S.moving() != app::Session::Moving::Off) { place(S); const bool mine = rigs_.touch(S, action, id, x, y, tMs) || nets_.touch(S, action, id, x, y, tMs) || moves_.touch(S, action, id, x, y, tMs); unframe(S); fromBones(S, tMs); return mine; }
        if (S.betweening()) return true;  // os desenhos do meio ainda se estão a pintar
        if (tie(S, action, id, x, y)) return true;
        if ((ref_.holding() || (action == app::Down && popup_ == Popup::None && !loader_.active())) && ref_.touch(action, id, x, y, tMs)) return true;
        if (action == app::Down) halt();
        if (action == app::Down) {
            if (ptr_ >= 0) return startPinch(S, id, x, y);
            const Layout L = arrange(S);
            const Hit h = hitAt(L, x, y);
            if ((loader_.active() && h.b != Btn::PhotoStop) || (popup_ == Popup::Exporting && h.b != Btn::ExportStop) || (popup_ == Popup::Hearing && h.b != Btn::SongStop) || (voice_.on() && h.b != Btn::VoiceGo && h.b != Btn::VoiceQuit)) { ptr_ = id; down_ = Hit{Btn::Swallow}; downT_ = tMs; dragging_ = false; return true; }  // a folha é da importação
            if (popup_ == Popup::Library && (lastTap_ == Btn::Brush || lastTap_ == Btn::Eraser)) {
                // a biblioteca abriu-se com um toque na ferramenta: o segundo, logo a seguir, passa para as configurações; mais tarde, fecha-o
                const bool soon = tMs - lastTapT_ < kTwiceMs && std::hypot(x - lx_, y - ly_) < dp(24);
                if (soon || (h.b == lastTap_ && !L.popup.has(x, y))) {
                    popup_ = soon ? Popup::Size : Popup::None;
                    sizeFrom_ = lastTap_;
                    lastTap_ = Btn::None;
                    ptr_ = id; down_ = Hit{Btn::Blank}; downT_ = tMs; dragging_ = false; longDone_ = true;
                    dx0_ = lx_ = x; dy0_ = ly_ = y;
                    return true;
                }
            }
            if (popup_ != Popup::None && !L.popup.has(x, y)) {  // tocar fora fecha, sem desenhar
                if (popup_ == Popup::Rename) applyName(S);
                popup_ = Popup::None;
                endPick(S);
                if (h.b == Btn::None || suite_.on()) { ptr_ = id; down_ = Hit{Btn::Blank}; downT_ = tMs; dragging_ = false; return true; }
            }
            if (frames_.on(S) && h.b != Btn::Frames && h.b != Btn::Frame && !(popup_ == Popup::FrameMenu && L.popup.has(x, y))) {  // tocar fora larga os frames escolhidos, sem desenhar
                frames_.clear();
                if (h.b == Btn::None) { ptr_ = id; down_ = Hit{Btn::Blank}; downT_ = tMs; dragging_ = false; return true; }
            }
            if (h.b == Btn::None) return false;
            ptr_ = id; down_ = h; downT_ = tMs; dragging_ = false; longDone_ = false;
            dx0_ = lx_ = x; dy0_ = ly_ = y; acc_ = 0.f;
            if (h.b == Btn::Layer || h.b == Btn::LayerGrip) { settling_ = false; vspeed_ = 0.f; moveT_ = tMs; }  // o dedo pára a lista
            pickFrom_ = S.color;
            if (h.b == Btn::Slider || h.b == Btn::Tune) slide(S, L, h, x);
            if (h.b == Btn::Loose) loosen(S, L, y, tMs);
            if (h.b == Btn::Wheel) {
                onRing_ = ringAt(L, x, y);
                if (colorTab_ == ColorTab::Harmony) holdDisc(S, L, x, y);
                pick(S, L, x, y);
            }
            if (h.b == Btn::Hold || h.b == Btn::Sound) holdBarX_ = L.bar.x;
            return true;
        }
        if (id != ptr_ && id != ptr2_) return false;
        if (action == app::Cancel) {
            if (popup_ == Popup::Colors && (down_.b == Btn::Wheel || down_.b == Btn::Slider)) S.color = pickFrom_;
            rows_.drop(S, false); S.endTracks(false); frames_.drop(S, false);
            S.endOpacity(false); seenLayer_ = -1; release(); return true; }
        if (ptr2_ >= 0) { pinch(S, action, id, x, y); return true; }
        if (!dragging_ && std::hypot(x - dx0_, y - dy0_) > dp(8)) dragging_ = true;
        if (action == app::Move) {
            if (dragging_) { drag(S, x, y, tMs); lx_ = x; ly_ = y; }  // até passar a folga, o último ponto é o do toque
            return true;
        }
        Hit d = down_;
        const bool dragged = dragging_, longDone = longDone_;
        if (dragged) drop(S, x, y, tMs);
        if (frames_.holding()) { if (frames_.carrying()) { seenLayer_ = -1; ++carries_; } frames_.drop(S, dragged); }
        if (d.b == Btn::Slider) { S.endOpacity(true); S.endTracks(true); }
        if (lifted_ >= 0) seenLayer_ = -1;  // a lista fecha-se: volta a mostrar a camada que se moveu
        release();
        if (!dragged && !longDone) {
            const Layout now = arrange(S);
            if (d.b == Btn::Hold) {  // um toque simples na zona da pega vale o que está por baixo (o frame)
                d = hitAt(now, x, y, Btn::Hold);
                if (d.b != Btn::None) tap(S, d, tMs);
            } else if (hitAt(now, x, y) == d) {
                tap(S, d, tMs);
            }
            endPick(S);
        }
        return true;
    }

    /**
     * Um segundo dedo pousou na folha logo a seguir a um dedo num botão: é um zoom em que o primeiro caiu na interface.
     * Larga o botão (não o aciona) e devolve onde está esse dedo, para quem chama começar o zoom com os dois.
     */
    bool yieldToCanvas(app::Session& S, float x, float y, int64_t tMs, int* id, float* px, float* py) {
        if (suite_.on() || ptr_ < 0 || ptr2_ >= 0 || dragging_ || longDone_ || down_.b == Btn::Swallow || tMs - downT_ > kPinchJoinMs) return false;
        const Layout L = arrange(S);
        if (hitAt(L, x, y).b != Btn::None || (popup_ != Popup::None && L.popup.has(x, y))) return false;
        *id = ptr_; *px = lx_; *py = ly_;
        release();
        return true;
    }
    static constexpr int64_t kPinchJoinMs = 300;

    /** Desenha a interface por cima de dst (RGBA). */
    void draw(uint8_t* dst, int stride, app::Session& S) {
        if (w_ < 1 || !S.isOpen()) return;
        painting(dst, stride, S);
        if (!coach_.on() || loader_.active() || popup_ == Popup::Exporting || popup_ == Popup::Hearing) return;
        Painter g(dst, stride, w_, h_, &masks_);
        const learn::Step* const s = coach_.now();
        coach_.shun(suite_.on() ? suite_.band() : S.moving() == app::Session::Moving::Bones ? rigs_.room() : nets_.room());
        coach_.draw(g, static_cast<float>(w_), static_cast<float>(h_), insetTop_, insetBottom_ + (toast_.empty() ? 0.f : dp(48)), s ? spotBox(S, s->spot) : Box{}, popup_ == Popup::None ? Box{} : arrange(S).popup, suite_.on() ? suite_.view(S) : S.view(),
                    static_cast<float>(suite_.on() ? suite_.screen(S).fw : S.sheetW()), static_cast<float>(suite_.on() ? suite_.screen(S).fh : S.sheetH()), [this](Painter& p, const Box& b, float r) { card(p, b, r); });
    }

private:
    void painting(uint8_t* dst, int stride, app::Session& S) {
        if (suite_.on()) {
            thumbs_.begin(); suite_.close.begin();
            Painter g(dst, stride, w_, h_, &masks_);
            suite_.layout(static_cast<float>(w_), static_cast<float>(h_), insetTop_, insetBottom_);
            suite_.draw(g, S, [this](Painter& p, const Box& b, float r) { card(p, b, r); }, [this](app::Session& s, int64_t id) -> const thumbs::Thumb& { return thumb(s, id); }, dst, stride);
            if (popup_ != Popup::None || loader_.active()) drawPopup(g, S, arrange(S));
            drawToast(g);
            return;
        }
        follow(S);
        thumbs_.begin();
        if (!S.gpu()) marks::paint(dst, stride, w_, h_, S.marks());  // com a GPU é ela que as pinta
        const Layout L = arrange(S);
        Painter g(dst, stride, w_, h_, &masks_);
        if (S.moving() != app::Session::Moving::Off) {  // a marcar keyframes: só a barra do movimento e a folha
            place(S);
            rigs_.draw(g, S, [this](Painter& p, const Box& b, float r) { card(p, b, r); });
            nets_.draw(g, S, [this](Painter& p, const Box& b, float r) { card(p, b, r); });
            moves_.draw(g, S, [this](Painter& p, const Box& b, float r) { card(p, b, r); }, [&](int64_t id) -> const thumbs::Thumb& { return thumb(S, id); });
            drawToast(g, timelineBottom ? 0.f : rigs_.room().h + nets_.room().h);
            return;
        }
        if (loader_.active() || popup_ == Popup::Exporting || popup_ == Popup::Hearing) { drawPopup(g, S, L); return; }  // a importar ou a exportar: só o progresso
        ref_.layout(w_, h_, topReserve());
        drawExpandTab(g, L);
        drawBar(g, S, L);
        drawPanel(g, S, L);
        drawPicked(g, S, L);
        if (between_.on || S.betweening()) drawBetween(g, S, L); else drawMouths(g, S, L);
        ref_.draw(g);
        dropper_.draw(g, font_, static_cast<float>(w_), density, insetTop_, S.color);
        if (dragging_ && down_.b == Btn::Hold) drawHoldBubble(g, S, L);
        if (popup_ != Popup::None) drawPopup(g, S, L);
        if (dragging_ && down_.b == Btn::Swatch) {
            g.circle(lx_, ly_ - dp(24), dp(17), theme::kInk);
            g.circle(lx_, ly_ - dp(24), dp(15), S.color | 0xFF000000u);
        }
        drawToast(g, timelineBottom ? 0.f : L.mouths.h);  // sem tapar as bocas
    }
    void drawToast(Painter& g, float up = 0.f) const {
        if (!toast_.empty()) {
            const float ts = dp(12), tw = font_.width(toast_, ts) + dp(24);
            // no editor de vídeo fica em cima do filme: em baixo tapava as ferramentas, ou a fita
            const float y = justVideo() ? suite_.band().y - dp(w_ > h_ ? 40 : 84) : h_ - bottomReserve() - dp(48) - up;
            const Box b{(w_ - tw) * 0.5f, y, tw, dp(32)};
            card(g, b, dp(theme::kPanel));
            g.text(font_, toast_, b.x + dp(12), b.y + b.h * 0.5f + ts * 0.36f, ts, theme::kInk);
        }
    }
    void place(const app::Session& S) {
        moves_.layout(static_cast<float>(w_), static_cast<float>(h_), insetTop_, insetBottom_, timelineBottom);
        rigs_.layout(S, static_cast<float>(w_), static_cast<float>(h_), insetTop_, insetBottom_, timelineBottom);
        nets_.layout(S, static_cast<float>(w_), static_cast<float>(h_), insetTop_, insetBottom_, timelineBottom);
    }
    /** O que se passa, para a lição saber se a pessoa já fez o que se pediu. */
    learn::Now learnNow(const app::Session& S) const {
        learn::Now n;
        const pdoc::Doc& doc = S.document();
        if (const auto d = doc.drawings.find(S.drawingShown()); d != doc.drawings.end())
            for (const pdoc::Stroke& k : d->second.strokes) ++(k.erase ? n.rubbed : k.fillBlob >= 0 ? n.fills : n.ink);
        n.layers = S.layerCount(); n.frames = S.length(); n.frame = S.frame();
        n.keys = S.moving() != app::Session::Moving::Off ? static_cast<int>(S.motionNow().keys.size()) : 0;
        n.mouth = S.mouthNow();
        n.between = between_.on ? between_.count : 0;
        for (const pdoc::Layer& l : doc.layers) n.drawings += static_cast<int>(l.drawingIds.size());
        n.voicing = popup_ == Popup::Voice; n.recording = voice_.on() && voiceFrom_ >= 0;
        n.bones = static_cast<int>(S.rig().size()); n.building = S.building();
        n.rigging = static_cast<int>(S.rigging); n.bone = S.bone(); n.pinned = S.pinnedHere(); n.tying = S.building() && S.tying;
        n.kneader = static_cast<int>(S.kneader);
        if (S.moving() == app::Session::Moving::Net) { n.meshing = true; n.knitting = S.knitting(); n.knots = S.meshed() ? static_cast<int>(S.mesh().size()) : 0; n.snips = static_cast<int>(S.mesh().cuts.size()); n.knitter = static_cast<int>(S.knitter); for (const net::Shape& k : S.mesh().keys) for (const float v : k.d) n.stance = n.stance * 1000003u + static_cast<uint64_t>(std::lround(v * 1000.f)); n.stuck = static_cast<int>(std::count(S.mesh().held.begin(), S.mesh().held.end(), uint8_t{1})); }
        else for (const bones::Bone& b : S.rig()) for (const motion::Key& k : b.move.keys) for (const float v : {k.pose.dx, k.pose.dy, k.pose.angle, k.pose.scale}) n.stance = n.stance * 1000003u + static_cast<uint64_t>(std::lround(v * 1000.f));
        n.sounds = static_cast<int>(doc.tracks.size());
        n.film = suite_.on();
        if (n.film) for (const film::Lane& l : suite_.reel().film().lanes) n.pieces += static_cast<int>(l.pieces.size());
        n.picked = S.pickedCount(); n.placed = S.placedSerial();
        n.zoom = S.view().scale;
        const app::Tool tool = S.tool;
        n.pen = tool == app::Tool::Pen; n.eraser = tool == app::Tool::Eraser; n.lasso = tool == app::Tool::Lasso;
        n.wand = S.lassoWand; n.area = S.area() != nullptr; n.drops = S.drops();
        n.width = n.eraser ? S.eraserWidth : S.width;
        n.color = S.color; n.brush = S.brush;
        n.playing = n.film ? suite_.reel().playing() : S.playing();
        n.moving = S.moving() != app::Session::Moving::Off;
        if (n.film) {
            const film::Piece* p = suite_.reel().picked();
            n.moving = suite_.marking(); n.armed = suite_.armed(); n.deep = suite_.deep(); n.picked = p ? 1 : 0;
            n.depth = p ? p->depth : 0;
            n.tinting = suite_.tinting(); n.channel = suite_.channel();
            n.desk = static_cast<int>(suite_.desk().work());
            if (p && p->voice.any()) for (const int16_t v : p->voice.v) n.treated = n.treated * 31 + v + 7;
            const dark::Darkroom& room = suite_.dark();
            n.darkroom = room.work() == dark::Darkroom::Work::Retouch ? 1 : room.work() == dark::Darkroom::Work::Slice ? 2 : 0;
            n.retouch = room.tool(); n.dabbed = room.fresh(); n.developed = room.ready(); n.sliced = suite_.reel().film().cut.on;
            if (suite_.photo()) {
                const std::vector<size_t> pile = film::layers::list(suite_.reel().film());
                for (size_t i = 0; i < pile.size(); ++i) { const film::Lane& l = suite_.reel().film().lanes[pile[i]]; n.hidden += l.hidden; if (l.pieces.front().id == suite_.reel().chosen) n.order = static_cast<int>(i); }
            }
            for (const film::Lane& l : suite_.reel().film().lanes) for (const film::Piece& q : l.pieces) { n.coats += q.kind == film::Coat; n.frozen = n.frozen || q.still >= 0; }
            if (p) { n.cropped = !p->crop.none(); n.mask = p->mask.shape; n.maskAt = p->mask.x * 1000.f + p->mask.y; n.blend = p->mode; for (const grade::Bend& b : p->grade.curves) for (const grade::Dot& d : b) n.bends = n.bends * 1.5f + static_cast<float>(d.x + 3 * d.y); }
            if (p) { n.come = p->lively.come; n.go = p->lively.go; n.look = p->grade.look; n.strength = p->grade.strength; n.light = p->grade.v[grade::Light]; n.worn = static_cast<int>(p->effects.size()); if (n.worn) { n.force = p->effects[0].force; n.stamps = static_cast<int>(p->effects[0].knots.size()); } }
            if (p) { n.folds = static_cast<int>(p->warp.knots.size()); for (const float v : p->warp.knots.empty() ? p->warp.net : p->warp.knots.back().net) n.fold = n.fold * 1.3f + v; }
            if (p) { n.beats = p->beats; n.ramp = p->ramp.kind; n.speed = p->speed; }
            if (p) { n.rise = p->fadeIn; n.sink = p->fadeOut; n.figure = p->look.figure; n.stretch = p->look.stretch; n.inked = static_cast<int>(p->look.rgb); n.halo = p->look.halo; n.shade = p->look.shade; }
            n.keys = p ? static_cast<int>(p->move.keys.size()) : 0;
        }
        n.touching = holding() || S.strokeActive() || S.navigating();
        n.library = popup_ == Popup::Library; n.settings = popup_ == Popup::Size || popup_ == Popup::Tune; n.colors = popup_ == Popup::Colors;
        n.layerMenu = popup_ == Popup::LayerMenu; n.props = popup_ == Popup::LayerProps; n.effects = popup_ == Popup::LayerStyle;
        n.menu = popup_ == Popup::Main || (n.film && suite_.menuOpen()); n.exporting = popup_ == Popup::Export;
        n.pressed = coach_.pressed(); n.carried = carries_;
        n.layer = S.layer(); n.cell = frameWidth; n.bottom = timelineBottom; n.right = toolsRight;
        for (const pdoc::Track& t : doc.tracks) n.clips += static_cast<int>(t.clips.size());
        n.chosen = frames_.on(S) ? frames_.count() : 0;
        n.frameMenu = popup_ == Popup::FrameMenu; n.soundMenu = popup_ == Popup::Sound; n.naming = popup_ == Popup::Rename; n.zip = popup_ == Popup::Zip;
        n.easing = moves_.easing();
        if (n.film) {
            const film::Piece* p = suite_.reel().picked();
            n.lanes = static_cast<int>(suite_.reel().film().lanes.size());
            n.needle = suite_.reel().needle();
            n.writing = suite_.writing(); n.written = p && p->kind == film::Text;
            if (p) for (const float v : {p->base.dx, p->base.dy, p->base.scale, p->base.angle, p->turn, p->tilt, p->walk.x, p->walk.z, p->walk.yaw, p->walk.pitch, p->seat.on ? 1.f : 0.f}) n.posed = n.posed * 1000003u + static_cast<uint64_t>(std::lround(v * 1000.f));
        }
        if (S.layer() >= 0 && S.layer() < n.layers) n.styled = doc.layers[static_cast<size_t>(S.layer())].style.clip;
        return n;
    }
    /** Desenha o que a folha de treino traz, como se fosse à mão, sem mexer no pincel nem na cor de quem aprende. */
    void prepare(app::Session& S, learn::Paper what) {
        if (what == learn::Paper::Blank) return;
        if (what == learn::Paper::Photo) { photograph(S); return; }
        const auto color = S.color; const auto width = S.width; const auto brush = S.brush; const auto steady = S.stabilizer; const auto opacity = S.opacity; const auto tune = S.penTune;
        S.brush.clear(); S.penTune = {}; S.stabilizer = 0.f; S.opacity = 1.f;
        const float w = static_cast<float>(S.sheetW()), h = static_cast<float>(S.sheetH());
        const auto draw = [&](const std::vector<float>& xy, uint32_t c, float thick) {
            S.color = c; S.width = thick;
            for (size_t i = 0; i + 1 < xy.size(); i += 2) {
                float x, y;
                S.sheetToScreen(xy[i], xy[i + 1], &x, &y);
                const int64_t t = tickT_ + static_cast<int64_t>(i) * 8;
                S.pointer(i ? app::Move : app::Down, 0, x, y, 1.f, t);
                if (i + 3 >= xy.size()) S.pointer(app::Up, 0, x, y, 1.f, t + 8);
            }
        };
        const auto round = [&](float cx, float cy, float r, int points, float in) {
            std::vector<float> v;
            for (int i = 0; i <= 60; ++i) {
                const float a = static_cast<float>(i) * 6.2831853f / 60.f - 1.5707963f, k = points ? in + (1.f - in) * std::fabs(std::cos(a * static_cast<float>(points) * 0.5f + 0.7853982f * static_cast<float>(points))) : 1.f;
                v.push_back(cx + r * k * std::cos(a)); v.push_back(cy + r * k * std::sin(a));
            }
            return v;
        };
        if (what == learn::Paper::Face) {  // uma cara
            draw(round(w * 0.5f, h * 0.52f, h * 0.24f, 0, 1.f), 0xFFE8A31Cu, h * 0.03f);
            for (const float k : {-1.f, 1.f}) draw(round(w * 0.5f + k * h * 0.09f, h * 0.45f, h * 0.012f, 0, 1.f), 0xFF2F3A56u, h * 0.03f);
            draw({w * 0.5f - h * 0.1f, h * 0.62f, w * 0.5f - h * 0.05f, h * 0.64f, w * 0.5f, h * 0.645f, w * 0.5f + h * 0.05f, h * 0.64f, w * 0.5f + h * 0.1f, h * 0.62f}, 0xFFE0563Bu, h * 0.03f);
            S.color = color; S.width = width; S.brush = brush; S.stabilizer = steady; S.opacity = opacity; S.penTune = tune;
            return;
        }
        if (what == learn::Paper::Puppet || what == learn::Paper::Parts) {  // um boneco de riscos, por cima do esqueleto que vai ter
            const bones::Rig r = learn::dummy(w * 0.40625f, h * 0.0972f, w * 0.59375f, h * 0.9028f);
            const std::vector<std::vector<size_t>> limbs{{4, 5, 6}, {7, 8, 9}, {10, 11, 12}, {13, 14, 15}, {0, 1, 2}, {3}};
            static constexpr uint32_t kInks[] = {0xFF3B7DE0u, 0xFF3B7DE0u, 0xFF2F3A56u, 0xFF2F3A56u, 0xFFE0563Bu, 0xFFE8A31Cu};
            for (size_t k = 0; k < limbs.size(); ++k) {
                if (k && what == learn::Paper::Parts) S.addLayer();
                if (k == 5) { draw(round(r[3].x1, (r[3].y0 + r[3].y1) * 0.5f, h * 0.05f, 0, 1.f), kInks[k], h * 0.05f); continue; }
                std::vector<float> way;
                for (const size_t i : limbs[k]) for (int u = 0; u <= 12; ++u) { const float t = static_cast<float>(k == 4 && i == 0 ? 12 - u : u) / 12.f; way.push_back(r[i].x0 + (r[i].x1 - r[i].x0) * t); way.push_back(r[i].y0 + (r[i].y1 - r[i].y0) * t); }
                draw(way, kInks[k], h * (k == 4 ? 0.09f : 0.045f));
            }
            S.color = color; S.width = width; S.brush = brush; S.stabilizer = steady; S.opacity = opacity; S.penTune = tune;
            if (what == learn::Paper::Puppet) { S.rigging = app::Session::Rigging::IK; startMoving(S, app::Session::Moving::Bones, tickT_); S.adopt(r); S.build(false); }
            return;
        }
        if (what != learn::Paper::Shapes) {
            const int many = what == learn::Paper::Ball ? 1 : 4, each = what >= learn::Paper::Film ? 12 : what >= learn::Paper::Long ? 6 : 1;
            for (int i = 0; i < many; ++i) {
                if (i) S.addFrame();
                draw(round(w * (0.25f + 0.17f * static_cast<float>(i)), h * 0.5f, h * 0.09f, 0, 1.f), 0xFFE0563Bu, h * 0.03f);
                for (int k = 1; k < each; ++k) S.holdStep(1);
            }
            if (what == learn::Paper::Tune || what == learn::Paper::Film || what == learn::Paper::Edit) melody(S);
            if (what == learn::Paper::Talk) talk(S);
            S.setFrame(what == learn::Paper::Tune ? S.length() / 2 : 0);
        } else {
            draw(round(w * 0.3f, h * 0.52f, h * 0.18f, 5, 0.55f), 0xFFE8A31Cu, h * 0.045f);
            draw(round(w * 0.68f, h * 0.52f, h * 0.16f, 0, 1.f), 0xFF3B7DE0u, h * 0.045f);
        }
        S.color = color; S.width = width; S.brush = brush; S.stabilizer = steady; S.opacity = opacity; S.penTune = tune;
        if (what < learn::Paper::Film) return;
        const bool cuts = what == learn::Paper::Edit || what == learn::Paper::Voiced;
        openStudio(S, tickT_, cuts);
        if (cuts) suite_.paint(S, 0x2F4B8F);  // a folha é branca: é na cor de trás que se vê o que saiu
        if (what == learn::Paper::Voiced) if (sound::Heard h; said(S, &h, true)) { suite_.sound(S, h); suite_.reel().chosen = 0; suite_.reel().seek(0); }
        if (what != learn::Paper::Room) return;
        const std::vector<uint8_t> file = room3d();
        suite_.space(S, tr("Cenário 3D"), file, scenery::open(file).ready);
    }
    /** A fotografia das folhas de treino, feita aqui mesmo: céu, montes, sol, e uma mancha para tirar. */
    void photograph(app::Session& S) {
        const int w = 960, h = 540;
        std::vector<uint8_t> px(static_cast<size_t>(w * h) * 4, 255);
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
            const float u = static_cast<float>(x) / static_cast<float>(w), v = static_cast<float>(y) / static_cast<float>(h), fx = static_cast<float>(x), fy = static_cast<float>(y);
            const float far = 0.56f + 0.05f * std::sin(u * 7.f + 1.f) + 0.02f * std::sin(u * 19.f), near = 0.72f + 0.07f * std::sin(u * 4.5f + 3.6f) + 0.012f * std::sin(u * 31.f);
            const float sun = std::hypot(fx - 0.74f * 960.f, fy - 0.27f * 540.f), glow = std::exp(-sun / 130.f), spot = std::hypot(fx - 0.25f * 960.f, fy - 0.25f * 540.f), grain = static_cast<float>((x * 73 + y * 151 + x * y * 7) % 9) - 4.f;
            float c[3] = {88.f + 150.f * v + 90.f * glow, 142.f + 90.f * v + 60.f * glow, 206.f + 14.f * v - 30.f * glow};
            const auto lay = [&](float r, float g, float b, float k) { k = std::max(0.f, std::min(1.f, k)); c[0] += (r - c[0]) * k; c[1] += (g - c[1]) * k; c[2] += (b - c[2]) * k; };
            lay(255, 243, 205, 34.f - sun);
            lay(118.f + 30.f * glow, 142.f, 160.f, (v - far) * 540.f);
            lay(74.f + 40.f * (v - near), 112.f - 90.f * (v - near), 66.f, (v - near) * 540.f);
            lay(58, 52, 50, 13.f - spot);
            for (int i = 0; i < 3; ++i) px[static_cast<size_t>((y * w + x) * 4 + i)] = static_cast<uint8_t>(std::max(0.f, std::min(255.f, c[i] + grain * 0.6f)));
        }
        stills::Png one;
        S.beginImages();
        S.addImage(one.encode(px.data(), w, h, false), w, h);
        const std::vector<int64_t> made = S.endPictures();
        openStudio(S, tickT_, true, true);
        suite_.pictures(S, made);
        suite_.begun();
    }
    /** A música das folhas de treino: um arpejo de dois segundos, feito aqui mesmo. */
    static void melody(app::Session& S) {
        sound::Heard h;
        h.name = tr("Música");
        const int64_t n = sound::kRate * 2;
        std::vector<int16_t> wave(static_cast<size_t>(n) * 2);
        constexpr double kNotes[8] = {261.63, 329.63, 392.0, 523.25, 440.0, 392.0, 329.63, 293.66};
        for (int64_t i = 0; i < n; ++i) {
            const int64_t part = n / 8, k = i % part;
            const double s = static_cast<double>(k) / sound::kRate, fade = std::min(1., static_cast<double>(k) / 300.) * std::exp(-s * 5.);
            const auto v = static_cast<int16_t>(15000. * fade * (std::sin(6.283185307 * kNotes[i / part] * s) + 0.3 * std::sin(12.566370614 * kNotes[i / part] * s)));
            wave[static_cast<size_t>(i) * 2] = wave[static_cast<size_t>(i) * 2 + 1] = v;
        }
        const auto* bytes = reinterpret_cast<const uint8_t*>(wave.data());
        h.file.assign(bytes, bytes + 4096);
        if (!h.pcm->begin(S.sound().folder()) || !h.pcm->add(wave.data(), n)) return;
        h.pcm->end(true);
        S.addSound(h, 0);
    }
    /** A voz da folha de treino da boca, feita aqui mesmo: um zumbido como o da garganta, com os ecos que a boca faz em cada vogal. */
    static void talk(app::Session& S) { if (sound::Heard h; said(S, &h)) S.addSound(h, 0); }
    /** [slow]: com pausas compridas entre as falas, para haver o que cortar. */
    static bool said(app::Session& S, sound::Heard* to, bool slow = false) {
        struct Say { float ms, f1, f2, f3, loud; };
        static constexpr Say kSay[] = {{200, 300, 1000, 2200, 0.f}, {110, 280, 1000, 2200, .12f}, {230, 750, 1250, 2500, 1.f}, {90, 280, 1000, 2200, .12f}, {230, 780, 1300, 2500, 1.f}, {260, 300, 1000, 2200, 0.f},
                                       {240, 480, 850, 2400, 1.f}, {90, 280, 900, 2200, .12f}, {240, 330, 2250, 2950, .8f}, {110, 280, 1000, 2200, .12f}, {260, 330, 760, 2300, .9f}, {240, 300, 1000, 2200, 0.f}};
        std::vector<int16_t> wave;
        float a1[3] = {}, a2[3] = {}, now[4] = {300, 1000, 2200, 0.f}, turn = 0.f, flow = 0.f;
        for (const Say& s : kSay) for (int i = 0; i < static_cast<int>(s.ms * (slow && s.loud == 0.f ? 4.f : 1.f) * sound::kRate / 1000.f); ++i) {
            const float to[4] = {s.f1, s.f2, s.f3, s.loud};
            for (int k = 0; k < 4; ++k) now[k] += (to[k] - now[k]) * 0.0012f;  // a boca não salta de uma vogal para a outra
            turn += (125.f + 12.f * std::sin(static_cast<float>(wave.size()) * 0.00006f)) / sound::kRate;
            if (turn >= 1.f) turn -= 1.f;
            const float push = turn < 0.6f ? turn * turn * (0.6f - turn) * 20.f : 0.f;
            float x = push - flow;
            flow = push;
            for (int k = 0; k < 3; ++k) {
                const float r = std::exp(-3.14159265f * (60.f + 40.f * static_cast<float>(k)) / sound::kRate), c = 2.f * r * std::cos(6.2831853f * now[k] / sound::kRate);
                const float y = (1.f - c + r * r) * x + c * a1[k] - r * r * a2[k];
                a2[k] = a1[k]; a1[k] = y; x = y;
            }
            wave.push_back(static_cast<int16_t>(std::lround(std::max(-1.f, std::min(1.f, x * now[3] * 9.f)) * 32000.f)));
        }
        sound::lift(wave);
        to->name = tr("Voz");
        return to->open(S.sound().folder(), [&](std::vector<uint8_t>* f) { *f = sound::wav(wave); return true; });
    }
    /** O cenário 3D das folhas de treino: um chão, uma casa e duas árvores aos blocos, em OBJ com cores. */
    static std::vector<uint8_t> room3d() {
        std::string at, faces;
        int n = 0;
        const auto block = [&](float x, float y, float z, float w, float h, float d, const char* rgb) {
            for (int i = 0; i < 8; ++i) at += "v " + std::to_string(x + (i & 1 ? w : -w) * 0.5f) + " " + std::to_string(y + (i & 2 ? h : 0.f)) + " " + std::to_string(z + (i & 4 ? d : -d) * 0.5f) + " " + rgb + "\n";
            constexpr int kSide[6][4] = {{0, 2, 3, 1}, {4, 5, 7, 6}, {0, 1, 5, 4}, {2, 6, 7, 3}, {0, 4, 6, 2}, {1, 3, 7, 5}};
            for (const auto& f : kSide) { faces += "f"; for (const int k : f) faces += " " + std::to_string(n + k + 1); faces += "\n"; }
            n += 8;
        };
        block(0.f, -0.2f, 0.f, 10.f, 0.2f, 8.f, "0.55 0.75 0.45");
        block(-1.8f, 0.f, -1.6f, 2.4f, 1.7f, 2.f, "0.93 0.86 0.72");
        block(-1.8f, 1.7f, -1.6f, 2.8f, 0.35f, 2.4f, "0.80 0.36 0.30");
        block(-1.8f, 0.f, -0.58f, 0.55f, 1.f, 0.08f, "0.45 0.30 0.22");
        for (const float x : {1.9f, 3.4f}) { const float z = x < 2.f ? 0.9f : -1.8f; block(x, 0.f, z, 0.3f, 0.9f, 0.3f, "0.50 0.35 0.24"); block(x, 0.9f, z, 1.2f, 1.3f, 1.2f, "0.27 0.58 0.36"); }
        const std::string all = at + faces;
        return {all.begin(), all.end()};
    }
    /** Passa a marcar keyframes da camada ativa ou da câmara. */
    /** É do Pro e a pessoa não o tem? Então vai-se mostrar-lho. */
    bool locked(pro::Tool what) {
        if (pro::may()) return false;
        popup_ = Popup::None;
        locked_ = what;
        return true;
    }
    int locked_ = -1;
    void startMoving(app::Session& S, app::Session::Moving what, int64_t t) {
        if ((what == app::Session::Moving::Bones && locked(pro::Bones)) || (what == app::Session::Moving::Net && locked(pro::Mesh))) return;
        if (S.playing()) S.play(false, t);
        frames_.clear();
        if (!S.beginMoving(what)) return;
        release();
        popup_ = Popup::None;
        place(S);
        rigs_.release();
        nets_.release();
        moves_.begin(S);
        viewFrom_ = S.view();
        framed_ = what == app::Session::Moving::Camera;
        if (framed_) S.fitView(dp(8), bottomReserve() + dp(4), topReserve() + dp(34));  // o quadro todo e a pega de rodar à vista
        if (what == app::Session::Moving::Bones) {
            if (!coach_.on()) announce(S.building() ? tr("Arrasta para fazer um osso. Da ponta dele sai o seguinte") : tr("Arrasta as pontas dos ossos para dobrar"), t, 3500);
        } else if (what == app::Session::Moving::Net) {
            if (!coach_.on()) announce(S.knitting() ? tr("Toca em Automática, ou contorna com o dedo o sítio da malha") : tr("Puxa os pontos da malha, ou escolhe outro pincel"), t, 3500);
        } else if (S.motionNow().empty() && !coach_.on()) announce(framed_ ? tr("Vai a outro frame e arrasta o quadro") : tr("Vai a outro frame e arrasta o desenho"), t, 3500);
    }
    /** A malha de uma parte do boneco abre-se a partir dos ossos, e o Pronto dela volta a eles. */
    void fromBones(app::Session& S, int64_t t) {
        if (rigs_.takeMesh()) { startMoving(S, app::Session::Moving::Net, t); toBones_ = S.moving() == app::Session::Moving::Net; return; }
        if (toBones_ && S.moving() == app::Session::Moving::Off) { toBones_ = false; startMoving(S, app::Session::Moving::Bones, t); }
    }
    /** Acabou-se com a câmara: a folha volta a ver-se como estava. */
    void unframe(app::Session& S) { if (framed_ && S.moving() == app::Session::Moving::Off) { framed_ = false; S.setView(viewFrom_); } }
    int carries_ = 0;                     // quantas vezes se largaram frames levados na mão
    learn::Coach coach_{density, font_};  // os tutoriais
    /** Tudo o que uma lição pode mudar e é da pessoa. */
    struct Habits {
        bool on = false;
        net::Brush kneader{};
        app::Session::Knit knitter{};
        int netMany = 8;
        float netReach = 0.f, netForce = 0.f;
        app::Tool tool{};
        uint32_t color = 0;
        std::string brush, rubber;
        float width = 0, eraserWidth = 0, opacity = 1, eraserOpacity = 1, taper = 0, eraserTaper = 0, hardness = 1, eraserHardness = 1, even = 0, rope = 0, loose = 0, cell = 0;
        tune::Ref tune, eraserTune;
        int drawMode = 0, before = 1, after = 1, drop = 0;
        bool wand = false, rect = false, lean = false, onion = true, guides = false, clear = false;
        brushlist::Lists pens, rubbers;
        colors::Lists inks;
        organize::Look look;
        LibraryTab tab = LibraryTab::All;
        ColorTab colorTab = ColorTab::Harmony;
        int tuneTab = 0;
        Out kind = Out::Film;
    } mine_;
    Habits habits(const app::Session& S) const {
        Habits h;
        h.tool = S.tool; h.color = S.color; h.brush = S.brush; h.rubber = S.eraserBrush;
        h.kneader = S.kneader; h.knitter = S.knitter; h.netMany = S.netMany; h.netReach = S.netReach; h.netForce = S.netForce;
        h.width = S.width; h.eraserWidth = S.eraserWidth; h.opacity = S.opacity; h.eraserOpacity = S.eraserOpacity;
        h.taper = S.taper; h.eraserTaper = S.eraserTaper; h.hardness = S.hardness; h.eraserHardness = S.eraserHardness;
        h.even = S.smoothing; h.rope = S.stabilizer; h.loose = S.wandLoose; h.cell = frameWidth;
        h.tune = S.penTune; h.eraserTune = S.eraserTune;
        h.drawMode = S.drawMode; h.before = S.onionBefore; h.after = S.onionAfter; h.drop = S.dropMs;
        h.wand = S.lassoWand; h.rect = S.lassoRect; h.lean = S.lassoLean; h.onion = S.onion; h.guides = exportGuides; h.clear = exportClear;
        h.pens = penLists; h.rubbers = rubberLists; h.inks = inks; h.look = look();
        h.tab = tab_; h.colorTab = colorTab_; h.tuneTab = tuneTab_; h.kind = exportKind;
        return h;
    }
    void wear(app::Session& S, const Habits& h) {
        S.tool = h.tool; S.color = h.color; S.brush = h.brush; S.eraserBrush = h.rubber;
        S.kneader = h.kneader; S.knitter = h.knitter; S.netMany = h.netMany; S.netReach = h.netReach; S.netForce = h.netForce;
        S.width = h.width; S.eraserWidth = h.eraserWidth; S.opacity = h.opacity; S.eraserOpacity = h.eraserOpacity;
        S.taper = h.taper; S.eraserTaper = h.eraserTaper; S.hardness = h.hardness; S.eraserHardness = h.eraserHardness;
        S.smoothing = h.even; S.stabilizer = h.rope; S.wandLoose = h.loose; frameWidth = h.cell;
        S.penTune = h.tune; S.eraserTune = h.eraserTune;
        S.drawMode = h.drawMode; S.onionBefore = h.before; S.onionAfter = h.after; S.dropMs = h.drop;
        S.lassoWand = h.wand; S.lassoRect = h.rect; S.lassoLean = h.lean; S.onion = h.onion; exportGuides = h.guides; exportClear = h.clear;
        penLists = h.pens; rubberLists = h.rubbers; inks = h.inks; setLook(h.look);
        tab_ = h.tab; colorTab_ = h.colorTab; tuneTab_ = h.tuneTab; exportKind = h.kind;
    }
    bool waking_ = false;
    nets::Strip nets_{density, font_};    // os da malha
    bool toBones_ = false;                // a malha abriu-se a partir dos ossos: ao acabar volta-se a eles
    rigs::Strip rigs_{density, font_};    // os botões dos ossos
    moves::Bar moves_{density, font_};    // o movimento por keyframes
    suite::Suite suite_{density, font_};  // o modo Studio
    Xform viewFrom_;
    bool framed_ = false;
    media::Loader loader_;
    sound::Listener listener_;            // o som que se está a importar
    lips::Listener ear_;                  // quem ouve a voz para mexer a boca
    struct Between {                      // a preparar os desenhos do meio
        bool on = false, soft = true;
        int count = 3, held = -1, ptr = -1;  // [held]: o traço que o dedo leva, do primeiro desenho ou ([second]) do outro
        bool second = false;
        float x = 0, y = 0;
        tween::Gap gap;
        tween::Links links;
        tween::Plan plan;
    } between_;
    bool filling_ = false;                // os do meio ainda se estão a pintar
    bool mouthing_ = false;               // com a tira das bocas à vista
    sound::Recorder voice_;               // a voz que se está a gravar
    int64_t voiceAt_ = -1;                // e no filme, onde começou
    bool spoken_ = false;                 // o som que se está a abrir é uma voz gravada para o filme
    int64_t voiceFrom_ = -1;              // a que horas a animação começou a andar; -1 = o microfone ainda se está a ligar
    tracks::Rows rows_{density, font_};
    solids::Row solids_{density, font_};
    frames::Pick frames_{density, font_};  // vários frames escolhidos na timeline
    media::List songs_;                   // os sons do telemóvel
    float songAt_ = 0.f, heard_ = 0.f;    // [heard_]: a altura das faixas de som na barra
    bool asked_ = false, opening_ = false, tuning_ = false;  // [tuning_]: os ficheiros do telemóvel estão abertos, a escolher um som
    Out out_ = Out::None;
    bool stop_ = false;
    int outDone_ = 0, outTotal_ = 0;
    album::Album album_{density, font_};  // a galeria
    reference::Window ref_{density, font_};
    Btn sizeFrom_ = Btn::Brush;           // o pincel ou a borracha: quem abriu o tamanho
    bool forRef_ = false;                 // o que se está a escolher é a referência
    std::shared_ptr<media::Reel> film_;        // o vídeo ou ZIP de que se está a perguntar o destino
    media::Finder::Open seek_;
    bool tinting_ = false;      // o painel das cores está aberto para o brilho da camada
    uint32_t inkBefore_ = 0;    // a cor do pincel, para a repor
    bool fresh_ = false;                // é um vídeo novo, a encher-se
    std::vector<media::Entry> films_;   // vídeos que ainda vão entrar no Studio
    static constexpr int kOwn = 8;  // quantas cenas cabem no painel; havendo mais, a última casa passa às seguintes
    std::vector<std::pair<std::string, std::string>> own_;
    size_t ownFrom_ = 0;
    Box ownBox(const Box& M, int i) const { const float w = (M.w - dp(16 + 6)) * 0.5f; return Box{M.x + dp(8) + static_cast<float>(i % 2) * (w + dp(6)), M.y + dp(34) + static_cast<float>(i / 2) * dp(34), w, dp(30)}; }
    bool ownMore(int i) const { return i == kOwn - 1 && own_.size() > kOwn; }
    size_t ownAt(int i) const { return ownFrom_ + static_cast<size_t>(i); }
    bool forWorld_ = false;  // a ajuda que se mostra é a de um cenário 3D, e não a de um ZIP
    std::shared_ptr<clip::Came> came_;  // o que está a entrar
    std::string layerName_;                    // a camada nova onde entra o que se importa; vazio = na camada atual
    bool reading_ = false, wantsProject_ = false;
    int unread_ = 0;
    struct Zone { Box box; Hit hit; };
    struct Layout {
        Box bar, names, strip, panel, barTab, panelTab, expand, popup, picked, loose, mouths;
        std::vector<Zone> zones;  // por ordem de desenho: a última ganha o toque
        std::vector<float> y;     // onde começa a linha de cada camada (de baixo para cima)
        int rows = 2, frames = 1;
        int64_t span = 1;         // quantas células tem a fita: o cenário 3D pode durar mais do que a animação
    };

    float dp(float v) const { return v * density; }
    /** Largura de um frame na fita, em píxeis inteiros (todas as células ficam iguais). */
    float cellW() const { return std::round(dp(std::max(kCellMin, std::min(kCellMax, frameWidth)))); }

    /** Frames comprimidos: a pega não cabe dentro da célula e assenta logo a seguir, com este espaço no fim da fita. */
    float gripPad() const { return cellW() < dp(38) ? dp(10) : 0.f; }
    float gripWidth(const app::Session& S) const {
        if (gripPad() > 0 && S.holdEnd() + 1 < S.length()) return dp(6);
        return std::max(dp(10), std::min(dp(14), cellW() * 0.55f));
    }
    float maxScroll(const Layout& L) const { return std::max(0.f, (static_cast<float>(L.span) + spare()) * cellW() + gripPad() - L.strip.w); }
    /** Com frames na mão, a fita cresce para lá do fim: também se pode pousar aí. */
    float spare() const { return frames_.carrying() ? static_cast<float>(frames_.count() + 3) : 0.f; }

    // ---------- dois dedos na linha do tempo ----------
    bool startPinch(app::Session& S, int id, float x, float y) {
        if (ptr2_ >= 0 || id == ptr_) return false;
        const bool onStrip = (down_.b == Btn::Frame && !frames_.holding()) || down_.b == Btn::Blank || down_.b == Btn::Solid || (down_.b == Btn::Hold && !dragging_) || (down_.b == Btn::Sound && !rows_.holding());
        if (!onStrip) return false;
        const Layout L = arrange(S);
        const Box area{L.bar.x, L.bar.y - dp(24), L.bar.w, L.bar.h + dp(48)};
        if (!area.has(x, y) || !area.has(dx0_, dy0_)) return false;
        ptr2_ = id;
        x2_ = x;
        pinchSpan_ = std::max(dp(24), std::fabs(x2_ - lx_));
        pinchCell_ = frameWidth;
        pinchFrame_ = ((lx_ + x2_) * 0.5f - L.strip.x + scroll_) / cellW();
        return true;
    }
    /** Os dedos afastam ou juntam os frames; o frame que está entre eles acompanha-os (também serve para deslizar). */
    void pinch(app::Session& S, int action, int id, float x, float y) {
        if (action == app::Up) {  // o dedo que fica já não toca em nada: espera que saia
            if (id == ptr_) { ptr_ = ptr2_; lx_ = x2_; }
            ptr2_ = -1;
            down_ = Hit{Btn::Swallow};
            dragging_ = true;
            return;
        }
        if (id == ptr_) { lx_ = x; ly_ = y; } else x2_ = x;
        frameWidth = std::max(kCellMin, std::min(kCellMax, pinchCell_ * std::max(dp(24), std::fabs(x2_ - lx_)) / pinchSpan_));
        const Layout L = arrange(S);
        scroll_ = pinchFrame_ * cellW() - ((lx_ + x2_) * 0.5f - L.strip.x);
        scroll_ = std::max(0.f, std::min(scroll_, maxScroll(L)));
    }

    // ---------- lista de camadas ----------
    /** Linhas à vista; com uma camada levantada a lista abre-se, para se ver onde pousar. */
    int rowsFor(const app::Session& S) const { return std::max(1, std::min(S.layerCount(), expanded_ || lifted_ >= 0 || frames_.carrying() ? 5 : 2)); }
    float rowH() const { return dp(33); }
    float listAt(const app::Session& S, float v) const { return std::max(0.f, std::min(v, static_cast<float>(S.layerCount() - rowsFor(S)) * rowH())); }

    void lift(app::Session& S, int layer) {
        if (S.layerCount() < 2 || S.layerId(layer) < 0 || layer < 0) return;
        const Layout L = arrange(S);
        S.setLayer(layer);
        carried_ = false;
        grab_ = dy0_ - L.y[static_cast<size_t>(layer)];
        lifted_ = S.layerId(layer);
        vpos_ = listAt(S, vpos_);
        glide_.clear();
        for (int i = 0; i < S.layerCount(); ++i) glide_[S.layerId(i)] = static_cast<float>(S.layerCount() - 1 - i);
    }
    /** Lugar (0 = em cima) por baixo do dedo. Ao abrir-se, a lista pode mudar debaixo dele: até andar meia linha, é o de onde saiu. */
    int liftSlot(const app::Session& S, float top) const {
        const int n = S.layerCount();
        if (!carried_) return n - 1 - S.indexOfLayer(lifted_);
        return std::max(0, std::min(n - 1, static_cast<int>(std::floor((ly_ - top + vpos_) / rowH()))));
    }
    /** Com a camada na mão: a lista rola junto à beira e as outras chegam-se para dar lugar. */
    bool carry(app::Session& S, float dt) {
        const int n = S.layerCount(), from = S.indexOfLayer(lifted_);
        if (from < 0) { lifted_ = -1; return true; }
        const Layout L = arrange(S);
        bool moved = false;
        if (carried_) {
            const float edge = dp(14), above = L.names.y + edge - ly_, below = ly_ - (L.names.y + L.names.h - edge);
            const float push = above > 0 ? -above : below > 0 ? below : 0.f;
            const float to = listAt(S, vpos_ + std::max(-1.5f, std::min(1.5f, push / edge)) * rowH() * 0.006f * dt);
            moved = to != vpos_;
            vpos_ = to;
        }
        const int slot = liftSlot(S, L.names.y), was = n - 1 - from;
        const float k = 1.f - std::exp(-dt / 55.f);
        for (int i = 0; i < n; ++i) {
            if (i == from) continue;
            int at = n - 1 - i;
            if (at > was) --at;
            if (at >= slot) ++at;
            float& y = glide_[S.layerId(i)];
            const float d = static_cast<float>(at) - y;
            if (d == 0.f) continue;
            y = std::fabs(d) < 0.01f ? static_cast<float>(at) : y + d * k;
            moved = true;
        }
        return moved;
    }
    /** Depois de largar, a lista segue o embalo e assenta numa linha certa. */
    void settle(float dt) {
        const float d = vgoal_ - vpos_;
        if (std::fabs(d) < 0.5f) { vpos_ = vgoal_; settling_ = false; return; }
        vpos_ += d * (1.f - std::exp(-dt / 85.f));
    }

    void applyName(app::Session& S) { S.renameLayer(S.layer(), name_.value()); }

    Layout arrange(const app::Session& S) const {
        Layout L;
        if (!S.isOpen()) return L;
        const int n = S.layerCount();
        L.rows = rowsFor(S);
        L.frames = S.length();
        L.span = std::max<int64_t>(L.frames, solids_.frames(S));
        const float barH = dp(4 + 4) + std::max(2, L.rows) * dp(33) - dp(3) + under(S, expanded_);
        const float fixed = dp(4 + 30 + 3 + 92 + 3 + 3 + 63 + 4);
        // enquanto se arrasta a pega, a barra não se recentra (a pega fica debaixo do dedo) e cresce só para a direita
        const bool held = down_.b == Btn::Hold || (down_.b == Btn::Sound && rows_.holding()) || frames_.carrying();
        const float room = held ? w_ - holdBarX_ - fixed - dp(8) : w_ - fixed - dp(16);
        const float stripW = std::max(dp(41), std::min((static_cast<float>(L.span) + spare()) * cellW() + gripPad(), room));
        const float barW = fixed + stripW;
        const float off = dragging_ && down_.b == Btn::BarTab ? ly_ - dy0_ : 0.f;
        L.bar = Box{held ? holdBarX_ : (w_ - barW) * 0.5f, (timelineBottom ? h_ - insetBottom_ - dp(4) - barH : insetTop_ + dp(4)) + off, barW, barH};
        const Box& B = L.bar;
        auto add = [&](const Box& b, Btn t, int layer = -1, int frame = -1) { L.zones.push_back(Zone{b, Hit{t, layer, frame}}); };

        L.expand = Box{(w_ - dp(50)) * 0.5f, timelineBottom ? B.y - dp(13) : B.y + B.h - dp(1), dp(50), dp(14)};
        add(L.expand, Btn::Expand);
        add(B, Btn::Blank);
        L.names = Box{B.x + dp(37), B.y + dp(4), dp(92), L.rows * dp(33) - dp(3)};
        L.strip = Box{B.x + dp(132), B.y + dp(4), stripW, L.names.h};
        const int held_ = lifted_ >= 0 ? S.indexOfLayer(lifted_) : -1;
        const float at = listAt(S, vpos_);
        L.y.resize(static_cast<size_t>(n));
        for (int i = 0; i < n; ++i) {
            const auto g = held_ >= 0 ? glide_.find(S.layerId(i)) : glide_.end();
            const float row = g == glide_.end() ? static_cast<float>(n - 1 - i) : g->second;  // a camada de cima é a primeira linha
            L.y[static_cast<size_t>(i)] = std::round(L.names.y + row * rowH() - at);
        }
        if (held_ >= 0) L.y[static_cast<size_t>(held_)] = std::max(L.names.y, std::min(ly_ - grab_, L.names.y + L.names.h - dp(30)));
        auto line = [&](int layer) {
            const Box whole{L.names.x, L.y[static_cast<size_t>(layer)], dp(92), dp(30)}, b = inside(whole, L.names);
            if (b.h <= 0) return;
            add(b, Btn::Layer, layer);
            if (n > 1) add(Box{b.x + b.w - dp(24), b.y, dp(24), b.h}, Btn::LayerGrip, layer);
            for (int i = std::max(0, static_cast<int>(scroll_ / cellW()) - 1); i < L.frames && L.strip.x + i * cellW() - scroll_ < L.strip.x + L.strip.w; ++i) {  // só os que se veem; também os que a camada só segura até ao fim da animação
                const float left = L.strip.x + i * cellW() + dp(1.5f) - scroll_;
                const float x0 = std::max(left, L.strip.x), x1 = std::min(left + cellW() - dp(3), L.strip.x + L.strip.w);
                if (x1 > x0) add(Box{x0, b.y, x1 - x0, b.h}, Btn::Frame, layer, i);
            }
        };
        for (int i = n - 1; i >= 0; --i) if (i != held_) line(i);
        if (held_ >= 0) line(held_);  // por cima das outras
        if (const Box r = solidRow(S, L); r.h > 0) {  // o cenário 3D do filme, frame a frame
            add(Box{L.names.x, r.y, L.names.w, r.h}, Btn::Solid, 0);
            solids::Row::cells(r, cellW(), scroll_, L.span, dp(3), [&](const Box& b, int64_t i) { add(inside(b, r), Btn::Solid, 1, static_cast<int>(i)); });
        }
        rows_.zones(S, soundView(S, L), [&](const Box& b, tracks::Part p, int i) { add(b, Btn::Sound, static_cast<int>(p), i); });
        const auto button = [&](size_t slot, const Box& b) { add(b, kMovable[static_cast<size_t>(places[slot])]); };
        const auto barSlots = organize::slots(B, Box{}, density);
        for (size_t i = 0; i < organize::kBarSlots; ++i) button(i, barSlots[i]);
        // pega do fim da exposição, na linha da camada ativa
        const float mine = S.layer() < n ? L.y[static_cast<size_t>(S.layer())] : 0.f;
        if (!S.playing() && lifted_ < 0 && S.holdable() && !frames_.on(S) && mine > L.names.y - dp(4) && mine < L.names.y + L.names.h - dp(26)) {
            // a pega assenta no fim da exposição; vê-se pequena, mas apanha-se numa zona do tamanho de um dedo
            const float end = L.strip.x + (S.holdEnd() + 1) * cellW() - scroll_;
            const float grip = gripWidth(S);
            // comprimidos: no último frame assenta logo a seguir; a meio fica fina, sobre a divisão, sem tapar nenhum
            const float gx = gripPad() <= 0 ? end - grip + dp(1) : S.holdEnd() + 1 >= S.length() ? end - dp(1) : end - grip * 0.5f;
            const Box h{gx, mine, grip, dp(30)};
            if (end > L.strip.x + dp(4) && end <= L.strip.x + L.strip.w + dp(2))
            {
                // entre dois frames, a zona não chega ao meio de nenhum: aí o dedo escolhe ou desliza, não estica
                const bool between = S.holdEnd() + 1 < S.length() && cellW() >= dp(28);
                const float reach = between ? std::min(dp(20), cellW() * 0.45f) : dp(20);
                add(Box{h.x + h.w * 0.5f - reach, h.y - dp(5), 2.f * reach, dp(40)}, Btn::Hold, S.layer());
            }
        }
        if (frames_.on(S) && lifted_ < 0) {
            const frames::View v = framesView(S, L);
            if (inside(v.row, L.names).h > 0)
                if (const Box z = frames_.zone(S, v), c = inside(z, L.names); z.w > 0 && c.h > 0) add(c, Btn::Frames);
        }
        L.barTab = Box{B.x + B.w - dp(10), B.y + B.h * 0.5f - dp(16), dp(14), dp(32)};
        add(L.barTab, Btn::BarTab);

        // painel de ferramentas: centrado no espaço que a barra deixa
        const float pw = dp(organize::kPanelW), ph = dp(organize::kPanelH);
        const float taken = dp(79) + under(S, expanded_);
        const float areaTop = insetTop_ + (timelineBottom ? 0.f : taken), areaBot = h_ - insetBottom_ - (timelineBottom ? taken : 0.f);
        const float poff = dragging_ && down_.b == Btn::PanelTab ? lx_ - dx0_ : 0.f;
        L.panel = Box{(toolsRight ? w_ - dp(6) - pw : dp(6)) + poff, std::max(insetTop_ + dp(17), std::min(h_ - insetBottom_ - dp(4) - ph, std::max(areaTop + dp(13), areaTop + (areaBot - areaTop - ph) * 0.5f))), pw, ph};
        const Box& P = L.panel;
        add(P, Btn::Blank);
        const auto all = organize::slots(B, P, density);
        for (size_t i = organize::kBarSlots; i < all.size(); ++i) button(i, all[i]);
        L.panelTab = Box{P.x + (P.w - dp(32)) * 0.5f, P.y - dp(13), dp(32), dp(14)};
        add(L.panelTab, Btn::PanelTab);

        // como o laço escolhe (risco, retângulo, varinha, tudo) e o que se faz ao que está escolhido; uma área da varinha fica marcada com
        // qualquer ferramenta, e aí só se mostra como a largar
        const bool lasso = S.tool == app::Tool::Lasso, area = S.area() != nullptr;
        if (!S.playing() && (lasso || area)) {
            const bool had = S.picked();
            const auto there = [&](int i) {
                if (!lasso) return i == kNone;
                switch (i) {
                    case kAll: return true;
                    case kPaste: return S.canPaste();
                    case kCopy: case kLean: case kErase: case kFlipH: case kFlipV: return had;
                    case kNone: return had || area;
                    case kFill: case kInvert: return area;
                    default: return !had && !area;
                }
            };
            std::vector<int> keys;
            for (const int i : {kFree, kRect, kWand, kFill, kErase, kInvert, kLean, kFlipH, kFlipV, kCopy, kPaste, kAll, kNone}) if (there(i)) keys.push_back(i);
            const int cols = keys.size() > 5 ? 2 : 1, lines = (static_cast<int>(keys.size()) + cols - 1) / cols;
            const float w = dp(5) + static_cast<float>(cols) * dp(33), h = dp(5) + static_cast<float>(lines) * dp(33);
            const float low = std::max(insetTop_ + dp(4), h_ - insetBottom_ - dp(4) - h);
            L.picked = Box{toolsRight ? P.x - dp(6) - w : P.x + P.w + dp(6), std::clamp(P.y + (P.h - h) * 0.5f, std::min(areaTop + dp(4), low), low), w, h};
            add(L.picked, Btn::Blank);
            for (size_t k = 0; k < keys.size(); ++k)
                add(Box{L.picked.x + dp(4) + static_cast<float>(static_cast<int>(k) % cols) * dp(33), L.picked.y + dp(4) + static_cast<float>(static_cast<int>(k) / cols) * dp(33), dp(30), dp(30)}, Btn::Picked, -1, keys[k]);
            if (lasso && S.lassoWand && (area || !had)) {
                const float lw = dp(34), lh = std::max(h, dp(120));
                const float at = std::max(insetTop_ + dp(4), h_ - insetBottom_ - dp(4) - lh);
                L.loose = Box{toolsRight ? L.picked.x - dp(4) - lw : L.picked.x + L.picked.w + dp(4), std::min(L.picked.y + (h - lh) * 0.5f, at), lw, lh};
                add(L.loose, Btn::Loose);
            }
        }

        // os desenhos do meio: quantos, o ritmo, fazer e desistir
        if (between_.on && popup_ == Popup::None && !S.playing()) {
            const float cell = dp(36), w = cell * kBetweenCells + dp(5);
            L.mouths = Box{std::round((w_ - w) * 0.5f), timelineBottom ? insetTop_ + dp(6) : h_ - insetBottom_ - cell - dp(11), w, cell + dp(5)};
            add(L.mouths, Btn::Blank);
            for (int i = 0; i < kBetweenCells; ++i) if (i != kCount) add(Box{L.mouths.x + dp(4) + static_cast<float>(i) * cell, L.mouths.y + dp(4), cell - dp(3), cell - dp(3)}, Btn::Between, -1, i);
        } else
        // no Boneco, o botão que leva ao esqueleto
        if (S.puppet() && !mouthing(S) && !S.playing() && popup_ == Popup::None) {
            const float w = dp(8 + 34) + font_.width(tr("Animar"), dp(13)) + dp(12), h = dp(38);
            L.mouths = Box{std::round((w_ - w) * 0.5f), timelineBottom ? insetTop_ + dp(6) : h_ - insetBottom_ - h - dp(6), w, h};
            add(L.mouths, Btn::Rig);
        } else
        // as bocas da camada que fala, do lado contrário à timeline
        if (mouthing(S)) {
            const float cell = std::min(dp(36), (w_ - dp(24)) / static_cast<float>(kMouthCells)), w = cell * static_cast<float>(kMouthCells) + dp(5);
            L.mouths = Box{std::round((w_ - w) * 0.5f), timelineBottom ? insetTop_ + dp(6) : h_ - insetBottom_ - cell - dp(11), w, cell + dp(5)};
            add(L.mouths, Btn::Blank);
            for (int i = 0; i < kMouthCells; ++i) add(Box{L.mouths.x + dp(4) + static_cast<float>(i) * cell, L.mouths.y + dp(4), cell - dp(3), cell - dp(3)}, Btn::Mouth, -1, i);
        }

        if (popup_ != Popup::None) {
            const Box M = popupBox(S, L);
            L.popup = M;
            add(M, Btn::Blank);
            if (popup_ == Popup::Onion) {
                add(Box{M.x + dp(8), M.y + dp(6), M.w - dp(16), dp(36)}, Btn::Item, -1, 0);                    // ligar/desligar
                add(Box{M.x + dp(8), M.y + dp(66), M.w - dp(16), dp(32)}, Btn::Slider, 0);                      // anteriores
                add(Box{M.x + dp(8), M.y + dp(120), M.w - dp(16), dp(32)}, Btn::Slider, 1);                     // seguintes
                add(Box{M.x + M.w - dp(76), M.y + M.h - dp(44), dp(64), dp(34)}, Btn::Item, -1, 1);             // OK
            } else if (popup_ == Popup::Dropper) {
                add(Box{M.x + dp(8), M.y + dp(40), dp(34), dp(32)}, Btn::Item, -1, 0);                          // menos um centésimo
                add(Box{M.x + M.w - dp(42), M.y + dp(40), dp(34), dp(32)}, Btn::Item, -1, 1);                    // mais um
                add(Box{M.x + dp(46), M.y + dp(40), M.w - dp(92), dp(32)}, Btn::Slider, 0);
                add(Box{M.x + M.w - dp(64), M.y + M.h - dp(38), dp(54), dp(30)}, Btn::Item, -1, 2);              // OK
            } else if (popup_ == Popup::LayerProps) {
                for (int i = 0; i < kPropCount; ++i) add(Box{M.x + dp(4), M.y + dp(4) + i * dp(kPropRow) + (i > 1 ? dp(36) : 0.f), dp(kPropOrder[i] == kPropMove ? kMoveW : kProps - 8), dp(kPropRow)}, Btn::Item, -1, kPropOrder[i]);
                for (const int k : {kPropBones, kPropNet}) add(Box{M.x + dp(4 + kMoveW + (k == kPropNet ? kBonesW : 0.f)), M.y + dp(4 + kPropRow * 3 + 36), dp(k == kPropNet ? kProps - 8 - kMoveW - kBonesW : kBonesW), dp(kPropRow)}, Btn::Item, -1, k);  // na mesma linha do movimento: o menu não cresce
                add(Box{M.x + dp(8), M.y + dp(kPropRow * 2 + 21), dp(kProps - 16), dp(22)}, Btn::Slider, 2);
                for (int i = 0; i < (counted(S) ? 4 : timed(S) ? 1 : 0); ++i) add(timeBox(M, i), Btn::Time, -1, i);
                add(keepBox(S, M), Btn::Time, -1, kKeep);
            } else if (popup_ == Popup::LayerStyle) {
                for (int i = 0; i < (styleOf(S).glow ? 6 : 5); ++i) if (i != 3) add(styleBox(M, i), Btn::StyleRow, -1, i);
                for (int k = kPixels; k <= (styleOf(S).glow ? kAlpha : kPixels); ++k) add(styleSlider(M, k), Btn::Slider, k);
            } else if (popup_ == Popup::LayerMode) {
                for (int i = 0; i < style::kModes; ++i) add(modeBox(M, i), Btn::StyleMode, -1, i);
            } else if (popup_ == Popup::Rename) {
                add(nameField(M), Btn::Search);
                if (!name_.text.empty()) add(typing::Field::clearBox(nameField(M), density), Btn::SearchClear);
                add(nameDone(M), Btn::Done);
            } else if (popup_ == Popup::FrameMenu) {
                for (int i = 0; i < frames::kActs; ++i) add(Box{M.x + static_cast<float>(i) * M.w / frames::kActs, M.y, M.w / frames::kActs, M.h}, Btn::Item, -1, i);
            } else if (popup_ == Popup::Main || popup_ == Popup::LayerMenu)
            {
                for (int i = 0; i < (popup_ == Popup::Main ? kMainCount : layerRows(S)); ++i) add(popup_ == Popup::Main ? mainRow(M, i) : Box{M.x + dp(4), M.y + dp(4) + i * dp(32), popup_ == Popup::LayerMenu && i == kLayerSound ? M.w * 0.56f : M.w - dp(8), dp(32)}, Btn::Item, -1, i);
                if (popup_ == Popup::LayerMenu) add(Box{M.x + dp(4) + M.w * 0.56f, M.y + dp(4) + kLayerSound * dp(32), M.w * 0.44f - dp(8), dp(32)}, Btn::Item, -1, kLayerVoice);  // na mesma linha do som
            }
            else if (popup_ == Popup::Colors)
                colorZones(M, add);
            else if (popup_ == Popup::Library)
                libraryZones(S, M, add);
            else if (popup_ == Popup::Photos)
                photoZones(M, add);
            else if (popup_ == Popup::Zip)
            {
                add(zipFiles(M), Btn::ZipFiles);
                if (forWorld_) for (int i = 0; i < std::min(kOwn, static_cast<int>(own_.size())); ++i) add(ownBox(M, i), Btn::OwnScene, -1, i);
            }
            else if (popup_ == Popup::Film) {
                if (film_ && !film_->project.empty()) add(zipFiles(M), Btn::FilmProject);
                else if (film_) { add(filmButton(M, 0), Btn::FilmLayer); add(filmButton(M, 1), Btn::FilmProject); }
            }
            else if (popup_ == Popup::Export) {
                for (int i = 0; i < outs(); ++i) add(kindBox(M, i), Btn::ExportKind, -1, i);
                if (exportKind != Out::Project) {
                    for (int i = 0; i < sides(); ++i) add(sideBox(M, i), Btn::ExportSide, -1, i);
                    if (photo()) { if (exportKind == Out::Png) for (int i = 0; i < 2; ++i) add(backingBox(M, i), Btn::ExportClear, -1, i); }
                    else if (suite_.on()) for (int i = 0; i < kOutRateCount; ++i) add(outRateBox(M, i), Btn::ExportRate, -1, i);
                    if (justVideo()) {}  // um vídeo não tem guias, e tem sempre fundo
                    else if (exportKind == Out::Film) for (int i = 0; i < 2; ++i) add(askBox(M, i), Btn::ExportGuides, -1, i);
                    else { add(guidesBox(M), Btn::ExportGuides, -1, exportGuides ? 0 : 1); add(clearBox(M), Btn::ExportClear); }
                }
                add(goBox(M), Btn::ExportGo);
            }
            else if (popup_ == Popup::Exporting) add(stopBox(M), Btn::ExportStop);
            else if (popup_ == Popup::Hearing) add(stopImportBox(M), Btn::SongStop);
            else if (popup_ == Popup::Voice) { add(voiceGo(M), Btn::VoiceGo); add(voiceQuit(M), Btn::VoiceQuit); }
            else if (popup_ == Popup::Tune)
                tuneZones(S, M, add);
            else if (popup_ == Popup::Sound) {
                const SoundMenu m = soundMenu(M);
                for (int i = 0; i < 3; ++i) add(m.slider[i], Btn::Slider, 6 + i);
                add(m.follow, Btn::SoundFollow);
                for (int i = 0; i < 4; ++i) add(m.act[i], Btn::SoundAct, -1, i);
            }
            else if (popup_ == Popup::Sounds) {
                if (asked_) add(songAsk(M), Btn::SongAsk);
                else for (size_t i = 0; songs_ && i < songs_->size(); ++i) {
                    const Box b = inside(Box{songList(M).x, songList(M).y + static_cast<float>(i) * dp(kSongRow) - songScroll(M, songAt_), songList(M).w, dp(kSongRow)}, songList(M));
                    if (b.h > 0) add(b, Btn::Song, -1, static_cast<int>(i));
                }
            }
            else {
                const float half = (M.w - dp(22)) * 0.5f, right = M.x + dp(14) + half;
                add(Box{M.x + dp(8), M.y + dp(8), half, dp(34)}, Btn::OpenLibrary);
                add(Box{right, M.y + dp(8), dp(40), dp(34)}, Btn::SizeStep, -1, 0);
                add(Box{right + half - dp(40), M.y + dp(8), dp(40), dp(34)}, Btn::SizeStep, -1, 1);
                for (int i = 0; i < 4; ++i) add(Box{i < 2 ? M.x + dp(8) : right, M.y + dp(i % 2 ? 114 : 64), half, dp(30)}, Btn::Slider, kPenSliders[i]);
                const bool er = S.tool == app::Tool::Eraser;
                if (!er) for (int i = 0; i < 3; ++i) add(Box{M.x + dp(8) + static_cast<float>(i) * half / 3.f, M.y + dp(150), half / 3.f, dp(32)}, Btn::DrawMode, -1, i);
                add(Box{er ? M.x + dp(8) : right, M.y + dp(150), er ? M.w - dp(16) : half, dp(32)}, Btn::Advanced);
            }
        }
        return L;
    }

    // ---------- o tempo da camada (no menu dela) ----------
    /** Uma coluna ao lado das outras opções; o cenário só tem nela o "Manter". */
    static constexpr float kMoveW = 76.f, kBonesW = 48.f;  // Movimento, Ossos e Malha cabem numa linha
    static constexpr float kProps = 180.f, kTime = 140.f, kPropRow = 26.f, kPropsTall = 226.f;  // baixo, por pedido do dono
    static constexpr int kPropCount = 7, kPropMove = 5, kPropStyle = 6, kPropBones = 7, kPropNet = 8, kPropOrder[kPropCount] = {0, 1, kPropStyle, kPropMove, 2, 3, 4};  // o movimento logo a seguir à opacidade
    static bool timed(const app::Session& S) { return S.document().layers[static_cast<size_t>(S.layer())].kind == 0; }
    /** Um vídeo importado pode começar noutro frame; as outras camadas começam sempre no primeiro. */
    static bool placed(const pdoc::Layer& l) { return l.timing == pdoc::TimeFree || (l.timing == pdoc::TimeNormal && l.tail == pdoc::TailEmpty); }
    static bool counted(const app::Session& S) {
        const pdoc::Layer& l = S.document().layers[static_cast<size_t>(S.layer())];
        return timed(S) && (l.timing == pdoc::TimeLoop || placed(l));
    }
    // ---------- o aspeto da camada (studio_style.hpp) ----------
    static constexpr float kLook = 224.f, kShine = 176.f, kLookRow = 34.f;
    static constexpr int kPixels = 20, kSize = 21, kSolid = 22, kAlpha = 23;  // os cursores; os do brilho à direita
    static const style::Style& styleOf(const app::Session& S) { return S.document().layers[static_cast<size_t>(S.layer())].style; }
    /** 0: modo; 1: Bloquear Alpha; 2: Máscara de corte; 3: Efeito pixel; 4: Efeito de Brilho; 5: a cor do brilho. */
    Box styleBox(const Box& M, int i) const {
        if (i == 5) return Box{M.x + dp(kLook), M.y + dp(6 + 42 * 3), dp(kShine - 8), dp(kLookRow)};
        return Box{M.x + dp(6), M.y + dp(6) + static_cast<float>(i) * dp(kLookRow) + (i > 3 ? dp(18) : 0.f), dp(kLook - 12), dp(kLookRow)};
    }
    Box styleSlider(const Box& M, int what) const {
        if (what == kPixels) return Box{M.x + dp(6), M.y + dp(6 + 3 * kLookRow + 22), dp(kLook - 12), dp(28)};
        return Box{M.x + dp(kLook), M.y + dp(6 + 16 + 42 * (what - kSize)), dp(kShine - 8), dp(26)};
    }
    static float slideOf(const style::Style& s, int what) {
        const auto at = [](int v, int lo, int hi) { return static_cast<float>(v - lo) / static_cast<float>(hi - lo); };
        return what == kPixels ? std::sqrt(at(s.pixel, 1, style::kMostPixel)) : what == kSize ? std::sqrt(at(s.size, 1, style::kMostGlow)) : what == kSolid ? at(s.solid, 0, 100) : at(s.alpha, 1, 100);
    }
    void slideStyle(app::Session& S, int what, float u) {
        style::Style s = styleOf(S);
        const auto to = [](float v, int lo, int hi) { return lo + static_cast<int>(std::lround(v * static_cast<float>(hi - lo))); };
        if (what == kPixels) s.pixel = to(u * u, 1, style::kMostPixel);  // mais devagar nos pequenos, onde um píxel conta
        if (what == kSize) s.size = to(u * u, 1, style::kMostGlow);
        if (what == kSolid) s.solid = to(u, 0, 100);
        if (what == kAlpha) s.alpha = to(u, 1, 100);
        S.styleLayer(S.layer(), s, true);
    }
    void styleTap(app::Session& S, int i) {
        style::Style s = styleOf(S);
        if (i == 0) { popup_ = Popup::LayerMode; return; }
        if (i == 5) { S.endOpacity(true); inkBefore_ = S.color; S.color = s.color; tinting_ = true; popup_ = Popup::Colors; return; }
        if (i == 1) s.lock = !s.lock;
        if (i == 2) s.clip = !s.clip;
        if (i == 4) s.glow = !s.glow;
        S.styleLayer(S.layer(), s);
    }
    /** Enquanto o painel das cores está aberto para o brilho, a cor escolhida vai para ele; ao fechar volta a cor do pincel. */
    void tintGlow(app::Session& S) {
        if (!tinting_) return;
        if (!S.isOpen()) { tinting_ = false; S.color = inkBefore_; return; }
        style::Style s = styleOf(S);
        s.color = S.color | 0xFF000000u;
        const bool open = popup_ == Popup::Colors;
        if (s != styleOf(S)) S.styleLayer(S.layer(), s, true);
        if (open) return;
        S.endOpacity(true);
        S.color = inkBefore_;
        tinting_ = false;
        if (popup_ == Popup::None) popup_ = Popup::LayerStyle;  // volta-se aonde se estava
    }
    void drawStyle(Painter& g, const app::Session& S, const Box& M) const {
        const style::Style& s = styleOf(S);
        const float ts = dp(13), note = dp(theme::kNote);
        const auto press = [&](const Box& b, int i) { if (down_ == Hit{Btn::StyleRow, -1, i} && !dragging_) g.rrect(b, dp(theme::kKey), theme::kTintOn); };
        const auto name = [&](const char* n, const Box& b) { g.text(font_, n, b.x + dp(8), b.y + b.h * 0.5f + ts * 0.36f, ts, theme::kInk); };
        const auto right = [&](const std::string& v, const Box& b) { g.text(font_, v, b.x + b.w - dp(8) - font_.width(v, note), b.y + b.h * 0.5f + note * 0.36f, note, theme::kAccent); };
        const auto slider = [&](int what) {
            const Box b = styleSlider(M, what);
            const float x0 = b.x + dp(14), x1 = b.x + b.w - dp(14), cy = b.y + b.h * 0.5f, kx = x0 + (x1 - x0) * slideOf(s, what);
            g.line(x0, cy, x1, cy, dp(4), theme::kOutline);
            g.line(x0, cy, kx, cy, dp(4), theme::kBlue);
            g.circle(kx, cy, dp(8), theme::kInk);
        };
        const Box mode = styleBox(M, 0);
        press(mode, 0);
        name(tr("Modo de mistura"), mode);
        right(tr(style::kNames[s.mode]), mode);
        const auto toggle = [&](int i, const char* n, bool on) {
            const Box b = styleBox(M, i);
            press(b, i);
            name(n, b);
            const float sx = b.x + b.w - dp(46), cy = b.y + b.h * 0.5f;
            g.rrect(Box{sx, cy - dp(10), dp(38), dp(20)}, dp(10), on ? theme::kBlue : theme::kOutline);
            g.circle(sx + (on ? dp(28) : dp(10)), cy, dp(8), theme::kWhite);
        };
        toggle(1, tr("Bloquear Alpha"), s.lock);
        toggle(2, tr("Máscara de corte"), s.clip);
        Box px = styleBox(M, 3);
        px.h = dp(26);
        name(tr("Efeito pixel"), px);
        right(std::to_string(s.pixel) + "px", px);
        slider(kPixels);
        toggle(4, tr("Efeito de Brilho"), s.glow);
        if (!s.glow) return;
        const float lx = M.x + dp(kLook - 3);
        g.line(lx, M.y + dp(12), lx, M.y + M.h - dp(12), dp(1), theme::kOutline);
        const std::pair<const char*, std::string> rows[3] = {{tr("Tamanho"), std::to_string(s.size) + "px"}, {tr("Solidez"), std::to_string(s.solid) + "%"}, {tr("Alpha"), std::to_string(s.alpha) + "%"}};
        for (int i = 0; i < 3; ++i) {
            const Box b{M.x + dp(kLook), M.y + dp(6 + 42 * i), dp(kShine - 8), dp(20)};
            name(rows[i].first, b);
            right(rows[i].second, b);
            slider(kSize + i);
        }
        const Box tint = styleBox(M, 5);
        press(tint, 5);
        name(tr("Colorida"), tint);
        g.circle(tint.x + tint.w - dp(20), tint.y + tint.h * 0.5f, dp(11), theme::kOutline);
        g.circle(tint.x + tint.w - dp(20), tint.y + tint.h * 0.5f, dp(9.5f), s.color);
    }
    Box modeBox(const Box& M, int i) const { return Box{M.x + dp(6) + static_cast<float>(i % 2) * (M.w - dp(12)) * 0.5f, M.y + dp(6) + static_cast<float>(i / 2) * dp(32), (M.w - dp(12)) * 0.5f, dp(32)}; }
    void drawModes(Painter& g, const app::Session& S, const Box& M) const {
        const float ts = dp(13);
        for (int i = 0; i < style::kModes; ++i) {
            const Box b = modeBox(M, i);
            const bool on = styleOf(S).mode == i;
            if (on) g.rrect(b.inset(dp(2)), dp(theme::kKey), theme::kAccent);
            else if (down_ == Hit{Btn::StyleMode, -1, i} && !dragging_) g.rrect(b, dp(theme::kKey), theme::kTintOn);
            g.text(font_, tr(style::kNames[i]), b.x + dp(12), b.y + b.h * 0.5f + ts * 0.36f, ts, on ? theme::kDark : theme::kInk);
        }
    }

    /** 0: o interruptor do loop; 1: menos; 2: mais; 3: "até ao fim" ou "no frame atual". */
    Box timeBox(const Box& M, int i) const {
        const float x = M.x + dp(kProps + 4), w = dp(kTime - 8);
        if (i == 0) return Box{x, M.y + dp(6), w, dp(32)};
        if (i < 3) return Box{i == 1 ? x : x + w - dp(44), M.y + dp(78), dp(44), dp(32)};
        return Box{x, M.y + dp(116), w, dp(32)};
    }
    /** O interruptor do "Manter": por baixo do loop, ou sozinho no cenário. */
    static constexpr int kKeep = 4;
    Box keepBox(const app::Session& S, const Box& M) const { return Box{M.x + dp(kProps + 4), M.y + dp(timed(S) ? 166.f : 6.f), dp(kTime - 8), dp(50)}; }
    void timeTap(app::Session& S, int i) {
        if (i == kKeep) { S.keepDrawing(S.layer(), !S.keeps()); return; }
        const pdoc::Layer l = S.document().layers[static_cast<size_t>(S.layer())];
        const bool loop = l.timing == pdoc::TimeLoop;
        if (i == 0) {  // ligar com uma só repetição não mudava nada: liga-se até ao fim
            S.timeLayer(S.layer(), !loop ? pdoc::TimeLoop : l.start > 0 ? pdoc::TimeFree : pdoc::TimeNormal, loop || l.repeats > 1 ? l.repeats : 0, l.start);
            return;
        }
        const int step = i == 1 ? -1 : 1;
        if (loop) S.timeLayer(S.layer(), l.timing, i == 3 ? (l.repeats ? 0 : 2) : l.repeats ? std::max(1, l.repeats + step) : 2, l.start);
        else S.timeLayer(S.layer(), pdoc::TimeFree, l.repeats, i == 3 ? S.frame() : l.start + step);
    }
    /** O menu principal, por grupos: o que entra, o que sai, a app. */
    Box mainRow(const Box& M, int i) const { return Box{M.x + dp(4), M.y + dp(4) + static_cast<float>(i) * dp(34) + (i > 3 ? dp(9) : 0.f) + (i > 4 ? dp(9) : 0.f), M.w - dp(8), dp(34)}; }
    void drawTime(Painter& g, const app::Session& S, const Box& M) const {
        const pdoc::Layer& l = S.document().layers[static_cast<size_t>(S.layer())];
        const float ts = dp(13), x = M.x + dp(kProps);
        g.line(x, M.y + dp(12), x, M.y + M.h - dp(12), dp(1), theme::kOutline);
        const auto toggle = [&](const Box& b, const char* n, bool on) {
            const float y = b.y + dp(16), at = b.x + b.w - dp(42);
            g.text(font_, n, b.x + dp(8), y + ts * 0.36f, ts, theme::kInk);
            g.rrect(Box{at, y - dp(10), dp(38), dp(20)}, dp(10), on ? theme::kBlue : theme::kOutline);
            g.circle(at + (on ? dp(28) : dp(10)), y, dp(8), theme::kWhite);
        };
        const Box keep = keepBox(S, M);
        toggle(keep, tr("Manter"), l.keep);
        g.text(font_, tr("No frame seguinte"), keep.x + dp(8), keep.y + dp(42), dp(theme::kNote), l.keep ? theme::kAccent : theme::kDim);
        if (!timed(S)) return;
        g.line(x + dp(12), keep.y - dp(7), M.x + M.w - dp(12), keep.y - dp(7), dp(1), theme::kOutline);
        const bool loop = l.timing == pdoc::TimeLoop, start = !loop && placed(l), live = loop || start;  // sem loop, o resto fica apagado
        const auto word = [&](int i, const std::string& s, bool on) {
            const Box b = timeBox(M, i), c{b.x + dp(1), b.y + dp(2), b.w - dp(2), b.h - dp(4)};
            g.rrect(c, dp(theme::kKey), on ? theme::kAccent : live ? theme::kTint : theme::kTrack);
            if (down_ == Hit{Btn::Time, -1, i} && !dragging_) g.rrect(c, dp(theme::kKey), theme::kPress);
            g.text(font_, s, c.x + (c.w - font_.width(s, ts)) * 0.5f, c.y + c.h * 0.5f + ts * 0.36f, ts, on ? theme::kDark : live ? theme::kInk : theme::kDim);
        };
        const Box less = timeBox(M, 1), more = timeBox(M, 2);
        toggle(timeBox(M, 0), tr("Loop"), loop);
        g.text(font_, start ? tr("Começa no frame") : tr("Repetições"), less.x + dp(8), less.y - dp(6), dp(theme::kNote), live ? theme::kAccent : theme::kDim);
        word(1, "−", false);
        word(2, "+", false);
        const std::string n = start ? std::to_string(l.timing == pdoc::TimeFree ? l.start + 1 : 1) : loop && l.repeats ? std::to_string(l.repeats) : "–";
        g.text(font_, n, (less.x + less.w + more.x - font_.width(n, ts)) * 0.5f, less.y + less.h * 0.5f + ts * 0.36f, ts, live ? theme::kStrong : theme::kDim);
        word(3, start ? tr("No frame atual") : tr("Até ao fim"), loop && l.repeats == 0);
    }

    frames::View framesView(const app::Session& S, const Layout& L) const {
        const auto row = [&](int layer) { return Box{L.strip.x, L.y[static_cast<size_t>(layer)], L.strip.w, dp(30)}; };
        // ao abrir-se, a lista pode mudar debaixo do dedo: até ele sair da linha onde pegou, a camada é a de onde saíram
        const int n = S.layerCount(), at = static_cast<int>(std::floor((std::max(L.names.y, std::min(ly_, L.names.y + L.names.h - 1.f)) - L.names.y + listAt(S, vpos_)) / rowH()));
        const int onto = carried_ && frames_.carrying() ? n - 1 - std::max(0, std::min(n - 1, at)) : S.layer();
        return frames::View{L.strip, row(S.layer()), cellW(), scroll_, row(onto), onto};
    }

    Box popupBox(const app::Session& S, const Layout& L) const {
        float w = dp(190), h = dp(80);
        if (popup_ == Popup::Colors) {  // ao centro (pedido do dono)
            w = dp(kColorsW); h = potsRest() + potHeight();
            return Box{std::round((w_ - w) * 0.5f), std::round(insetTop_ + std::max(dp(4), (h_ - insetTop_ - insetBottom_ - h) * 0.5f)), w, h};
        }
        if (popup_ == Popup::Main) { w = dp(156); h = dp(8 + 34 * kMainCount + 18); }
        if (popup_ == Popup::LayerMenu) h = dp(8.f + 32.f * static_cast<float>(layerRows(S)));
        if (popup_ == Popup::FrameMenu) {  // ao meio do ecrã, com as medidas do Kotlin antigo, mas botões soltos, sem painel nem título (pedido do dono)
            w = std::min(w_ - dp(8), dp(52 * frames::kActs)); h = dp(45);
            return Box{std::round((w_ - w) * 0.5f), std::round(insetTop_ + (h_ - insetTop_ - insetBottom_ - h) * 0.5f), w, h};
        }
        if (popup_ == Popup::Onion) {  // diálogo ao centro
            w = dp(240); h = dp(200);
            return Box{(w_ - w) * 0.5f, std::max(dp(4), (h_ - h) * 0.5f), w, h};
        }
        if (popup_ == Popup::Dropper) { w = dp(240); h = dp(116); }
        if (popup_ == Popup::Size) { w = std::min(w_ - dp(8), dp(330)); h = dp(190); }
        if (popup_ == Popup::Sound) { w = dp(222); h = dp(218); }
        if (popup_ == Popup::Sounds || popup_ == Popup::Hearing) {  // pequeno, ao centro
            const float tall = h_ - insetTop_ - insetBottom_;
            w = popup_ == Popup::Hearing ? dp(190) : std::min(w_ - dp(12), dp(260)); h = popup_ == Popup::Hearing ? dp(98) : std::min(tall - dp(12), dp(230));
            return Box{std::round((w_ - w) * 0.5f), std::round(insetTop_ + (tall - h) * 0.5f), w, h};
        }
        if (popup_ == Popup::Voice) {  // uma tira do lado contrário à timeline: a gravar, vê-se a animação
            w = std::min(w_ - dp(16), dp(250)); h = dp(44);
            return Box{std::round((w_ - w) * 0.5f), timelineBottom || suite_.on() ? insetTop_ + dp(6) : h_ - insetBottom_ - h - dp(6), w, h};
        }
        if (popup_ == Popup::LayerProps) { w = dp(kProps + kTime); h = dp(kPropsTall); }
        if (popup_ == Popup::LayerStyle) { w = dp(kLook + (styleOf(S).glow ? kShine : 0.f)); h = dp(12 + 5 * kLookRow + 18); }
        if (popup_ == Popup::LayerMode) { w = dp(330); h = dp(12 + 32 * ((style::kModes + 1) / 2)); }
        if (popup_ == Popup::Rename) {  // em cima: em baixo está o teclado
            w = std::min(w_ - dp(12), dp(356)); h = dp(50);
            return Box{std::round((w_ - w) * 0.5f), std::round(insetTop_ + dp(6)), w, h};
        }
        if (popup_ == Popup::Zip || popup_ == Popup::Film) {
            w = std::min(w_ - dp(12), dp(244)); h = popup_ != Popup::Zip ? dp(116) : forWorld_ && !own_.empty() ? dp(34 + 8 + 38) + static_cast<float>((std::min(kOwn, static_cast<int>(own_.size())) + 1) / 2) * dp(34) : dp(142);
            return Box{std::round((w_ - w) * 0.5f), std::round(insetTop_ + (h_ - insetTop_ - insetBottom_ - h) * 0.5f), w, h};
        }
        if (popup_ == Popup::Export || popup_ == Popup::Exporting) {
            w = popup_ == Popup::Exporting ? dp(190) : std::min(w_ - dp(12), dp(284)); h = popup_ == Popup::Exporting ? dp(98) : exportKind == Out::Project ? dp(124) : dp(photo() ? (exportKind == Out::Png ? 192 : 158) : suite_.on() ? 192 : 158);
            return Box{std::round((w_ - w) * 0.5f), std::round(insetTop_ + (h_ - insetTop_ - insetBottom_ - h) * 0.5f), w, h};
        }
        if (popup_ == Popup::Photos) {  // pequeno, ao centro
            const float tall = h_ - insetTop_ - insetBottom_;
            if (!loader_.active()) return album_.sheet(0, insetTop_, static_cast<float>(w_), tall, false);
            w = dp(190); h = dp(98);
            return Box{std::round((w_ - w) * 0.5f), std::round(insetTop_ + (tall - h) * 0.5f), w, h};
        }
        if (popup_ == Popup::Tune) return tuneBox(S);
        if (popup_ == Popup::Library) {
            const float tall = h_ - insetTop_ - insetBottom_;  // ao centro do ecrã, compacto
            w = std::min(w_ - dp(12), dp(356)); h = std::min(tall - dp(12), dp(296));
            if (keys_) return Box{std::round((w_ - w) * 0.5f), std::round(insetTop_ + dp(4)), w, h_ - insetTop_ - typing::covered(keyboard_, static_cast<float>(h_)) - dp(8)};
            return Box{std::round((w_ - w) * 0.5f), std::round(insetTop_ + (tall - h) * 0.5f), w, h};
        }
        if (popup_ != Popup::Size)  // os menus abrem todos ao centro do ecrã (pedido do dono)
            return Box{std::round((w_ - w) * 0.5f), std::round(insetTop_ + std::max(dp(4), (h_ - insetTop_ - insetBottom_ - h) * 0.5f)), w, h};
        // só o tamanho abre junto da ferramenta que o pediu, esteja onde estiver
        const Btn opener = sizeFrom_;
        if (const Box o = zone(L, opener); opener != Btn::None && o.w > 0) {
            const bool inBar = L.bar.has(o.x + o.w * 0.5f, o.y + o.h * 0.5f);
            const float px = inBar ? o.x - dp(4) : toolsRight ? L.panel.x - w - dp(6) : L.panel.x + L.panel.w + dp(6);
            const float py = !inBar ? o.y : timelineBottom ? L.bar.y - h - dp(6) : L.bar.y + L.bar.h + dp(16);
            return Box{std::max(dp(4), std::min(px, w_ - w - dp(4))), std::max(dp(4), std::min(py, h_ - h - dp(4))), w, h};
        }
        const float x = toolsRight ? L.panel.x - w - dp(6) : L.panel.x + L.panel.w + dp(6), y = L.panel.y + dp(37);
        return Box{std::max(dp(4), std::min(x, w_ - w - dp(4))), std::max(dp(4), std::min(y, h_ - h - dp(4))), w, h};
    }

    // ---------- rolar a linha do tempo ----------
    /**
     * Os frames andam com o dedo e o desenho com eles, como se tocasse: a marca do frame atual fica no sítio e é a fita que passa por ela; onde a fita
     * acaba, anda a marca. Numa fita que cabe toda no ecrã, a marca vai atrás do dedo.
     */
    void roll(app::Session& S, float dx, int64_t tMs) {
        if (S.strokeActive()) return;
        if (S.playing()) S.play(false, tMs);
        const Layout L = arrange(S);
        const float cell = cellW(), most = maxScroll(L);
        if (!rolling_ || static_cast<int>(std::min<double>(spot_, S.length() - 1)) != S.frame()) spot_ = S.frame() + 0.5;
        if (!rolling_) { rolling_ = true; speed_ = 0.f; rolledT_ = tMs; }
        const double was = std::min<double>(spot_, S.length());
        const float pin = std::max(0.f, std::min(static_cast<float>(spot_ * cell) - scroll_, L.strip.w));
        spot_ = std::max(0., std::min(spot_ - (most > 0.f ? dx : -dx) / cell, static_cast<double>(L.span) - 0.01));
        scroll_ = std::max(0.f, std::min(static_cast<float>(spot_ * cell) - pin, most));
        S.setFrame(static_cast<int>(spot_));
        seenFrame_ = S.frame();
        const auto at = [&](double f) { return static_cast<int64_t>(f * static_cast<double>(sound::kRate) / S.fps()); };
        S.sound().chase(at(was), at(std::min<double>(spot_, S.length())), tMs);
        if (tMs > rolledT_) { speed_ = speed_ * 0.6f + 0.4f * dx / static_cast<float>(tMs - rolledT_); rolledT_ = tMs; }
    }
    /** Largou-se a fita em andamento: continua e vai parando. */
    bool glideOn(app::Session& S, float dt, int64_t tMs) {
        if (!rolling_ || ptr_ >= 0) return false;
        const float was = scroll_;
        const double had = spot_;
        if (tMs - rolledT_ > 60 || std::fabs(speed_) < dp(0.03f)) { rolling_ = false; return false; }
        const float v = speed_ * std::exp(-dt / 180.f);
        roll(S, speed_ * dt, tMs);
        speed_ = v;
        if (scroll_ == was && spot_ == had) rolling_ = false;
        return true;
    }

    static Hit hitAt(const Layout& L, float x, float y, Btn skip = Btn::None) {
        for (size_t i = L.zones.size(); i-- > 0;)
            if (L.zones[i].box.has(x, y) && (skip == Btn::None || L.zones[i].hit.b != skip)) return L.zones[i].hit;
        return {};
    }

    void release() { ptr_ = ptr2_ = -1; down_ = Hit{}; dragging_ = false; lifted_ = -1; glide_.clear(); }
    void halt() { rolling_ = false; speed_ = 0.f; }

    void drag(app::Session& S, float x, float y, int64_t tMs) {
        if (std::fabs(y - dy0_) > rowH() * (frames_.carrying() ? 0.75f : 0.5f)) { carried_ = true; }
        if (frames_.carrying()) { lx_ = x; ly_ = y; }  // a linha por baixo do dedo é a de agora
        switch (down_.b) {
            case Btn::Frame: {  // arrastar os frames desliza a fita; depois de segurar, estende a escolha
                const Layout L = arrange(S);
                if (frames_.on(S) && !frames_.holding() && down_.layer == S.layer() && frames::Pick::real(S, down_.layer, down_.frame)) frames_.begin(S, down_.frame, x);
                if (frames_.holding()) frames_.drag(S, framesView(S, L), x, y);
                else roll(S, x - lx_, tMs);
                break;
            }
            case Btn::Frames: {
                if (!frames_.holding()) {
                    if (frames_.armed()) frames_.begin(S, frameAt(S, dx0_), x);
                    else { holdBarX_ = arrange(S).bar.x; carried_ = false; frames_.grab(S, framesView(S, arrange(S)), dx0_, dy0_, false); vpos_ = listAt(S, vpos_); }
                }
                if (frames_.holding()) frames_.drag(S, framesView(S, arrange(S)), x, y);
                break;
            }
            case Btn::Sound: {
                const Layout L = arrange(S);
                const tracks::View v = soundView(S, L);
                const auto part = static_cast<tracks::Part>(down_.layer);
                if (rows_.holding() || rows_.grab(S, v, part, down_.frame, dx0_)) rows_.drag(S, v, x, y);
                else if (part == tracks::Part::Name || part == tracks::Part::Mute) rows_.roll(S, v, ly_ - y);
                else roll(S, x - lx_, tMs);
                break;
            }
            case Btn::Solid: roll(S, x - lx_, tMs); break;
            case Btn::LayerGrip:  // pela pega a camada levanta-se logo
                if (lifted_ < 0) lift(S, down_.layer);
                break;
            case Btn::Layer: {  // deslizar os nomes rola as camadas (a menos que uma já esteja levantada)
                if (lifted_ >= 0) break;
                const float dy = ly_ - y;
                vpos_ = listAt(S, listAt(S, vpos_) + dy);
                vspeed_ = 0.5f * vspeed_ + 0.5f * dy / static_cast<float>(std::max<int64_t>(1, tMs - moveT_));
                moveT_ = tMs;
                break;
            }
            case Btn::Hold:
                acc_ += x - lx_;
                // muda quando o dedo passa de meio frame: responde logo e não treme
                while (acc_ >= cellW() * 0.6f) { S.holdStep(1); acc_ -= cellW(); }
                while (acc_ <= -cellW() * 0.6f) { S.holdStep(-1); acc_ += cellW(); }
                showEnd(S);
                break;
            case Btn::Slider: case Btn::Tune: slide(S, arrange(S), down_, x); break;
            case Btn::Loose: loosen(S, arrange(S), y, tMs); break;
            case Btn::Wheel: pick(S, arrange(S), x, y); break;
            case Btn::Category: case Btn::BrushItem: case Btn::MyBrush: case Btn::KeepBrush: case Btn::ForgetBrush: case Btn::Blank: case Btn::Photo: case Btn::Song:
                if (popup_ == Popup::Sounds) { const Box M = popupBox(S, arrange(S)); songAt_ = songScroll(M, songScroll(M, songAt_) + ly_ - y); }
                if (popup_ == Popup::Library) scrollLibrary(S, down_.b == Btn::Category, ly_ - y);
                if (popup_ == Popup::Photos) album_.pan(photos, popupBox(S, arrange(S)), ly_ - y);
                if (popup_ == Popup::Colors) scrollPalettes(ly_ - y);
                break;
            case Btn::Item: case Btn::MyColor: case Btn::KeepColor:
                if (popup_ == Popup::Colors) scrollPalettes(ly_ - y);
                break;
            case Btn::Expand: {
                const float dy = (y - dy0_) * (timelineBottom ? -1.f : 1.f);
                if (dy > dp(8)) expanded_ = true;
                if (dy < -dp(8)) expanded_ = false;
                break;
            }
            default: break;
        }
    }

    void drop(app::Session& S, float x, float y, int64_t tMs) {
        if (lifted_ >= 0) {
            ly_ = y;
            S.moveLayer(S.indexOfLayer(lifted_), S.layerCount() - 1 - liftSlot(S, arrange(S).names.y));
            return;
        }
        if (down_.b == Btn::Sound) { stay_ = rows_.holding(); rows_.drop(S, true); return; }
        if (down_.b == Btn::Layer) {
            const float v = tMs - moveT_ > 60 ? 0.f : vspeed_;
            vgoal_ = listAt(S, std::round((vpos_ + v * 160.f) / rowH()) * rowH());
            settling_ = vgoal_ != vpos_;
            return;
        }
        if (down_.b == Btn::BarTab) {  // fica na borda mais próxima
            const bool bottom = (timelineBottom ? h_ - dp(40) : dp(40)) + (y - dy0_) > h_ * 0.5f;
            if (bottom != timelineBottom) { timelineBottom = bottom; fit(S); }
        } else if (down_.b == Btn::PanelTab) {
            toolsRight = (toolsRight ? w_ - dp(40) : dp(40)) + (x - dx0_) > w_ * 0.5f;
        } else if (down_.b == Btn::Swatch) {
            const Layout L = arrange(S);
            if (hitAt(L, x, y - dp(24)).b == Btn::None) S.bucketAt(x, y - dp(24));  // o ponto é o da bolha, acima do dedo
        }
    }

    // ---------- definições avançadas do pincel (studio_tuning.hpp) ----------
    static bool rubberOf(const app::Session& S) { return S.tool == app::Tool::Eraser; }
    /** O que se pode afinar no pincel escolhido. */
    brushspec::Knobs knobs(const app::Session& S) const {
        const bool er = rubberOf(S);
        const std::string& id = er ? S.eraserBrush : S.brush;
        return brushspec::knobsOf(!er && id.empty() ? brushspec::kPen : id.c_str(), er ? S.eraserTaper : S.taper, er ? S.eraserHardness : S.hardness);
    }
    static const tune::Ref& tuneOf(const app::Session& S) { return rubberOf(S) ? S.eraserTune : S.penTune; }
    static tune::Tune tuneNow(const app::Session& S, const brushspec::Knobs& k) { return tuneOf(S) ? *tuneOf(S) : k.natural; }
    /** Fica com o pincel até se repor; igual ao de origem é o mesmo que não ter nenhuma. */
    void setTune(app::Session& S, const tune::Tune& T, const brushspec::Knobs& k) {
        const tune::Ref t = T == k.natural ? nullptr : std::make_shared<const tune::Tune>(T);
        (rubberOf(S) ? S.eraserTune : S.penTune) = t;
        auto& kept = lists(S).tunes;
        if (t) kept[rubberOf(S) ? S.eraserBrush : S.brush] = t; else kept.erase(rubberOf(S) ? S.eraserBrush : S.brush);
        example_.stale = true;
    }
    float valueOf(const app::Session& S, int code, const tune::Tune& T) const {
        const bool er = rubberOf(S);
        if (code < tune::kCount) return T[static_cast<tune::Field>(code)];
        return code == tuning::Size ? (er ? S.eraserWidth : S.width) : code == tuning::Opacity ? (er ? S.eraserOpacity : S.opacity) : code == tuning::Even ? S.smoothing : code == tuning::Rope ? S.stabilizer : static_cast<float>(S.drawMode);
    }
    static float placeOf(int code, float v) {
        if (code < tune::kCount) return tune::placeOf(tune::kFields[code], v);
        return std::max(0.f, std::min(1.f, code == tuning::Size ? std::log(v / kMinSize) / std::log(kMaxSize / kMinSize) : v));
    }
    void setValue(app::Session& S, int code, float v) {
        const bool er = rubberOf(S);
        if (code < tune::kCount) {
            const brushspec::Knobs k = knobs(S);
            tune::Tune T = tuneNow(S, k);
            T.set(code, v);
            setTune(S, T, k);
        } else if (code == tuning::Size) (er ? S.eraserWidth : S.width) = std::max(kMinSize, std::min(kMaxSize, std::round(v * 10.f) / 10.f));
        else if (code == tuning::Opacity) (er ? S.eraserOpacity : S.opacity) = std::max(0.05f, std::min(1.f, std::round(v * 100.f) / 100.f));
        else (code == tuning::Even ? S.smoothing : S.stabilizer) = std::max(0.f, std::min(1.f, std::round(v * 100.f) / 100.f));
        example_.stale = true;
    }
    static float stepped(float v, bool up) {  // o tamanho: passos finos nos traços finos
        const float step = v < 10.f || (v < 10.05f && !up) ? 0.1f : v < 100.f || (v < 100.5f && !up) ? 1.f : 10.f;
        return v + (up ? step : -step);
    }
    void stepValue(app::Session& S, int code, bool up) {
        const float v = valueOf(S, code, tuneNow(S, knobs(S)));
        if (code == tuning::Size) { setValue(S, code, stepped(v, up)); return; }
        const float step = code == tuning::Rope ? 1.f / 40.f : code < tune::kCount && tune::kFields[code].unit != tune::Unit::Percent ? 1.f : 0.01f;
        setValue(S, code, v + (up ? step : -step));
    }
    /** O separador aberto: noutro pincel pode não existir, e então é o primeiro. */
    int tuneTab(const std::vector<int>& tabs) const { return std::find(tabs.begin(), tabs.end(), tuneTab_) == tabs.end() ? tabs.front() : tuneTab_; }
    Box tuneBox(const app::Session& S) const {
        const brushspec::Knobs k = knobs(S);
        size_t most = 1;
        for (int t = 0; t < tune::kTabs; ++t) most = std::max(most, (tuning::rows(t, k.can, k.natural, rubberOf(S), true).size() + 1) / 2);
        const float tall = h_ - insetTop_ - insetBottom_, w = std::min(w_ - dp(12), dp(430)), h = std::min(tall - dp(4), dp(tuning::Frame::tall(static_cast<int>(most))));
        return Box{std::round((w_ - w) * 0.5f), std::round(insetTop_ + (tall - h) * 0.5f), w, h};
    }
    template <class Add>
    void tuneZones(const app::Session& S, const Box& M, Add&& add) const {
        const tuning::Frame F{M, density};
        const brushspec::Knobs k = knobs(S);
        const tune::Tune T = tuneNow(S, k);
        const std::vector<int> tabs = tuning::tabs(k.can, T, rubberOf(S)), rows = tuning::rows(tuneTab(tabs), k.can, T, rubberOf(S));
        for (size_t i = 0; i < tabs.size(); ++i) add(F.tab(static_cast<int>(i), static_cast<int>(tabs.size())), Btn::TuneTab, -1, tabs[i]);
        if (tuneOf(S)) add(F.reset(), Btn::TuneReset);
        for (size_t i = 0; i < rows.size(); ++i) {
            const Box c = F.cell(static_cast<int>(i));
            if (rows[i] == tuning::kGapCell) continue;
            if (tuning::isSwitch(rows[i])) add(c, Btn::TuneStep, rows[i], 0);
            else if (rows[i] == tuning::Mode) for (int m = 0; m < 3; ++m) add(F.mode(c, m, density), Btn::DrawMode, -1, m);
            else { add(F.minus(c, density), Btn::TuneStep, rows[i], -1); add(F.plus(c, density), Btn::TuneStep, rows[i], 1); add(F.rail(c, density), Btn::Tune, rows[i]); }
        }
    }
    /** Um traço do pincel como está afinado: a mão carrega mais no meio e acelera para o fim, para se ver a pressão e a velocidade. */
    const raster::Mask& example(const app::Session& S, const Box& at) {
        const bool er = rubberOf(S);
        const std::string& id = er ? S.eraserBrush : S.brush;
        const float width = er ? S.eraserWidth : S.width;
        const int w = static_cast<int>(at.w), h = static_cast<int>(at.h);
        if (!example_.stale && example_.id == id && example_.width == width && example_.w == w && example_.eraser == er) return example_.mask;
        example_ = Example{id, width, w, er, false, {}};
        brushspec::StrokeInfo info;
        info.brush = !er && id.empty() ? brushspec::kPen : id.c_str();
        info.width = width;
        info.taper = brushspec::taperOf(tuneOf(S), er ? S.eraserTaper : S.taper);
        info.hardness = er ? S.eraserHardness : S.hardness;
        info.tune = tuneOf(S);
        const float W = at.w, H = at.h, wide = std::max(dp(1.2f), std::min(width * density * 0.6f, H * 0.5f)), pad = wide * 0.5f + dp(8);
        Xform X;
        X.scale = wide / width;
        std::vector<stroke::Pt> pts;
        float ms = 0.f;
        for (int i = 0; i <= 64; ++i) {
            const float u = static_cast<float>(i) / 64.f, length = (W - 2 * pad) / X.scale;
            pts.push_back({(pad + (W - 2 * pad) * u) / X.scale, (H * 0.5f - std::sin(u * 6.2831853f) * std::max(0.f, H * 0.42f - wide * 0.5f)) / X.scale, 0.25f + 0.75f * std::sin(u * 3.1415927f), ms});
            ms += length / 64.f / (0.3f + 2.f * u);  // de devagar a depressa
        }
        stroke::Spec spec;
        if (brushspec::make(info, pts, true, false, &spec)) example_.mask = stroke::prepare(spec, pts, w, h, &X);
        return example_.mask;
    }
    /** Uma amostra de pincel no ecrã; as de cores próprias (nuvens, fogo, folhas) levam as suas. */
    void drawSample(Painter& g, const raster::Mask& m, int index, int x, int y) {
        raster::Mask at = m;
        at.x0 += x; at.y0 += y;
        if (at.tone.empty()) { g.mask(at, theme::kInk); return; }
        const uint8_t plain[3] = {static_cast<uint8_t>(theme::kInk >> 16), static_cast<uint8_t>(theme::kInk >> 8), static_cast<uint8_t>(theme::kInk)}, green[3] = {128, 196, 96};
        const library::Brush& brush = library::kBrushes[index];
        g.mask(at, tone::Palette(brush.preset.tip.dye, brush.category == library::NATURE ? green : plain));
    }
    void drawTuning(Painter& g, const app::Session& S, const Box& M) {
        const tuning::Frame F{M, density};
        const brushspec::Knobs k = knobs(S);
        const tune::Tune T = tuneNow(S, k);
        const bool er = rubberOf(S);
        const auto middle = [&](const char* text, const Box& b, float size, uint32_t color) { g.text(font_, text, b.x + (b.w - font_.width(text, size)) * 0.5f, b.y + b.h * 0.5f + size * 0.36f, size, color); };
        const Box s = F.sample(), r = F.reset(), bar = F.bar();
        g.rrect(s, dp(theme::kKey), theme::kTint);
        g.clip(s);
        drawSample(g, example(S, s), indexOf(er ? S.eraserBrush : S.brush), static_cast<int>(s.x), static_cast<int>(s.y));
        g.unclip();
        const Box n = F.name();
        g.text(font_, ellipsize(brushName(S), dp(theme::kText), n.w), n.x, n.y + n.h * 0.5f + dp(theme::kText) * 0.36f, dp(theme::kText), theme::kStrong);
        cellBg(g, r, Btn::TuneReset);
        middle(tr("Repor"), r, dp(theme::kText), tuneOf(S) ? theme::kInk : theme::kDim);
        const std::vector<int> tabs = tuning::tabs(k.can, T, er);
        const int open = tuneTab(tabs);
        g.rrect(bar, dp(theme::kKey), theme::kTint);
        for (size_t i = 0; i < tabs.size(); ++i) {
            const Box b = F.tab(static_cast<int>(i), static_cast<int>(tabs.size()));
            if (tabs[i] == open) g.rrect(b.inset(dp(2)), dp(theme::kKey - 1.5f), theme::kAccent);
            middle(tr(tune::kTabNames[tabs[i]]), b, dp(theme::kText), tabs[i] == open ? theme::kDark : theme::kInk);
        }
        const std::vector<int> rows = tuning::rows(open, k.can, T, er);
        for (size_t i = 0; i < rows.size(); ++i) {
            if (rows[i] == tuning::kGapCell) continue;
            const float v = valueOf(S, rows[i], T);
            tuning::drawCell(g, font_, F.cell(static_cast<int>(i)), rows[i], v, placeOf(rows[i], v), down_.b == Btn::TuneStep && down_.layer == rows[i] ? down_.frame : 0, density);
        }
    }

    /** A semelhança da varinha, na régua ao lado dos botões: em cima aceita mais. */
    void loosen(app::Session& S, const Layout& L, float y, int64_t t) {
        if (L.loose.h <= 0.f) return;
        const Box r = looseRail(L.loose);
        S.setWandLoose(1.f - (y - r.y) / r.h);
        say(looseness(S), t);
    }
    Box looseRail(const Box& b) const { return Box{b.x + b.w * 0.5f, b.y + dp(16), 0.f, b.h - dp(32)}; }
    static std::string looseness(const app::Session& S) { return lang::with(tr("Semelhança %"), {std::to_string(std::lround(S.wandLoose * 100.f)) + "%"}); }

    void slide(app::Session& S, const Layout& L, const Hit& h, float x) {
        if (h.b == Btn::Tune) {
            for (const Zone& z : L.zones) {
                if (!(z.hit == h)) continue;
                const float x0 = tuning::Frame::railFrom(z.box, density), x1 = tuning::Frame::railTo(z.box, density), u = std::max(0.f, std::min(1.f, (x - x0) / std::max(1.f, x1 - x0)));
                setValue(S, h.layer, h.layer < tune::kCount ? tune::valueAt(tune::kFields[h.layer], u) : h.layer == tuning::Size ? kMinSize * std::pow(kMaxSize / kMinSize, u) : u);
            }
            return;
        }
        if (popup_ == Popup::Onion) {  // h.layer: 0 = anteriores, 1 = seguintes; h.frame não se usa
            const float x0 = L.popup.x + dp(24), x1 = L.popup.x + L.popup.w - dp(24);
            const float u = std::max(0.f, std::min(1.f, (x - x0) / std::max(1.f, x1 - x0)));
            (h.layer == 0 ? S.onionBefore : S.onionAfter) = static_cast<int>(std::lround(u * 3.f));
            return;
        }
        if (popup_ == Popup::Dropper) {  // 0,05 em 0,05 s, e com mais espaço para os tempos curtos
            const Box b = zone(L, Btn::Slider);
            const float u = std::clamp((x - b.x - dp(12)) / std::max(1.f, b.w - dp(24)), 0.f, 1.f);
            setDrop(S, static_cast<int>(std::lround((app::Session::kDropLeast + (app::Session::kDropMost - app::Session::kDropLeast) * u * u) / 50.f)) * 50);
            return;
        }
        float x0 = L.popup.x + dp(20), x1 = L.popup.x + (popup_ == Popup::LayerProps ? dp(kProps) : L.popup.w) - dp(20);
        if (popup_ == Popup::Size) for (const Zone& z : L.zones) if (z.hit == h) { x0 = z.box.x + dp(12); x1 = z.box.x + z.box.w - dp(12); }
        if (popup_ == Popup::LayerStyle) { const Box b = styleSlider(L.popup, h.layer); x0 = b.x + dp(14); x1 = b.x + b.w - dp(14); }
        const float u = std::max(0.f, std::min(1.f, (x - x0) / std::max(1.f, x1 - x0)));
        if (popup_ == Popup::LayerStyle) { slideStyle(S, h.layer, u); return; }
        if (popup_ == Popup::Colors) { setChannel(S, h.layer, u); return; }
        if (h.layer >= 6) { slideSound(S, h.layer - 6, u); return; }
        if (h.layer == kEven || h.layer == kRope) { (h.layer == kEven ? S.smoothing : S.stabilizer) = std::round(u * 100.f) / 100.f; return; }
        if (h.layer == 2) { S.previewOpacity(S.layer(), std::max(5, static_cast<int>(std::lround(u * 100.f)))); return; }
        if (h.layer == 1) {
            (S.tool == app::Tool::Eraser ? S.eraserOpacity : S.opacity) = std::max(0.05f, std::round(u * 100.f) / 100.f);
            return;
        }
        const float v = std::round(kMinSize * std::pow(kMaxSize / kMinSize, u) * 10.f) / 10.f;
        (S.tool == app::Tool::Eraser ? S.eraserWidth : S.width) = v;
    }

    void say(const std::string& text, int64_t t) { toast_ = text; toastUntil_ = t + kToastMs; }

    void tap(app::Session& S, const Hit& h, int64_t t) {
        const bool twice = h.b == lastTap_ && t - lastTapT_ < kTwiceMs;
        lastTap_ = h.b; lastTapT_ = t;
        switch (h.b) {
            case Btn::Menu: popup_ = Popup::Main; break;
            case Btn::Camera: startMoving(S, app::Session::Moving::Camera, t); break;
            case Btn::Studio: openStudio(S, t); break;
            case Btn::Solid:  // o nome leva ao Studio, onde se marcam os keyframes dele; um frame leva a esse frame
                if (h.layer == 0) { openStudio(S, t); break; }
                S.setFrame(std::min<int64_t>(h.frame, S.length() - 1));
                if (h.frame >= S.length()) say(tr("A animação acaba antes. Cria frames ou puxa a pega do último até aqui."), t);
                break;
            case Btn::Reference:  // mostra e esconde; sem nenhuma, escolhe-se
                if (ref_.loading()) break;
                if (ref_.has()) ref_.show(!ref_.shown());
                else if (const std::string kept = reference::beside(S.project()->path()); reference::Window::exists(kept)) ref_.reopen(kept);
                else openPhotos(S, t, true);
                break;
            case Btn::PhotoAsk: if (photos) photos->ask(); break;
            case Btn::PhotoStop: cancelImport(S); break;
            case Btn::Photo: if (album_.tap(photos, h.frame) == album::Step::Chosen) taken(S, t); break;
            case Btn::ZipFiles: if (photos) photos->browse(); break;
            case Btn::OwnScene:
                if (ownMore(h.frame)) { ownFrom_ += kOwn - 1; if (ownFrom_ >= own_.size()) ownFrom_ = 0; }
                else if (ownAt(h.frame) < own_.size()) { const auto o = own_[ownAt(h.frame)]; seek_ = scene(o.first, o.second); reading(S); }
                break;
            case Btn::FilmLayer: bring(S, std::move(film_), t, room ? room() : -1); break;
            case Btn::ExportSide: if (photo()) photoSide_ = h.frame; else exportSide = sideOf(h.frame); break;
            case Btn::ExportRate: exportRate = kOutRates[h.frame]; break;
            case Btn::ExportKind: exportKind = outAt(h.frame); break;
            case Btn::ExportGuides: exportGuides = h.frame == 1; break;
            case Btn::ExportClear: exportClear = photo() ? h.frame == 1 : !exportClear; break;
            case Btn::ExportGo: if ((exportKind != Out::Gif && (exportKind != Out::Images || !clearOut())) || !locked(pro::Export)) out_ = exportKind; break;
            case Btn::ExportStop: stop_ = true; popup_ = Popup::None; break;
            case Btn::FilmProject: wantsProject_ = true; popup_ = Popup::None; break;
            case Btn::PhotoDone:
                taken(S, t);
                break;
            case Btn::Lasso:
                S.tool = app::Tool::Lasso;
                if (twice) S.unpick();
                break;
            case Btn::Picked:
                if (h.frame == kNone) S.unpick();
                else if (h.frame == kLean) S.lassoLean = !S.lassoLean;
                else if (h.frame == kCopy) { if (S.copyPicked()) say(tr("Copiado: muda de frame ou de camada e toca em Colar"), t); }
                else if (h.frame == kPaste) S.paste();
                else if (h.frame == kAll) { if (!S.pickAll()) say(tr("Não há nada para escolher neste frame"), t); }
                else if (h.frame == kFill) S.fillArea();
                else if (h.frame == kErase) S.eraseHere();
                else if (h.frame == kInvert) S.invertArea();
                else if (h.frame == kFlipH || h.frame == kFlipV) S.mirrorPicked(h.frame == kFlipV);
                else { S.lassoRect = h.frame == kRect; S.lassoWand = h.frame == kWand; }
                break;
            case Btn::Fit: fit(S); break;
            case Btn::More: popup_ = Popup::LayerMenu; break;
            case Btn::Expand: expanded_ = !expanded_; seenLayer_ = -1; break;
            case Btn::Layer: case Btn::LayerGrip:
                if (S.layer() == h.layer) popup_ = Popup::LayerProps;
                else S.setLayer(h.layer);
                break;
            case Btn::Time: timeTap(S, h.frame); break;
            case Btn::Frames: popup_ = Popup::FrameMenu; break;  // tocar nos escolhidos: o painel vale para todos
            case Btn::Frame:
                if (frames_.on(S)) { frames_.clear(); break; }
                if (S.layer() == h.layer && S.frame() == h.frame) {
                    const pdoc::Layer& l = S.document().layers[static_cast<size_t>(h.layer)];
                    const int64_t k = S.document().localOf(l, h.frame);
                    if (k >= 0 && k < static_cast<int64_t>(l.frames.size())) popup_ = Popup::FrameMenu;
                } else { const int was = S.frame(); S.selectCell(h.layer, h.frame); if (S.frame() != was) S.hear(); }
                break;
            case Btn::Swatch:
                popup_ = Popup::Colors;
                picking_ = true;
                before_ = S.color;
                break;
            case Btn::ColorTab: colorTab_ = static_cast<ColorTab>(h.frame); break;
            case Btn::ColorBack: S.color = before_; break;
            case Btn::KeepColor: say(inks.toggle(S.color) ? tr("Cor guardada em Paletas") : tr("Cor retirada das guardadas"), t); scrollPalettes(0.f); break;
            case Btn::RecentColor: takeColor(S, inks.recent, h.frame); break;
            case Btn::MyColor: takeColor(S, inks.mine, h.frame); break;
            case Btn::Brush:
            case Btn::Eraser: {  // um toque escolhe-a; já escolhida, abre a biblioteca; dois toques: as configurações (ver também [touch])
                const app::Tool to = h.b == Btn::Brush ? app::Tool::Pen : app::Tool::Eraser;
                if (twice) { popup_ = Popup::Size; sizeFrom_ = h.b; }
                else if (S.tool == to) openLibrary(S);
                S.tool = to;
                break;
            }
            case Btn::SizeStep: {
                setValue(S, tuning::Size, stepped(S.tool == app::Tool::Eraser ? S.eraserWidth : S.width, h.frame > 0));
                break;
            }
            case Btn::Advanced: popup_ = Popup::Tune; break;
            case Btn::StyleRow: styleTap(S, h.frame); break;
            case Btn::StyleMode: { style::Style s = styleOf(S); s.mode = h.frame; S.styleLayer(S.layer(), s); popup_ = Popup::LayerStyle; break; }
            case Btn::TuneTab: tuneTab_ = h.frame; break;
            case Btn::TuneReset: { const brushspec::Knobs k = knobs(S); setTune(S, k.natural, k); say(tr("Pincel reposto"), t); break; }
            case Btn::TuneStep:
                if (tuning::isSwitch(h.layer)) setValue(S, h.layer, valueOf(S, h.layer, tuneNow(S, knobs(S))) > 0.5f ? 0.f : 1.f);
                else stepValue(S, h.layer, h.frame > 0);
                break;
            case Btn::DrawMode: S.drawMode = h.frame; break;
            case Btn::OpenLibrary: openLibrary(S); break;
            case Btn::Category: category_ = h.frame; listScroll_ = 0.f; break;
            case Btn::BrushItem:
                choose(S, h.frame - 1);
                lists(S).used(S.tool == app::Tool::Eraser ? S.eraserBrush : S.brush);
                popup_ = Popup::None;
                break;
            case Btn::LibraryTab: tab_ = static_cast<LibraryTab>(h.frame); listScroll_ = 0.f; break;
            case Btn::Search:
                if (popup_ == Popup::Rename) { ++name_.serial; break; }
                if (!keys_) { keys_ = true; scrollLibrary(S, false, 0.f); }
                ++find_.serial;
                break;
            case Btn::Done: endTyping(S); break;
            case Btn::SearchClear:
                if (popup_ == Popup::Rename) { name_.clear(); break; }
                find_.clear(); listScroll_ = 0.f; break;
            case Btn::KeepBrush: {
                const bool er = S.tool == app::Tool::Eraser;
                const bool fresh = lists(S).keep({er ? S.eraserBrush : S.brush, er ? S.eraserWidth : S.width, er ? S.eraserOpacity : S.opacity});
                say(fresh ? tr("Pincel guardado") : tr("Este pincel já está guardado"), t);
                break;
            }
            case Btn::ForgetBrush: lists(S).remove(static_cast<size_t>(h.frame)); scrollLibrary(S, false, 0.f); break;
            case Btn::MyBrush: {
                const std::vector<brushlist::Mine>& mine = lists(S).mine;
                if (h.frame < 0 || static_cast<size_t>(h.frame) >= mine.size()) break;
                const brushlist::Mine m = mine[static_cast<size_t>(h.frame)];
                choose(S, indexOf(m.id));
                const bool er = S.tool == app::Tool::Eraser;
                (er ? S.eraserWidth : S.width) = m.width;
                (er ? S.eraserOpacity : S.opacity) = m.opacity;
                lists(S).used(m.id);
                popup_ = Popup::None;
                break;
            }
            case Btn::AddFrame: S.addFrame(); break;
            case Btn::Undo: S.undo(); break;
            case Btn::Redo: S.redo(); break;
            case Btn::Play: S.play(!S.playing(), t); break;
            case Btn::Prev: S.setFrame(S.frame() - 1); S.hear(); break;
            case Btn::Next: S.setFrame(S.frame() + 1); S.hear(); break;
            case Btn::Sound: tapSound(S, h); break;
            case Btn::SoundAct: actSound(S, h.frame, t); break;
            case Btn::SoundFollow: S.followSound(!S.followsSound()); break;
            case Btn::SongAsk: if (photos) photos->askSounds(); break;
            case Btn::SongStop: quitHearing(); break;
            case Btn::VoiceGo: tapVoice(S, t); break;
            case Btn::Rig: startMoving(S, app::Session::Moving::Bones, t); break;
            case Btn::Mouth: tapMouth(S, h.frame, t); break;
            case Btn::Between: tapBetween(S, h.frame, t); break;
            case Btn::VoiceQuit: quitVoice(S); break;
            case Btn::Song:
                if (songs_ && photos && h.frame >= 0 && static_cast<size_t>(h.frame) < songs_->size()) {
                    const media::Entry e = (*songs_)[static_cast<size_t>(h.frame)];
                    hearSong(S, e.name, e.ms, [from = photos, id = e.id](std::vector<uint8_t>* f) { return from->readSound(id, f); });
                }
                break;
            case Btn::Item:
                if (popup_ == Popup::Onion) {
                    if (h.frame == 0) { S.onion = !S.onion; break; }
                } else if (popup_ == Popup::Dropper) {
                    if (h.frame < 2) { setDrop(S, S.dropMs + (h.frame ? 10 : -10)); break; }  // ao centésimo
                } else if (popup_ == Popup::Main) {
                    if (h.frame == 0) { openPhotos(S, t, false); break; }
                    if (h.frame == 1) { forWorld_ = false; popup_ = Popup::Zip; break; }
                    if (h.frame == 2) S.showGuides(!S.field().shown);
                    if (h.frame == 3) { askExport(S); break; }
                    if (h.frame == 4) leaving_ = true;
                } else if (popup_ == Popup::LayerMenu) {
                    if (h.frame == kLayerSound) { openSongs(S, t); break; }
                    if (h.frame == kLayerVoice) { if (!locked(pro::Voice)) openVoice(S, t); break; }
                    if (h.frame == 3) { popup_ = Popup::Onion; break; }
                    if (h.frame == 4) { popup_ = Popup::Dropper; break; }
                    if (h.frame == 5) { S.backdrop.shown = !S.backdrop.shown; S.listen(); fit(S); }
                    else if (h.frame == 0) S.addLayer(); else S.addScenery();
                }
                else if (popup_ == Popup::LayerProps) {
                    const int l = S.layer();
                    const pdoc::Layer& layer = S.project()->doc.layers[static_cast<size_t>(l)];
                    if (h.frame == 0) { name_.set(layer.name); popup_ = Popup::Rename; break; }
                    if (h.frame == kPropStyle) { popup_ = Popup::LayerStyle; break; }
                    if (h.frame == kPropNet) { startMoving(S, app::Session::Moving::Net, t); break; }
                    if (h.frame == kPropBones) { startMoving(S, app::Session::Moving::Bones, t); break; }
                    if (h.frame == kPropMove) { startMoving(S, app::Session::Moving::Layer, t); break; }
                    if (h.frame == 1) S.showLayer(l, !layer.visible);
                    if (h.frame == 2 || h.frame == 3) S.duplicateLayer(l, h.frame == 3);
                    if (h.frame == 4) say(S.removeLayer(l) ? tr("Camada apagada. Dois dedos desfazem") : tr("A última camada não se apaga"), t);
                }
                else if (popup_ == Popup::FrameMenu) { if (!frameAct(S, h.frame, t)) break; }
                else if (popup_ == Popup::Colors) S.color = 0xFF000000u | colors::kPalettes[h.frame / 12].c[h.frame % 12];
                popup_ = Popup::None;
                break;
            default: break;
        }
    }

    // ---------- conta-gotas ----------
    static void setDrop(app::Session& S, int ms) { S.dropMs = std::clamp(ms, app::Session::kDropLeast, app::Session::kDropMost); }
    void drawDropper(Painter& g, const app::Session& S, const Layout& L) const {
        const Box& M = L.popup;
        char num[16];
        std::snprintf(num, sizeof num, "%d%c%02d s", S.dropMs / 1000, lang::now() == lang::kEnglish ? '.' : ',', S.dropMs % 1000 / 10);
        g.text(font_, tr("Segurar para abrir"), M.x + dp(12), M.y + dp(25), dp(13), theme::kInk);
        g.text(font_, num, M.x + M.w - dp(12) - font_.width(num, dp(15)), M.y + dp(25), dp(15), theme::kStrong);
        for (const Zone& z : L.zones) {
            const Box& b = z.box;
            const float cx = b.x + b.w * 0.5f, cy = b.y + b.h * 0.5f;
            if (z.hit.b == Btn::Slider) {
                const float x0 = b.x + dp(12), x1 = b.x + b.w - dp(12), u = std::sqrt(static_cast<float>(S.dropMs - app::Session::kDropLeast) / static_cast<float>(app::Session::kDropMost - app::Session::kDropLeast)), kx = x0 + (x1 - x0) * u;
                g.line(x0, cy, x1, cy, dp(4), theme::kOutline);
                if (u > 0.f) g.line(x0, cy, kx, cy, dp(4), theme::kAccent);
                g.circle(kx, cy, dp(9), theme::kInk);
            } else if (z.hit.b == Btn::Item && z.hit.frame < 2) {
                g.rrect(b, dp(theme::kKey), theme::kTint);
                if (down_ == z.hit && !dragging_) g.rrect(b, dp(theme::kKey), theme::kPress);
                g.line(cx - dp(5), cy, cx + dp(5), cy, dp(1.8f), theme::kInk);
                if (z.hit.frame) g.line(cx, cy - dp(5), cx, cy + dp(5), dp(1.8f), theme::kInk);
            } else if (z.hit.b == Btn::Item) {
                g.rrect(b, dp(theme::kKey), theme::kBlue);
                sign(g, Sign::Check, b, dp(18), theme::kWhite);
            }
        }
    }

    // ---------- som ----------
    struct SoundMenu {  // o que se faz a um pedaço de som
        Box slider[3], follow, act[4];
    };
    SoundMenu soundMenu(const Box& M) const {
        SoundMenu m;
        for (int i = 0; i < 3; ++i) m.slider[i] = Box{M.x + dp(8), M.y + dp(22) + static_cast<float>(i) * dp(42), M.w - dp(16), dp(26)};
        m.follow = Box{M.x + dp(6), M.y + dp(144), M.w - dp(12), dp(32)};
        const float w = (M.w - dp(12)) / 4.f;
        for (int i = 0; i < 4; ++i) m.act[i] = Box{M.x + dp(6) + static_cast<float>(i) * w, M.y + dp(178), w, dp(36)};
        return m;
    }
    /** O que há por baixo das camadas: a linha do cenário 3D e as faixas de som. */
    float under(const app::Session& S, bool open) const { return solids_.height(S) + rows_.height(S, open); }
    Box solidRow(const app::Session& S, const Layout& L) const {
        return solids_.height(S) > 0.f ? Box{L.strip.x, L.bar.y + dp(4) + static_cast<float>(std::max(2, L.rows)) * rowH(), L.strip.w, dp(solids::Row::kLine)} : Box{};
    }
    tracks::View soundView(const app::Session& S, const Layout& L) const {
        tracks::View v;
        const float y = L.bar.y + dp(4) + static_cast<float>(std::max(2, L.rows)) * rowH() + solids_.height(S);
        const float h = rows_.height(S, expanded_);
        v.names = Box{L.bar.x + dp(4), y, dp(125), h};
        v.strip = Box{L.strip.x, y, L.strip.w, h};
        v.cell = cellW(); v.scroll = scroll_; v.fps = S.fps();
        return v;
    }
    /** O corte que se pode fazer aqui: o princípio do frame atual, se calha dentro do pedaço. */
    bool splits(const app::Session& S) const {
        const pdoc::Clip* c = rows_.pick(S);
        const int64_t at = sound::atFrame(S.frame(), S.fps());
        return c && at - c->start >= sound::kShortest && c->start + c->length - at >= sound::kShortest;
    }
    static int64_t fadeMost(const pdoc::Clip& c) { return std::min<int64_t>(c.length, 5 * sound::kRate); }
    void slideSound(app::Session& S, int what, float u) {
        sound::Tracks now = S.tracks();
        size_t t, k;
        if (!sound::find(now, rows_.chosen, &t, &k)) return;
        pdoc::Clip& c = now[t].clips[k];
        if (what == 0) {  // até ao dobro; a meio, onde é o normal, encosta
            const int v = static_cast<int>(std::lround(u * 200.f));
            c.volume = std::abs(v - 100) < 5 ? 100 : v;
        } else {
            const int64_t v = std::min(fadeMost(c), static_cast<int64_t>(std::lround(u * static_cast<double>(fadeMost(c)) / 4800.0)) * 4800);
            (what == 1 ? c.fadeIn : c.fadeOut) = v;
        }
        S.previewTracks(std::move(now));
    }
    void tapSound(app::Session& S, const Hit& h) {
        const auto part = static_cast<tracks::Part>(h.layer);
        if (part == tracks::Part::Mute) {
            S.editTracks([&](sound::Tracks& t) { if (h.frame >= static_cast<int>(t.size())) return false; t[static_cast<size_t>(h.frame)].muted = !t[static_cast<size_t>(h.frame)].muted; return true; });
            return;
        }
        const pdoc::Clip* c = nullptr;
        if (part == tracks::Part::Clip || part == tracks::Part::Left || part == tracks::Part::Right) c = tracks::Rows::nth(S, h.frame);
        else if (part == tracks::Part::Name && h.frame < static_cast<int>(S.tracks().size())) {  // o nome vale pelo pedaço que está no frame atual, ou o primeiro
            const int64_t at = sound::atFrame(S.frame(), S.fps());
            for (const pdoc::Clip& one : S.tracks()[static_cast<size_t>(h.frame)].clips) if (!c || one.start <= at) c = &one;
        }
        if (!c) { rows_.chosen = -1; return; }
        if (rows_.chosen == c->id && !S.playing()) popup_ = Popup::Sound;
        rows_.chosen = c->id;
    }
    void actSound(app::Session& S, int what, int64_t t) {
        const int64_t id = rows_.chosen;
        if (what == 3) { if (!locked(pro::Voice)) lipsync(S, id, t); return; }
        if (what == 0) {
            if (!splits(S)) { say(tr("Põe-te num frame a meio do som para o partir"), t); return; }
            S.editTracks([&](sound::Tracks& all) { return sound::split(all, id, sound::atFrame(S.frame(), S.fps()), S.freshId()); });
        } else if (what == 1) {
            const int64_t fresh = S.freshId();
            if (S.editTracks([&](sound::Tracks& all) { return sound::duplicate(all, id, fresh); })) rows_.chosen = fresh;
        } else {
            S.editTracks([&](sound::Tracks& all) { return sound::remove(all, id); });
            say(tr("Som apagado. Dois dedos desfazem"), t);
        }
        popup_ = Popup::None;
    }
    void drawSoundMenu(Painter& g, app::Session& S, const Box& M) {
        const pdoc::Clip* const c = rows_.pick(S);
        if (!c) return;
        const SoundMenu m = soundMenu(M);
        const float ts = dp(12);
        static constexpr const char* kNames[3] = {"Volume", "Entrada suave", "Saída suave"};
        for (int i = 0; i < 3; ++i) {
            const Box& b = m.slider[i];
            const int64_t fade = i == 1 ? c->fadeIn : c->fadeOut;
            const float u = i == 0 ? static_cast<float>(c->volume) / 200.f : static_cast<float>(fade) / static_cast<float>(std::max<int64_t>(1, fadeMost(*c)));
            const int tenths = static_cast<int>((fade + 2400) / 4800);
            const std::string value = i == 0 ? std::to_string(c->volume) + "%" : std::to_string(tenths / 10) + "," + std::to_string(tenths % 10) + " s";
            g.text(font_, tr(kNames[i]), M.x + dp(12), b.y - dp(3), ts, theme::kInk);
            g.text(font_, value, M.x + M.w - dp(12) - font_.width(value, ts), b.y - dp(3), ts, theme::kInk);
            const float x0 = M.x + dp(20), x1 = M.x + M.w - dp(20), cy = b.y + b.h * 0.5f, kx = x0 + (x1 - x0) * std::min(1.f, u);
            g.line(x0, cy, x1, cy, dp(4), theme::kOutline);
            g.line(x0, cy, kx, cy, dp(4), theme::kBlue);
            g.circle(kx, cy, dp(8), theme::kInk);
        }
        const bool on = S.followsSound();
        const float cy = m.follow.y + m.follow.h * 0.5f, x = m.follow.x + dp(5);
        g.rrect(Box{x, cy - dp(9), dp(34), dp(18)}, dp(9), on ? theme::kBlue : theme::kOutline);
        g.circle(x + (on ? dp(25) : dp(9)), cy, dp(7), theme::kWhite);
        g.text(font_, tr("Animar até ao fim do som"), x + dp(42), cy + ts * 0.36f, ts, theme::kInk);
        static constexpr Sign kActs[4] = {Sign::Split, Sign::Copy, Sign::Trash, Sign::Mouth};
        for (int i = 0; i < 4; ++i) {
            const Hit h{Btn::SoundAct, -1, i};
            if (down_ == h && !dragging_) g.rrect(m.act[i], dp(theme::kKey), theme::kTintOn);
            sign(g, kActs[i], m.act[i], dp(18), i == 0 && !splits(S) ? theme::kDim : theme::kInk);
        }
        mark(g, m.act[3]);
    }
    static constexpr float kSongRow = 36.f;
    Box songList(const Box& M) const { return Box{M.x + dp(6), M.y + dp(36), M.w - dp(12), M.h - dp(42)}; }
    float songScroll(const Box& M, float v) const { return std::max(0.f, std::min(v, static_cast<float>(songs_ ? songs_->size() : 0) * dp(kSongRow) - songList(M).h)); }
    void openSongs(app::Session& S, int64_t t) {
        popup_ = Popup::None;
        if (!photos) { say(tr("Só no telemóvel"), t); return; }
        if (S.playing()) S.play(false, t);
        S.unpick();
        songs_ = nullptr;
        songAt_ = 0;
        asked_ = !photos->soundsAllowed();
        if (asked_) { photos->askSounds(); popup_ = Popup::Sounds; } else pickSong();
    }
    /** Abre os ficheiros do telemóvel por cima da app; se este Android não os tiver, a nossa lista. */
    void pickSong(bool own = false) {
        tuning_ = !own && photos->pickSound();
        popup_ = tuning_ ? Popup::None : Popup::Sounds;
        if (!tuning_) photos->refreshSounds();
    }
    /** Começa a abrir um som para a timeline. */
    void hearSong(app::Session& S, std::string name, int64_t ms, std::function<bool(std::vector<uint8_t>*)> read) {
        auto h = std::make_shared<sound::Heard>();
        h->name = std::move(name);
        if (const size_t dot = h->name.rfind('.'); dot != std::string::npos && dot > 0 && h->name.size() - dot <= 5) h->name.resize(dot);
        h->about = ms > 0 ? ms * sound::kRate / 1000 : 0;
        came_.reset();
        listener_.start(std::move(h), S.sound().folder(), std::move(read));
        popup_ = Popup::Hearing;
    }
    /** O vídeo tinha som, mas não se conseguiu tirar ou abrir. */
    bool muted() { return !listener_.good() && (!listener_.heard()->file.empty() || listener_.heard()->late == sound::kUnread); }
    // ---------- desenhos do meio (studio_tween.hpp) ----------
    enum BetweenKey : int { kFewer, kCount, kMore, kSoft, kMake, kLeave, kBetweenCells };
    /** Mostra as linhas dos dois desenhos, cada par da sua cor, para se ver que linha vai para onde. */
    void openBetween(app::Session& S, int64_t t) {
        between_ = {};
        if (!S.gap(&between_.gap)) { say(tr("Desenha primeiro o frame seguinte"), t); return; }
        S.unpick();
        mouthing_ = false;
        const int held = between_.gap.to - between_.gap.from;
        between_.count = held > 1 ? std::min(app::Session::kMostBetween, held / 2) : 3;  // os que cabem sem mudar o tempo, a dois frames cada um
        between_.plan = S.tweenPlan(between_.gap, between_.links);
        between_.on = true;
    }
    void tapBetween(app::Session& S, int what, int64_t t) {
        if (what == kFewer) between_.count = std::max(1, between_.count - 1);
        else if (what == kMore) between_.count = std::min(app::Session::kMostBetween, between_.count + 1);
        else if (what == kSoft) between_.soft = !between_.soft;
        else if (what == kLeave) between_ = {};
        else if (what == kMake) {
            filling_ = S.startBetween(between_.count, between_.soft, between_.links);
            between_ = {};
            (void)t;
        }
    }
    bool tickBetween(app::Session& S, int64_t t) {
        if (filling_) {
            int missed = 0;
            if (!S.betweening()) { filling_ = false; return true; }
            if (!S.tickBetween(&missed)) return true;
            filling_ = false;
            say(missed ? tr("Feitos. Alguma cor ficou por pintar: a linha não fecha") : tr("Desenhos do meio feitos. Dois dedos desfazem"), t);
            return true;
        }
        if (!between_.on) return false;
        tween::Gap g;
        if (S.playing() || !S.gap(&g)) { between_ = {}; return true; }
        if (g.a == between_.gap.a && g.b == between_.gap.b) return false;
        openBetween(S, t);  // mudou de frame ou de camada: outros dois desenhos
        return true;
    }
    /** O traço mais perto do dedo: de que desenho, e qual. */
    int lineAt(const app::Session& S, float x, float y, int only, bool* second) const {
        int best = -1;
        float least = dp(26);
        for (const int side : {0, 1}) {
            if (only >= 0 && side != only) continue;
            const auto d = S.document().drawings.find(side ? between_.gap.b : between_.gap.a);
            if (d == S.document().drawings.end()) continue;
            for (size_t i = 0; i < d->second.strokes.size(); ++i) {
                if (!tween::bendable(d->second.strokes[i])) continue;
                const tween::Line l = tween::lineOf(d->second.strokes[i], static_cast<int>(i));
                for (int k = 0; k <= tween::kSteps; ++k) {
                    const tween::C z = l.point(static_cast<double>(k) / tween::kSteps);
                    float sx, sy;
                    S.layerToScreen(static_cast<float>(z.real()), static_cast<float>(z.imag()), &sx, &sy);
                    const float far = std::hypot(sx - x, sy - y);
                    if (far < least) { least = far; best = static_cast<int>(i); *second = side != 0; }
                }
            }
        }
        return best;
    }
    /** Arrastar de uma linha para a outra liga-as; largar no vazio separa-as. */
    bool tie(app::Session& S, int action, int id, float x, float y) {
        Between& b = between_;
        if (!b.on || popup_ != Popup::None) return false;
        if (action == app::Down) {
            if (b.ptr >= 0) return true;
            if (ptr_ >= 0 || hitAt(arrange(S), x, y).b != Btn::None) return false;
            b.ptr = id; b.x = x; b.y = y;
            b.held = lineAt(S, x, y, -1, &b.second);
            return true;
        }
        if (id != b.ptr) return false;
        b.x = x; b.y = y;
        if (action == app::Move) return true;
        const int from = b.held;
        const bool second = b.second;
        b.ptr = b.held = -1;
        if (action == app::Cancel || from < 0) return true;
        bool side = false;
        const int to = lineAt(S, x, y, second ? 0 : 1, &side);
        // com quem está cada um, visto do lado do dedo ([here]) e do outro
        const auto mateOf = [&](int stroke, bool here) {
            const bool inB = here == second;
            const std::vector<int>& mate = inB ? b.plan.mateB : b.plan.mateA;
            if (stroke < 0 || stroke >= static_cast<int>(mate.size()) || mate[static_cast<size_t>(stroke)] < 0) return -1;
            const tween::Pair& p = b.plan.pairs[static_cast<size_t>(mate[static_cast<size_t>(stroke)])];
            return inB ? p.a.stroke : p.b.stroke;
        };
        const int now = mateOf(from, true), other = mateOf(to, false);
        if (to == now) return true;
        const auto link = [&](int here, int there) {
            const std::pair<int, int> k{second ? there : here, second ? here : there};
            b.links.erase(std::remove_if(b.links.begin(), b.links.end(), [&](const auto& l) { return (k.first >= 0 && l.first == k.first) || (k.second >= 0 && l.second == k.second); }), b.links.end());
            b.links.push_back(k);
        };
        link(from, to);
        if (now >= 0 && other >= 0) link(other, now);  // os que perderam o par ficam um com o outro
        b.plan = S.tweenPlan(b.gap, b.links);
        return true;
    }
    void drawBetween(Painter& g, const app::Session& S, const Layout& L) const {
        if (S.betweening()) return;
        const Between& b = between_;
        static constexpr uint32_t kPairs[8] = {0xFFFF5C7Au, 0xFF2EA8FFu, 0xFF22B573u, 0xFFFF9F1Cu, 0xFFA259FFu, 0xFF00B8B0u, 0xFFE040A0u, 0xFF8A9A00u};
        const auto line = [&](const tween::Line& l, uint32_t c, float thick) {
            const int n = l.length > 0 ? tween::kSteps : 0;
            float px = 0, py = 0;
            for (int i = 0; i <= n; ++i) {
                const tween::C z = l.point(static_cast<double>(i) / tween::kSteps);
                float x, y;
                S.layerToScreen(static_cast<float>(z.real()), static_cast<float>(z.imag()), &x, &y);
                if (!n) g.circle(x, y, thick * 1.6f, c);
                if (i) g.line(px, py, x, y, thick, c);
                px = x; py = y;
            }
        };
        for (const int side : {0, 1}) {
            const auto d = S.document().drawings.find(side ? b.gap.b : b.gap.a);
            if (d == S.document().drawings.end()) return;
            const std::vector<int>& mate = side ? b.plan.mateB : b.plan.mateA;
            for (size_t i = 0; i < d->second.strokes.size() && i < mate.size(); ++i)
                if (mate[i] < 0 && tween::bendable(d->second.strokes[i])) line(tween::lineOf(d->second.strokes[i], static_cast<int>(i)), 0xFF9AA0A8u, dp(2.f));  // sozinha
        }
        for (size_t i = 0; i < b.plan.pairs.size(); ++i) {
            const tween::Pair& p = b.plan.pairs[i];
            const uint32_t c = kPairs[i % 8];
            line(p.a, c, dp(3.2f)); line(p.b, c, dp(2.f));
            float x0, y0, x1, y1;
            const tween::C from = p.a.point(0.5), to = p.b.point(p.way(p.to[tween::kSteps / 2]));
            S.layerToScreen(static_cast<float>(from.real()), static_cast<float>(from.imag()), &x0, &y0);
            S.layerToScreen(static_cast<float>(to.real()), static_cast<float>(to.imag()), &x1, &y1);
            const int dots = static_cast<int>(std::hypot(x1 - x0, y1 - y0) / dp(9));
            for (int k = 1; k < dots && k < 80; ++k) { const float u = static_cast<float>(k) / static_cast<float>(dots); g.circle(x0 + (x1 - x0) * u, y0 + (y1 - y0) * u, dp(1.4f), c); }
        }
        if (b.ptr >= 0 && b.held >= 0) { g.circle(b.x, b.y - dp(30), dp(9), theme::kInk); g.circle(b.x, b.y - dp(30), dp(7), theme::kAccent); }
        if (L.mouths.w <= 0.f) return;
        card(g, L.mouths, dp(theme::kPanel));
        for (const Zone& z : L.zones) {
            if (z.hit.b != Btn::Between) continue;
            const bool on = (z.hit.frame == kSoft && b.soft) || z.hit.frame == kMake;
            g.rrect(z.box, dp(theme::kKey), on ? theme::kAccent : theme::kTint);
            if (down_ == z.hit && !dragging_) g.rrect(z.box, dp(theme::kKey), theme::kPress);
            const uint32_t c = on ? theme::kDark : theme::kInk;
            const float cx = z.box.x + z.box.w * 0.5f, cy = z.box.y + z.box.h * 0.5f;
            if (z.hit.frame == kFewer || z.hit.frame == kMore) {
                g.line(cx - dp(6), cy, cx + dp(6), cy, dp(2), c);
                if (z.hit.frame == kMore) g.line(cx, cy - dp(6), cx, cy + dp(6), dp(2), c);
            } else sign(g, z.hit.frame == kSoft ? Sign::Soft : z.hit.frame == kMake ? Sign::Check : Sign::Close, z.box, dp(17), c);
        }
        const std::string n = std::to_string(b.count);
        g.text(font_, n, L.mouths.x + dp(4 + 36 + 16.5f) - font_.width(n, dp(15)) * 0.5f, L.mouths.y + L.mouths.h * 0.5f + dp(5.4f), dp(15), theme::kInk);
    }

    // ---------- a boca que fala (studio_lips.hpp) ----------
    static constexpr int kMouthMove = mouth::kShapes, kMouthClose = kMouthMove + 1, kMouthCells = kMouthClose + 1;
    /** Ouve a faixa do som [clip] e põe uma camada a falar. */
    void lipsync(app::Session& S, int64_t clip, int64_t t) {
        popup_ = Popup::None;
        std::vector<lips::Part> parts = S.voiceParts(clip);
        if (parts.empty()) { say(tr("O som ainda está a abrir"), t); return; }
        ear_.start(std::move(parts), S.fps());
        say(tr("A ouvir a voz…"), t);
    }
    bool tickLips(app::Session& S, int64_t t) {
        std::vector<lips::Said> said;
        if (!ear_.poll(&said)) return false;
        const bool fresh = S.speaker() < 0;
        if (!S.speak(said)) { say(tr("Não se ouviu nenhuma voz neste som"), t); return true; }
        rows_.leave();
        mouthing_ = true;
        announce(fresh ? tr("Já fala! Põe a boca no sítio e desenha por cima, se quiseres") : tr("Já fala!"), t, 4000);
        return true;
    }
    bool mouthing(const app::Session& S) const { return mouthing_ && !S.playing() && popup_ == Popup::None && S.speaks(S.layer()); }
    void tapMouth(app::Session& S, int what, int64_t t) {
        if (what == kMouthMove) startMoving(S, app::Session::Moving::Layer, t);
        else if (what == kMouthClose) mouthing_ = false;
        else S.setMouth(what);
    }
    void drawMouths(Painter& g, const app::Session& S, const Layout& L) const {
        if (L.mouths.w <= 0.f) return;
        if (S.puppet() && !mouthing(S)) {
            const Box& m = L.mouths;
            g.rrect(m, dp(theme::kPanel), theme::kBlue);
            if (down_.b == Btn::Rig && !dragging_) g.rrect(m, dp(theme::kPanel), theme::kPress);
            rigs::Strip::face(g, font_, density, rigs::Key::Figure, Box{m.x + dp(6), m.y, dp(30), m.h}, theme::kWhite);
            g.text(font_, tr("Animar"), m.x + dp(8 + 34), m.y + m.h * 0.5f + dp(4.7f), dp(13), theme::kWhite);
            return;
        }
        card(g, L.mouths, dp(theme::kPanel));
        const int now = S.mouthNow();
        for (const Zone& z : L.zones) {
            if (z.hit.b != Btn::Mouth) continue;
            const Box& b = z.box;
            if (z.hit.frame == kMouthClose) { sign(g, Sign::Close, b, dp(15), theme::kInk); continue; }
            if (z.hit.frame == kMouthMove) { sign(g, Sign::Lean, b, dp(16), theme::kInk); continue; }
            const bool on = z.hit.frame == now;
            g.rrect(b, dp(theme::kKey), on ? theme::kAccent : theme::kTint);
            if (down_ == z.hit && !dragging_) g.rrect(b, dp(theme::kKey), theme::kPress);
            const float cx = b.x + b.w * 0.5f, cy = b.y + b.h * 0.5f, k = b.w * 0.4f;
            for (const lips::Piece& p : lips::art(z.hit.frame)) {
                if (p.fill) continue;
                for (size_t i = 0; i + 3 < p.xy.size(); i += 2) g.line(cx + p.xy[i] * k, cy + p.xy[i + 1] * k, cx + p.xy[i + 2] * k, cy + p.xy[i + 3] * k, dp(1.6f), on ? theme::kDark : theme::kInk);
            }
        }
    }
    // ---------- gravar a voz (studio_voice.hpp) ----------
    Box voiceGo(const Box& M) const { return Box{M.x + dp(4), M.y + dp(4), dp(40), M.h - dp(8)}; }
    Box voiceQuit(const Box& M) const { return Box{M.x + M.w - dp(40), M.y + dp(4), dp(36), M.h - dp(8)}; }
    void openVoice(app::Session& S, int64_t t) {
        popup_ = Popup::None;
        if (!voice_.able()) { say(tr("Só no telemóvel"), t); return; }
        if (S.playing()) S.play(false, t);
        S.unpick();
        if (photos && !photos->voiceAllowed()) photos->askVoice();
        popup_ = Popup::Voice;
    }
    /** A bola vermelha: começa; a gravar, acaba e a voz fica numa faixa. */
    void tapVoice(app::Session& S, int64_t t) {
        if (voice_.on()) { endVoice(S, t); return; }
        if (photos && !photos->voiceAllowed()) { photos->askVoice(); return; }
        voiceFrom_ = -1;
        voice_.start();
    }
    /** A gravar, a imagem anda calada: a animação ou, no editor de vídeo, o filme, que no fim volta a onde se começou. */
    void rollVoice(app::Session& S, bool on, int64_t t) {
        if (!suite_.on()) { S.dub(on, t); return; }
        film::Reel& r = suite_.reel();
        if (on) { voiceAt_ = r.needle(); if (r.needle() < r.length()) r.play(S, true, t, true); return; }
        if (r.playing()) r.play(S, false, t);
        if (voiceAt_ >= 0) r.seek(voiceAt_);
        voiceAt_ = -1;
    }
    void quitVoice(app::Session& S) { voice_.drop(); rollVoice(S, false, tickT_); voiceFrom_ = -1; popup_ = Popup::None; }
    void endVoice(app::Session& S, int64_t t) {
        const bool rolling = voiceFrom_ >= 0;
        std::vector<int16_t> heard = rolling ? voice_.take(voiceFrom_) : std::vector<int16_t>{};
        quitVoice(S);
        if (static_cast<int64_t>(heard.size()) < sound::kShortest) return;
        sound::lift(heard);
        const std::string word = tr("Voz");
        int n = 1;
        for (const pdoc::Track& k : S.tracks()) n += k.name.compare(0, word.size() + 1, word + " ") == 0;
        spoken_ = suite_.on();
        if (spoken_) for (const film::Lane& l : suite_.reel().film().lanes) for (const film::Piece& p : l.pieces) n += p.kind == film::Sound && p.name.compare(0, word.size() + 1, word + " ") == 0;
        const int64_t ms = static_cast<int64_t>(heard.size()) * 1000 / sound::kRate;
        hearSong(S, word + " " + std::to_string(n), ms, [s = std::move(heard)](std::vector<uint8_t>* f) { *f = sound::wav(s); return true; });
        (void)t;
    }
    bool tickVoice(app::Session& S, int64_t t) {
        if (popup_ != Popup::Voice) { if (voice_.on()) { voice_.drop(); rollVoice(S, false, t); } return false; }
        if (!voice_.on()) return false;
        if (voice_.lost()) {
            const bool some = voiceFrom_ >= 0;
            if (some) endVoice(S, t); else quitVoice(S);
            announce(some ? tr("O microfone desligou-se: ficou o que se gravou") : tr("Não se conseguiu ligar o microfone"), t, 4000);
            return true;
        }
        if (voiceFrom_ < 0 && voice_.count() > 0) { voiceFrom_ = t; rollVoice(S, true, t); }  // já se está a ouvir: a animação começa
        if (voice_.full()) endVoice(S, t);
        return true;
    }
    void drawVoice(Painter& g, const app::Session&, const Box& M) const {
        const Box go = voiceGo(M), quit = voiceQuit(M);
        const float cx = go.x + go.w * 0.5f, cy = go.y + go.h * 0.5f, ts = dp(12);
        const uint32_t red = 0xFFE5483Du;
        g.border(Box{cx - dp(13), cy - dp(13), dp(26), dp(26)}, dp(13), dp(2), theme::kInk);
        if (voice_.on()) g.rrect(Box{cx - dp(5.5f), cy - dp(5.5f), dp(11), dp(11)}, dp(2), red); else g.circle(cx, cy, dp(9), red);
        const int64_t s = voiceFrom_ >= 0 && voice_.on() ? (tickT_ - voiceFrom_) / 100 : 0;
        char time[24];
        std::snprintf(time, sizeof time, "%d:%02d.%d", static_cast<int>(s / 600), static_cast<int>(s / 10 % 60), static_cast<int>(s % 10));
        const float tw = font_.width("00:00.0", ts), x0 = go.x + go.w + dp(8), x1 = quit.x - tw - dp(8), step = dp(4);
        if (voice_.on()) {
            const std::vector<float> w = voice_.wave(static_cast<size_t>(std::max(1.f, (x1 - x0) / step)));
            for (size_t i = 0; i < w.size(); ++i) {
                const float h = std::max(dp(2), std::sqrt(w[i]) * dp(28)), x = x1 - static_cast<float>(w.size() - i) * step;
                g.rrect(Box{x, cy - h * 0.5f, dp(2), h}, dp(1), theme::kAccent);
            }
        } else g.text(font_, tr("Gravar voz"), x0, cy + ts * 0.36f, ts, theme::kInk);
        g.text(font_, time, x1 + dp(8), cy + ts * 0.36f, ts, theme::kStrong);
        sign(g, Sign::Close, quit, dp(16), theme::kInk);
    }
    bool tickSound(app::Session& S, int64_t t) {
        bool redraw = tickVoice(S, t);
        redraw = tickLips(S, t) || redraw;
        redraw = tickBetween(S, t) || redraw;
        opening_ = S.sound().working();
        if (opening_) redraw = true;  // as ondas aparecem à medida que se abrem
        if (popup_ == Popup::Sound && !rows_.pick(S)) { popup_ = Popup::None; redraw = true; }
        if (popup_ == Popup::Sounds && photos) {
            if (asked_ && photos->soundsAllowed()) { asked_ = false; pickSong(); redraw = true; }
            if (const media::List l = asked_ ? nullptr : photos->sounds(); l != songs_) { songs_ = l; redraw = true; }
        }
        if (std::vector<media::Entry> one; tuning_ && photos) {
            const media::Source::Choice c = photos->picked(&one);
            if (c == media::Source::Choice::Waiting) return redraw;
            tuning_ = false;
            if (c == media::Source::Choice::Broken) pickSong(true);
            else if (one.empty()) announce(tr("Nenhum som escolhido"), t, 3000);
            else hearSong(S, one[0].name, one[0].ms, [from = photos, id = one[0].id](std::vector<uint8_t>* f) { return from->readSound(id, f); });
            return true;
        }
        if (popup_ != Popup::Hearing) return redraw;
        if (listener_.working()) return true;
        if (suite_.on() && came_) {
            const bool ok = suite_.video(S, *came_, listener_.good() ? listener_.heard() : nullptr);
            const bool mute = ok && muted();
            came_.reset();
            listener_.drop();
            popup_ = Popup::None;
            if (!ok) announce(tr("Não se conseguiu importar o vídeo: vê se há espaço no telemóvel"), t, 5000);
            else if (mute) announce(tr("O vídeo entrou, mas não se conseguiu ler o som dele"), t, 4000);
            nextFilm(S);
            return true;
        }
        if (suite_.on()) {
            const bool said = std::exchange(spoken_, false), ok = listener_.good() && (said ? suite_.spoke(S, *listener_.heard()) : suite_.sound(S, *listener_.heard()));
            listener_.drop();
            popup_ = Popup::None;
            if (!ok) announce(tr("Não se conseguiu ler este som"), t, 4000);
            return true;
        }
        const bool only = S.length() == 1 && S.tracks().empty();  // um projeto por começar: passa a durar o que dura o som
        const int before = tracks::Rows::shown(S, false);
        const int64_t id = listener_.good() ? S.addSound(*listener_.heard(), sound::atFrame(S.frame(), S.fps())) : -1;
        listener_.drop();
        popup_ = Popup::None;
        if (id < 0) { announce(tr("Não se conseguiu ler este som"), t, 4000); return true; }
        if (only) S.followSound(true);
        rows_.chosen = id;
        rows_.reveal(S, expanded_);
        if (tracks::Rows::shown(S, false) != before) fit(S);
        return true;
    }
    void middleText(Painter& g, const std::string& text, const Box& b, float size) const {
        g.text(font_, text, b.x + (b.w - font_.width(text, size)) * 0.5f, b.y + b.h * 0.5f + size * 0.36f, size, theme::kInk);
    }
    void quitHearing() { spoken_ = false; listener_.drop(); came_.reset(); films_.clear(); popup_ = Popup::None; }
    void drawHearing(Painter& g, const Box& M) const {
        const sound::Heard* const h = listener_.heard();
        const Box bar{M.x + dp(14), M.y + dp(38), M.w - dp(28), dp(6)};
        middleText(g, came_ ? tr("A importar o vídeo") : tr("A importar o som"), Box{M.x, M.y + dp(8), M.w, dp(26)}, dp(theme::kText));
        g.rrect(bar, dp(3), theme::kDark);
        if (came_) g.rrect(Box{bar.x, bar.y, std::max(dp(6), bar.w * static_cast<float>(came_->part) / 1000.f), bar.h}, dp(3), theme::kBlue);
        else if (h && h->about > 0) g.rrect(Box{bar.x, bar.y, std::max(dp(6), bar.w * std::min(1.f, static_cast<float>(h->pcm->ready()) / static_cast<float>(h->about))), bar.h}, dp(3), theme::kBlue);
        g.rrect(stopImportBox(M), dp(theme::kKey), theme::kTint);
        middleText(g, tr("Parar"), stopImportBox(M), dp(14));
    }
    void drawSongs(Painter& g, const Box& M) const {
        const Box list = songList(M);
        middleText(g, tr("Som"), Box{M.x, M.y + dp(6), M.w, dp(26)}, dp(14));
        if (asked_) {
            middleText(g, tr("Falta a autorização para os sons"), Box{list.x, list.y + dp(20), list.w, dp(24)}, dp(theme::kText));
            g.rrect(songAsk(M), dp(theme::kKey), theme::kBlue);
            middleText(g, tr("Autorizar"), songAsk(M), dp(13));
            return;
        }
        if (!songs_ || songs_->empty()) { middleText(g, songs_ ? tr("Não há sons no telemóvel") : tr("A ler…"), list, dp(theme::kText)); return; }
        const float at = songScroll(M, songAt_), ts = dp(theme::kText);
        g.clip(list);
        for (size_t i = static_cast<size_t>(at / dp(kSongRow)); i < songs_->size(); ++i) {
            const Box b{list.x, list.y + static_cast<float>(i) * dp(kSongRow) - at, list.w, dp(kSongRow)};
            if (b.y >= list.y + list.h) break;
            if (down_.b == Btn::Song && down_.frame == static_cast<int>(i) && !dragging_) g.rrect(b, dp(theme::kKey), theme::kTintOn);
            const media::Entry& e = (*songs_)[i];
            const int64_t s = (std::max<int64_t>(0, e.ms) + 500) / 1000;
            char time[24];
            std::snprintf(time, sizeof time, "%d:%02d", static_cast<int>(s / 60), static_cast<int>(s % 60));
            const float tw = font_.width(time, dp(11));
            sign(g, Sign::Music, Box{b.x + dp(4), b.y, dp(26), b.h}, dp(16), theme::kAccent);
            g.text(font_, ellipsize(e.name, ts, b.w - tw - dp(52)), b.x + dp(34), b.y + b.h * 0.5f + ts * 0.36f, ts, theme::kInk);
            g.text(font_, time, b.x + b.w - tw - dp(8), b.y + b.h * 0.5f + dp(4), dp(11), theme::kAccent);
        }
        g.unclip();
    }
    Box songAsk(const Box& M) const { return Box{M.x + (M.w - dp(120)) * 0.5f, M.y + dp(90), dp(120), dp(32)}; }

    /** O frame que está neste sítio da fita. */
    int frameAt(const app::Session& S, float x) const { return std::max(0, static_cast<int>((x - arrange(S).strip.x + scroll_) / cellW())); }
    /** Uma ação do painel dos frames, nos escolhidos ou no atual. false = não se pode (o painel fica). */
    bool frameAct(app::Session& S, int act, int64_t t) {
        const bool some = frames_.on(S);
        const int a = some ? frames_.first() : static_cast<int>(S.localFrame()), b = some ? frames_.last() : a, n = b - a + 1;
        if (a < 0) return true;
        switch (act) {
            case frames::PasteLeft: case frames::PasteRight:
                if (!S.hasFrames()) return false;
                S.pasteFrames(act == frames::PasteLeft ? a : b + 1);
                break;
            case frames::NewLeft: S.newFrame(a); break;
            case frames::NewRight: S.newFrame(b + 1); break;
            case frames::Copy: if (S.keepFrames(a, b)) say(n == 1 ? tr("Frame copiado") : tr("Frames copiados"), t); return true;
            case frames::Many: frames_.arm(S, static_cast<int>(S.document().startOf(S.document().layers[static_cast<size_t>(S.layer())])) + a); say(tr("Arrasta sobre os frames desta camada"), t); return true;
            case frames::Between: openBetween(S, t); break;
            case frames::Twice: S.copyFrames(a, b, b + 1); if (some) { frames_.choose(b + 1, n); return true; } break;
            case frames::Erase: if (S.removeFrames(a, b)) say(n == 1 ? tr("Frame apagado. Dois dedos desfazem") : tr("Frames apagados. Dois dedos desfazem"), t); break;
            default: break;
        }
        frames_.clear();
        return true;
    }
    /** Com um pedaço de som ou frames na mão junto à beira, a fita anda. */
    bool pull(app::Session& S, float dt) {
        const Layout L = arrange(S);
        bool rolled = false;
        if (frames_.carrying() && carried_) {  // e a lista das camadas também
            const float rim = dp(10), above = L.names.y + rim - ly_, below = ly_ - (L.names.y + L.names.h - rim), by = above > 0 ? -above : below > 0 ? below : 0.f;
            const float v = listAt(S, vpos_ + std::max(-1.5f, std::min(1.5f, by / rim)) * rowH() * 0.006f * dt);
            rolled = v != vpos_;
            vpos_ = v;
        }
        const float edge = dp(22), left = L.strip.x + edge - lx_, right = lx_ - (L.strip.x + L.strip.w - edge);
        const float push = left > 0 ? -left : right > 0 ? right : 0.f;
        const float to = std::max(0.f, std::min(scroll_ + std::max(-1.5f, std::min(1.5f, push / edge)) * dp(0.35f) * dt, maxScroll(L)));
        if (to == scroll_ && !rolled) return false;
        scroll_ = to;
        if (frames_.holding()) frames_.drag(S, framesView(S, arrange(S)), lx_, ly_); else rows_.drag(S, soundView(S, L), lx_, ly_);
        return true;
    }

    /** Desliza a fita o que for preciso para o fim da exposição ficar à vista. */
    void showEnd(app::Session& S) {
        const Layout L = arrange(S);
        const float end = (S.holdEnd() + 1) * cellW() + gripPad();
        if (end - scroll_ > L.strip.w) scroll_ = end - L.strip.w;
        if (end - scroll_ < cellW() + gripPad()) scroll_ = std::max(0.f, end - cellW() - gripPad());
        scroll_ = std::max(0.f, std::min(scroll_, maxScroll(L)));
    }

    /** A fita acompanha o frame atual e a lista a camada ativa, quando mudam. */
    void follow(app::Session& S) {
        heard_ = under(S, false);
        if (S.frame() != seenFrame_ || S.length() != seenLength_) {
            seenFrame_ = S.frame();
            seenLength_ = S.length();
            if (down_.b == Btn::Hold) { showEnd(S); return; }  // a arrastar a pega a fita segue o fim, não salta
            const Layout L = arrange(S);
            if (rows_.holding() || stay_) { stay_ = false; scroll_ = std::max(0.f, std::min(scroll_, maxScroll(L))); return; }  // a mexer no som, a fita não foge para o frame atual
            const float left = S.frame() * cellW(), right = left + cellW() + (S.frame() + 1 >= S.length() ? gripPad() : 0.f);
            if (S.playing()) scroll_ = left - L.strip.w * 0.3f;
            else if (left < scroll_) scroll_ = left;
            else if (right > scroll_ + L.strip.w) scroll_ = right - L.strip.w;
            scroll_ = std::max(0.f, std::min(scroll_, maxScroll(L)));
        }
        if (lifted_ < 0 && (S.layer() != seenLayer_ || S.layerCount() != seenLayers_)) {
            seenLayer_ = S.layer();
            seenLayers_ = S.layerCount();
            const float top = static_cast<float>(S.layerCount() - 1 - S.layer()) * rowH(), seen = static_cast<float>(rowsFor(S) - 1) * rowH();
            settling_ = false;
            vpos_ = listAt(S, std::max(top - seen, std::min(vpos_, top)));
        }
    }

    // ---------- biblioteca de pincéis ----------
    /** Partes do painel: separadores, pesquisa, categorias à esquerda, pincéis à direita. A escrever, só a pesquisa e os pincéis. */
    struct Shelf { Box tabs, search, cats, list; int cols = 1; float cellW = 0; };
    static constexpr float kRowDp = 52.f, kCatDp = 32.f;
    /** O que está em cada casa da lista: um pincel da biblioteca (-1 = o de base), um guardado, ou o botão de guardar. */
    struct Cell {
        enum Kind { Brush, Mine, Keep } kind;
        int index;
    };
    brushlist::Lists& lists(const app::Session& S) { return S.tool == app::Tool::Eraser ? rubberLists : penLists; }
    const brushlist::Lists& lists(const app::Session& S) const { return S.tool == app::Tool::Eraser ? rubberLists : penLists; }
    static int indexOf(const std::string& id) {
        const library::Brush* b = library::find(id.c_str());
        return b ? static_cast<int>(b - library::kBrushes) : -1;
    }
    /** As categorias só ajudam a folhear: com uma pesquisa, nas outras vistas e na borracha a lista ocupa tudo. */
    bool categorized(const app::Session& S) const { return tab_ == LibraryTab::All && find_.text.empty() && !keys_ && S.tool != app::Tool::Eraser; }

    Shelf shelf(const app::Session& S, const Box& M) const {
        Shelf s;
        const float in = dp(8), left = M.x + in, wide = M.w - 2 * in;
        s.tabs = Box{left, M.y + in, wide, keys_ ? 0.f : dp(28)};
        s.search = Box{left, s.tabs.y + s.tabs.h + (keys_ ? 0.f : dp(6)), wide, dp(30)};
        const float top = s.search.y + s.search.h + dp(6);
        const float bottom = M.y + M.h - in;
        const float side = categorized(S) ? dp(106) : 0.f;
        if (side > 0.f) s.cats = Box{left, top, side - dp(6), bottom - top};
        s.list = Box{left + side, top, wide - side, bottom - top};
        s.cols = std::max(1, static_cast<int>(s.list.w / dp(108)));
        s.cellW = std::floor(std::min(s.list.w / static_cast<float>(s.cols), dp(113)));  // a mesma casa em todas as vistas: as amostras servem
        return s;
    }
    static const char* titleOf(const app::Session& S, int index) { return index >= 0 ? tr(library::kBrushes[index].name) : S.tool == app::Tool::Eraser ? tr("Borracha") : tr("Caneta"); }
    bool found(const app::Session& S, int index) const {
        const int cat = index >= 0 ? static_cast<int>(library::kBrushes[index].category) : S.tool == app::Tool::Eraser ? static_cast<int>(library::ERASER) : static_cast<int>(library::INK);
        return brushlist::matches(titleOf(S, index), tr(library::kCategoryNames[cat]), find_.text);
    }
    std::vector<Cell> listed(const app::Session& S) const {
        const bool er = S.tool == app::Tool::Eraser;
        std::vector<Cell> v;
        if (tab_ == LibraryTab::Recent) {
            for (const std::string& id : lists(S).recent) if (found(S, indexOf(id))) v.push_back({Cell::Brush, indexOf(id)});
        } else if (tab_ == LibraryTab::Mine) {
            if (find_.text.empty()) v.push_back({Cell::Keep, 0});
            const std::vector<brushlist::Mine>& mine = lists(S).mine;
            for (size_t i = 0; i < mine.size(); ++i) if (found(S, indexOf(mine[i].id))) v.push_back({Cell::Mine, static_cast<int>(i)});
        } else {
            const bool one = categorized(S);  // só a categoria escolhida
            if ((!one || category_ == library::INK) && found(S, -1)) v.push_back({Cell::Brush, -1});
            for (int i = 0; i < library::kCount; ++i) {
                const int cat = library::kBrushes[i].category;
                if ((cat == library::ERASER) == er && (!one || cat == category_) && found(S, i)) v.push_back({Cell::Brush, i});
            }
        }
        return v;
    }
    static Box inside(const Box& b, const Box& c) {
        const float y0 = std::max(b.y, c.y), y1 = std::min(b.y + b.h, c.y + c.h);
        return Box{b.x, y0, b.w, std::max(0.f, y1 - y0)};
    }
    Box tabBox(const Shelf& s, int i) const {
        static constexpr float at[4] = {0.f, 0.27f, 0.58f, 1.f};
        return Box{s.tabs.x + at[i] * s.tabs.w, s.tabs.y, (at[i + 1] - at[i]) * s.tabs.w, s.tabs.h};
    }
    Box clearBox(const Shelf& s) const { return Box{s.search.x + s.search.w - dp(32), s.search.y, dp(32), s.search.h}; }
    Box catBox(const Shelf& s, int i) const { return Box{s.cats.x, s.cats.y + static_cast<float>(i) * dp(kCatDp) - catScroll_, s.cats.w, dp(kCatDp)}; }
    Box brushBox(const Shelf& s, int i) const {
        return Box{s.list.x + static_cast<float>(i % s.cols) * s.cellW + dp(2), s.list.y + static_cast<float>(i / s.cols) * dp(kRowDp) - listScroll_ + dp(2), s.cellW - dp(4), dp(kRowDp - 4)};
    }
    Box forgetBox(const Box& cell) const { return Box{cell.x + cell.w - dp(24), cell.y, dp(24), dp(24)}; }

    Box nameField(const Box& M) const { return Box{M.x + dp(8), M.y + dp(8), M.w - dp(8 + 6 + 56 + 8), dp(34)}; }
    Box nameDone(const Box& M) const { return Box{M.x + M.w - dp(8 + 56), M.y + dp(8), dp(56), dp(34)}; }

    // ---------- imagens do telemóvel ----------

    Box stopImportBox(const Box& M) const { return Box{M.x + M.w - dp(14 + 76), M.y + dp(58), dp(76), dp(30)}; }
    Box zipFiles(const Box& M) const { return album_.filesBox(M); }
    Box filmButton(const Box& M, int i) const {
        const float w = (M.w - dp(24)) * 0.5f;
        return Box{M.x + dp(8) + static_cast<float>(i) * (w + dp(8)), M.y + M.h - dp(38), w, dp(30)};
    }

    template <class Add> void photoZones(const Box& M, Add& add) const {
        if (loader_.active()) { add(stopImportBox(M), Btn::PhotoStop); return; }  // está a importar: só se pode parar
        constexpr Btn as[] = {Btn::Blank, Btn::PhotoAsk, Btn::PhotoDone, Btn::Photo};
        album_.zones(photos, M, [&](const Box& b, album::Part p, int i) { add(b, as[static_cast<int>(p)], -1, i); });
    }
    /** Escolher o que se importa, ou ([ref]) a imagem de referência. */
    void openPhotos(app::Session& S, int64_t t, bool ref) {
        popup_ = Popup::None;
        if (!photos) { say(tr("Só no telemóvel"), t); return; }
        if (!ref) S.unpick();
        forRef_ = ref;
        layerName_.clear();
        if (album_.open(photos, ref, photo()) == album::Step::Show) popup_ = Popup::Photos;
    }
    // ---------- modo Studio ----------
    bool quit_ = false;
public:
    /** Um vídeo do setor de edição: vive no Studio, e sair do Studio é sair dele. */
    static bool cutting(const app::Session& S) { const auto& m = S.document().meta; const auto it = m.find("sector"); return it != m.end() && (it->second == "video" || it->second == "photo"); }
    /** Uma fotografia do setor delas. */
    static bool photoOf(const app::Session& S) { const auto& m = S.document().meta; const auto it = m.find("sector"); return it != m.end() && it->second == "photo"; }
    /** Vai-se trocar entre o Desenho e o Studio: quem anima a passagem fotografa o ecrã como está. */
    std::function<void()> parting;
    bool takeQuit() { return std::exchange(quit_, false); }
    /** Um vídeo novo: entra tudo o que se escolheu na galeria, e a agulha volta ao princípio. */
    void gather(app::Session& S, std::vector<media::Entry> films, std::vector<media::Loader::Want> images) {
        fresh_ = true;
        haul(S, std::move(films), std::move(images));
    }
    /** [editing]: com as ferramentas do editor de vídeo, mesmo num projeto de desenho (as folhas de treino). */
    void openStudio(app::Session& S, int64_t t, bool editing = false, bool photo = false) {
        if (parting && !suite_.on()) parting();
        if (S.playing()) S.play(false, t);
        S.unpick();
        popup_ = Popup::None;
        frames_.clear();
        suite_.layout(static_cast<float>(w_), static_cast<float>(h_), insetTop_, insetBottom_);
        suite_.enter(S, cutting(S) || editing || photo, photo || photoOf(S));
    }
private:
    /** Volta ao Desenho, na animação que está aberta. */
    void closeStudio(app::Session& S) {
        if (!suite_.on()) return;
        if (parting) parting();
        suite_.leave(S);
        seenFrame_ = seenLength_ = seenLayer_ = seenLayers_ = -1;
        fit(S);
    }
    /** O que o ecrã do Studio pediu. */
    void serveStudio(app::Session& S, int64_t t) {
        switch (suite_.take()) {
            case suite::Ask::Leave: if (cutting(S)) quit_ = true; else closeStudio(S); break;
            case suite::Ask::Draw: {
                const film::Piece* const p = suite_.reel().picked();
                const pdoc::Animation* const a = p ? S.document().animation(p->source) : nullptr;
                if (!a) break;
                if (parting) parting();
                const int64_t n = a->number, frame = film::frameOf(*p, *a, S.fps(), std::max(p->start, std::min(p->end() - 1, suite_.reel().needle())));
                suite_.leave(S);
                S.openAnimation(n);
                S.setFrame(static_cast<int>(frame));
                scroll_ = 0;
                vpos_ = vgoal_ = vspeed_ = 0;
                seenFrame_ = seenLength_ = seenLayer_ = seenLayers_ = -1;
                fit(S);
                break;
            }
            case suite::Ask::Picture: openPhotos(S, t, false); break;
            case suite::Ask::Depth: locked(pro::Camera); break;
            case suite::Ask::World: if (locked(pro::Solid)) break; forWorld_ = true; own_ = scenes && scene ? scenes() : decltype(own_){}; ownFrom_ = 0; popup_ = Popup::Zip; break;
            case suite::Ask::Sound: openSongs(S, t); break;
            case suite::Ask::Voice: if (!locked(pro::Voice)) openVoice(S, t); break;
            case suite::Ask::Export: askExport(S); break;
            default: break;
        }
    }

    /** Já se escolheu. */
    void taken(app::Session& S, int64_t t) {
        popup_ = Popup::None;
        if (suite_.on()) {
            haul(S, album_.films, album_.chosen);
            return;
        }
        if (forRef_) {
            ref_.load([from = photos, id = album_.chosen[0].id](std::vector<uint8_t>* f) { return from->read(id, f); }, reference::beside(S.project()->path()));
        } else if (album_.filmed) {
            seek_ = [from = photos, e = album_.film] { return from->video(e); };
            reading(S);
        } else if (!S.project()->doc.layers[static_cast<size_t>(S.layer())].visible) {
            say(tr("Escolhe uma camada que se veja"), t);
        } else {
            S.beginImages();
            loader_.start([from = photos](int64_t id, media::Loaded* out) { return from->read(id, &out->file) && out->open(); }, album_.chosen);
            popup_ = Popup::Photos;
        }
    }
    /** As imagens e os vídeos escolhidos vão entrando no filme. */
    void haul(app::Session& S, std::vector<media::Entry> films, std::vector<media::Loader::Want> images) {
        films_ = std::move(films);
        suite_.expect();
        if (images.empty()) { nextFilm(S); return; }
        S.beginImages();
        loader_.start([from = photos](int64_t id, media::Loaded* out) { return from->read(id, &out->file) && out->open(); }, std::move(images));
        popup_ = Popup::Photos;
    }
    /** O próximo vídeo escolhido vem para o Studio: copia-se inteiro para o lado do projeto e tira-se-lhe o som. */
    void nextFilm(app::Session& S) {
        if (films_.empty() || !photos) { if (std::exchange(fresh_, false)) suite_.begun(); return; }
        const media::Entry e = films_.front();
        films_.erase(films_.begin());
        came_ = std::make_shared<clip::Came>();
        came_->file = S.freshId();
        came_->name = e.name.substr(0, e.name.rfind('.'));
        auto h = std::make_shared<sound::Heard>();
        h->name = came_->name;
        const int64_t left = room ? room() : -1, spare = int64_t{100} << 20;
        listener_.start(h, S.sound().folder(), [from = photos, e, v = came_, raw = h.get(), left = left < 0 ? left : std::max<int64_t>(0, left - spare), path = clip::folderOf(S.project()->path()) + clip::nameOf(came_->file)](std::vector<uint8_t>* f) {
            if (!from->fetch(e, path, left, &v->part, raw->quit)) return false;
            const std::shared_ptr<clip::Source> s = clip::opener() ? clip::opener()(path) : nullptr;
            if (!s || s->frames().empty()) { std::remove(path.c_str()); return false; }
            const std::vector<int64_t>& t = s->frames();
            v->fps = std::max(1, intake::fpsFor(t));
            v->us = t.back() - t.front() + 1000000 / v->fps;
            v->w = s->size().first; v->h = s->size().second;
            v->ok = true;
            const bool heard = s->lift(f, &raw->late);
            if (const int64_t had = clip::twin(clip::folderOf(path), v->file); had >= 0) { std::remove(path.c_str()); v->file = had; }  // o mesmo vídeo outra vez não ocupa a dobrar
            return heard;
        });
        popup_ = Popup::Hearing;
    }
    bool tickPhotos(app::Session& S, int64_t t) {
        bool redraw = false;
        if (!loader_.active()) {
            const album::Step s = album_.tick(photos, popup_ == Popup::Photos);
            if (s == album::Step::Close) popup_ = Popup::None;
            if (s == album::Step::Show) popup_ = Popup::Photos;
            if (s == album::Step::Chosen) taken(S, t);
            redraw = s != album::Step::None;
        }
        media::Loaded one;
        for (int n = 0; n < 4 && loader_.active() && loader_.take(&one); ++n) {
            redraw = true;
            if (!one.ok) {  // a anterior fica no lugar dela, para o resto não se adiantar
                ++unread_;
                if (!layerName_.empty()) S.extendImage(one.hold);
            } else if (!S.addImage(one.file, one.w, one.h, one.hold, &one.img)) {
                cancelImport(S);
                announce(tr("Não há espaço no telemóvel para importar isto"), t, 5000);
                return true;
            }
        }
        if (loader_.finished() && !listener_.working()) {
            sound::Heard* const heard = listener_.good() ? listener_.heard() : nullptr;
            const bool mute = listener_.active() && muted(), none = listener_.active() && !heard && !mute;
            const int before = tracks::Rows::shown(S, false);
            const size_t got = S.images();
            loader_.stop();
            if (suite_.on()) {
                const std::vector<int64_t> made = S.endPictures();
                suite_.pictures(S, made);
                if (made.empty()) say(tr("Não se conseguiu abrir a imagem"), t);
                cancelImport(S);
                nextFilm(S);
                return true;
            }
            const bool ok = got > 0 && (layerName_.empty() ? S.endImages() : S.endFilm(layerName_, heard));
            if (!ok && got > 0 && layerName_.empty() && !S.drawable()) announce(S.refusal(), t, kToastMs);
            else if (!ok) say(tr("Não se conseguiu importar"), t);
            else if (unread_ > 0) say(unread_ == 1 ? tr("Não se conseguiu abrir uma das imagens") : tr("Não se conseguiram abrir algumas imagens"), t);
            else if (mute) announce(tr("O vídeo entrou, mas não se conseguiu ler o som dele"), t, 4000);
            else if (none) say(tr("Este vídeo não tem som"), t);
            else if (heard && !S.tracks().empty() && !S.tracks().back().clips.empty()) {  // a faixa do som fica à vista e escolhida
                rows_.chosen = S.tracks().back().clips.back().id;
                rows_.reveal(S, expanded_);
            }
            cancelImport(S);  // já nada está a meio: só arruma
            if (tracks::Rows::shown(S, false) != before) fit(S);
            redraw = true;
        }
        return redraw;
    }
    /** Deixa de importar: o projeto fica como estava. */
    void cancelImport(app::Session& S) {
        loader_.stop();
        listener_.drop();
        S.cancelImages();
        unread_ = 0;
        album_.clear();
        layerName_.clear();
        popup_ = Popup::None;
    }
    // exportar: em cima o quê, por baixo como, e o botão
    static constexpr int kOuts = 4;
    /** O que se pode exportar: uma fotografia não é um vídeo. */
    int outs() const { return photo() ? 3 : kOuts; }
    Out outAt(int i) const { return !photo() ? static_cast<Out>(i + 1) : i == 0 ? Out::Jpg : i == 1 ? Out::Png : Out::Project; }
    bool photo() const { return suite_.on() && suite_.photo(); }
    /** Os tamanhos: como está, e os mais pequenos do que isso. */
    std::vector<int> photoSides() const { std::vector<int> v{0}; for (const int s : {2048, 1080}) if (s < std::max(photoW_, photoH_)) v.push_back(s); return v; }
    int photoSide_ = 0, photoW_ = 1, photoH_ = 1;
    Box backingBox(const Box& M, int i) const { const float w = (M.w - dp(16)) * 0.5f; return Box{M.x + dp(8) + static_cast<float>(i) * w, M.y + dp(118), w, dp(30)}; }
    Box kindBox(const Box& M, int i) const { const float w = (M.w - dp(16)) / static_cast<float>(outs()); return Box{M.x + dp(8) + static_cast<float>(i) * w, M.y + dp(50), w, dp(30)}; }
    Box sideBox(const Box& M, int i) const { return Box{M.x + dp(8) + static_cast<float>(i) * sideWide(M), M.y + dp(84), sideWide(M), dp(30)}; }
    float sideWide(const Box& M) const { return justVideo() ? (M.w - dp(16)) / static_cast<float>(sides()) : dp(44); }
    /** É o editor de vídeo. */
    bool justVideo() const { return suite_.on() && suite_.edits(); }
    static constexpr int kOutRates[] = {24, 25, 30, 60}, kOutRateCount = 4;
    /** Na linha de baixo, só no Studio: o nome e as imagens por segundo. */
    Box outRateBox(const Box& M, int i) const { const float x = M.x + dp(8 + 3 * 44 + 6), w = (M.x + M.w - dp(8) - x) / kOutRateCount; return Box{x + static_cast<float>(i) * w, M.y + dp(118), w, dp(30)}; }
    int outRate(const app::Session& S) const { return !suite_.on() ? S.fps() : exportRate > 0 ? exportRate : film::rate(suite_.reel().film(), S.fps()); }
    Box clearBox(const Box& M) const { return Box{M.x + M.w - dp(8 + 90), M.y + dp(84), dp(90), dp(30)}; }
    Box guidesBox(const Box& M) const { const float x = M.x + dp(8 + 3 * 44 + 6); return Box{x, M.y + dp(84), (exportKind == Out::Film ? M.x + M.w - dp(8) : clearBox(M).x - dp(6)) - x, dp(30)}; }
    Box askBox(const Box& M, int i) const { const Box b = guidesBox(M); return Box{b.x + static_cast<float>(i) * b.w * 0.5f, b.y, b.w * 0.5f, b.h}; }  // num vídeo pergunta-se
    Box goBox(const Box& M) const { return Box{M.x + dp(8), M.y + M.h - dp(38), M.w - dp(16), dp(30)}; }
    Box stopBox(const Box& M) const { return stopImportBox(M); }
    /** A marca do Pro no canto de [b]. */
    void mark(Painter& g, const Box& b) const { proMark(g, font_, b.x + b.w, b.y, density); }
    void drawExport(Painter& g, const app::Session& S, const Box& M) {
        const auto middle = [&](const std::string& text, const Box& b, float size, uint32_t color) {
            g.text(font_, text, b.x + (b.w - font_.width(text, size)) * 0.5f, b.y + b.h * 0.5f + size * 0.36f, size, color);
        };
        const auto button = [&](const char* text, const Box& b, bool strong) {
            g.rrect(b, dp(theme::kKey), strong ? theme::kBlue : theme::kTint);
            middle(text, b, dp(13), strong ? theme::kWhite : theme::kInk);
        };
        if (popup_ == Popup::Exporting) {
            const Box bar{M.x + dp(14), M.y + dp(38), M.w - dp(28), dp(6)};
            const bool counted = outTotal_ > 0 && outDone_ < outTotal_;
            g.text(font_, counted ? lang::with(tr("A exportar % de %"), {std::to_string(outDone_), std::to_string(outTotal_)}) : tr("A guardar…"), bar.x, M.y + dp(26), dp(theme::kText), theme::kInk);
            g.rrect(bar, dp(3), theme::kDark);
            if (outTotal_ > 0) g.rrect(Box{bar.x, bar.y, std::max(dp(6), bar.w * static_cast<float>(std::min(outDone_, outTotal_)) / static_cast<float>(outTotal_)), bar.h}, dp(3), theme::kBlue);
            button(tr("Parar"), stopBox(M), false);
            return;
        }
        g.text(font_, tr("Exportar"), M.x + dp(14), M.y + dp(24), dp(theme::kTitle), theme::kInk);
        const bool studio = suite_.on();
        const int rate = outRate(S), many = studio ? static_cast<int>(sound::frameAt(suite_.reel().length() - 1, rate)) + 1 : S.length();
        const int tenths = static_cast<int>(std::lround(many * 10.0 / std::max(1, rate)));
        const out::Frame size = out::photoFor(photoW_, photoH_, photo() ? photoOut() : 0);
        const std::string time = photo() ? std::to_string(size.w) + " × " + std::to_string(size.h) : tenths < 600 ? std::to_string(tenths / 10) + "," + std::to_string(tenths % 10) + " s" : std::to_string(tenths / 600) + " min " + std::to_string(tenths % 600 / 10) + " s";
        if (photo()) g.text(font_, tr("Fotografia"), M.x + dp(14), M.y + dp(43), dp(theme::kNote), theme::kAccent);
        else g.text(font_, lang::with(many == 1 ? tr("% frame a % por segundo") : tr("% frames a % por segundo"), {std::to_string(many), std::to_string(rate)}), M.x + dp(14), M.y + dp(43), dp(theme::kNote), theme::kAccent);
        g.text(font_, time, M.x + M.w - dp(14) - font_.width(time, dp(theme::kNote)), M.y + dp(43), dp(theme::kNote), theme::kAccent);
        const auto part = [&](const std::string& text, const Box& b, float size, bool on) {
            if (on) g.rrect(b.inset(dp(2)), dp(theme::kKey - 1.5f), theme::kAccent);
            middle(text, b, dp(size), on ? theme::kDark : theme::kInk);
        };
        const auto under = [&](const Box& a, const Box& z) { g.rrect(Box{a.x, a.y, z.x + z.w - a.x, a.h}, dp(theme::kKey), theme::kTint); };
        static constexpr const char* kKinds[kOuts] = {"Vídeo", "GIF", "PNG", "Projeto"};
        static constexpr const char* kStills[3] = {"JPG", "PNG", "Projeto"};
        under(kindBox(M, 0), kindBox(M, outs() - 1));
        for (int i = 0; i < outs(); ++i) part(tr(photo() ? kStills[i] : kKinds[i]), kindBox(M, i), 13, exportKind == outAt(i));
        if (exportKind != Out::Project) {
            under(sideBox(M, 0), sideBox(M, sides() - 1));
            if (photo()) {
                for (int i = 0; i < sides(); ++i) part(i ? std::to_string(photoSides()[static_cast<size_t>(i)]) : tr("Tamanho original"), sideBox(M, i), 12, std::min(photoSide_, sides() - 1) == i);
                if (exportKind == Out::Png) { under(backingBox(M, 0), backingBox(M, 1)); for (int i = 0; i < 2; ++i) part(i ? tr("Transparente") : tr("Com fundo"), backingBox(M, i), 12, exportClear == (i == 1)); }
                button(tr("Exportar"), goBox(M), true);
                return;
            }
            for (int i = 0; i < sides(); ++i) part(std::to_string(sideOf(i)) + "p", sideBox(M, i), 11, exportHeight() == sideOf(i));
            if (studio) {
                const Box r = outRateBox(M, 0);
                g.text(font_, tr("Imagens por segundo"), M.x + dp(14), r.y + r.h * 0.5f + dp(theme::kNote) * 0.36f, dp(theme::kNote), theme::kInk);
                under(r, outRateBox(M, kOutRateCount - 1));
                for (int i = 0; i < kOutRateCount; ++i) part(std::to_string(kOutRates[i]), outRateBox(M, i), 12, rate == kOutRates[i]);
            }
            mark(g, kindBox(M, 1));
            if (justVideo()) { button(tr("Exportar"), goBox(M), true); return; }
            const Box b = guidesBox(M), c = clearBox(M);
            under(b, b);
            if (exportKind == Out::Film) for (int i = 0; i < 2; ++i) part(i ? tr("Com guias") : tr("Sem guias"), askBox(M, i), 12, exportGuides == (i == 1));
            else { part(tr("Guias"), b, 12, exportGuides); under(c, c); part(tr("Transparente"), c, 12, exportClear); mark(g, c); }
        }
        button(tr("Exportar"), goBox(M), true);
    }
    void drawFilm(Painter& g, const Box& M) {
        const auto middle = [&](std::string text, const Box& b, float size, uint32_t color) {
            if (font_.width(text, size) > b.w - dp(12)) {  // um nome comprido corta-se
                while (!text.empty() && font_.width(text + "…", size) > b.w - dp(12)) {
                    do text.pop_back(); while (!text.empty() && (static_cast<unsigned char>(text.back()) & 0xC0) == 0x80);
                    if (!text.empty() && static_cast<unsigned char>(text.back()) >= 0xC0) text.pop_back();
                }
                text += "…";
            }
            g.text(font_, text, b.x + (b.w - font_.width(text, size)) * 0.5f, b.y + b.h * 0.5f + size * 0.36f, size, color);
        };
        const auto left = [&](const std::string& text, float y, float size, uint32_t color) { g.text(font_, ellipsize(text, size, M.w - dp(28)), M.x + dp(14), M.y + dp(y), size, color); };
        if (!film_) { middle(tr("A ler…"), M, dp(14), theme::kInk); return; }
        if (!film_->project.empty()) {
            left(film_->name, 28, dp(theme::kTitle), theme::kInk);
            left(tr("Projeto do Animation Studio"), 48, dp(theme::kNote), theme::kAccent);
            g.rrect(zipFiles(M), dp(theme::kKey), theme::kBlue);
            middle(tr("Abrir"), zipFiles(M), dp(13), theme::kWhite);
            return;
        }
        const size_t frames = film_->video() ? intake::framesOf(film_->times, film_->fps()).size() : film_->count;
        left(film_->name, 24, dp(theme::kTitle), theme::kInk);
        const std::string format = intake::formatName(film_->w, film_->h);
        left(std::to_string(film_->w) + " × " + std::to_string(film_->h) + (format == "Livre" ? "" : ", " + std::string(tr(format.c_str()))), 43, dp(theme::kNote), theme::kAccent);
        left(lang::with(film_->video() ? tr("% frames a % por segundo") : frames == 1 ? tr("% imagem") : tr("% imagens, uma por frame"), {std::to_string(frames), std::to_string(film_->fps())}), 59, dp(theme::kNote), theme::kAccent);
        for (int i = 0; i < 2; ++i) {
            const Box b = filmButton(M, i);
            g.rrect(b, dp(theme::kKey), i ? theme::kBlue : theme::kTint);
            middle(i ? tr("Projeto novo") : tr("Camada nova"), b, dp(13), i ? theme::kWhite : theme::kInk);
        }
    }
    void drawPhotos(Painter& g, const Box& M) {
        auto middle = [&](const std::string& text, const Box& b, float size, uint32_t color) {
            g.text(font_, text, b.x + (b.w - font_.width(text, size)) * 0.5f, b.y + b.h * 0.5f + size * 0.36f, size, color);
        };
        if (loader_.active()) {
            const Box bar{M.x + dp(14), M.y + dp(38), M.w - dp(28), dp(6)};
            g.text(font_, lang::with(tr("A importar % de %"), {std::to_string(std::min(loader_.taken() + 1, loader_.total())), std::to_string(loader_.total())}), bar.x, M.y + dp(26), dp(theme::kText), theme::kInk);
            g.rrect(bar, dp(3), theme::kDark);
            g.rrect(Box{bar.x, bar.y, std::max(dp(6), bar.w * static_cast<float>(loader_.taken()) / static_cast<float>(loader_.total())), bar.h}, dp(3), theme::kBlue);
            g.rrect(stopImportBox(M), dp(theme::kKey), theme::kTint);
            middle(tr("Parar"), stopImportBox(M), dp(14), theme::kInk);
            return;
        }
        album_.draw(photos, g, M);
    }

    template <class Add> void libraryZones(const app::Session& S, const Box& M, Add& add) const {
        const Shelf s = shelf(S, M);
        if (!keys_) for (int i = 0; i < 3; ++i) add(tabBox(s, i), Btn::LibraryTab, -1, i);
        add(s.search, Btn::Search);
        if (!find_.text.empty()) add(clearBox(s), Btn::SearchClear);
        if (s.cats.w > 0) for (int i = 0; i < library::ERASER; ++i) { const Box b = inside(catBox(s, i), s.cats); if (b.h > 0) add(b, Btn::Category, -1, i); }
        const std::vector<Cell> v = listed(S);
        for (size_t i = 0; i < v.size(); ++i) {
            const Box whole = brushBox(s, static_cast<int>(i)), b = inside(whole, s.list);
            if (b.h <= 0) continue;
            if (v[i].kind == Cell::Brush) add(b, Btn::BrushItem, -1, v[i].index + 1);
            else if (v[i].kind == Cell::Keep) add(b, Btn::KeepBrush);
            else {
                add(b, Btn::MyBrush, -1, v[i].index);
                const Box x = inside(forgetBox(whole), s.list);
                if (x.h > 0) add(x, Btn::ForgetBrush, -1, v[i].index);
            }
        }
    }
    void scrollLibrary(const app::Session& S, bool cats, float dy) {
        const Shelf s = shelf(S, popupBox(S, arrange(S)));
        const int rows = (static_cast<int>(listed(S).size()) + s.cols - 1) / s.cols;
        float& at = cats ? catScroll_ : listScroll_;
        const float full = cats ? static_cast<float>(library::ERASER) * dp(kCatDp) : static_cast<float>(rows) * dp(kRowDp);
        at = std::max(0.f, std::min(at + dy, std::max(0.f, full - s.list.h)));
    }
    /** Abre na categoria do pincel atual, com ele à vista. */
    void openLibrary(const app::Session& S) {
        popup_ = Popup::Library;
        tab_ = LibraryTab::All;
        find_.clear();
        keys_ = false;
        const bool er = S.tool == app::Tool::Eraser;
        const int now = indexOf(er ? S.eraserBrush : S.brush);
        if (!er) category_ = now >= 0 && library::kBrushes[now].category != library::ERASER ? library::kBrushes[now].category : library::INK;
        catScroll_ = listScroll_ = 0.f;
        const Shelf s = shelf(S, popupBox(S, arrange(S)));
        scrollLibrary(S, true, static_cast<float>(category_) * dp(kCatDp) - s.cats.h * 0.4f);
        const std::vector<Cell> v = listed(S);
        for (size_t i = 0; i < v.size(); ++i)
            if (now >= 0 && v[i].index == now) scrollLibrary(S, false, static_cast<float>(static_cast<int>(i) / s.cols) * dp(kRowDp) - s.list.h * 0.4f);
    }
    static const char* brushName(const app::Session& S) {
        const bool er = S.tool == app::Tool::Eraser;
        const library::Brush* b = library::find((er ? S.eraserBrush : S.brush).c_str());
        return b ? tr(b->name) : er ? tr("Borracha") : tr("Caneta");
    }
    /** Escolhe um pincel; cada um lembra-se da última espessura com que foi usado. */
    void choose(app::Session& S, int index) {
        const bool er = S.tool == app::Tool::Eraser;
        std::string& id = er ? S.eraserBrush : S.brush;
        float& width = er ? S.eraserWidth : S.width;
        const std::string old = (er ? "-" : "+") + id;
        sizes_[old] = width;
        id = index < 0 ? std::string() : library::kBrushes[index].preset.id;
        const auto known = sizes_.find((er ? "-" : "+") + id);
        const catalog::Preset* p = index < 0 ? nullptr : &library::kBrushes[index].preset;
        width = known != sizes_.end() ? known->second : p ? std::min(kMaxSize, p->size) : er ? 24.f : 6.f;
        (er ? S.eraserTaper : S.taper) = p ? p->taper : 0.6f;
        (er ? S.eraserHardness : S.hardness) = p ? p->hardness : 1.f;
        (er ? S.eraserTune : S.penTune) = lists(S).tuneOf(id);
        example_.stale = true;
        (er ? S.eraserOpacity : S.opacity) = p ? p->opacity : 1.f;
    }
    /** Amostra do pincel feita pelo próprio motor, com w x h píxeis. nullptr se fica para a próxima imagem. */
    raster::Mask* sample(int index, int w, int h) {
        if (sampleW_ != w || sampleH_ != h) { samples_.clear(); sampleW_ = w; sampleH_ = h; }
        const auto it = samples_.find(index);
        if (it != samples_.end()) return &it->second;
        if (budget_ <= 0.f) { pending_ = true; return nullptr; }
        const auto t0 = std::chrono::steady_clock::now();
        const catalog::Preset* p = index < 0 ? nullptr : &library::kBrushes[index].preset;
        brushspec::StrokeInfo info;
        info.brush = p ? p->id : brushspec::kPen;
        info.width = p ? p->size : 6.f;
        info.taper = p ? p->taper : 0.6f;
        info.hardness = p ? p->hardness : 1.f;
        const bool shape = p && (p->tip.mode == tip::SHAPES || p->tip.path != tip::LINE);
        const float H = static_cast<float>(h), W = static_cast<float>(w), wide = std::min(info.width * density * 0.6f, H * (shape ? 0.62f : 0.42f));
        Xform X;
        X.scale = wide / info.width;
        std::vector<stroke::Pt> pts;
        const float pad = std::min(W * 0.2f, wide * 0.5f + dp(4));
        for (int i = 0; i <= 48; ++i) {
            const float u = static_cast<float>(i) / 48.f;
            pts.push_back({(pad + (W - 2 * pad) * u) / X.scale, (H * 0.5f - std::sin(u * 6.2831853f) * std::max(0.f, H * 0.42f - wide * 0.5f)) / X.scale, 1.f, static_cast<float>(i) * 9.f});
        }
        stroke::Spec spec;
        raster::Mask m;
        if (brushspec::make(info, pts, true, false, &spec)) m = stroke::prepare(spec, pts, w, h, &X);
        budget_ -= std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
        return &samples_.emplace(index, std::move(m)).first->second;
    }
    void drawLibrary(Painter& g, const app::Session& S, const Box& M) {
        const Shelf s = shelf(S, M);
        const bool er = S.tool == app::Tool::Eraser;
        pending_ = false;
        budget_ = 5.f;  // milissegundos por imagem
        auto middle = [&](const std::string& text, const Box& b, float size, uint32_t color) {
            g.text(font_, text, b.x + (b.w - font_.width(text, size)) * 0.5f, b.y + b.h * 0.5f + size * 0.36f, size, color);
        };
        // separadores
        static constexpr const char* kTabs[3] = {"Todos", "Recentes", "Personalizados"};
        if (!keys_) g.rrect(s.tabs, dp(theme::kKey), theme::kTint);
        for (int i = 0; i < 3 && !keys_; ++i) {
            const Box b = tabBox(s, i);
            const bool on = static_cast<int>(tab_) == i;
            if (on) g.rrect(b.inset(dp(2)), dp(theme::kKey - 1.5f), theme::kAccent);
            middle(tr(kTabs[i]), b, dp(theme::kText), on ? theme::kDark : theme::kInk);
        }
        // pesquisa
        g.rrect(s.search, dp(theme::kKey), theme::kDark);
        if (keys_) g.border(s.search, dp(theme::kKey), dp(1), theme::kAccent);
        g.icon(path::kSearch, Box{s.search.x + dp(4), s.search.y, dp(26), s.search.h}, dp(17), theme::kInk);
        find_.drawText(g, font_, s.search, s.search.x + dp(34), dp(13), density, tr("Pesquisar pincéis"), keys_);
        if (!find_.text.empty()) g.icon(path::kClose, clearBox(s), dp(16), theme::kInk);

        if (s.cats.w > 0) {
            g.clip(s.cats);
            for (int i = 0; i < library::ERASER; ++i) {
                const Box b = catBox(s, i);
                if (inside(b, s.cats).h <= 0) continue;
                if (i == category_) g.rrect(Box{b.x, b.y + dp(1), b.w, b.h - dp(2)}, dp(theme::kKey), theme::kAccent);
                g.text(font_, tr(library::kCategoryNames[i]), b.x + dp(8), b.y + b.h * 0.5f + dp(12) * 0.36f, dp(12), i == category_ ? theme::kDark : theme::kInk);
            }
        }
        g.clip(s.list);
        const std::string& id = er ? S.eraserBrush : S.brush;
        const float width = er ? S.eraserWidth : S.width, strength = er ? S.eraserOpacity : S.opacity;
        const std::vector<Cell> v = listed(S);
        for (size_t i = 0; i < v.size(); ++i) {
            const Box b = brushBox(s, static_cast<int>(i));
            if (inside(b, s.list).h <= 0) continue;
            if (v[i].kind == Cell::Keep) {
                g.rrect(b, dp(theme::kKey), theme::kDark);
                g.icon(path::kAdd, Box{b.x, b.y + dp(3), b.w, dp(24)}, dp(18), theme::kInk);
                middle(tr("Guardar o atual"), Box{b.x, b.y + dp(26), b.w, dp(16)}, dp(11), theme::kStrong);
                continue;
            }
            const brushlist::Mine* mine = v[i].kind == Cell::Mine ? &lists(S).mine[static_cast<size_t>(v[i].index)] : nullptr;
            const int index = mine ? indexOf(mine->id) : v[i].index;
            const bool on = (index < 0 ? id.empty() : id == library::kBrushes[index].preset.id) && (!mine || (mine->width == width && mine->opacity == strength));
            g.rrect(b, dp(theme::kKey), on ? theme::kTintOn : theme::kTint);
            if (on) g.border(b, dp(theme::kKey), dp(2), theme::kAccent);
            const int w = static_cast<int>(b.w - dp(8)), h = static_cast<int>(b.h - dp(20));
            if (raster::Mask* m = sample(index, w, h)) {
                drawSample(g, *m, index, static_cast<int>(b.x + dp(4)), static_cast<int>(b.y + dp(18)));
            }
            g.text(font_, ellipsize(titleOf(S, index), dp(11), b.w - dp(mine ? 34 : 14)), b.x + dp(8), b.y + dp(14), dp(11), theme::kStrong);
            if (mine) {
                char note[32];
                std::snprintf(note, sizeof note, "%.4g, %d%%", static_cast<double>(mine->width), static_cast<int>(std::lround(mine->opacity * 100.f)));
                const float size = dp(9.5f), wide = font_.width(note, size) + dp(8);
                g.rrect(Box{b.x + b.w - wide - dp(4), b.y + b.h - dp(16), wide, dp(13)}, dp(5), 0xC01B1E24u);
                g.text(font_, note, b.x + b.w - wide, b.y + b.h - dp(6.3f), size, theme::kWhite);
                g.icon(path::kClose, forgetBox(b), dp(12), theme::kInk);
            }
        }
        if (v.empty() || (v.size() == 1 && v[0].kind == Cell::Keep)) {
            const char* why = !find_.text.empty() ? tr("Nenhum pincel encontrado") : tab_ == LibraryTab::Recent ? tr("Os pincéis que escolher aparecem aqui") : tr("Guarda o pincel com o seu tamanho e opacidade");
            const float top = v.empty() ? 0.f : dp(kRowDp);
            middle(why, Box{s.list.x, s.list.y + top, s.list.w, std::min(dp(60), s.list.h - top)}, dp(12), theme::kSoft);
        }
        g.unclip();
    }
    /** Mudar o nome da camada: o nome, por cima do teclado da app. */
    void drawRename(Painter& g, const Box& M) const {
        name_.draw(g, font_, nameField(M), density, tr("Nome da camada"));
        const Box b = nameDone(M);
        g.rrect(b, dp(theme::kKey), theme::kBlue);
        g.text(font_, tr("OK"), b.x + (b.w - font_.width(tr("OK"), dp(14))) * 0.5f, b.y + b.h * 0.5f + dp(14) * 0.36f, dp(14), theme::kWhite);
    }

    // ---------- cor ----------
    /** Partes do painel: separadores, o que muda com eles, e as cores usadas há pouco. */
    struct Pots { Box tabs, body, recent; };
    static constexpr float kColorsW = 268.f, kWheelDp = 222.f, kRingDp = 22.f, kHueGapDp = 7.f, kDropDp = 38.f, kTitleDp = 21.f, kCornerDp = 40.f;
    /** O que o painel gasta à volta do miolo (separadores, margens e as cores usadas há pouco) e a altura do miolo, que encolhe se o ecrã for baixo. */
    float potsRest() const { return dp(inks.recent.empty() ? 54 : 92); }
    float potHeight() const { return std::max(dp(150), std::min(dp(kWheelDp), h_ - insetTop_ - insetBottom_ - dp(12) - potsRest())); }
    Pots pots(const Box& M) const {
        Pots p;
        p.tabs = Box{M.x + dp(8), M.y + dp(8), M.w - dp(16), dp(32)};
        p.body = Box{p.tabs.x, p.tabs.y + p.tabs.h + dp(6), p.tabs.w, potHeight()};
        p.recent = Box{p.tabs.x, p.body.y + p.body.h + dp(6), p.tabs.w, dp(32)};
        return p;
    }
    static constexpr int kColorTabs = 5;
    static constexpr float kTabDp = 12.f;
    static constexpr const char* kColorNames[kColorTabs] = {"Roda", "Harmonia", "HSB", "RGB", "Paletas"};
    Box colorTabBox(const Pots& p, int i) const {  // cada separador tem a largura da palavra, e o que sobra reparte-se
        float all = 0, before = 0;
        for (int k = 0; k < kColorTabs; ++k) {
            const float w = font_.width(tr(kColorNames[k]), dp(kTabDp));
            all += w;
            if (k < i) before += w;
        }
        const float gap = (p.tabs.w - all) / kColorTabs;
        return Box{p.tabs.x + before + gap * static_cast<float>(i), p.tabs.y, font_.width(tr(kColorNames[i]), dp(kTabDp)) + gap, p.tabs.h};
    }
    Box recentBox(const Pots& p, int i) const {
        const float w = p.recent.w / static_cast<float>(colors::kRecents);
        return Box{p.recent.x + w * static_cast<float>(i), p.recent.y, w, p.recent.h};
    }
    /** O círculo inteiro; o quadrado de dentro (saturação e brilho) cabe no buraco do anel. */
    Box wheelBox(const Pots& p) const { return Box{std::round(p.body.x + (p.body.w - p.body.h) * 0.5f), std::round(p.body.y), std::round(p.body.h), std::round(p.body.h)}; }
    Box shadeBox(const Box& W) const {
        const float side = std::round((W.w * 0.5f - dp(kRingDp + kHueGapDp)) * 1.41421356f);
        return Box{std::round(W.x + (W.w - side) * 0.5f), std::round(W.y + (W.h - side) * 0.5f), side, side};
    }
    /** Harmonia: um disco cheio (matiz à volta, saturação do meio para fora) e, por baixo, a faixa do brilho. */
    static constexpr float kGlowDp = 32.f, kDimmest = 0.3f, kTooDark = 0.12f;
    Box discBox(const Pots& p) const { const float n = p.body.h - dp(kGlowDp + 9); return Box{std::round(p.body.x + (p.body.w - n) * 0.5f), std::round(p.body.y + dp(3)), std::round(n), std::round(n)}; }
    Box glowBox(const Pots& p) const { return Box{p.body.x, p.body.y + p.body.h - dp(kGlowDp), p.body.w, dp(kGlowDp)}; }
    struct Spot { float x, y; };
    static Spot discSpot(const Box& W, float h, float s) {
        const float a = h * 6.2831853f, r = W.w * 0.5f * s;
        return {W.x + W.w * 0.5f + r * std::sin(a), W.y + W.h * 0.5f - r * std::cos(a)};
    }
    static colors::Hsv partner(const colors::Hsv& c) { return {c.h < 0.5f ? c.h + 0.5f : c.h - 0.5f, c.s, c.v}; }
    Box nowBox(const Pots& p) const { return Box{p.body.x, p.body.y, p.body.w - dp(kCornerDp + 4), dp(40)}; }
    Box channelBox(const Pots& p, int i) const { return Box{p.body.x, p.body.y + p.body.h - dp(32) - static_cast<float>(2 - i) * (p.body.h - dp(104)) * 0.5f, p.body.w, dp(32)}; }

    /** Percorre as casas das paletas: título (cor -1), guardadas (0..) e prontas (a partir de 1000). Devolve a altura toda. */
    template <class Each> float eachDrop(const Box& B, Each&& each) const {
        const float w = B.w / 6.f;
        float y = B.y - paletteScroll_;
        const float top = y;
        auto title = [&](const char* name) { each(name, -1, Box{B.x, y, B.w, dp(kTitleDp)}); y += dp(kTitleDp); };
        auto drops = [&](int first, int count) {
            for (int i = 0; i < count; ++i) each(nullptr, first + i, Box{B.x + w * static_cast<float>(i % 6), y + static_cast<float>(i / 6) * dp(kDropDp), w, dp(kDropDp)});
            y += static_cast<float>((count + 5) / 6) * dp(kDropDp) + dp(4);
        };
        title(tr("Guardadas"));
        drops(-2, static_cast<int>(inks.mine.size()) + 1);  // a primeira casa (-2) guarda ou tira a cor atual; ver dropIndex
        for (int k = 0; k < colors::kPaletteCount; ++k) { title(tr(colors::kPalettes[k].name)); drops(1000 + 12 * k, 12); }
        return y - top;
    }
    void scrollPalettes(float dy) {
        if (colorTab_ != ColorTab::Palettes) return;
        const float all = eachDrop(Box{0, 0, dp(198), 0}, [](const char*, int, const Box&) {});
        paletteScroll_ = std::max(0.f, std::min(paletteScroll_ + dy, all - potHeight()));
    }
    /** eachDrop conta as guardadas a partir de -2: -2 é o botão, -1 e seguintes são as cores 0, 1, ... */
    static int dropIndex(int k) { return k + 1; }

    template <class Add> void colorZones(const Box& M, Add& add) const {
        const Pots p = pots(M);
        const Box B = p.body;
        if (colorTab_ == ColorTab::Wheel) {
            const Box W = wheelBox(p);
            add(W, Btn::Wheel);
            add(Box{B.x, B.y, dp(kCornerDp), dp(kCornerDp)}, Btn::ColorBack);
            add(Box{B.x + B.w - dp(kCornerDp), B.y, dp(kCornerDp), dp(kCornerDp)}, Btn::KeepColor);
        } else if (colorTab_ == ColorTab::Harmony) {
            add(discBox(p).inset(-dp(8)), Btn::Wheel);  // com as bolas que ficam na beira
            add(Box{B.x, B.y, dp(kCornerDp), dp(kCornerDp)}, Btn::ColorBack);
            add(Box{B.x + B.w - dp(kCornerDp), B.y, dp(kCornerDp), dp(kCornerDp)}, Btn::KeepColor);
            add(glowBox(p), Btn::Slider, 0);
        } else if (colorTab_ == ColorTab::Palettes) {
            eachDrop(B, [&](const char* name, int k, const Box& whole) {
                const Box b = inside(whole, B);
                if (name || b.h <= 0) return;
                if (k == -2) add(b, Btn::KeepColor);
                else if (k < 1000) add(b, Btn::MyColor, -1, dropIndex(k));
                else add(b, Btn::Item, -1, k - 1000);
            });
        } else {
            const Box n = nowBox(p);
            add(Box{n.x + n.w * 0.5f, n.y, n.w * 0.5f, n.h}, Btn::ColorBack);
            add(Box{B.x + B.w - dp(kCornerDp), n.y, dp(kCornerDp), n.h}, Btn::KeepColor);
            for (int i = 0; i < 3; ++i) add(channelBox(p, i), Btn::Slider, i);
        }
        for (int i = 0; i < kColorTabs; ++i) add(colorTabBox(p, i), Btn::ColorTab, -1, i);
        for (size_t i = 0; i < inks.recent.size(); ++i) add(recentBox(p, static_cast<int>(i)), Btn::RecentColor, -1, static_cast<int>(i));
    }

    /** A cor em matiz, saturação e brilho; um cinzento não esquece a matiz em que se estava. */
    colors::Hsv hsvOf(const app::Session& S) const { return colors::rgb(hsv_) == (S.color & 0xFFFFFFu) ? hsv_ : colors::hsv(S.color & 0xFFFFFFu, hsv_); }
    void setHsv(app::Session& S, const colors::Hsv& c) { hsv_ = c; S.color = 0xFF000000u | colors::rgb(c); }
    bool ringAt(const Layout& L, float x, float y) const {
        const Box W = wheelBox(pots(L.popup));
        return std::hypot(x - W.x - W.w * 0.5f, y - W.y - W.h * 0.5f) > W.w * 0.5f - dp(kRingDp + kHueGapDp * 0.6f);
    }
    /** O dedo pousa no disco. Em cima de uma das bolas agarra-a sem ela saltar; na mais pequena, a cor passa a ser essa (a que combina). */
    void holdDisc(app::Session& S, const Layout& L, float x, float y) {
        const Box W = discBox(pots(L.popup));
        colors::Hsv c = hsvOf(S);
        const Spot a = discSpot(W, c.h, c.s), b = discSpot(W, partner(c).h, c.s);
        const float da = std::hypot(x - a.x, y - a.y), db = std::hypot(x - b.x, y - b.y);
        holdX_ = holdY_ = 0.f;
        if (da <= dp(18) && da <= db) { holdX_ = a.x - x; holdY_ = a.y - y; }
        else if (db <= dp(16)) { holdX_ = b.x - x; holdY_ = b.y - y; }
        if (c.v < kTooDark) { c.v = 1.f; setHsv(S, c); }  // quase preto, todas as matizes seriam iguais: acende
    }
    void pickDisc(app::Session& S, const Layout& L, float x, float y) {
        const Box W = discBox(pots(L.popup));
        const float dx = x + holdX_ - W.x - W.w * 0.5f, dy = W.y + W.h * 0.5f - y - holdY_, r = std::hypot(dx, dy) / (W.w * 0.5f);
        colors::Hsv c = hsvOf(S);
        if (r > 0.01f) {  // mesmo no meio não há matiz: fica a que estava
            const float a = std::atan2(dx, dy) / 6.2831853f;
            c.h = a < 0 ? a + 1.f : a;
        }
        c.s = r < 0.03f ? 0.f : std::min(1.f, r);
        setHsv(S, c);
    }
    /** O dedo na roda: no anel escolhe a matiz; no quadrado, saturação e brilho. Fica preso à parte onde começou. */
    void pick(app::Session& S, const Layout& L, float x, float y) {
        if (colorTab_ == ColorTab::Harmony) { pickDisc(S, L, x, y); return; }
        const Box W = wheelBox(pots(L.popup)), Q = shadeBox(W);
        colors::Hsv c = hsvOf(S);
        if (onRing_) {
            const float a = std::atan2(x - W.x - W.w * 0.5f, W.y + W.h * 0.5f - y) / 6.2831853f;  // vermelho em cima, no sentido do relógio
            c.h = a < 0 ? a + 1.f : a;
        } else {
            c.s = std::max(0.f, std::min(1.f, (x - Q.x) / Q.w));
            c.v = 1.f - std::max(0.f, std::min(1.f, (y - Q.y) / Q.h));
        }
        setHsv(S, c);
    }
    void setChannel(app::Session& S, int i, float u) {
        if (colorTab_ == ColorTab::Harmony) {
            colors::Hsv c = hsvOf(S);
            c.v = u;
            setHsv(S, c);
            return;
        }
        if (colorTab_ == ColorTab::Hsb) {
            colors::Hsv c = hsvOf(S);
            (i == 0 ? c.h : i == 1 ? c.s : c.v) = i == 0 ? std::min(u, 0.9999f) : u;
            setHsv(S, c);
            return;
        }
        const int shift = 16 - 8 * i;
        S.color = (S.color & ~(0xFFu << shift)) | static_cast<uint32_t>(std::lround(u * 255.f)) << shift;
        hsv_ = colors::hsv(S.color & 0xFFFFFFu, hsv_);
    }
    void takeColor(app::Session& S, const std::vector<uint32_t>& from, int i) {
        if (i < 0 || static_cast<size_t>(i) >= from.size()) return;
        S.color = 0xFF000000u | from[static_cast<size_t>(i)];
        popup_ = Popup::None;
    }
    /** Se o painel fechou: a cor escolhida, e a que estava antes, passam para as usadas há pouco. */
    void endPick(app::Session& S) {
        if (!picking_ || popup_ == Popup::Colors) return;
        picking_ = false;
        if (S.color == before_) return;
        inks.used(before_);
        inks.used(S.color);
    }

    /** Um quadrado de cores: [at](u, v) com u e v de 0 a 1. Numa faixa ([strip]) as linhas são todas iguais: calcula-se uma. */
    template <class At> void shade(Painter& g, const Box& b, float r, bool strip, At&& at) {
        const int w = std::max(1, static_cast<int>(std::lround(b.w))), h = std::max(1, static_cast<int>(std::lround(b.h)));
        shade_.resize(static_cast<size_t>(w) * h * 4);
        for (int y = 0; y < (strip ? 1 : h); ++y)
            for (int x = 0; x < w; ++x) {
                const uint32_t c = at(static_cast<float>(x) / static_cast<float>(std::max(1, w - 1)), static_cast<float>(y) / static_cast<float>(std::max(1, h - 1)));
                uint8_t* q = &shade_[(static_cast<size_t>(y) * w + x) * 4];
                q[0] = static_cast<uint8_t>(c >> 16); q[1] = static_cast<uint8_t>(c >> 8); q[2] = static_cast<uint8_t>(c); q[3] = 255;
            }
        for (int y = 1; strip && y < h; ++y) std::memcpy(&shade_[static_cast<size_t>(y) * w * 4], shade_.data(), static_cast<size_t>(w) * 4);
        g.image(shade_, w, h, b, r);
    }
    /** O anel das matizes: calcula-se uma vez para cada tamanho. */
    const std::vector<uint32_t>& ring(int n) {
        if (ringN_ == n) return ring_;
        ringN_ = n;
        ring_.assign(static_cast<size_t>(n) * n, 0);
        const float c = static_cast<float>(n) * 0.5f, out = c - 0.5f, in = c - dp(kRingDp);
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const float dx = static_cast<float>(x) + 0.5f - c, dy = static_cast<float>(y) + 0.5f - c, d = std::hypot(dx, dy);
                const float cov = std::max(0.f, std::min(1.f, out - d + 0.5f)) * std::max(0.f, std::min(1.f, d - in + 0.5f));
                if (cov > 0.f) ring_[static_cast<size_t>(y) * n + x] = static_cast<uint32_t>(std::lround(cov * 255.f)) << 24 | colors::rgb({std::atan2(dx, -dy) / 6.2831853f, 1.f, 1.f});
            }
        return ring_;
    }
    /** O disco: a matiz e a saturação de cada ponto calculam-se uma vez; o brilho é só uma multiplicação. */
    const std::vector<uint32_t>& disc(int n, float v) {
        if (discN_ != n) {
            discN_ = n; discV_ = -1;
            disc_.assign(static_cast<size_t>(n) * n, 0);
            const float c = static_cast<float>(n) * 0.5f;
            for (int y = 0; y < n; ++y)
                for (int x = 0; x < n; ++x) {
                    const float dx = static_cast<float>(x) + 0.5f - c, dy = static_cast<float>(y) + 0.5f - c, d = std::hypot(dx, dy);
                    const float cov = std::max(0.f, std::min(1.f, c - d));
                    if (cov > 0.f) disc_[static_cast<size_t>(y) * n + x] = static_cast<uint32_t>(std::lround(cov * 255.f)) << 24 | colors::rgb({std::atan2(dx, -dy) / 6.2831853f, std::min(1.f, d / c), 1.f});
                }
        }
        const int k = static_cast<int>(std::lround(v * 256.f));
        if (discV_ != k) {
            discV_ = k;
            lit_.resize(disc_.size());
            const uint32_t m = static_cast<uint32_t>(k);
            for (size_t i = 0; i < disc_.size(); ++i) {
                const uint32_t q = disc_[i];
                lit_[i] = (q & 0xFF000000u) | (((q & 0xFF00FFu) * m >> 8) & 0xFF00FFu) | (((q & 0xFF00u) * m >> 8) & 0xFF00u);
            }
        }
        return lit_;
    }
    /** Marca do sítio escolhido: a cor, com um aro branco e outro escuro, para se ver sobre qualquer cor. */
    void knob(Painter& g, float x, float y, float r, uint32_t color) const {
        g.circle(x, y, r + dp(1), 0x90000000u);
        g.circle(x, y, r, theme::kWhite);
        g.circle(x, y, r - dp(2.2f), 0xFF000000u | color);
    }
    void drop(Painter& g, const Box& b, float r, uint32_t color, bool on) const {
        const float x = b.x + b.w * 0.5f, y = b.y + b.h * 0.5f;
        g.circle(x, y, r + dp(on ? 2.5f : 1.f), on ? theme::kBlue : theme::kOutline);
        if (on) g.circle(x, y, r + dp(1), theme::kBar);
        g.circle(x, y, r, 0xFF000000u | color);
    }
    void drawColors(Painter& g, const app::Session& S, const Layout& L) {
        const Pots p = pots(L.popup);
        const Box B = p.body;
        const uint32_t now = S.color & 0xFFFFFFu;
        const colors::Hsv c = hsvOf(S);
        auto middle = [&](const std::string& text, const Box& b, float size, uint32_t color) {
            g.text(font_, text, b.x + (b.w - font_.width(text, size)) * 0.5f, b.y + b.h * 0.5f + size * 0.36f, size, color);
        };
        auto inkOn = [](uint32_t color) { return colors::light(color) > 0.55f ? theme::kNight : theme::kWhite; };
        auto keep = [&](const Box& b) {  // + guarda a cor; - tira-a
            g.circle(b.x + b.w * 0.5f, b.y + b.h * 0.5f, dp(15), theme::kTint);
            const float x = b.x + b.w * 0.5f, y = b.y + b.h * 0.5f, k = dp(6);
            g.line(x - k, y, x + k, y, dp(1.8f), theme::kInk);
            if (!inks.has(now)) g.line(x, y - k, x, y + k, dp(1.8f), theme::kInk);
        };
        auto backAndKeep = [&] {  // a cor que estava antes (tocar volta a ela) e guardar a de agora
            const Box back = zone(L, Btn::ColorBack);
            drop(g, back, dp(15), before_ & 0xFFFFFFu, false);
            g.icon(path::kUndo, back, dp(17), inkOn(before_ & 0xFFFFFFu));
            keep(zone(L, Btn::KeepColor));
        };
        g.rrect(p.tabs, dp(theme::kKey), theme::kTint);
        for (int i = 0; i < kColorTabs; ++i) {
            const Box b = colorTabBox(p, i);
            const bool on = static_cast<int>(colorTab_) == i;
            if (on) g.rrect(b.inset(dp(2)), dp(theme::kKey - 1.5f), theme::kAccent);
            middle(tr(kColorNames[i]), b, dp(kTabDp), on ? theme::kDark : theme::kInk);
        }
        if (colorTab_ == ColorTab::Wheel) {
            const Box W = wheelBox(p), Q = shadeBox(W);
            g.pixels(ring(static_cast<int>(W.w)), static_cast<int>(W.w), static_cast<int>(W.w), static_cast<int>(W.x), static_cast<int>(W.y));
            const uint32_t pure = colors::rgb({c.h, 1.f, 1.f});
            const float lack[3] = {1.f - static_cast<float>(pure >> 16 & 255) / 255.f, 1.f - static_cast<float>(pure >> 8 & 255) / 255.f, 1.f - static_cast<float>(pure & 255) / 255.f};
            shade(g, Q, dp(5), false, [&](float u, float v) { return colors::pack((1.f - v) * (1.f - u * lack[0]), (1.f - v) * (1.f - u * lack[1]), (1.f - v) * (1.f - u * lack[2])); });
            const float a = c.h * 6.2831853f, r = W.w * 0.5f - dp(kRingDp * 0.5f);
            knob(g, W.x + W.w * 0.5f + r * std::sin(a), W.y + W.h * 0.5f - r * std::cos(a), dp(11), colors::rgb({c.h, 1.f, 1.f}));
            knob(g, Q.x + Q.w * c.s, Q.y + Q.h * (1.f - c.v), dp(10), now);
            backAndKeep();
        } else if (colorTab_ == ColorTab::Harmony) {
            const Box W = discBox(p), b = glowBox(p);
            const int n = static_cast<int>(W.w);
            g.pixels(disc(n, std::max(kDimmest, c.v)), n, n, static_cast<int>(W.x), static_cast<int>(W.y));
            const colors::Hsv o = partner(c);
            const Spot at = discSpot(W, c.h, c.s), to = discSpot(W, o.h, o.s);
            knob(g, to.x, to.y, dp(10), colors::rgb(o));
            knob(g, at.x, at.y, dp(15), now);
            const float x0 = L.popup.x + dp(20), x1 = L.popup.x + L.popup.w - dp(20), cy = b.y + b.h * 0.5f;
            shade(g, Box{x0 - dp(12), std::round(cy - dp(12)), x1 - x0 + dp(24), std::round(dp(24))}, dp(12), true, [&](float e, float) {
                return colors::rgb({c.h, c.s, std::max(0.f, std::min(1.f, (e * (x1 - x0 + dp(24)) - dp(12)) / (x1 - x0)))});
            });
            knob(g, x0 + (x1 - x0) * c.v, cy, dp(11), now);
            backAndKeep();
        } else if (colorTab_ == ColorTab::Palettes) {
            g.clip(B);
            eachDrop(B, [&](const char* name, int k, const Box& b) {
                if (inside(b, B).h <= 0) return;
                if (name) { g.text(font_, name, b.x + dp(4), b.y + dp(14), dp(11), theme::kSoft); return; }
                if (k == -2) { keep(b); return; }
                const uint32_t v = k < 1000 ? inks.mine[static_cast<size_t>(dropIndex(k))] : colors::kPalettes[(k - 1000) / 12].c[(k - 1000) % 12];
                drop(g, b, dp(15), v, v == now);
            });
            g.unclip();
        } else {
            const Box n = nowBox(p), half{n.x, n.y, n.w * 0.5f, n.h}, old{n.x + n.w * 0.5f, n.y, n.w * 0.5f, n.h};
            shade(g, n, dp(9), true, [&](float u, float) { return u < 0.5f ? now : before_ & 0xFFFFFFu; });
            middle(tr("Agora"), half, dp(11), inkOn(now));
            middle(tr("Antes"), old, dp(11), inkOn(before_ & 0xFFFFFFu));
            keep(zone(L, Btn::KeepColor));
            const bool hsb = colorTab_ == ColorTab::Hsb;
            static constexpr const char* kNames[2][3] = {{"Matiz", "Saturação", "Brilho"}, {"Vermelho", "Verde", "Azul"}};
            for (int i = 0; i < 3; ++i) {
                const Box b = channelBox(p, i);
                const float x0 = L.popup.x + dp(20), x1 = L.popup.x + L.popup.w - dp(20), cy = b.y + b.h * 0.5f;
                const int shift = 16 - 8 * i;
                const float u = hsb ? (i == 0 ? c.h : i == 1 ? c.s : c.v) : static_cast<float>(now >> shift & 255) / 255.f;
                char num[16];
                if (hsb) std::snprintf(num, sizeof num, i == 0 ? "%d°" : "%d%%", static_cast<int>(std::lround(u * (i == 0 ? 360.f : 100.f))));
                else std::snprintf(num, sizeof num, "%d", static_cast<int>(now >> shift & 255));
                g.text(font_, tr(kNames[hsb ? 0 : 1][i]), x0 - dp(9), b.y - dp(3), dp(12), theme::kInk);
                g.text(font_, num, x1 + dp(9) - font_.width(num, dp(12)), b.y - dp(3), dp(12), theme::kInk);
                // a faixa mostra no que a cor se torna em cada ponto
                shade(g, Box{x0 - dp(9), std::round(cy - dp(9)), x1 - x0 + dp(18), std::round(dp(18))}, dp(9), true, [&](float e, float) {
                    const float q = std::max(0.f, std::min(1.f, (e * (x1 - x0 + dp(18)) - dp(9)) / (x1 - x0)));
                    if (!hsb) return (now & ~(0xFFu << shift)) | static_cast<uint32_t>(std::lround(q * 255.f)) << shift;
                    return colors::rgb(i == 0 ? colors::Hsv{q, 1.f, 1.f} : i == 1 ? colors::Hsv{c.h, q, c.v} : colors::Hsv{c.h, c.s, q});
                });
                knob(g, x0 + (x1 - x0) * u, cy, dp(11), hsb && i == 0 ? colors::rgb({c.h, 1.f, 1.f}) : now);
            }
        }
        for (size_t i = 0; i < inks.recent.size(); ++i) drop(g, recentBox(p, static_cast<int>(i)), dp(12.5f), inks.recent[i], inks.recent[i] == now);
    }

    // ---------- pintura ----------
    /** A cor de um painel, com a transparência escolhida. */
    uint32_t veil(uint32_t c) const { return (c & 0xFFFFFFu) | static_cast<uint32_t>(panelOpacity * 255 / 100) << 24; }
    static constexpr std::array<Btn, organize::kSlots> kMovable{{Btn::Menu, Btn::More, Btn::Camera, Btn::Fit, Btn::Studio, Btn::Reference, Btn::Brush, Btn::Eraser, Btn::Lasso, Btn::AddFrame, Btn::Undo, Btn::Redo, Btn::Play, Btn::Prev, Btn::Next, Btn::Swatch}};
    static bool movable(Btn b) { return std::find(kMovable.begin(), kMovable.end(), b) != kMovable.end(); }

    /** Cartão do estúdio: sombra suave e fundo. */
    void card(Painter& g, const Box& b, float r) const {
        for (int i = 4; i >= 1; --i) {
            const Box o{b.x - dp(i * 2.f), b.y - dp(i * 2.f) + dp(3), b.w + dp(i * 4.f), b.h + dp(i * 4.f)};
            std::vector<float> p;
            Painter::rrectPoly(p, o, r + dp(i * 2.f));
            Painter::rrectPoly(p, b.inset(dp(4)), r - dp(4), true);  // o miolo fica tapado pelo cartão
            g.polys(p, 0x05000000u);
        }
        g.rrect(b, r, veil(theme::kBar));
    }
    /** Célula de botão; devolve a cor do ícone. */
    uint32_t cellBg(Painter& g, const Box& b, Btn id, bool selected = false, bool enabled = true, float k = 1.f) const {
        g.rrect(b, dp(theme::kKey) * k, selected ? theme::kAccent : theme::kTint);
        if (id != Btn::None && down_.b == id && !dragging_) g.rrect(b, dp(theme::kKey) * k, theme::kPress);
        return selected ? theme::kDark : enabled ? theme::kInk : theme::kDim;
    }
    static Box zone(const Layout& L, Btn id) {
        for (const Zone& z : L.zones) if (z.hit.b == id) return z.box;
        return {};
    }

    void moveTab(Painter& g, const Box& b, bool vertical) const {
        g.rrect(b, dp(7), veil(theme::kBar));
        for (int i = -1; i <= 1; ++i) {
            const float cx = b.x + b.w * 0.5f, cy = b.y + b.h * 0.5f;
            if (vertical) g.rrect(Box{cx + i * dp(4) - dp(1), cy - dp(7), dp(2), dp(14)}, dp(1), theme::kBlue);
            else g.rrect(Box{cx - dp(7), cy + i * dp(4) - dp(1), dp(14), dp(2)}, dp(1), theme::kBlue);
        }
    }

    void drawExpandTab(Painter& g, const Layout& L) const {
        const Box& t = L.expand;
        // lado da barra reto, os outros cantos redondos (o resto do retângulo redondo fica fora do recorte)
        const Box r{t.x, timelineBottom ? t.y : t.y - dp(8), t.w, t.h + dp(8)};
        g.clip(t);
        g.rrect(r, dp(theme::kKey), veil(theme::kBar));
        g.unclip();
        g.rrect(Box{t.x + (t.w - dp(20)) * 0.5f, t.y + (t.h - dp(3)) * 0.5f, dp(20), dp(3)}, dp(1.5f), theme::kBlue);
    }

    /** A miniatura de um desenho, com as proporções da folha e do maior tamanho que a célula mostra (células estreitas reduzem-na). */
    const thumbs::Thumb& thumb(app::Session& S, int64_t drawing) {
        const int h = static_cast<int>(std::lround(dp(30)));
        return thumbs_.get(S, drawing, std::max(1, static_cast<int>(std::lround(dp(30) * S.field().fw / std::max(1, S.field().fh)))), h);
    }

    void drawBar(Painter& g, app::Session& S, const Layout& L) {
        card(g, L.bar, dp(14));
        for (const Zone& z : L.zones) if (movable(z.hit.b) && L.bar.has(z.box.x + z.box.w * 0.5f, z.box.y + z.box.h * 0.5f)) glyph(g, S, z.hit.b, z.box);
        const pdoc::Doc& doc = S.project()->doc;
        const float ts = dp(11);
        if (S.layerCount() > L.rows) {  // risco: que parte da lista se vê
            const float n = static_cast<float>(S.layerCount()), all = L.names.h, x = L.names.x - dp(2.25f);
            g.rrect(Box{x, L.names.y, dp(1.5f), all}, dp(1), theme::kOutline);
            g.rrect(Box{x, L.names.y + all * listAt(S, vpos_) / (n * rowH()), dp(1.5f), all * static_cast<float>(L.rows) / n}, dp(1), theme::kInk);
        }
        g.clip(L.names);
        for (const Zone& z : L.zones) {
            if (z.hit.b != Btn::Layer) continue;
            const pdoc::Layer& l = doc.layers[static_cast<size_t>(z.hit.layer)];
            const bool on = z.hit.layer == S.layer(), up = l.id == lifted_, grip = S.layerCount() > 1;
            const Box b{z.box.x, L.y[static_cast<size_t>(z.hit.layer)], z.box.w, dp(30)};
            g.rrect(b, dp(theme::kKey), up ? theme::kOutline : on ? theme::kTintOn : theme::kTint);
            if (up || on) g.border(b, dp(theme::kKey), up ? dp(2) : dp(1.5f), up ? theme::kBlue : theme::kAccent);
            const bool away = l.kind == 0 && l.timing != pdoc::TimeNormal, marked = away || l.keep;  // selo: loop, um vídeo que começa mais à frente, ou o desenho que passa ao frame seguinte
            if (marked) g.icon(!away ? path::kTwice : l.timing == pdoc::TimeLoop ? path::kLoop : path::kPin, Box{b.x + dp(4), b.y, dp(10), b.h}, dp(10), theme::kBlue);
            const float in = dp(marked ? 16 : 8);
            g.text(font_, ellipsize(l.name, ts, b.w - in - dp(grip ? marked ? 15 : 18 : 8)), b.x + in, b.y + b.h * 0.5f + ts * 0.36f, ts, l.visible ? theme::kStrong : theme::kSoft);
            if (grip)  // pega: seis pontos
                for (int i = 0; i < 6; ++i)
                    g.circle(b.x + b.w - dp(i % 2 ? 7.f : 11.f), b.y + b.h * 0.5f + static_cast<float>(i / 2 - 1) * dp(4.5f), dp(1.1f), up ? theme::kStrong : theme::kSoft);
        }
        g.clip(L.strip);
        if (L.span > L.frames)  // para lá do fim da animação, só o cenário 3D: um fundo seguido
            for (size_t i = 0; i < L.y.size(); ++i) if (const float x = std::max(L.strip.x, L.strip.x + static_cast<float>(L.frames) * cellW() + dp(1.5f) - scroll_); x < L.strip.x + L.strip.w) g.rrect(Box{x, L.y[i], L.strip.x + L.strip.w - x, dp(30)}, dp(theme::kCel), theme::kTrack);
        int64_t backed = -1;
        Box track{};  // o resto da linha da camada, para lá dos frames dela: um fundo seguido, sem divisões, para não parecer que há lá frames
        const auto lay = [&] { if (track.w > 0) g.rrect(track, dp(theme::kCel), theme::kTrack); track.w = 0; };
        for (const Zone& z : L.zones) {
            if (z.hit.b != Btn::Frame) continue;
            const pdoc::Layer& l = doc.layers[static_cast<size_t>(z.hit.layer)];
            const int i = z.hit.frame;
            const Box b{L.strip.x + i * cellW() + dp(1.5f) - scroll_, L.y[static_cast<size_t>(z.hit.layer)], cellW() - dp(3), dp(30)};
            if (l.id == lifted_ && backed != l.id) {  // a linha levantada tapa as que passam por baixo
                backed = l.id;
                g.rrect(Box{L.strip.x, b.y, L.strip.w, b.h}, dp(theme::kKey), theme::kBar);
            }
            const float radius = dp(theme::kCel);
            const int64_t local = doc.localOf(l, i);
            const bool own = frames::Pick::real(S, z.hit.layer, i);
            // o desenho que continua a ver-se para lá dos frames da camada mostra-se em cada um; onde não há nada, não há faixa (pedido do dono)
            const bool inner = !own && pdoc::Doc::loops(l) && local >= 0;
            const int64_t id = own || !inner ? l.drawingAt(local) : -1;
            const thumbs::Thumb* t = id >= 0 ? &thumb(S, id) : nullptr;
            const bool drawn = t && !t->empty;
            if (!own && !drawn) {  // as repetições de um loop são por dentro: uma faixa seguida, sem copiar os frames (pedido do dono)
                if (inner) { if (track.w > 0 && track.y == b.y && b.x > track.x) track.w = b.x + b.w - track.x; else { lay(); track = b; } }
                if (i == S.frame()) g.rrect(Box{b.x + b.w * 0.5f - dp(1), b.y, dp(2), b.h}, dp(1), theme::kAccent);  // por aqui passa o frame atual
                continue;
            }
            lay();
            const bool current = i == (pdoc::Doc::loops(l) ? doc.localOf(l, S.frame()) : S.frame());  // numa repetição acende-se o frame do ciclo que se está a ver
            if (drawn) g.thumbnail(t->px, t->w, t->h, b, radius);
            else g.rrect(b, radius, theme::kTint);
            if (current) g.border(b, radius, dp(2), theme::kAccent);
            // comprimidos, numera-se só de tantos em tantos frames (e o atual, se couber)
            const int every = std::max(1, static_cast<int>(std::ceil(dp(22) / cellW())));
            if (i % every != 0) continue;
            const float ns = dp(8.5f);  // pequeno, no canto de cima: não tapa o desenho
            g.text(font_, std::to_string(i + 1), b.x + std::min(dp(4), b.w * 0.15f), b.y + dp(3) + ns * 0.74f, ns, drawn ? theme::kNight : theme::kStrong);
        }
        lay();
        for (size_t i = 0; i < doc.layers.size(); ++i)  // onde o movimento de cada camada está marcado
            for (const motion::Motion& m : {doc.layers[i].move, bones::timeline(doc.rigOf(doc.layers[i])), net::timeline(doc.layers[i].net)}) for (const motion::Key& k : m.keys) {
                const float x = L.strip.x + (static_cast<float>(k.at) + 0.5f) * cellW() - scroll_, y = L.y[i] + dp(25), r = dp(4);
                if (k.at < 0 || x < L.strip.x - r || x > L.strip.x + L.strip.w + r) continue;
                g.polys({4.f, x, y - r - dp(1), x + r + dp(1), y, x, y + r + dp(1), x - r - dp(1), y}, theme::kDark);
                g.polys({4.f, x, y - r, x + r, y, x, y + r, x - r, y}, theme::kAccent);
            }
        const bool some = frames_.on(S) && lifted_ < 0;
        if (some) {
            if (frames_.carrying()) g.clip(Box{L.strip.x - dp(3), L.bar.y - dp(12), L.strip.w + dp(6), L.bar.h + dp(24)});
            else g.clip(inside(Box{L.strip.x - dp(3), L.strip.y - dp(2), L.strip.w + dp(6), L.strip.h + dp(4)}, L.names.inset(-dp(2))));
            frames_.draw(g, S, framesView(S, L), [&](int64_t id, const Box& b) { if (id < 0) return; const thumbs::Thumb& t = thumb(S, id); if (!t.empty) g.thumbnail(t.px, t.w, t.h, b, dp(theme::kCel)); });
        }
        const Box h = zone(L, Btn::Hold);
        if (h.w > 0) {
            const float grip = gripWidth(S);
            const Box bar{h.x + h.w * 0.5f - grip * 0.5f, h.y + dp(5), grip, dp(30)};
            g.clip(Box{L.strip.x, L.strip.y, L.strip.w + dp(3), L.strip.h});
            g.rrect(bar, dp(5), theme::kBlue);
            for (int k = -1; k <= 1; k += 2)  // dois riscos: "arrasta-me"
                g.rrect(Box{bar.x + bar.w * 0.5f + k * dp(2) - dp(0.75f), bar.y + bar.h * 0.3f, dp(1.5f), bar.h * 0.4f}, dp(0.75f), theme::kWhite);
        }
        g.unclip();
        if (const Box r = solidRow(S, L); r.h > 0) solids_.draw(g, S, Box{L.names.x, r.y, L.names.w, r.h}, r, cellW(), scroll_);
        rows_.draw(g, S, soundView(S, L));
        moveTab(g, L.barTab, true);
    }

    /** Enquanto se arrasta a pega: até que frame vai o desenho. */
    void drawHoldBubble(Painter& g, app::Session& S, const Layout& L) const {
        const std::string text = lang::with(tr("até ao frame %"), S.holdEnd() + 1);
        const float ts = dp(12), tw = font_.width(text, ts) + dp(20);
        const float end = L.strip.x + (S.holdEnd() + 1) * cellW() - scroll_;
        const Box b{std::max(dp(4), std::min(end - tw * 0.5f, w_ - tw - dp(4))), timelineBottom ? L.bar.y - dp(36) : L.bar.y + L.bar.h + dp(14), tw, dp(28)};
        card(g, b, dp(10));
        g.text(font_, text, b.x + dp(10), b.y + b.h * 0.5f + ts * 0.36f, ts, theme::kStrong);
    }

    std::string ellipsize(std::string s, float size, float max) const {
        if (font_.width(s, size) <= max) return s;
        while (!s.empty() && font_.width(s + "…", size) > max) {
            while (!s.empty() && (static_cast<uint8_t>(s.back()) & 0xC0) == 0x80) s.pop_back();
            if (!s.empty()) s.pop_back();
        }
        return s + "…";
    }

    /** Um botão que se pode arrumar: a célula e o desenho dele. [k]: escala (na pré-visualização é mais pequeno). */
    void glyph(Painter& g, const app::Session& S, Btn id, const Box& b, float k = 1.f, bool live = true) const {
        if (id == Btn::Swatch) {  // a cor atual
            const float cx = b.x + b.w * 0.5f, cy = b.y + b.h * 0.5f;
            g.circle(cx, cy, dp(15) * k, theme::kInk);
            g.circle(cx, cy, dp(13) * k, S.color | 0xFF000000u);
            return;
        }
        const bool idle = !S.playing();
        const bool on = live && ((id == Btn::Brush && S.tool == app::Tool::Pen) || (id == Btn::Eraser && S.tool == app::Tool::Eraser) || (id == Btn::Lasso && S.tool == app::Tool::Lasso) ||
                                 (id == Btn::Play && !idle) || (id == Btn::Reference && ref_.shown()));
        const bool can = !live || (id == Btn::Undo ? S.canUndo() && idle : id == Btn::Redo ? S.canRedo() && idle : id == Btn::Prev ? idle && S.frame() > 0 :
                                   id == Btn::Next ? idle && S.frame() < S.length() - 1 : true);
        const uint32_t col = cellBg(g, b, live ? id : Btn::None, on, can, k);
        const float s = dp(b.w > dp(35) * k ? 18.f : 15.f) * k;  // nas ferramentas, que são mais largas, o desenho também cresce
        ui::glyph(g, static_cast<Tool>(std::find(kMovable.begin(), kMovable.end(), id) - kMovable.begin()), b, s, dp(k), col, live && !idle);
    }

    void drawPanel(Painter& g, app::Session& S, const Layout& L) const {
        card(g, L.panel, dp(14));
        for (const Zone& z : L.zones) if (movable(z.hit.b) && L.panel.has(z.box.x + z.box.w * 0.5f, z.box.y + z.box.h * 0.5f)) glyph(g, S, z.hit.b, z.box);
        moveTab(g, L.panelTab, false);
    }

    /** O desenho e o nome de cada linha do menu aberto. */
    Sign itemSign(int i) const {
        static constexpr Sign kMain[kMainCount] = {Sign::Picture, Sign::Zip, Sign::Guides, Sign::Out, Sign::Projects};
        static constexpr Sign kFrames[frames::kActs] = {Sign::PasteLeft, Sign::NewLeft, Sign::Copy, Sign::Many, Sign::Twice, Sign::Between, Sign::Trash, Sign::NewRight, Sign::PasteRight};
        return popup_ == Popup::Main ? kMain[i] : kFrames[i];
    }
    const char* itemName(app::Session& S, int i) const {
        static constexpr const char* kMain[kMainCount] = {"Importar", "Sequência ZIP", "Guias", "Exportar", "Projetos"};
        const char* const kLayer[kLayerCount + 1] = {"Adicionar camada", "Adicionar cenário", "Adicionar som", "Configurar onion", "Configurar conta-gotas", S.backdrop.filmed(S.document()) ? S.backdrop.shown ? "Esconder o vídeo" : "Mostrar o vídeo" : S.backdrop.shown ? "Esconder o 3D" : "Mostrar o 3D", "Gravar voz"};
        static constexpr const char* kFrames[frames::kActs] = {"Colar", "Novo", "Copiar", "Vários", "Duplicar", "Do meio", "Apagar", "Novo", "Colar"};
        const char* const props[kPropCount + 2] = {"Mudar o nome", S.project()->doc.layers[static_cast<size_t>(S.layer())].visible ? "Esconder" : "Mostrar", "Duplicar", "Duplicar vazia", "Apagar", "Movimento", "Efeitos", "Ossos", "Malha"};
        return tr(popup_ == Popup::Main ? kMain[i] : popup_ == Popup::LayerMenu ? kLayer[i] : popup_ == Popup::LayerProps ? props[i] : kFrames[i]);
    }
    /** O nome do que se está a segurar; nulo se segurar serve para outra coisa ou se já está escrito. */
    const char* nameOf(const Hit& h) const {
        static constexpr const char* kPickedNames[kPickedCount] = {"Laço", "Retângulo", "Copiar", "Colar", "Selecionar tudo", "Largar a seleção", "Perspetiva", "Varinha mágica", "Encher com a cor", "Apagar o que está escolhido", "Inverter a seleção", "Virar na horizontal", "Virar na vertical"};
        switch (h.b) {
            case Btn::Picked: return tr(kPickedNames[h.frame]);
            case Btn::Loose: return tr("Semelhança");
            case Btn::Rig: return tr("Ossos");
            case Btn::Between: { static constexpr const char* kNames[kBetweenCells] = {"Menos", "", "Mais", "Começar e acabar devagar", "Fazer", "Fechar"}; return tr(kNames[h.frame]); }
            case Btn::Mouth: { static constexpr const char* kNames[kMouthCells] = {"Fechada: M, B, P", "A", "E, I", "O", "U", "F, V", "S, T, D, N, L, R", "Mover", "Fechar"}; return tr(kNames[h.frame]); }
            case Btn::SoundAct: { static constexpr const char* kActs[4] = {"Partir aqui", "Duplicar", "Apagar", "Boca que fala"}; return tr(kActs[h.frame]); }
            case Btn::Menu: return tr("Menu");
            case Btn::More: return tr("Camadas");
            case Btn::Camera: return tr("Câmara do desenho");
            case Btn::Fit: return tr("Ver a folha inteira");
            case Btn::Studio: return tr("Modo Studio");
            case Btn::Brush: return tr("Pincel");
            case Btn::Eraser: return tr("Borracha");
            case Btn::Lasso: return tr("Laço");
            case Btn::AddFrame: return tr("Frame novo");
            case Btn::Undo: return tr("Desfazer");
            case Btn::Redo: return tr("Refazer");
            case Btn::Play: return tr("Reproduzir");
            case Btn::Prev: return tr("Frame anterior");
            case Btn::Next: return tr("Frame seguinte");
            default: return nullptr;
        }
    }

    static constexpr int kFree = 0, kRect = 1, kCopy = 2, kPaste = 3, kAll = 4, kNone = 5, kLean = 6, kWand = 7, kFill = 8, kErase = 9, kInvert = 10, kFlipH = 11, kFlipV = 12, kPickedCount = 13;
    void drawPicked(Painter& g, const app::Session& S, const Layout& L) const {
        if (L.picked.w <= 0.f) return;
        card(g, L.picked, dp(theme::kPanel));
        for (const Zone& z : L.zones) {
            if (z.hit.b != Btn::Picked) continue;
            const Box& b = z.box;
            const bool on = z.hit.frame == (S.lassoWand ? kWand : S.lassoRect ? kRect : kFree) || (z.hit.frame == kLean && S.lassoLean);
            g.rrect(b, dp(theme::kKey), on ? theme::kAccent : theme::kTint);
            if (down_ == z.hit && !dragging_) g.rrect(b, dp(theme::kKey), theme::kPress);
            static constexpr Sign kSigns[kPickedCount] = {Sign::Lasso, Sign::Rect, Sign::Copy, Sign::Paste, Sign::All, Sign::None_, Sign::Lean, Sign::Wand, Sign::Bucket, Sign::Trash, Sign::Invert, Sign::FlipH, Sign::FlipV};
            sign(g, kSigns[z.hit.frame], b, dp(16), on ? theme::kDark : theme::kInk);
        }
        if (L.loose.h <= 0.f) return;
        card(g, L.loose, dp(theme::kPanel));
        const Box r = looseRail(L.loose);
        const float y = r.y + r.h * (1.f - S.wandLoose);
        g.capsule(r.x, r.y, r.x, r.y + r.h, dp(4), theme::kTint);
        g.capsule(r.x, y, r.x, r.y + r.h, dp(4), theme::kAccent);
        g.circle(r.x, y, dp(8), theme::kInk);
    }

    /** As ações dos frames: cada uma é um botão solto, com o desenho e o nome por baixo. */
    void drawFrameActs(Painter& g, app::Session& S, const Layout& L) {
        for (const Zone& z : L.zones) {
            if (z.hit.b != Btn::Item) continue;
            const Box b{z.box.x + dp(2), z.box.y, z.box.w - dp(4), z.box.h};
            const bool off = (z.hit.frame == frames::PasteLeft || z.hit.frame == frames::PasteRight) && !S.hasFrames();
            const uint32_t tint = off ? theme::kDim : theme::kInk;
            const char* const n = itemName(S, z.hit.frame);
            card(g, b, dp(theme::kKey));
            if (down_ == z.hit && !dragging_) g.rrect(b, dp(theme::kKey), theme::kTintOn);
            sign(g, itemSign(z.hit.frame), Box{b.x, b.y + dp(4), b.w, dp(22)}, dp(20), tint);
            g.text(font_, n, b.x + (b.w - font_.width(n, dp(9.5f))) * 0.5f, b.y + dp(37), dp(9.5f), tint);
        }
    }

    void drawPopup(Painter& g, app::Session& S, const Layout& L) {
        const Box& M = L.popup;
        if (popup_ == Popup::FrameMenu) { drawFrameActs(g, S, L); return; }
        card(g, M, dp(theme::kPanel));
        if (popup_ == Popup::Library) { drawLibrary(g, S, M); return; }
        if (popup_ == Popup::Tune) { drawTuning(g, S, M); return; }
        if (popup_ == Popup::LayerStyle) { drawStyle(g, S, M); return; }
        if (popup_ == Popup::LayerMode) { drawModes(g, S, M); return; }
        if (popup_ == Popup::Photos) { drawPhotos(g, M); return; }
        if (popup_ == Popup::Zip && forWorld_ && !own_.empty()) {
            g.text(font_, tr("As tuas cenas 3D"), M.x + dp(14), M.y + dp(23), dp(theme::kText), theme::kSoft);
            for (int i = 0; i < std::min(kOwn, static_cast<int>(own_.size())); ++i) {
                const Box b = ownBox(M, i);
                if (!ownMore(i) && ownAt(i) >= own_.size()) continue;
                g.rrect(b, dp(theme::kKey), theme::kTint);
                g.clip(b.inset(dp(6)));
                g.text(font_, ownMore(i) ? tr("Mais…") : own_[ownAt(i)].second.c_str(), b.x + dp(10), b.y + b.h * 0.5f + dp(theme::kText) * 0.36f, dp(theme::kText), ownMore(i) ? theme::kSoft : theme::kStrong);
                g.unclip();
            }
            g.rrect(zipFiles(M), dp(theme::kKey), theme::kBlue);
            const Box f = zipFiles(M);
            const char* open = tr("Abrir os ficheiros");
            g.text(font_, open, f.x + (f.w - font_.width(open, dp(13))) * 0.5f, f.y + f.h * 0.5f + dp(4.7f), dp(13), theme::kWhite);
            return;
        }
        if (popup_ == Popup::Zip) { album_.drawHelp(g, M, forWorld_); return; }
        if (popup_ == Popup::Film) { drawFilm(g, M); return; }
        if (popup_ == Popup::Export || popup_ == Popup::Exporting) { drawExport(g, S, M); return; }
        if (popup_ == Popup::Rename) { drawRename(g, M); return; }
        if (popup_ == Popup::Sound) { drawSoundMenu(g, S, M); return; }
        if (popup_ == Popup::Sounds) { drawSongs(g, M); return; }
        if (popup_ == Popup::Hearing) { drawHearing(g, M); return; }
        if (popup_ == Popup::Voice) { drawVoice(g, S, M); return; }
        if (popup_ == Popup::Colors) { drawColors(g, S, L); return; }
        if (popup_ == Popup::Dropper) { drawDropper(g, S, L); return; }
        const float ts = dp(13);
        if (popup_ == Popup::LayerProps) drawTime(g, S, M);
        if (popup_ == Popup::Main) for (const int i : {3, 4}) { const float y = std::round(mainRow(M, i).y - dp(4.5f)); g.rrect(Box{M.x + dp(12), y, M.w - dp(24), dp(1)}, 0.f, theme::kTintOn); }
        for (const Zone& z : L.zones) {
            if (popup_ == Popup::Onion && z.hit.b == Btn::Item) {
                if (z.hit.frame == 0) {  // interruptor
                    const float cy = z.box.y + z.box.h * 0.5f, x = z.box.x + dp(6);
                    g.rrect(Box{x, cy - dp(10), dp(38), dp(20)}, dp(10), S.onion ? theme::kBlue : theme::kOutline);
                    g.circle(x + (S.onion ? dp(28) : dp(10)), cy, dp(8), theme::kWhite);
                    g.text(font_, tr("Onion skin"), x + dp(48), cy + ts * 0.36f, ts, theme::kInk);
                } else {
                    g.rrect(z.box, dp(theme::kKey), theme::kBlue);
                    sign(g, Sign::Check, z.box, dp(18), theme::kWhite);
                }
            } else if (popup_ == Popup::Onion && z.hit.b == Btn::Slider) {
                const int v = z.hit.layer == 0 ? S.onionBefore : S.onionAfter;
                const uint32_t tint = z.hit.layer == 0 ? 0xFFFF5C7Au : 0xFF3DD9A0u;
                char num[8];
                std::snprintf(num, sizeof num, "%d", v);
                g.text(font_, z.hit.layer == 0 ? tr("Antes") : tr("Depois"), M.x + dp(14), z.box.y - dp(4), dp(11), tint);
                g.text(font_, num, M.x + M.w - dp(20), z.box.y - dp(4), dp(12), theme::kInk);
                const float x0 = M.x + dp(24), x1 = M.x + M.w - dp(24), cy = z.box.y + z.box.h * 0.5f;
                const float kx = x0 + (x1 - x0) * v / 3.f;
                g.line(x0, cy, x1, cy, dp(4), theme::kOutline);
                if (v > 0) g.line(x0, cy, kx, cy, dp(4), tint);
                for (int i = 0; i <= 3; ++i) g.circle(x0 + (x1 - x0) * i / 3.f, cy, dp(2.5f), theme::kInk);
                g.circle(kx, cy, dp(9), theme::kInk);
            } else if (z.hit.b == Btn::Item) {
                const bool layers = popup_ == Popup::LayerMenu || popup_ == Popup::LayerProps;  // só nomes, por pedido do dono
                const bool words = popup_ == Popup::Main, dead = popup_ == Popup::LayerProps && z.hit.frame == 4 && S.layerCount() < 2;
                const uint32_t c = dead ? theme::kDim : theme::kInk;
                if (down_ == z.hit && !dragging_) g.rrect(z.box, dp(theme::kKey), theme::kTintOn);
                if (layers) {
                    g.text(font_, itemName(S, z.hit.frame), z.box.x + dp(8), z.box.y + z.box.h * 0.5f + ts * 0.36f, ts, c);
                    if (popup_ == Popup::LayerMenu ? z.hit.frame == kLayerVoice : z.hit.frame == kPropBones || z.hit.frame == kPropNet) mark(g, z.box);
                    continue;
                }
                const Box at = words ? Box{z.box.x + dp(4), z.box.y, dp(28), z.box.h} : z.box;
                sign(g, itemSign(z.hit.frame), at, dp(words ? 16 : 18), c);
                if (words && z.hit.frame == 3 && S.field().shown) sign(g, Sign::Check, Box{z.box.x + z.box.w - dp(30), z.box.y, dp(28), z.box.h}, dp(16), theme::kAccent);
                if (words) g.text(font_, itemName(S, z.hit.frame), z.box.x + dp(38), z.box.y + z.box.h * 0.5f + ts * 0.36f, ts, c);
            } else if (z.hit.b == Btn::SizeStep) {
                cellBg(g, z.box, Btn::None);
                if (down_ == z.hit) g.rrect(z.box, dp(theme::kKey), theme::kPress);
                const float cx = z.box.x + z.box.w * 0.5f, cy = z.box.y + z.box.h * 0.5f;
                g.line(cx - dp(5), cy, cx + dp(5), cy, dp(1.8f), theme::kInk);
                if (z.hit.frame) { g.line(cx, cy - dp(5), cx, cy + dp(5), dp(1.8f), theme::kInk); continue; }
                char n[16];
                const float v = S.tool == app::Tool::Eraser ? S.eraserWidth : S.width;
                std::snprintf(n, sizeof n, v < 100.f ? "%.1f" : "%.0f", static_cast<double>(v));
                g.text(font_, n, (z.box.x + z.box.w + M.x + M.w - dp(48) - font_.width(n, dp(14))) * 0.5f, cy + dp(5), dp(14), theme::kStrong);
            } else if (z.hit.b == Btn::DrawMode) {
                if (!z.hit.frame) g.rrect(Box{z.box.x, z.box.y, z.box.w * 3.f, z.box.h}, dp(theme::kKey), theme::kTint);
                const bool on = S.drawMode == z.hit.frame;
                const char* const name = tr(tuning::kModes[z.hit.frame]);
                const float note = dp(theme::kNote);
                if (on) g.rrect(z.box.inset(dp(2)), dp(theme::kKey - 1.5f), theme::kAccent);
                g.text(font_, name, z.box.x + (z.box.w - font_.width(name, note)) * 0.5f, z.box.y + z.box.h * 0.5f + note * 0.36f, note, on ? theme::kDark : theme::kInk);
            } else if (z.hit.b == Btn::Advanced) {
                cellBg(g, z.box, Btn::Advanced);
                g.text(font_, tr("Avançadas"), z.box.x + (z.box.w - font_.width(tr("Avançadas"), ts)) * 0.5f, z.box.y + z.box.h * 0.5f + ts * 0.36f, ts, theme::kStrong);
            } else if (z.hit.b == Btn::OpenLibrary) {  // o pincel escolhido: tocar abre a biblioteca
                cellBg(g, z.box, Btn::OpenLibrary);
                const float cx = z.box.x + z.box.w - dp(14), cy = z.box.y + z.box.h * 0.5f;
                g.text(font_, ellipsize(brushName(S), ts, z.box.w - dp(38)), z.box.x + dp(10), cy + ts * 0.36f, ts, theme::kStrong);
                g.line(cx - dp(3), cy - dp(5), cx + dp(2), cy, dp(1.8f), theme::kAccent);
                g.line(cx + dp(2), cy, cx - dp(3), cy + dp(5), dp(1.8f), theme::kAccent);
            } else if (z.hit.b == Btn::Slider) {
                const bool er = S.tool == app::Tool::Eraser;
                const bool size = z.hit.layer == 0;
                const bool ofLayer = z.hit.layer == 2;
                const int what = z.hit.layer;
                const float v = ofLayer ? static_cast<float>(S.project()->doc.layers[static_cast<size_t>(S.layer())].opacity) / 100.f : size ? (er ? S.eraserWidth : S.width) :
                                what == kEven ? S.smoothing : what == kRope ? S.stabilizer : er ? S.eraserOpacity : S.opacity;
                char buf[48];
                if (size) buf[0] = 0;  // o número está entre o menos e o mais
                else if (what == kRope) std::snprintf(buf, sizeof buf, "%d px", static_cast<int>(std::lround(v * 40.f)));
                else std::snprintf(buf, sizeof buf, "%d%%", static_cast<int>(std::lround(v * 100.f)));
                const float note = dp(theme::kNote), pad = dp(12), over = z.box.y - dp(ofLayer ? 2 : 1);
                g.text(font_, size ? tr("Tamanho") : what == kEven ? tr("Suavização") : what == kRope ? tr("Corda") : tr("Opacidade"), ofLayer ? M.x + pad : z.box.x + pad, over, note, theme::kAccent);
                g.text(font_, buf, z.box.x + z.box.w - dp(ofLayer ? 6 : 12) - font_.width(buf, note), over, note, theme::kAccent);
                const float x0 = ofLayer ? M.x + dp(20) : z.box.x + dp(12), x1 = ofLayer ? M.x + dp(kProps) - dp(20) : z.box.x + z.box.w - dp(12), cy = z.box.y + z.box.h * 0.5f;
                const float u = std::max(0.f, std::min(1.f, size ? std::log(v / kMinSize) / std::log(kMaxSize / kMinSize) : v));
                g.line(x0, cy, x1, cy, dp(4), theme::kOutline);
                g.line(x0, cy, x0 + (x1 - x0) * u, cy, dp(4), theme::kBlue);
                g.circle(x0 + (x1 - x0) * u, cy, dp(9), theme::kInk);
            }
        }
    }

    font::Font font_;
    MaskCache masks_;
    int w_ = 0, h_ = 0;
    float insetTop_ = 0.f, insetBottom_ = 0.f;
    float scroll_ = 0.f;
    bool rolling_ = false, heeding_ = false;  // a fita anda com o dedo, ou com o balanço; [heeding_]: e ouve-se
    double spot_ = 0;          // onde está a marca, em frames
    float speed_ = 0.f;
    int64_t rolledT_ = 0;
    float holdBarX_ = 0.f;  // onde estava a barra quando se pegou na pega
    int ptr2_ = -1;  // segundo dedo na linha do tempo (esticar/comprimir)
    float x2_ = 0.f, pinchSpan_ = 1.f, pinchCell_ = kCellDefault, pinchFrame_ = 0.f;
    float vpos_ = 0.f, vgoal_ = 0.f, vspeed_ = 0.f;  // lista de camadas: onde está (píxeis), para onde vai e a que velocidade
    bool settling_ = false;
    int64_t lifted_ = -1;          // camada na mão (id)
    bool stay_ = false;            // largou-se agora um som: a fita fica onde está
    float grab_ = 0.f;             // onde o dedo a agarrou
    bool carried_ = false;         // já andou o bastante para mudar de lugar
    std::map<int64_t, float> glide_;  // linha de cada camada enquanto se arruma
    int64_t tickT_ = 0, moveT_ = 0;
    ColorTab colorTab_ = ColorTab::Harmony;
    float holdX_ = 0.f, holdY_ = 0.f;  // do dedo ao centro da bola que agarrou
    int discN_ = 0, discV_ = -1;
    std::vector<uint32_t> disc_, lit_;
    colors::Hsv hsv_;              // a cor da roda (um cinzento não guarda a matiz na cor)
    bool picking_ = false, onRing_ = false;
    uint32_t before_ = 0xFF111111u, pickFrom_ = 0xFF111111u;  // a cor ao abrir o painel; a do início do toque
    float paletteScroll_ = 0.f;
    std::vector<uint32_t> ring_;
    int ringN_ = 0;
    std::vector<uint8_t> shade_;
    static constexpr int kMainCount = 5, kMainOut = 3, kLayerCount = 6, kLayerSound = 2, kLayerVoice = kLayerCount;
    /** A última linha só existe quando o filme tem cenários 3D. */
    static int layerRows(const app::Session& S) { return S.isOpen() && S.backdrop.any(S.document()) ? kLayerCount : kLayerCount - 1; }
    bool leaving_ = false;
    typing::Field name_;             // o nome que se está a escrever
    int seenFrame_ = -1, seenLength_ = -1, seenLayer_ = -1, seenLayers_ = -1;
    bool expanded_ = false;
    Popup popup_ = Popup::None;
    int ptr_ = -1;
    Hit down_;
    static constexpr int64_t kTwiceMs = 320;
    static constexpr int kEven = 3, kRope = 4;                     // a suavização e a corda
    static constexpr int kPenSliders[4] = {0, 1, kEven, kRope};    // as configurações do pincel: o tamanho e a opacidade à esquerda
    int64_t downT_ = 0, lastTapT_ = 0, toastUntil_ = 0;
    Btn lastTap_ = Btn::None;
    bool dragging_ = false, longDone_ = false;
    float dx0_ = 0, dy0_ = 0, lx_ = 0, ly_ = 0, acc_ = 0;
    std::string toast_;
    dropper::Dropper dropper_;
    thumbs::Thumbs thumbs_;
    int category_ = library::INK;
    LibraryTab tab_ = LibraryTab::All;
    typing::Field find_;
    float keyboard_ = 0.f;
    bool keys_ = false;  // a escrever na pesquisa
    float catScroll_ = 0.f, listScroll_ = 0.f, budget_ = 0.f;
    std::map<std::string, float> sizes_;  // última espessura de cada pincel
    std::map<int, raster::Mask> samples_;
    struct Example { std::string id; float width = 0.f; int w = 0; bool eraser = false, stale = true; raster::Mask mask; };
    Example example_;     // a amostra das definições avançadas
    int tuneTab_ = tune::Ends;
    int sampleW_ = 0, sampleH_ = 0;
    bool pending_ = false;
};

}  // namespace studio::ui
