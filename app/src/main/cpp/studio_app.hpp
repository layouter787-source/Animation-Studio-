// Sessão da app (C++ puro): une documento, histórico, composição, vista (zoom/pan/rotação), gestos, ferramentas e traço ao vivo.
// A camada Android só entrega toques e mostra o buffer do ecrã que isto devolve; não há lógica de desenho fora daqui.
//
// Traço ao vivo: enquanto o dedo desenha, o traço é pintado por cima do desenho em cache (sem entrar no histórico) com o MESMO código
// que o pinta no fim (só falta a ponta final), por isso a textura não muda ao levantar. Ao levantar, o traço entra no histórico
// com o Editor e a composição pinta-o por cima da cache (incremental).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "studio_dedit.hpp"
#include "studio_derase.hpp"
#include "studio_dfill.hpp"
#include "studio_dpaint.hpp"
#include "studio_dthumb.hpp"
#include "studio_gesture.hpp"
#include "studio_pstore.hpp"

namespace studio::app {

enum class Tool : int { Pen = 0, Eraser = 1, Bucket = 2, EraseStroke = 3 };
enum PointerAction : int { Down = 0, Move = 1, Up = 2, Cancel = 3 };

/** screen = offset + scale * R(angle) * sheet */
struct ViewState {
    float scale = 1.f, angle = 0.f, ox = 0.f, oy = 0.f;
};

class Session {
public:
    // ---------- definições (a interface muda-as) ----------
    Tool tool = Tool::Pen;
    uint32_t color = 0xFF000000u;
    float width = 6.f;        // espessura em píxeis da folha
    float taper = 0.6f;
    float hardness = 1.f;
    std::string brush;        // id do catálogo; vazio = traço contínuo
    bool rotationEnabled = true;
    uint8_t outside[3] = {46, 46, 50};  // cor fora da folha
    float minScale = 0.05f, maxScale = 40.f;

    // ---------- projeto ----------
    bool create(const std::string& path, int w, int h, int fps) {
        close();
        P_ = std::make_unique<pstore::Project>();
        if (!P_->create(path)) { err_ = P_->err; P_.reset(); return false; }
        P_->setMeta("w", std::to_string(w));
        P_->setMeta("h", std::to_string(h));
        P_->setMeta("fps", std::to_string(fps));
        ed_ = std::make_unique<dedit::Editor>(P_.get());
        wire();
        ed_->addLayer(0, "Camada 1", 0);
        ed_->clearHistory();
        P_->setScene(0, 0, P_->doc.nextId);
        if (!P_->commit().ok) { err_ = "não foi possível gravar"; close(); return false; }
        start(w, h, fps);
        return true;
    }

    bool open(const std::string& path) {
        close();
        P_ = std::make_unique<pstore::Project>();
        if (!P_->open(path)) { err_ = P_->err; P_.reset(); return false; }
        auto geti = [&](const char* k, int d) {
            auto it = P_->doc.meta.find(k);
            if (it == P_->doc.meta.end()) return d;
            const int v = std::atoi(it->second.c_str());
            return v > 0 ? v : d;
        };
        ed_ = std::make_unique<dedit::Editor>(P_.get());
        wire();
        if (P_->doc.layers.empty()) { ed_->addLayer(0, "Camada 1", 0); ed_->clearHistory(); }
        start(geti("w", 1920), geti("h", 1080), geti("fps", 12));
        frame_ = std::max(0, std::min(P_->doc.currentFrame, length() - 1));
        return true;
    }

    /** Grava o que mudou (incremental). Chamar quando a app pára e de tempos a tempos. */
    bool save() {
        if (!P_) return false;
        P_->setScene(frame_, P_->doc.sceneLength, P_->doc.nextId);
        if (!P_->commit().ok) return false;
        dirty_ = false;
        return true;
    }

    void close() {
        if (P_ && !strokeActive_) save();
        rend_.reset();
        ed_.reset();
        P_.reset();
        strokeActive_ = false;
        ptrs_.clear();
    }

