// Abrir uma imagem guardada, seja qual for o formato, já direita: um telemóvel fotografa sempre deitado e escreve no ficheiro para que
// lado se deve rodar (EXIF). O PNG abre-se aqui; os outros formatos abre-os o sistema (studio_gallery.hpp).
#pragma once
#include <cstdint>
#include <cstring>
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

#include "studio_png.hpp"

namespace studio::photo {

/** Quem abre os outros formatos (JPEG, WebP, HEIC). Põe-se ao arrancar; pode ser chamado de vários fios. */
using Other = bool (*)(const uint8_t* data, size_t n, png::Image* img);
inline Other& others() { static Other f = nullptr; return f; }

/** Como a máquina estava quando fotografou um JPEG: 1 a 8, como no EXIF; 1 = direita, ou não se sabe. */
inline int turned(const uint8_t* d, size_t n) {
    if (n < 4 || d[0] != 0xFF || d[1] != 0xD8) return 1;
    for (size_t at = 2; at + 4 <= n && d[at] == 0xFF;) {
        const size_t len = static_cast<size_t>(d[at + 2]) << 8 | d[at + 3];
        if (d[at + 1] == 0xDA || len < 2 || at + 2 + len > n) return 1;
        const uint8_t* e = d + at + 4;
        const size_t m = len - 2;
        if (d[at + 1] == 0xE1 && m >= 14 && !std::memcmp(e, "Exif\0", 6)) {
            const uint8_t* t = e + 6;
            const size_t size = m - 6;
            const bool little = t[0] == 'I';
            const auto u16 = [&](size_t p) -> uint32_t { return p + 2 > size ? 0u : little ? t[p] | t[p + 1] << 8 : t[p] << 8 | t[p + 1]; };
            const auto u32 = [&](size_t p) -> uint32_t { return little ? u16(p) | u16(p + 2) << 16 : u16(p) << 16 | u16(p + 2); };
            const size_t dir = u32(4);
            const uint32_t count = dir < size ? u16(dir) : 0;
            for (uint32_t i = 0; i < count && dir + 14 + 12 * i <= size; ++i)
                if (u16(dir + 2 + 12 * i) == 0x0112) { const int o = static_cast<int>(u16(dir + 10 + 12 * i)); return o >= 1 && o <= 8 ? o : 1; }
        }
        at += 2 + len;
    }
    return 1;
}

/** Põe direita uma imagem com a marca [o] do EXIF. */
inline void straighten(png::Image* img, int o) {
    if (o <= 1 || o > 8) return;
    const int w = img->w, h = img->h, W = o >= 5 ? h : w, H = o >= 5 ? w : h;
    std::vector<uint8_t> out(img->rgba.size());
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            int sx = x, sy = y;
            switch (o) {
                case 2: sx = w - 1 - x; break;
                case 3: sx = w - 1 - x; sy = h - 1 - y; break;
                case 4: sy = h - 1 - y; break;
                case 5: sx = y; sy = x; break;
                case 6: sx = y; sy = h - 1 - x; break;
                case 7: sx = w - 1 - y; sy = h - 1 - x; break;
                case 8: sx = w - 1 - y; sy = x; break;
                default: break;
            }
            std::memcpy(&out[(static_cast<size_t>(y) * W + x) * 4], &img->rgba[(static_cast<size_t>(sy) * w + sx) * 4], 4);
        }
    img->rgba.swap(out);
    img->w = W; img->h = H;
}

/** Abre um ficheiro de imagem. Guarda-se sempre o original, sem o voltar a comprimir. */
inline bool open(const uint8_t* data, size_t n, png::Image* img) {
    if (png::decode(data, n, img)) return true;
    if (!others() || !others()(data, n, img) || img->w < 1 || img->h < 1 || img->rgba.size() != static_cast<size_t>(img->w) * img->h * 4) return false;
    straighten(img, turned(data, n));
    return true;
}

/** Um JPEG não tem transparência. */
inline bool opaque(const std::vector<uint8_t>& file) { return file.size() > 2 && file[0] == 0xFF && file[1] == 0xD8; }

