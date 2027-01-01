// As gravações da montra do Pro: a app verdadeira a usar cada ferramenta, gravada por ferramentas/montra/grava.cpp. São vídeos curtos dentro
// do APK; ao arrancar copiam-se para a pasta da app (studio_android.cpp) e aqui leem-se com o descodificador do telemóvel, noutro fio.
// O fio da interface só pede "a imagem do instante t" e recebe-a já do tamanho em que se mostra, em RGBA.
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "studio_clip.hpp"
#include "studio_pro.hpp"

namespace studio::montra {

/** O nome de cada gravação, pela ordem de pro::Tool. Os ficheiros chamam-se assim no APK (assets/montra) e na pasta da app. */
inline constexpr const char* kNames[pro::kTools] = {"ossos", "malha", "camara", "3d", "video", "voz", "gif"};
/** A pasta onde estão; vazia = não há gravações (no computador, nos testes). */
inline std::string& folder() { static std::string f; return f; }
inline std::string pathOf(int feature) { return folder() + "/" + kNames[std::max(0, std::min(pro::kTools - 1, feature))] + ".mp4"; }

struct Picture {
    int w = 0, h = 0;
    int64_t at = 0;  // ms, desde o princípio da gravação
    std::vector<uint8_t> rgba;
};
/** Uma imagem do vídeo, já direita e do tamanho [w] x [h]. */
inline std::shared_ptr<Picture> picture(const clip::Shot& s, int w, int h, int64_t at) {
    auto p = std::make_shared<Picture>();
    p->w = w; p->h = h; p->at = at;
    p->rgba = clip::small(s, w, h);
    return p;
}

/** Uma gravação a tocar em ciclo. Um fio lê-a de ponta a ponta, um pouco à frente do que se pede, e guarda poucas imagens prontas. */
class Player {
public:
    static constexpr size_t kAhead = 3;  // imagens prontas à frente do instante pedido
    Player(std::string path, int w, int h) : w_(w), h_(h), worker_([this, path = std::move(path)] { work(path); }) {}
    ~Player() { { std::lock_guard<std::mutex> g(m_); quit_ = true; } wake_.notify_all(); if (worker_.joinable()) worker_.join(); }
    Player(const Player&) = delete;
    Player& operator=(const Player&) = delete;
    int w() const { return w_; }
    int h() const { return h_; }
    /** Quanto dura (ms); 0 enquanto não se sabe. */
    int64_t length() const { return length_.load(); }
    bool broken() const { return broken_.load(); }
    /** A imagem do instante [ms] (dá a volta no fim); nula enquanto ainda não há nenhuma. */
    std::shared_ptr<const Picture> at(int64_t ms) {
        std::lock_guard<std::mutex> g(m_);
        const int64_t total = length_.load();
        const int64_t want = total > 0 ? ms % total : ms;
        if (want != asked_) { asked_ = want; wake_.notify_all(); }
        while (ready_.size() > 1 && ready_[1]->at <= want) { shown_ = ready_.front(); ready_.pop_front(); }
        if (!ready_.empty() && ready_.front()->at <= want) shown_ = ready_.front();
        return shown_;
    }

private:
    void work(const std::string& path) {
        std::shared_ptr<clip::Source> src = clip::opener() ? clip::opener()(path) : nullptr;
        if (!src || src->frames().empty()) { broken_ = true; return; }
        const std::vector<int64_t> times = src->frames();
        const auto msOf = [&](size_t i) { return (times[i] - times.front()) / 1000; };
        const int64_t step = times.size() > 1 ? msOf(1) : 33;
        length_ = msOf(times.size() - 1) + step;
        size_t next = 0;
        clip::Shot shot;
        // o pedido ficou para trás do que está pronto: deu a volta (ou saltou para trás)
        const auto behind = [&] { return !ready_.empty() && asked_ + 2 * step < ready_.front()->at; };
        for (;;) {
            size_t i;
            {
                std::unique_lock<std::mutex> g(m_);
                const auto need = [&] {
                    if (quit_) return true;
                    if (behind()) return true;
                    if (next >= times.size()) return false;  // chegou ao fim: espera que o pedido dê a volta
                    return static_cast<size_t>(std::count_if(ready_.begin(), ready_.end(), [&](const std::shared_ptr<const Picture>& p) { return p->at > asked_; })) < kAhead;
                };
                wake_.wait(g, need);
                if (quit_) return;
                if (behind() || next >= times.size()) {  // do princípio outra vez
                    ready_.clear();
                    next = std::min(times.size() - 1, static_cast<size_t>(std::upper_bound(times.begin(), times.end(), times.front() + asked_ * 1000) - times.begin()) - (asked_ > 0 ? 1 : 0));
                }
                i = next++;
            }
            if (!src->shot(i, &shot)) { broken_ = true; return; }
            auto p = picture(shot, w_, h_, msOf(i));
            std::lock_guard<std::mutex> g(m_);
            ready_.push_back(std::move(p));
            while (ready_.size() > kAhead + 3) ready_.pop_front();
        }
    }