    bool isOpen() const { return P_ != nullptr; }
    const std::string& error() const { return err_; }
    int sheetW() const { return W_; }
    int sheetH() const { return H_; }
    int fps() const { return fps_; }
    pstore::Project* project() { return P_.get(); }
    dedit::Editor* editor() { return ed_.get(); }

    // ---------- vista ----------
    void setViewport(int w, int h) {
        if (w == vw_ && h == vh_) return;
        const bool first = vw_ == 0;
        vw_ = std::max(1, w);
        vh_ = std::max(1, h);
        screen_.assign(static_cast<size_t>(vw_) * vh_ * 4, 255);
        screenInvalid_ = true;
        if (first && P_) fitView();
    }
    int viewportW() const { return vw_; }
    int viewportH() const { return vh_; }
    const ViewState& view() const { return view_; }
    void setView(const ViewState& v) { view_ = v; screenInvalid_ = true; }

    /** Folha inteira no ecrã, centrada, com margem; `bottom` reserva espaço para a linha do tempo. */
    void fitView(float margin = 16.f, float bottom = 0.f) {
        if (!P_) return;
        const float s = std::min((vw_ - 2 * margin) / W_, (vh_ - bottom - 2 * margin) / H_);
        view_.scale = std::max(minScale, std::min(maxScale, s));
        view_.angle = 0.f;
        view_.ox = std::round((vw_ - W_ * view_.scale) * 0.5f);
        view_.oy = std::round((vh_ - bottom - H_ * view_.scale) * 0.5f);
        screenInvalid_ = true;
    }

    void screenToSheet(float x, float y, float* cx, float* cy) const { screenToSheet(view_, x, y, cx, cy); }
    static void screenToSheet(const ViewState& v, float x, float y, float* cx, float* cy) {
        const float dx = (x - v.ox) / v.scale, dy = (y - v.oy) / v.scale;
        const float c = std::cos(v.angle), s = std::sin(v.angle);
        *cx = c * dx + s * dy;
        *cy = -s * dx + c * dy;
    }
    void sheetToScreen(float cx, float cy, float* x, float* y) const {
        const float c = std::cos(view_.angle), s = std::sin(view_.angle);
        *x = view_.ox + view_.scale * (c * cx - s * cy);
        *y = view_.oy + view_.scale * (s * cx + c * cy);
    }

    // ---------- quadros e camadas ----------
    int frame() const { return frame_; }
    int length() const { return P_ ? P_->doc.length() : 1; }
    int layer() const { return layer_; }
    int layerCount() const { return P_ ? static_cast<int>(P_->doc.layers.size()) : 0; }
    void setFrame(int f) {
        if (!P_ || strokeActive_) return;
        f = std::max(0, std::min(f, length() - 1));
        if (f != frame_) { frame_ = f; }
    }
    void setLayer(int l) { if (P_ && !strokeActive_) layer_ = std::max(0, std::min(l, layerCount() - 1)); }

    /** Novo frame vazio na camada atual, logo depois do frame atual; passa a ele. */
    bool addFrame() {
        if (!P_ || strokeActive_) return false;
        const size_t at = std::min(static_cast<size_t>(frame_) + 1, P_->doc.layers[static_cast<size_t>(layer_)].frames.size());
        if (ed_->insertFrame(static_cast<size_t>(layer_), at) < 0) return false;
        frame_ = static_cast<int>(at);
        dirty_ = true;
        return true;
    }
    bool duplicateFrame() {
        if (!P_ || strokeActive_) return false;
        if (ed_->duplicateFrame(static_cast<size_t>(layer_), static_cast<size_t>(frame_)) < 0) return false;
        ++frame_;
        dirty_ = true;
        return true;
    }
    bool removeFrame() {
        if (!P_ || strokeActive_) return false;
        if (!ed_->removeFrame(static_cast<size_t>(layer_), static_cast<size_t>(frame_))) return false;
        frame_ = std::min(frame_, length() - 1);
        dirty_ = true;
        return true;
    }
    bool addLayer() {
        if (!P_ || strokeActive_) return false;
        if (ed_->addLayer(P_->doc.layers.size(), "Camada " + std::to_string(P_->doc.layers.size() + 1), 0) < 0) return false;
        layer_ = layerCount() - 1;
        dirty_ = true;
        return true;
    }

