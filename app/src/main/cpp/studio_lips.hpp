// As bocas de uma camada que fala: os desenhos com que ela começa (para a pessoa usar assim ou redesenhar) e quem ouve o som, noutro fio.
// O ouvido está em studio_mouth.hpp.
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

#include "studio_mouth.hpp"
#include "studio_pdoc.hpp"
#include "studio_sound.hpp"

namespace studio::lips {

// ---------- os desenhos ----------

/** Uma peça da boca, à volta do centro, em meias larguras da boca: uma zona cheia ou uma linha. */
struct Piece {
    std::vector<float> xy;
    uint32_t color = 0xFF000000u;
    bool fill = false, inside = false;  // [inside]: só se vê dentro da abertura
};
constexpr uint32_t kLine = 0xFF1B1416u, kDeep = 0xFF6B1E2Bu, kTongue = 0xFFE8747Cu, kTeeth = 0xFFFDFBF7u;

/** Uma abertura redonda ([soft] = 1) ou mais esticada nos cantos, com o lábio de cima em [top] e o de baixo em [bottom]. */
inline std::vector<float> opening(float half, float top, float bottom, float soft) {
    std::vector<float> xy;
    constexpr int n = 48;
    for (int i = 0; i < n; ++i) {
        const float a = static_cast<float>(i) * 6.2831853f / n, c = std::cos(a), s = std::sin(a);
        const float mid = (top + bottom) * 0.5f * soft + top * 0.55f * (1.f - soft);  // os cantos de uma boca larga ficam mais acima
        xy.push_back(half * (c < 0 ? -1.f : 1.f) * std::pow(std::fabs(c), 0.75f + 0.25f * soft));
        xy.push_back(mid + (s < 0 ? (mid - top) : (bottom - mid)) * s);
    }
    return xy;
}
inline std::vector<Piece> art(int shape) {
    std::vector<Piece> p;
    const auto slab = [](float x, float y0, float y1) { return std::vector<float>{-x, y0, x, y0, x, y1, -x, y1}; };
    if (shape == mouth::Closed) {
        std::vector<float> line;
        for (int i = 0; i <= 24; ++i) { const float u = static_cast<float>(i) / 12.f - 1.f; line.push_back(u * 0.72f); line.push_back(0.10f * (1.f - u * u) - 0.03f); }
        p.push_back({line, kLine, false, false});
        return p;
    }
    struct Look { float half, top, bottom, soft, teeth, lower, tongue; };  // [teeth], [lower]: até onde descem e de onde sobem os dentes
    static constexpr Look kLooks[mouth::kShapes] = {
        {}, {0.82f, -0.34f, 0.74f, 0.45f, -0.10f, 9.f, 0.36f}, {0.98f, -0.24f, 0.36f, 0.25f, 0.00f, 9.f, 0.20f}, {0.52f, -0.44f, 0.56f, 1.f, -9.f, 9.f, 0.34f},
        {0.27f, -0.22f, 0.30f, 1.f, -9.f, 9.f, 9.f}, {0.70f, -0.16f, 0.14f, 0.30f, 9.f, 9.f, 9.f}, {0.88f, -0.20f, 0.24f, 0.25f, 0.00f, 0.045f, 9.f}};
    const Look& k = kLooks[shape];
    const std::vector<float> hole = opening(k.half, k.top, k.bottom, k.soft);
    p.push_back({hole, kDeep, true, false});
    if (k.tongue < 9.f) {
        std::vector<float> t = opening(k.half * 0.72f, k.tongue, k.bottom + (k.bottom - k.tongue), 1.f);
        p.push_back({std::move(t), kTongue, true, true});
    }
    if (k.teeth > -9.f) p.push_back({slab(1.2f, -1.f, std::min(1.f, k.teeth)), kTeeth, true, true});
    if (k.lower < 9.f) p.push_back({slab(1.2f, k.lower, 1.f), kTeeth, true, true});
    std::vector<float> edge = hole;
    edge.push_back(hole[0]); edge.push_back(hole[1]);
    p.push_back({std::move(edge), kLine, false, false});
    if (shape == mouth::F) {  // o lábio de baixo, trincado
        std::vector<float> lip;
        for (int i = 0; i <= 16; ++i) { const float u = static_cast<float>(i) / 8.f - 1.f; lip.push_back(u * 0.42f); lip.push_back(0.34f - 0.06f * u * u); }
        p.push_back({std::move(lip), kLine, false, false});
    }
    return p;
}

/** A boca [shape] em traços, com o centro em ([cx], [cy]) e meia largura [r]. [page]: o preenchimento da folha toda. */
inline std::vector<pdoc::Stroke> strokes(int shape, float cx, float cy, float r, int64_t page) {
    std::vector<pdoc::Stroke> out;
    std::shared_ptr<const pdoc::Cut> hole;
    for (const Piece& p : art(shape)) {
        pdoc::Stroke s;
        s.color = p.color;
        std::vector<float> xy = p.xy;
        for (size_t i = 0; i < xy.size(); i += 2) { xy[i] = cx + xy[i] * r; xy[i + 1] = cy + xy[i + 1] * r; }
        if (p.fill) {  // a folha cheia, recortada: nítida em qualquer zoom
            pdoc::Region zone;
            zone.loops.push_back({false, std::move(xy)});
            auto cut = std::make_shared<const pdoc::Cut>(pdoc::Cut{true, std::move(zone)});
            s.fillBlob = page;
            s.cuts.push_back(cut);
            if (p.inside && hole) s.cuts.push_back(hole);
            if (!hole) hole = cut;
        } else {
            s.width = std::max(2.f, r * 0.085f);
            s.taper = 0.f;
            for (size_t i = 0; i < xy.size(); i += 2) s.pts.push_back({xy[i], xy[i + 1], 1.f, static_cast<float>(i) * 4.f});
        }
        s.uid = pdoc::freshUid();
        out.push_back(std::move(s));
    }
    return out;
}

// ---------- ouvir ----------

/** Um pedaço de som: de [from] em diante, [length] amostras, a começar em [start] na animação. */
struct Part { std::shared_ptr<const sound::Pcm> pcm; int64_t start = 0, from = 0, length = 0; };
/** O que se ouviu: a boca de cada frame, a partir do frame [first]. */
struct Said { int first = 0; std::vector<int> shapes; };

inline Said hear(const Part& p, int fps, const std::atomic<bool>* stop = nullptr) {
    Said s;
    const int64_t n = std::max<int64_t>(0, std::min(p.length, p.pcm->ready() - p.from));
    const std::vector<float> wave = mouth::resample(n, static_cast<int>(sound::kRate), [&](int64_t i) { const int16_t* const v = p.pcm->at(p.from + i); return (static_cast<float>(v[0]) + static_cast<float>(v[1])) / 65536.f; });
    if (stop && *stop) return s;
    const std::vector<mouth::Guess> g = mouth::guess(mouth::listen(wave));
    s.first = static_cast<int>(p.start * fps / sound::kRate);
    const int last = static_cast<int>(((p.start + n) * fps + sound::kRate - 1) / sound::kRate);
    s.shapes = mouth::shapes(g, fps, last - s.first, static_cast<double>(s.first) / fps - static_cast<double>(p.start) / sound::kRate);
    return s;
}

/** Ouve noutro fio, para a app nunca parar. */
class Listener {
public:
    ~Listener() { stop(); }
    bool busy() const { return busy_; }
    void start(std::vector<Part> parts, int fps) {
        stop();
        busy_ = true;
        quit_ = done_ = false;
        said_.clear();
        thread_ = std::thread([this, parts = std::move(parts), fps] {
            for (const Part& p : parts) if (!quit_) said_.push_back(hear(p, fps, &quit_));
            done_ = true;
        });
    }
    /** true = acabou agora, e está em [out]. */
    bool poll(std::vector<Said>* out) {
        if (!busy_ || !done_) return false;
        thread_.join();
        busy_ = false;
        *out = std::move(said_);
        return true;
    }
    void stop() { quit_ = true; if (thread_.joinable()) thread_.join(); busy_ = false; }

private:
    std::thread thread_;
    std::atomic<bool> quit_{false}, done_{false};
    std::vector<Said> said_;
    bool busy_ = false;
};

}  // namespace studio::lips
