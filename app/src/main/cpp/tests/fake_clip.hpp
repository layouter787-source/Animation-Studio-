// Um vídeo a fingir: 30 imagens por segundo, com um sítio de onde se pode começar a cada 30. A luz diz o número da imagem.
#pragma once
#include <atomic>
#include <chrono>
#include <thread>

#include "studio_clip.hpp"

struct FakeClip : studio::clip::Source {
    int n, w, h, turn, slow, from0 = 700;
    std::vector<int64_t> t;
    int64_t last = -1;
    static std::atomic<int>& alive() { static std::atomic<int> a{0}; return a; }
    static std::atomic<int>& skips() { static std::atomic<int> a{0}; return a; }
    static std::atomic<int>& decoded() { static std::atomic<int> a{0}; return a; }
    FakeClip(int n_, int w_, int h_, int turn_ = 0, int slowUs = 0) : n(n_), w(w_), h(h_), turn(turn_), slow(slowUs) { for (int i = 0; i < n; ++i) t.push_back(from0 + i * int64_t{1000000} / 30); ++alive(); }
    ~FakeClip() override { --alive(); }
    static int light(size_t i) { return 30 + static_cast<int>(i % 200); }
    const std::vector<int64_t>& frames() const override { return t; }
    std::pair<int, int> size() const override { return turn == 90 || turn == 270 ? std::make_pair(h, w) : std::make_pair(w, h); }
    size_t sync(size_t i) const override { return i / 30 * 30; }
    bool shot(size_t i, studio::clip::Shot* s) override {
        if (i >= t.size()) return false;
        if (studio::clip::jumps(last, i, sync(i))) { ++skips(); last = static_cast<int64_t>(sync(i)) - 1; }
        const int many = static_cast<int>(static_cast<int64_t>(i) - last);
        decoded() += many;
        if (slow) std::this_thread::sleep_for(std::chrono::microseconds(slow * many));
        last = static_cast<int64_t>(i);
        s->w = w; s->h = h; s->turn = turn; s->bt = 709; s->full = false;
        s->y.assign(static_cast<size_t>(w) * static_cast<size_t>(h), static_cast<uint8_t>(light(i)));
        for (int y = 0; y < h / 4; ++y) for (int x = 0; x < w / 4; ++x) s->y[static_cast<size_t>(y * w + x)] = 235;  // um canto claro: vê-se para que lado está
        s->c.assign(static_cast<size_t>(s->cw()) * static_cast<size_t>(s->ch()) * 2, 128);
        for (size_t k = 0; k < s->c.size(); k += 2) s->c[k + 1] = 170;
        return true;
    }
    bool lift(std::vector<uint8_t>* file, int64_t* late) override {  // um segundo de som (WAV), que começa 100 ms depois
        const uint32_t rate = 48000, bytes = rate * 2 * static_cast<uint32_t>(n) / 30;
        file->clear();
        const auto put = [&](uint32_t v, int k) { while (k--) { file->push_back(static_cast<uint8_t>(v)); v >>= 8; } };
        const auto say = [&](const char* s) { file->insert(file->end(), s, s + 4); };
        say("RIFF"); put(36 + bytes, 4); say("WAVE"); say("fmt "); put(16, 4); put(1, 2); put(1, 2); put(rate, 4); put(rate * 2, 4); put(2, 2); put(16, 2); say("data"); put(bytes, 4);
        for (uint32_t i = 0; i < bytes / 2; ++i) put(static_cast<uint32_t>(i % 100 < 50 ? 8000 : 57536), 2);
        *late = 100000;
        return true;
    }
};