    void play(bool on, int64_t nowMs) {
        if (!P_ || strokeActive_) return;
        playing_ = on;
        playStartMs_ = nowMs;
        playStartFrame_ = frame_;
    }
    bool playing() const { return playing_; }

    // ---------- histórico ----------
    bool undo() { return step(&dedit::Editor::undo); }
    bool redo() { return step(&dedit::Editor::redo); }
    bool canUndo() const { return ed_ && ed_->canUndo(); }
    bool canRedo() const { return ed_ && ed_->canRedo(); }

    // ---------- toques ----------
    void pointer(int action, int id, float x, float y, float pressure, int64_t tMs) {
        if (!P_) return;
        if (action == Down) onDown(id, x, y, pressure, tMs);
        else if (action == Move) onMove(id, x, y, pressure, tMs);
        else if (action == Up) onUp(id, x, y, pressure, tMs);
        else onCancel();
    }

    /** Chamar a cada frame do ecrã: repetição de desfazer/refazer, reprodução e gravação automática. */
    void tick(int64_t tMs) {
        if (!P_) return;
        const gesture::Result r = rec_.tick(tMs);
        if (r.action == gesture::Undo) undo();
        else if (r.action == gesture::Redo) redo();
        if (playing_) {
            const int n = length();
            const int64_t f = playStartFrame_ + (tMs - playStartMs_) * fps_ / 1000;
            frame_ = static_cast<int>(f % n);
        }
        if (dirty_ && !strokeActive_ && ptrs_.empty() && tMs - lastSaveMs_ > 4000) { save(); lastSaveMs_ = tMs; }
    }

    // ---------- imagem ----------
    /** Compõe o que mudou e atualiza o buffer do ecrã. Devolve o retângulo do ecrã que mudou (vazio se nada). */
    canvas::Rect render() {
        canvas::Rect none;
        if (!P_ || vw_ < 1) return none;
        const canvas::Rect sheet = rend_->render(frame_);
        if (!sheet.empty()) refreshMips(sheet);
        canvas::Rect scr;
        if (screenInvalid_) {
            scr = canvas::Rect{0, 0, vw_, vh_};
        } else if (!sheet.empty()) {
            scr = sheetRectToScreen(sheet);
        }
        screenInvalid_ = false;
        if (scr.empty()) return none;
        drawScreen(scr);
        return scr;
    }
    const std::vector<uint8_t>& screen() const { return screen_; }
    /** Pixéis da folha (frame atual, já composto). */
    const std::vector<uint8_t>& sheetPixels() const { return rend_->pixels(); }

    bool strokeActive() const { return strokeActive_; }
    bool dirty() const { return dirty_; }

private:
    struct Ptr { float x, y, p; int64_t t; };

    void start(int w, int h, int fps) {
        W_ = w; H_ = h; fps_ = std::max(1, fps);
        rend_ = std::make_unique<dpaint::DocRenderer>(P_.get(), W_, H_);
        wire();
        frame_ = 0;
        layer_ = 0;
        playing_ = false;
        strokeActive_ = false;
        dirty_ = false;
        buildMips();
        screenInvalid_ = true;
        if (vw_ > 0) fitView();
    }

    void wire() {
        if (!ed_) return;
        ed_->onDrawingChanged = [this](int64_t id) { if (rend_) rend_->drawingChanged(id); };
        ed_->onStrokesAppended = [this](int64_t id, size_t first, size_t count) { if (rend_) rend_->strokesAppended(id, first, count); };
        ed_->onStrokesTruncated = [this](int64_t id, size_t n) { if (rend_) rend_->strokesTruncated(id, n); };
    }

