// Os tutoriais: aprende-se a fazer. Cada lição abre uma folha de treino na app verdadeira, diz uma coisa de cada vez, marca o botão certo e
// mostra o gesto com um dedo animado; só avança quando a pessoa o faz mesmo. Nada fica bloqueado: pode-se mexer em tudo, saltar ou sair.
//
// As lições estão em studio_lessons.hpp; aqui está o cartão e quem as conduz. Quem sabe onde estão os botões e o que mudou é a interface (Ui::spotBox, Ui::learnNow).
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
#include "studio_lessons.hpp"
#include "studio_signs.hpp"

namespace studio::learn {

using ui::Box;
using ui::Painter;
using ui::Sign;
namespace theme = ui::theme;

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
    void start(int i) { lesson_ = find(i); index_ = i; step_ = 0; fresh_ = true; cheer_ = 0; ask_ = Ask::None; ptr_ = aimed_ = -1; far_ = 0.f; honest_ = true; }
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

    /** Vê passar os toques: quantas vezes se tocou no botão marcado, que está em [target] quando o dedo pousa. */
    void watch(int action, int id, float x, float y, const Box& target) {
        if (!lesson_) return;
        if (action == 0) { if (aimed_ < 0 && target.w > 0 && target.has(x, y)) { aimed_ = id; ax_ = x; ay_ = y; } return; }
        if (id != aimed_ && action != 3) return;
        if (action == 1) { far_ = std::max(far_, std::hypot(x - ax_, y - ay_)); return; }
        const Step* const s = now();
        const bool pulls = s && (s->show == Show::Pull || s->show == Show::Back || s->show == Show::Down);
        if (action == 2 && s && (pulls ? far_ >= dp(6) : far_ < dp(16))) ++pressed_;
        aimed_ = -1; far_ = 0.f;
    }
    int pressed() const { return pressed_; }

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
    /** Um sítio que faz falta ver (a fita do filme): o cartão só vai para lá se não houver outro. */
    void shun(const Box& b) { shun_ = b; }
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
                float cost = static_cast<float>(j * 3 + i) * dp(4) * dp(4) + overlap(b, open) * 2.f + overlap(b, shun_) * 3.f + overlap(b, path) * 6.f + (wide < dp(300) ? dp(40) * dp(40) : 0.f) + (j == 2 && i == 0 ? 1e8f : 0.f);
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
            case Show::Back: if (target.w > 0) dab(g, cx - dp(70) * ease, cy, 1.f); return;
            case Show::Down: if (target.w > 0) dab(g, cx, cy + dp(40) * ease, 1.f); return;
            case Show::Carry: if (target.w > 0) { const float k = std::clamp((u - 0.35f) / 0.5f, 0.f, 1.f); dab(g, cx + dp(90) * k * k * (3.f - 2.f * k), cy, u > 0.1f ? 1.f : 0.f); } return;
            case Show::Fill: {
                if (target.w <= 0) return;
                float x, y;
                at(s.way[0], s.way[1], &x, &y);
                dab(g, cx + (x - cx) * ease, cy + (y - cy) * ease, 1.f);
                return;
            }
            case Show::Two: case Show::Three: case Show::Spread: {
                float x = cx, y = cy;
                if (s.way.size() >= 2) at(s.way[0], s.way[1], &x, &y);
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
    int index_ = -1, step_ = 0, ptr_ = -1, down_ = -1, aimed_ = -1, pressed_ = 0;
    float ax_ = 0.f, ay_ = 0.f, far_ = 0.f;
    bool fresh_ = false, busy_ = false, honest_ = true;
    int64_t t_ = 0, began_ = 0, cheer_ = 0, drawn_ = 0;
    Now from_;
    Ask ask_ = Ask::None;
    Box card_{}, keys_[2]{}, shun_{};
    std::vector<std::string> lines_;
};

}  // namespace studio::learn
