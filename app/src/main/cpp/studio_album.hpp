// Escolher imagens ou um vídeo: abre-se a galeria do próprio telemóvel por cima da app; num Android que não a tenha, ou enquanto falta a
// autorização, há um painel pequeno. Também a ajuda para um ZIP. A mesma dentro de um projeto e na lista deles; quem a mostra diz onde fica
// e o que se faz com o que se escolheu.
#pragma once
#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "studio_lang.hpp"
#include "studio_font.hpp"
#include "studio_media.hpp"
#include "studio_painter.hpp"

namespace studio::album {

using ui::Box;
using ui::Painter;
namespace theme = ui::theme;

enum class Part : int { Area, Ask, Done, Pick };
/** O que quem mostra a galeria tem de fazer: abrir ou fechar o painel, ou usar o que se escolheu ([Album::chosen] ou [Album::film]). */
enum class Step : int { None, Redraw, Close, Show, Chosen };

class Album {
public:
    Album(const float& density, const font::Font& letters) : density_(density), font_(letters) {}
    std::vector<media::Loader::Want> chosen;  // as imagens escolhidas, por ordem
    media::Entry film;                        // ou um vídeo
    std::vector<media::Entry> films;          // todos os que se escolheram (o Studio recebe vários)
    bool filmed = false;

    /** O painel, ao centro do espaço dado; [help]: o da ajuda do ZIP. */
    Box sheet(float x, float y, float w, float h, bool help) const {
        const float mine = std::min(w - dp(12), dp(244)), tall = help ? dp(142) : std::min(h - dp(12), dp(184));
        return Box{std::round(x + (w - mine) * 0.5f), std::round(y + (h - tall) * 0.5f), mine, tall};
    }
    Box filesBox(const Box& M) const { return Box{M.x + dp(8), M.y + M.h - dp(38), M.w - dp(16), dp(30)}; }

    /** Abre a galeria; [image]: só se quer uma imagem. [still]: as que se quiser, mas nenhum vídeo. Close: está aberta a do telemóvel. Show: é preciso o painel. */
    Step open(media::Source* from, bool image = false, bool still = false) {
        scroll_ = 0.f;
        clear();
        image_ = image;
        still_ = still || image;
        allowed_ = from->allowed();
        if (!allowed_) { from->ask(); return Step::Show; }
        return launch(from);
    }
    void clear() { chosen.clear(); films.clear(); film = {}; filmed = false; }
    /** A galeria do telemóvel está aberta por cima da app, ou acabou de fechar. */
    bool waiting() const { return waiting_; }
    /** Já não interessa o que se escolher. */
    void forget() { waiting_ = false; }
    Step tick(media::Source* from, bool panel) {
        if (!from) return Step::None;
        if (waiting_) {
            std::vector<media::Entry> all;
            const media::Source::Choice c = from->picked(&all);
            if (c == media::Source::Choice::Waiting) return Step::None;
            waiting_ = false;
            if (c == media::Source::Choice::Broken) { from->refresh(); return Step::Show; }
            // a galeria não diz por que ordem se tocaram: vão da mais antiga para a mais nova
            std::stable_sort(all.begin(), all.end(), [](const media::Entry& a, const media::Entry& b) { return a.date != b.date ? a.date < b.date : a.id < b.id; });
            for (const media::Entry& e : all) if (e.ms < 0) chosen.push_back({e.id, 1}); else if (!still_) films.push_back(e);
            if (chosen.empty() && !still_ && !all.empty()) { film = all.front(); filmed = true; }
            return chosen.empty() && !filmed ? Step::None : Step::Chosen;
        }
        if (!panel) return Step::None;
        const bool news = from->news();
        if (allowed_ || !from->allowed()) return news ? Step::Redraw : Step::None;
        allowed_ = true;  // acabou de autorizar
        return launch(from);
    }
    /** Um toque na amostra [i]: escolhe (ou larga) uma imagem. Um vídeo, ou a única imagem que se quer, ficam logo escolhidos. */
    Step tap(media::Source* from, int i) {
        const media::List all = from->list();
        if (!all || i < 0 || i >= static_cast<int>(all->size())) return Step::None;
        const media::Entry& e = (*all)[static_cast<size_t>(i)];
        if (e.ms >= 0) {
            if (still_) return Step::None;
            film = e; filmed = true;
            films = {e};
            return Step::Chosen;
        }
        if (image_) { chosen = {{e.id, 1}}; return Step::Chosen; }
        const auto at = place(e.id);
        if (at != chosen.end()) chosen.erase(at); else chosen.push_back({e.id, 1});
        return Step::Redraw;
    }
    void pan(media::Source* from, const Box& M, float dy) {
        const Box a = area(M);
        const media::List all = from ? from->list() : nullptr;
        const int rows = all ? (static_cast<int>(all->size()) + kCols - 1) / kCols : 0;
        scroll_ = std::max(0.f, std::min(scroll_ + dy, std::max(0.f, static_cast<float>(rows) * a.w / kCols - a.h)));
    }
    /** O que se pode tocar: add(caixa, parte, amostra). */
    template <class Add> void zones(media::Source* from, const Box& M, const Add& add) const {
        if (!from || !from->allowed()) { add(askBox(M), Part::Ask, -1); return; }
        const media::List all = from->list();
        const Box a = area(M);
        add(a, Part::Area, -1);
        for (int i = 0; all && i < static_cast<int>(all->size()); ++i) {
            const Box b = seen(box(M, i), a);
            if (b.y > a.y + a.h) break;
            if (b.h > 0) add(b, Part::Pick, i);
        }
        if (!chosen.empty()) add(doneBox(M), Part::Done, -1);
    }