/** A mesma imagem com o lado maior perto de [side] (nunca maior do que era). */
inline png::Image reduced(const png::Image& in, int side) {
    const int k = std::max(1, std::min(std::max(in.w, in.h) / std::max(1, side), std::min(in.w, in.h)));
    if (k == 1) return in;
    png::Image out;
    out.w = in.w / k; out.h = in.h / k;
    out.rgba.resize(static_cast<size_t>(out.w) * out.h * 4);
    for (int y = 0; y < out.h; ++y)
        for (int x = 0; x < out.w; ++x) {
            int64_t c[3] = {0, 0, 0}, a = 0;
            for (int j = 0; j < k; ++j) for (int i = 0; i < k; ++i) {
                const uint8_t* q = &in.rgba[(static_cast<size_t>(y * k + j) * in.w + x * k + i) * 4];
                for (int n = 0; n < 3; ++n) c[n] += q[n] * q[3];
                a += q[3];
            }
            uint8_t* o = &out.rgba[(static_cast<size_t>(y) * out.w + x) * 4];
            for (int n = 0; n < 3; ++n) o[n] = a ? static_cast<uint8_t>(c[n] / a) : 0;
            o[3] = static_cast<uint8_t>(a / (k * k));
        }
    return out;
}

/**
 * Abre as imagens de um projeto noutro fio: uma fotografia leva tempo a abrir, e o ecrã não pode esperar por ela. Pede-se com [ask], e
 * quando está pronta leva-se com [take]. Guarda no máximo [kReady] à espera de quem as leve; uma que se perca volta a pedir-se.
 */
class Opener {
public:
    static constexpr size_t kReady = 4;
    using Key = std::pair<uint64_t, int64_t>;  // o projeto e a imagem nele
    ~Opener() {
        { std::lock_guard<std::mutex> g(m_); quit_ = true; }
        wake_.notify_all();
        if (worker_.joinable()) worker_.join();
    }
    /** Está pedida, ou pronta? */
    bool has(Key k) {
        std::lock_guard<std::mutex> g(m_);
        return find(k) != ready_.end() || files_.count(k) || busy_ == k;
    }
    void ask(Key k, const std::vector<uint8_t>& file) {
        std::lock_guard<std::mutex> g(m_);
        if (find(k) != ready_.end() || files_.count(k) || busy_ == k) return;
        files_[k] = file;
        line_.push_back(k);
        if (!worker_.joinable()) worker_ = std::thread([this] { work(); });
        wake_.notify_all();
    }
    /** Alguém já a abriu (ao importar). */
    void put(Key k, png::Image&& img) {
        std::lock_guard<std::mutex> g(m_);
        if (find(k) == ready_.end()) keep(k, std::move(img));
    }
    /** Leva-a, se está pronta. Uma que não se consegue abrir vem com 1 x 1, transparente. */
    bool take(Key k, png::Image* img) {
        std::lock_guard<std::mutex> g(m_);
        const auto it = find(k);
        if (it == ready_.end()) return false;
        *img = std::move(it->second);
        ready_.erase(it);
        return true;
    }
    /** Espera por ela, mas pouco. */
    bool wait(Key k, int ms) {
        std::unique_lock<std::mutex> g(m_);
        return done_.wait_for(g, std::chrono::milliseconds(ms), [&] { return find(k) != ready_.end(); });
    }
    bool working() const { std::lock_guard<std::mutex> g(m_); return !files_.empty() || busy_.second >= 0; }
    /** Quantas já ficaram prontas: se mudou, há alguma nova. */
    uint64_t arrivals() const { std::lock_guard<std::mutex> g(m_); return arrivals_; }

private:
    using Ready = std::deque<std::pair<Key, png::Image>>;
    Ready::iterator find(Key k) { return std::find_if(ready_.begin(), ready_.end(), [&](const auto& r) { return r.first == k; }); }
    void keep(Key k, png::Image&& img) {
        ready_.emplace_back(k, std::move(img));
        while (ready_.size() > kReady) ready_.pop_front();
        ++arrivals_;
        done_.notify_all();
    }
    void work() {
        std::unique_lock<std::mutex> g(m_);
        for (;;) {
            wake_.wait(g, [&] { return quit_ || !line_.empty(); });
            if (quit_) return;
            busy_ = line_.back();  // a última pedida é a que se está a ver
            line_.pop_back();
            const std::vector<uint8_t> file = std::move(files_[busy_]);
            files_.erase(busy_);
            g.unlock();
            png::Image img;
            if (!open(file.data(), file.size(), &img)) { img.w = img.h = 1; img.rgba.assign(4, 0); }
            g.lock();
            keep(busy_, std::move(img));
            busy_ = {0, -1};
        }
    }

    mutable std::mutex m_;
    std::condition_variable wake_, done_;
    std::map<Key, std::vector<uint8_t>> files_;
    std::vector<Key> line_;
    Ready ready_;
    Key busy_{0, -1};
    uint64_t arrivals_ = 0;
    bool quit_ = false;
    std::thread worker_;
};
inline Opener& opener() { static Opener o; return o; }

}  // namespace studio::photo
