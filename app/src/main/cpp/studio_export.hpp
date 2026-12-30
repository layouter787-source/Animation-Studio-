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

#include "studio_lang.hpp"
#include "studio_app.hpp"
#include "studio_cover.hpp"
#include "studio_scene.hpp"

namespace studio::out {

/** Para onde vão as imagens. Tudo no fio do [Exporter]; destruir sem [finish] deita fora o que estava feito. */
class Sink {
public:
    virtual ~Sink() = default;
    /** O que se ouve, e durante quantas amostras. Antes de [start]; não se chama se não houver som. */
    virtual void sound(std::shared_ptr<const sound::Mix> mix, int64_t length) { (void)mix; (void)length; }
    virtual bool start(int w, int h, int fps) = 0;
    /** Querem-se as imagens sem o papel? Então vêm com transparência, com as cores por multiplicar; se não, opacas. */
    virtual bool clear() const { return false; }
    /** Uma imagem que dura [hold] frames. */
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
    /** Onde se pode ir escrevendo o que ainda não está pronto. */
    virtual std::string room() = 0;
    /** Põe uma cópia de [path] onde a pessoa a encontre, com o nome [name] (já com a terminação). Corre noutro fio. */
    virtual bool keep(const std::string& path, const std::string& name) = 0;
};

/** Um nome que serve para um ficheiro. */
inline std::string fileName(std::string s) {
    for (char& c : s) if (static_cast<unsigned char>(c) < 32 || std::string("/\\:*?\"<>|").find(c) != std::string::npos) c = '-';
    while (!s.empty() && (s.back() == ' ' || s.back() == '.')) s.pop_back();
    while (!s.empty() && (s.front() == ' ' || s.front() == '.')) s.erase(s.begin());
    size_t n = std::min<size_t>(s.size(), 80);
    while (n < s.size() && n > 0 && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) --n;  // não corta uma letra a meio
    s.resize(n);
    return s.empty() ? tr("Animação") : s;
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

/** O mesmo para uma fotografia: ao pixel, sem formato de vídeo. [side]: o lado maior; 0 = tal como está. */
inline Frame photoFor(int w, int h, int side) {
    const double k = side > 0 && side < std::max(w, h) ? static_cast<double>(side) / std::max(w, h) : 1.0;
    Frame f;
    f.w = std::max(1, static_cast<int>(std::lround(w * k))); f.h = std::max(1, static_cast<int>(std::lround(h * k)));
    f.view.scale = k == 1.0 ? 1.f : std::max(static_cast<float>(f.w) / static_cast<float>(w), static_cast<float>(f.h) / static_cast<float>(h));
    return f;
}

/** Os frames que é preciso pintar e quanto dura cada um: frames seguidos com os mesmos desenhos, no mesmo sítio, são uma imagem só. */
struct Take { int64_t frame = 0; int hold = 1; };
inline std::vector<Take> takesOf(const pdoc::Doc& doc) {
    std::vector<Take> out;
    struct Seen {
        size_t layer; int64_t drawing; motion::Pose pose; bones::Ref skin;
        bool operator==(const Seen& o) const { return layer == o.layer && drawing == o.drawing && pose == o.pose && bones::same(skin, o.skin); }
    };
    std::vector<Seen> last, now;
    for (int64_t f = 0; f < doc.length(); ++f) {
        now.clear();
        if (!doc.camera.empty()) now.push_back({doc.layers.size(), 0, motion::at(doc.camera, static_cast<float>(f)), nullptr});
        for (size_t i = 0; i < doc.layers.size(); ++i) {
            const pdoc::Layer& l = doc.layers[i];
            const int64_t d = pdoc::Doc::opacityAt(l, f) > 0 ? doc.drawingAt(l, f) : -1;
            const auto it = doc.drawings.find(d);
            if (d >= 0 && it != doc.drawings.end() && !it->second.strokes.empty()) now.push_back({i, d, motion::at(l.move, static_cast<float>(f)), doc.skinOf(l, static_cast<float>(f))});
        }
        if (f > 0 && now == last) ++out.back().hold;
        else out.push_back({f, 1});
        last.swap(now);
    }
    return out;
}

/** O mesmo para o filme do modo Studio, a [fps] imagens por segundo. */
inline std::vector<Take> takesOf(const film::Film& f, const pdoc::Doc& doc, const field::Field& field, int fps, int rate) {
    std::vector<Take> out;
    film::Scene last;
    const int64_t end = f.length();
    for (int64_t k = 0; sound::atFrame(k, rate) < end; ++k) {
        film::Scene now = film::sceneAt(f, doc, field, fps, sound::atFrame(k, rate), {});
// um frame vazio é a folha em branco; quem se dissolvia nele fica a dissolver-se sozinho
        const auto blank = [](const film::Part& p) { return p.blank(); };
        for (size_t i = 0; i < now.parts.size(); ++i) if (now.parts[i].mixed && (i == 0 || blank(now.parts[i - 1]))) now.parts[i].mixed = false;
        now.parts.erase(std::remove_if(now.parts.begin(), now.parts.end(), blank), now.parts.end());
        if (k > 0 && now.parts == last.parts) ++out.back().hold;
        else out.push_back({k, 1});
        last = std::move(now);
    }
    return out;
}

/** Pinta o frame [frame] visto por [view], com [w] x [h]; [clear]: sem o papel (cores multiplicadas pela transparência). false = não conseguiu (pinta-se na CPU). */
using Paint = std::function<bool(app::Session&, int64_t frame, const Xform& view, int w, int h, bool clear, std::vector<uint8_t>* rgba)>;
using PaintFilm = std::function<bool(app::Session&, const film::Scene& now, int w, int h, bool clear, std::vector<uint8_t>* rgba)>;

class Exporter {
public:
    enum class End : int { None, Done, Failed };
    ~Exporter() { stop(); }

    /** [guides]: com as guias por cima. */
    void film(app::Session& S, int side, std::unique_ptr<Sink> to, bool guides = false) {
        stop();
        S.unrest();
        takes_ = takesOf(S.project()->doc);
        montage_ = false;
        size_ = frameFor(S.field().fw, S.field().fh, side);
        rule(S, guides);
        size_.view = field::onFrame(size_.view, S.field());
        begin(S, S.length(), S.fps(), sound::atFrame(S.length(), S.fps()), std::move(to));
    }
    /** O filme do modo Studio. [rate]: as imagens por segundo; 0 = as que ele pede. O som é o que se ouve nele: está aberto. */
    void film(app::Session& S, const film::Film& what, int side, std::unique_ptr<Sink> to, bool guides = false, int rate = 0) {
        stop();
        rate_ = rate > 0 ? rate : film::rate(what, S.fps());
        montage_ = true;
        movie_ = what;
        takes_ = takesOf(what, S.project()->doc, S.field(), S.fps(), rate_);
        const field::Field now = film::screenOf(what, S.field());
        size_ = frameFor(now.fw, now.fh, side);
        rule(S, guides);
        int total = 0;
        for (const Take& t : takes_) total += t.hold;
        begin(S, total, rate_, what.length(), std::move(to));
    }
    /** Uma fotografia: uma imagem só, com o que o corte dela mostra. [side]: o lado maior, 0 = tal como está. */
    void photo(app::Session& S, const film::Film& what, int side, std::unique_ptr<Sink> to) {
        stop();
        rate_ = film::rate(what, S.fps());
        montage_ = true;
        movie_ = what;
        takes_ = {Take{0, 1}};
        const field::Field now = film::screenOf(what, S.field());
        const bool cut = what.cut.on;
        size_ = photoFor(cut ? static_cast<int>(std::lround(what.cut.w)) : now.fw, cut ? static_cast<int>(std::lround(what.cut.h)) : now.fh, side);
        size_.view = size_.view.after(what.cut.out());
        rule(S, false);
        begin(S, 1, rate_, what.length(), std::move(to));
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
        clip::booth(true).clear();
    }
    bool active() const { return worker_.joinable(); }
    int total() const { return total_; }
    int written() const { return written_; }

    /** Uma volta do fio principal: pinta a imagem seguinte, se houver lugar. true = pintou. */
    bool step(app::Session& S, const Paint& paint, const PaintFilm& paintFilm = nullptr) {
        if (!active() || total_ < 1 || end_ != End::None || next_ >= takes_.size()) return false;
        Shot s;
        {
            std::lock_guard<std::mutex> g(m_);
            if (ready_.size() >= kAhead) return false;
            if (!spare_.empty()) { s.rgba = std::move(spare_.back()); spare_.pop_back(); }
        }
        const Take t = takes_[next_];
        s.hold = t.hold;
        if (montage_) {
            film::Scene now = film::sceneAt(movie_, S.project()->doc, S.field(), S.fps(), sound::atFrame(t.frame, rate_), size_.view);
            cpu_ = cpu_ || !paintFilm || !paintFilm(S, now, size_.w, size_.h, clear_, &s.rgba);
            if (cpu_) { s.rgba.clear(); s.film = cover::shotOf(S, std::move(now), true); }
        } else {
            const Xform view = S.through(size_.view, t.frame);
            cpu_ = cpu_ || !paint || !paint(S, t.frame, view, size_.w, size_.h, clear_, &s.rgba);
            if (cpu_) { s.rgba.clear(); s.scene = cover::sceneAt(S, t.frame, view, size_.w, size_.h); }
        }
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
    /** As guias, já no sítio e na grossura do que se exporta: finas, como no ecrã. */
    void rule(const app::Session& S, bool on) {
        over_.clear();
        const field::Field page = montage_ ? film::screenOf(movie_, S.field()) : S.field();
        if (on) field::show(over_, page, field::onFrame(size_.view, page), static_cast<float>(std::min(size_.w, size_.h)) / 360.f, static_cast<float>(size_.w), static_cast<float>(size_.h));
    }
    void begin(app::Session& S, int total, int fps, int64_t length, std::unique_ptr<Sink> to) {
        total_ = total;
        next_ = 0; written_ = 0;
        quit_ = full_ = cpu_ = false;
        clear_ = to->clear();
        end_ = End::None;
        worker_ = std::thread([this, fps, mix = S.sound().mix(), length, sink = std::shared_ptr<Sink>(std::move(to))]() mutable {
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

    static constexpr size_t kAhead = 2;  // imagens à espera: chega para nenhum dos fios parar, sem encher a memória
    struct Shot { std::vector<uint8_t> rgba; cover::Scene scene; cover::Shot film; int hold = 1; };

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
            if (s.rgba.empty() && montage_) {
                s.rgba.assign(static_cast<size_t>(size_.w) * static_cast<size_t>(size_.h) * 4, clear_ ? 0 : 255);
                cover::paintFilm(s.film, s.rgba.data(), size_.w * 4, size_.w, size_.h);
            } else if (s.rgba.empty()) s.rgba = cover::paint(s.scene, clear_).rgba;
            marks::paint(s.rgba.data(), size_.w * 4, size_.w, size_.h, over_);
            if (clear_) loosen(s.rgba);
            if (!sink.frame(s.rgba, s.hold)) return false;
            written_ += s.hold;
            std::lock_guard<std::mutex> g(m_);
            spare_.push_back(std::move(s.rgba));
        }
        return sink.finish();
    }

    /** As cores deixam de vir multiplicadas pela transparência. */
    static void loosen(std::vector<uint8_t>& px) {
        for (size_t i = 0; i + 3 < px.size(); i += 4) {
            const int a = px[i + 3];
            if (a == 0 || a == 255) continue;
            for (size_t k = 0; k < 3; ++k) px[i + k] = static_cast<uint8_t>(std::min(255, (px[i + k] * 255 + a / 2) / a));
        }
    }

    std::vector<Take> takes_;
    std::vector<marks::Mark> over_;
    bool clear_ = false;
    Frame size_;
    film::Film movie_;
    bool montage_ = false;  // o que se exporta é [movie_], a [rate_] imagens por segundo
    int rate_ = 24;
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
