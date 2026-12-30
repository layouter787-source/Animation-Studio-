// Exportar em imagens: um GIF, ou um ZIP com um PNG por frame. Os dois com ou sem fundo. São destinos do Exporter, como o vídeo.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "studio_deflate.hpp"
#include "studio_export.hpp"
#include "studio_gif.hpp"
#include "studio_jpeg.hpp"
#include "studio_pfile.hpp"
#include "studio_zip.hpp"

namespace studio::stills {

/** Um PNG de [w] x [h] a partir de RGBA (cores por multiplicar); sem [clear] vai só a cor. */
class Png {
public:
    const std::vector<uint8_t>& encode(const uint8_t* px, int w, int h, bool clear) {
        const size_t each = clear ? 4 : 3, row = static_cast<size_t>(w) * each;
        raw_.resize((row + 1) * static_cast<size_t>(h));
        now_.assign(row, 0); up_.assign(row, 0);
        for (int k = 0; k < 3; ++k) try_[k].resize(row);
        for (int y = 0; y < h; ++y) {
            const uint8_t* p = px + static_cast<size_t>(y) * static_cast<size_t>(w) * 4;
            if (clear) std::copy(p, p + row, now_.begin());
            else for (size_t x = 0; x < static_cast<size_t>(w); ++x) for (size_t k = 0; k < 3; ++k) now_[x * 3 + k] = p[x * 4 + k];
            // cada linha guarda-se como está, ou pela diferença para a esquerda ou para cima: a que der números mais pequenos
            uint64_t sum[3] = {};
            for (size_t x = 0; x < row; ++x) {
                const uint8_t v[3] = {now_[x], static_cast<uint8_t>(now_[x] - (x >= each ? now_[x - each] : 0)), static_cast<uint8_t>(now_[x] - up_[x])};
                for (int k = 0; k < 3; ++k) { try_[k][x] = v[k]; sum[k] += static_cast<uint64_t>(std::abs(static_cast<int8_t>(v[k]))); }
            }
            const int best = sum[2] <= sum[1] && sum[2] <= sum[0] ? 2 : sum[1] <= sum[0] ? 1 : 0;
            uint8_t* to = &raw_[static_cast<size_t>(y) * (row + 1)];
            *to = static_cast<uint8_t>(best);
            std::copy(try_[best].begin(), try_[best].end(), to + 1);
            now_.swap(up_);
        }
        body_.assign({0x78, 0x01});
        packer_.pack(raw_.data(), raw_.size(), &body_);
        uint32_t a = 1, b = 0;
        for (size_t i = 0; i < raw_.size();) {
            for (const size_t end = std::min(raw_.size(), i + 5000); i < end; ++i) { a += raw_[i]; b += a; }
            a %= 65521; b %= 65521;
        }
        four(&body_, b << 16 | a);
        static constexpr uint8_t kSign[8] = {0x89, 'P', 'N', 'G', 13, 10, 26, 10};
        out_.assign(kSign, kSign + 8);
        std::vector<uint8_t> head;
        four(&head, static_cast<uint32_t>(w)); four(&head, static_cast<uint32_t>(h));
        head.insert(head.end(), {8, static_cast<uint8_t>(clear ? 6 : 2), 0, 0, 0});
        chunk("IHDR", head); chunk("IDAT", body_); chunk("IEND", {});
        return out_;
    }

private:
    static void four(std::vector<uint8_t>* v, uint32_t n) { for (int s = 24; s >= 0; s -= 8) v->push_back(static_cast<uint8_t>(n >> s)); }
    void chunk(const char* name, const std::vector<uint8_t>& d) {
        four(&out_, static_cast<uint32_t>(d.size()));
        const size_t at = out_.size();
        out_.insert(out_.end(), name, name + 4);
        out_.insert(out_.end(), d.begin(), d.end());
        four(&out_, pfile::crc32(0, &out_[at], out_.size() - at));
    }
    deflate::Packer packer_;
    std::vector<uint8_t> raw_, now_, up_, try_[3], body_, out_;
};

/** O que os dois têm em comum: um ficheiro em [path] que no fim se entrega com [done] e desaparece. */
class Still : public out::Sink {
public:
    Still(std::string path, bool clear, std::function<bool()> done) : path_(std::move(path)), clear_(clear), done_(std::move(done)) {}
    ~Still() override { std::remove(path_.c_str()); }
    bool clear() const override { return clear_; }

protected:
    std::string path_;
    bool clear_;
    std::function<bool()> done_;
};

class Gif : public Still {
public:
    using Still::Still;
    bool start(int w, int h, int fps) override { return to_.open(path_, w, h, fps, clear_); }
    bool frame(const std::vector<uint8_t>& rgba, int hold) override { return to_.frame(rgba, hold); }
    bool finish() override { return to_.finish() && done_(); }

private:
    gif::Writer to_;
};

/** Uma fotografia: um PNG ou um JPEG, com a imagem única que se exporta. */
class Photo : public Still {
public:
    Photo(std::string path, bool clear, bool jpeg, std::function<bool()> done) : Still(std::move(path), clear, std::move(done)), jpeg_(jpeg) {}
    bool start(int w, int h, int) override { w_ = w; h_ = h; return true; }
    bool frame(const std::vector<uint8_t>& rgba, int) override {
        if (done_once_) return true;
        done_once_ = true;
        std::FILE* f = std::fopen(path_.c_str(), "wb");
        if (!f) return false;
        const std::vector<uint8_t> v = jpeg_ ? jpeg::encode(rgba.data(), w_, h_, 95) : one_.encode(rgba.data(), w_, h_, clear_);
        const bool ok = std::fwrite(v.data(), 1, v.size(), f) == v.size();
        return std::fclose(f) == 0 && ok;
    }
    bool finish() override { return done_once_ && done_(); }

private:
    Png one_;
    int w_ = 0, h_ = 0;
    bool jpeg_ = false, done_once_ = false;
};

class Sequence : public Still {
public:
    using Still::Still;
    bool start(int w, int h, int) override { w_ = w; h_ = h; return to_.open(path_); }
    bool frame(const std::vector<uint8_t>& rgba, int hold) override {
        const std::vector<uint8_t>& png = one_.encode(rgba.data(), w_, h_, clear_);
        for (; hold > 0; --hold) {  // um desenho que dura vários frames são várias imagens: a sequência fica com o tempo certo
            char name[32];
            std::snprintf(name, sizeof name, "frame_%04d.png", ++count_);
            if (!to_.begin(name) || !to_.write(png.data(), png.size()) || !to_.end()) return false;
        }
        return true;
    }
    bool finish() override { return to_.finish() && done_(); }

private:
    zip::Writer to_;
    Png one_;
    int w_ = 0, h_ = 0, count_ = 0;
};

}  // namespace studio::stills
