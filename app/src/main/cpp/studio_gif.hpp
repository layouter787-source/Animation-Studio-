// Escrever um GIF em C++, sem bibliotecas. Cada imagem leva a sua paleta: até 255 cores são as próprias, sem perda nenhuma; com mais
// escolhem-se as que melhor as representam. Só se escreve o que mudou desde a imagem anterior, por isso os ficheiros ficam pequenos.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace studio::gif {

/** Até 255 cores para as contagens [bins] (15 bits por cor, com as somas certas): divide-se sempre o grupo que mais varia. */
struct Bin { uint32_t n = 0, r = 0, g = 0, b = 0; };
struct Rgb { uint8_t r = 0, g = 0, b = 0; };
inline std::vector<Rgb> choose(const std::vector<Bin>& bins, const std::vector<uint32_t>& used, size_t most) {
    struct Box { size_t a, b; double spread; int axis; };
    std::vector<uint32_t> order = used;
    const auto mean = [&](uint32_t i, int k) { const Bin& c = bins[i]; return static_cast<double>(k == 0 ? c.r : k == 1 ? c.g : c.b) / c.n; };
    const auto measure = [&](size_t a, size_t b) {
        double n = 0, s[3] = {}, q[3] = {};
        for (size_t i = a; i < b; ++i) { const double w = bins[order[i]].n; n += w; for (int k = 0; k < 3; ++k) { const double v = mean(order[i], k); s[k] += w * v; q[k] += w * v * v; } }
        Box x{a, b, 0, 0};
        for (int k = 0; k < 3; ++k) if (const double v = q[k] - s[k] * s[k] / n; v > x.spread) { x.spread = v; x.axis = k; }
        return x;
    };
    std::vector<Box> boxes;
    if (!order.empty()) boxes.push_back(measure(0, order.size()));
    while (boxes.size() < most) {
        size_t w = 0;
        for (size_t i = 1; i < boxes.size(); ++i) if (boxes[i].spread > boxes[w].spread) w = i;
        if (boxes.empty() || boxes[w].b - boxes[w].a < 2 || boxes[w].spread <= 0) break;
        const Box x = boxes[w];
        std::sort(order.begin() + static_cast<std::ptrdiff_t>(x.a), order.begin() + static_cast<std::ptrdiff_t>(x.b), [&](uint32_t p, uint32_t q) { return mean(p, x.axis) < mean(q, x.axis); });
        double n = 0, s = 0;
        for (size_t i = x.a; i < x.b; ++i) { n += bins[order[i]].n; s += bins[order[i]].n * mean(order[i], x.axis); }
        size_t cut = x.a + 1;  // pela média: separa melhor do que pelo meio quando há muito papel
        while (cut + 1 < x.b && mean(order[cut], x.axis) <= s / n) ++cut;
        boxes[w] = measure(x.a, cut);
        boxes.push_back(measure(cut, x.b));
    }
    std::vector<Rgb> out;
    for (const Box& x : boxes) {
        uint64_t n = 0, r = 0, g = 0, b = 0;
        for (size_t i = x.a; i < x.b; ++i) { const Bin& c = bins[order[i]]; n += c.n; r += c.r; g += c.g; b += c.b; }
        out.push_back({static_cast<uint8_t>((r + n / 2) / n), static_cast<uint8_t>((g + n / 2) / n), static_cast<uint8_t>((b + n / 2) / n)});
    }
    return out;
}

