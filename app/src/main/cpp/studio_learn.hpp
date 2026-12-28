// Os tutoriais: aprende-se a fazer. Cada lição abre uma folha de treino na app verdadeira, diz uma coisa de cada vez, marca o botão certo e
// mostra o gesto com um dedo animado; só avança quando a pessoa o faz mesmo. Nada fica bloqueado: pode-se mexer em tudo, saltar ou sair.
//
// Aqui estão as lições e o cartão. Quem sabe onde estão os botões e o que mudou é a interface (Ui::spotBox, Ui::learnNow).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "studio_lang.hpp"
#include "studio_glyphs.hpp"
#include "studio_signs.hpp"

namespace studio::learn {

using ui::Box;
using ui::Painter;
using ui::Sign;
using ui::Tool;
namespace theme = ui::theme;

/** Os botões que uma lição pode marcar. */
enum class Spot : int {
    None, Brush, Eraser, Lasso, Swatch, Fit, More, AddLayer, AddSound, Layer, Effects, Motion, Clip, AddFrame, Play, Hold, Menu, Export, Wand, AreaFill,
    Studio, FilmAdd, FilmList, FilmRow, FilmPlay, FilmBack, FilmCamera, FilmRecord, FilmDone, FilmPiece, FilmDepth, FilmSlider, MoveNext, MoveKey, MovePlay, MoveDone
};
/** O gesto que o dedo animado mostra. Os sítios são na folha, de 0 a 1. */
enum class Show : int { None, Press, Twice, Draw, Two, Three, Spread, Fill, Pull, Still };
/** Com que começa a folha. */
enum class Paper : int { Blank, Shapes, Ball };

/** O que se passa na app, num instante. */
struct Now {
    int ink = 0, rubbed = 0, fills = 0;  // no desenho do frame atual
    int layers = 0, frames = 0, frame = 0, keys = 0, sounds = 0, pieces = 0, drops = 0;
    size_t picked = 0;
    uint64_t placed = 0;
    float zoom = 1.f, width = 0.f;
    uint32_t color = 0;
    std::string brush;
    bool pen = false, eraser = false, lasso = false, wand = false, area = false, playing = false, moving = false, film = false, touching = false, styled = false;
    bool library = false, settings = false, colors = false, layerMenu = false, props = false, effects = false, menu = false, exporting = false;
    bool armed = false, deep = false;  // no Studio: pronto a gravar o gesto; a escolher a distância
    int depth = 0;
};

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
}  // namespace detail

