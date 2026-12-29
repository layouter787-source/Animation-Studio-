// O cenário 3D na linha do tempo do Desenho (pedido do dono): uma linha com o que se vê dele em cada frame, e os keyframes dele e da câmara do
// filme. Cada miniatura pinta-se uma vez, noutro fio; frames em que se vê o mesmo usam a mesma. É só para se ver: os keyframes marcam-se no Studio.
#pragma once
#include <algorithm>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "studio_app.hpp"
#include "studio_cover.hpp"
#include "studio_motionbar.hpp"
#include "studio_scenery.hpp"
#include "studio_signs.hpp"

namespace studio::ui::solids {

/** Pinta as miniaturas à parte. A mais recente das pedidas vai primeiro: é a que está à vista. */
class Faces {
public:
    using Px = std::shared_ptr<const std::vector<uint8_t>>;
    Faces() = default;
    Faces(const Faces&) = delete;
    Faces& operator=(const Faces&) = delete;
    ~Faces() { { std::lock_guard<std::mutex> g(m_); quit_ = true; } wake_.notify_all(); if (worker_.joinable()) worker_.join(); }

    /** A imagem de [parts], se já está pintada; se não, fica pedida. [worlds]: os cenários deles, já abertos. */
    Px get(const film::Scene& c, const std::vector<std::shared_ptr<const scenery::Ready>>& worlds, int w, int h) {
        std::lock_guard<std::mutex> g(m_);
        const auto same = [&](const One& o) { return o.w == w && o.h == h && o.worlds == worlds && o.scene.parts == c.parts && o.scene.view == c.view && o.scene.w == c.w && o.scene.h == c.h; };
        if (const auto it = std::find_if(done_.begin(), done_.end(), same); it != done_.end()) return it->px;
        if (same(now_)) return nullptr;
        if (const auto it = std::find_if(line_.begin(), line_.end(), same); it != line_.end()) return nullptr;
        line_.push_back({c, worlds, w, h, nullptr});
        if (line_.size() > kWaiting) line_.pop_front();                       // já não se vê
        if (!worker_.joinable()) worker_ = std::thread([this] { work(); });
        wake_.notify_all();
        return nullptr;
    }
    uint64_t news() const { std::lock_guard<std::mutex> g(m_); return news_; }
    bool working() const { std::lock_guard<std::mutex> g(m_); return !line_.empty() || busy_; }
    void wait() { std::unique_lock<std::mutex> g(m_); idle_.wait(g, [&] { return line_.empty() && !busy_; }); }
    void clear() { std::lock_guard<std::mutex> g(m_); line_.clear(); done_.clear(); }

private:
    static constexpr size_t kWaiting = 64, kKept = 320;
    struct One { film::Scene scene; std::vector<std::shared_ptr<const scenery::Ready>> worlds; int w = 0, h = 0; Px px; };
    void work() {
        std::unique_lock<std::mutex> g(m_);
        for (;;) {
            wake_.wait(g, [&] { return quit_ || !line_.empty(); });
            if (quit_) return;
            now_ = std::move(line_.back());
            line_.pop_back();
            busy_ = true;
            g.unlock();
            cover::Shot shot;
            shot.scene = now_.scene;
            shot.worlds = now_.worlds;
            auto px = std::make_shared<std::vector<uint8_t>>(static_cast<size_t>(now_.w) * static_cast<size_t>(now_.h) * 4, uint8_t{255});
            cover::paintFilm(shot, px->data(), now_.w * 4, now_.w, now_.h);
            g.lock();
            now_.px = std::move(px);
            done_.push_front(std::move(now_));
            now_ = {};
            while (done_.size() > kKept) done_.pop_back();
            busy_ = false;
            ++news_;
            if (line_.empty()) idle_.notify_all();
        }
    }
    mutable std::mutex m_;
    std::condition_variable wake_, idle_;
    std::deque<One> line_, done_;
    One now_;
    uint64_t news_ = 0;
    bool busy_ = false, quit_ = false;
    std::thread worker_;
};

class Row {
public:
    static constexpr float kRow = 33.f, kLine = 30.f;
    Row(const float& density, const font::Font& f) : d_(density), font_(f) {}

    static bool on(const app::Session& S) { return S.isOpen() && S.backdrop.shown && S.backdrop.any(S.document()); }
    float height(const app::Session& S) const { return on(S) ? dp(kRow) : 0.f; }
    /** Quantos frames dele há para mostrar: os da animação, e os que o cenário ainda tem para lá do fim dela. */
    static int64_t frames(const app::Session& S) { return on(S) ? S.backdrop.frames(S.document(), S.fps()) : 0; }