class Writer {
public:
    /** [clear]: as imagens têm transparência (fica ou não fica: o GIF não tem meios termos). */
    bool open(const std::string& path, int w, int h, int fps, bool clear) {
        f_.reset(std::fopen(path.c_str(), "wb"));
        w_ = w; h_ = h; fps_ = std::max(1, fps); clear_ = clear;
        at_ = 0; from_ = 0; any_ = false;
        const char* head = "GIF89a";
        out_.assign(head, head + 6);
        two(w); two(h);
        for (const int v : {0x70, 0, 0}) one(v);
        const char* loop = "\x21\xFF\x0BNETSCAPE2.0\x03\x01\x00\x00";  // repete para sempre
        out_.insert(out_.end(), loop, loop + 18);
        one(0);
        return flush();
    }
    /** Uma imagem RGBA (cores por multiplicar) que dura [hold] frames. */
    bool frame(const std::vector<uint8_t>& px, int hold) {
        at_ += hold;
        // O GIF conta em centésimos e quase ninguém mostra menos de dois: as que não cabem saltam-se, e o tempo bate certo na mesma.
        int64_t left = std::llround(static_cast<double>(at_) * 100.0 / fps_) - from_;
        if (left < 2) return true;
        from_ += left;
        while (left > 0) {
            const int64_t now = left > 65000 ? 60000 : left;
            if (!write(px, static_cast<int>(now))) return false;
            left -= now;
        }
        return true;
    }
    bool finish() {
        one(0x3B);
        const bool ok = any_ && flush();
        return std::fclose(f_.release()) == 0 && ok;
    }

private:
    struct Close { void operator()(FILE* f) const { if (f) std::fclose(f); } };
    void one(int v) { out_.push_back(static_cast<uint8_t>(v)); }
    void two(int v) { one(v & 255); one(v >> 8 & 255); }
    bool flush() { const bool ok = f_ && std::fwrite(out_.data(), 1, out_.size(), f_.get()) == out_.size(); out_.clear(); return ok; }