inline const std::vector<Lesson>& lessons() {
    using N = const Now&;
    using detail::ring;
    using detail::wave;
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
        {"cores", "Cores e balde", "Escolher e encher", Tool::Swatch, Sign::Check, false, Paper::Blank, {
            {"Esta é a tua cor. Toca nela.", Spot::Swatch, Show::Press, {}, [](N, N b) { return b.colors; }},
            {"Arrasta na roda até encontrares uma cor bonita.", Spot::None, Show::None, {}, [](N a, N b) { return !b.touching && b.color != a.color; }},
            {"Toca fora para fechar. Depois desenha uma bola bem fechada.", Spot::None, Show::Draw, ring(0.5f, 0.52f, 0.12f, 0.2f), [](N a, N b) { return b.ink > a.ink; }},
            {"Arrasta a cor até ao meio da bola e larga: fica cheia.", Spot::Swatch, Show::Fill, {0.5f, 0.52f}, [](N a, N b) { return b.fills > a.fills; }},
            {"Para apanhares uma cor da folha, segura o dedo parado 2 segundos em cima dela e larga.", Spot::None, Show::Still, {0.5f, 0.52f}, [](N a, N b) { return b.drops > a.drops; }},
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
        {"camadas", "Camadas", "Desenhar sem estragar", Tool::More, Sign::Check, false, Paper::Shapes, {
            {"As camadas são folhas transparentes empilhadas. Toca nos 3 pontos.", Spot::More, Show::Press, {}, [](N, N b) { return b.layerMenu; }},
            {"Escolhe \"Adicionar camada\".", Spot::AddLayer, Show::Press, {}, [](N a, N b) { return b.layers > a.layers; }},
            {"Desenha por cima. A camada de baixo não se estraga.", Spot::None, Show::Draw, wave(), [](N a, N b) { return b.ink > a.ink; }},
            {"Toca na camada escolhida para veres o que se pode fazer com ela.", Spot::Layer, Show::Press, {}, [](N, N b) { return b.props; }},
            {"Abre \"Efeitos\".", Spot::Effects, Show::Press, {}, [](N, N b) { return b.effects; }},
            {"Liga a máscara de corte: esta camada só se vê onde há desenho em baixo.", Spot::Clip, Show::Press, {}, [](N, N b) { return b.styled; }},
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
        {"movimento", "Movimento", "Um desenho anda sozinho", Tool::Camera, Sign::Check, false, Paper::Ball, {
            {"Primeiro mais tempo: puxa esta pega para o lado.", Spot::Hold, Show::Pull, {}, [](N a, N b) { return !b.touching && b.frames >= a.frames + 3; }},
            {"Toca na camada escolhida.", Spot::Layer, Show::Press, {}, [](N, N b) { return b.props; }},
            {"Escolhe \"Movimento\".", Spot::Motion, Show::Press, {}, [](N, N b) { return b.moving; }},
            {"Arrasta a bola um bocadinho. O sítio dela fica marcado neste frame.", Spot::None, Show::Draw, {0.25f, 0.5f, 0.3f, 0.5f}, [](N a, N b) { return !b.touching && b.keys > a.keys; }},
            {"Desliza esta régua até outro frame.", Spot::MoveKey, Show::None, {}, [](N a, N b) { return !b.touching && b.frame != a.frame; }},
            {"Arrasta a bola para o outro lado da folha.", Spot::None, Show::Draw, {0.3f, 0.5f, 0.72f, 0.4f}, [](N a, N b) { return !b.touching && b.keys > a.keys; }},
            {"Vê-a a andar sozinha!", Spot::MovePlay, Show::Press, {}, [](N, N b) { return b.playing; }},
        }},
        {"som", "Som", "Juntar música ou voz", Tool::More, Sign::Music, true, Paper::Ball, {
            {"O som também mora nos 3 pontos.", Spot::More, Show::Press, {}, [](N, N b) { return b.layerMenu; }},
            {"Escolhe \"Adicionar som\" e depois um ficheiro do teu telemóvel.", Spot::AddSound, Show::Press, {}, [](N a, N b) { return b.sounds > a.sounds; }},
            {"Aqui está ele. Toca em reproduzir para o ouvires com a animação.", Spot::Play, Show::Press, {}, [](N, N b) { return b.playing; }},
        }},
        {"studio", "Modo Studio", "Juntar animações num filme", Tool::Studio, Sign::Check, false, Paper::Ball, {
            {"No Studio juntas várias animações num só filme. Toca aqui.", Spot::Studio, Show::Press, {}, [](N, N b) { return b.film; }},
            {"Toca no + para pores alguma coisa no filme.", Spot::FilmAdd, Show::Press, {}, [](N a, N b) { return b.pieces > a.pieces || b.menu; }},
            {"Escolhe uma animação que já exista.", Spot::FilmList, Show::Press, {}, [](N a, N b) { return b.pieces > a.pieces || !b.film; }},
            {"Vê o filme.", Spot::FilmPlay, Show::Press, {}, [](N, N b) { return b.playing || !b.film; }},
            {"Esta seta leva-te de volta ao desenho.", Spot::FilmBack, Show::Press, {}, [](N, N b) { return !b.film; }},
        }},
        {"camara", "Câmara com profundidade", "Gravar uma viagem com o dedo", Tool::Camera, Sign::Check, false, Paper::Ball, {
            {"A câmara do filme mora no Studio. Toca aqui.", Spot::Studio, Show::Press, {}, [](N, N b) { return b.film; }},
            {"Toca no +.", Spot::FilmAdd, Show::Press, {}, [](N, N b) { return b.menu || b.moving; }},
            {"Escolhe \"Câmara\".", Spot::FilmCamera, Show::Press, {}, [](N, N b) { return b.moving; }},
            {"Toca no botão vermelho. O filme só anda enquanto o dedo mexe.", Spot::FilmRecord, Show::Press, {}, [](N, N b) { return b.armed; }},
            {"Arrasta devagar: o que fazes com o dedo fica gravado.", Spot::None, Show::Draw, {0.35f, 0.5f, 0.5f, 0.42f, 0.65f, 0.5f}, [](N a, N b) { return !b.touching && b.keys > a.keys; }},
            {"Está gravado. Toca em Pronto.", Spot::FilmDone, Show::Press, {}, [](N, N b) { return !b.moving; }},
            {"Agora toca no desenho, na fita.", Spot::FilmPiece, Show::Press, {}, [](N, N b) { return b.picked > 0; }},
            {"Este botão diz a que distância ele está da câmara.", Spot::FilmDepth, Show::Press, {}, [](N, N b) { return b.deep; }},
            {"Puxa para Longe: assim ele anda menos do que a câmara.", Spot::FilmSlider, Show::Pull, {}, [](N, N b) { return !b.touching && b.depth > 0; }},
            {"Vê a viagem.", Spot::FilmPlay, Show::Press, {}, [](N, N b) { return b.playing; }},
        }},
        {"exportar", "Exportar", "Vídeo, GIF ou PNG", Tool::Menu, Sign::Out, true, Paper::Ball, {
            {"Abre o menu.", Spot::Menu, Show::Press, {}, [](N, N b) { return b.menu; }},
            {"Toca em \"Exportar\".", Spot::Export, Show::Press, {}, [](N, N b) { return b.exporting; }},
            {"Aqui escolhes vídeo, GIF, PNG ou o projeto, e o tamanho. Toca fora para fechar.", Spot::None, Show::None, {}, [](N, N b) { return !b.exporting; }},
        }},
    };
    return all;
}
inline const Lesson* find(int i) { return i < 0 || i >= static_cast<int>(lessons().size()) ? nullptr : &lessons()[static_cast<size_t>(i)]; }

/** O que o cartão pediu. */
enum class Ask : int { None, Leave, Next };

/** Quem conduz uma lição. */
class Coach {
public:
    static constexpr int64_t kCheerMs = 700, kLoopMs = 2200, kFrameMs = 33;

    Coach(const float& density, const font::Font& letters) : d_(density), font_(letters) {}
    bool on() const { return lesson_ != nullptr; }
    int index() const { return index_; }
    int step() const { return step_; }
    bool finished() const { return lesson_ && step_ >= static_cast<int>(lesson_->steps.size()); }
    const Step* now() const { return lesson_ && !finished() ? &lesson_->steps[static_cast<size_t>(step_)] : nullptr; }
    void start(int i) { lesson_ = find(i); index_ = i; step_ = 0; fresh_ = true; cheer_ = 0; ask_ = Ask::None; ptr_ = -1; honest_ = true; }
    void stop() { lesson_ = nullptr; ptr_ = -1; }
    Ask take() { return std::exchange(ask_, Ask::None); }
    /** Chegou ao fim a fazer pelo menos uma coisa (saltar tudo não conta como aprendida). */
    bool learned() const { return finished() && honest_; }

    /** true = é preciso voltar a desenhar. */
    bool tick(const Now& n, int64_t t) {
        if (!lesson_) return false;
        t_ = t;
        bool redraw = false;
        if (fresh_ && !n.touching) { from_ = n; fresh_ = false; began_ = t; redraw = true; }
        if (const Step* s = now(); s && !fresh_ && !cheer_ && s->done(from_, n)) { cheer_ = t; redraw = true; }
        if (cheer_ && t - cheer_ >= kCheerMs) { cheer_ = 0; ++step_; fresh_ = true; if (finished()) { fresh_ = false; began_ = t; } redraw = true; }
        busy_ = n.touching || n.playing;
        const bool shows = (now() && !busy_ && !cheer_ && (now()->show != Show::None || now()->spot != Spot::None)) || cheer_;
        if (shows && t - drawn_ >= kFrameMs) { drawn_ = t; redraw = true; }
        return redraw;
    }
    bool moving() const { return lesson_ && !busy_; }

    /** Um toque no cartão. false = não é com ele. */
    bool touch(int action, int id, float x, float y) {
        if (!lesson_) return false;
        if (action == 0) {
            if (ptr_ >= 0 || !card_.has(x, y)) return false;
            ptr_ = id;
            down_ = keyAt(x, y);
            return true;
        }
        if (action == 3) { ptr_ = -1; down_ = -1; return false; }
        if (id != ptr_) return false;
        if (action != 2) return true;
        const int k = down_;
        ptr_ = down_ = -1;
        if (k < 0 || keyAt(x, y) != k) return true;
        if (k == 0) ask_ = Ask::Leave;
        else if (finished()) ask_ = Ask::Next;
        else { honest_ = honest_ && step_ > 0; cheer_ = 0; ++step_; fresh_ = !finished(); }
        return true;
    }
    Box card() const { return card_; }
    /** 0: sair; 1: saltar este passo ou, no fim, a lição seguinte. */
    Box keyBox(int k) const { return keys_[k]; }

    /** [w] x [h]: o ecrã; [target]: o botão marcado; [open]: o painel aberto; [sheet]: a folha no ecrã (cantos). */
    void draw(Painter& g, float w, float h, float top, float bottom, const Box& target, const Box& open, const Xform& view, float sw, float sh, const std::function<void(Painter&, const Box&, float)>& back) {
        if (!lesson_) return;
        const Step* s = now();
        Box path{};  // por onde o dedo vai passar na folha: o cartão não pode estar lá
        if (s && !s->way.empty()) {
            float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
            for (size_t i = 0; i + 1 < s->way.size(); i += 2) {
                float x, y;
                view.apply(s->way[i] * sw, s->way[i + 1] * sh, &x, &y);
                x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y);
            }
            path = Box{x0 - dp(12), y0 - dp(12), x1 - x0 + dp(24), y1 - y0 + dp(24)};
        }
        place(w, h, top, bottom, target, open, path);
        back(g, card_, dp(theme::kPanel));
        const float ts = dp(13);
        float y = card_.y + dp(12);
        if (s) {
            const int n = static_cast<int>(lesson_->steps.size());
            const float dot = dp(5), gap = dp(5);
            for (int i = 0; i < n; ++i) g.circle(card_.x + dp(16) + static_cast<float>(i) * (dot + gap) + dot * 0.5f, y + dot * 0.5f, dot * 0.5f, i < step_ || (i == step_ && cheer_) ? theme::kBlue : i == step_ ? theme::kInk : theme::kOutline);
        }
        y += dp(5 + 15);
        for (const std::string& l : lines_) { g.text(font_, l, card_.x + dp(16), y + dp(3), ts, theme::kInk); y += dp(17); }
        g.line(keys_[0].x + dp(11), keys_[0].y + dp(11), keys_[0].x + keys_[0].w - dp(11), keys_[0].y + keys_[0].h - dp(11), dp(1.8f), theme::kSoft);
        g.line(keys_[0].x + dp(11), keys_[0].y + keys_[0].h - dp(11), keys_[0].x + keys_[0].w - dp(11), keys_[0].y + dp(11), dp(1.8f), theme::kSoft);
        const Box& k = keys_[1];
        if (cheer_) {
            g.circle(k.x + k.w * 0.5f, k.y + k.h * 0.5f, dp(12), theme::kBlue);
            ui::sign(g, Sign::Check, k, dp(16), theme::kWhite);
        } else if (k.w > 0) {
            const char* const name = s ? tr("Saltar") : tr("Próxima lição");
            if (!s) g.rrect(k, dp(theme::kKey), theme::kBlue);
            const float z = dp(12);
            g.text(font_, name, k.x + (k.w - font_.width(name, z)) * 0.5f, k.y + k.h * 0.5f + z * 0.36f, z, s ? theme::kSoft : theme::kWhite);
        }
        if (s && !cheer_ && !busy_ && (target.w > 0 || open.w <= 0)) finger(g, *s, target, view, sw, sh);
    }

private:
    float dp(float v) const { return v * d_; }
    int keyAt(float x, float y) const { for (int k = 0; k < 2; ++k) if (keys_[k].has(x, y)) return k; return -1; }
    static float overlap(const Box& a, const Box& b) {
        const float w = std::min(a.x + a.w, b.x + b.w) - std::max(a.x, b.x), h = std::min(a.y + a.h, b.y + b.h) - std::max(a.y, b.y);
        return w > 0 && h > 0 ? w * h : 0.f;
    }
    void wrap(const std::string& s, float size, float room) {
        lines_.clear();
        std::string line;
        for (size_t i = 0; i <= s.size();) {
            const size_t e = std::min(s.find(' ', i), s.size());
            const std::string word = s.substr(i, e - i), next = line.empty() ? word : line + " " + word;
            if (!line.empty() && font_.width(next, size) > room) { lines_.push_back(line); line = word; } else line = next;
            i = e + 1;
        }
        if (!line.empty()) lines_.push_back(line);
    }
    /** O cartão fica onde menos tapa: o botão marcado nunca, o painel aberto e o meio da folha o menos possível. */
    void place(float w, float h, float top, float bottom, const Box& target, const Box& open, const Box& path) {
        float least = 1e30f, best = dp(316);
        for (const float wide : {std::min(dp(316), w - dp(16)), dp(216)}) if (const float c = fit(wide, w, h, top, bottom, target, open, path); c < least) { least = c; best = wide; }
        fit(best, w, h, top, bottom, target, open, path);
        keys_[0] = Box{card_.x + card_.w - dp(34), card_.y + dp(1), dp(33), dp(33)};
        keys_[1] = now() ? Box{card_.x + card_.w - dp(64), card_.y + card_.h - dp(32), dp(58), dp(30)} : Box{card_.x + card_.w - dp(128), card_.y + card_.h - dp(40), dp(116), dp(32)};
        if (finished() && !find(index_ + 1)) keys_[1] = {};
    }
    /** O melhor sítio para um cartão com [wide] de largura; devolve quanto tapa. */
    float fit(float wide, float w, float h, float top, float bottom, const Box& target, const Box& open, const Box& path) {
        const Step* s = now();
        wrap(s ? std::string(tr(s->text)) : lang::with(tr("Já sabes! %: feito."), {tr(lesson_->name)}), dp(13), wide - dp(32 + 12));
        const float tall = dp(5 + 12 + 15 + 8) + static_cast<float>(lines_.size()) * dp(17) + (s ? dp(12) : dp(30));
        const float xs[3] = {(w - wide) * 0.5f, w - wide - dp(8), dp(8)}, ys[3] = {h - bottom - tall - dp(8), top + dp(8), (h - tall) * 0.5f};
        const Box aim{target.x - dp(14), target.y - dp(14), target.w + dp(28), target.h + dp(28)};
        float least = 1e30f;
        for (int j = 0; j < 3; ++j)
            for (int i = 0; i < 3; ++i) {
                const Box b{std::round(xs[i]), std::round(ys[j]), wide, tall};
                float cost = static_cast<float>(j * 3 + i) * dp(4) * dp(4) + overlap(b, open) * 2.f + overlap(b, path) * 6.f + (wide < dp(300) ? dp(40) * dp(40) : 0.f) + (j == 2 && i == 0 ? 1e8f : 0.f);
                if (target.w > 0) cost += overlap(b, aim) * 40.f;
                if (cost < least) { least = cost; card_ = b; }
            }
        return least;
    }
    void dab(Painter& g, float x, float y, float press) const {
        g.circle(x, y, dp(17 - 3 * press), (theme::kBlue & 0xFFFFFFu) | (static_cast<uint32_t>(50 + 60 * press) << 24));
        g.circle(x, y, dp(10), (theme::kBlue & 0xFFFFFFu) | (static_cast<uint32_t>(120 + 110 * press) << 24));
        g.border(Box{x - dp(10), y - dp(10), dp(20), dp(20)}, dp(10), dp(1.5f), theme::kWhite);
    }
    void finger(Painter& g, const Step& s, const Box& target, const Xform& view, float sw, float sh) const {
        const float u = static_cast<float>((t_ - began_) % kLoopMs) / static_cast<float>(kLoopMs);
        const auto at = [&](float a, float b, float* x, float* y) { view.apply(a * sw, b * sh, x, y); };
        const float cx = target.x + target.w * 0.5f, cy = target.y + target.h * 0.5f;
        if (target.w > 0) {
            const float grow = dp(2 + 4 * (0.5f + 0.5f * std::sin(static_cast<float>(t_ - began_) * 0.006f)));
            g.border(Box{target.x - grow, target.y - grow, target.w + 2 * grow, target.h + 2 * grow}, dp(theme::kKey) + grow, dp(2.5f), theme::kBlue);
        }
        const float in = std::clamp(u / 0.8f, 0.f, 1.f), ease = in * in * (3.f - 2.f * in);
        const auto tapping = [](float v, float from) { return v > from && v < from + 0.12f ? 1.f : 0.f; };
        switch (s.show) {
            case Show::None: return;
            case Show::Press:
                if (target.w > 0) dab(g, cx, cy, tapping(u, 0.35f));
                else if (s.way.size() >= 2) { float x, y; at(s.way[0], s.way[1], &x, &y); dab(g, x, y, tapping(u, 0.35f)); }
                return;
            case Show::Still: {
                float x, y;
                at(s.way[0], s.way[1], &x, &y);
                dab(g, x, y, u > 0.15f && u < 0.85f ? 1.f : 0.f);
                return;
            }
            case Show::Twice: if (target.w > 0) dab(g, cx, cy, std::max(tapping(u, 0.3f), tapping(u, 0.5f))); return;
            case Show::Pull: if (target.w > 0) dab(g, cx + dp(70) * ease, cy, 1.f); return;
            case Show::Fill: {
                if (target.w <= 0) return;
                float x, y;
                at(s.way[0], s.way[1], &x, &y);
                dab(g, cx + (x - cx) * ease, cy + (y - cy) * ease, 1.f);
                return;
            }
            case Show::Two: case Show::Three: case Show::Spread: {
                float x, y;
                at(s.way[0], s.way[1], &x, &y);
                const float apart = s.show == Show::Spread ? dp(26 + 60 * ease) : dp(24), press = s.show == Show::Spread ? 1.f : tapping(u, 0.4f);
                dab(g, x - apart, y + (s.show == Show::Spread ? apart * 0.5f : 0.f), press);
                dab(g, x + apart, y - (s.show == Show::Spread ? apart * 0.5f : 0.f), press);
                if (s.show == Show::Three) dab(g, x, y - dp(14), press);
                return;
            }
            case Show::Draw: {
                const size_t n = s.way.size() / 2;
                if (n < 2) return;
                const float f = ease * static_cast<float>(n - 1);
                float px, py, x, y;
                at(s.way[0], s.way[1], &px, &py);
                for (size_t i = 1; i < n && static_cast<float>(i - 1) < f; ++i) {
                    const float k = std::min(1.f, f - static_cast<float>(i - 1));
                    at(s.way[2 * i - 2] + (s.way[2 * i] - s.way[2 * i - 2]) * k, s.way[2 * i - 1] + (s.way[2 * i + 1] - s.way[2 * i - 1]) * k, &x, &y);
                    g.capsule(px, py, x, y, dp(3), (theme::kBlue & 0xFFFFFFu) | 0x90000000u);
                    px = x; py = y;
                }
                dab(g, px, py, 1.f);
                return;
            }
        }
    }

    const float& d_;
    const font::Font& font_;
    const Lesson* lesson_ = nullptr;
    int index_ = -1, step_ = 0, ptr_ = -1, down_ = -1;
    bool fresh_ = false, busy_ = false, honest_ = true;
    int64_t t_ = 0, began_ = 0, cheer_ = 0, drawn_ = 0;
    Now from_;
    Ask ask_ = Ask::None;
    Box card_{}, keys_[2]{};
    std::vector<std::string> lines_;
};

}  // namespace studio::learn