    const int w_, h_;
    std::mutex m_;
    std::condition_variable wake_;
    std::deque<std::shared_ptr<const Picture>> ready_;
    std::shared_ptr<const Picture> shown_;
    int64_t asked_ = 0;
    bool quit_ = false;
    std::atomic<int64_t> length_{0};
    std::atomic<bool> broken_{false};
    std::thread worker_;
};

/** Uma imagem parada de cada gravação, para a tira de baixo. Faz-se noutro fio, uma vez por tamanho. */
class Posters {
public:
    ~Posters() { stop(); }
    /** A de [feature], ou nula enquanto não está pronta (ou se não há gravações). */
    std::shared_ptr<const Picture> of(int feature, int w, int h) {
        if (folder().empty() || !clip::opener() || w < 4 || h < 4) return nullptr;
        if (w != w_ || h != h_) { stop(); w_ = w; h_ = h; start(); }
        std::lock_guard<std::mutex> g(m_);
        return all_[static_cast<size_t>(feature)];
    }

private:
    void start() {
        quit_ = false;
        worker_ = std::thread([this, w = w_, h = h_] {
            for (int f = 0; f < pro::kTools && !quit_; ++f) {
                std::shared_ptr<clip::Source> src = clip::opener()(pathOf(f));
                if (!src || src->frames().empty()) continue;
                const size_t i = src->frames().size() * 2 / 5;  // do meio para o princípio: já se vê a ferramenta a trabalhar
                clip::Shot s;
                if (!src->shot(i, &s)) continue;
                auto p = picture(s, w, h, 0);
                std::lock_guard<std::mutex> g(m_);
                all_[static_cast<size_t>(f)] = std::move(p);
            }
        });
    }
    void stop() {
        quit_ = true;
        if (worker_.joinable()) worker_.join();
        std::lock_guard<std::mutex> g(m_);
        all_ = {};
    }
    int w_ = 0, h_ = 0;
    std::mutex m_;
    std::array<std::shared_ptr<const Picture>, pro::kTools> all_{};
    std::atomic<bool> quit_{false};
    std::thread worker_;
};

/** O que a montra usa: a gravação que está à vista (e a que está a sair), e as paradas. */
class Reels {
public:
    /** A imagem de [feature] no instante [ms], do tamanho [w] x [h]; nula se não há gravações ou ainda não chegou. */
    std::shared_ptr<const Picture> frame(int feature, int64_t ms, int w, int h) {
        if (folder().empty() || !clip::opener() || w < 4 || h < 4) return nullptr;
        Slot* s = slot(feature, w, h);
        return s && s->player ? s->player->at(ms) : nullptr;
    }
    /** Quanto dura (ms); 0 se ainda não se sabe. */
    int64_t length(int feature) const {
        for (const Slot& s : slots_) if (s.feature == feature && s.player) return s.player->length();
        return 0;
    }
    std::shared_ptr<const Picture> poster(int feature, int w, int h) { return posters_.of(feature, w, h); }
    /** A montra fechou-se: os fios param. */
    void rest() { for (Slot& s : slots_) { s.player.reset(); s.feature = -1; } }

private:
    struct Slot { int feature = -1; int64_t used = 0; std::unique_ptr<Player> player; };
    Slot* slot(int feature, int w, int h) {
        ++clock_;
        for (Slot& s : slots_) if (s.feature == feature && s.player && s.player->w() == w && s.player->h() == h) { s.used = clock_; return &s; }
        Slot* old = &slots_[0];  // fica a que se usou há mais tempo
        for (Slot& s : slots_) if (s.used < old->used) old = &s;
        old->player.reset();
        old->feature = feature; old->used = clock_;
        old->player = std::make_unique<Player>(pathOf(feature), w, h);
        return old;
    }
    std::array<Slot, 3> slots_{};
    int64_t clock_ = 0;
    Posters posters_;
};

}  // namespace studio::montra
