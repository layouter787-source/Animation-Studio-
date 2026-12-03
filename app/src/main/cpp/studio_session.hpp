// Sessão de traço em C++: toque do ecrã -> vista (zoom/rotação/pan) -> corda estabilizadora -> toques no canvas (studio_canvas.hpp).
// Tudo o que acontece entre o dedo e os píxeis fica aqui, sem passar pelo Kotlin:
//  - ao vivo, cada ponto novo carimba só o corpo do traço (rápido, só os tiles tocados);
//  - ao levantar, o corpo é desfeito e o traço é refeito com as pontas naturais (studio_nib.hpp) a partir dos pontos finais.
#pragma once
#include <cmath>
#include <vector>

#include "studio_canvas.hpp"
#include "studio_ink.hpp"
#include "studio_nib.hpp"

namespace studio::session {

struct View {  // screen = R(rot) * (scale * project) + (tx, ty)
    float scale = 1.f, rot = 0.f, tx = 0.f, ty = 0.f;
    void toProject(float sx, float sy, float* px, float* py) const {
        const float c = std::cos(rot), s = std::sin(rot), dx = sx - tx, dy = sy - ty;
        *px = (c * dx + s * dy) / scale;
        *py = (-s * dx + c * dy) / scale;
    }
};

struct Brush {
    float width = 8.f;      // diâmetro na folha
    float hardness = 0.8f;  // 0..1
    float flow = 1.f;       // 0..1
    float spacing = 0.07f;  // fração do diâmetro
    float rope = 0.f;       // 0..1 (estabilizador); 40 px de ecrã no máximo
    uint8_t rgb[3] = {0, 0, 0};
    bool erase = false;
    nib::Params nib;        // pontas naturais (largura/escala/espaçamento são preenchidos aqui)
};

class Session {
public:
    // Devolve o retângulo alterado.
    canvas::Rect begin(canvas::Layer* layer, const View& v, const Brush& b, float sx, float sy, float p, float tms) {
        layer_ = layer; view_ = v; brush_ = b; ropePx_ = std::clamp(b.rope, 0.f, 1.f) * 40.f;
        t0_ = tms; lastT_ = 0.f; pts_.clear();
        ink::rope::start(rope_, sx, sy);
        layer_->beginStroke();
        float px, py;
        view_.toProject(sx, sy, &px, &py);
        pts_.push_back({px, py, p, 0.f});
        return stamp(px, py, p);
    }
    canvas::Rect move(float sx, float sy, float p, float tms) {
        lastT_ = std::max(lastT_, tms - t0_);
        ink::rope::next(rope_, sx, sy, ropePx_);
        return addPoint(rope_[0], rope_[1], p);
    }
    // Levanta: a corda junta-se ao dedo, desfaz o corpo ao vivo e refaz com pontas naturais. `undo` recebe o passo do desfazer.
    canvas::Rect end(float sx, float sy, float p, canvas::Layer::UndoStep* undo) {
        canvas::Rect r;
        const std::vector<float> tail = ink::rope::finish(rope_, sx, sy, ropePx_);
        for (size_t i = 0; i + 1 < tail.size(); i += 2) r.add(addPoint(tail[i], tail[i + 1], p));
        // refaz com pontas
        canvas::Layer::UndoStep live = layer_->endStroke();
        canvas::Layer::UndoStep inverse = layer_->apply(std::move(live));  // volta ao estado antes do traço
        (void)inverse;
        layer_->beginStroke();
        nib::Params P = brush_.nib;
        P.width = brush_.width; P.spacing = brush_.spacing; P.scale = view_.scale;
        const std::vector<float> d = nib::dabs(pts_, P);
        for (size_t i = 0; i + 4 < d.size(); i += 5)
            r.add(layer_->stampDab(d[i], d[i + 1], d[i + 2] * 0.5f, brush_.hardness, brush_.flow * d[i + 4], brush_.rgb, brush_.erase));
        *undo = layer_->endStroke();
        layer_ = nullptr;
        return r;
    }
    const std::vector<nib::S>& points() const { return pts_; }

private:
    canvas::Rect addPoint(float sx, float sy, float p) {
        float px, py;
        view_.toProject(sx, sy, &px, &py);
        const nib::S& a = pts_.back();
        if (std::hypot(px - a.x, py - a.y) < 1e-4f) return {};
        pts_.push_back({px, py, p, lastT_});
        return layer_->stampLine(a.x, a.y, px, py, brush_.width * 0.5f * std::max(p, 0.05f), brush_.hardness, brush_.flow,
                                 brush_.rgb, brush_.erase, brush_.spacing);
    }
    canvas::Rect stamp(float px, float py, float p) {
        return layer_->stampDab(px, py, brush_.width * 0.5f * std::max(p, 0.05f), brush_.hardness, brush_.flow, brush_.rgb, brush_.erase);
    }
    canvas::Layer* layer_ = nullptr;
    View view_;
    Brush brush_;
    float ropePx_ = 0.f, t0_ = 0.f, lastT_ = 0.f;
    float rope_[4] = {0, 0, 0, 0};
    std::vector<nib::S> pts_;
};

}  // namespace studio::session
