// As imagens do telemóvel, vistas pela app: o que há, as amostras e o ficheiro de cada uma. Quem as vai buscar é uma [Source] (no Android,
// studio_gallery.hpp); aqui está o que a interface usa e o fio que lê o que se escolheu, sem nunca parar o ecrã.
#pragma once
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "studio_intake.hpp"
#include "studio_photo.hpp"

namespace studio::media {

struct Entry { int64_t id = 0; std::string name, folder; };
struct Thumb { int w = 0, h = 0; std::vector<uint8_t> rgba; };
using List = std::shared_ptr<const std::vector<Entry>>;

class Source {
public:
    virtual ~Source() = default;
    /** Pode ver as imagens? Se não, [ask] mostra o pedido do Android. */
    virtual bool allowed() = 0;
    virtual void ask() = 0;
    /** Volta a ler a lista, noutro fio. */
    virtual void refresh() = 0;
    /** A última lista lida, da mais nova para a mais velha; nula enquanto não há. */
    virtual List list() = 0;
    /** A amostra de uma imagem; nula enquanto se faz (pede-se só por perguntar). */
    virtual std::shared_ptr<const Thumb> thumb(int64_t id) = 0;
    /** Há coisas novas desde a última pergunta? */
    virtual bool news() = 0;
    /** O ficheiro, tal como é. Espera por ele: chama-se noutro fio. */
    virtual bool read(int64_t id, std::vector<uint8_t>* file) = 0;
};

/** Uma imagem pronta a pôr na folha. [hold]: quantos frames dura. */
struct Loaded { std::vector<uint8_t> file; png::Image img; int w = 0, h = 0, hold = 1; bool ok = false; };

/** Lê o que se escolheu, por ordem. Tem no máximo [kAhead] prontas à espera: uma sequência grande não enche a memória. */
class Loader {
public:
    static constexpr size_t kAhead = 3;
    struct Want { int64_t id = 0; int hold = 1; };
    ~Loader() { stop(); }
    void start(Source& from, std::vector<Want> what) {
        stop();
        quit_ = false;
        total_ = what.size();
        taken_ = 0;
        thread_ = std::thread([this, &from, what = std::move(what)] {
            for (const Want& w : what) {
                Loaded l;
                l.hold = w.hold;
                png::Image img;
                l.ok = !quit_ && from.read(w.id, &l.file) && photo::open(l.file.data(), l.file.size(), &img);
                l.w = img.w; l.h = img.h;
                l.img = std::move(img);
                if (!l.ok) std::vector<uint8_t>().swap(l.file);
                std::unique_lock<std::mutex> g(m_);
                room_.wait(g, [&] { return quit_ || ready_.size() < kAhead; });
                if (quit_) return;
                ready_.push_back(std::move(l));
            }
        });
    }
    void stop() {
        { std::lock_guard<std::mutex> g(m_); quit_ = true; }
        room_.notify_all();
        if (thread_.joinable()) thread_.join();
        ready_.clear();
        total_ = taken_ = 0;
    }
    bool active() const { return total_ > 0; }
    bool finished() const { return total_ > 0 && taken_ == total_; }
    size_t total() const { return total_; }
    size_t taken() const { return taken_; }
    bool take(Loaded* l) {
        std::lock_guard<std::mutex> g(m_);
        if (ready_.empty()) return false;
        *l = std::move(ready_.front());
        ready_.pop_front();
        ++taken_;
        room_.notify_all();
        return true;
    }

private:
    std::thread thread_;
    std::mutex m_;
    std::condition_variable room_;
    std::deque<Loaded> ready_;
    std::atomic<bool> quit_{false};
    size_t total_ = 0, taken_ = 0;
};

/** A sequência numerada a que pertence a imagem [id] (pelo menos três), ou nada. Cada uma com os frames que dura: um número que falta segura a anterior. */
inline std::vector<Loader::Want> sequenceOf(const std::vector<Entry>& all, int64_t id) {
    std::string folder;
    for (const Entry& e : all) if (e.id == id) folder = e.folder;
    std::vector<std::string> names;
    std::vector<int64_t> ids;
    for (const Entry& e : all) if (e.folder == folder) { names.push_back(e.name); ids.push_back(e.id); }
    for (const intake::Sequence& s : intake::sequences(names)) {
        if (s.files.size() < 3 || std::none_of(s.files.begin(), s.files.end(), [&](int f) { return ids[static_cast<size_t>(f)] == id; })) continue;
        std::vector<Loader::Want> out;
        for (const int f : s.frames) {
            const int64_t at = ids[static_cast<size_t>(f)];
            if (!out.empty() && out.back().id == at) ++out.back().hold; else out.push_back({at, 1});
        }
        return out;
    }
    return {};
}

}  // namespace studio::media
