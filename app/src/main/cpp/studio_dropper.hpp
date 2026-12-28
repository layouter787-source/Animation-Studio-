// O conta-gotas: com o dedo parado na folha abre-se uma lupa, e a cor debaixo do dedo passa a ser a do pincel. A cor lê-se da folha como
// ela sai (todas as camadas, com os seus aspetos), sem as sombras dos outros frames, sem guias nem riscos de seleção.
//
// A imagem de onde se lê pinta-se uma vez, num fio à parte, enquanto o dedo ainda está a segurar: quando a lupa abre já está pronta.
#pragma once
#include <atomic>
#include <memory>
#include <thread>

#include "studio_app.hpp"
#include "studio_cover.hpp"
#include "studio_painter.hpp"

namespace studio::dropper {

constexpr int kCells = 11;  // píxeis da folha de lado a lado da lupa

class Dropper {
public:
    Dropper() = default;
    Dropper(const Dropper&) = delete;
    Dropper& operator=(const Dropper&) = delete;
    ~Dropper() { if (work_.joinable()) work_.join(); }

    /** true = há que redesenhar. [used]: a cor acabou de se escolher (a que estava e a nova). */
    template <class Used> bool tick(app::Session& S, Used&& used) {
        const app::Session::Dropper& d = S.dropper();
        if (d.warm && !job_) begin(S);
        if (!d.warm && !d.on && !d.done) { const bool was = open_; open_ = false; job_ = nullptr; return was; }
        if (!d.on && !d.done) return false;
        const bool ready = job_ && job_->ready.load(std::memory_order_acquire);
        const bool news = !open_ || d.x != x_ || d.y != y_ || ready != seen_;
        x_ = d.x; y_ = d.y; seen_ = ready;
        open_ = d.on;
        before_ = d.before;
        if (ready && news) {
            float cx, cy;
            S.view().invert(x_, y_, &cx, &cy);
            px_ = static_cast<int>(std::floor(cx * job_->scale)); py_ = static_cast<int>(std::floor(cy * job_->scale));
            if (inside(px_, py_)) S.color = 0xFF000000u | at(px_, py_);
        }
        if (d.done && !ready) return news;  // largou-se antes de a imagem estar pronta: a cor chega logo a seguir
        if (d.done) {
            if (S.color != d.before) used(d.before, S.color);
            S.dropped();
            job_ = nullptr;
            return true;
        }
        return news;
    }
    bool open() const { return open_; }

    /** A lupa, acima do dedo: os píxeis ampliados, o que se está a apanhar ao meio, e à volta a cor nova (em cima) e a que estava (em baixo). */
    void draw(ui::Painter& g, float w, float dp, float top, uint32_t color) const {
        if (!open_ || !seen_) return;
        const float r = 46.f * dp, ring = 9.f * dp, cell = 2.f * (r - ring) / static_cast<float>(kCells);
        const float cx = std::clamp(x_, r + 4.f * dp, w - r - 4.f * dp);
        const float cy = y_ - 78.f * dp - r > top ? y_ - 78.f * dp : y_ + 78.f * dp;
        g.circle(cx, cy, r + 1.5f * dp, 0xFF2A3140u);
        g.circle(cx, cy, r, 0xFF000000u | color);
        // a metade de baixo do anel, às tiras
        for (float y = 0.f; y < r; y += 1.f) { const float half = std::sqrt(r * r - y * y); g.rect(ui::Box{cx - half, cy + y, 2.f * half, 1.f}, 0xFF000000u | before_); }
        g.circle(cx, cy, r - ring + 1.5f * dp, 0xFFFFFFFFu);
        const float in = r - ring;
        for (float y = -in; y < in; y += 1.f) {
            const float half = std::sqrt(std::max(0.f, in * in - y * y));
            const int row = std::min(kCells - 1, static_cast<int>((y + in) / cell)) - kCells / 2;
            for (int k = 0; k < kCells; ++k) {
                const float x0 = std::max(-half, -in + static_cast<float>(k) * cell), x1 = std::min(half, -in + static_cast<float>(k + 1) * cell);
                if (x1 <= x0) continue;
                const int px = px_ + k - kCells / 2, py = py_ + row;
                g.rect(ui::Box{cx + x0, cy + y, x1 - x0, 1.f}, inside(px, py) ? 0xFF000000u | at(px, py) : 0xFF8E939Au);
            }
        }
        g.border(ui::Box{cx - in - dp, cy - in - dp, 2.f * (in + dp), 2.f * (in + dp)}, in + dp, 2.f * dp, 0xFFFFFFFFu);  // as beiras redondas, lisas
        g.border(ui::Box{cx - r - dp, cy - r - dp, 2.f * (r + dp), 2.f * (r + dp)}, r + dp, 2.f * dp, 0xFF2A3140u);
        g.border(ui::Box{cx - cell * 0.5f - dp, cy - cell * 0.5f - dp, cell + 2.f * dp, cell + 2.f * dp}, dp, 2.5f * dp, 0xFF2A3140u);
        g.border(ui::Box{cx - cell * 0.5f - dp, cy - cell * 0.5f - dp, cell + 2.f * dp, cell + 2.f * dp}, dp, 1.2f * dp, 0xFFFFFFFFu);
    }

private:
    struct Job { std::atomic<bool> ready{false}; cover::Picture picture; float scale = 1.f; };

    void begin(app::Session& S) {
        if (work_.joinable()) {
            if (busy_ && !busy_->ready.load(std::memory_order_acquire)) return;  // ainda está a acabar a de antes: tenta-se no tique seguinte
            work_.join();
        }
        job_ = busy_ = std::make_shared<Job>();
        job_->scale = std::min(1.f, 2048.f / static_cast<float>(std::max(S.sheetW(), S.sheetH())));
        Xform view;
        view.scale = job_->scale;
        auto scene = std::make_shared<cover::Scene>(cover::sceneAt(S, S.frame(), view, std::max(1, static_cast<int>(static_cast<float>(S.sheetW()) * view.scale)), std::max(1, static_cast<int>(static_cast<float>(S.sheetH()) * view.scale))));
        work_ = std::thread([job = job_, scene] {
            job->picture = cover::paint(*scene);
            job->ready.store(true, std::memory_order_release);
        });
    }
    bool inside(int x, int y) const { return job_ && x >= 0 && y >= 0 && x < job_->picture.w && y < job_->picture.h; }
    uint32_t at(int x, int y) const {
        const uint8_t* p = &job_->picture.rgba[(static_cast<size_t>(y) * static_cast<size_t>(job_->picture.w) + static_cast<size_t>(x)) * 4];
        return static_cast<uint32_t>(p[0]) << 16 | static_cast<uint32_t>(p[1]) << 8 | p[2];
    }

    std::shared_ptr<Job> job_, busy_;
    std::thread work_;
    bool open_ = false, seen_ = false;
    float x_ = 0.f, y_ = 0.f;
    int px_ = 0, py_ = 0;
    uint32_t before_ = 0;
};

}  // namespace studio::dropper
