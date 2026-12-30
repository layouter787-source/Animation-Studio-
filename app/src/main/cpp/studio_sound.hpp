// O som, sem nada do Android: as contas das faixas (pôr, mover, aparar, partir), o som já aberto (Pcm), quem o abre noutro fio (Bank),
// a mistura (Mix) e quem a dá a ouvir (Player). O altifalante e os formatos comprimidos são do telemóvel e ligam-se por fora.
//
// O tempo conta-se em amostras a 48 kHz, nunca em frames: assim um corte cai onde se quer, e não num frame.
#pragma once
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

#include "studio_pdoc.hpp"

namespace studio::sound {

/** Em [Heard::late]: o ficheiro tem som, mas não se conseguiu tirar. Avisa-se: nunca se fica mudo sem dizer nada. */
inline constexpr int64_t kUnread = INT64_MIN;

using pdoc::Clip;
using pdoc::Track;
using Tracks = std::vector<Track>;

constexpr int kRate = pdoc::kSoundRate;
constexpr int64_t kShortest = kRate / 20;  // o pedaço mais curto

inline int64_t atFrame(int64_t frame, int fps) { return frame * kRate / std::max(1, fps); }
/** Em que frame cai a amostra [at]. */
inline int64_t frameAt(int64_t at, int fps) { return ((at + 1) * std::max(1, fps) - 1) / kRate; }

// ---------- as faixas ----------

/** Onde está o pedaço [id]: faixa e lugar nela. */
inline bool find(const Tracks& t, int64_t id, size_t* track, size_t* at) {
    for (size_t i = 0; i < t.size(); ++i)
        for (size_t k = 0; k < t[i].clips.size(); ++k)
            if (t[i].clips[k].id == id) { *track = i; *at = k; return true; }
    return false;
}
inline const Clip* clipOf(const Tracks& t, int64_t id) { size_t i, k; return find(t, id, &i, &k) ? &t[i].clips[k] : nullptr; }
inline void sorted(Track& t) { std::sort(t.clips.begin(), t.clips.end(), [](const Clip& a, const Clip& b) { return a.start < b.start; }); }
/** O sítio livre mais perto de [want] onde cabe um pedaço com [length], sem contar com o pedaço [but]. */
inline int64_t fit(const Track& t, int64_t length, int64_t want, int64_t but = -1) {
    int64_t best = -1, from = 0;
    const auto gap = [&](int64_t a, int64_t b) {  // b < 0: até ao infinito
        if (b >= 0 && b - a < length) return;
        const int64_t s = std::max(a, b < 0 ? want : std::min(want, b - length));
        if (best < 0 || std::llabs(s - want) < std::llabs(best - want)) best = s;
    };
    for (const Clip& c : t.clips) {
        if (c.id == but) continue;
        gap(from, c.start);
        from = c.start + c.length;
    }
    gap(from, -1);
    return best;
}
/** Muda-o de sítio e, se [track] for outra, de faixa. Nunca fica por cima de outro. */
inline bool move(Tracks& t, int64_t id, int64_t start, size_t track) {
    size_t i, k;
    if (!find(t, id, &i, &k) || track >= t.size()) return false;
    Clip c = t[i].clips[k];
    c.start = fit(t[track], c.length, std::max<int64_t>(0, start), id);
    t[i].clips.erase(t[i].clips.begin() + static_cast<std::ptrdiff_t>(k));
    t[track].clips.push_back(std::move(c));
    sorted(t[track]);
    return true;
}
inline void tameFades(Clip& c) {
    c.fadeIn = std::max<int64_t>(0, std::min(c.fadeIn, c.length));
    c.fadeOut = std::max<int64_t>(0, std::min(c.fadeOut, c.length - c.fadeIn));
}
/** Apara: leva a ponta esquerda (ou a direita) para [at]. O som não anda: só se vê mais ou menos dele. */
inline bool trim(Tracks& t, int64_t id, bool left, int64_t at) {
    size_t i, k;
    if (!find(t, id, &i, &k)) return false;
    Clip& c = t[i].clips[k];
    const int64_t end = c.start + c.length;
    if (left) {
        const int64_t wall = k ? t[i].clips[k - 1].start + t[i].clips[k - 1].length : 0;
        at = std::min(std::max({at, wall, c.start - c.from}), end - kShortest);
        c.from += at - c.start;
        c.length = end - at;
        c.start = at;
    } else {
        int64_t most = c.start + (c.total - c.from);
        if (k + 1 < t[i].clips.size()) most = std::min(most, t[i].clips[k + 1].start);
        at = std::max(std::min(at, most), std::min(c.start + kShortest, end));
        c.length = at - c.start;
    }
    tameFades(c);
    return true;
}
/** Parte-o em dois em [at]; o da direita chama-se [fresh]. */
inline bool split(Tracks& t, int64_t id, int64_t at, int64_t fresh) {
    size_t i, k;
    if (!find(t, id, &i, &k)) return false;
    Clip a = t[i].clips[k];
    if (at < a.start + kShortest || at > a.start + a.length - kShortest) return false;
    Clip b = a;
    b.id = fresh;
    b.start = at;
    b.from = a.from + (at - a.start);
    b.length = a.length - (at - a.start);
    a.length = at - a.start;
    b.fadeIn = 0;
    a.fadeOut = 0;
    tameFades(a);
    tameFades(b);
    t[i].clips[k] = std::move(a);
    t[i].clips.insert(t[i].clips.begin() + static_cast<std::ptrdiff_t>(k) + 1, std::move(b));
    return true;
}
inline bool duplicate(Tracks& t, int64_t id, int64_t fresh) {
    size_t i, k;
    if (!find(t, id, &i, &k)) return false;
    Clip c = t[i].clips[k];
    c.id = fresh;
    c.start = fit(t[i], c.length, c.start + c.length);
    t[i].clips.push_back(std::move(c));
    sorted(t[i]);
    return true;
}
/** Tira-o; uma faixa que fica vazia desaparece. */
inline bool remove(Tracks& t, int64_t id) {
    size_t i, k;
    if (!find(t, id, &i, &k)) return false;
    t[i].clips.erase(t[i].clips.begin() + static_cast<std::ptrdiff_t>(k));
    if (t[i].clips.empty()) t.erase(t.begin() + static_cast<std::ptrdiff_t>(i));
    return true;
}

// ---------- o som aberto ----------

/** Um som aberto: 48 kHz, dois canais, num ficheiro temporário (não ocupa memória). Enquanto se abre já se ouve e se vê o que há. */
class Pcm {
public:
    static constexpr int64_t kChunk = 1 << 17;       // amostras em cada bocado
    static constexpr int64_t kMost = int64_t{kRate} * 60 * 30;  // meia hora
    static constexpr int kPeak = kRate / 100;        // amostras por ponto do desenho da onda
    Pcm() : peaks_(static_cast<size_t>(kMost / kPeak + 1)) {}
    Pcm(const Pcm&) = delete;
    Pcm& operator=(const Pcm&) = delete;
    ~Pcm() {
        for (auto& c : chunks_) if (int16_t* p = c.load()) ::munmap(p, bytes());
        if (fd_ >= 0) ::close(fd_);
    }

