// Miniaturas dos frames, pintadas num trabalhador à parte: quem desenha a interface nunca espera por elas. Enquanto a nova não
// está pronta mostra-se a anterior.
//  - No fio principal só se leem do documento os traços novos (os outros já se conhecem pelo seu uid).
//  - Se o desenho só cresceu por cima, o trabalhador pinta apenas os traços novos.
//  - Um pedido mais recente do mesmo desenho substitui o que ainda não começou.
#pragma once
#include <condition_variable>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "studio_app.hpp"
#include "studio_dpaint.hpp"
#include "studio_pool.hpp"

namespace studio::thumbs {

struct Thumb {
    uint32_t version = 0;  // a do desenho que mostra, mais um
    int w = 0, h = 0;
    bool empty = true;
    std::vector<uint8_t> px;
};

class Thumbs {
public:
    Thumbs() = default;
    Thumbs(const Thumbs&) = delete;
    Thumbs& operator=(const Thumbs&) = delete;
    ~Thumbs() {
        {
            std::lock_guard<std::mutex> g(m_);
            quit_ = true;
        }
        wake_.notify_all();
        if (worker_.joinable()) worker_.join();
    }

    /** Começa uma imagem da interface: lê do documento poucos desenhos por imagem, os outros ficam para a próxima. */
    void begin() { budget_ = kPerDraw; more_ = false; collect(); }

    /** A miniatura do desenho [id], de [w] x [h]; a mais recente que houver. */
    const Thumb& get(app::Session& S, int64_t id, int w, int h) {
        if (serial_ != S.projectSerial()) reset(S.projectSerial());
        Known& k = known_[id];
        const uint32_t v = S.drawingVersion(id) + 1;
        if (k.thumb.version == v && k.thumb.w == w && k.thumb.h == h) return k.thumb;
        const auto d = S.project()->doc.drawings.find(id);
        if (d == S.project()->doc.drawings.end() || d->second.strokes.empty()) {
            k.thumb = Thumb{v, w, h, true, {}};
            k.asked = 0;
            return k.thumb;
        }
        if (k.asked == v && k.w == w && k.h == h) return k.thumb;  // já se está a fazer
        if (budget_ <= 0) { more_ = true; return k.thumb; }
        --budget_;
        k.asked = v; k.w = w; k.h = h;
        auto job = std::make_unique<Job>();
        job->id = id; job->version = v; job->w = w; job->h = h; job->serial = serial_;
        job->view.scale = std::min(static_cast<float>(w) / S.field().fw, static_cast<float>(h) / S.field().fh);
        job->view.ox = (w - S.field().fw * job->view.scale) * 0.5f;
        job->view.oy = (h - S.field().fh * job->view.scale) * 0.5f;
        job->view = field::onFrame(job->view, S.field());
        read(S, id, d->second, job.get());
        {
            std::lock_guard<std::mutex> g(m_);
            jobs_[id] = std::move(job);
            if (!worker_.joinable()) worker_ = std::thread([this]() { loop(); });
        }
        wake_.notify_one();
        return k.thumb;
    }

    /** Não guarda mais do que [n]: as outras fazem-se outra vez se voltarem a ser precisas. */
    void keep(size_t n) { if (known_.size() > n && !working()) known_.clear(); }
    /** Há miniaturas novas para mostrar, ou ainda por pedir? */
    bool ready() const {
        std::lock_guard<std::mutex> g(m_);
        return more_ || !done_.empty();
    }
    /** Há alguma a fazer? */
    bool working() const {
        std::lock_guard<std::mutex> g(m_);
        return !jobs_.empty() || busy_;
    }
    /** Espera que acabem as pedidas (para os testes). */
    void wait() {
        std::unique_lock<std::mutex> g(m_);
        idle_.wait(g, [this]() { return jobs_.empty() && !busy_; });
    }

private:
    static constexpr int kPerDraw = 2;
    static constexpr size_t kRead = 4;  // desenhos cujos traços lidos se guardam

    struct Entry {
        std::shared_ptr<const dpaint::Item> item;
        Xform place;
        uint32_t set = 0;
        bool operator==(const Entry& o) const { return item == o.item && place == o.place && set == o.set; }
    };
    struct Job {
        int64_t id = 0;
        uint64_t serial = 0;
        uint32_t version = 0;
        int w = 0, h = 0;
        Xform view;
        std::vector<Entry> items;
    };
    struct Known {
        Thumb thumb;
        uint32_t asked = 0;
        int w = 0, h = 0;
    };
    struct Read {
        std::map<uint64_t, std::shared_ptr<const dpaint::Item>> items;
        uint64_t used = 0;
    };

    void reset(uint64_t serial) {
        serial_ = serial;
        known_.clear();
        read_.clear();
        std::lock_guard<std::mutex> g(m_);
        asking_ = serial;
        jobs_.clear();
        done_.clear();
    }

    /** Traz para cá o que o trabalhador acabou. */
    void collect() {
        std::map<int64_t, Thumb> got;
        {
            std::lock_guard<std::mutex> g(m_);
            got.swap(done_);
        }
        for (auto& kv : got) known_[kv.first].thumb = std::move(kv.second);
    }

