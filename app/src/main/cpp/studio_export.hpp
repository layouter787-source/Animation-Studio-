// Exportar: que frames se pintam, o fio que os escreve, e o que o aparelho tem de saber fazer. Sem Android: os testes percorrem isto tudo.
//
// Quem pinta é o fio principal (é dele a GPU), uma imagem por volta; quem escreve é outro fio. Um desenho que dura vários frames
// pinta-se uma vez. Sem GPU, o fio principal só lê o desenho e pinta-se no outro.
#pragma once
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "studio_app.hpp"
#include "studio_cover.hpp"

namespace studio::out {

/** Para onde vão as imagens. Tudo no fio do [Exporter]; destruir sem [finish] deita fora o que estava feito. */
class Sink {
public:
    virtual ~Sink() = default;
    /** O que se ouve, e durante quantas amostras. Antes de [start]; não se chama se não houver som. */
    virtual void sound(std::shared_ptr<const sound::Mix> mix, int64_t length) { (void)mix; (void)length; }
    virtual bool start(int w, int h, int fps) = 0;
    /** Uma imagem opaca que dura [hold] frames. */
    virtual bool frame(const std::vector<uint8_t>& rgba, int hold) = 0;
    virtual bool finish() = 0;
};

/** O que só o telemóvel sabe fazer. */
class Device {
public:
    virtual ~Device() = default;
    /** Pode-se guardar? Se não, pede a autorização. */
    virtual bool ready() = 0;
    virtual std::unique_ptr<Sink> film(const std::string& name) = 0;
    /** Guarda uma cópia do projeto [file] onde a pessoa a encontre. Corre noutro fio. */
    virtual bool project(const std::string& file, const std::string& name) = 0;
};

/** Um nome que serve para um ficheiro. */
inline std::string fileName(std::string s) {
    for (char& c : s) if (static_cast<unsigned char>(c) < 32 || std::string("/\\:*?\"<>|").find(c) != std::string::npos) c = '-';
    while (!s.empty() && (s.back() == ' ' || s.back() == '.')) s.pop_back();
    while (!s.empty() && (s.front() == ' ' || s.front() == '.')) s.erase(s.begin());
    size_t n = std::min<size_t>(s.size(), 80);
    while (n < s.size() && n > 0 && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) --n;  // não corta uma letra a meio
    s.resize(n);
    return s.empty() ? "Animação" : s;
}

/** O tamanho do vídeo: [side] no lado menor, sem passar de 16:9 no maior, e par (os codificadores não aceitam ímpares). A folha enche-o. */
struct Frame { int w = 0, h = 0; Xform view; };
inline Frame frameFor(int sheetW, int sheetH, int side) {
    const double k = std::min(static_cast<double>(side) / std::min(sheetW, sheetH), side * 16.0 / 9 / std::max(sheetW, sheetH));
    const auto even = [&](int v) { return std::max(2, static_cast<int>(std::lround(v * k / 2)) * 2); };
    Frame f;
    f.w = even(sheetW); f.h = even(sheetH);
    f.view.scale = std::max(static_cast<float>(f.w) / static_cast<float>(sheetW), static_cast<float>(f.h) / static_cast<float>(sheetH));
    f.view.ox = (static_cast<float>(f.w) - f.view.scale * static_cast<float>(sheetW)) * 0.5f;
    f.view.oy = (static_cast<float>(f.h) - f.view.scale * static_cast<float>(sheetH)) * 0.5f;
    return f;
}

/** Os frames que é preciso pintar e quanto dura cada um: frames seguidos com os mesmos desenhos, no mesmo sítio, são uma imagem só. */
struct Take { int64_t frame = 0; int hold = 1; };
inline std::vector<Take> takesOf(const pdoc::Doc& doc) {
    std::vector<Take> out;
    struct Seen {
        size_t layer; int64_t drawing; motion::Pose pose;
        bool operator==(const Seen& o) const { return layer == o.layer && drawing == o.drawing && pose == o.pose; }
    };
    std::vector<Seen> last, now;
    for (int64_t f = 0; f < doc.length(); ++f) {
        now.clear();
        if (!doc.camera.empty()) now.push_back({doc.layers.size(), 0, motion::at(doc.camera, static_cast<float>(f))});
        for (size_t i = 0; i < doc.layers.size(); ++i) {
            const pdoc::Layer& l = doc.layers[i];
            const int64_t d = pdoc::Doc::opacityAt(l, f) > 0 ? doc.drawingAt(l, f) : -1;
            const auto it = doc.drawings.find(d);
            if (d >= 0 && it != doc.drawings.end() && !it->second.strokes.empty()) now.push_back({i, d, motion::at(l.move, static_cast<float>(f))});
        }
        if (f > 0 && now == last) ++out.back().hold;
        else out.push_back({f, 1});
        last.swap(now);
    }
    return out;
}

/** Pinta o frame [frame] visto por [view], com [w] x [h]. false = não conseguiu (pinta-se na CPU). */
using Paint = std::function<bool(app::Session&, int64_t frame, const Xform& view, int w, int h, std::vector<uint8_t>* rgba)>;

class Exporter {
public:
    enum class End : int { None, Done, Failed };
    ~Exporter() { stop(); }