    bool step(bool (dedit::Editor::*fn)()) {
        if (!ed_ || strokeActive_) return false;
        const bool ok = (ed_.get()->*fn)();
        if (ok) {
            frame_ = std::max(0, std::min(frame_, length() - 1));
            layer_ = std::max(0, std::min(layer_, layerCount() - 1));
            dirty_ = true;
        }
        return ok;
    }

    /** Desenho do frame atual na camada atual (cria o frame se a camada é mais curta). -1 se não dá. */
    int64_t currentDrawing() {
        if (layer_ < 0 || layer_ >= layerCount()) return -1;
        pdoc::Layer& l = P_->doc.layers[static_cast<size_t>(layer_)];
        if (frame_ >= static_cast<int>(l.frames.size())) {
            // A camada acaba antes: acrescenta frames vazios até ao atual (só esta camada cresce).
            ed_->beginGroup();
            while (static_cast<int>(P_->doc.layers[static_cast<size_t>(layer_)].frames.size()) <= frame_)
                ed_->insertFrame(static_cast<size_t>(layer_), P_->doc.layers[static_cast<size_t>(layer_)].frames.size());
            ed_->endGroup();
            dirty_ = true;
        }
        return P_->doc.layers[static_cast<size_t>(layer_)].frames[static_cast<size_t>(frame_)];
    }

    // ---------- toques ----------
    void onDown(int id, float x, float y, float p, int64_t t) {
        const gesture::Result g = rec_.down(id, x, y, t);
        if (g.cancelStroke) cancelStroke();
        ptrs_[id] = Ptr{x, y, p, t};
        if (ptrs_.size() >= 2) {
            cancelStroke();
            navigating_ = true;
            ignoreSingle_ = true;
            initNav();
            return;
        }
        if (ignoreSingle_ || navigating_) return;
        beginTool(id, x, y, p, t);
    }

    void onMove(int id, float x, float y, float p, int64_t t) {
        rec_.move(id, x, y, t);
        auto it = ptrs_.find(id);
        if (it == ptrs_.end()) return;
        it->second = Ptr{x, y, p, t};
        if (navigating_ && ptrs_.size() >= 2) { navUpdate(); return; }
        if (ignoreSingle_) return;
        if (strokeActive_ && id == strokeId_) {
            float cx, cy;
            screenToSheet(x, y, &cx, &cy);
            if (tool == Tool::Pen || tool == Tool::Eraser) addPoint(cx, cy, p, t);
            else if (tool == Tool::EraseStroke) { path_.push_back(cx); path_.push_back(cy); }
            else if (tool == Tool::Bucket) bucketMoved_ = bucketMoved_ || std::hypot(x - downX_, y - downY_) > 12.f;
        }
    }

    void onUp(int id, float x, float y, float p, int64_t t) {
        const gesture::Result g = rec_.up(id, t);
        if (g.action == gesture::Undo) undo();
        else if (g.action == gesture::Redo) redo();
        auto it = ptrs_.find(id);
        if (it == ptrs_.end()) return;
        if (strokeActive_ && id == strokeId_ && !ignoreSingle_) {
            float cx, cy;
            screenToSheet(x, y, &cx, &cy);
            if (tool == Tool::Pen || tool == Tool::Eraser) addPoint(cx, cy, p, t);
            endTool(x, y);
        }
        ptrs_.erase(it);
        if (ptrs_.size() < 2) navigating_ = false;
        if (ptrs_.empty()) { ignoreSingle_ = false; navigating_ = false; }
    }

    void onCancel() {
        rec_.reset();
        cancelStroke();
        ptrs_.clear();
        navigating_ = false;
        ignoreSingle_ = false;
    }

