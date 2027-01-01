// Só no computador, para ver a montra do Pro nas imagens dos testes: um clip::Source que lê os vídeos com o ffmpeg em vez do descodificador do
// telemóvel. Os testes não precisam dele (sem gravações a montra mostra o nome de cada ferramenta); liga-se com MONTRA=<pasta das gravações>.
#pragma once
#include <cstdio>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "studio_clip.hpp"
#include "studio_montra.hpp"

namespace ffclip {

class Source : public studio::clip::Source {
public:
    static std::shared_ptr<studio::clip::Source> open(const std::string& path) {
        auto s = std::make_shared<Source>();
        s->path_ = path;
        FILE* p = popen(("ffprobe -v error -select_streams v:0 -show_entries stream=width,height -show_entries packet=pts_time -of csv=p=0 '" + path + "' 2>/dev/null").c_str(), "r");
        if (!p) return nullptr;
        char line[256];
        while (std::fgets(line, sizeof line, p)) {
            if (std::strchr(line, ',')) { std::sscanf(line, "%d,%d", &s->w_, &s->h_); continue; }  // a linha do tamanho vem no fim
            double pts = 0;
            if (std::sscanf(line, "%lf", &pts) == 1) s->times_.push_back(static_cast<int64_t>(pts * 1e6 + 0.5));
        }
        pclose(p);
        std::sort(s->times_.begin(), s->times_.end());
        if (s->w_ < 2 || s->h_ < 2 || s->times_.empty()) return nullptr;
        return s;
    }
    ~Source() override { if (pipe_) pclose(pipe_); }
    const std::vector<int64_t>& frames() const override { return times_; }
    std::pair<int, int> size() const override { return {w_, h_}; }
    size_t sync(size_t) const override { return 0; }
    bool shot(size_t i, studio::clip::Shot* out) override {
        if (!pipe_ || static_cast<int64_t>(i) <= last_) {
            if (pipe_) pclose(pipe_);
            pipe_ = popen(("ffmpeg -loglevel error -i '" + path_ + "' -f rawvideo -pix_fmt yuv420p -").c_str(), "r");
            last_ = -1;
            if (!pipe_) return false;
        }
        const size_t ys = static_cast<size_t>(w_) * h_, cs = static_cast<size_t>((w_ + 1) / 2) * ((h_ + 1) / 2);
        std::vector<uint8_t> y(ys), u(cs), v(cs);
        while (last_ < static_cast<int64_t>(i)) {
            if (std::fread(y.data(), 1, ys, pipe_) != ys || std::fread(u.data(), 1, cs, pipe_) != cs || std::fread(v.data(), 1, cs, pipe_) != cs) return false;
            ++last_;
        }
        out->index = i; out->w = w_; out->h = h_; out->turn = 0; out->bt = 709; out->full = false;
        out->y = std::move(y);
        out->c.resize(cs * 2);
        for (size_t k = 0; k < cs; ++k) { out->c[2 * k] = u[k]; out->c[2 * k + 1] = v[k]; }
        return true;
    }

private:
    std::string path_;
    int w_ = 0, h_ = 0;
    std::vector<int64_t> times_;
    FILE* pipe_ = nullptr;
    int64_t last_ = -1;
};

/** Com MONTRA=<pasta> no ambiente, a montra passa a ter as gravações. */
inline void fromEnvironment() {
    const char* d = std::getenv("MONTRA");
    if (!d || !*d) return;
    studio::montra::folder() = d;
    studio::clip::opener() = &Source::open;
}

}  // namespace ffclip