    void draw(media::Source* from, Painter& g, const Box& M) const {
        g.text(font_, tr("Galeria"), M.x + dp(14), M.y + dp(27), dp(14), theme::kInk);
        if (!from || !from->allowed()) {
            middle(g, tr("Para importar, a app precisa de ver"), Box{M.x, M.y + M.h * 0.30f, M.w, dp(22)}, dp(theme::kText), theme::kInk);
            middle(g, tr("todas as imagens e vídeos do telemóvel."), Box{M.x, M.y + M.h * 0.30f + dp(22), M.w, dp(22)}, dp(theme::kText), theme::kInk);
            g.rrect(askBox(M), dp(theme::kKey), theme::kBlue);
            middle(g, tr("Autorizar"), askBox(M), dp(14), theme::kWhite);
            return;
        }
        const media::List all = from->list();
        const Box a = area(M);
        if (!all || all->empty()) { middle(g, all ? tr("Não há imagens nem vídeos") : tr("A procurar"), a, dp(theme::kText), theme::kInk); return; }
        if (!chosen.empty()) {
            const Box b = doneBox(M);
            g.rrect(b, dp(theme::kKey), theme::kBlue);
            middle(g, chosen.size() == 1 ? tr("Importar") : "Importar " + std::to_string(chosen.size()), b, dp(theme::kText), theme::kWhite);
        }
        g.clip(a);
        for (int i = 0; i < static_cast<int>(all->size()); ++i) {
            const Box b = box(M, i);
            if (b.y > a.y + a.h) break;
            if (seen(b, a).h <= 0) continue;
            const int64_t id = (*all)[static_cast<size_t>(i)].id;
            const std::shared_ptr<const media::Thumb> t = from->thumb(id);
            if (t && t->w > 0) g.cover(t->rgba, t->w, t->h, b, dp(theme::kCel)); else g.rrect(b, dp(theme::kCel), theme::kCell);
            if (const int64_t ms = (*all)[static_cast<size_t>(i)].ms; ms >= 0) {  // um vídeo diz quanto dura
                const int64_t s = (ms + 500) / 1000;
                const std::string time = std::to_string(s / 60) + (s % 60 < 10 ? ":0" : ":") + std::to_string(s % 60);
                const float wide = font_.width(time, dp(10)) + dp(8);
                const Box tag{b.x + b.w - wide - dp(3), b.y + b.h - dp(18), wide, dp(15)};
                g.rrect(tag, dp(5), 0xC01B1E24u);
                middle(g, time, tag, dp(10), theme::kWhite);
                continue;
            }
            const auto at = place(id);
            if (at == chosen.end()) continue;
            g.border(b, dp(theme::kCel), dp(3), theme::kBlue);
            const std::string n = std::to_string(at - chosen.begin() + 1);  // a ordem em que entram
            const Box dot{b.x + b.w - dp(8) - std::max(dp(20), font_.width(n, dp(11)) + dp(10)) + dp(4), b.y + dp(4), std::max(dp(20), font_.width(n, dp(11)) + dp(10)), dp(20)};
            g.rrect(dot, dp(10), theme::kBlue);
            middle(g, n, dot, dp(11), theme::kWhite);
        }
        g.unclip();
    }
    void drawHelp(Painter& g, const Box& M, bool world = false) const {
        const char* const lines[] = {world ? tr("GLB, glTF, OBJ, STL ou Prisma 3D.") : tr("Junta as imagens num ZIP."), tr("Escolhe-o nos ficheiros,"), tr("toca em Partilhar ou Abrir com"), tr("e depois em Animation Studio.")};
        for (int i = 0; i < 4; ++i) g.text(font_, lines[i], M.x + dp(14), M.y + dp(24) + static_cast<float>(i) * dp(19), dp(theme::kText), theme::kInk);
        g.rrect(filesBox(M), dp(theme::kKey), theme::kBlue);
        middle(g, tr("Abrir os ficheiros"), filesBox(M), dp(13), theme::kWhite);
    }

private:
    static constexpr int kCols = 5;