    // ---------- ferramentas ----------
    void beginTool(int id, float x, float y, float p, int64_t t) {
        drawing_ = currentDrawing();
        if (drawing_ < 0) return;
        strokeId_ = id;
        strokeActive_ = true;
        downX_ = x; downY_ = y;
        bucketMoved_ = false;
        float cx, cy;
        screenToSheet(x, y, &cx, &cy);
        if (tool == Tool::Pen || tool == Tool::Eraser) {
            cur_ = pdoc::Stroke{};
            cur_.color = color; cur_.width = width; cur_.taper = taper; cur_.hardness = hardness;
            cur_.brush = brush; cur_.erase = tool == Tool::Eraser;
            t0_ = t;
            base_ = P_->doc.drawings[drawing_].strokes.size();
            rend_->render(frame_);  // garante o desenho em cache: o traço ao vivo pinta-se por cima dele
            livePatched_ = false;
            addPoint(cx, cy, p, t);
        } else if (tool == Tool::EraseStroke) {
            path_.clear();
            path_.push_back(cx); path_.push_back(cy);
        }
    }

    void addPoint(float cx, float cy, float p, int64_t t) {
        if (!strokeActive_) return;
        if (!cur_.pts.empty()) {
            const pdoc::Pt& l = cur_.pts.back();
            if (std::hypot(cx - l.x, cy - l.y) < 0.4f) return;
        }
        pdoc::Pt q;
        q.x = cx; q.y = cy; q.p = p > 0.f ? std::min(1.f, p) : 0.6f;
        q.t = static_cast<float>(t - t0_);
        if (!cur_.pts.empty() && q.t <= cur_.pts.back().t) q.t = cur_.pts.back().t + 1.f;
        cur_.pts.push_back(q);
        paintLive();
    }

    /** Pinta o traço em curso (sem ponta final) por cima do desenho em cache. */
    void paintLive() {
        if (livePatched_) { rend_->strokesTruncated(drawing_, base_); livePatched_ = false; }
        dpaint::Item it;
        if (!dpaint::inkItem(cur_, true, &it, /*live=*/true)) return;
        livePatched_ = rend_->compositor().patchDrawing(drawing_, base_, [&](canvas::Layer& L) { dpaint::paintItem(L, it); });
    }

    void dropLive() {
        if (livePatched_) { rend_->strokesTruncated(drawing_, base_); livePatched_ = false; }
    }

    void cancelStroke() {
        if (!strokeActive_) return;
        if (tool == Tool::Pen || tool == Tool::Eraser) dropLive();
        strokeActive_ = false;
        cur_ = pdoc::Stroke{};
        path_.clear();
    }

    void endTool(float x, float y) {
        strokeActive_ = false;
        if (tool == Tool::Pen || tool == Tool::Eraser) {
            dropLive();
            if (!cur_.pts.empty()) {
                if (ed_->addStroke(drawing_, std::move(cur_))) dirty_ = true;
            }
            cur_ = pdoc::Stroke{};
        } else if (tool == Tool::Bucket) {
            if (!bucketMoved_) {
                float cx, cy;
                screenToSheet(x, y, &cx, &cy);
                const int sx = static_cast<int>(std::floor(cx)), sy = static_cast<int>(std::floor(cy));
                if (sx >= 0 && sy >= 0 && sx < W_ && sy < H_ && dfill::bucket(*ed_, *P_, drawing_, W_, H_, sx, sy, color)) dirty_ = true;
            }
        } else if (tool == Tool::EraseStroke) {
            if (!path_.empty() && derase::eraseWhole(*ed_, *P_, drawing_, path_.data(), path_.size() / 2, std::max(2.f, width * 0.5f)) > 0) dirty_ = true;
            path_.clear();
        }
    }

    // ---------- navegação (2 dedos) ----------
    void firstTwo(Ptr* a, Ptr* b) const {
        auto it = ptrs_.begin();
        *a = it->second;
        ++it;
        *b = it->second;
    }

