// As faixas de som na timeline: onde fica cada pedaço, a onda, e o que o dedo faz com ele (escolher, mover, aparar). Um pedaço só se mexe
// depois de escolhido, para deslizar a fita nunca o tirar do sítio.
#pragma once
#include <algorithm>
#include <cmath>
#include <string>

#include "studio_app.hpp"
#include "studio_signs.hpp"

namespace studio::ui::tracks {

enum class Part : int { Name, Mute, Clip, Left, Right, Empty };

struct View {
    Box names, strip;        // as faixas à vista
    float cell = 1, scroll = 0;  // de um frame, e quanto a fita já andou
    int64_t fps = 24;
    float x(int64_t sample) const { return strip.x - scroll + static_cast<float>(static_cast<double>(sample) * fps / sound::kRate * cell); }
    int64_t at(float px) const { return static_cast<int64_t>(static_cast<double>(px - strip.x + scroll) / cell * sound::kRate / fps); }
};

class Rows {
public:
    static constexpr float kRow = 33.f, kLine = 30.f;  // as medidas de uma camada, para as pegas terem o tamanho das dos frames
    Rows(const float& density, const font::Font& f) : d_(density), font_(f) {}
    int64_t chosen = -1;  // o pedaço escolhido (id)

    static int shown(const app::Session& S, bool open) { return std::min<int>(static_cast<int>(S.tracks().size()), open ? 4 : 2); }
    float height(const app::Session& S, bool open) const { const int n = shown(S, open); return n ? dp(static_cast<float>(n) * kRow + 1) : 0.f; }
    void leave() { chosen = -1; mode_ = Mode::None; scroll_ = 0; }
    bool holding() const { return mode_ != Mode::None; }

    /** O pedaço número [index], contando as faixas de cima para baixo. */
    static const pdoc::Clip* nth(const app::Session& S, int index, int* track = nullptr) {
        int t = 0;
        for (const pdoc::Track& one : S.tracks()) {
            if (index < static_cast<int>(one.clips.size())) { if (track) *track = t; return index < 0 ? nullptr : &one.clips[static_cast<size_t>(index)]; }
            index -= static_cast<int>(one.clips.size());
            ++t;
        }
        return nullptr;
    }
    const pdoc::Clip* pick(const app::Session& S) const { return sound::clipOf(S.tracks(), chosen); }

    template <class Add> void zones(const app::Session& S, const View& v, Add&& add) const {
        int n = 0;
        for (size_t t = 0; t < S.tracks().size(); ++t) {
            const float y = top(S, v, t);
            const auto put = [&](Box b, Part p, int i) {
                const float y0 = std::max(b.y, v.names.y), y1 = std::min(b.y + b.h, v.names.y + v.names.h);
                if (y1 > y0 && b.w > 0) add(Box{b.x, y0, b.w, y1 - y0}, p, i);
            };
            put(Box{v.names.x, y, v.names.w, dp(kLine)}, Part::Name, static_cast<int>(t));
            put(Box{v.names.x + v.names.w - dp(28), y, dp(28), dp(kLine)}, Part::Mute, static_cast<int>(t));
            put(Box{v.strip.x, y, v.strip.w, dp(kLine)}, Part::Empty, static_cast<int>(t));
            for (const pdoc::Clip& c : S.tracks()[t].clips) {
                const Box b = seen(v, c, y);
                put(b, Part::Clip, n);
                ++n;
            }
        }
        grips(S, v, [&](const Box& b, Part p, int i) { add(b, p, i); });  // por cima de tudo, também dos pedaços do lado
    }

