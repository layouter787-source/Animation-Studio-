// As lições dos tutoriais: o que cada uma diz, que botão marca, que gesto mostra e quando se dá o passo por feito.
// Todas as ferramentas da app têm aqui uma. Quem as conduz é o studio_learn.hpp; o studio_learn_test faz todas, do princípio ao fim.
#pragma once
#include <cmath>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "studio_retouch.hpp"
#include "studio_bones.hpp"
#include "studio_glyphs.hpp"
#include "studio_pro.hpp"
#include "studio_signs.hpp"

namespace studio::learn {

using ui::Sign;
using ui::Tool;

/** Os botões que uma lição pode marcar. */
enum class Spot : int {
    None, Brush, Eraser, Lasso, Swatch, Fit, More, AddLayer, AddSound, Voice, VoiceGo, SoundMouth, MouthPick, Between, BetweenMore, BetweenMake, Layer, Effects, Motion, Bones, Clip, AddFrame, Play, Hold, Menu, Export, Wand, AreaFill,
    Studio, FilmAdd, FilmList, FilmRow, FilmPlay, FilmBack, FilmCamera, FilmRecord, FilmDone, FilmSpeed, FilmPunch, FilmBeats, FilmPiece, FilmDepth, FilmFilter, FilmLook, FilmSwap, FilmSlider, FilmEffects, FilmShelf, FilmStamp, FilmRun, FilmEnliven, FilmLeave, FilmCrop, FilmCorner, FilmMask, FilmRound, FilmShape, FilmCurves, FilmGraph, FilmChannel, FilmBlend, FilmFreeze, FilmCoat, FilmFigure, FilmHeart, FilmNeon, FilmStyles, FilmShadow, FilmRise, FilmSink, FilmFold, FilmDot, FilmMark, FilmKeep, MoveNext, MoveKey, MovePlay, MoveDone,
    // a barra e o painel
    Prev, Next, Undo, Redo, Camera, Reference, Cell, Chosen, Strip, BarTab, PanelTab, Expand, LayerGrip,
    // pincéis e cores
    Category, TabRecent, TabMine, KeepBrush, MyBrush, PenOpacity, PenEven, PenRope, ModeInside, ModeBehind, Advanced, TuneTab, TuneSlider, TuneReset,
    ColorHarmony, ColorHsb, ColorRgb, ColorPalettes, ColorSlider, ColorBack, ColorKeep, ColorDrop,
    // o laço
    RectPick, CopyPick, PastePick, AllPick, NonePick, LeanPick, FlipAcross, FlipDown, AreaErase, AreaInvert, Loose,
    // camadas
    AddScenery, OnionMenu, DropperMenu, World3D, SolidCell, LayerName, LayerHide, LayerTwin, LayerErase, LayerOpacity, LoopOn, LoopMore, LoopEnd, Keep, NameDone,
    Blend, BlendMode, LockAlpha, Pixels, Glow, GlowSize, GlowInk, OnionOn, OnionBefore, OnionAfter, OnionDone, DropperSlider, DropperDone,
    // frames, menu e som
    FrameTwice, FrameCopy, FramePaste, FrameNew, FrameErase, FrameMany, Import, ImportZip, Guides, ExportGif, ExportPng, ExportClear,
    SoundClip, SoundMute, SoundVolume, SoundFade, SoundFollow, SoundSplit, SoundTwin, SoundErase,
    // movimento
    MovePrev, MoveCurve, MoveEase, MoveFade, MoveSlider, RigGo, RigFK, RigPin, RigMirror, RigTie, RigAuto, Mesh, NetAuto, NetLoop, NetCut, NetReady, NetSmudge, NetBloat, NetHold, NetRestore,
    // Studio
    FilmRuler, FilmOther, FilmMove, FilmCut, FilmTwice, FilmLift, FilmMany, FilmGroup, FilmTrash, FilmUndo, FilmPrev, FilmEase, FilmRhythm, FilmFade,
    FilmVolume, FilmReset, FilmEnd, FilmJoint, FilmPassage, FilmWords, FilmStyle, FilmFace, FilmInk, FilmTyped, FilmPicture, FilmSound, FilmWorld, FilmSeat,
    FilmVoice, FilmVocal, FilmMic, FilmFoley, DeskReady, DeskClean, DeskNoise, DeskPauses, DeskPad, DeskJoin, DeskOk,
    // as fotografias
    PhotoRetouch, PhotoVivid, PhotoOk, PhotoBefore, PhotoSlice, PhotoSquare, PhotoTurn, PhotoLean, PhotoEye, PhotoDown, PhotoOut,
    // o setor 3D
    SolidAdd, SolidShape, SolidArrow, SolidRound, SolidTurn, SolidFaces, SolidTop, SolidExtrude, SolidAmount, SolidDone, SolidColor, SolidInk, SolidWhole, SolidSoft, SolidLevel, SolidFit,
    SolidSculpt, SolidClay, SolidInvert, SolidEven, SolidSide, SolidSmooth, SolidMould, SolidDetail, SolidRemake,
    SolidEdges, SolidAll, SolidBevel, SolidMore, SolidFilm, SolidNeedle, SolidPlay, SolidLens, SolidDesk, SolidTab, SolidFabric, SolidGear, SolidLight, SolidSend, SolidMood, SolidSky, SolidForge, SolidTwist, SolidChain, SolidShelf, SolidSkin, SolidTrim, SolidPicture, SolidArt, SolidCast, SolidKnob
};
/** O gesto que o dedo animado mostra. Os sítios são na folha, de 0 a 1. */
enum class Show : int { None, Press, Twice, Draw, Two, Three, Spread, Fill, Pull, Still, Back, Down, Carry };  // Pull, Back, Down: arrastar o botão para a direita, a esquerda, baixo; Carry: segurar e levar
/** Com que começa a folha. */
enum class Paper : int {
    Blank, Shapes, Ball,
    Walk, Long,        // uma bola a andar em 4 frames; o mesmo, com 6 frames para cada desenho
    Tune, Talk,        // e com uma música; ou com uma voz
    Face,              // uma cara
    Puppet, Parts,     // um boneco com ossos, pronto a mexer; e um com cada parte na sua camada, no modo Boneco
    Photo,             // uma fotografia, no setor delas
    Film, Edit, Voiced, Room,  // no Studio, com essa animação; no editor de vídeo; aí com uma voz na fita; e com um cenário 3D
    Solid, SolidCube, SolidBall, SolidArt   // uma cena 3D vazia; e com um cubo, ou uma esfera, já escolhidos; e com um cubo ao pé de um quadro com uma imagem
};

/** O que se passa na app, num instante. */
struct Now {
    int ink = 0, rubbed = 0, fills = 0;  // no desenho do frame atual
    int bones = 0;       // na camada ativa
    bool building = false;  // a pô-los
    int rigging = 0, bone = -1;            // o que o dedo faz nas pontas; o osso escolhido
    bool pinned = false, tying = false;    // com a ponta presa; a ligar ossos às camadas
    uint64_t stance = 0;                   // como estão os ossos, ou a malha
    bool meshing = false, knitting = false; int kneader = 0, knitter = 0, knots = 0, snips = 0, stuck = 0;  // na malha; o pincel dela; os pontos presos
    int between = 0, drawings = 0;  // quantos do meio se vão fazer; os desenhos que há
    int mouth = -1;         // a boca que se vê na camada que fala
    bool voicing = false, recording = false;  // com a tira da voz aberta; a gravar
    int layers = 0, frames = 0, frame = 0, keys = 0, sounds = 0, pieces = 0, drops = 0;
    size_t picked = 0;
    uint64_t placed = 0;
    float zoom = 1.f, width = 0.f;
    uint32_t color = 0;
    std::string brush;
    bool pen = false, eraser = false, lasso = false, wand = false, area = false, playing = false, moving = false, film = false, touching = false, styled = false;
    bool library = false, settings = false, colors = false, layerMenu = false, props = false, effects = false, menu = false, exporting = false;
    bool armed = false, deep = false;  // no Studio: pronto a gravar o gesto; a escolher a distância
    int tinting = 0, look = 0, strength = 100, light = 0;  // a dar cor (1 filtros, 2 ajustes, 3 efeitos), e a do pedaço escolhido
    int darkroom = 0, retouch = -1, hidden = 0, order = 0; bool dabbed = false, sliced = false, developed = false;  // nas fotografias: 1 a retocar, 2 a cortar; a ferramenta; as camadas escondidas, e em que lugar está a escolhida
    int figure = -1, stretch = 0, inked = 0, halo = -1, shade = -1;  // o aspeto do texto ou da forma
    bool beats = false;
    int desk = 0, treated = 0;  // a mesa de som: 1 a voz, 2 os efeitos sonoros; e a receita da voz do pedaço, num número só
    int ramp = 0, speed = 0;                                // a curva de velocidade, e a média dela
    int folds = 0; float fold = 0.f;                        // a dobra: os keyframes, e a forma num número
    int64_t rise = 0, sink = 0;                             // quanto o som leva a entrar e a sair
    int come = 0, go = 0;                                   // como ele entra e sai
    int worn = 0, force = 0, stamps = 0;                    // quantos efeitos ele tem, a força do primeiro e os keyframes dele
    bool cropped = false, frozen = false; int mask = 0, blend = 0, channel = 0, coats = 0; float maskAt = 0.f, bends = 0.f;  // o recorte, a máscara, a mistura e as curvas dele
    int depth = 0;
    int pressed = 0, carried = 0;      // quantas vezes se tocou no botão marcado; e se largaram frames levados na mão
    int layer = 0, clips = 0, chosen = 0, lanes = 0;  // a camada ativa, os pedaços de som, os frames escolhidos, as faixas do filme
    int64_t needle = 0;
    uint64_t posed = 0;                // como está o pedaço escolhido do filme
    float cell = 0.f;                  // a largura de um frame na fita
    struct { int things = 0, mode = 0, picked = 0, panel = 0, brush = 0, even = 0; bool ready = false; float turn = 0, far = 0; uint64_t revision = 0; int frame = 0, keys = 0, sights = 0; bool playing = false, through = false; } solid;  // na cena 3D
    bool frameMenu = false, soundMenu = false, naming = false, easing = false, zip = false, writing = false, written = false, bottom = false, right = false;
};

/** É uma lição do setor de modelar? */
inline bool solid(Paper p) { return p == Paper::Solid || p == Paper::SolidCube || p == Paper::SolidBall || p == Paper::SolidArt; }

struct Step {
    const char* text;
    Spot spot = Spot::None;
    Show show = Show::None;
    std::vector<float> way;                                  // por onde passa o dedo
    std::function<bool(const Now& from, const Now& now)> done;  // [from]: como estava quando o passo começou
};
struct Lesson {
    const char* id;
    const char* name;
    const char* about;
    Tool icon;
    Sign sign;       // em vez do ícone, se [signed_]
    bool signed_;
    Paper paper;
    std::vector<Step> steps;
};

namespace detail {
inline std::vector<float> wave() { std::vector<float> w; for (int i = 0; i <= 24; ++i) { const float u = static_cast<float>(i) / 24.f; w.push_back(0.25f + 0.5f * u); w.push_back(0.5f - 0.13f * std::sin(u * 6.28f)); } return w; }
inline std::vector<float> ring(float x, float y, float rx, float ry) { std::vector<float> w; for (int i = 0; i <= 32; ++i) { const float a = static_cast<float>(i) * 6.2831853f / 32.f; w.push_back(x + rx * std::cos(a)); w.push_back(y + ry * std::sin(a)); } return w; }
/** Tocou-se no botão marcado (e já se levantou o dedo). */
inline bool did(const Now& a, const Now& b) { return !b.touching && b.pressed > a.pressed; }
inline bool drew(const Now& a, const Now& b) { return b.ink > a.ink; }
}  // namespace detail

/** O boneco das folhas de treino (na app cada um põe os seus ossos): a bacia é a raiz, e dela saem o tronco e as duas pernas. */
inline bones::Rig dummy(float x0, float y0, float x1, float y1) {
    const float h = std::max(40.f, y1 - y0), cx = (x0 + x1) * 0.5f, side = std::max(h * 0.14f, std::min(h * 0.5f, (x1 - x0) * 0.5f));
    bones::Rig r;
    const auto X = [&](float u) { return cx + u * h; };
    const auto Y = [&](float v) { return y0 + v * h; };
    const int hip = bones::add(r, -1, X(0), Y(0.52f), X(0), Y(0.57f));
    const int waist = bones::add(r, hip, X(0), Y(0.52f), X(0), Y(0.36f)), chest = bones::add(r, waist, X(0), Y(0.36f), X(0), Y(0.2f));
    bones::add(r, chest, X(0), Y(0.2f), X(0), Y(0.02f));
    for (const float s : {-1.f, 1.f}) {
        const float hand = cx + s * side * 0.95f, arm = cx + s * h * 0.09f;
        const int up = bones::add(r, chest, arm, Y(0.23f), arm + (hand - arm) * 0.5f, Y(0.385f)), low = bones::add(r, up, arm + (hand - arm) * 0.5f, Y(0.385f), arm + (hand - arm) * 0.86f, Y(0.52f));
        bones::add(r, low, arm + (hand - arm) * 0.86f, Y(0.52f), hand, Y(0.58f));
    }
    for (const float s : {-1.f, 1.f}) {
        const int thigh = bones::add(r, hip, X(s * 0.055f), Y(0.55f), X(s * 0.075f), Y(0.755f)), shin = bones::add(r, thigh, X(s * 0.075f), Y(0.755f), X(s * 0.07f), Y(0.95f));
        bones::add(r, shin, X(s * 0.07f), Y(0.95f), X(s * 0.13f), Y(0.985f));
    }
    return r;
}
inline const std::vector<Lesson>& lessons() {
    using N = const Now&;
    using detail::ring;
    using detail::wave;
    using detail::did;
    using detail::drew;
    using P = Spot;
    constexpr Show Tap = Show::Press;
    static const std::vector<Lesson> all = {
        {"passos", "Primeiros passos", "Desenhar e desfazer", Tool::Fit, Sign::Check, false, Paper::Blank, {
            {"Desenha qualquer coisa na folha, com o dedo.", Spot::None, Show::Draw, wave(), [](N a, N b) { return b.ink > a.ink; }},
            {"Enganaste-te? Toca com 2 dedos ao mesmo tempo para desfazer.", Spot::None, Show::Two, {0.5f, 0.5f}, [](N a, N b) { return b.ink < a.ink; }},
            {"Com 3 dedos ao mesmo tempo, volta o que desfizeste.", Spot::None, Show::Three, {0.5f, 0.5f}, [](N a, N b) { return b.ink > a.ink; }},
            {"Afasta 2 dedos na folha para ver mais de perto.", Spot::None, Show::Spread, {0.5f, 0.5f}, [](N a, N b) { return !b.touching && b.zoom > a.zoom * 1.12f; }},
            {"Toca aqui para voltares a ver a folha toda.", Spot::Fit, Show::Press, {}, [](N a, N b) { return b.zoom < a.zoom * 0.95f; }},
        }},
        {"pinceis", "Pincéis", "Escolher e mudar o tamanho", Tool::Brush, Sign::Check, false, Paper::Blank, {
            {"Este é o teu pincel. Toca nele para veres todos.", Spot::Brush, Show::Press, {}, [](N, N b) { return b.library; }},
            {"Desliza a lista e toca no pincel de que gostares.", Spot::None, Show::None, {}, [](N a, N b) { return !b.library || b.brush != a.brush; }},
            {"Experimenta-o: desenha na folha.", Spot::None, Show::Draw, wave(), [](N a, N b) { return b.ink > a.ink; }},
            {"Agora toca 2 vezes seguidas no pincel, para o mudares.", Spot::Brush, Show::Twice, {}, [](N, N b) { return b.settings; }},
            {"Arrasta o tamanho até ficar como queres.", Spot::None, Show::None, {}, [](N a, N b) { return !b.touching && b.width != a.width; }},
            {"Toca fora para fechar e desenha outra vez. Nota-se a diferença?", Spot::None, Show::Draw, wave(), [](N a, N b) { return b.ink > a.ink; }},
        }},
        {"biblioteca", "Biblioteca de pincéis", "Famílias, recentes e guardados", Tool::Brush, Sign::Check, false, Paper::Blank, {
            {"Toca no pincel já escolhido: abre-se a biblioteca.", P::Brush, Tap, {}, [](N, N b) { return b.library; }},
            {"À esquerda estão as famílias. Toca numa; a lupa procura pelo nome.", P::Category, Tap, {}, did},
            {"Aqui ficam os últimos que usaste.", P::TabRecent, Tap, {}, did},
            {"E aqui os que guardares, já com o tamanho de que gostas.", P::TabMine, Tap, {}, did},
            {"Guarda o pincel que tens agora.", P::KeepBrush, Tap, {}, did},
            {"Ficou guardado. Toca nele sempre que o quiseres.", P::MyBrush, Tap, {}, [](N, N b) { return !b.library; }},
        }},
        {"afinar", "Afinar o pincel", "Opacidade, mão firme e avançadas", Tool::Brush, Sign::Check, false, Paper::Blank, {
            {"Toca 2 vezes seguidas no pincel.", P::Brush, Show::Twice, {}, [](N, N b) { return b.settings; }},
            {"Puxa a opacidade para trás: o traço fica mais transparente.", P::PenOpacity, Show::Back, {}, did},
            {"A suavização tira o tremor da mão.", P::PenEven, Show::Pull, {}, did},
            {"A corda puxa o traço atrás do dedo: boa para curvas lentas.", P::PenRope, Show::Pull, {}, did},
            {"Há mais para mexer nas avançadas. Abre-as.", P::Advanced, Tap, {}, did},
            {"Cada separador trata de uma parte do pincel. Toca neste.", P::TuneTab, Tap, {}, did},
            {"Puxa e olha para a amostra: muda logo.", P::TuneSlider, Show::Pull, {}, did},
            {"Não gostaste? Isto põe o pincel como era.", P::TuneReset, Tap, {}, did},
            {"Toca fora para fechar e desenha.", P::None, Show::Draw, wave(), drew},
        }},
        {"dentro", "Dentro e por trás", "Pintar sem sair das linhas", Tool::Brush, Sign::Check, false, Paper::Shapes, {
            {"Toca 2 vezes seguidas no pincel.", P::Brush, Show::Twice, {}, [](N, N b) { return b.settings; }},
            {"Escolhe \"Dentro\": só pinta onde já há desenho.", P::ModeInside, Tap, {}, did},
            {"Toca fora e risca por cima dos desenhos. Fora deles não pinta.", P::None, Show::Draw, {0.2f, 0.3f, 0.45f, 0.4f, 0.78f, 0.36f}, drew},
            {"Outra vez 2 toques no pincel.", P::Brush, Show::Twice, {}, [](N, N b) { return b.settings; }},
            {"Agora \"Por trás\": pinta por baixo do que já lá está.", P::ModeBehind, Tap, {}, did},
            {"Risca outra vez por cima: o traço passa por trás.", P::None, Show::Draw, {0.2f, 0.6f, 0.45f, 0.52f, 0.78f, 0.66f}, drew},
        }},
        {"cores", "Cores e balde", "Escolher e encher", Tool::Swatch, Sign::Check, false, Paper::Blank, {
            {"Esta é a tua cor. Toca nela.", Spot::Swatch, Show::Press, {}, [](N, N b) { return b.colors; }},
            {"Arrasta na roda até encontrares uma cor bonita.", Spot::None, Show::None, {}, [](N a, N b) { return !b.touching && b.color != a.color; }},
            {"Toca fora para fechar. Depois desenha uma bola bem fechada.", Spot::None, Show::Draw, ring(0.5f, 0.52f, 0.12f, 0.2f), [](N a, N b) { return b.ink > a.ink; }},
            {"Arrasta a cor até ao meio da bola e larga: fica cheia.", Spot::Swatch, Show::Fill, {0.5f, 0.52f}, [](N a, N b) { return b.fills > a.fills; }},
            {"Para apanhares uma cor da folha, segura o dedo parado 2 segundos em cima dela e larga.", Spot::None, Show::Still, {0.5f, 0.52f}, [](N a, N b) { return b.drops > a.drops; }},
        }},
        {"paletas", "Harmonia e paletas", "Cores que combinam", Tool::Swatch, Sign::Check, false, Paper::Blank, {
            {"Toca na tua cor.", P::Swatch, Tap, {}, [](N, N b) { return b.colors; }},
            {"A harmonia mostra as cores que combinam com a tua.", P::ColorHarmony, Tap, {}, did},
            {"Aqui mudas a cor, a força e o brilho, um de cada vez.", P::ColorHsb, Tap, {}, did},
            {"E aqui o vermelho, o verde e o azul.", P::ColorRgb, Tap, {}, did},
            {"Puxa para mudares a cor.", P::ColorSlider, Show::Pull, {}, did},
            {"Esta metade é a cor de antes. Toca para voltares a ela.", P::ColorBack, Tap, {}, did},
            {"As paletas trazem cores já escolhidas.", P::ColorPalettes, Tap, {}, did},
            {"Guarda aqui a tua cor, para a teres sempre à mão.", P::ColorKeep, Tap, {}, did},
            {"Toca numa cor da paleta para a usares.", P::ColorDrop, Tap, {}, [](N, N b) { return !b.colors; }},
        }},
        {"gotas", "Conta-gotas", "Quanto se segura até abrir", Tool::More, Sign::Check, false, Paper::Shapes, {
            {"O conta-gotas abre quando seguras o dedo na folha. Muda-se nos 3 pontos.", P::More, Tap, {}, [](N, N b) { return b.layerMenu; }},
            {"Escolhe \"Configurar conta-gotas\".", P::DropperMenu, Tap, {}, did},
            {"Puxa para trás: abre com menos tempo a segurar.", P::DropperSlider, Show::Back, {}, did},
            {"Está bom. Fecha.", P::DropperDone, Tap, {}, did},
            {"Experimenta: segura o dedo parado em cima do azul e larga.", P::None, Show::Still, {0.68f, 0.36f}, [](N a, N b) { return b.drops > a.drops; }},
        }},
        {"borracha", "Borracha", "Apagar só o que queres", Tool::Eraser, Sign::Check, false, Paper::Shapes, {
            {"Toca na borracha.", Spot::Eraser, Show::Press, {}, [](N, N b) { return b.eraser; }},
            {"Passa-a por cima de um dos desenhos.", Spot::None, Show::Draw, {0.22f, 0.4f, 0.3f, 0.5f, 0.38f, 0.62f}, [](N a, N b) { return b.rubbed > a.rubbed; }},
            {"Ela também tem tamanho: toca 2 vezes seguidas na borracha.", Spot::Eraser, Show::Twice, {}, [](N, N b) { return b.settings; }},
            {"Para voltares a desenhar, toca no pincel.", Spot::Brush, Show::Press, {}, [](N, N b) { return b.pen; }},
        }},
        {"laco", "Laço e varinha", "Escolher, mover e aumentar", Tool::Lasso, Sign::Check, false, Paper::Shapes, {
            {"Toca no laço.", Spot::Lasso, Show::Press, {}, [](N, N b) { return b.lasso; }},
            {"Dá a volta a um dos desenhos com o dedo.", Spot::None, Show::Draw, ring(0.3f, 0.52f, 0.15f, 0.27f), [](N, N b) { return b.picked > 0; }},
            {"Arrasta-o para outro sítio. Os cantos aumentam, a pega de cima roda.", Spot::None, Show::Draw, {0.3f, 0.52f, 0.42f, 0.44f}, [](N a, N b) { return !b.touching && b.placed != a.placed; }},
            {"Toca num sítio vazio para o largares.", Spot::None, Show::Press, {0.07f, 0.25f}, [](N, N b) { return b.picked == 0; }},
            {"Agora a varinha: marca uma área inteira com um toque. Toca nela.", Spot::Wand, Show::Press, {}, [](N, N b) { return b.wand; }},
            {"Toca num desenho, ou num espaço fechado por linhas: fica marcado.", Spot::None, Show::Press, {0.68f, 0.36f}, [](N, N b) { return b.area; }},
            {"Toca aqui para encheres a área com a tua cor.", Spot::AreaFill, Show::Press, {}, [](N a, N b) { return b.fills > a.fills; }},
        }},
        {"copiar", "Retângulo, copiar e colar", "Levar um desenho para outro frame", Tool::Lasso, Sign::Check, false, Paper::Shapes, {
            {"Toca no laço.", P::Lasso, Tap, {}, [](N, N b) { return b.lasso; }},
            {"O laço também escolhe em retângulo. Toca aqui.", P::RectPick, Tap, {}, did},
            {"Arrasta de um canto ao outro, à volta do desenho.", P::None, Show::Draw, {0.17f, 0.24f, 0.44f, 0.8f}, [](N, N b) { return b.picked > 0; }},
            {"Copia-o.", P::CopyPick, Tap, {}, did},
            {"Cria um frame novo.", P::AddFrame, Tap, {}, [](N a, N b) { return b.frames > a.frames; }},
            {"Cola-o aqui.", P::PastePick, Tap, {}, [](N, N b) { return b.picked > 0; }},
            {"Arrasta-o para onde quiseres.", P::None, Show::Draw, {0.3f, 0.52f, 0.5f, 0.52f}, [](N a, N b) { return !b.touching && b.placed != a.placed; }},
            {"Larga a seleção.", P::NonePick, Tap, {}, [](N, N b) { return b.picked == 0; }},
        }},
        {"espelhar", "Espelhar e perspetiva", "Virar e deformar", Tool::Lasso, Sign::Check, false, Paper::Shapes, {
            {"Toca no laço.", P::Lasso, Tap, {}, [](N, N b) { return b.lasso; }},
            {"Este botão escolhe tudo o que está no frame.", P::AllPick, Tap, {}, [](N, N b) { return b.picked > 0; }},
            {"Espelha para o lado.", P::FlipAcross, Tap, {}, did},
            {"E de cima para baixo.", P::FlipDown, Tap, {}, did},
            {"Liga a perspetiva: cada canto passa a mexer-se sozinho.", P::LeanPick, Tap, {}, did},
            {"Puxa um dos cantos.", P::None, Show::Draw, {0.783f, 0.69f, 0.88f, 0.78f}, [](N a, N b) { return !b.touching && b.placed != a.placed; }},
            {"Larga a seleção.", P::NonePick, Tap, {}, [](N, N b) { return b.picked == 0; }},
        }},
        {"varinha", "Varinha a fundo", "Semelhança, inverter e apagar", Tool::Lasso, Sign::Check, false, Paper::Shapes, {
            {"Toca no laço.", P::Lasso, Tap, {}, [](N, N b) { return b.lasso; }},
            {"Escolhe a varinha.", P::Wand, Tap, {}, [](N, N b) { return b.wand; }},
            {"Toca no azul.", P::None, Tap, {0.68f, 0.36f}, [](N, N b) { return b.area; }},
            {"A semelhança diz até onde a cor pode mudar. Puxa-a.", P::Loose, Show::Down, {}, did},
            {"Inverter marca tudo o resto, em vez do que tocaste.", P::AreaInvert, Tap, {}, did},
            {"E isto apaga o que está marcado: só fica o azul.", P::AreaErase, Tap, {}, did},
        }},
        {"camadas", "Camadas", "Desenhar sem estragar", Tool::More, Sign::Check, false, Paper::Shapes, {
            {"As camadas são folhas transparentes empilhadas. Toca nos 3 pontos.", Spot::More, Show::Press, {}, [](N, N b) { return b.layerMenu; }},
            {"Escolhe \"Adicionar camada\".", Spot::AddLayer, Show::Press, {}, [](N a, N b) { return b.layers > a.layers; }},
            {"Desenha por cima. A camada de baixo não se estraga.", Spot::None, Show::Draw, wave(), [](N a, N b) { return b.ink > a.ink; }},
            {"Toca na camada escolhida para veres o que se pode fazer com ela.", Spot::Layer, Show::Press, {}, [](N, N b) { return b.props; }},
            {"Abre \"Efeitos\".", Spot::Effects, Show::Press, {}, [](N, N b) { return b.effects; }},
            {"Liga a máscara de corte: esta camada só se vê onde há desenho em baixo.", Spot::Clip, Show::Press, {}, [](N, N b) { return b.styled; }},
        }},
        {"opcoes", "Opções da camada", "Opacidade, nome, esconder, duplicar", Tool::More, Sign::Check, false, Paper::Shapes, {
            {"Toca na camada escolhida.", P::Layer, Tap, {}, [](N, N b) { return b.props; }},
            {"Puxa a opacidade: a camada toda fica mais transparente.", P::LayerOpacity, Show::Back, {}, did},
            {"Esconde-a. O desenho não se perde.", P::LayerHide, Tap, {}, did},
            {"Toca outra vez na camada.", P::Layer, Tap, {}, [](N, N b) { return b.props; }},
            {"E mostra-a outra vez.", P::LayerHide, Tap, {}, did},
            {"Toca outra vez na camada.", P::Layer, Tap, {}, [](N, N b) { return b.props; }},
            {"Duplica-a, com tudo o que tem. \"Duplicar vazia\" copia só as definições.", P::LayerTwin, Tap, {}, [](N a, N b) { return b.layers > a.layers; }},
            {"Toca outra vez na camada.", P::Layer, Tap, {}, [](N, N b) { return b.props; }},
            {"Muda-lhe o nome.", P::LayerName, Tap, {}, [](N, N b) { return b.naming; }},
            {"Escreve o que quiseres e confirma aqui.", P::NameDone, Tap, {}, [](N, N b) { return !b.naming; }},
            {"Toca outra vez na camada.", P::Layer, Tap, {}, [](N, N b) { return b.props; }},
            {"Apaga-a. Dois dedos na folha desfazem.", P::LayerErase, Tap, {}, [](N a, N b) { return b.layers < a.layers; }},
        }},
        {"ordem", "Ordem das camadas", "Pôr uma por cima da outra", Tool::More, Sign::Check, false, Paper::Shapes, {
            {"Abre os 3 pontos.", P::More, Tap, {}, [](N, N b) { return b.layerMenu; }},
            {"Adiciona uma camada.", P::AddLayer, Tap, {}, [](N a, N b) { return b.layers > a.layers; }},
            {"Desenha: fica por cima de tudo.", P::None, Show::Draw, {0.2f, 0.5f, 0.5f, 0.55f, 0.8f, 0.5f}, drew},
            {"Esta seta abre a lista, para veres mais camadas.", P::Expand, Tap, {}, did},
            {"Puxa esta pega para baixo: a camada passa para trás da outra.", P::LayerGrip, Show::Down, {}, [](N a, N b) { return !b.touching && b.layer != a.layer; }},
        }},
        {"efeitos", "Efeitos da camada", "Mistura, alpha, pixel e brilho", Tool::More, Sign::Check, false, Paper::Shapes, {
            {"Toca na camada escolhida.", P::Layer, Tap, {}, [](N, N b) { return b.props; }},
            {"Abre \"Efeitos\".", P::Effects, Tap, {}, [](N, N b) { return b.effects; }},
            {"O modo de mistura muda como ela se junta às de baixo.", P::Blend, Tap, {}, did},
            {"Escolhe este.", P::BlendMode, Tap, {}, [](N, N b) { return b.effects; }},
            {"Bloquear Alpha: a partir daqui só pintas em cima do que já existe.", P::LockAlpha, Tap, {}, did},
            {"O efeito pixel transforma tudo em quadradinhos. Puxa.", P::Pixels, Show::Pull, {}, did},
            {"Liga o brilho.", P::Glow, Tap, {}, did},
            {"Este é o tamanho da luz.", P::GlowSize, Show::Pull, {}, did},
            {"E aqui escolhes a cor dela.", P::GlowInk, Tap, {}, [](N, N b) { return b.colors; }},
            {"Escolhe uma cor e toca fora para fechar.", P::None, Show::None, {}, [](N, N b) { return !b.colors; }},
        }},
        {"animar", "A primeira animação", "Uma bola que anda", Tool::AddFrame, Sign::Check, false, Paper::Ball, {
            {"Já há uma bola neste frame. Toca no + para criares o seguinte.", Spot::AddFrame, Show::Press, {}, [](N a, N b) { return b.frames > a.frames; }},
            {"A sombra é o frame de antes. Desenha a bola um pouco mais ao lado.", Spot::None, Show::Draw, ring(0.42f, 0.5f, 0.05f, 0.09f), [](N a, N b) { return b.ink > a.ink; }},
            {"Mais um frame.", Spot::AddFrame, Show::Press, {}, [](N a, N b) { return b.frames > a.frames; }},
            {"E a bola outra vez, ainda mais ao lado.", Spot::None, Show::Draw, ring(0.59f, 0.5f, 0.05f, 0.09f), [](N a, N b) { return b.ink > a.ink; }},
            {"Agora vê a tua animação!", Spot::Play, Show::Press, {}, [](N, N b) { return b.playing; }},
            {"Está viva. Toca outra vez para parar.", Spot::Play, Show::Press, {}, [](N, N b) { return !b.playing; }},
            {"Puxa esta pega para o lado: o frame fica mais tempo à vista.", Spot::Hold, Show::Pull, {}, [](N a, N b) { return !b.touching && b.frames > a.frames; }},
        }},
        {"cenario", "Cenário", "Um fundo para todos os frames", Tool::More, Sign::Check, false, Paper::Walk, {
            {"Aqui a bola já anda. Falta-lhe um chão. Toca nos 3 pontos.", P::More, Tap, {}, [](N, N b) { return b.layerMenu; }},
            {"Escolhe \"Adicionar cenário\".", P::AddScenery, Tap, {}, [](N a, N b) { return b.layers > a.layers; }},
            {"Desenha o chão uma só vez.", P::None, Show::Draw, {0.12f, 0.72f, 0.5f, 0.74f, 0.88f, 0.72f}, drew},
            {"Reproduz: a bola mexe-se e o cenário fica em todos os frames.", P::Play, Tap, {}, [](N, N b) { return b.playing; }},
        }},
        {"frames", "Ações dos frames", "Duplicar, copiar, colar e apagar", Tool::AddFrame, Sign::Check, false, Paper::Walk, {
            {"Toca no frame onde estás, na fita.", P::Cell, Tap, {}, [](N, N b) { return b.frameMenu; }},
            {"Duplica-o.", P::FrameTwice, Tap, {}, [](N a, N b) { return b.frames > a.frames; }},
            {"Toca outra vez no frame.", P::Cell, Tap, {}, [](N, N b) { return b.frameMenu; }},
            {"Copia-o.", P::FrameCopy, Tap, {}, did},
            {"Toca outra vez no frame.", P::Cell, Tap, {}, [](N, N b) { return b.frameMenu; }},
            {"Cola a cópia à direita. O primeiro botão cola à esquerda.", P::FramePaste, Tap, {}, [](N a, N b) { return b.frames > a.frames; }},
            {"Toca outra vez no frame.", P::Cell, Tap, {}, [](N, N b) { return b.frameMenu; }},
            {"Mete um frame vazio a seguir a este.", P::FrameNew, Tap, {}, [](N a, N b) { return b.frames > a.frames; }},
            {"Toca outra vez no frame.", P::Cell, Tap, {}, [](N, N b) { return b.frameMenu; }},
            {"E apaga este.", P::FrameErase, Tap, {}, [](N a, N b) { return b.frames < a.frames; }},
        }},
        {"domeio", "Desenhos do meio", "A app desenha os que faltam", Tool::AddFrame, Sign::Between, true, Paper::Walk, {
            {"Aqui há dois desenhos seguidos. Toca no frame onde estás, na fita.", P::Cell, Tap, {}, [](N, N b) { return b.frameMenu; }},
            {"Toca em \"Do meio\".", P::Between, Tap, {}, [](N, N b) { return b.between > 0; }},
            {"As linhas da mesma cor vão uma para a outra. Se um par estiver errado, arrasta de uma para a certa. Aqui escolhes quantos desenhos.", P::BetweenMore, Tap, {}, [](N a, N b) { return b.between > a.between; }},
            {"E faz.", P::BetweenMake, Tap, {}, [](N a, N b) { return b.drawings > a.drawings; }},
            {"Vê o movimento.", P::Play, Tap, {}, [](N, N b) { return b.playing; }},
        }},
        {"varios", "Vários frames de uma vez", "Escolher, duplicar e levar", Tool::AddFrame, Sign::Check, false, Paper::Walk, {
            {"Toca no frame onde estás, na fita.", P::Cell, Tap, {}, [](N, N b) { return b.frameMenu; }},
            {"Toca em \"Vários\".", P::FrameMany, Tap, {}, did},
            {"Arrasta por cima dos frames que queres.", P::Cell, Show::Pull, {}, [](N, N b) { return !b.touching && b.chosen > 1; }},
            {"Toca nos escolhidos: o que fizeres vale para todos.", P::Chosen, Tap, {}, [](N, N b) { return b.frameMenu; }},
            {"Duplica-os.", P::FrameTwice, Tap, {}, [](N a, N b) { return b.frames > a.frames; }},
            {"Agora segura em cima deles e, sem largar, leva-os para outro sítio.", P::Chosen, Show::Carry, {}, [](N a, N b) { return b.carried > a.carried; }},
        }},
        {"passar", "Andar pelos frames", "Anterior, seguinte, desfazer", Tool::Play, Sign::Check, false, Paper::Walk, {
            {"Vai ao frame seguinte.", P::Next, Tap, {}, [](N a, N b) { return b.frame > a.frame; }},
            {"E volta ao anterior.", P::Prev, Tap, {}, [](N a, N b) { return b.frame < a.frame; }},
            {"Rola a fita: vês e ouves tudo a passar debaixo do dedo.", P::Cell, Show::Pull, {}, [](N a, N b) { return !b.touching && b.frame > a.frame; }},
            {"Afasta 2 dedos na fita: os frames ficam mais largos.", P::Strip, Show::Spread, {}, [](N a, N b) { return !b.touching && b.cell > a.cell; }},
            {"Desenha qualquer coisa.", P::None, Show::Draw, wave(), drew},
            {"Desfaz com este botão.", P::Undo, Tap, {}, [](N a, N b) { return b.ink < a.ink; }},
            {"E refaz com este.", P::Redo, Tap, {}, [](N a, N b) { return b.ink > a.ink; }},
        }},
        {"cebola", "Sombras dos frames", "Ver o antes e o depois", Tool::More, Sign::Check, false, Paper::Walk, {
            {"A sombra do frame de antes ajuda a desenhar o seguinte. Abre os 3 pontos.", P::More, Tap, {}, [](N, N b) { return b.layerMenu; }},
            {"Escolhe \"Configurar onion\".", P::OnionMenu, Tap, {}, did},
            {"Quantos frames de antes se veem?", P::OnionBefore, Show::Pull, {}, did},
            {"E quantos a seguir?", P::OnionAfter, Show::Pull, {}, did},
            {"Aqui ligas e desligas as sombras.", P::OnionOn, Tap, {}, did},
            {"Já está. Fecha.", P::OnionDone, Tap, {}, did},
        }},
        {"loop", "Loop", "Repetir uma camada", Tool::Play, Sign::Check, false, Paper::Walk, {
            {"Toca na camada escolhida.", P::Layer, Tap, {}, [](N, N b) { return b.props; }},
            {"Liga o loop: a camada repete-se sozinha.", P::LoopOn, Tap, {}, did},
            {"Escolhe quantas vezes.", P::LoopMore, Tap, {}, did},
            {"Ou deixa-a repetir até ao fim da animação.", P::LoopEnd, Tap, {}, did},
            {"Vê.", P::Play, Tap, {}, [](N, N b) { return b.playing; }},
        }},
        {"manter", "Manter o desenho", "Mudar só um bocadinho em cada frame", Tool::AddFrame, Sign::Check, false, Paper::Ball, {
            {"Toca na camada escolhida.", P::Layer, Tap, {}, [](N, N b) { return b.props; }},
            {"Liga \"Manter\": o frame seguinte começa com o desenho deste.", P::Keep, Tap, {}, did},
            {"Cria um frame novo.", P::AddFrame, Tap, {}, [](N a, N b) { return b.frames > a.frames; }},
            {"A bola já cá está. Junta-lhe só o que muda.", P::None, Show::Draw, {0.4f, 0.4f, 0.5f, 0.5f, 0.4f, 0.6f}, drew},
            {"Vê a diferença.", P::Play, Tap, {}, [](N, N b) { return b.playing; }},
        }},
        {"movimento", "Movimento", "Um desenho anda sozinho", Tool::Camera, Sign::Check, false, Paper::Ball, {
            {"Primeiro mais tempo: puxa esta pega para o lado.", Spot::Hold, Show::Pull, {}, [](N a, N b) { return !b.touching && b.frames >= a.frames + 3; }},
            {"Toca na camada escolhida.", Spot::Layer, Show::Press, {}, [](N, N b) { return b.props; }},
            {"Escolhe \"Movimento\".", Spot::Motion, Show::Press, {}, [](N, N b) { return b.moving; }},
            {"Arrasta a bola um bocadinho. O sítio dela fica marcado neste frame.", Spot::None, Show::Draw, {0.25f, 0.5f, 0.3f, 0.5f}, [](N a, N b) { return !b.touching && b.keys > a.keys; }},
            {"Desliza esta régua até outro frame.", Spot::MoveKey, Show::None, {}, [](N a, N b) { return !b.touching && b.frame != a.frame; }},
            {"Arrasta a bola para o outro lado da folha.", Spot::None, Show::Draw, {0.3f, 0.5f, 0.72f, 0.4f}, [](N a, N b) { return !b.touching && b.keys > a.keys; }},
            {"Vê-a a andar sozinha!", Spot::MovePlay, Show::Press, {}, [](N, N b) { return b.playing; }},
        }},
        {"ritmo", "Ritmo e transparência", "Movimentos com vida", Tool::Camera, Sign::Check, false, Paper::Long, {
            {"Toca na camada escolhida.", P::Layer, Tap, {}, [](N, N b) { return b.props; }},
            {"Escolhe \"Movimento\".", P::Motion, Tap, {}, [](N, N b) { return b.moving; }},
            {"Arrasta a bola um bocadinho.", P::None, Show::Draw, {0.25f, 0.5f, 0.3f, 0.5f}, [](N a, N b) { return !b.touching && b.keys > a.keys; }},
            {"Desliza a régua até outro frame.", P::MoveKey, Show::None, {}, [](N a, N b) { return !b.touching && b.frame != a.frame; }},
            {"Agora mexe-a outra vez, mais longe.", P::None, Show::Draw, {0.5f, 0.5f, 0.6f, 0.3f}, [](N a, N b) { return !b.touching && b.keys > a.keys; }},
            {"Volta à marca anterior.", P::MovePrev, Tap, {}, [](N a, N b) { return b.frame < a.frame; }},
            {"O ritmo diz como ela vai de uma marca à outra.", P::MoveCurve, Tap, {}, [](N, N b) { return b.easing; }},
            {"Escolhe este e repara na diferença.", P::MoveEase, Tap, {}, [](N, N b) { return !b.easing; }},
            {"A transparência também se marca.", P::MoveFade, Tap, {}, did},
            {"Puxa: neste frame ela vê-se menos.", P::MoveSlider, Show::Back, {}, did},
            {"Vê.", P::MovePlay, Tap, {}, [](N, N b) { return b.playing; }},
            {"Quando estiver bem, toca aqui.", P::MoveDone, Tap, {}, [](N, N b) { return !b.moving; }},
        }},
        {"ossos", "Ossos", "Dobrar um desenho como um boneco", Tool::Camera, Sign::Check, false, Paper::Blank, {
            {"Desenha um braço comprido.", P::None, Show::Draw, {0.28f, 0.58f, 0.5f, 0.5f, 0.72f, 0.56f}, drew},
            {"Toca na camada escolhida.", P::Layer, Tap, {}, [](N, N b) { return b.props; }},
            {"Escolhe \"Ossos\".", P::Bones, Tap, {}, [](N, N b) { return b.building; }},
            {"Arrasta do ombro ao cotovelo: fica um osso.", P::None, Show::Draw, {0.28f, 0.58f, 0.5f, 0.5f}, [](N a, N b) { return !b.touching && b.bones > a.bones; }},
            {"Da ponta dele, arrasta até à mão. Os dois ficam presos.", P::None, Show::Draw, {0.5f, 0.5f, 0.72f, 0.56f}, [](N a, N b) { return !b.touching && b.bones > a.bones; }},
            {"Já tem ossos. Toca aqui para os mexeres.", P::MoveFade, Tap, {}, [](N, N b) { return !b.building; }},
            {"Puxa a mão: o braço dobra e fica marcado neste frame.", P::None, Show::Draw, {0.72f, 0.56f, 0.62f, 0.34f}, [](N a, N b) { return !b.touching && b.keys > a.keys; }},
            {"Desliza a régua até outro frame.", P::MoveKey, Show::None, {}, [](N a, N b) { return !b.touching && b.frame != a.frame; }},
            {"Puxa a mão para outro lado.", P::None, Show::Draw, {0.62f, 0.34f, 0.7f, 0.6f}, [](N a, N b) { return !b.touching && b.keys > a.keys; }},
            {"Vê o braço a mexer-se.", P::MovePlay, Tap, {}, [](N, N b) { return b.playing; }},
        }},
        {"malha", "Malha", "Moldar um desenho como barro", Tool::Camera, Sign::Check, false, Paper::Face, {
            {"Toca na camada escolhida.", P::Layer, Tap, {}, [](N, N b) { return b.props; }},
            {"Escolhe \"Malha\".", P::Mesh, Tap, {}, [](N, N b) { return b.meshing; }},
            {"Esta segue a forma do desenho sozinha.", P::NetAuto, Tap, {}, [](N, N b) { return b.knots > 0; }},
            {"Está feita. Toca aqui para lhe mexeres.", P::NetReady, Tap, {}, [](N, N b) { return !b.knitting; }},
            {"Puxa um ponto da malha: o desenho vai atrás.", P::None, Show::Draw, {0.5f, 0.27f, 0.5f, 0.18f}, [](N a, N b) { return !b.touching && b.stance != a.stance; }},
            {"Agora o pincel de empurrar.", P::NetSmudge, Tap, {}, [](N, N b) { return b.kneader == 1; }},
            {"Vai a outro frame.", P::MoveKey, Show::None, {}, [](N a, N b) { return !b.touching && b.frame != a.frame; }},
            {"Empurra a cara com o dedo.", P::None, Show::Draw, {0.4f, 0.55f, 0.47f, 0.5f}, [](N a, N b) { return !b.touching && b.keys > a.keys; }},
            {"Este incha enquanto o dedo lá está.", P::NetBloat, Tap, {}, [](N, N b) { return b.kneader == 2; }},
            {"Segura em cima de um olho.", P::None, Show::Still, {0.555f, 0.45f}, [](N a, N b) { return !b.touching && b.stance != a.stance; }},
            {"Este prende pontos, para o resto não os levar.", P::NetHold, Tap, {}, [](N, N b) { return b.kneader == 7; }},
            {"Passa por cima do que queres prender.", P::None, Show::Draw, {0.45f, 0.35f, 0.55f, 0.35f}, [](N a, N b) { return !b.touching && b.stuck > a.stuck; }},
            {"Vê a cara a mexer-se.", P::MovePlay, Tap, {}, [](N, N b) { return b.playing; }},
        }},
        {"malhamao", "Malha à mão", "Escolher o sítio que se dobra", Tool::Camera, Sign::Check, false, Paper::Face, {
            {"Toca na camada escolhida.", P::Layer, Tap, {}, [](N, N b) { return b.props; }},
            {"Escolhe \"Malha\".", P::Mesh, Tap, {}, [](N, N b) { return b.meshing; }},
            {"Contorna a boca com o dedo: a malha fica só ali.", P::None, Show::Draw, {0.42f, 0.6f, 0.45f, 0.56f, 0.5f, 0.55f, 0.55f, 0.56f, 0.58f, 0.6f, 0.58f, 0.66f, 0.55f, 0.7f, 0.5f, 0.71f, 0.45f, 0.7f, 0.42f, 0.66f, 0.42f, 0.6f}, [](N a, N b) { return !b.touching && b.knots > a.knots; }},
            {"Este corta ligações, para duas partes se mexerem à parte.", P::NetCut, Tap, {}, [](N, N b) { return b.knitter == 3; }},
            {"Risca entre as duas partes.", P::None, Show::Draw, {0.5f, 0.52f, 0.5f, 0.74f}, [](N a, N b) { return !b.touching && b.snips > a.snips; }},
            {"Está feita. Toca aqui para lhe mexeres.", P::NetReady, Tap, {}, [](N, N b) { return !b.knitting; }},
            {"Agora o pincel de empurrar.", P::NetSmudge, Tap, {}, [](N, N b) { return b.kneader == 1; }},
            {"Empurra o canto da boca: o resto da cara fica quieto.", P::None, Show::Draw, {0.54f, 0.63f, 0.55f, 0.58f}, [](N a, N b) { return !b.touching && b.stance != a.stance; }},
        }},
        {"ikfk", "Ossos: IK, FK e pés presos", "Pôr um boneco em pose a sério", Tool::Camera, Sign::Check, false, Paper::Puppet, {
            {"Isto é o IK: puxa a mão, e o braço inteiro dobra atrás dela.", P::None, Show::Draw, {0.589f, 0.564f, 0.61f, 0.36f}, [](N a, N b) { return !b.touching && b.stance != a.stance; }},
            {"O FK roda um osso de cada vez. Toca nele.", P::RigFK, Tap, {}, [](N, N b) { return b.rigging == 1; }},
            {"Puxa o cotovelo: só esse osso roda.", P::None, Show::Draw, {0.435f, 0.407f, 0.41f, 0.32f}, [](N a, N b) { return !b.touching && b.stance != a.stance; }},
            {"Toca no tornozelo para escolher a perna.", P::None, Show::Press, {0.531f, 0.862f}, [](N a, N b) { return !b.touching && b.bone >= 0 && b.bone != a.bone; }},
            {"Prende-o à folha: o pé já não sai do sítio.", P::RigPin, Tap, {}, [](N, N b) { return b.pinned; }},
            {"Baixa a bacia: o joelho dobra sozinho.", P::None, Show::Draw, {0.5f, 0.516f, 0.5f, 0.6f}, [](N a, N b) { return !b.touching && b.stance != a.stance; }},
            {"Desliza a régua até outro frame.", P::MoveKey, Show::None, {}, [](N a, N b) { return !b.touching && b.frame != a.frame; }},
            {"Espelha a pose: o que fez um braço faz agora o outro.", P::RigMirror, Tap, {}, [](N a, N b) { return b.keys > a.keys; }},
            {"Vê o boneco a mexer-se.", P::MovePlay, Tap, {}, [](N, N b) { return b.playing; }},
        }},
        {"boneco", "Modo Boneco", "Um esqueleto para o corpo todo", Tool::Camera, Sign::Check, false, Paper::Parts, {
            {"Cada parte do corpo está na sua camada. Toca em \"Animar\".", P::RigGo, Tap, {}, [](N, N b) { return b.building; }},
            {"Os ossos és tu que os pões. Arrasta da bacia ao pescoço.", P::None, Show::Draw, {0.5f, 0.5f, 0.5f, 0.27f}, [](N a, N b) { return !b.touching && b.bones > a.bones; }},
            {"Da ponta dele, arrasta até ao cotovelo.", P::None, Show::Draw, {0.5f, 0.27f, 0.565f, 0.407f}, [](N a, N b) { return !b.touching && b.bones > a.bones; }},
            {"E do cotovelo até à mão.", P::None, Show::Draw, {0.565f, 0.407f, 0.589f, 0.564f}, [](N a, N b) { return !b.touching && b.bones > a.bones; }},
            {"Aqui vês que ossos mexem cada camada.", P::RigTie, Tap, {}, [](N, N b) { return b.tying; }},
            {"Liga tudo sozinho: cada camada fica com os ossos que tem em cima.", P::RigAuto, Tap, {}, did},
            {"Já está ligado. Toca aqui para o mexeres.", P::MoveFade, Tap, {}, [](N, N b) { return !b.building; }},
            {"Puxa a mão.", P::None, Show::Draw, {0.589f, 0.564f, 0.61f, 0.36f}, [](N a, N b) { return !b.touching && b.keys > a.keys; }},
            {"Desliza a régua até outro frame.", P::MoveKey, Show::None, {}, [](N a, N b) { return !b.touching && b.frame != a.frame; }},
            {"Puxa-a para outro lado.", P::None, Show::Draw, {0.61f, 0.36f, 0.62f, 0.5f}, [](N a, N b) { return !b.touching && b.keys > a.keys; }},
            {"Vê o boneco a mexer-se.", P::MovePlay, Tap, {}, [](N, N b) { return b.playing; }},
        }},
        {"camara2d", "Câmara do desenho", "Mexer o quadro e gravar com o dedo", Tool::Camera, Sign::Check, false, Paper::Long, {
            {"Esta câmara mexe a folha toda. Toca nela.", P::Camera, Tap, {}, [](N, N b) { return b.moving; }},
            {"Arrasta o quadro para enquadrares a bola.", P::None, Show::Draw, {0.5f, 0.5f, 0.42f, 0.5f}, [](N a, N b) { return !b.touching && b.keys > a.keys; }},
            {"Desliza a régua até outro frame.", P::MoveKey, Show::None, {}, [](N a, N b) { return !b.touching && b.frame != a.frame; }},
            {"Leva o quadro para o outro lado. Com 2 dedos aproximas.", P::None, Show::Draw, {0.42f, 0.5f, 0.58f, 0.46f}, [](N a, N b) { return !b.touching && b.keys > a.keys; }},
            {"Vê a câmara a andar.", P::MovePlay, Tap, {}, [](N, N b) { return b.playing; }},
            {"Para.", P::MovePlay, Tap, {}, [](N, N b) { return !b.playing; }},
            {"A bola vermelha grava em tempo real. Toca nela.", P::MoveFade, Tap, {}, did},
            {"Arrasta: a câmara vai atrás do dedo e fica tudo gravado.", P::None, Show::Draw, {0.45f, 0.5f, 0.5f, 0.42f, 0.56f, 0.5f}, [](N a, N b) { return !b.touching && b.keys != a.keys; }},
            {"Acabou. Toca aqui.", P::MoveDone, Tap, {}, [](N, N b) { return !b.moving; }},
        }},
        {"som", "Som", "Juntar música ou voz", Tool::More, Sign::Music, true, Paper::Ball, {
            {"O som também mora nos 3 pontos.", Spot::More, Show::Press, {}, [](N, N b) { return b.layerMenu; }},
            {"Escolhe \"Adicionar som\" e depois um ficheiro do teu telemóvel.", Spot::AddSound, Show::Press, {}, [](N a, N b) { return b.sounds > a.sounds; }},
            {"Aqui está ele. Toca em reproduzir para o ouvires com a animação.", Spot::Play, Show::Press, {}, [](N, N b) { return b.playing; }},
        }},
        {"voz", "Gravar voz", "Falar por cima da animação", Tool::More, Sign::Music, true, Paper::Long, {
            {"Abre os 3 pontos.", P::More, Tap, {}, [](N, N b) { return b.layerMenu; }},
            {"Escolhe \"Gravar voz\" e autoriza o microfone.", P::Voice, Tap, {}, [](N, N b) { return b.voicing; }},
            {"Toca na bola vermelha e fala: a animação anda enquanto gravas.", P::VoiceGo, Tap, {}, [](N, N b) { return b.recording; }},
            {"Toca outra vez para acabar.", P::VoiceGo, Tap, {}, [](N a, N b) { return b.sounds > a.sounds; }},
            {"A tua voz ficou numa faixa. Ouve-a com a animação.", P::Play, Tap, {}, [](N, N b) { return b.playing; }},
        }},
        {"boca", "Boca que fala", "A boca fala sozinha com a voz", Tool::More, Sign::Mouth, true, Paper::Talk, {
            {"Esta folha já traz uma voz. Toca nela, na fita.", P::SoundClip, Tap, {}, did},
            {"Toca outra vez para abrires as opções.", P::SoundClip, Tap, {}, [](N, N b) { return b.soundMenu; }},
            {"Toca na boca: a app ouve a voz e escolhe a boca de cada frame.", P::SoundMouth, Tap, {}, [](N a, N b) { return b.layers > a.layers; }},
            {"Se uma não estiver bem, troca-a aqui.", P::MouthPick, Tap, {}, [](N a, N b) { return b.mouth >= 0 && b.mouth != a.mouth; }},
            {"Vê-a a falar. Podes redesenhar cada boca: muda em todos os frames dela.", P::Play, Tap, {}, [](N, N b) { return b.playing; }},
        }},
        {"editarsom", "Editar o som", "Volume, partir, duplicar", Tool::More, Sign::Music, true, Paper::Tune, {
            {"Aqui já há uma música. Toca nela, na fita.", P::SoundClip, Tap, {}, did},
            {"Toca outra vez para abrires as opções.", P::SoundClip, Tap, {}, [](N, N b) { return b.soundMenu; }},
            {"Este é o volume.", P::SoundVolume, Show::Back, {}, did},
            {"E esta a entrada suave: o som começa baixinho.", P::SoundFade, Show::Pull, {}, did},
            {"Isto faz a animação durar tanto como o som.", P::SoundFollow, Tap, {}, did},
            {"Parte a música no frame onde estás.", P::SoundSplit, Tap, {}, [](N a, N b) { return b.clips > a.clips; }},
            {"Toca no pedaço.", P::SoundClip, Tap, {}, [](N, N b) { return b.soundMenu; }},
            {"Duplica-o.", P::SoundTwin, Tap, {}, [](N a, N b) { return b.clips > a.clips; }},
            {"Toca num pedaço.", P::SoundClip, Tap, {}, did},
            {"E outra vez, para as opções.", P::SoundClip, Tap, {}, [](N, N b) { return b.soundMenu; }},
            {"E apaga-o.", P::SoundErase, Tap, {}, [](N a, N b) { return b.clips < a.clips; }},
            {"Este botão cala a faixa toda.", P::SoundMute, Tap, {}, did},
        }},
        {"studio", "Modo Studio", "Juntar animações num filme", Tool::Studio, Sign::Check, false, Paper::Ball, {
            {"No Studio juntas várias animações num só filme. Toca aqui.", Spot::Studio, Show::Press, {}, [](N, N b) { return b.film; }},
            {"Toca no + para pores alguma coisa no filme.", Spot::FilmAdd, Show::Press, {}, [](N a, N b) { return b.pieces > a.pieces || b.menu; }},
            {"Escolhe uma animação que já exista.", Spot::FilmList, Show::Press, {}, [](N a, N b) { return b.pieces > a.pieces || !b.film; }},
            {"Vê o filme.", Spot::FilmPlay, Show::Press, {}, [](N, N b) { return b.playing || !b.film; }},
            {"Esta seta leva-te de volta ao desenho.", Spot::FilmBack, Show::Press, {}, [](N, N b) { return !b.film; }},
        }},
        {"cortar", "Cortar e agrupar", "Montar o filme", Tool::Studio, Sign::Check, false, Paper::Film, {
            {"Desliza esta régua: a linha do meio é onde estás no filme.", P::FilmRuler, Show::Back, {}, [](N a, N b) { return !b.touching && b.needle > a.needle; }},
            {"Toca na animação, na fita.", P::FilmPiece, Tap, {}, [](N, N b) { return b.picked > 0; }},
            {"Corta-a nessa linha.", P::FilmCut, Tap, {}, [](N a, N b) { return b.pieces > a.pieces; }},
            {"Duplica este pedaço.", P::FilmTwice, Tap, {}, [](N a, N b) { return b.pieces > a.pieces; }},
            {"Puxa a ponta dele para o encurtares.", P::FilmEnd, Show::Back, {}, did},
            {"Para mexeres em vários ao mesmo tempo, toca aqui.", P::FilmMany, Tap, {}, did},
            {"Toca noutro pedaço.", P::FilmOther, Tap, {}, did},
            {"Agrupa-os: passam a andar juntos.", P::FilmGroup, Tap, {}, did},
            {"Apaga-os.", P::FilmTrash, Tap, {}, [](N a, N b) { return b.pieces < a.pieces; }},
            {"E traz tudo de volta.", P::FilmUndo, Tap, {}, [](N a, N b) { return b.pieces > a.pieces; }},
        }},
        {"passagens", "Passagens", "Dissolver, escurecer, empurrar", Tool::Studio, Sign::Check, false, Paper::Film, {
            {"Toca na animação, na fita.", P::FilmPiece, Tap, {}, [](N, N b) { return b.picked > 0; }},
            {"Duplica-a, para teres duas seguidas.", P::FilmTwice, Tap, {}, [](N a, N b) { return b.pieces > a.pieces; }},
            {"Toca na régua para não teres nada escolhido.", P::FilmRuler, Tap, {}, [](N, N b) { return b.picked == 0; }},
            {"Entre as duas apareceu este botão. Toca nele.", P::FilmJoint, Tap, {}, [](N, N b) { return b.menu; }},
            {"Escolhe \"Dissolver\".", P::FilmPassage, Tap, {}, did},
            {"Puxa para a passagem durar mais.", P::FilmSlider, Show::Pull, {}, did},
            {"Fecha.", P::FilmDone, Tap, {}, [](N, N b) { return !b.menu; }},
        }},
        {"faixas", "Faixas e transparência", "Pôr um por cima do outro", Tool::Studio, Sign::Check, false, Paper::Film, {
            {"Toca na animação, na fita.", P::FilmPiece, Tap, {}, [](N, N b) { return b.picked > 0; }},
            {"Leva-a para a faixa de cima: o que lá está tapa o que está em baixo.", P::FilmLift, Tap, {}, [](N a, N b) { return b.lanes > a.lanes; }},
            {"Arrasta-a no ecrã. Com 2 dedos cresce e roda.", P::None, Show::Draw, {0.5f, 0.5f, 0.6f, 0.4f}, [](N a, N b) { return !b.touching && b.posed != a.posed; }},
            {"Agora a transparência.", P::FilmFade, Tap, {}, did},
            {"Puxa.", P::FilmSlider, Show::Back, {}, did},
            {"Este botão devolve-a ao lugar de onde saiu.", P::FilmReset, Tap, {}, did},
        }},
        {"filmemov", "Movimento no Studio", "Marcas, ritmo e transparência", Tool::Studio, Sign::Check, false, Paper::Film, {
            {"Toca na animação, na fita.", P::FilmPiece, Tap, {}, [](N, N b) { return b.picked > 0; }},
            {"Escolhe o movimento.", P::FilmMove, Tap, {}, [](N, N b) { return b.moving; }},
            {"Arrasta o desenho um bocadinho. Fica marcado neste instante.", P::None, Show::Draw, {0.5f, 0.5f, 0.56f, 0.5f}, [](N a, N b) { return !b.touching && b.keys > a.keys; }},
            {"Desliza a régua para mais tarde.", P::FilmRuler, Show::Back, {}, [](N a, N b) { return !b.touching && b.needle > a.needle; }},
            {"Leva-o para outro lado.", P::None, Show::Draw, {0.5f, 0.5f, 0.35f, 0.38f}, [](N a, N b) { return !b.touching && b.keys > a.keys; }},
            {"Volta à marca anterior.", P::FilmPrev, Tap, {}, [](N a, N b) { return b.needle < a.needle; }},
            {"Abre o ritmo.", P::FilmEase, Tap, {}, did},
            {"Escolhe este.", P::FilmRhythm, Tap, {}, did},
            {"A transparência também se marca.", P::FilmFade, Tap, {}, did},
            {"Puxa.", P::FilmSlider, Show::Back, {}, did},
            {"Pronto.", P::FilmDone, Tap, {}, [](N, N b) { return !b.moving; }},
            {"Vê o filme.", P::FilmPlay, Tap, {}, [](N, N b) { return b.playing; }},
        }},
        {"texto", "Texto no filme", "Títulos, letras e cores", Tool::Studio, Sign::Check, false, Paper::Film, {
            {"Toca no +.", P::FilmAdd, Tap, {}, [](N, N b) { return b.menu; }},
            {"Escolhe \"Texto\".", P::FilmWords, Tap, {}, [](N, N b) { return b.writing; }},
            {"Escreve um título e toca fora do teclado.", P::None, Show::None, {}, [](N, N b) { return !b.writing && b.written; }},
            {"Arrasta-o para onde quiseres.", P::None, Show::Draw, {0.5f, 0.5f, 0.5f, 0.7f}, [](N a, N b) { return !b.touching && b.posed != a.posed; }},
            {"Muda-lhe o aspeto.", P::FilmStyle, Tap, {}, did},
            {"Escolhe outra letra.", P::FilmFace, Tap, {}, did},
            {"E outra cor.", P::FilmInk, Tap, {}, did},
            {"Com isto, o texto aparece letra a letra.", P::FilmTyped, Tap, {}, did},
        }},
        {"juntar", "Som, imagens e vídeo no filme", "O que o + traz", Tool::Studio, Sign::Check, false, Paper::Film, {
            {"Toca na animação, na fita.", P::FilmPiece, Tap, {}, [](N, N b) { return b.picked > 0; }},
            {"Se a animação tem som, o volume dela muda-se aqui.", P::FilmVolume, Tap, {}, did},
            {"Puxa para baixares.", P::FilmSlider, Show::Back, {}, did},
            {"Para trazeres mais, toca no +.", P::FilmAdd, Tap, {}, [](N, N b) { return b.menu; }},
            {"Aqui vêm imagens e vídeos do telemóvel. O vídeo traz o som dele.", P::FilmPicture, Tap, {}, did},
            {"Toca outra vez no +.", P::FilmAdd, Tap, {}, [](N, N b) { return b.menu; }},
            {"E aqui música e vozes.", P::FilmSound, Tap, {}, did},
        }},
        {"cor", "Filtros de cor", "Mudar o ambiente de um pedaço", Tool::Studio, Sign::Check, false, Paper::Film, {
            {"Toca na animação, na fita.", P::FilmPiece, Tap, {}, [](N, N b) { return b.picked > 0; }},
            {"Os três círculos abrem os filtros.", P::FilmFilter, Tap, {}, [](N, N b) { return b.tinting == 1; }},
            {"Escolhe um.", P::FilmLook, Tap, {}, [](N, N b) { return b.look > 0; }},
            {"Puxa para a esquerda: fica mais leve.", P::FilmSlider, Show::Back, {}, [](N a, N b) { return !b.touching && b.strength < a.strength; }},
            {"Aqui passas para os ajustes à mão.", P::FilmSwap, Tap, {}, [](N, N b) { return b.tinting == 2; }},
            {"Dá-lhe mais ou menos brilho.", P::FilmSlider, Show::Pull, {}, [](N a, N b) { return !b.touching && b.light != a.light; }},
            {"Pronto. A segurar no filme vês como era.", P::FilmDone, Tap, {}, [](N, N b) { return !b.tinting; }},
        }},
        {"efeitos-video", "Efeitos no filme", "Glitch, tremer, luz… e mudá-los com o tempo", Tool::Studio, Sign::Check, false, Paper::Film, {
            {"Toca na animação, na fita.", P::FilmPiece, Tap, {}, [](N, N b) { return b.picked > 0; }},
            {"A estrela abre os efeitos.", P::FilmEffects, Tap, {}, [](N, N b) { return b.tinting == 3; }},
            {"Estão arrumados por famílias. Abre o Glitch.", P::FilmShelf, Tap, {}, did},
            {"Escolhe um: vê-se logo no filme. Podes juntar até seis.", P::FilmLook, Tap, {}, [](N, N b) { return b.worn > 0; }},
            {"Aqui dás-lhe mais ou menos força.", P::FilmSlider, Show::Pull, {}, [](N a, N b) { return !b.touching && b.force != a.force; }},
            {"O losango marca a força que tem neste momento.", P::FilmStamp, Tap, {}, [](N, N b) { return b.stamps == 1; }},
            {"Arrasta para outro momento do pedaço.", P::FilmRun, Show::Pull, {}, [](N a, N b) { return !b.touching && b.needle != a.needle; }},
            {"Muda a força aqui: o efeito vai de uma à outra sozinho.", P::FilmSlider, Show::Back, {}, [](N, N b) { return !b.touching && b.stamps > 1; }},
            {"Vê o filme.", P::FilmPlay, Tap, {}, [](N, N b) { return b.playing; }},
        }},
        {"animar-video", "Entrar e sair", "Dar vida a uma imagem, a um vídeo ou a um texto", Tool::Studio, Sign::Check, false, Paper::Film, {
            {"Toca na animação, na fita.", P::FilmPiece, Tap, {}, [](N, N b) { return b.picked > 0; }},
            {"Este botão dá-lhe vida.", P::FilmEnliven, Tap, {}, [](N, N b) { return b.tinting == 4; }},
            {"Escolhe como ele entra. Vês logo no filme.", P::FilmLook, Tap, {}, [](N, N b) { return b.come > 0; }},
            {"Aqui dizes quanto tempo demora.", P::FilmSlider, Show::Pull, {}, did},
            {"Passa para o Sair.", P::FilmLeave, Tap, {}, did},
            {"E escolhe como ele se vai embora.", P::FilmLook, Tap, {}, [](N, N b) { return b.go > 0; }},
            {"Fecha e vê o filme.", P::FilmDone, Tap, {}, [](N, N b) { return b.tinting == 0; }},
        }},
        {"recortar", "Recortar e máscaras", "Cortar as beiras e dar uma forma à imagem", Tool::Studio, Sign::Check, false, Paper::Edit, {
            {"Toca na animação, na fita.", P::FilmPiece, Tap, {}, [](N, N b) { return b.picked > 0; }},
            {"O recortar mora aqui.", P::FilmCrop, Tap, {}, [](N, N b) { return b.tinting == 5; }},
            {"Puxa uma das bolas: o que fica escuro sai.", P::FilmCorner, Show::Pull, {}, [](N, N b) { return !b.touching && b.cropped; }},
            {"Agora a máscara: vê-se só por dentro de uma forma.", P::FilmMask, Tap, {}, [](N, N b) { return b.tinting == 6; }},
            {"Escolhe o círculo.", P::FilmRound, Tap, {}, [](N, N b) { return b.mask > 0; }},
            {"Arrasta a forma no filme para onde quiseres.", P::FilmShape, Show::Pull, {}, [](N a, N b) { return !b.touching && b.maskAt != a.maskAt; }},
            {"Aqui a beira fica mais suave.", P::FilmSlider, Show::Pull, {}, did},
            {"Fecha e vê o filme.", P::FilmDone, Tap, {}, [](N, N b) { return b.tinting == 0; }},
        }},
        {"curvas", "Curvas e misturar", "Mandar na luz e juntar imagens", Tool::Studio, Sign::Check, false, Paper::Edit, {
            {"Toca na animação, na fita.", P::FilmPiece, Tap, {}, [](N, N b) { return b.picked > 0; }},
            {"As curvas mandam na luz e em cada cor.", P::FilmCurves, Tap, {}, [](N, N b) { return b.tinting == 7; }},
            {"Pega na linha e puxa: para cima clareia, para baixo escurece.", P::FilmGraph, Show::Pull, {}, [](N a, N b) { return !b.touching && b.bends != a.bends; }},
            {"E aqui só o azul. As bolas são as cores.", P::FilmChannel, Tap, {}, [](N, N b) { return b.channel == 3; }},
            {"Misturar junta esta imagem à que está por baixo.", P::FilmBlend, Tap, {}, [](N, N b) { return b.tinting == 8; }},
            {"Experimenta um modo.", P::FilmRound, Tap, {}, [](N, N b) { return b.blend > 0; }},
            {"Fecha e vê o filme.", P::FilmDone, Tap, {}, [](N, N b) { return b.tinting == 0; }},
        }},
        {"letreiro", "Textos com estilo", "Néon, contorno, sombra e arco", Tool::Studio, Sign::Check, false, Paper::Edit, {
            {"Toca em \"Texto\".", P::FilmWords, Tap, {}, [](N, N b) { return b.writing; }},
            {"Escreve um título e toca fora do teclado.", P::None, Show::None, {}, [](N, N b) { return !b.writing && b.written; }},
            {"Aqui vestes o texto.", P::FilmStyle, Tap, {}, [](N, N b) { return b.tinting == 9; }},
            {"Escolhe um estilo pronto.", P::FilmNeon, Tap, {}, [](N, N b) { return b.halo >= 0; }},
            {"Cada nome é uma parte do texto. Toca na sombra.", P::FilmShadow, Tap, {}, did},
            {"Escolhe a cor dela.", P::FilmRound, Tap, {}, [](N, N b) { return b.shade >= 0; }},
            {"Puxa: a sombra cai mais longe.", P::FilmSlider, Show::Pull, {}, did},
            {"Fecha e vê o filme.", P::FilmDone, Tap, {}, [](N, N b) { return b.tinting == 0; }},
        }},
        {"formas", "Formas", "Setas, balões, estrelas e corações", Tool::Studio, Sign::Check, false, Paper::Edit, {
            {"Toca nas formas.", P::FilmFigure, Tap, {}, [](N, N b) { return b.figure >= 0; }},
            {"Escolhe o coração.", P::FilmHeart, Tap, {}, [](N, N b) { return b.figure == 10; }},
            {"Puxa: fica mais largo.", P::FilmSlider, Show::Pull, {}, [](N a, N b) { return !b.touching && b.stretch != a.stretch; }},
            {"Os estilos dos textos também são para as formas.", P::FilmStyles, Tap, {}, did},
            {"Escolhe um.", P::FilmNeon, Tap, {}, [](N, N b) { return b.halo >= 0; }},
            {"Fecha e vê o filme.", P::FilmDone, Tap, {}, [](N, N b) { return b.tinting == 0; }},
        }},
        {"dobrar", "Dobrar uma imagem", "Pôr uma imagem ou um vídeo a ondular", Tool::Studio, Sign::Check, false, Paper::Edit, {
            {"Toca na animação, na fita.", P::FilmPiece, Tap, {}, [](N, N b) { return b.picked > 0; }},
            {"Dobrar está dentro de \"Movimento\".", P::FilmFold, Tap, {}, [](N, N b) { return b.tinting == 12; }},
            {"O losango guarda a forma neste instante.", P::FilmMark, Tap, {}, [](N, N b) { return b.folds > 0; }},
            {"Escolhe uma forma já feita.", P::FilmRound, Tap, {}, [](N a, N b) { return b.fold != a.fold; }},
            {"Ou leva um ponto com o dedo.", P::FilmDot, Show::Pull, {}, [](N a, N b) { return !b.touching && b.fold != a.fold; }},
            {"Mais à frente, muda-a outra vez: ela vai de uma à outra sozinha. Fecha aqui.", P::FilmDone, Tap, {}, [](N, N b) { return b.tinting == 0; }},
        }},
        {"arranque", "Curva de velocidade", "Depressa até ao golpe, e aí em câmara lenta", Tool::Studio, Sign::Check, false, Paper::Edit, {
            {"Toca na animação, na fita.", P::FilmPiece, Tap, {}, [](N, N b) { return b.picked > 0; }},
            {"Aqui muda-se a velocidade.", P::FilmSpeed, Tap, {}, [](N, N b) { return b.tinting == 13; }},
            {"\"Golpe\" vai depressa, trava a meio e volta a acelerar.", P::FilmPunch, Tap, {}, [](N, N b) { return b.ramp > 0; }},
            {"O cursor muda a velocidade de tudo.", P::FilmSlider, Show::Pull, {}, [](N a, N b) { return !b.touching && b.speed != a.speed; }},
            {"Vê o filme.", P::FilmPlay, Tap, {}, [](N, N b) { return b.playing; }},
        }},
        {"entrar", "O som a entrar e a sair", "Sem começar nem acabar de repente", Tool::Studio, Sign::Music, false, Paper::Edit, {
            {"Toca na animação, na fita. Ela tem música.", P::FilmPiece, Tap, {}, [](N, N b) { return b.picked > 0; }},
            {"Aqui o som entra a pouco e pouco.", P::FilmRise, Tap, {}, [](N, N b) { return b.tinting == 10; }},
            {"Puxa: vês quanto tempo ele leva.", P::FilmSlider, Show::Pull, {}, [](N a, N b) { return !b.touching && b.rise > a.rise; }},
            {"E aqui sai a pouco e pouco.", P::FilmSink, Tap, {}, [](N, N b) { return b.tinting == 11; }},
            {"Puxa outra vez.", P::FilmSlider, Show::Pull, {}, [](N a, N b) { return !b.touching && b.sink > a.sink; }},
            {"Ouve o filme.", P::FilmPlay, Tap, {}, [](N, N b) { return b.playing; }},
        }},
        {"narrar", "Gravar voz no vídeo", "Falar por cima do filme, sem ruído", Tool::Studio, Sign::Music, false, Paper::Edit, {
            {"Em Áudio está o microfone. Autoriza-o.", P::FilmMic, Tap, {}, [](N, N b) { return b.voicing; }},
            {"Toca na bola vermelha e fala: o filme anda enquanto gravas.", P::VoiceGo, Tap, {}, [](N, N b) { return b.recording; }},
            {"Toca outra vez para acabar.", P::VoiceGo, Tap, {}, [](N a, N b) { return b.pieces > a.pieces; }},
            {"A tua voz já entra limpa. Se quiseres outra, escolhe-a aqui.", P::DeskReady, Tap, {}, [](N a, N b) { return b.treated != a.treated; }},
            {"Fecha.", P::DeskOk, Tap, {}, [](N, N b) { return !b.desk; }},
        }},
        {"voz-video", "Editor de voz", "Tirar o ruído, mudar a voz e cortar as pausas", Tool::Studio, Sign::Music, false, Paper::Voiced, {
            {"Toca na voz, na fita.", P::FilmVoice, Tap, {}, [](N, N b) { return b.picked > 0; }},
            {"Dentro de Som está o editor de voz.", P::FilmVocal, Tap, {}, [](N, N b) { return b.desk == 1; }},
            {"Escolhe uma voz pronta. Ouve-la logo a seguir.", P::DeskReady, Tap, {}, [](N a, N b) { return b.treated != a.treated; }},
            {"Aqui limpa-se a gravação.", P::DeskClean, Tap, {}, did},
            {"Roda o botão com o dedo: menos ou mais ruído tirado.", P::DeskNoise, Show::Pull, {}, [](N a, N b) { return !b.touching && b.treated != a.treated; }},
            {"E isto tira os silêncios e encosta as falas.", P::DeskPauses, Tap, {}, [](N a, N b) { return b.pieces > a.pieces; }},
            {"Fecha.", P::DeskOk, Tap, {}, [](N, N b) { return !b.desk; }},
        }},
        {"sons", "Efeitos sonoros", "Vuuu, soco, chuva, moeda e mais", Tool::Studio, Sign::Speaker, false, Paper::Edit, {
            {"Em Áudio estão os efeitos sonoros.", P::FilmFoley, Tap, {}, [](N, N b) { return b.desk == 2; }},
            {"Toca num para o ouvires.", P::DeskPad, Tap, {}, did},
            {"Fica no sítio da agulha.", P::DeskJoin, Tap, {}, [](N a, N b) { return b.pieces > a.pieces; }},
            {"Ouve o filme.", P::FilmPlay, Tap, {}, [](N, N b) { return b.playing; }},
        }},
        {"batida", "Cortar na batida", "Os cortes agarram-se à música", Tool::Studio, Sign::Music, false, Paper::Edit, {
            {"Toca na animação, na fita. Ela tem música.", P::FilmPiece, Tap, {}, [](N, N b) { return b.picked > 0; }},
            {"Aqui a app ouve a música e marca as batidas.", P::FilmBeats, Tap, {}, [](N, N b) { return b.beats; }},
            {"Os pontos amarelos são as batidas. O que levares ou cortares na fita agarra-se a elas. Vê o filme.", P::FilmPlay, Tap, {}, [](N, N b) { return b.playing; }},
        }},
        {"congelar", "Congelar e camada de ajuste", "Parar a imagem e pôr cor em tudo de uma vez", Tool::Studio, Sign::Check, false, Paper::Edit, {
            {"Toca na animação, na fita.", P::FilmPiece, Tap, {}, [](N, N b) { return b.picked > 0; }},
            {"O floco para a imagem neste instante.", P::FilmFreeze, Tap, {}, [](N, N b) { return b.frozen; }},
            {"Toca na régua, para largar o pedaço.", P::FilmRuler, Tap, {}, [](N, N b) { return b.picked == 0; }},
            {"A camada de ajuste fica por cima de tudo.", P::FilmCoat, Tap, {}, [](N, N b) { return b.coats > 0; }},
            {"Dá-lhe um filtro: muda tudo o que está por baixo.", P::FilmFilter, Tap, {}, [](N, N b) { return b.tinting == 1; }},
            {"Escolhe um.", P::FilmLook, Tap, {}, [](N, N b) { return b.look > 0; }},
        }},
        {"camara", "Câmara com profundidade", "Gravar uma viagem com o dedo", Tool::Camera, Sign::Check, false, Paper::Ball, {
            {"A câmara do filme mora no Studio. Toca aqui.", Spot::Studio, Show::Press, {}, [](N, N b) { return b.film; }},
            {"Toca no +.", Spot::FilmAdd, Show::Press, {}, [](N, N b) { return b.menu || b.moving; }},
            {"Escolhe \"Câmara do filme\".", Spot::FilmCamera, Show::Press, {}, [](N, N b) { return b.moving; }},
            {"Toca no botão vermelho. O filme só anda enquanto o dedo mexe.", Spot::FilmRecord, Show::Press, {}, [](N, N b) { return b.armed; }},
            {"Arrasta devagar: o que fazes com o dedo fica gravado.", Spot::None, Show::Draw, {0.35f, 0.5f, 0.5f, 0.42f, 0.65f, 0.5f}, [](N a, N b) { return !b.touching && b.keys > a.keys; }},
            {"Está gravado. Toca em Pronto.", Spot::FilmDone, Show::Press, {}, [](N, N b) { return !b.moving; }},
            {"Agora toca no desenho, na fita.", Spot::FilmPiece, Show::Press, {}, [](N, N b) { return b.picked > 0; }},
            {"Este botão diz a que distância ele está da câmara.", Spot::FilmDepth, Show::Press, {}, [](N, N b) { return b.deep; }},
            {"Puxa para Longe: assim ele anda menos do que a câmara.", Spot::FilmSlider, Show::Pull, {}, [](N, N b) { return !b.touching && b.depth > 0; }},
            {"Vê a viagem.", Spot::FilmPlay, Show::Press, {}, [](N, N b) { return b.playing; }},
        }},
        {"andar", "Andar num cenário 3D", "Passear lá dentro e gravar o passeio", Tool::Studio, Sign::Check, false, Paper::Room, {
            {"Arrasta o filme para olhares à volta.", P::None, Show::Draw, {0.4f, 0.3f, 0.55f, 0.32f}, [](N a, N b) { return !b.touching && b.posed != a.posed; }},
            {"Afasta dois dedos para andares em frente.", P::None, Show::Spread, {0.5f, 0.35f}, [](N a, N b) { return !b.touching && b.posed != a.posed; }},
            {"Agora o passeio. Escolhe o movimento.", P::FilmMove, Tap, {}, [](N, N b) { return b.moving; }},
            {"O losango guarda este sítio: é onde o passeio começa.", P::FilmKeep, Tap, {}, [](N, N b) { return b.keys > 0; }},
            {"Agora o botão vermelho: grava enquanto andas ou olhas.", P::FilmRecord, Tap, {}, [](N, N b) { return b.armed; }},
            {"Olha à volta ou anda. O filme corre enquanto os dedos estão pousados.", P::None, Show::Draw, {0.35f, 0.4f, 0.5f, 0.36f, 0.65f, 0.4f}, [](N a, N b) { return !b.touching && b.keys > a.keys; }},
            {"Está gravado. Toca em Pronto.", P::FilmDone, Tap, {}, [](N, N b) { return !b.moving; }},
            {"Vê o passeio.", P::FilmPlay, Tap, {}, [](N, N b) { return b.playing; }},
        }},
        {"cenario3d", "Cenário 3D", "Andar à volta e pôr o desenho lá dentro", Tool::Studio, Sign::Check, false, Paper::Room, {
            {"Este é um cenário 3D. Arrasta o filme para olhares à volta.", P::None, Show::Draw, {0.3f, 0.3f, 0.42f, 0.26f}, [](N a, N b) { return !b.touching && b.posed != a.posed; }},
            {"Com 2 dedos aproximas.", P::None, Show::Spread, {0.5f, 0.35f}, [](N a, N b) { return !b.touching && b.posed != a.posed; }},
            {"Agora toca no desenho, na fita.", P::FilmPiece, Tap, {}, did},
            {"Abre a distância.", P::FilmDepth, Tap, {}, [](N, N b) { return b.deep; }},
            {"Põe o desenho dentro do cenário: passa a ficar entre as coisas.", P::FilmSeat, Tap, {}, [](N a, N b) { return b.posed != a.posed; }},
            {"Leva-o mais para o fundo.", P::FilmSlider, Show::Pull, {}, [](N a, N b) { return !b.touching && b.depth != a.depth; }},
            {"Pronto.", P::FilmDone, Tap, {}, [](N, N b) { return !b.deep; }},
            {"Para usares um cenário teu, toca no +.", P::FilmAdd, Tap, {}, [](N, N b) { return b.menu; }},
            {"E escolhe \"Cenário 3D\". Aceita GLB, OBJ e outros.", P::FilmWorld, Tap, {}, did},
            {"Toca fora para fechar.", P::None, Show::None, {}, [](N, N b) { return !b.zip; }},
            {"Volta ao desenho.", P::FilmBack, Tap, {}, [](N, N b) { return !b.film; }},
            {"Aqui está ele frame a frame. Toca num frame para veres o cenário nesse momento.", P::SolidCell, Tap, {}, did},
            {"O cenário também se vê aqui. Abre os 3 pontos.", P::More, Tap, {}, [](N, N b) { return b.layerMenu; }},
            {"Escondes e mostras o 3D neste botão.", P::World3D, Tap, {}, did},
        }},
        {"importar", "Importar", "Imagens, vídeo, GIF e ZIP", Tool::Menu, Sign::Zip, true, Paper::Ball, {
            {"Abre o menu.", P::Menu, Tap, {}, [](N, N b) { return b.menu; }},
            {"Toca em \"Importar\" e escolhe imagens ou um vídeo da tua galeria.", P::Import, Tap, {}, did},
            {"Abre o menu.", P::Menu, Tap, {}, [](N, N b) { return b.menu; }},
            {"Aqui entra um ZIP com muitas imagens: cada uma vira um frame.", P::ImportZip, Tap, {}, [](N, N b) { return b.zip; }},
            {"Deste botão escolhes o ficheiro. Por agora, toca fora para fechar.", P::None, Show::None, {}, [](N, N b) { return !b.zip; }},
        }},
        {"referencia", "Imagem de referência", "Uma foto ao lado, para copiar", Tool::Reference, Sign::Check, false, Paper::Blank, {
            {"Este botão abre uma foto numa janela, só para olhares para ela. Toca e escolhe uma.", P::Reference, Tap, {}, did},
            {"Toca outra vez para a esconder ou mostrar. Segura nele para escolheres outra.", P::Reference, Tap, {}, did},
        }},
        {"guias", "Guias", "Linhas que não saem no vídeo", Tool::Menu, Sign::Check, false, Paper::Ball, {
            {"Abre o menu.", P::Menu, Tap, {}, [](N, N b) { return b.menu; }},
            {"Liga as guias.", P::Guides, Tap, {}, did},
            {"Ajudam a centrar o desenho. Abre o menu outra vez.", P::Menu, Tap, {}, [](N, N b) { return b.menu; }},
            {"E desliga-as.", P::Guides, Tap, {}, did},
        }},
        {"arrumar", "Arrumar o ecrã", "Mudar a barra e o painel de lado", Tool::Menu, Sign::Check, false, Paper::Ball, {
            {"Puxa esta pega até ao outro lado: as ferramentas mudam-se.", P::PanelTab, Show::Fill, {0.98f, 0.6f}, [](N a, N b) { return !b.touching && b.right != a.right; }},
            {"E esta leva a fita para o fundo do ecrã.", P::BarTab, Show::Fill, {0.6f, 0.95f}, [](N a, N b) { return !b.touching && b.bottom != a.bottom; }},
        }},
        {"exportar", "Exportar", "Vídeo, GIF ou PNG", Tool::Menu, Sign::Out, true, Paper::Ball, {
            {"Abre o menu.", Spot::Menu, Show::Press, {}, [](N, N b) { return b.menu; }},
            {"Toca em \"Exportar\".", Spot::Export, Show::Press, {}, [](N, N b) { return b.exporting; }},
            {"Está em vídeo. Toca em GIF, para mandares por mensagem.", P::ExportGif, Tap, {}, did},
            {"E em PNG saem as imagens, uma por frame.", P::ExportPng, Tap, {}, did},
            {"Com isto saem sem fundo.", P::ExportClear, Tap, {}, did},
            {"Aqui escolhes vídeo, GIF, PNG ou o projeto, e o tamanho. Toca fora para fechar.", Spot::None, Show::None, {}, [](N, N b) { return !b.exporting; }},
        }},
        {"foto-retocar", "Retocar uma foto", "Tirar manchas e avivar", Tool::Reference, Sign::Check, false, Paper::Photo, {
            {"Há uma mancha no céu. Toca em \"Retocar\".", P::PhotoRetouch, Tap, {}, [](N, N b) { return b.darkroom == 1 && b.developed; }},
            {"Pinta por cima da mancha e levanta o dedo.", P::None, Show::Draw, {0.225f, 0.25f, 0.275f, 0.25f}, [](N, N b) { return !b.touching && b.dabbed; }},
            {"Com esta as cores ficam mais vivas.", P::PhotoVivid, Tap, {}, [](N, N b) { return b.retouch == retouch::Vivid; }},
            {"Passa o dedo pelo monte.", P::None, Show::Draw, {0.35f, 0.8f, 0.65f, 0.8f}, [](N, N b) { return !b.touching && b.dabbed; }},
            {"Enquanto seguras aqui vês como era.", P::PhotoBefore, Tap, {}, did},
            {"Pronto. A foto original fica sempre guardada.", P::PhotoOk, Tap, {}, [](N, N b) { return !b.darkroom; }},
        }},
        {"foto-cortar", "Cortar e endireitar", "Escolher o que fica na foto", Tool::Reference, Sign::Check, false, Paper::Photo, {
            {"Toca em \"Cortar\".", P::PhotoSlice, Tap, {}, [](N, N b) { return b.darkroom == 2; }},
            {"Escolhe o quadrado. Os cantos também se puxam com o dedo.", P::PhotoSquare, Tap, {}, did},
            {"A foto está torta? Puxa até ficar direita.", P::PhotoLean, Show::Pull, {}, did},
            {"Este botão roda-a um quarto de volta.", P::PhotoTurn, Tap, {}, did},
            {"Confirma. O que ficou de fora não se perde: podes cortar outra vez.", P::PhotoOk, Tap, {}, [](N, N b) { return b.sliced; }},
        }},
        {"foto-cor", "Dar cor a uma foto", "Filtros e ajustes", Tool::Reference, Sign::Check, false, Paper::Photo, {
            {"Abre os filtros.", P::FilmFilter, Tap, {}, [](N, N b) { return b.tinting == 1; }},
            {"Escolhe um.", P::FilmLook, Tap, {}, [](N, N b) { return b.look > 0; }},
            {"Puxa para a esquerda: fica mais leve.", P::FilmSlider, Show::Back, {}, [](N a, N b) { return !b.touching && b.strength < a.strength; }},
            {"Aqui passas para os ajustes à mão.", P::FilmSwap, Tap, {}, [](N, N b) { return b.tinting == 2; }},
            {"Dá-lhe mais ou menos brilho.", P::FilmSlider, Show::Pull, {}, [](N a, N b) { return !b.touching && b.light != a.light; }},
            {"Fecha.", P::FilmDone, Tap, {}, [](N, N b) { return !b.tinting; }},
        }},
        {"foto-camadas", "Camadas numa foto", "Pôr formas, textos e outras fotos por cima", Tool::Reference, Sign::Check, false, Paper::Photo, {
            {"O + junta outra foto, um texto ou uma forma. Toca nele.", P::FilmAdd, Tap, {}, [](N, N b) { return b.menu; }},
            {"Junta uma forma.", P::FilmFigure, Tap, {}, [](N, N b) { return b.figure >= 0; }},
            {"Fecha.", P::FilmDone, Tap, {}, [](N, N b) { return b.tinting == 0; }},
            {"Arrasta-a para onde quiseres. Com 2 dedos cresce e roda.", P::None, Show::Draw, {0.5f, 0.5f, 0.65f, 0.35f}, [](N a, N b) { return !b.touching && b.posed != a.posed; }},
            {"Esconde-a.", P::PhotoEye, Tap, {}, [](N a, N b) { return b.hidden > a.hidden; }},
            {"E volta a mostrá-la.", P::PhotoEye, Tap, {}, [](N a, N b) { return b.hidden < a.hidden; }},
            {"Manda-a para trás da foto. Na fila de baixo também se arrastam as camadas.", P::PhotoDown, Tap, {}, [](N a, N b) { return b.order < a.order; }},
            {"Desfaz.", P::FilmUndo, Tap, {}, [](N a, N b) { return b.order > a.order; }},
        }},
        {"foto-exportar", "Guardar a foto", "JPG, PNG e fundo transparente", Tool::Reference, Sign::Out, true, Paper::Photo, {
            {"Toca aqui.", P::PhotoOut, Tap, {}, [](N, N b) { return b.exporting; }},
            {"O JPG serve para quase tudo. O PNG pode ficar sem fundo: toca nele.", P::ExportGif, Tap, {}, did},
            {"Aqui escolhes o tamanho e, em baixo, exportas para a galeria. Toca fora para fechar.", P::None, Show::None, {}, [](N, N b) { return !b.exporting; }},
        }},
        {"modelar", "Modelar em 3D", "Pôr formas e andar à volta delas", Tool::Fit, Sign::Cube, true, Paper::Solid, {
            {"Aqui fazes cenários 3D. Toca em Adicionar.", P::SolidAdd, Tap, {}, [](N, N b) { return b.solid.panel == 1; }},
            {"E escolhe o cubo.", P::SolidShape, Tap, {}, [](N a, N b) { return b.solid.things > a.solid.things; }},
            {"Puxa a seta verde: ele anda só para esse lado.", P::SolidArrow, Show::Pull, {}, [](N a, N b) { return !b.touching && b.solid.revision != a.solid.revision; }},
            {"Arrasta um dedo no vazio para andares à volta.", P::None, Show::Draw, {0.24f, 0.72f, 0.4f, 0.72f}, [](N a, N b) { return !b.touching && std::fabs(b.solid.turn - a.solid.turn) > 0.1f; }},
            {"Com 2 dedos aproximas, afastas e levas a vista.", P::None, Show::Spread, {0.3f, 0.6f}, [](N a, N b) { return !b.touching && std::fabs(b.solid.far - a.solid.far) > a.solid.far * 0.08f; }},
            {"Perdeste-o de vista? Este botão volta a mostrá-lo.", P::SolidFit, Tap, {}, did},
            {"Aqui passas a rodar em vez de mover. Por baixo está o de mudar o tamanho.", P::SolidTurn, Tap, {}, did},
            {"Puxa o aro azul para rodares o cubo.", P::SolidRound, Show::Pull, {}, [](N a, N b) { return !b.touching && b.solid.revision != a.solid.revision; }},
            {"Enganaste-te? Toca com 2 dedos ao mesmo tempo para desfazer.", P::None, Show::Two, {0.3f, 0.6f}, [](N a, N b) { return b.solid.revision != a.solid.revision; }},
        }},
        {"faces", "Mudar uma forma", "Esticar faces, pintar e suavizar", Tool::Fit, Sign::Cube, true, Paper::SolidCube, {
            {"Este botão diz no que estás a mexer. Toca para mudares.", P::SolidDesk, Tap, {}, [](N, N b) { return b.solid.panel == 13; }},
            {"Escolhe Editar: passas a mexer nas faces.", P::SolidFaces, Tap, {}, [](N, N b) { return b.solid.mode == 3; }},
            {"Toca na face de cima.", P::SolidTop, Tap, {}, [](N, N b) { return b.solid.picked > 0; }},
            {"Extrudar faz a face crescer. Toca.", P::SolidExtrude, Tap, {}, [](N, N b) { return b.solid.panel == 6; }},
            {"Arrasta para lhe dares a altura.", P::SolidAmount, Show::Pull, {}, [](N a, N b) { return !b.touching && b.solid.revision != a.solid.revision; }},
            {"E confirma.", P::SolidDone, Tap, {}, [](N, N b) { return b.solid.panel != 6; }},
            {"Aqui muda-se a cor do que está escolhido.", P::SolidColor, Tap, {}, [](N, N b) { return b.solid.panel == 2; }},
            {"Escolhe uma. Ao lado está o metal, o brilho e a transparência.", P::SolidInk, Tap, {}, did},
            {"Toca outra vez no botão do modo.", P::SolidDesk, Tap, {}, [](N, N b) { return b.solid.panel == 13; }},
            {"E volta ao objeto inteiro.", P::SolidWhole, Tap, {}, [](N, N b) { return b.solid.mode == 0; }},
            {"Suavizar arredonda-o todo.", P::SolidSoft, Tap, {}, [](N, N b) { return b.solid.panel == 4; }},
            {"Escolhe quanto. Dá para voltares atrás quando quiseres.", P::SolidLevel, Tap, {}, did},
            {"A cena guarda-se sozinha. Para a usares numa animação: Studio, +, Cenário 3D.", P::None, Show::None, {}, [](N, N) { return false; }},
        }},
        {"cantos", "Cantos redondos", "Chanfrar as arestas de uma forma", Tool::Fit, Sign::Cube, true, Paper::SolidCube, {
            {"Este botão diz no que estás a mexer. Toca para mudares.", P::SolidDesk, Tap, {}, [](N, N b) { return b.solid.panel == 13; }},
            {"Escolhe Editar.", P::SolidFaces, Tap, {}, [](N, N b) { return b.solid.mode == 3; }},
            {"Ao lado escolhes pontos, arestas ou faces. Toca nas arestas.", P::SolidEdges, Tap, {}, [](N, N b) { return b.solid.mode == 2; }},
            {"Escolhe-as todas.", P::SolidAll, Tap, {}, [](N, N b) { return b.solid.picked > 1; }},
            {"Chanfrar corta os cantos. Toca.", P::SolidBevel, Tap, {}, [](N, N b) { return b.solid.panel == 6; }},
            {"Toca no +: a cada toque fica mais redondo.", P::SolidMore, Tap, {}, [](N a, N b) { return b.solid.revision != a.solid.revision; }},
            {"Arrasta para escolheres o tamanho.", P::SolidAmount, Show::Pull, {}, [](N a, N b) { return !b.touching && b.solid.revision != a.solid.revision; }},
            {"E confirma.", P::SolidDone, Tap, {}, [](N, N b) { return b.solid.panel != 6; }},
        }},
        {"moldar", "Moldar em 3D", "Torcer, dobrar e repetir uma peça inteira", Tool::Fit, Sign::Cube, true, Paper::SolidCube, {
            {"Moldar tem as ferramentas que mudam a peça toda. Toca.", P::SolidForge, Tap, {}, [](N, N b) { return b.solid.panel == 18; }},
            {"Escolhe Torcer.", P::SolidTwist, Tap, {}, [](N, N b) { return b.solid.panel == 6; }},
            {"Arrasta para escolheres quanto torce.", P::SolidAmount, Show::Pull, {}, [](N a, N b) { return !b.touching && b.solid.revision != a.solid.revision; }},
            {"E confirma.", P::SolidDone, Tap, {}, [](N, N b) { return b.solid.panel != 6; }},
            {"Abre outra vez Moldar.", P::SolidForge, Tap, {}, [](N, N b) { return b.solid.panel == 18; }},
            {"Em fila repete a peça: serve para cercas, janelas e colunas.", P::SolidChain, Tap, {}, [](N, N b) { return b.solid.panel == 6; }},
            {"Toca no + para pores mais uma.", P::SolidMore, Tap, {}, [](N a, N b) { return b.solid.revision != a.solid.revision; }},
            {"Arrasta para as afastares ou juntares.", P::SolidAmount, Show::Pull, {}, [](N a, N b) { return !b.touching && b.solid.revision != a.solid.revision; }},
            {"E confirma.", P::SolidDone, Tap, {}, [](N, N b) { return b.solid.panel != 6; }},
        }},
        {"exportar3d", "Exportar em 3D", "Levar a cena para outra app: GLB, GLTF, OBJ ou STL", Tool::Fit, Sign::Cube, true, Paper::SolidCube, {
            {"Abre os três pontos.", P::SolidGear, Tap, {}, [](N, N b) { return b.solid.panel == 15; }},
            {"Toca em Exportar.", P::SolidSend, Tap, {}, [](N, N b) { return b.solid.panel == 22; }},
            {"Escolhe o formato. O GLB serve quase sempre: leva as cores, as texturas e a animação. O ficheiro fica nas Transferências.", P::None, Show::None, {}, [](N, N) { return false; }},
        }},
        {"materiais", "Materiais e luz", "Dar textura às peças e mudar a luz da cena", Tool::Fit, Sign::Cube, true, Paper::SolidCube, {
            {"A cor e o material do cubo estão aqui.", P::SolidColor, Tap, {}, [](N, N b) { return b.solid.panel == 2; }},
            {"Passa para Material.", P::SolidTab, Tap, {}, [](N, N b) { return b.solid.panel == 16; }},
            {"Escolhe a pedra. A cor muda-se depois, à vontade.", P::SolidFabric, Tap, {}, [](N a, N b) { return b.solid.revision != a.solid.revision; }},
            {"Neste menu está a luz da cena.", P::SolidGear, Tap, {}, [](N, N b) { return b.solid.panel == 15; }},
            {"Toca em Luz.", P::SolidLight, Tap, {}, [](N, N b) { return b.solid.panel == 17; }},
            {"Experimenta o pôr do sol.", P::SolidMood, Tap, {}, [](N a, N b) { return b.solid.revision != a.solid.revision; }},
            {"E liga o céu.", P::SolidSky, Tap, {}, [](N a, N b) { return b.solid.revision != a.solid.revision; }},
            {"O Cinema junta brilho, sombra onde as peças se tocam e arrasto no que se mexe depressa. O arrasto só se vê no filme exportado.", P::None, Show::None, {}, [](N, N) { return false; }},
        }},
        {"imagem3d", "Uma imagem numa peça", "Pôr uma fotografia ou um desenho teu num objeto 3D", Tool::Fit, Sign::Cube, true, Paper::SolidArt, {
            {"A cor, o material e a imagem do cubo estão aqui.", P::SolidColor, Tap, {}, [](N, N b) { return b.solid.panel == 2; }},
            {"Passa para Imagem.", P::SolidPicture, Tap, {}, [](N, N b) { return b.solid.panel == 20; }},
            {"Adicionar abre a tua galeria. Para experimentar, usa esta que já cá está.", P::SolidArt, Tap, {}, [](N a, N b) { return b.solid.revision != a.solid.revision; }},
            {"A imagem pode vir à volta, de frente, enrolada ou em esfera. Escolhe De frente.", P::SolidCast, Tap, {}, [](N a, N b) { return b.solid.revision != a.solid.revision; }},
            {"Arrasta para a pôr maior ou mais pequena.", P::SolidKnob, Show::Pull, {}, [](N a, N b) { return !b.touching && b.solid.revision != a.solid.revision; }},
            {"Relevo faz o claro da imagem subir. Uma vez mostra-a sem repetir, como um autocolante.", P::None, Show::None, {}, [](N, N) { return false; }},
        }},
        {"animar3d", "Animar em 3D", "Pôr os objetos e a câmara a mexer", Tool::Fit, Sign::Cube, true, Paper::SolidCube, {
            {"Este botão diz no que estás a mexer. Toca para mudares.", P::SolidDesk, Tap, {}, [](N, N b) { return b.solid.panel == 13; }},
            {"Escolhe Animar: em baixo abre-se a linha do tempo.", P::SolidFilm, Tap, {}, [](N, N b) { return b.solid.mode == 5; }},
            {"Puxa a agulha para a frente: é o momento a que o cubo vai chegar.", P::SolidNeedle, Show::Pull, {}, [](N a, N b) { return !b.touching && b.solid.frame > a.solid.frame + 5; }},
            {"Agora puxa a seta. O sítio dele fica marcado sozinho.", P::SolidArrow, Show::Pull, {}, [](N a, N b) { return !b.touching && b.solid.keys > a.solid.keys; }},
            {"Toca aqui para veres.", P::SolidPlay, Tap, {}, [](N, N b) { return b.solid.playing; }},
            {"E outra vez, para parar.", P::SolidPlay, Tap, {}, [](N, N b) { return !b.solid.playing; }},
            {"A câmara também se anima. Toca, e passas a ver por ela.", P::SolidLens, Tap, {}, [](N, N b) { return b.solid.through; }},
            {"Anda à volta com um dedo: essa vista fica marcada.", P::None, Show::Draw, {0.24f, 0.5f, 0.4f, 0.5f}, [](N a, N b) { return !b.touching && b.solid.sights > a.solid.sights; }},
            {"Vê o filme pela câmara.", P::SolidPlay, Tap, {}, [](N, N b) { return b.solid.playing; }},
        }},
        {"esculpir", "Esculpir", "Dar forma com pincéis, como em barro", Tool::Fit, Sign::Cube, true, Paper::SolidBall, {
            {"Este botão diz no que estás a mexer. Toca para mudares.", P::SolidDesk, Tap, {}, [](N, N b) { return b.solid.panel == 13; }},
            {"Escolhe Esculpir: a esfera passa a ser de barro.", P::SolidSculpt, Tap, {}, [](N, N b) { return b.solid.mode == 4 && b.solid.ready; }},
            {"Arrasta por cima dela para pores mais barro.", P::SolidClay, Show::Pull, {}, [](N a, N b) { return !b.touching && b.solid.revision != a.solid.revision; }},
            {"Este botão faz ao contrário: o pincel passa a tirar.", P::SolidInvert, Tap, {}, did},
            {"Toca outra vez, para voltar a pôr.", P::SolidInvert, Tap, {}, did},
            {"Para fazeres os dois lados ao mesmo tempo, abre a simetria.", P::SolidEven, Tap, {}, [](N, N b) { return b.solid.panel == 8; }},
            {"E liga o Y.", P::SolidSide, Tap, {}, [](N, N b) { return (b.solid.even & 1) != 0; }},
            {"Escolhe Agarrar, que puxa a peça inteira.", P::SolidMould, Tap, {}, [](N, N b) { return b.solid.brush == 7; }},
            {"Puxa: o outro lado faz o mesmo.", P::SolidClay, Show::Pull, {}, [](N a, N b) { return !b.touching && b.solid.revision != a.solid.revision; }},
            {"Se ficar áspero, usa Alisar.", P::SolidSmooth, Tap, {}, [](N, N b) { return b.solid.brush == 6; }},
            {"Ao lado estão o tamanho e a força. Fora da peça, um dedo anda à volta dela.", P::None, Show::Draw, {0.24f, 0.72f, 0.4f, 0.72f}, [](N a, N b) { return !b.touching && std::fabs(b.solid.turn - a.solid.turn) > 0.1f; }},
            {"Esticaste muito e faltam pontos? Abre o detalhe.", P::SolidDetail, Tap, {}, [](N, N b) { return b.solid.panel == 7; }},
            {"Nova malha espalha-os outra vez por igual, com o detalhe do cursor.", P::SolidRemake, Tap, {}, [](N a, N b) { return b.solid.ready && b.solid.revision != a.solid.revision; }},
        }},
        {"pinceis3d", "Pincéis de 3D", "Rocha, escamas, cordas e costuras com o dedo", Tool::Fit, Sign::Cube, true, Paper::SolidBall, {
            {"Este botão diz no que estás a mexer. Toca para mudares.", P::SolidDesk, Tap, {}, [](N, N b) { return b.solid.panel == 13; }},
            {"Escolhe Esculpir: a esfera passa a ser de barro.", P::SolidSculpt, Tap, {}, [](N, N b) { return b.solid.mode == 4 && b.solid.ready; }},
            {"Os pincéis estão em famílias. Toca aqui para as veres.", P::SolidShelf, Tap, {}, [](N, N b) { return b.solid.panel == 19; }},
            {"Superfície enche a peça de rocha, escamas, casca e mais.", P::SolidSkin, Tap, {}, [](N, N b) { return b.solid.brush >= 19 && b.solid.brush < 31; }},
            {"Arrasta por cima da bola.", P::SolidClay, Show::Pull, {}, [](N a, N b) { return !b.touching && b.solid.revision != a.solid.revision; }},
            {"Abre outra vez as famílias.", P::SolidShelf, Tap, {}, [](N, N b) { return b.solid.panel == 19; }},
            {"Detalhes segue o dedo: cordas, correntes, fechos, costuras.", P::SolidTrim, Tap, {}, [](N, N b) { return b.solid.brush >= 31; }},
            {"Faz um risco na bola.", P::SolidClay, Show::Pull, {}, [](N a, N b) { return !b.touching && b.solid.revision != a.solid.revision; }},
        }},
    };
    return all;
}
/** A ferramenta do Pro que a lição ensina; -1 = é de toda a gente. As lições são todas abertas: experimentar é que dá vontade. */
inline int toolOf(const Lesson& l) {
    static const std::pair<const char*, int> all[] = {{"ossos", pro::Bones}, {"ikfk", pro::Bones}, {"boneco", pro::Bones}, {"malha", pro::Mesh}, {"malhamao", pro::Mesh},
                                                      {"voz", pro::Voice}, {"boca", pro::Voice}, {"camara", pro::Camera}, {"modelar", pro::Solid}, {"faces", pro::Solid}, {"esculpir", pro::Solid}};
    for (const auto& a : all) if (std::string(l.id) == a.first) return a.second;
    return -1;
}
inline const Lesson* find(int i) { return i < 0 || i >= static_cast<int>(lessons().size()) ? nullptr : &lessons()[static_cast<size_t>(i)]; }

}  // namespace studio::learn