    bool write(const std::vector<uint8_t>& px, int time) {
        const auto at = [&](int x, int y) { return (static_cast<size_t>(y) * static_cast<size_t>(w_) + static_cast<size_t>(x)) * 4; };
        const auto word = [](const uint8_t* p) { return static_cast<uint32_t>(p[0]) | static_cast<uint32_t>(p[1]) << 8 | static_cast<uint32_t>(p[2]) << 16; };
        // o que é preciso escrever: com transparência, o que se vê (a anterior apaga-se); sem ela, o que mudou
        const bool fresh = clear_ || !any_;
        const auto shows = [&](size_t i) { return clear_ ? px[i + 3] >= 128 : fresh || word(&px[i]) != word(&last_[i]); };
        int x0 = w_, y0 = h_, x1 = 0, y1 = 0;
        for (int y = 0; y < h_; ++y) {
            int a = 0, b = w_;
            while (a < w_ && !shows(at(a, y))) ++a;
            if (a == w_) continue;
            while (b > a && !shows(at(b - 1, y))) --b;
            x0 = std::min(x0, a); x1 = std::max(x1, b); y0 = std::min(y0, y); y1 = y + 1;
        }
        if (x1 <= x0) { x0 = y0 = 0; x1 = y1 = 1; }
        const int w = x1 - x0, h = y1 - y0;
        index_.resize(static_cast<size_t>(w) * static_cast<size_t>(h));
        // primeiro tenta-se com as cores tal como são
        std::vector<Rgb> colours;
        std::unordered_map<uint32_t, uint8_t> own;
        bool exact = true, holes = false;
        uint32_t was = 0xFFFFFFFFu; uint8_t code = 0;
        constexpr uint8_t kHole = 255;
        for (int y = 0; exact && y < h; ++y) for (int x = 0; x < w; ++x) {
            const size_t i = at(x0 + x, y0 + y);
            uint8_t& to = index_[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)];
            if (!shows(i)) { to = kHole; holes = true; continue; }
            if (const uint32_t c = word(&px[i]); c != was) {
                const auto had = own.find(c);
                if (had == own.end() && own.size() >= 255) { exact = false; break; }
                if (had == own.end()) { own.emplace(c, static_cast<uint8_t>(colours.size())); colours.push_back({px[i], px[i + 1], px[i + 2]}); }
                code = own[c]; was = c;
            }
            to = code;
        }
        if (!exact) {
            holes = false;
            bins_.assign(32768, {});
            std::vector<uint32_t> used;
            const auto bin = [&](size_t i) { return static_cast<uint32_t>(px[i] >> 3) << 10 | static_cast<uint32_t>(px[i + 1] >> 3) << 5 | static_cast<uint32_t>(px[i + 2] >> 3); };
            for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
                const size_t i = at(x0 + x, y0 + y);
                if (!shows(i)) continue;
                Bin& c = bins_[bin(i)];
                if (!c.n++) used.push_back(bin(i));
                c.r += px[i]; c.g += px[i + 1]; c.b += px[i + 2];
            }
            colours = choose(bins_, used, 255);
            near_.assign(32768, 0);
            for (const uint32_t b : used) {
                const Bin& c = bins_[b];
                const int r = static_cast<int>(c.r / c.n), g = static_cast<int>(c.g / c.n), bl = static_cast<int>(c.b / c.n);
                int best = 1 << 30;
                for (size_t k = 0; k < colours.size(); ++k) {
                    const int dr = r - colours[k].r, dg = g - colours[k].g, db = bl - colours[k].b, d = 3 * dr * dr + 6 * dg * dg + db * db;
                    if (d < best) { best = d; near_[b] = static_cast<uint8_t>(k); }
                }
            }
            for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
                const size_t i = at(x0 + x, y0 + y);
                const bool on = shows(i);
                index_[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)] = on ? near_[bin(i)] : kHole;
                holes = holes || !on;
            }
        }
        int size = 1;
        while ((1 << size) < static_cast<int>(colours.size()) + (holes ? 1 : 0)) ++size;
        const int hole = (1 << size) - 1;
        if (holes && hole != kHole) for (uint8_t& v : index_) if (v == kHole) v = static_cast<uint8_t>(hole);
        for (const int v : {0x21, 0xF9, 4, (clear_ ? 2 : 1) << 2 | (holes ? 1 : 0)}) one(v);
        two(time);
        one(holes ? hole : 0); one(0);
        one(0x2C); two(x0); two(y0); two(w); two(h); one(0x80 | (size - 1));
        colours.resize(size_t{1} << size);
        for (const Rgb& c : colours) { one(c.r); one(c.g); one(c.b); }
        pack(std::max(2, size));
        any_ = true;
        if (!clear_) last_ = px;
        return flush();
    }
    /** LZW, em blocos de até 255 bytes. */
    void pack(int size) {
        constexpr int kSlots = 1 << 14;
        one(size);
        block_.clear();
        uint32_t bits = 0; int held = 0, wide = size + 1;
        const int wipe = 1 << size;
        int next = wipe + 2;
        const auto put = [&](int v) {
            bits |= static_cast<uint32_t>(v) << held; held += wide;
            while (held >= 8) { block_.push_back(static_cast<uint8_t>(bits)); bits >>= 8; held -= 8; }
        };
        key_.assign(kSlots, 0xFFFFFFFFu); code_.resize(kSlots);
        put(wipe);
        int have = index_[0];
        for (size_t i = 1; i < index_.size(); ++i) {
            const uint32_t k = static_cast<uint32_t>(have) << 8 | index_[i];
            uint32_t s = k * 2654435761u >> 18;
            while (key_[s] != k && key_[s] != 0xFFFFFFFFu) s = (s + 1) & (kSlots - 1);
            if (key_[s] == k) { have = code_[s]; continue; }
            put(have);
            if (next == 4096) { put(wipe); key_.assign(kSlots, 0xFFFFFFFFu); next = wipe + 2; wide = size + 1; }
            else { key_[s] = k; code_[s] = static_cast<uint16_t>(next); if (next++ == 1 << wide) ++wide; }
            have = index_[i];
        }
        put(have);
        if (next == 1 << wide && wide < 12) ++wide;
        put(wipe + 1);
        if (held > 0) block_.push_back(static_cast<uint8_t>(bits));
        for (size_t i = 0; i < block_.size(); i += 255) {
            const size_t n = std::min<size_t>(255, block_.size() - i);
            one(static_cast<int>(n));
            out_.insert(out_.end(), block_.begin() + static_cast<std::ptrdiff_t>(i), block_.begin() + static_cast<std::ptrdiff_t>(i + n));
        }
        one(0);
    }

    std::unique_ptr<FILE, Close> f_;
    int w_ = 0, h_ = 0, fps_ = 24;
    bool clear_ = false, any_ = false;
    int64_t at_ = 0, from_ = 0;  // em frames; em centésimos, até onde já está escrito
    std::vector<uint8_t> out_, last_, index_, block_, near_;
    std::vector<Bin> bins_;
    std::vector<uint32_t> key_;
    std::vector<uint16_t> code_;
};

}  // namespace studio::gif