    void initNav() {
        Ptr a, b;
        firstTwo(&a, &b);
        nav0_ = view_;
        navC0x_ = (a.x + b.x) * 0.5f; navC0y_ = (a.y + b.y) * 0.5f;
        navD0_ = std::hypot(b.x - a.x, b.y - a.y);
        navA0_ = std::atan2(b.y - a.y, b.x - a.x);
        screenToSheet(nav0_, navC0x_, navC0y_, &navSx_, &navSy_);
    }

    void navUpdate() {
        Ptr a, b;
        firstTwo(&a, &b);
        if (navD0_ < 1.f) return;
        const float cxs = (a.x + b.x) * 0.5f, cys = (a.y + b.y) * 0.5f;
        const float d = std::hypot(b.x - a.x, b.y - a.y);
        ViewState v = nav0_;
        v.scale = std::max(minScale, std::min(maxScale, nav0_.scale * d / navD0_));
        if (rotationEnabled) {
            float da = std::atan2(b.y - a.y, b.x - a.x) - navA0_;
            while (da > 3.14159265f) da -= 6.2831853f;
            while (da < -3.14159265f) da += 6.2831853f;
            v.angle = nav0_.angle + da;
            if (std::fabs(v.angle) < 0.05f) v.angle = 0.f;  // encaixa na vertical
        }
        const float c = std::cos(v.angle), s = std::sin(v.angle);
        v.ox = cxs - v.scale * (c * navSx_ - s * navSy_);
        v.oy = cys - v.scale * (s * navSx_ + c * navSy_);
        view_ = v;
        screenInvalid_ = true;
    }

    // ---------- mips da folha e composição do ecrã ----------
    void buildMips() {
        mips_.clear();
        int w = W_, h = H_;
        while (w > 64 && h > 64 && mips_.size() < 6) {
            w = (w + 1) / 2; h = (h + 1) / 2;
            Mip m;
            m.w = w; m.h = h;
            m.px.assign(static_cast<size_t>(w) * h * 4, 255);
            mips_.push_back(std::move(m));
        }
        mipsFresh_ = false;
    }

    void refreshMips(canvas::Rect r) {
        r.x0 = std::max(0, r.x0); r.y0 = std::max(0, r.y0);
        r.x1 = std::min(W_, r.x1); r.y1 = std::min(H_, r.y1);
        for (size_t k = 0; k < mips_.size() && !r.empty(); ++k) {
            Mip& dst = mips_[k];
            const uint8_t* src = k == 0 ? rend_->pixels().data() : mips_[k - 1].px.data();
            const int sw = k == 0 ? W_ : mips_[k - 1].w, sh = k == 0 ? H_ : mips_[k - 1].h;
            canvas::Rect q{r.x0 / 2, r.y0 / 2, (r.x1 + 1) / 2, (r.y1 + 1) / 2};
            q.x1 = std::min(q.x1, dst.w); q.y1 = std::min(q.y1, dst.h);
            for (int y = q.y0; y < q.y1; ++y)
                for (int x = q.x0; x < q.x1; ++x) {
                    int sum[3] = {0, 0, 0};
                    for (int j = 0; j < 4; ++j) {
                        const int px = std::min(sw - 1, x * 2 + (j & 1)), py = std::min(sh - 1, y * 2 + (j >> 1));
                        const uint8_t* s = src + (static_cast<size_t>(py) * sw + px) * 4;
                        sum[0] += s[0]; sum[1] += s[1]; sum[2] += s[2];
                    }
                    uint8_t* d = &dst.px[(static_cast<size_t>(y) * dst.w + x) * 4];
                    d[0] = static_cast<uint8_t>((sum[0] + 2) / 4);
                    d[1] = static_cast<uint8_t>((sum[1] + 2) / 4);
                    d[2] = static_cast<uint8_t>((sum[2] + 2) / 4);
                    d[3] = 255;
                }
            r = q;
        }
    }