    /** O dedo começou a arrastar em [p]. false = não é nada que se mexa (desliza-se a fita). */
    bool grab(const app::Session& S, const View& v, Part p, int index, float x) {
        const pdoc::Clip* const c = p == Part::Clip || p == Part::Left || p == Part::Right ? nth(S, index) : nullptr;
        if (!c || c->id != chosen || S.playing()) return false;
        mode_ = p == Part::Left ? Mode::Left : p == Part::Right ? Mode::Right : Mode::Move;
        off_ = (mode_ == Mode::Right ? std::min(c->start + c->length, sound::atFrame(S.length(), S.fps())) : c->start) - v.at(x);
        return true;
    }
    void drag(app::Session& S, const View& v, float x, float y) {
        sound::Tracks now = S.tracksBefore();
        const pdoc::Clip* const c = sound::clipOf(now, chosen);
        if (!c) return;
        int64_t to = v.at(x) + off_;
        // perto do princípio de um frame, encosta lá (o início; ao mover, também o fim)
        const int64_t near = v.at(v.strip.x + dp(5)) - v.at(v.strip.x);
        const auto snap = [&](int64_t s) { return sound::atFrame(static_cast<int64_t>(std::llround(static_cast<double>(s) * S.fps() / sound::kRate)), S.fps()); };
        if (std::llabs(snap(to) - to) < near) to = snap(to);
        if (mode_ == Mode::Move) {
            const int row = static_cast<int>(std::floor((y - v.names.y + scrolled(S, v)) / dp(kRow)));
            sound::move(now, chosen, std::max<int64_t>(0, to), static_cast<size_t>(std::max(0, std::min(static_cast<int>(now.size()) - 1, row))));
        } else sound::trim(now, chosen, mode_ == Mode::Left, to);
        S.previewTracks(std::move(now));
    }
    void drop(app::Session& S, bool keep) { if (mode_ != Mode::None) S.endTracks(keep); mode_ = Mode::None; }
    /** Com mais faixas do que cabem, rolam. */
    void roll(const app::Session& S, const View& v, float dy) { scroll_ = scrolled(S, v) + dy; scroll_ = scrolled(S, v); }
    /** A faixa do pedaço escolhido fica à vista. */
    void reveal(const app::Session& S, bool open) {
        size_t t, k;
        if (!sound::find(S.tracks(), chosen, &t, &k)) return;
        const float at = static_cast<float>(t) * dp(kRow), room = static_cast<float>(shown(S, open) - 1) * dp(kRow);
        scroll_ = std::max(at - room, std::min(scroll_, at));
    }