    /** Quantas amostras já se podem ouvir. */
    int64_t ready() const { return ready_.load(std::memory_order_acquire); }
    enum State : int { Opening, Open, Broken };
    State state() const { return static_cast<State>(state_.load()); }
    const int16_t* at(int64_t i) const { return chunks_[static_cast<size_t>(i / kChunk)].load(std::memory_order_acquire) + (i % kChunk) * 2; }
    /** O mais alto entre [a] e [b], de 0 a 255. */
    int peak(int64_t a, int64_t b) const {
        const int64_t n = ready() / kPeak;
        int m = 0;
        for (int64_t i = std::max<int64_t>(0, a / kPeak); i < std::min(n, std::max(a / kPeak + 1, (b + kPeak - 1) / kPeak)); ++i) m = std::max<int>(m, peaks_[static_cast<size_t>(i)]);
        return m;
    }

    // só o fio que abre
    bool begin(const std::string& folder) {
        std::string name = folder + "/som-XXXXXX";
        fd_ = ::mkstemp(&name[0]);
        if (fd_ < 0) return false;
        ::unlink(name.c_str());  // some-se sozinho quando se fecha, mesmo que a app morra
        part_.reserve(static_cast<size_t>(kChunk) * 2);
        return true;
    }
    /** Mais [n] amostras. false = já chega (ou não há espaço). */
    bool add(const int16_t* s, int64_t n) {
        while (n > 0) {
            const int64_t room = kChunk - static_cast<int64_t>(part_.size()) / 2, k = std::min(n, room);
            part_.insert(part_.end(), s, s + k * 2);
            s += k * 2;
            n -= k;
            if (static_cast<int64_t>(part_.size()) == kChunk * 2 && (!flush() || done_ >= kMost - kChunk)) return false;
        }
        return true;
    }
    void end(bool fine) {
        if (!part_.empty()) flush();
        part_ = {};
        state_ = fine && ready() > 0 ? Open : Broken;
    }

private:
    static constexpr size_t bytes() { return static_cast<size_t>(kChunk) * 4; }
    bool flush() {
        const int64_t n = static_cast<int64_t>(part_.size()) / 2;
        const size_t c = static_cast<size_t>(done_ / kChunk);
        if (c >= chunks_.size() || n == 0) return false;
        part_.resize(static_cast<size_t>(kChunk) * 2, 0);
        const off_t at = static_cast<off_t>(c * bytes());
        for (size_t put = 0; put < bytes();) {
            const ssize_t w = ::pwrite(fd_, reinterpret_cast<const char*>(part_.data()) + put, bytes() - put, at + static_cast<off_t>(put));
            if (w <= 0) { part_.clear(); return false; }  // sem espaço
            put += static_cast<size_t>(w);
        }
        void* m = ::mmap(nullptr, bytes(), PROT_READ, MAP_SHARED, fd_, at);
        if (m == MAP_FAILED) { part_.clear(); return false; }
        for (int64_t i = 0; i < n; ++i) {
            const size_t k = static_cast<size_t>((done_ + i) / kPeak);
            const int v = std::max(std::abs(static_cast<int>(part_[static_cast<size_t>(i) * 2])), std::abs(static_cast<int>(part_[static_cast<size_t>(i) * 2 + 1]))) >> 7;
            peaks_[k] = static_cast<uint8_t>(std::max<int>(peaks_[k], std::min(255, v)));
        }
        chunks_[c].store(static_cast<int16_t*>(m), std::memory_order_release);
        done_ += n;
        part_.clear();
        // o último ponto da onda pode ainda não estar completo: só se diz pronto o que já não muda
        ready_.store(done_, std::memory_order_release);
        return true;
    }

