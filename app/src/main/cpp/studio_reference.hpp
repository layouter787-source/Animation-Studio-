// A janela de referência: uma imagem que flutua por cima da folha para se olhar enquanto se desenha. Não faz parte do desenho nem se exporta.
// Arrasta-se pela barra ou pela imagem, aumenta-se pelo canto, e com dois dedos amplia-se a imagem lá dentro (dois toques repõem).
// A imagem fica guardada na pasta do projeto; abre-se noutro fio, e só se volta a calcular quando muda o tamanho ou a ampliação.
#pragma once
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <future>
#include <string>
#include <utility>
#include <vector>

#include "studio_app.hpp"
#include "studio_font.hpp"
#include "studio_painter.hpp"
#include "studio_photo.hpp"

namespace studio::reference {

using ui::Box;
using ui::Painter;
namespace theme = ui::theme;

/** O ficheiro da imagem, ao lado do projeto. */
inline std::string beside(const std::string& project) { return project.substr(0, project.rfind('/') + 1) + "referencia.img"; }

class Window {
public:
    static constexpr int kSide = 2048;  // o lado maior com que se guarda na memória
    static constexpr float kMostZoom = 8.f;
    enum class Loaded : int { No, Yes, Failed };

    Window(const float& density, const font::Font& letters) : density_(density), font_(letters) {}
    ~Window() { drop(); }

    /** Outro projeto: esquece tudo. */
    void drop() {
        if (coming_.valid()) coming_.wait();
        coming_ = {};
        levels_.clear();
        baked_.clear();
        on_ = false;
        a_ = b_ = -1;
    }
    /** O espaço onde a janela pode andar: [top] é onde ela aparece da primeira vez. */
    void layout(int w, int h, float top) { if (w != w_ || h != h_) baked_.clear(); w_ = w; h_ = h; top_ = top; }

    bool has() const { return !levels_.empty(); }
    bool shown() const { return on_ && has(); }
    void show(bool on) { on_ = on; a_ = b_ = -1; }
    bool loading() const { return coming_.valid(); }
    bool holding() const { return a_ >= 0; }