    void film(app::Session& S, int side, std::unique_ptr<Sink> to) {
        stop();
        takes_ = takesOf(S.project()->doc);
        size_ = frameFor(S.field().fw, S.field().fh, side);
        size_.view = field::onFrame(size_.view, S.field());
        total_ = S.length();
        next_ = 0; written_ = 0;
        quit_ = full_ = cpu_ = false;
        end_ = End::None;
        worker_ = std::thread([this, fps = S.fps(), mix = S.sound().mix(), length = sound::atFrame(S.length(), S.fps()), sink = std::shared_ptr<Sink>(std::move(to))]() mutable {
            if (mix) sink->sound(mix, length);
            for (; mix && mix->waiting(); std::this_thread::sleep_for(std::chrono::milliseconds(20))) {  // um projeto acabado de abrir ainda pode estar a abrir os sons
                std::lock_guard<std::mutex> g(m_);
                if (quit_) break;
            }
            const bool ok = write(*sink, fps);
            sink.reset();
            end_ = ok ? End::Done : End::Failed;
        });
    }
    /** Outro trabalho, sem conta de frames. */
    void task(std::function<bool()> what) {
        stop();
        total_ = 0;
        takes_.clear();
        quit_ = false;
        end_ = End::None;
        worker_ = std::thread([this, what = std::move(what)] { end_ = what() ? End::Done : End::Failed; });
    }
    /** Larga tudo o que estiver a meio. */
    void stop() {
        { std::lock_guard<std::mutex> g(m_); quit_ = true; }
        wake_.notify_all();
        if (worker_.joinable()) worker_.join();
        ready_.clear();
        spare_.clear();
    }
    bool active() const { return worker_.joinable(); }
    int total() const { return total_; }
    int written() const { return written_; }

    /** Uma volta do fio principal: pinta a imagem seguinte, se houver lugar. true = pintou. */
    bool step(app::Session& S, const Paint& paint) {
        if (!active() || total_ < 1 || end_ != End::None || next_ >= takes_.size()) return false;
        Shot s;
        {
            std::lock_guard<std::mutex> g(m_);
            if (ready_.size() >= kAhead) return false;
            if (!spare_.empty()) { s.rgba = std::move(spare_.back()); spare_.pop_back(); }
        }
        const Take t = takes_[next_];
        s.hold = t.hold;
        const Xform view = S.through(size_.view, t.frame);
        cpu_ = cpu_ || !paint || !paint(S, t.frame, view, size_.w, size_.h, &s.rgba);
        if (cpu_) { s.rgba.clear(); s.scene = cover::sceneAt(S, t.frame, view, size_.w, size_.h); }
        ++next_;
        {
            std::lock_guard<std::mutex> g(m_);
            ready_.push_back(std::move(s));
            full_ = next_ >= takes_.size();
        }
        wake_.notify_all();
        return true;
    }
    /** Acabou? Diz-se uma vez. */
    End poll() {
        if (!active() || end_ == End::None) return End::None;
        const End e = end_;
        stop();
        return e;
    }

private:
    static constexpr size_t kAhead = 2;  // imagens à espera: chega para nenhum dos fios parar, sem encher a memória
    struct Shot { std::vector<uint8_t> rgba; cover::Scene scene; int hold = 1; };

    bool write(Sink& sink, int fps) {
        if (!sink.start(size_.w, size_.h, fps)) return false;
        for (;;) {
            Shot s;
            {
                std::unique_lock<std::mutex> g(m_);
                wake_.wait(g, [&] { return quit_ || !ready_.empty() || full_; });
                if (quit_) return false;
                if (ready_.empty()) break;
                s = std::move(ready_.front());
                ready_.pop_front();
            }
            if (s.rgba.empty()) s.rgba = cover::paint(s.scene).rgba;
            if (!sink.frame(s.rgba, s.hold)) return false;
            written_ += s.hold;
            std::lock_guard<std::mutex> g(m_);
            spare_.push_back(std::move(s.rgba));
        }
        return sink.finish();
    }

    std::vector<Take> takes_;
    Frame size_;
    int total_ = 0;
    size_t next_ = 0;
    bool cpu_ = false;
    std::mutex m_;
    std::condition_variable wake_;
    std::deque<Shot> ready_;
    std::vector<std::vector<uint8_t>> spare_;
    bool quit_ = false, full_ = false;
    std::atomic<int> written_{0};
    std::atomic<End> end_{End::None};
    std::thread worker_;
};

}  // namespace studio::out