    canvas::Rect sheetRectToScreen(const canvas::Rect& s) const {
        float xs[4], ys[4];
        const float cx[4] = {static_cast<float>(s.x0), static_cast<float>(s.x1), static_cast<float>(s.x0), static_cast<float>(s.x1)};
        const float cy[4] = {static_cast<float>(s.y0), static_cast<float>(s.y0), static_cast<float>(s.y1), static_cast<float>(s.y1)};
        for (int i = 0; i < 4; ++i) sheetToScreen(cx[i], cy[i], &xs[i], &ys[i]);
        canvas::Rect r;
        r.x0 = static_cast<int>(std::floor(*std::min_element(xs, xs + 4))) - 2;
        r.y0 = static_cast<int>(std::floor(*std::min_element(ys, ys + 4))) - 2;
        r.x1 = static_cast<int>(std::ceil(*std::max_element(xs, xs + 4))) + 2;
        r.y1 = static_cast<int>(std::ceil(*std::max_element(ys, ys + 4))) + 2;
        r.x0 = std::max(0, r.x0); r.y0 = std::max(0, r.y0);
        r.x1 = std::min(vw_, r.x1); r.y1 = std::min(vh_, r.y1);
        return r;
    }

    void drawScreen(const canvas::Rect& r) {
        const long area = static_cast<long>(r.x1 - r.x0) * (r.y1 - r.y0);
        const unsigned hw = std::max(1u, std::min(4u, std::thread::hardware_concurrency()));
        const int rows = r.y1 - r.y0;
        if (area < 120000 || hw < 2 || rows < 8) { drawRows(r, r.y0, r.y1); return; }
        const unsigned n = std::min<unsigned>(hw, static_cast<unsigned>(rows / 4));
        std::vector<std::thread> pool;
        for (unsigned t = 1; t < n; ++t) {
            const int a = r.y0 + rows * static_cast<int>(t) / static_cast<int>(n), b = r.y0 + rows * static_cast<int>(t + 1) / static_cast<int>(n);
            pool.emplace_back([this, r, a, b]() { drawRows(r, a, b); });
        }
        drawRows(r, r.y0, r.y0 + rows / static_cast<int>(n));
        for (auto& th : pool) th.join();
    }