    void read(app::Session& S, int64_t id, pdoc::Drawing& d, Job* job) {
        Read& r = read_[id];
        r.used = ++tick_;
        std::map<uint64_t, std::shared_ptr<const dpaint::Item>> now;
        job->items.reserve(d.strokes.size());
        for (size_t i = 0; i < d.strokes.size(); ++i) {
            pdoc::Stroke& s = d.strokes[i];
            if (!s.uid) s.uid = pdoc::freshUid();
            std::shared_ptr<const dpaint::Item>& it = now[s.uid];
            const auto had = r.items.find(s.uid);
            if (!it && had != r.items.end()) it = had->second;
            if (!it) {
                auto fresh = std::make_shared<dpaint::Item>();
                if (!dpaint::itemAt(*S.project(), id, i, true, fresh.get(), [](const std::vector<uint8_t>& file, dpaint::Item* it) {
                    it->packed = std::make_shared<const std::vector<uint8_t>>(file);  // abre-a o trabalhador
                    return it->waiting = true;
                })) { now.erase(s.uid); continue; }
                it = std::move(fresh);
            }
            job->items.push_back({it, s.place, s.set});
        }
        r.items.swap(now);
        while (read_.size() > kRead) {
            auto old = read_.begin();
            for (auto it = read_.begin(); it != read_.end(); ++it) if (it->second.used < old->second.used) old = it;
            read_.erase(old);
        }
    }

    // ---------- o trabalhador ----------

    void loop() {
        pool::solo();  // os outros núcleos ficam para o traço
        std::unique_lock<std::mutex> g(m_);
        for (;;) {
            wake_.wait(g, [this]() { return quit_ || !jobs_.empty(); });
            if (quit_) return;
            const std::unique_ptr<Job> job = std::move(jobs_.begin()->second);
            jobs_.erase(jobs_.begin());
            busy_ = true;
            g.unlock();
            Thumb t = paint(*job);
            g.lock();
            busy_ = false;
            if (job->serial == asking_) done_[job->id] = std::move(t);
            if (jobs_.empty()) idle_.notify_all();
        }
    }

    static constexpr int kSmall = 320;        // o lado das imagens reduzidas, o bastante para uma miniatura
    static constexpr size_t kSmalls = 60;
    dpaint::Item itemOf(const Entry& e) {
        dpaint::Item it = *e.item;
        if (it.waiting && it.packed) {
            auto s = small_.find(it.blob);
            if (s == small_.end()) {
                if (small_.size() >= kSmalls) small_.clear();
                png::Image img;
                if (photo::open(it.packed->data(), it.packed->size(), &img)) img = photo::reduced(img, kSmall);
                else { img.w = img.h = 1; img.rgba.assign(4, 0); }
                s = small_.emplace(it.blob, std::move(img)).first;
            }
            dpaint::resizeImage(&it, s->second.w, s->second.h);
            it.img.rgba = s->second.rgba;
            it.waiting = false;
        }
        it.place = e.place;
        it.set = e.set;
        return it;
    }
    static bool simple(const Entry& e) { return !e.set && (e.item->isImage || !render::isFill(e.item->el)); }

    Thumb paint(const Job& job) {
        if (job.serial != smallSerial_) { small_.clear(); smallSerial_ = job.serial; }
        // só cresceu por cima do que já está pintado?
        bool grows = layer_ && lastId_ == job.id && lastSerial_ == job.serial && lastView_ == job.view && layer_->width() == job.w &&
                     layer_->height() == job.h && last_.size() <= job.items.size() && std::equal(last_.begin(), last_.end(), job.items.begin());
        for (size_t i = 0; grows && i < job.items.size(); ++i) grows = simple(job.items[i]);
        if (grows) {
            for (size_t i = last_.size(); i < job.items.size(); ++i) dpaint::paintItem(*layer_, itemOf(job.items[i]), &job.view);
        } else {
            layer_ = std::make_unique<canvas::Layer>(job.w, job.h);
            std::vector<dpaint::Item> items;
            items.reserve(job.items.size());
            for (const Entry& e : job.items) items.push_back(itemOf(e));
            dpaint::paintLoaded(*layer_, items, &job.view);
        }
        last_ = job.items;
        lastId_ = job.id; lastSerial_ = job.serial; lastView_ = job.view;

        Thumb t;
        t.version = job.version; t.w = job.w; t.h = job.h; t.empty = false;
        t.px.assign(static_cast<size_t>(job.w) * job.h * 4, 255);
        for (int y = 0; y < job.h; ++y)
            for (int x = 0; x < job.w; ++x) {
                const canvas::Tile* tile = layer_->tile(x / canvas::kTile, y / canvas::kTile);
                if (!tile) continue;
                const uint8_t* s = tile->data() + ((y % canvas::kTile) * canvas::kTile + x % canvas::kTile) * 4;
                uint8_t* p = &t.px[(static_cast<size_t>(y) * job.w + x) * 4];
                for (int k = 0; k < 3; ++k) p[k] = static_cast<uint8_t>(std::min(255, s[k] + 255 - s[3]));  // sobre branco
            }
        return t;
    }

    // do fio principal
    std::map<int64_t, Known> known_;
    std::map<int64_t, Read> read_;
    uint64_t serial_ = 0, tick_ = 0;
    int budget_ = kPerDraw;
    bool more_ = false;
    // partilhado
    mutable std::mutex m_;
    std::condition_variable wake_, idle_;
    std::map<int64_t, std::unique_ptr<Job>> jobs_;
    std::map<int64_t, Thumb> done_;
    uint64_t asking_ = 0;  // o projeto aberto: o que sobra de outro deita-se fora
    bool busy_ = false, quit_ = false;
    std::thread worker_;
    // só do trabalhador: a última que pintou
    std::unique_ptr<canvas::Layer> layer_;
    std::vector<Entry> last_;
    int64_t lastId_ = -1;
    uint64_t lastSerial_ = 0, smallSerial_ = 0;
    std::map<int64_t, png::Image> small_;  // as imagens do projeto, reduzidas
    Xform lastView_;
};

}  // namespace studio::thumbs