    float dp(float v) const { return v * density_; }
    Step launch(media::Source* from) {
        waiting_ = still_ && !image_ ? from->pickStills() : from->pick(image_);
        if (waiting_) return Step::Close;
        from->refresh();
        return Step::Show;
    }
    static Box seen(const Box& b, const Box& c) {
        const float y0 = std::max(b.y, c.y), y1 = std::min(b.y + b.h, c.y + c.h);
        return Box{b.x, y0, b.w, std::max(0.f, y1 - y0)};
    }
    std::vector<media::Loader::Want>::const_iterator place(int64_t id) const {
        return std::find_if(chosen.begin(), chosen.end(), [id](const media::Loader::Want& w) { return w.id == id; });
    }
    Box area(const Box& M) const { return Box{M.x + dp(8), M.y + dp(40), M.w - dp(16), M.h - dp(48)}; }
    Box box(const Box& M, int i) const {
        const Box a = area(M);
        const float side = a.w / kCols;
        return Box{a.x + static_cast<float>(i % kCols) * side + dp(2), a.y + static_cast<float>(i / kCols) * side - scroll_ + dp(2), side - dp(4), side - dp(4)};
    }
    Box askBox(const Box& M) const { return Box{M.x + (M.w - dp(104)) * 0.5f, M.y + M.h * 0.62f, dp(104), dp(30)}; }
    Box doneBox(const Box& M) const { return Box{M.x + M.w - dp(8 + 90), M.y + dp(7), dp(90), dp(28)}; }
    void middle(Painter& g, const std::string& text, const Box& b, float size, uint32_t color) const {
        g.text(font_, text, b.x + (b.w - font_.width(text, size)) * 0.5f, b.y + b.h * 0.5f + size * 0.36f, size, color);
    }

    const float& density_;
    const font::Font& font_;
    float scroll_ = 0.f;
    bool allowed_ = false, image_ = false, still_ = false, waiting_ = false;
};

/** As imagens escolhidas na galeria como uma sequência, uma por frame, pela ordem em que se tocaram. */
class Picked : public media::Reel {
public:
    static std::shared_ptr<media::Reel> open(media::Source* from, std::vector<media::Loader::Want> what) {
        auto r = std::make_shared<Picked>();
        r->from_ = from;
        r->what_ = std::move(what);
        r->count = r->what_.size();
        if (const media::List all = from->list())
            for (const media::Entry& e : *all) if (!r->what_.empty() && e.id == r->what_[0].id) r->name = e.name.substr(0, e.name.rfind('.'));
        // o tamanho é o da primeira que se consegue abrir
        for (size_t i = 0; i < std::min<size_t>(r->count, 3) && r->w < 1; ++i)
            if (media::Loaded l; r->load(i, &l)) { r->w = l.w; r->h = l.h; }
        return r->w > 0 ? r : nullptr;
    }
    bool load(size_t i, media::Loaded* out) override { return i < what_.size() && from_->read(what_[i].id, &out->file) && out->open(); }

private:
    media::Source* from_ = nullptr;
    std::vector<media::Loader::Want> what_;
};

}  // namespace studio::album