    void draw(Painter& g, const app::Session& S, const View& v) const {
        if (S.tracks().empty()) return;
        const float ts = dp(10.5f);
        for (size_t t = 0; t < S.tracks().size(); ++t) {
            const pdoc::Track& one = S.tracks()[t];
            const float y = top(S, v, t);
            if (y + dp(kLine) <= v.names.y || y >= v.names.y + v.names.h) continue;
            const Box name{v.names.x, y, v.names.w, dp(kLine)};
            const bool on = std::any_of(one.clips.begin(), one.clips.end(), [&](const pdoc::Clip& c) { return c.id == chosen; });
            g.clip(v.names);
            g.rrect(name, dp(theme::kKey), on ? theme::kTintOn : theme::kTint);
            if (on) g.border(name, dp(theme::kKey), dp(1.5f), theme::kAccent);
            g.text(font_, shorten(one.name, ts, name.w - dp(38)), name.x + dp(8), y + name.h * 0.5f + ts * 0.36f, ts, one.muted ? theme::kSoft : theme::kStrong);
            sign(g, one.muted ? Sign::Muted : Sign::Speaker, Box{name.x + name.w - dp(26), y, dp(24), name.h}, dp(15), one.muted ? theme::kSoft : theme::kInk);
            g.clip(Box{v.strip.x, v.names.y, v.strip.w, v.names.h});
            g.rrect(Box{v.strip.x, y, v.strip.w, dp(kLine)}, dp(theme::kCel), theme::kTint);
            for (const pdoc::Clip& c : one.clips) wave(g, S, v, one, c, y);
        }
        const float px = std::round(v.strip.x - v.scroll + static_cast<float>(S.frame()) * v.cell);  // o frame em que se está
        g.clip(Box{v.strip.x, v.names.y, v.strip.w, v.names.h});
        g.rect(Box{px + dp(1.5f), v.names.y, v.cell - dp(3), v.names.h - dp(3)}, theme::kPress);
        g.unclip();
        const float all = static_cast<float>(S.tracks().size()) * dp(kRow);
        if (all > v.names.h + dp(4)) g.rrect(Box{v.names.x - dp(2.25f), v.names.y + v.names.h * scrolled(S, v) / all, dp(1.5f), v.names.h * v.names.h / all}, dp(1), theme::kInk);
    }

private:
    enum class Mode { None, Move, Left, Right };
    float dp(float n) const { return n * d_; }
    float scrolled(const app::Session& S, const View& v) const { return std::max(0.f, std::min(scroll_, (static_cast<float>(S.tracks().size()) - std::floor(v.names.h / dp(kRow))) * dp(kRow))); }
    float top(const app::Session& S, const View& v, size_t t) const { return std::round(v.names.y + static_cast<float>(t) * dp(kRow) - scrolled(S, v)); }
    static float endX(const app::Session& S, const View& v, const pdoc::Clip& c) { return std::min(v.x(c.start + c.length), v.x(sound::atFrame(S.length(), S.fps()))); }
    static constexpr float kFinger = 40.f;
    /** A largura da pega dos frames; num pedaço curto, menos, para o meio dele continuar livre. */
    float gripWidth(const View& v, float clip) const { return std::min(std::max(dp(10), std::min(dp(14), v.cell * 0.55f)), clip * 0.33f); }
    /** Onde se apanham as pegas do pedaço escolhido: do tamanho de um dedo, a sair para fora do pedaço o que não couber dentro. */
    template <class Put> void grips(const app::Session& S, const View& v, Put&& put) const {
        size_t t, k;
        if (S.playing() || !sound::find(S.tracks(), chosen, &t, &k)) return;
        const std::vector<pdoc::Clip>& all = S.tracks()[t].clips;
        const pdoc::Clip& c = all[k];
        const float y = top(S, v, t), w = seen(v, c, y).w;
        if (w <= 0 || y < v.names.y - dp(1) || y + dp(kLine) > v.names.y + v.names.h + dp(1)) return;
        int n = static_cast<int>(k);
        for (size_t i = 0; i < t; ++i) n += static_cast<int>(S.tracks()[i].clips.size());
        const float in = std::min(dp(kFinger * 0.7f), w * 0.33f), out = dp(kFinger) - in;
        // para fora: nunca mais de um terço do pedaço do lado, que também se quer tocar
        const auto spare = [&](size_t i, float gap) { return std::min(out, gap + seen(v, all[i], y).w * 0.33f); };
        const float left = v.x(c.start), right = endX(S, v, c), end = v.strip.x + v.strip.w;
        const auto one = [&](float x0, float x1, Part p) {
            x0 = std::max(x0, v.strip.x); x1 = std::min(x1, end + dp(2));
            if (x1 > x0) put(Box{x0, y - dp(5), x1 - x0, dp(kFinger)}, p, n);
        };
        if (left >= v.strip.x - dp(1)) one(left - (k ? spare(k - 1, left - v.x(all[k - 1].start + all[k - 1].length)) : out), left + in, Part::Left);
        if (right <= end + dp(2)) one(right - in, right + (k + 1 < all.size() ? spare(k + 1, v.x(all[k + 1].start) - right) : out), Part::Right);
    }
    /** O que se vê do pedaço. */
    Box seen(const View& v, const pdoc::Clip& c, float y) const {
        const float x0 = std::max(v.strip.x, v.x(c.start)), x1 = std::min(v.strip.x + v.strip.w, v.x(c.start + c.length));
        return Box{x0, y, std::max(0.f, x1 - x0), dp(kLine)};
    }
    std::string shorten(std::string s, float size, float room) const {
        if (font_.width(s, size) <= room) return s;
        while (!s.empty() && font_.width(s + "…", size) > room) {
            while (!s.empty() && (static_cast<uint8_t>(s.back()) & 0xC0) == 0x80) s.pop_back();
            if (!s.empty()) s.pop_back();
        }
        return s + "…";
    }
    void wave(Painter& g, const app::Session& S, const View& v, const pdoc::Track& t, const pdoc::Clip& c, float y) const {
        const Box see = seen(v, c, y);
        if (see.w <= 0) return;
        const bool on = c.id == chosen;
        // só um pouco para lá do que se vê: um som de minutos não faz uma forma enorme
        const float x0 = std::max(v.x(c.start), v.strip.x - dp(20)), x1 = std::min(v.x(c.start + c.length), v.strip.x + v.strip.w + dp(20));
        const Box body{x0, y, std::max(dp(2), x1 - x0), dp(kLine)};
        const float r = std::min(dp(theme::kCel), body.w * 0.4f);
        g.rrect(body, r, t.muted ? 0x40A9ADB4u : on ? ((theme::kBlue & 0xFFFFFFu) | 0xC0000000u) : ((theme::kBlue & 0xFFFFFFu) | 0x80000000u));
        if (const auto pcm = S.sound().pcm(c.blob); pcm && pcm->ready() > 0) {
            const float step = dp(2), first = v.x(c.start), mid = y + dp(kLine) * 0.5f, tall = dp(kLine) * 0.5f - dp(2.5f);
            const double per = static_cast<double>(sound::kRate) / S.fps() / v.cell;
            const float loud = static_cast<float>(c.volume) * static_cast<float>(t.volume) / 10000.f / 255.f;
            for (int64_t k = std::max<int64_t>(0, static_cast<int64_t>((see.x - first) / step)); ; ++k) {  // contadas do início do som: ao deslizar, a onda não treme
                const float x = first + static_cast<float>(k) * step;
                if (x >= see.x + see.w) break;
                const int64_t a = static_cast<int64_t>(static_cast<double>(k) * step * per), b = static_cast<int64_t>(static_cast<double>(k + 1) * step * per);
                float h = static_cast<float>(pcm->peak(c.from + a, c.from + b)) * loud;
                if (c.fadeIn > 0 && a < c.fadeIn) h *= static_cast<float>(a) / static_cast<float>(c.fadeIn);
                if (c.fadeOut > 0 && c.length - a < c.fadeOut) h *= std::max(0.f, static_cast<float>(c.length - a) / static_cast<float>(c.fadeOut));
                const float half = std::max(dp(0.5f), std::min(1.f, h) * tall);
                g.rect(Box{x, mid - half, dp(1.3f), 2 * half}, t.muted ? 0x90C8CCD4u : 0xF0F1F2F5u);
            }
        }
        if (!on) return;
        g.border(body, r, dp(1.5f), theme::kWhite);
        // as pegas dos frames, ao contrário: brancas com riscos azuis, para se verem em cima da onda
        const float w = gripWidth(v, see.w);
        const auto handle = [&](float x) {
            g.rrect(Box{x, y, w, dp(kLine)}, std::min(dp(5), w * 0.4f), theme::kWhite);
            for (int k = -1; k <= 1; k += 2) g.rrect(Box{x + w * 0.5f + static_cast<float>(k) * dp(2) - dp(0.75f), y + dp(kLine) * 0.3f, dp(1.5f), dp(kLine) * 0.4f}, dp(0.75f), theme::kBlue);
        };
        handle(v.x(c.start));
        handle(endX(S, v, c) - w);
    }

    const float& d_;
    const font::Font& font_;
    Mode mode_ = Mode::None;
    int64_t off_ = 0;
    float scroll_ = 0;
};

}  // namespace studio::ui::tracks
