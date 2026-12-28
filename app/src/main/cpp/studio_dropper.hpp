// O conta-gotas: com o dedo parado na folha abre-se uma lupa, e a cor debaixo do dedo passa a ser a do pincel. A cor lê-se da folha como
// ela sai (todas as camadas, com os seus aspetos), sem as sombras dos outros frames, sem guias nem riscos de seleção.
//
// Com a GPU a imagem é a que ela já tem no ecrã, e lê-se ao abrir ([shot]): por pesado que seja o desenho, não se pinta nada. Sem GPU pinta-se
// uma vez, num fio à parte, enquanto o dedo ainda está a segurar.
#pragma once
#include <atomic>
#include <functional>
#include <memory>
#include <thread>

#include "studio_app.hpp"
#include "studio_cover.hpp"
#include "studio_painter.hpp"

namespace studio::dropper {

constexpr float kNear = 14.f;  // do dedo à beira da lupa, em dp
constexpr int kCells = 13;  // píxeis da folha de lado a lado da lupa

class Dropper {
public:
    /** Traz o que está no ecrã, só o desenho, do tamanho do ecrã. false = não há de onde o trazer. */
    std::function<bool(app::Session&, cover::Picture*)> shot;

    Dropper() = default;
    Dropper(const Dropper&) = delete;
    Dropper& operator=(const Dropper&) = delete;
    ~Dropper() { if (work_.joinable()) work_.join(); }