    std::array<std::atomic<int16_t*>, static_cast<size_t>(kMost / kChunk + 1)> chunks_{};
    std::vector<uint8_t> peaks_;
    std::atomic<int64_t> ready_{0};
    std::atomic<int> state_{Opening};
    std::vector<int16_t> part_;
    int64_t done_ = 0;
    int fd_ = -1;
};

/** Passa qualquer velocidade e número de canais para 48 kHz e dois canais. Filtra bem: não rouba agudos nem inventa outros. */
class Resampler {
public:
    static constexpr int kTaps = 32, kPhases = 256;
    Resampler(int rate, int channels) : rate_(rate), channels_(channels), step_(static_cast<double>(rate) / kRate) {
        if (rate == kRate) return;
        const double cut = std::min(1.0, 1.0 / step_) * 0.95;
        table_.resize(static_cast<size_t>(kTaps) * (kPhases + 1));
        for (int p = 0; p <= kPhases; ++p) {
            double sum = 0;
            for (int i = 0; i < kTaps; ++i) {
                const double x = i - (kTaps / 2 - 1) - static_cast<double>(p) / kPhases, a = M_PI * x * cut, w = 0.5 + 0.5 * std::cos(M_PI * std::min(1.0, std::fabs(x) / (kTaps / 2)));
                const double v = (std::fabs(a) < 1e-9 ? 1.0 : std::sin(a) / a) * w;
                table_[static_cast<size_t>(p * kTaps + i)] = static_cast<float>(v);
                sum += v;
            }
            for (int i = 0; i < kTaps; ++i) table_[static_cast<size_t>(p * kTaps + i)] /= static_cast<float>(sum);
        }
        in_.assign(static_cast<size_t>(kTaps / 2 - 1) * 2, 0.f);
    }
    /** [n] amostras de cada canal, seguidas. */
    void put(const int16_t* s, size_t n, std::vector<int16_t>* out) {
        out->clear();
        if (channels_ <= 0) return;
        if (rate_ == kRate) {
            out->reserve(n * 2);
            for (size_t i = 0; i < n; ++i) { float l, r; pair(s + i * static_cast<size_t>(channels_), &l, &r); out->push_back(clip(l)); out->push_back(clip(r)); }
            return;
        }
        for (size_t i = 0; i < n; ++i) { float l, r; pair(s + i * static_cast<size_t>(channels_), &l, &r); in_.push_back(l); in_.push_back(r); }
        run(out);
    }
    /** O que ainda faltava sair. */
    void finish(std::vector<int16_t>* out) {
        out->clear();
        if (rate_ == kRate) return;
        in_.insert(in_.end(), static_cast<size_t>(kTaps / 2) * 2, 0.f);
        run(out);
    }

private:
    static int16_t clip(float v) { return static_cast<int16_t>(std::lround(std::max(-32768.f, std::min(32767.f, v)))); }
    void pair(const int16_t* s, float* l, float* r) const {
        if (channels_ == 1) { *l = *r = s[0]; return; }
        *l = s[0]; *r = s[1];
        if (channels_ >= 6) { *l = (*l + 0.7f * s[2] + 0.7f * s[4]) * 0.42f; *r = (*r + 0.7f * s[2] + 0.7f * s[5]) * 0.42f; }  // 5.1: o centro (as vozes) e os de trás
    }
    void run(std::vector<int16_t>* out) {
        const size_t have = in_.size() / 2;
        size_t base = static_cast<size_t>(pos_);
        while (base + kTaps <= have) {
            const double f = (pos_ - static_cast<double>(base)) * kPhases;
            const int p = std::min(kPhases - 1, static_cast<int>(f));
            const float t = static_cast<float>(f - p);
            const float* a = &table_[static_cast<size_t>(p * kTaps)];
            const float* s = &in_[base * 2];
            float l = 0, r = 0;
            for (int i = 0; i < kTaps; ++i) {
                const float k = a[i] + (a[i + kTaps] - a[i]) * t;
                l += k * s[i * 2];
                r += k * s[i * 2 + 1];
            }
            out->push_back(clip(l));
            out->push_back(clip(r));
            pos_ += step_;
            base = static_cast<size_t>(pos_);
        }
        const size_t gone = std::min(base, have);
        in_.erase(in_.begin(), in_.begin() + static_cast<std::ptrdiff_t>(gone * 2));
        pos_ -= static_cast<double>(gone);
    }
    int rate_, channels_;
    double step_, pos_ = 0;
    std::vector<float> table_, in_;
};

/** Um som como está guardado: um bocado de um ficheiro aberto. Fecha-o. */
struct Raw {
    int fd = -1;
    int64_t off = 0, len = 0;
    Raw() = default;
    Raw(int f, int64_t o, int64_t n) : fd(f), off(o), len(n) {}
    Raw(Raw&& o) noexcept : fd(o.fd), off(o.off), len(o.len) { o.fd = -1; }
    Raw& operator=(Raw&& o) noexcept { std::swap(fd, o.fd); off = o.off; len = o.len; return *this; }
    ~Raw() { if (fd >= 0) ::close(fd); }
    bool read(int64_t at, void* to, size_t n) const {
        if (at < 0 || at + static_cast<int64_t>(n) > len) return false;
        for (size_t got = 0; got < n;) {
            const ssize_t r = ::pread(fd, static_cast<char*>(to) + got, n - got, static_cast<off_t>(off + at + static_cast<int64_t>(got)));
            if (r <= 0) return false;
            got += static_cast<size_t>(r);
        }
        return true;
    }
};
/** Recebe amostras de 16 bits (quantas por canal, canais, velocidade). false = parar. */
using Take = std::function<bool(const int16_t*, size_t, int, int)>;
/** Os formatos que só o telemóvel sabe abrir (MP3, AAC, OGG, FLAC, o som de um vídeo). */
inline std::function<bool(const Raw&, const Take&)>& others() { static std::function<bool(const Raw&, const Take&)> f; return f; }

inline uint32_t le(const uint8_t* p, int n) { uint32_t v = 0; for (int i = n; i-- > 0;) v = v << 8 | p[i]; return v; }
/** WAV sem compressão: 8, 16, 24 ou 32 bits, ou vírgula flutuante. */
inline bool openWav(const Raw& raw, const Take& take) {
    uint8_t h[40];
    if (!raw.read(0, h, 12) || std::memcmp(h, "RIFF", 4) != 0 || std::memcmp(h + 8, "WAVE", 4) != 0) return false;
    int kind = 0, channels = 0, rate = 0, bits = 0;
    for (int64_t at = 12; raw.read(at, h, 8);) {
        const int64_t size = le(h + 4, 4), body = at + 8;
        if (std::memcmp(h, "fmt ", 4) == 0 && size >= 16) {
            const size_t n = static_cast<size_t>(std::min<int64_t>(size, 40));
            if (!raw.read(body, h, n)) return false;
            kind = static_cast<int>(le(h, 2)); channels = static_cast<int>(le(h + 2, 2)); rate = static_cast<int>(le(h + 4, 4)); bits = static_cast<int>(le(h + 14, 2));
            if (kind == 0xFFFE && n >= 26) kind = static_cast<int>(le(h + 24, 2));
        } else if (std::memcmp(h, "data", 4) == 0) {
            const size_t each = static_cast<size_t>(bits / 8);
            if (channels < 1 || channels > 8 || rate < 4000 || rate > 384000 || !((kind == 1 && each >= 1 && each <= 4) || (kind == 3 && each == 4))) return false;
            const size_t whole = each * static_cast<size_t>(channels);
            int64_t left = std::min(size, raw.len - body) / static_cast<int64_t>(whole);
            std::vector<uint8_t> in;
            std::vector<int16_t> out;
            for (int64_t p = body; left > 0;) {
                const size_t n = static_cast<size_t>(std::min<int64_t>(left, 8192)), all = n * static_cast<size_t>(channels);
                in.resize(n * whole);
                out.resize(all);
                if (!raw.read(p, in.data(), in.size())) return false;
                for (size_t i = 0; i < all; ++i) {
                    const uint8_t* q = &in[i * each];
                    if (kind == 3) {
                        float f;
                        std::memcpy(&f, q, 4);
                        out[i] = static_cast<int16_t>(std::lround(std::max(-1.f, std::min(1.f, std::isfinite(f) ? f : 0.f)) * 32767.f));
                    } else out[i] = each == 1 ? static_cast<int16_t>((q[0] - 128) * 256) : static_cast<int16_t>(le(q + each - 2, 2));
                }
                if (!take(out.data(), n, channels, rate)) return true;
                p += static_cast<int64_t>(in.size());
                left -= static_cast<int64_t>(n);
            }
            return true;
        }
        at = body + size + (size & 1);
    }
    return false;
}
/** Abre [raw] para [pcm], até ao fim ou até [quit]. */
inline void openInto(const Raw& raw, const std::string& folder, Pcm* pcm, const std::atomic<bool>& quit) {
    if (raw.fd < 0 || !pcm->begin(folder)) { pcm->end(false); return; }
    std::unique_ptr<Resampler> by;
    int rate = 0, channels = 0;
    std::vector<int16_t> out;
    const Take take = [&](const int16_t* s, size_t n, int ch, int hz) {
        if (!by || rate != hz || channels != ch) { by = std::make_unique<Resampler>(hz, ch); rate = hz; channels = ch; }
        by->put(s, n, &out);
        return !quit && pcm->add(out.data(), static_cast<int64_t>(out.size() / 2));
    };
    const bool ok = openWav(raw, take) || (pcm->ready() == 0 && !by && others() && others()(raw, take));
    if (by && !quit) { by->finish(&out); pcm->add(out.data(), static_cast<int64_t>(out.size() / 2)); }
    pcm->end((ok || pcm->ready() > 0) && by);  // de um ficheiro cortado a meio fica o que há
}

/** Os sons abertos do projeto. Abrem-se noutro fio, um de cada vez. */
class Bank {
public:
    std::string folder = "/tmp";  // onde ficam os temporários
    ~Bank() { clear(); }
    void clear() {
        { std::lock_guard<std::mutex> g(m_); quit_ = true; line_.clear(); }
        if (worker_.joinable()) worker_.join();
        quit_ = false;
        open_.clear();
    }
    /** O som [blob]; na primeira vez manda-o abrir. */
    std::shared_ptr<const Pcm> get(int64_t blob, const std::function<Raw()>& raw) {
        auto& p = open_[blob];
        if (p) return p;
        p = std::make_shared<Pcm>();
        std::lock_guard<std::mutex> g(m_);
        line_.push_back({p, raw()});
        if (!running_) {
            if (worker_.joinable()) worker_.join();
            running_ = true;
            worker_ = std::thread([this] { work(); });
        }
        return p;
    }
    std::shared_ptr<const Pcm> peek(int64_t blob) const { const auto it = open_.find(blob); return it == open_.end() ? nullptr : it->second; }
    /** Um que já se abriu ao importar. */
    void put(int64_t blob, std::shared_ptr<Pcm> p) { open_[blob] = std::move(p); }
    bool working() const { std::lock_guard<std::mutex> g(m_); return running_; }

private:
    void work() {
        for (;;) {
            std::pair<std::shared_ptr<Pcm>, Raw> next;
            {
                std::lock_guard<std::mutex> g(m_);
                if (quit_ || line_.empty()) { running_ = false; return; }
                next = std::move(line_.front());
                line_.pop_front();
            }
            openInto(next.second, folder, next.first.get(), quit_);
        }
    }
    std::map<int64_t, std::shared_ptr<Pcm>> open_;  // só do fio principal
    mutable std::mutex m_;
    std::deque<std::pair<std::shared_ptr<Pcm>, Raw>> line_;
    std::thread worker_;
    std::atomic<bool> quit_{false};
    bool running_ = false;
};

// ---------- a mistura ----------

/** Tudo o que se ouve, tal como estava num instante. Não muda depois de feito, por isso outro fio pode lê-lo à vontade. */
class Mix {
public:
    static constexpr int64_t kSoft = kRate / 400;  // 2,5 ms: um corte a meio de um som não dá um estalo
    struct Piece {
        std::shared_ptr<const Pcm> pcm, spare;   // [spare]: o que se ouve enquanto [pcm] não está pronto (uma voz a ser tratada)
        int64_t start, from, length, in, out;
        float gain;
        int32_t speed = 1000;
        Clip::Swell swell{};
    };
    Mix() = default;
    /** [treated]: o som de um pedaço já tratado; nulo = não há tratamentos. */
    Mix(const Tracks& tracks, const std::function<std::shared_ptr<const Pcm>(int64_t)>& open, const std::function<std::pair<std::shared_ptr<const Pcm>, std::shared_ptr<const Pcm>>(const Clip&)>& treated = nullptr) {
        for (const Track& t : tracks) {
            if (t.muted) continue;
            for (size_t k = 0; k < t.clips.size(); ++k) {
                const Clip& c = t.clips[k];
                std::shared_ptr<const Pcm> pcm, spare;
                if (treated && c.treat.any()) std::tie(pcm, spare) = treated(c); else pcm = open(c.blob);
                const float gain = static_cast<float>(c.volume) * static_cast<float>(t.volume) / 10000.f;
                if (!pcm || gain <= 0.f) continue;
                const auto goesOn = [](const Clip& a, const Clip& b) { return a.blob == b.blob && a.treat == b.treat && a.start + a.length == b.start && std::llabs(a.from + a.length * a.speed / 1000 - b.from) < 2 && a.volume == b.volume; };
                const bool from = k && goesOn(t.clips[k - 1], c), to = k + 1 < t.clips.size() && goesOn(c, t.clips[k + 1]);  // partido mas seguido: ouve-se inteiro
                const int64_t soft = std::min(kSoft, c.length / 2);
                pieces_.push_back(Piece{pcm, spare, c.start, c.from, c.length, std::max(c.fadeIn, from || c.from == 0 ? int64_t{0} : soft), std::max(c.fadeOut, to ? int64_t{0} : soft), gain, c.speed, c.swell});
            }
        }
    }
    bool empty() const { return pieces_.empty(); }
    /** Ainda há sons a abrir? */
    bool waiting() const { return std::any_of(pieces_.begin(), pieces_.end(), [](const Piece& p) { return p.pcm->state() == Pcm::Opening; }); }
    /** Soma em [out] (dois canais, de -1 a 1) as [n] amostras a partir de [at]. */
    void add(int64_t at, int n, float* out) const {
        for (const Piece& p : pieces_) {
            const Pcm& pcm = heard(p);
            if (p.speed != 1000) { stretched(p, pcm, at, n, out); continue; }
            const int64_t a = std::max(at, p.start), b = std::min({at + n, p.start + p.length, p.start - p.from + pcm.ready()});
            for (int64_t i = a; i < b;) {
                const int64_t src = i - p.start + p.from, run = std::min(b - i, Pcm::kChunk - src % Pcm::kChunk);
                const int16_t* s = pcm.at(src);
                const bool swells = p.swell.any();
                float* d = out + (i - at) * 2;
                for (int64_t k = 0; k < run; ++k) {
                    const int64_t in = i + k - p.start, left = p.length - in;
                    float g = p.gain / 32768.f;
                    if (in < p.in) g *= static_cast<float>(in) / static_cast<float>(p.in);
                    if (left < p.out) g *= static_cast<float>(left) / static_cast<float>(p.out);
                    if (swells) g *= p.swell.at(i + k);
                    d[k * 2] += g * s[k * 2];
                    d[k * 2 + 1] += g * s[k * 2 + 1];
                }
                i += run;
            }
        }
    }
    /** O mesmo, mas acabado (para o vídeo): 16 bits, sem passar do máximo. */
    void take(int64_t at, int n, int16_t* out) const {
        std::vector<float> f(static_cast<size_t>(n) * 2, 0.f);
        add(at, n, f.data());
        for (size_t i = 0; i < f.size(); ++i) out[i] = static_cast<int16_t>(std::lround(std::max(-1.f, std::min(1.f, f[i])) * 32767.f));
    }

private:
    static const Pcm& heard(const Piece& p) { return p.spare && p.pcm->state() != Pcm::Open ? *p.spare : *p.pcm; }
    /** Mais depressa ou mais devagar: entre duas amostras vai-se a direito; a saltar muitas, conta a média delas, para não assobiar. */
    static void stretched(const Piece& p, const Pcm& pcm, int64_t at, int n, float* out) {
        const int64_t a = std::max(at, p.start), b = std::min(at + n, p.start + p.length), ready = pcm.ready();
        const int many = std::max(1, p.speed / 1000);
        for (int64_t i = a; i < b; ++i) {
            const int64_t in = i - p.start, left = p.length - in, mille = in * p.speed, src = p.from + mille / 1000;
            if (src < 0) continue;
            if (src >= ready) break;
            float l = 0.f, r = 0.f;
            if (many == 1) {
                const float u = static_cast<float>(mille % 1000) / 1000.f;
                const int16_t *s = pcm.at(src), *q = src + 1 < ready ? pcm.at(src + 1) : s;
                l = static_cast<float>(s[0]) * (1.f - u) + static_cast<float>(q[0]) * u;
                r = static_cast<float>(s[1]) * (1.f - u) + static_cast<float>(q[1]) * u;
            } else {
                int got = 0;
                for (; got < many && src + got < ready; ++got) { const int16_t* s = pcm.at(src + got); l += s[0]; r += s[1]; }
                l /= static_cast<float>(got); r /= static_cast<float>(got);
            }
            float g = p.gain / 32768.f;
            if (in < p.in) g *= static_cast<float>(in) / static_cast<float>(p.in);
            if (left < p.out) g *= static_cast<float>(left) / static_cast<float>(p.out);
            if (p.swell.any()) g *= p.swell.at(i);
            out[(i - at) * 2] += g * l;
            out[(i - at) * 2 + 1] += g * r;
        }
    }
    std::vector<Piece> pieces_;
};

/** Por onde sai o som. */
struct Speaker {
    virtual ~Speaker() = default;
    /** Começa a pedir amostras a [fill] noutro fio. Pode demorar. */
    virtual bool start(std::function<void(float*, int)> fill) = 0;
    virtual void stop() = 0;
    /** Quantas das amostras pedidas desde [start] já se ouviram; -1 se não se sabe. */
    virtual int64_t heard() = 0;
    /** Deixou de funcionar a meio (mudou-se de altifalante). */
    virtual bool lost() { return false; }
};

/** Toca a mistura em roda, com a duração da animação, e diz em que ponto se está. O altifalante liga-se e desliga-se noutro fio. */
class Player {
public:
    explicit Player(std::unique_ptr<Speaker> s) : speaker_(std::move(s)), worker_([this] { work(); }) {}
    ~Player() {
        { std::lock_guard<std::mutex> g(m_); quit_ = true; }
        wake_.notify_all();
        worker_.join();
    }
    /** Toca a partir de [at]; [round]: ao fim de quantas amostras volta ao princípio (0: toca só [most] e cala-se). */
    void play(std::shared_ptr<const Mix> mix, int64_t at, int64_t round, int64_t most = 0) {
        std::lock_guard<std::mutex> g(m_);
        hand(std::move(mix));
        order_ = Order{at, round, most, ++serial_};
        want_ = true;
        wake_.notify_all();
    }
    /** Ouve-se por onde a agulha passa, à velocidade a que ela vai, para a frente ou para trás: parte de [at] e vai atrás do que se disser em [aim]. */
    void chase(std::shared_ptr<const Mix> mix, int64_t at) {
        std::lock_guard<std::mutex> g(m_);
        hand(std::move(mix));
        aim_ = at;
        order_ = Order{at, 0, 0, ++serial_, true};
        want_ = true;
        wake_.notify_all();
    }
    void aim(int64_t at) { aim_ = at; }
    void stop() {
        std::lock_guard<std::mutex> g(m_);
        want_ = false;
        ++serial_;
        wake_.notify_all();
    }
    /** Muda o que se ouve sem parar. */
    void change(std::shared_ptr<const Mix> mix) { std::lock_guard<std::mutex> g(m_); hand(std::move(mix)); }
    /** Quantas amostras já se ouviram desde o último [play]: 0 enquanto não começa, -1 se não há som neste aparelho. */
    int64_t heard() const {
        std::lock_guard<std::mutex> g(m_);
        if (failed_) return -1;
        return running_ == serial_ ? std::max<int64_t>(0, speaker_->heard()) : 0;
    }
    bool lost() const { std::lock_guard<std::mutex> g(m_); return want_ && !failed_ && running_ == serial_ && speaker_->lost(); }

private:
    struct Order { int64_t at = 0, round = 0, most = 0; uint64_t serial = 0; bool chase = false; };
    struct Pace { double at = 0, rate = 0; bool on = false; };  // onde vai e a que velocidade, atrás da agulha
    /** Chega à agulha em menos de um décimo de segundo, sem saltos: a velocidade muda aos poucos, como uma fita puxada à mão. */
    void chased(const Mix& m, Pace& c, float* out, int n) const {
        constexpr int kBit = 256, kFast = 4;
        float some[(kBit * kFast + 4) * 2];
        for (int i = 0; i < n; i += kBit) {
            const int k = std::min(kBit, n - i);
            const double goal = static_cast<double>(aim_.load());
            if (std::fabs(goal - c.at) > kRate) c.at = goal;  // foi parar longe
            const double want = std::max<double>(-kFast, std::min<double>(kFast, (goal - c.at) / (kRate * 0.08))), was = c.rate, step = (want - was) / k;
            const double end = c.at + (was + want) * 0.5 * k;
            const int64_t lo = static_cast<int64_t>(std::floor(std::min({c.at, end, c.at + was, end - want}))) - 1;
            const int many = static_cast<int>(std::min<int64_t>(kBit * kFast + 4, static_cast<int64_t>(std::ceil(std::max({c.at, end, c.at + was, end - want}))) + 2 - lo));
            std::fill(some, some + many * 2, 0.f);
            m.add(lo, many, some);
            for (int j = 0; j < k; ++j) {
                c.rate += step;
                c.at += c.rate;
                const double x = std::max(0., std::min(static_cast<double>(many - 2), c.at - static_cast<double>(lo)));
                const int q = static_cast<int>(x);
                const float u = static_cast<float>(x - q), g = std::min(1.f, static_cast<float>(std::fabs(c.rate)) * 4.f);  // quase parada, cala-se
                for (int s = 0; s < 2; ++s) out[(i + j) * 2 + s] = (some[q * 2 + s] * (1.f - u) + some[q * 2 + 2 + s] * u) * g;
            }
        }
    }
    /** O fio do som nunca espera por ninguém: diz qual está a usar, e só se deita fora o que não é esse nem o próximo. */
    void hand(std::shared_ptr<const Mix> mix) {
        next_.store(mix.get());
        held_.push_back(std::move(mix));
        const Mix* const using_ = busy_.load();
        held_.erase(std::remove_if(held_.begin(), held_.end() - 1, [&](const auto& p) { return p.get() != using_; }), held_.end() - 1);
    }
    void fill(const Order& o, int64_t* done, Pace* pace, float* out, int n) {
        std::fill(out, out + static_cast<size_t>(n) * 2, 0.f);
        const Mix* m = next_.load();
        for (;;) { busy_.store(m); const Mix* const again = next_.load(); if (again == m) break; m = again; }
        if (o.chase) {
            if (!std::exchange(pace->on, true)) pace->at = static_cast<double>(o.at);
            if (m) chased(*m, *pace, out, n);
        } else for (int i = 0; i < n && m;) {
            int64_t at = o.at + *done, k = n - i;
            if (o.round > 0) { at %= o.round; k = std::min(k, o.round - at); }
            else if (*done >= o.most) break;
            else k = std::min(k, o.most - *done);
            m->add(at, static_cast<int>(k), out + i * 2);
            if (o.round == 0)  // um bocadinho solto acaba a desvanecer
                for (int64_t j = 0; j < k; ++j) {
                    const float g = std::min(1.f, static_cast<float>(o.most - *done - j) / static_cast<float>(Mix::kSoft * 2));
                    out[(i + j) * 2] *= g;
                    out[(i + j) * 2 + 1] *= g;
                }
            i += static_cast<int>(k);
            *done += k;
        }
        busy_.store(nullptr);
        for (int i = 0; i < n * 2; ++i) out[i] = std::max(-1.f, std::min(1.f, out[i]));
    }
    void work() {
        std::unique_lock<std::mutex> g(m_);
        uint64_t seen = 0;
        for (;;) {
            wake_.wait(g, [&] { return quit_ || seen != serial_; });
            if (quit_) { g.unlock(); speaker_->stop(); return; }
            seen = serial_;
            const bool on = want_;
            const Order o = order_;
            g.unlock();
            speaker_->stop();
            const bool ok = !on || speaker_->start([this, o, done = int64_t{0}, pace = Pace{}](float* out, int n) mutable { fill(o, &done, &pace, out, n); });
            g.lock();
            if (on) { failed_ = !ok; running_ = seen; }
        }
    }
    std::unique_ptr<Speaker> speaker_;
    mutable std::mutex m_;
    std::condition_variable wake_;
    std::vector<std::shared_ptr<const Mix>> held_;
    std::atomic<const Mix*> next_{nullptr}, busy_{nullptr};
    std::atomic<int64_t> aim_{0};
    Order order_;
    uint64_t serial_ = 0, running_ = 0;
    bool want_ = false, quit_ = false, failed_ = false;
    std::thread worker_;
};

}  // namespace studio::sound