    /** Chama [add](caixa, frame) para cada célula à vista. */
    template <class Add> static void cells(const Box& strip, float cell, float scroll, int64_t frames, float gap, Add&& add) {
        for (int64_t i = std::max<int64_t>(0, static_cast<int64_t>(scroll / cell)); i < frames; ++i) {
            const float x = strip.x + static_cast<float>(i) * cell + gap * 0.5f - scroll;
            if (x >= strip.x + strip.w) break;
            add(Box{x, strip.y, cell - gap, strip.h}, i);
        }
    }
    void draw(Painter& g, app::Session& S, const Box& name, const Box& strip, float cell, float scroll) {
        const float ts = dp(10.5f);
        g.rrect(name, dp(theme::kKey), theme::kTint);
        g.text(font_, tr("Cenário 3D"), name.x + dp(8), name.y + name.h * 0.5f + ts * 0.36f, ts, theme::kStrong);
        { const float x = name.x + name.w - dp(13), y = name.y + name.h * 0.5f; g.line(x - dp(3), y - dp(4), x + dp(1), y, dp(1.5f), theme::kSoft); g.line(x + dp(1), y, x - dp(3), y + dp(4), dp(1.5f), theme::kSoft); }
        g.clip(strip);
        const int h = std::max(1, static_cast<int>(std::lround(strip.h))), w = std::max(1, static_cast<int>(std::lround(strip.h * static_cast<float>(S.field().fw) / static_cast<float>(std::max(1, S.field().fh)))));
        Xform view;
        view.scale = std::min(static_cast<float>(w) / static_cast<float>(S.field().fw), static_cast<float>(h) / static_cast<float>(S.field().fh));
        view = field::onFrame(view, S.field());
        fresh(S, view);
        cover::shelve(S);
        const int every = std::max(1, static_cast<int>(std::ceil(dp(22) / cell)));
        cells(strip, cell, scroll, frames(S), dp(3), [&](const Box& b, int64_t i) {
            const Faces::Px px = face(S, i, view, w, h);
            if (px) { g.thumbnail(*px, w, h, b, dp(theme::kCel)); last_ = px; }
            else if (last_ && last_->size() == static_cast<size_t>(w) * static_cast<size_t>(h) * 4) g.thumbnail(*last_, w, h, b, dp(theme::kCel));  // enquanto não chega, a do lado
            else g.rrect(b, dp(theme::kCel), theme::kTint);
            if (i >= S.length()) g.rrect(b, dp(theme::kCel), (theme::kBar & 0xFFFFFFu) | 0x90000000u);          // depois do fim da animação
            if (i == S.frame()) g.border(b, dp(theme::kCel), dp(2), theme::kAccent);
            if (i % every) return;
            const float ns = dp(8.5f);
            g.text(font_, std::to_string(i + 1), b.x + std::min(dp(4), b.w * 0.15f), b.y + dp(3) + ns * 0.74f, ns, theme::kNight);
        });
        for (const int64_t k : S.backdrop.marks(S.document(), S.fps())) {
            const float x = strip.x + (static_cast<float>(k) + 0.5f) * cell - scroll, y = strip.y + dp(25);
            if (x < strip.x - dp(5) || x > strip.x + strip.w + dp(5)) continue;
            moves::Bar::diamond(g, x, y, dp(5), theme::kNight);
            moves::Bar::diamond(g, x, y, dp(4), theme::kBlue);
        }
        g.unclip();
        seen_ = faces_.news(); opened_ = scenery::cabinet().news();
    }
    /** Chegou alguma miniatura, ou o cenário acabou de se abrir? */
    bool ready(const app::Session& S) const { return on(S) && (faces_.news() != seen_ || scenery::cabinet().news() != opened_); }
    bool working() const { return faces_.working(); }
    void wait() { faces_.wait(); }

private:
    float dp(float v) const { return v * d_; }
    /** O que se vê em cada frame só se volta a contar quando muda o filme, a folha ou a câmara do desenho. */
    void fresh(const app::Session& S, const Xform& view) {
        const pdoc::Doc& doc = S.document();
        Sign n{S.projectSerial(), S.backdrop.serial(doc), doc.number, S.length(), S.backdrop.piece, S.fps(), view, doc.camera};
        if (const uint64_t o = scenery::cabinet().news(); o != made_) { made_ = o; found_.clear(); }
        if (n == sign_) return;
        if (n.project != sign_.project) { faces_.clear(); last_ = nullptr; }
        sign_ = std::move(n);
        scenes_.clear();
        found_.clear();
    }
    Faces::Px face(const app::Session& S, int64_t frame, const Xform& view, int w, int h) {
        const size_t i = static_cast<size_t>(frame);
        if (found_.size() > i && found_[i]) return found_[i];
        if (scenes_.size() <= i) scenes_.resize(i + 1);
        if (!scenes_[i]) scenes_[i] = std::make_unique<film::Scene>(S.backdrop.at(S.document(), S.field(), S.fps(), frame, view));
        if (scenes_[i]->parts.empty()) return nullptr;
        std::vector<std::shared_ptr<const scenery::Ready>> worlds;
        for (const film::Part& p : scenes_[i]->parts) {
            worlds.push_back(scenery::cabinet().look(p.world, nullptr));
            if (!worlds.back()) return nullptr;
        }
        if (found_.size() <= i) found_.resize(i + 1);
        return found_[i] = faces_.get(*scenes_[i], worlds, w, h);
    }
    struct Sign {
        uint64_t project = 0, film = 0;
        int64_t number = 0, length = 0, piece = 0;
        int fps = 0;
        Xform view;
        motion::Motion camera;
        bool operator==(const Sign& o) const { return project == o.project && film == o.film && number == o.number && length == o.length && piece == o.piece && fps == o.fps && view == o.view && camera == o.camera; }
    };
    const float& d_;
    const font::Font& font_;
    Faces faces_;
    Faces::Px last_;
    Sign sign_;
    std::vector<std::unique_ptr<film::Scene>> scenes_;
    std::vector<Faces::Px> found_;   // a de cada frame, para não a procurar em cada imagem
    uint64_t seen_ = 0, opened_ = 0, made_ = 0;
};

}  // namespace studio::ui::solids