    /** true = há que redesenhar. [used]: a cor acabou de se escolher (a que estava e a nova). */
    template <class Used> bool tick(app::Session& S, Used&& used) {
        const app::Session::Dropper& d = S.dropper();
        if (d.warm && !job_ && !(d.on && take(S)) && (d.on || !shot)) begin(S);
        if (!d.warm && !d.on && !d.done) { const bool was = open_; open_ = false; job_ = nullptr; return was; }
        if (!d.on && !d.done) return false;
        const bool ready = job_ && job_->ready.load(std::memory_order_acquire);
        const bool news = !open_ || d.x != x_ || d.y != y_ || ready != seen_;
        x_ = d.x; y_ = d.y; seen_ = ready;
        open_ = d.on;
        before_ = d.before;
        if (ready && news) {
            float cx = x_, cy = y_;
            if (!job_->screen) { S.view().invert(x_, y_, &cx, &cy); cx *= job_->scale; cy *= job_->scale; }
            px_ = static_cast<int>(std::floor(cx)); py_ = static_cast<int>(std::floor(cy));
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

    /**
     * A lupa, encostada ao dedo e sempre atrás dele: a folha ampliada píxel a píxel, a mira em cruz com o píxel que se apanha ao meio, e à volta um anel com a
     * cor nova (em cima) e a que estava (em baixo). Por baixo, a cor escrita. Tudo com beiras lisas: calcula-se a distância ao centro.
     */
    void draw(ui::Painter& g, const font::Font& font, float w, float dp, float top, uint32_t color) const {
        if (!open_ || !seen_) return;
        const float r = 46.f * dp, band = 8.f * dp, line = 1.5f * dp, in = r - band - line, shade = 10.f * dp, cell = 2.f * in / static_cast<float>(kCells);
        const float gap = r + kNear * dp;  // só o que o dedo tapa
        const bool above = y_ - gap - r > top;
        const float cx = std::round(std::clamp(x_, r + 2.f * dp, w - r - 2.f * dp)), cy = std::round(above ? y_ - gap : y_ + gap);
        // o ponto que se está a ler, mesmo debaixo do dedo ou da caneta
        g.border(ui::Box{x_ - 6.f * dp, y_ - 6.f * dp, 12.f * dp, 12.f * dp}, 6.f * dp, 3.f * dp, 0xB0181C26u);
        g.border(ui::Box{x_ - 5.f * dp, y_ - 5.f * dp, 10.f * dp, 10.f * dp}, 5.f * dp, 1.4f * dp, 0xFFFFFFFFu);
        const int half = static_cast<int>(std::ceil(r + line + shade)), side = 2 * half + 1;
        std::vector<uint32_t> img(static_cast<size_t>(side) * static_cast<size_t>(side), 0);
        constexpr float kWhite[3] = {255, 255, 255}, kDark[3] = {24, 28, 38};
        const auto part = [](uint32_t c, float* o) { o[0] = static_cast<float>(c >> 16 & 255); o[1] = static_cast<float>(c >> 8 & 255); o[2] = static_cast<float>(c & 255); };
        const auto over = [](float* o, const float* c, float a) { a = std::clamp(a, 0.f, 1.f); for (int k = 0; k < 3; ++k) o[k] += (c[k] - o[k]) * a; };
        const auto within = [](float d) { return std::clamp(0.5f - d, 0.f, 1.f); };  // d: distância à beira, negativa por dentro
        float now[3], was[3];
        part(color, now); part(before_, was);
        for (int j = 0; j < side; ++j) for (int i = 0; i < side; ++i) {
            const float x = static_cast<float>(i - half), y = static_cast<float>(j - half), d = std::hypot(x, y);
            uint32_t& out = img[static_cast<size_t>(j) * static_cast<size_t>(side) + static_cast<size_t>(i)];
            const float body = within(d - r - line);
            // a sombra, um nada para baixo
            const float far = std::clamp(1.f - (std::hypot(x, y - 3.f * dp) - r) / shade, 0.f, 1.f), dark = 0.34f * far * far;
            if (body <= 0.f) { out = static_cast<uint32_t>(std::lround(255.f * dark)) << 24 | 0x0A0D14u; continue; }
            float c[3] = {kDark[0], kDark[1], kDark[2]};
            if (d > in - 1.f) {
                float ring[3] = {was[0], was[1], was[2]};
                over(ring, now, within(y));
                over(ring, kWhite, within(std::fabs(y) - 1.f * dp));  // a separar as duas
                over(c, ring, within(d - r));
                over(c, kWhite, within(d - in - line));
            }
            if (d < in + 1.f) {
                const float u = (x + in) / cell, v = (y + in) / cell;
                const int col = static_cast<int>(std::floor(u)), row = static_cast<int>(std::floor(v)), px = px_ + (col - kCells / 2) * job_->step, py = py_ + (row - kCells / 2) * job_->step;
                float p[3] = {60, 64, 74};  // fora da folha
                if (inside(px, py)) part(at(px, py), p);
                const float light = 0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2];
                const float edge = std::min(std::min(u - std::floor(u), std::ceil(u) - u), std::min(v - std::floor(v), std::ceil(v) - v)) * cell;
                over(p, light > 128.f ? kDark : kWhite, 0.13f * within(edge - 0.5f));  // a grelha dos píxeis
                // a mira: um + que não tapa o píxel do meio
                const float ax = std::fabs(x), ay = std::fabs(y), hole = cell * 0.5f + 3.f * dp, tip = in * 0.62f;
                const auto arm = [&](float along, float across, float thick) { return within(across - thick) * within(hole - along) * within(along - tip); };
                over(p, kDark, 0.75f * std::max(arm(ax, ay, 1.9f * dp), arm(ay, ax, 1.9f * dp)));
                over(p, kWhite, std::max(arm(ax, ay, 0.9f * dp), arm(ay, ax, 0.9f * dp)));
                const float box = std::max(ax, ay) - cell * 0.5f;
                over(p, kDark, 0.75f * within(std::fabs(box - 0.9f * dp) - 1.7f * dp) * within(-box - 0.2f * dp));
                over(p, kWhite, within(std::fabs(box - 0.9f * dp) - 0.8f * dp));
                over(c, p, within(d - in));
            }
            const float alpha = body + dark * (1.f - body);
            out = static_cast<uint32_t>(std::lround(255.f * alpha)) << 24 | static_cast<uint32_t>(std::lround(c[0])) << 16 | static_cast<uint32_t>(std::lround(c[1])) << 8 | static_cast<uint32_t>(std::lround(c[2]));
        }
        g.pixels(img, side, side, static_cast<int>(cx) - half, static_cast<int>(cy) - half);
        char name[8];
        std::snprintf(name, sizeof name, "#%06X", color & 0xFFFFFFu);
        const float size = 11.f * dp, wide = font.width(name, size) + 16.f * dp, tall = 20.f * dp, ty = above ? cy - r - tall - 5.f * dp : cy + r + 5.f * dp;
        if (ty < top) return;
        g.rrect(ui::Box{cx - wide * 0.5f, ty, wide, tall}, tall * 0.5f, 0xE6181C26u);
        g.text(font, name, cx - wide * 0.5f + 8.f * dp, ty + tall * 0.5f + size * 0.36f, size, 0xFFFFFFFFu);
    }

private:
    struct Job {
        std::atomic<bool> ready{false};
        cover::Picture picture;
        float scale = 1.f;
        bool screen = false;  // a imagem é a do ecrã, e não a da folha
        int step = 1;         // píxeis da imagem por quadradinho da lupa
        Xform view;           // do ecrã: onde está a folha
        float w = 0.f, h = 0.f;
    };

    bool take(app::Session& S) {
        if (!shot) return false;
        auto job = std::make_shared<Job>();
        if (!shot(S, &job->picture)) return false;
        job->screen = true;
        job->view = S.view();
        job->step = std::max(1, static_cast<int>(std::lround(job->view.scale)));
        job->w = static_cast<float>(S.sheetW()); job->h = static_cast<float>(S.sheetH());
        job->ready.store(true, std::memory_order_release);
        job_ = job;
        return true;
    }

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
    bool inside(int x, int y) const {
        if (!job_ || x < 0 || y < 0 || x >= job_->picture.w || y >= job_->picture.h) return false;
        if (!job_->screen) return true;
        float u, v;
        job_->view.invert(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f, &u, &v);
        return u >= 0.f && v >= 0.f && u < job_->w && v < job_->h;
    }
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