    void drawRows(const canvas::Rect& r, int ya, int yb) {
        const ViewState& v = view_;
        const float c = std::cos(v.angle), s = std::sin(v.angle);
        const bool plain = v.angle == 0.f && v.scale == 1.f && v.ox == std::floor(v.ox) && v.oy == std::floor(v.oy);
        const std::vector<uint8_t>& base = rend_->pixels();
        int lvl = 0;
        if (v.scale < 1.f) lvl = std::min(static_cast<int>(mips_.size()), static_cast<int>(std::floor(std::log2(1.f / v.scale) + 1e-4f)));
        const uint8_t* src = lvl == 0 ? base.data() : mips_[static_cast<size_t>(lvl) - 1].px.data();
        const int lw = lvl == 0 ? W_ : mips_[static_cast<size_t>(lvl) - 1].w, lh = lvl == 0 ? H_ : mips_[static_cast<size_t>(lvl) - 1].h;
        const float lf = 1.f / static_cast<float>(1 << lvl);
        const bool nearest = v.scale >= 6.f;
        for (int y = ya; y < yb; ++y) {
            uint8_t* row = &screen_[(static_cast<size_t>(y) * vw_) * 4];
            if (plain) {
                const int sy = y - static_cast<int>(v.oy);
                for (int x = r.x0; x < r.x1; ++x) {
                    const int sx = x - static_cast<int>(v.ox);
                    uint8_t* d = row + static_cast<size_t>(x) * 4;
                    if (sx < 0 || sy < 0 || sx >= W_ || sy >= H_) { d[0] = outside[0]; d[1] = outside[1]; d[2] = outside[2]; d[3] = 255; continue; }
                    const uint8_t* q = base.data() + (static_cast<size_t>(sy) * W_ + sx) * 4;
                    d[0] = q[0]; d[1] = q[1]; d[2] = q[2]; d[3] = 255;
                }
                continue;
            }
            for (int x = r.x0; x < r.x1; ++x) {
                const float dx = (x + 0.5f - v.ox) / v.scale, dy = (y + 0.5f - v.oy) / v.scale;
                const float cx = c * dx + s * dy, cy = -s * dx + c * dy;
                uint8_t* d = row + static_cast<size_t>(x) * 4;
                if (cx < 0.f || cy < 0.f || cx >= static_cast<float>(W_) || cy >= static_cast<float>(H_)) {
                    d[0] = outside[0]; d[1] = outside[1]; d[2] = outside[2]; d[3] = 255;
                    continue;
                }
                const float fx = cx * lf - 0.5f, fy = cy * lf - 0.5f;
                if (nearest) {
                    const int px = std::max(0, std::min(lw - 1, static_cast<int>(std::floor(fx + 0.5f)))), py = std::max(0, std::min(lh - 1, static_cast<int>(std::floor(fy + 0.5f))));
                    const uint8_t* q = src + (static_cast<size_t>(py) * lw + px) * 4;
                    d[0] = q[0]; d[1] = q[1]; d[2] = q[2]; d[3] = 255;
                    continue;
                }
                const int x0 = static_cast<int>(std::floor(fx)), y0 = static_cast<int>(std::floor(fy));
                const float tx = fx - static_cast<float>(x0), ty = fy - static_cast<float>(y0);
                const int xa = std::max(0, std::min(lw - 1, x0)), xb = std::max(0, std::min(lw - 1, x0 + 1));
                const int ya2 = std::max(0, std::min(lh - 1, y0)), yb2 = std::max(0, std::min(lh - 1, y0 + 1));
                const uint8_t* p00 = src + (static_cast<size_t>(ya2) * lw + xa) * 4;
                const uint8_t* p10 = src + (static_cast<size_t>(ya2) * lw + xb) * 4;
                const uint8_t* p01 = src + (static_cast<size_t>(yb2) * lw + xa) * 4;
                const uint8_t* p11 = src + (static_cast<size_t>(yb2) * lw + xb) * 4;
                for (int k = 0; k < 3; ++k) {
                    const float top = p00[k] + (p10[k] - p00[k]) * tx, bot = p01[k] + (p11[k] - p01[k]) * tx;
                    d[k] = static_cast<uint8_t>(std::lround(top + (bot - top) * ty));
                }
                d[3] = 255;
            }
        }
    }

    struct Mip { int w = 0, h = 0; std::vector<uint8_t> px; };

    std::unique_ptr<pstore::Project> P_;
    std::unique_ptr<dedit::Editor> ed_;
    std::unique_ptr<dpaint::DocRenderer> rend_;
    std::string err_;
    int W_ = 0, H_ = 0, fps_ = 12;
    int frame_ = 0, layer_ = 0;
    bool playing_ = false;
    int64_t playStartMs_ = 0;
    int playStartFrame_ = 0;
    bool dirty_ = false;
    int64_t lastSaveMs_ = 0;

    int vw_ = 0, vh_ = 0;
    ViewState view_;
    std::vector<uint8_t> screen_;
    std::vector<Mip> mips_;
    bool mipsFresh_ = false;
    bool screenInvalid_ = true;

    gesture::Recognizer rec_;
    std::map<int, Ptr> ptrs_;
    bool navigating_ = false, ignoreSingle_ = false;
    ViewState nav0_;
    float navC0x_ = 0, navC0y_ = 0, navD0_ = 1, navA0_ = 0, navSx_ = 0, navSy_ = 0;

    bool strokeActive_ = false;
    int strokeId_ = -1;
    int64_t drawing_ = -1;
    size_t base_ = 0;
    bool livePatched_ = false;
    pdoc::Stroke cur_;
    int64_t t0_ = 0;
    std::vector<float> path_;
    float downX_ = 0, downY_ = 0;
    bool bucketMoved_ = false;
};

}  // namespace studio::app