    /** Abre a imagem que [read] der e guarda-a em [keep] (vazio: já lá está). */
    void load(std::function<bool(std::vector<uint8_t>*)> read, std::string keep) {
        if (coming_.valid()) return;
        coming_ = std::async(std::launch::async, [read = std::move(read), keep = std::move(keep)] {
            std::vector<png::Image> levels;
            std::vector<uint8_t> file;
            png::Image whole;
            if (!read(&file) || !photo::open(file.data(), file.size(), &whole)) return levels;
            if (!keep.empty()) write(keep, file);
            const int most = std::max(whole.w, whole.h), k = (most + kSide - 1) / kSide;
            levels.push_back(k > 1 ? photo::reduced(whole, most / k) : std::move(whole));
            while (std::max(levels.back().w, levels.back().h) > 256 && std::min(levels.back().w, levels.back().h) > 1) levels.push_back(half(levels.back()));
            return levels;
        });
    }
    /** A mesma, mas a que já está em [path]. */
    void reopen(const std::string& path) { load([path](std::vector<uint8_t>* f) { return readAll(path, f); }, {}); }
    static bool exists(const std::string& path) {
        FILE* f = std::fopen(path.c_str(), "rb");
        if (f) std::fclose(f);
        return f != nullptr;
    }
    /** Já chegou a que se pediu? Diz-se uma vez. */
    Loaded poll() {
        if (!coming_.valid() || coming_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return Loaded::No;
        std::vector<png::Image> l = coming_.get();
        if (l.empty()) return Loaded::Failed;
        levels_ = std::move(l);
        reset();
        place();
        on_ = true;
        return Loaded::Yes;
    }

    Box box() const { return Box{x_, y_, wide_, bar() + wide_ * aspect()}; }
    float zoom() const { return zoom_; }
    int opacity() const { return opacity_; }
    Box closeBox() const { return Box{x_ + wide_ - dp(36), y_, dp(36), bar()}; }
    Box opacityBox() const { return Box{x_ + wide_ - dp(36 + 44), y_, dp(44), bar()}; }
    Box cornerBox() const { const Box b = box(); return Box{b.x + b.w - dp(44), b.y + b.h - dp(44), dp(44), dp(44)}; }

    /** Um toque. true = é da janela; a folha e os botões não o veem. */
    bool touch(int action, int id, float x, float y, int64_t t) {
        if (!shown()) return false;
        if (action == app::Down) {
            if (!box().has(x, y)) return false;
            if (a_ < 0) {
                a_ = id; ax_ = x; ay_ = y; dx_ = x; dy_ = y; moved_ = false;
                part_ = closeBox().has(x, y) ? Part::Close : opacityBox().has(x, y) ? Part::Opacity : cornerBox().has(x, y) ? Part::Corner : y < y_ + bar() ? Part::Bar : Part::Picture;
            } else if (b_ < 0) { b_ = id; bx_ = x; by_ = y; moved_ = true; lastTap_ = 0; }
            return true;
        }
        if (id != a_ && id != b_) return false;
        if (action == app::Cancel) { a_ = b_ = -1; return true; }
        if (action == app::Move) { move(id, x, y); return true; }
        if (id == b_) { b_ = -1; return true; }
        if (b_ >= 0) { a_ = b_; ax_ = bx_; ay_ = by_; b_ = -1; part_ = Part::Picture; return true; }  // fica o outro dedo
        a_ = -1;
        if (moved_) return true;
        if (part_ == Part::Close) show(false);
        else if (part_ == Part::Opacity) { opacity_ = opacity_ == 100 ? 55 : opacity_ == 55 ? 80 : 100; baked_.clear(); }
        else if (part_ == Part::Picture || part_ == Part::Corner) {
            const bool twice = lastTap_ && t - lastTap_ < 320;
            lastTap_ = twice ? 0 : t;
            if (twice) reset();
        }
        return true;
    }

    void draw(Painter& g) {
        if (!shown()) return;
        const Box b = box();
        const int w = std::max(1, static_cast<int>(std::lround(b.w))), h = std::max(1, static_cast<int>(std::lround(b.h)));
        if (baked_.empty() || w != bakedW_ || h != bakedH_) bake(w, h);
        g.pixels(baked_, w, h, static_cast<int>(std::lround(b.x)), static_cast<int>(std::lround(b.y)));
    }

private:
    enum class Part : int { Bar, Picture, Corner, Opacity, Close };

    float dp(float v) const { return v * density_; }
    float bar() const { return std::round(dp(32)); }
    float aspect() const { return static_cast<float>(levels_[0].h) / static_cast<float>(levels_[0].w); }
    float least() const { return dp(132); }
    float most() const { return std::max(least(), std::min(static_cast<float>(w_) * 0.8f, (static_cast<float>(h_) * 0.94f - bar()) / aspect())); }
    void reset() { zoom_ = 1.f; px_ = py_ = 0.f; baked_.clear(); }
    /** Cabe sempre no ecrã, para nunca se perder. */
    void keepIn() {
        wide_ = std::max(least(), std::min(wide_, most()));
        x_ = std::max(0.f, std::min(x_, static_cast<float>(w_) - wide_));
        y_ = std::max(0.f, std::min(y_, static_cast<float>(h_) - bar() - dp(12)));
    }
    void place() {
        if (wide_ <= 0.f) {
            wide_ = std::min(static_cast<float>(w_) * 0.28f, static_cast<float>(h_) * 0.42f / aspect());
            keepIn();
            x_ = static_cast<float>(w_) - wide_ - dp(16);
            y_ = top_ + dp(18);
        }
        keepIn();
    }
    /** A imagem ampliada tapa sempre a janela toda. */
    void keepPan() {
        const float mx = (zoom_ - 1.f) * wide_ * 0.5f, my = (zoom_ - 1.f) * wide_ * aspect() * 0.5f;
        px_ = std::max(-mx, std::min(mx, px_));
        py_ = std::max(-my, std::min(my, py_));
    }
    void move(int id, float x, float y) {
        if (b_ >= 0) {
            const float ox = (ax_ + bx_) * 0.5f, oy = (ay_ + by_) * 0.5f, od = std::max(dp(8), std::hypot(ax_ - bx_, ay_ - by_));
            (id == a_ ? ax_ : bx_) = x;
            (id == a_ ? ay_ : by_) = y;
            const float nx = (ax_ + bx_) * 0.5f, ny = (ay_ + by_) * 0.5f, nd = std::max(dp(8), std::hypot(ax_ - bx_, ay_ - by_));
            // o ponto da imagem que está entre os dedos continua entre eles
            const float cx = x_ + wide_ * 0.5f, cy = y_ + bar() + wide_ * aspect() * 0.5f, was = zoom_;
            zoom_ = std::max(1.f, std::min(kMostZoom, zoom_ * nd / od));
            px_ = nx - cx - (ox - cx - px_) * zoom_ / was;
            py_ = ny - cy - (oy - cy - py_) * zoom_ / was;
            keepPan();
            baked_.clear();
            return;
        }
        if (!moved_ && std::hypot(x - dx_, y - dy_) < dp(6)) return;
        moved_ = true;
        const float mx = x - ax_, my = y - ay_;
        ax_ = x; ay_ = y;
        if (part_ == Part::Corner) {
            const float was = wide_;
            wide_ += (mx + my / aspect()) * 0.5f;
            keepIn();
            px_ *= wide_ / was; py_ *= wide_ / was;
        } else if (part_ == Part::Picture && zoom_ > 1.001f) {
            px_ += mx; py_ += my;
            keepPan();
            baked_.clear();
        } else { x_ += mx; y_ += my; keepIn(); }
    }

    static png::Image half(const png::Image& in) {
        png::Image out;
        out.w = std::max(1, in.w / 2); out.h = std::max(1, in.h / 2);
        out.rgba.resize(static_cast<size_t>(out.w) * out.h * 4);
        for (int y = 0; y < out.h; ++y)
            for (int x = 0; x < out.w; ++x)
                for (int c = 0; c < 4; ++c) {
                    int s = 0;
                    for (int j = 0; j < 2; ++j) for (int i = 0; i < 2; ++i) s += in.rgba[(static_cast<size_t>(y * 2 + j) * in.w + x * 2 + i) * 4 + c];
                    out.rgba[(static_cast<size_t>(y) * out.w + x) * 4 + c] = static_cast<uint8_t>(s / 4);
                }
        return out;
    }
    /** A janela inteira, pronta a pousar em qualquer sítio. */
    void bake(int w, int h) {
        bakedW_ = w; bakedH_ = h;
        std::vector<uint8_t> px(static_cast<size_t>(w) * h * 4, 255);
        const int top = static_cast<int>(bar()), tall = h - top;
        // o nível com perto de um píxel por píxel, e daí mistura-se entre os quatro à volta
        const float per = static_cast<float>(levels_[0].w) / (static_cast<float>(w) * zoom_);
        size_t l = 0;
        while (l + 1 < levels_.size() && per / static_cast<float>(1 << (l + 1)) >= 0.75f) ++l;
        const png::Image& m = levels_[l];
        const float kx = static_cast<float>(m.w) / (static_cast<float>(w) * zoom_), ky = static_cast<float>(m.h) / (static_cast<float>(std::max(1, tall)) * zoom_);
        for (int y = 0; y < tall; ++y) {
            const float v = (static_cast<float>(y) + 0.5f - static_cast<float>(tall) * 0.5f - py_) * ky + static_cast<float>(m.h) * 0.5f - 0.5f;
            const int y0 = std::max(0, std::min(m.h - 1, static_cast<int>(std::floor(v)))), y1 = std::min(m.h - 1, y0 + 1);
            const float fy = std::max(0.f, std::min(1.f, v - static_cast<float>(y0)));
            for (int x = 0; x < w; ++x) {
                const float u = (static_cast<float>(x) + 0.5f - static_cast<float>(w) * 0.5f - px_) * kx + static_cast<float>(m.w) * 0.5f - 0.5f;
                const int x0 = std::max(0, std::min(m.w - 1, static_cast<int>(std::floor(u)))), x1 = std::min(m.w - 1, x0 + 1);
                const float fx = std::max(0.f, std::min(1.f, u - static_cast<float>(x0)));
                const uint8_t* const q[4] = {at(m, x0, y0), at(m, x1, y0), at(m, x0, y1), at(m, x1, y1)};
                const float k[4] = {(1 - fx) * (1 - fy), fx * (1 - fy), (1 - fx) * fy, fx * fy};
                uint8_t* d = &px[(static_cast<size_t>(y + top) * w + x) * 4];
                for (int c = 0; c < 3; ++c) {
                    float s = 0.f;
                    for (int i = 0; i < 4; ++i) s += k[i] * (255.f + (static_cast<float>(q[i][c]) - 255.f) * static_cast<float>(q[i][3]) / 255.f);  // o transparente vê-se branco
                    d[c] = static_cast<uint8_t>(s + 0.5f);
                }
            }
        }
        ui::MaskCache masks;
        Painter g(px.data(), w * 4, w, h, &masks);
        const float W = static_cast<float>(w), T = static_cast<float>(top), cy = T * 0.5f, ts = dp(10);
        g.rrect(Box{0, 0, W, T}, 0.f, theme::kCell);
        for (int i = 0; i < 6; ++i) g.circle(dp(10) + dp(5) * static_cast<float>(i % 2), cy + dp(5) * static_cast<float>(i / 2 - 1), dp(1.4f), theme::kAccent);
        if (W > dp(176)) g.text(font_, "REFERÊNCIA", dp(23), cy + ts * 0.36f, ts, theme::kInk);
        const std::string pc = std::to_string(opacity_) + "%";
        g.text(font_, pc, W - dp(36 + 22) - font_.width(pc, dp(11)) * 0.5f, cy + dp(11) * 0.36f, dp(11), theme::kInk);
        g.icon(ui::path::kClose, Box{W - dp(36), 0, dp(36), T}, dp(16), theme::kInk);
        const Box corner{W - dp(8 + 18), static_cast<float>(h) - dp(8 + 18), dp(18), dp(18)};
        g.rrect(corner, dp(5), theme::kWhite);
        g.rrect(corner.inset(dp(1.5f)), dp(4), theme::kBlue);
        const Box all{0, 0, W, static_cast<float>(h)};
        g.border(all, dp(10), dp(1), theme::kOutline);
        std::vector<float> p;
        Painter::rrectPoly(p, all, dp(10));
        const raster::Mask& shape = masks.get(p, w, h);
        baked_.assign(static_cast<size_t>(w) * h, 0u);
        for (int y = shape.y0; y < shape.y0 + shape.h; ++y)
            for (int x = shape.x0; x < shape.x0 + shape.w; ++x) {
                const uint8_t* q = &px[(static_cast<size_t>(y) * w + x) * 4];
                const uint32_t a = static_cast<uint32_t>(shape.cov[static_cast<size_t>(y - shape.y0) * shape.w + (x - shape.x0)] * opacity_ / 100);
                baked_[static_cast<size_t>(y) * w + x] = a << 24 | static_cast<uint32_t>(q[0]) << 16 | static_cast<uint32_t>(q[1]) << 8 | q[2];
            }
    }
    static const uint8_t* at(const png::Image& m, int x, int y) { return &m.rgba[(static_cast<size_t>(y) * m.w + x) * 4]; }

    static bool readAll(const std::string& path, std::vector<uint8_t>* out) {
        FILE* f = std::fopen(path.c_str(), "rb");
        if (!f) return false;
        uint8_t part[65536];
        for (size_t n; (n = std::fread(part, 1, sizeof part, f)) > 0;) out->insert(out->end(), part, part + n);
        std::fclose(f);
        return !out->empty();
    }
    static void write(const std::string& path, const std::vector<uint8_t>& file) {
        const std::string part = path + ".parte";
        FILE* f = std::fopen(part.c_str(), "wb");
        if (!f) return;
        const bool wrote = std::fwrite(file.data(), 1, file.size(), f) == file.size();
        const bool closed = std::fclose(f) == 0;
        if (!wrote || !closed || std::rename(part.c_str(), path.c_str()) != 0) std::remove(part.c_str());
    }

    const float& density_;
    const font::Font& font_;
    std::future<std::vector<png::Image>> coming_;
    std::vector<png::Image> levels_;  // a imagem, e cada vez metade
    std::vector<uint32_t> baked_;
    int bakedW_ = 0, bakedH_ = 0, w_ = 0, h_ = 0, opacity_ = 100;
    bool on_ = false, moved_ = false;
    float top_ = 0, x_ = 0, y_ = 0, wide_ = 0, zoom_ = 1.f, px_ = 0, py_ = 0;
    int a_ = -1, b_ = -1;  // os dedos
    float ax_ = 0, ay_ = 0, bx_ = 0, by_ = 0, dx_ = 0, dy_ = 0;
    int64_t lastTap_ = 0;
    Part part_ = Part::Bar;
};

}  // namespace studio::reference
