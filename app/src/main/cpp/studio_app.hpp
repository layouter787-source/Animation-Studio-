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
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "studio_dedit.hpp"
#include "studio_derase.hpp"
#include "studio_snap.hpp"
#include "studio_dfill.hpp"
#include "studio_dpaint.hpp"
#include "studio_dthumb.hpp"
#include "studio_gesture.hpp"
#include "studio_pstore.hpp"
#include "studio_smooth.hpp"
#include "studio_xform.hpp"

namespace studio::app {

enum class Tool : int { Pen = 0, Eraser = 1, Bucket = 2, EraseStroke = 3 };
enum PointerAction : int { Down = 0, Move = 1, Up = 2, Cancel = 3 };

/** screen = offset + scale * R(angle) * sheet */
using ViewState = Xform;

class Session {
public:
    // ---------- definições (a interface muda-as) ----------
    Tool tool = Tool::Pen;
    uint32_t color = 0xFF111111u;
    float width = 6.f;        // espessura em píxeis da folha
    float eraserWidth = 24.f; // a borracha guarda a sua própria espessura
    float taper = 0.6f;
    float hardness = 1.f;
    std::string brush;        // id do pincel (studio_library.hpp); vazio = a caneta natural
    float opacity = 1.f;
    std::string eraserBrush;  // a borracha tem o seu próprio pincel; vazio = traço contínuo
    float eraserOpacity = 1.f, eraserTaper = 0.6f, eraserHardness = 1.f;
    float stabilizer = 0.25f; // corda: a ponta segue o dedo puxada por 40 px * valor (tira o tremor)
    bool snapShapes = true;   // segurar no fim do traço vira a forma que parece ser (studio_snap.hpp)
    float smoothing = 0.4f;   // alisamento dos pontos, igual durante o desenho e no fim
    bool onion = true;        // frames vizinhos transparentes (nunca durante a reprodução nem na exportação)
    int onionBefore = 1, onionAfter = 1;  // 0 a 3 de cada lado
    bool rotationEnabled = true;
    uint8_t outside[3] = {39, 42, 47};  // cor fora da folha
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
        ed_->addLayer(0, "Cenário 1", 1);
        ed_->addLayer(1, "Camada 1", 0);
        ed_->clearHistory();
        P_->setScene(0, 0, P_->doc.nextId);
        if (!P_->commit().ok) { err_ = "não foi possível gravar"; close(); return false; }
        start(w, h, fps);
        layer_ = topDrawingLayer();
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
        layer_ = topDrawingLayer();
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
        vrend_.reset();
        ed_.reset();
        P_.reset();
        strokeActive_ = false;
        liveOn_ = false;
        versions_.clear();
        rewrites_.clear();
        ++revision_;
        screenInvalid_ = true;
        ptrs_.clear();
    }

    bool isOpen() const { return P_ != nullptr; }
    const std::string& error() const { return err_; }
    int sheetW() const { return W_; }
    int sheetH() const { return H_; }
    int fps() const { return fps_; }
    pstore::Project* project() { return P_.get(); }
    /** Um número por projeto aberto: o endereço de [project] pode repetir-se depois de fechar um e abrir outro. */
    uint64_t projectSerial() const { return projectSerial_; }
    dedit::Editor* editor() { return ed_.get(); }

    // ---------- vista ----------
    void setViewport(int w, int h) {
        if (w == vw_ && h == vh_) return;
        const bool first = vw_ == 0;
        vw_ = std::max(1, w);
        vh_ = std::max(1, h);
        if (!gpu_) screen_.assign(static_cast<size_t>(vw_) * vh_ * 4, 255);
        screenInvalid_ = true;
        makeViewRenderer();
        if (first && P_) fitView();
    }
    int viewportW() const { return vw_; }
    int viewportH() const { return vh_; }
    const ViewState& view() const { return view_; }
    void setView(const ViewState& v) { view_ = v; screenInvalid_ = true; }

    /** Folha inteira no ecrã, centrada, com margem; `bottom` reserva espaço para a linha do tempo. */
    void fitView(float margin = 16.f, float bottom = 0.f, float top = 0.f) {
        if (!P_) return;
        const float s = std::min((vw_ - 2 * margin) / W_, (vh_ - top - bottom - 2 * margin) / H_);
        view_.scale = std::max(minScale, std::min(maxScale, s));
        view_.angle = 0.f;
        view_.ox = std::round((vw_ - W_ * view_.scale) * 0.5f);
        view_.oy = std::round(top + (vh_ - top - bottom - H_ * view_.scale) * 0.5f);
        screenInvalid_ = true;
    }

    void screenToSheet(float x, float y, float* cx, float* cy) const { screenToSheet(view_, x, y, cx, cy); }
    static void screenToSheet(const ViewState& v, float x, float y, float* cx, float* cy) { v.invert(x, y, cx, cy); }
    void sheetToScreen(float cx, float cy, float* x, float* y) const { view_.apply(cx, cy, x, y); }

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
        touched();
        return true;
    }
    bool duplicateFrame() {
        if (!P_ || strokeActive_) return false;
        if (ed_->duplicateFrame(static_cast<size_t>(layer_), static_cast<size_t>(frame_)) < 0) return false;
        ++frame_;
        touched();
        return true;
    }
    bool removeFrame() {
        if (!P_ || strokeActive_) return false;
        if (!ed_->removeFrame(static_cast<size_t>(layer_), static_cast<size_t>(frame_))) return false;
        frame_ = std::min(frame_, length() - 1);
        touched();
        return true;
    }
    bool addLayer() {
        if (!P_ || strokeActive_) return false;
        if (ed_->addLayer(P_->doc.layers.size(), freeName("Camada 1"), 0) < 0) return false;
        layer_ = layerCount() - 1;
        touched();
        return true;
    }

    /** Cenário novo por baixo de tudo; a camada ativa continua a mesma. */
    bool addScenery() {
        if (!P_ || strokeActive_) return false;
        if (ed_->addLayer(0, freeName("Cenário 1"), 1) < 0) return false;
        ++layer_;
        touched();
        return true;
    }
    /** Leva a camada [from] para a posição [to] (de baixo para cima); as outras chegam-se. A camada ativa continua a mesma. */
    bool moveLayer(int from, int to) {
        if (!editable(from) || !editable(to)) return false;
        const int64_t active = layerId();
        if (!ed_->moveLayer(static_cast<size_t>(from), static_cast<size_t>(to))) return false;
        layer_ = std::max(0, indexOfLayer(active));
        touched();
        return true;
    }
    /** Cópia por cima, ou ([blank]) só os tempos por baixo; passa a ser a camada ativa. */
    bool duplicateLayer(int l, bool blank) {
        if (!editable(l)) return false;
        const int64_t id = ed_->duplicateLayer(static_cast<size_t>(l), freeName(P_->doc.layers[static_cast<size_t>(l)].name), blank);
        if (id < 0) return false;
        origin_[id] = layerId(blank ? l + 1 : l);
        layer_ = std::max(0, indexOfLayer(id));
        touched();
        return true;
    }
    /** A última camada não se apaga. Se era a ativa, passa à de baixo. */
    bool removeLayer(int l) {
        if (!editable(l)) return false;
        const int64_t active = layerId();
        if (!ed_->removeLayer(static_cast<size_t>(l))) return false;
        const int at = indexOfLayer(active);
        layer_ = at >= 0 ? at : std::max(0, std::min(l - 1, layerCount() - 1));
        frame_ = std::min(frame_, length() - 1);
        touched();
        return true;
    }
    bool renameLayer(int l, const std::string& name) {
        if (!editable(l) || name.empty() || name == P_->doc.layers[static_cast<size_t>(l)].name) return false;
        dedit::Editor::Props p;
        p.name = &name;
        return ed_->setLayerProps(static_cast<size_t>(l), p) && (touched(), true);
    }
    bool showLayer(int l, bool visible) {
        if (!editable(l) || P_->doc.layers[static_cast<size_t>(l)].visible == visible) return false;
        dedit::Editor::Props p;
        p.visible = &visible;
        return ed_->setLayerProps(static_cast<size_t>(l), p) && (touched(), true);
    }
    /** Opacidade enquanto se arrasta: vê-se logo e só conta como um passo quando se larga ([endOpacity]). */
    void previewOpacity(int l, int percent) {
        if (!editable(l)) return;
        pdoc::Layer& y = P_->doc.layers[static_cast<size_t>(l)];
        if (fading_ != y.id) { endOpacity(true); fading_ = y.id; fadedFrom_ = y.opacity; }
        percent = std::max(1, std::min(100, percent));
        if (y.opacity == percent) return;
        y.opacity = percent;
        touched();
    }
    /** [keep] = false: volta ao que era (o toque foi cancelado). */
    void endOpacity(bool keep) {
        const int l = fading_ >= 0 ? indexOfLayer(fading_) : -1;
        fading_ = -1;
        if (l < 0) return;
        pdoc::Layer& y = P_->doc.layers[static_cast<size_t>(l)];
        const int32_t now = y.opacity;
        if (now == fadedFrom_) return;
        y.opacity = fadedFrom_;
        if (keep) {
            dedit::Editor::Props p;
            p.opacity = &now;
            ed_->setLayerProps(static_cast<size_t>(l), p);
        }
        touched();
    }
    /** Houve um toque para desenhar numa camada escondida (nada se desenhou). Lê-se uma vez. */
    bool takeRefused() { const bool r = refused_; refused_ = false; return r; }
    int64_t layerId(int l = -1) const {
        if (l < 0) l = layer_;
        return l < layerCount() ? P_->doc.layers[static_cast<size_t>(l)].id : -1;
    }
    int indexOfLayer(int64_t id) const {
        for (int i = 0; i < layerCount(); ++i)
            if (P_->doc.layers[static_cast<size_t>(i)].id == id) return i;
        return -1;
    }

    /** Toque numa célula da linha do tempo: camada e frame. */
    void selectCell(int layer, int frame) {
        setLayer(layer);
        setFrame(frame);
    }
    /** Fim (inclusive) da exposição do desenho do frame atual na camada ativa. */
    int holdEnd() const {
        if (!P_ || layer_ >= layerCount()) return frame_;
        const std::vector<int64_t>& f = P_->doc.layers[static_cast<size_t>(layer_)].frames;
        int e = frame_;
        while (e + 1 < static_cast<int>(f.size()) && f[static_cast<size_t>(e)] >= 0 && f[static_cast<size_t>(e + 1)] == f[static_cast<size_t>(e)]) ++e;
        return e;
    }
    /** Arrastar a pega do fim do frame: +1 alonga a exposição, -1 encurta (só na camada ativa). */
    bool holdStep(int step) {
        if (!P_ || strokeActive_ || playing_) return false;
        const size_t l = static_cast<size_t>(layer_);
        const int end = holdEnd();
        if (step > 0) {
            if (!ed_->exposeFrame(l, static_cast<size_t>(end))) return false;
        } else {
            const std::vector<int64_t>& f = P_->doc.layers[l].frames;
            if (end <= 0 || end >= static_cast<int>(f.size()) || f[static_cast<size_t>(end - 1)] != f[static_cast<size_t>(end)]) return false;
            if (!ed_->removeFrame(l, static_cast<size_t>(end))) return false;
            frame_ = std::min(frame_, length() - 1);
        }
        touched();
        return true;
    }
    /** Cor largada na folha (arrastar a amostra de cor): pinta a região nesse ponto do ecrã. */
    bool bucketAt(float x, float y) {
        if (!P_ || strokeActive_ || playing_) return false;
        float cx, cy;
        screenToSheet(x, y, &cx, &cy);
        const int sx = static_cast<int>(std::floor(cx)), sy = static_cast<int>(std::floor(cy));
        if (sx < 0 || sy < 0 || sx >= W_ || sy >= H_) return false;
        if (hidden()) { refused_ = true; return false; }
        const int64_t d = currentDrawing();
        if (d < 0 || !dfill::bucket(*ed_, *P_, d, W_, H_, sx, sy, color)) return false;
        touched();
        return true;
    }
    /** Muda sempre que o desenho [id] muda (para refazer só as miniaturas que mudaram). */
    uint32_t drawingVersion(int64_t id) const {
        const auto it = versions_.find(id);
        return it == versions_.end() ? 0u : it->second;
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
        holdStill(tMs);
        if (playing_) {
            const int n = length();
            const int64_t f = playStartFrame_ + (tMs - playStartMs_) * fps_ / 1000;
            frame_ = static_cast<int>(f % n);
        }
        if (dirty_ && !strokeActive_ && ptrs_.empty() && tMs - lastSaveMs_ > 4000) { save(); lastSaveMs_ = tMs; }
    }

    // ---------- imagem ----------
    /**
     * Compõe o que mudou e atualiza o buffer do ecrã. Devolve o retângulo do ecrã que mudou (vazio se nada).
     * Os desenhos pintam-se sempre em vetor à resolução do ecrã, também durante o zoom e a rotação.
     */
    canvas::Rect render() {
        canvas::Rect none;
        if (gpu_) return renderGpu();
        if (!P_ || !vrend_) return none;
        if (view_ != painted_) {
            painted_ = view_;
            vrend_->viewChanged();
            livePatched_ = false;
            liveDirty_ = strokeActive_ && (tool == Tool::Pen || tool == Tool::Eraser);
            screenInvalid_ = true;
        }
        const bool ghosts = onion && !playing_;
        vrend_->compositor().onionBefore = ghosts ? onionBefore : 0;
        vrend_->compositor().onionAfter = ghosts ? onionAfter : 0;
        canvas::Rect r = vrend_->render(frame_);
        if (screenInvalid_) r = canvas::Rect{0, 0, vw_, vh_};
        if (liveDirty_) {
            liveDirty_ = false;
            paintLive();
            r.add(vrend_->render(frame_));
        }
        screenInvalid_ = false;
        if (r.empty()) return none;
        drawScreen(r);
        return r;
    }
    const std::vector<uint8_t>& screen() const { return screen_; }
    /** Pixéis da folha (frame atual) à resolução da folha; só se compõe quando alguém pede. */
    const std::vector<uint8_t>& sheetPixels() {
        rend_->render(frame_);
        return rend_->pixels();
    }

    // ---------- desenho na GPU ----------
    /** Com a GPU ligada a sessão não compõe nada na CPU: a GPU lê o documento, a vista e o traço em curso daqui. */
    void setGpu(bool on) {
        if (on == gpu_) return;
        gpu_ = on;
        vrend_.reset();
        livePatched_ = false;
        liveOn_ = false;
        liveDirty_ = strokeActive_ && (tool == Tool::Pen || tool == Tool::Eraser);
        screenInvalid_ = true;
        if (gpu_) { screen_.clear(); screen_.shrink_to_fit(); }
        else if (vw_ > 0) { screen_.assign(static_cast<size_t>(vw_) * vh_ * 4, 255); makeViewRenderer(); }
    }
    bool gpu() const { return gpu_; }
    /** Sobe quando algum desenho ou a estrutura do documento muda (a interface refaz as miniaturas). */
    uint64_t revision() const { return revision_; }
    /** Sobe quando um desenho muda sem ser por traços acrescentados no fim (há que o repintar do princípio). */
    uint32_t rewriteCount(int64_t id) const {
        const auto it = rewrites_.find(id);
        return it == rewrites_.end() ? 0u : it->second;
    }
    /** O traço em curso (nulo se não há) e o desenho onde está; [liveSerial] sobe a cada mudança. */
    const dpaint::Item* liveItem() const { return liveOn_ ? &live_ : nullptr; }
    int64_t liveDrawing() const { return drawing_; }
    uint64_t liveSerial() const { return liveSerial_; }
    /** Muda quando começa outro traço. */
    uint64_t liveStroke() const { return liveStroke_; }

    bool strokeActive() const { return strokeActive_; }
    /** Há dois dedos a mexer na vista. */
    bool navigating() const { return navigating_; }

    /** Zoom e rotação com dois dedos que não vieram por [pointer] (um deles começou num botão da interface). */
    void beginNavigation(int idA, float ax, float ay, int idB, float bx, float by, int64_t tMs) {
        if (!P_) return;
        onCancel();
        ptrs_[idA] = Ptr{ax, ay, 0.f, tMs};
        ptrs_[idB] = Ptr{bx, by, 0.f, tMs};
        navigating_ = true;
        ignoreSingle_ = true;
        initNav();
    }
    bool dirty() const { return dirty_; }

private:
    struct Ptr { float x, y, p; int64_t t; };

    /** Só marca o que mudou; devolve o ecrã todo se há que desenhar. */
    canvas::Rect renderGpu() {
        if (!P_ || vw_ < 1) return canvas::Rect{};
        if (liveDirty_) {
            liveDirty_ = false;
            liveOn_ = false;
            if (strokeActive_) {
                buildPoints();
                liveOn_ = dpaint::inkItem(cur_, true, &live_, /*live=*/true);
            }
            ++liveSerial_;
            screenInvalid_ = true;
        }
        const bool ghosts = onion && !playing_;
        const uint64_t onionKey = ghosts ? 1u + static_cast<uint64_t>(onionBefore) * 8 + static_cast<uint64_t>(onionAfter) : 0u;
        const bool changed = screenInvalid_ || view_ != painted_ || frame_ != paintedFrame_ || revision_ != paintedRevision_ || onionKey != paintedOnion_;
        painted_ = view_;
        paintedFrame_ = frame_;
        paintedRevision_ = revision_;
        paintedOnion_ = onionKey;
        screenInvalid_ = false;
        return changed ? canvas::Rect{0, 0, vw_, vh_} : canvas::Rect{};
    }

    void touched() { dirty_ = true; ++revision_; }

    void start(int w, int h, int fps) {
        static uint64_t opened = 0;
        projectSerial_ = ++opened;
        W_ = w; H_ = h; fps_ = std::max(1, fps);
        rend_ = std::make_unique<dpaint::DocRenderer>(P_.get(), W_, H_);
        wire();
        frame_ = 0;
        layer_ = 0;
        fading_ = -1;
        refusing_ = refused_ = false;
        origin_.clear();
        playing_ = false;
        strokeActive_ = false;
        dirty_ = false;
        makeViewRenderer();
        screenInvalid_ = true;
        if (vw_ > 0) fitView();
    }

    void makeViewRenderer() {
        if (!P_ || vw_ < 1 || gpu_) return;
        vrend_ = std::make_unique<dpaint::DocRenderer>(P_.get(), vw_, vh_, size_t{192} << 20, &painted_);
        painted_ = view_;
        livePatched_ = false;
    }

    void wire() {
        if (!ed_) return;
        ed_->onDrawingChanged = [this](int64_t id) {
            ++versions_[id];
            ++rewrites_[id];
            ++revision_;
            if (rend_) rend_->drawingChanged(id);
            if (vrend_) vrend_->drawingChanged(id);
        };
        ed_->onStrokesAppended = [this](int64_t id, size_t first, size_t count) {
            ++versions_[id];
            ++revision_;
            if (rend_) rend_->strokesAppended(id, first, count);
            if (vrend_) vrend_->strokesAppended(id, first, count);
        };
        ed_->onStrokesTruncated = [this](int64_t id, size_t n) {
            ++versions_[id];
            ++rewrites_[id];
            ++revision_;
            if (rend_) rend_->strokesTruncated(id, n);
            if (vrend_) vrend_->strokesTruncated(id, n);
        };
    }

    bool editable(int l) const { return P_ && !strokeActive_ && l >= 0 && l < layerCount(); }
    bool hidden() const { return layer_ < layerCount() && layer_ >= 0 && !P_->doc.layers[static_cast<size_t>(layer_)].visible; }
    /** O próximo nome livre da mesma família: "Camada 1" dá "Camada 3" se já há a 2; "Linha" dá "Linha 2". Sem repetidos, fica o pedido. */
    std::string freeName(const std::string& like) const {
        auto taken = [&](const std::string& n) {
            for (const pdoc::Layer& l : P_->doc.layers) if (l.name == n) return true;
            return false;
        };
        if (!taken(like)) return like;
        size_t end = like.find_last_not_of("0123456789");
        const bool numbered = end != std::string::npos && end + 1 < like.size() && like[end] == ' ';
        const std::string stem = numbered ? like.substr(0, end) : like;
        for (int n = 2;; ++n) if (!taken(stem + " " + std::to_string(n))) return stem + " " + std::to_string(n);
    }

    int topDrawingLayer() const {
        for (int i = layerCount() - 1; i >= 0; --i)
            if (P_->doc.layers[static_cast<size_t>(i)].kind == 0) return i;
        return std::max(0, layerCount() - 1);
    }

    bool step(bool (dedit::Editor::*fn)()) {
        if (!ed_ || strokeActive_) return false;
        endOpacity(true);
        const int64_t active = layerId();
        std::vector<int64_t> were;
        for (const pdoc::Layer& l : P_->doc.layers) were.push_back(l.id);
        const bool ok = (ed_.get()->*fn)();
        if (ok) {
            frame_ = std::max(0, std::min(frame_, length() - 1));
            // a camada ativa é a mesma, esteja onde estiver; uma que apareceu (voltou de apagada, ou refez-se) passa a ser a ativa
            int at = indexOfLayer(active);
            for (int i = 0; i < layerCount(); ++i)
                if (P_->doc.layers[static_cast<size_t>(i)].kind == 0 && std::find(were.begin(), were.end(), layerId(i)) == were.end()) at = i;
            // a que era ativa deixou de existir: a que ficou no lugar dela, ou a de baixo se era uma cópia por cima
            if (at < 0) at = indexOfLayer(origin_.count(active) ? origin_[active] : -1);
            layer_ = std::max(0, std::min(at >= 0 ? at : layer_, layerCount() - 1));
            touched();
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
            touched();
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
            if ((tool == Tool::Pen || tool == Tool::Eraser) && snapped_.kind) pullShape(x, y);
            else if (tool == Tool::Pen || tool == Tool::Eraser) {
                if (std::hypot(x - restX_, y - restY_) > kRestPx) { restX_ = x; restY_ = y; restT_ = t; restTried_ = false; }
                follow(x, y, p, t);
            }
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
        if (refusing_ && !ignoreSingle_) refused_ = true;  // um dedo só: queria desenhar, não mexer a vista
        refusing_ = false;
        if (strokeActive_ && id == strokeId_ && !ignoreSingle_) {
            float cx, cy;
            screenToSheet(x, y, &cx, &cy);
            if ((tool == Tool::Pen || tool == Tool::Eraser) && !snapped_.kind) {
                follow(x, y, p, t);
                // a corda junta-se ao dedo por uma curva
                const std::vector<float> tail = ink::rope::finish(rope_, x, y, ropePx());
                if (brushspec::isPen(cur_.brush.c_str())) addPenTail(tail, p, t);
                else for (size_t i = 0; i + 1 < tail.size(); i += 2) addScreenPoint(tail[i], tail[i + 1], p, t);
            }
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
        refusing_ = false;
    }

    // ---------- ferramentas ----------
    void beginTool(int id, float x, float y, float p, int64_t t) {
        if (hidden()) { refusing_ = true; return; }  // não se desenha às cegas
        drawing_ = currentDrawing();
        if (drawing_ < 0) return;
        strokeId_ = id;
        strokeActive_ = true;
        ++liveStroke_;
        downX_ = x; downY_ = y;
        bucketMoved_ = false;
        float cx, cy;
        screenToSheet(x, y, &cx, &cy);
        if (tool == Tool::Pen || tool == Tool::Eraser) {
            cur_ = pdoc::Stroke{};
            const bool rubber = tool == Tool::Eraser;
            const float strength = std::min(1.f, std::max(0.f, rubber ? eraserOpacity : opacity)) * static_cast<float>(color >> 24);
            cur_.color = (color & 0xFFFFFFu) | (static_cast<uint32_t>(std::lround(strength)) << 24);
            cur_.width = rubber ? eraserWidth : width;
            cur_.taper = rubber ? eraserTaper : taper;
            cur_.hardness = rubber ? eraserHardness : hardness;
            cur_.brush = rubber ? eraserBrush : brush.empty() ? std::string(brushspec::kPen) : brush;
            cur_.erase = rubber;
            t0_ = t;
            base_ = P_->doc.drawings[drawing_].strokes.size();
            livePatched_ = false;
            raw_.clear();
            snapped_ = snap::Shape{};
            restX_ = x; restY_ = y; restT_ = t; restTried_ = false;
            ink::rope::start(rope_, x, y);
            addScreenPoint(x, y, p, t);
        } else if (tool == Tool::EraseStroke) {
            path_.clear();
            path_.push_back(cx); path_.push_back(cy);
        }
    }

    // ---------- desenhar e segurar ----------
    static constexpr float kRestPx = 10.f, kPullPx = 8.f;
    static constexpr int64_t kRestMs = 550;

    /** Com a caneta parada no fim do traço, troca-o pela forma que parece ser. */
    void holdStill(int64_t t) {
        if (!snapShapes || !strokeActive_ || tool != Tool::Pen || snapped_.kind || restTried_ || ptrs_.size() != 1 || t - restT_ < kRestMs) return;
        restTried_ = true;
        const catalog::Preset* p = library::preset(brush.c_str());
        if (p && tip::physical(p->tip)) return;  // numa nuvem ou num fogo, parar é só parar
        std::vector<snap::V> hand;
        float walked = 0.f;
        for (size_t i = 0; i + 3 < raw_.size(); i += 4) {
            hand.push_back({raw_[i], raw_[i + 1]});
            if (i) walked += std::hypot(raw_[i] - raw_[i - 4], raw_[i + 1] - raw_[i - 3]);
        }
        if (walked * view_.scale < 60.f) return;  // um ponto ou um risquinho
        snapped_ = snap::recognize(hand);
        if (!snapped_.kind) return;
        // a mesma força do princípio ao fim: a do meio do traço da mão
        std::vector<float> force;
        for (size_t i = 2; i < raw_.size(); i += 4) force.push_back(raw_[i]);
        std::nth_element(force.begin(), force.begin() + static_cast<std::ptrdiff_t>(force.size() / 2), force.end());
        snapForce_ = force[force.size() / 2];
        snapMs_ = std::max(200.f, raw_[raw_.size() - 1] - static_cast<float>(kRestMs));
        const Ptr& at = ptrs_.begin()->second;
        restX_ = at.x; restY_ = at.y;
        if (snapped_.closed()) cur_.taper = 0.f;  // o princípio e o fim juntam-se
        setShape(snapped_.outline);
    }
    /** A arrastar sem levantar, a reta e o arco seguem o dedo pela ponta; as outras rodam e crescem à volta do centro. */
    void pullShape(float x, float y) {
        const float dx = x - restX_, dy = y - restY_, d = std::hypot(dx, dy);
        const float k = d > kPullPx ? 1.f - kPullPx / d : 0.f;  // a folga: o tremor não mexe na forma
        float ax, ay, bx, by;
        screenToSheet(restX_, restY_, &ax, &ay);
        screenToSheet(restX_ + dx * k, restY_ + dy * k, &bx, &by);
        const snap::V from = snapped_.closed() ? snap::V{ax, ay} : snapped_.outline.back();
        setShape(snap::pulled(snapped_, from, from + snap::V{bx - ax, by - ay}));
    }
    void setShape(const std::vector<snap::V>& line) {
        float total = 0.f, at = 0.f;
        for (size_t i = 1; i < line.size(); ++i) total += snap::len(line[i] - line[i - 1]);
        raw_.clear();
        for (size_t i = 0; i < line.size(); ++i) {  // sempre à mesma velocidade
            if (i) at += snap::len(line[i] - line[i - 1]);
            const float ms = snapMs_ * at / std::max(1e-6f, total);
            for (const float v : {line[i].x, line[i].y, snapForce_, ms}) raw_.push_back(v);
        }
        liveDirty_ = true;
    }

    float ropePx() const { return std::max(0.f, std::min(1.f, stabilizer)) * 40.f; }

    void follow(float x, float y, float p, int64_t t) {
        ink::rope::next(rope_, x, y, ropePx());
        addScreenPoint(rope_[0], rope_[1], p, t);
    }

    /**
     * O fim da corda, com os tempos da velocidade que o dedo levava ao levantar. Todos no mesmo instante, a caneta natural lia-o
     * como um golpe rápido e afiava a ponta mesmo num traço acabado devagar.
     */
    void addPenTail(const std::vector<float>& tail, float p, int64_t t) {
        constexpr float kWindowMs = 80.f;
        const float now = static_cast<float>(t - t0_);
        float walked = 0.f;  // o que a ponta andou nos últimos kWindowMs, em unidades da folha
        for (size_t n = raw_.size(); n >= 8 && now - raw_[n - 5] < kWindowMs; n -= 4)
            walked += std::hypot(raw_[n - 4] - raw_[n - 8], raw_[n - 3] - raw_[n - 7]);
        const float speed = std::max(0.05f, walked / kWindowMs);  // unidades da folha por ms
        float at = now;
        for (size_t i = 0; i + 1 < tail.size(); i += 2) {
            float cx, cy;
            screenToSheet(tail[i], tail[i + 1], &cx, &cy);
            const size_t n = raw_.size();
            if (n >= 4) at = std::max(at, raw_[n - 1]) + std::max(1.f, std::hypot(cx - raw_[n - 4], cy - raw_[n - 3]) / speed);
            addScreenPoint(tail[i], tail[i + 1], p, t0_ + static_cast<int64_t>(at));
        }
    }

    void addScreenPoint(float x, float y, float p, int64_t t) {
        if (!strokeActive_) return;
        float cx, cy;
        screenToSheet(x, y, &cx, &cy);
        const size_t n = raw_.size();
        // distância mínima medida no ecrã: com zoom não se perde detalhe
        if (n >= 4 && std::hypot(cx - raw_[n - 4], cy - raw_[n - 3]) * view_.scale < 0.4f) return;
        float ms = static_cast<float>(t - t0_);
        if (n >= 4 && ms <= raw_[n - 1]) ms = raw_[n - 1] + 1.f;
        raw_.push_back(cx);
        raw_.push_back(cy);
        raw_.push_back(p > 0.f ? std::min(1.f, p) : 0.6f);
        raw_.push_back(ms);
        liveDirty_ = true;  // pinta-se uma vez por imagem do ecrã, não por amostra
    }

    /**
     * Pontos do traço: os mesmos durante o desenho e no fim. Só a média móvel: a curva entre pontos já é feita pelo
     * contorno (Catmull-Rom), por isso não se multiplicam pontos (ficheiro 4x menor, mesma forma).
     */
    void buildPoints() {
        const float a = std::max(0.f, std::min(1.f, smoothing));
        const int radius = snapped_.kind ? 0 : static_cast<int>(std::lround(a * 4.f));  // uma forma já vem lisa, e os cantos ficam
        const std::vector<float> s = radius > 0 && raw_.size() >= 12 ? smooth::movingAverage(raw_, radius) : raw_;
        cur_.pts.resize(s.size() / 4);
        for (size_t i = 0; i < cur_.pts.size(); ++i) {
            cur_.pts[i].x = s[4 * i]; cur_.pts[i].y = s[4 * i + 1]; cur_.pts[i].p = s[4 * i + 2]; cur_.pts[i].t = s[4 * i + 3];
        }
    }

    /** Pinta o traço em curso (sem ponta final) por cima do desenho em cache. */
    void paintLive() {
        dropLive();
        if (!strokeActive_) return;
        if (!vrend_) return;
        buildPoints();
        dpaint::Item it;
        if (!dpaint::inkItem(cur_, true, &it, /*live=*/true)) return;
        livePatched_ = vrend_->compositor().patchDrawing(drawing_, base_, [&](canvas::Layer& L) { dpaint::paintItem(L, it, &painted_); });
    }

    void dropLive() {
        if (liveOn_) { liveOn_ = false; ++liveSerial_; screenInvalid_ = true; }
        if (!vrend_) return;
        if (livePatched_) { vrend_->strokesTruncated(drawing_, base_); livePatched_ = false; }
    }

    void cancelStroke() {
        if (!strokeActive_) return;
        if (tool == Tool::Pen || tool == Tool::Eraser) dropLive();
        strokeActive_ = false;
        liveDirty_ = false;
        cur_ = pdoc::Stroke{};
        raw_.clear();
        path_.clear();
    }

    void endTool(float x, float y) {
        strokeActive_ = false;
        if (tool == Tool::Pen || tool == Tool::Eraser) {
            dropLive();
            liveDirty_ = false;
            buildPoints();
            raw_.clear();
            if (!cur_.pts.empty()) {
                if (ed_->addStroke(drawing_, std::move(cur_))) touched();
            }
            cur_ = pdoc::Stroke{};
        } else if (tool == Tool::Bucket) {
            if (!bucketMoved_) {
                float cx, cy;
                screenToSheet(x, y, &cx, &cy);
                const int sx = static_cast<int>(std::floor(cx)), sy = static_cast<int>(std::floor(cy));
                if (sx >= 0 && sy >= 0 && sx < W_ && sy < H_ && dfill::bucket(*ed_, *P_, drawing_, W_, H_, sx, sy, color)) touched();
            }
        } else if (tool == Tool::EraseStroke) {
            if (!path_.empty() && derase::eraseWhole(*ed_, *P_, drawing_, path_.data(), path_.size() / 2, std::max(2.f, width * 0.5f)) > 0) touched();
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
        navRaw0_ = unsnapAngle(nav0_.angle);
    }

    // Encaixe na vertical sem saltos: até kSnap a folha fica direita e daí até 2·kSnap o ângulo recupera o atraso.
    static constexpr float kSnap = 0.035f;
    static float snapAngle(float a) {
        const float m = std::fabs(a);
        return m < 2.f * kSnap ? std::copysign(std::max(0.f, m - kSnap) * 2.f, a) : a;
    }
    static float unsnapAngle(float a) {
        const float m = std::fabs(a);
        return m > 0.f && m < 2.f * kSnap ? std::copysign(m * 0.5f + kSnap, a) : a;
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
            v.angle = snapAngle(navRaw0_ + da);
        }
        const float c = std::cos(v.angle), s = std::sin(v.angle);
        v.ox = cxs - v.scale * (c * navSx_ - s * navSy_);
        v.oy = cys - v.scale * (s * navSx_ + c * navSy_);
        view_ = v;
        screenInvalid_ = true;
    }

    // ---------- ecrã: a imagem composta, recortada à folha ----------
    void drawScreen(const canvas::Rect& r) {
        const int rows = r.y1 - r.y0;
        if (static_cast<long>(r.x1 - r.x0) * rows < 120000) { drawRows(r, r.y0, r.y1); return; }
        constexpr int kBand = 32;
        pool::parallelFor(static_cast<size_t>((rows + kBand - 1) / kBand), [&](size_t i) {
            const int a = r.y0 + static_cast<int>(i) * kBand;
            drawRows(r, a, std::min(r.y1, a + kBand));
        });
    }

    void drawRows(const canvas::Rect& r, int ya, int yb) {
        const ViewState& v = view_;
        const float c = std::cos(v.angle), s = std::sin(v.angle);
        const uint8_t* img = vrend_->pixels().data();
        const float W = static_cast<float>(W_), H = static_cast<float>(H_);
        // sem rotação, o miolo de cada linha (todo dentro da folha) copia-se de uma vez
        int fx0 = r.x0, fx1 = r.x0;
        if (v.angle == 0.f) {
            fx0 = std::max(r.x0, static_cast<int>(std::ceil(v.ox)));
            fx1 = std::max(fx0, std::min(r.x1, static_cast<int>(std::floor(v.ox + W * v.scale))));
        }
        for (int y = ya; y < yb; ++y) {
            uint8_t* row = &screen_[static_cast<size_t>(y) * vw_ * 4];
            const uint8_t* src = img + static_cast<size_t>(y) * vw_ * 4;
            const bool whole = fx1 > fx0 && y >= v.oy && y + 1 <= v.oy + H * v.scale;
            if (whole) std::memcpy(row + static_cast<size_t>(fx0) * 4, src + static_cast<size_t>(fx0) * 4, static_cast<size_t>(fx1 - fx0) * 4);
            for (int x = r.x0; x < r.x1; ++x) {
                if (whole && x == fx0) { x = fx1 - 1; continue; }
                const float dx = (x + 0.5f - v.ox) / v.scale, dy = (y + 0.5f - v.oy) / v.scale;
                const float cx = c * dx + s * dy, cy = -s * dx + c * dy;
                // cobertura da folha neste píxel (a borda da folha também sem serrilhado)
                const float a = std::min(1.f, std::max(0.f, std::min(cx, W - cx) * v.scale + 0.5f)) * std::min(1.f, std::max(0.f, std::min(cy, H - cy) * v.scale + 0.5f));
                uint8_t* d = row + static_cast<size_t>(x) * 4;
                const uint8_t* q = src + static_cast<size_t>(x) * 4;
                for (int k = 0; k < 3; ++k) d[k] = a >= 1.f ? q[k] : static_cast<uint8_t>(outside[k] + (q[k] - outside[k]) * a + 0.5f);
                d[3] = 255;
            }
        }
    }

    std::unique_ptr<pstore::Project> P_;
    std::unique_ptr<dedit::Editor> ed_;
    std::unique_ptr<dpaint::DocRenderer> rend_;
    std::string err_;
    int W_ = 0, H_ = 0, fps_ = 12;
    int64_t fading_ = -1;       // camada cuja opacidade se está a arrastar
    int32_t fadedFrom_ = 100;
    bool refusing_ = false, refused_ = false;
    std::map<int64_t, int64_t> origin_;  // cópia -> camada de onde veio
    int frame_ = 0, layer_ = 0;
    bool playing_ = false;
    int64_t playStartMs_ = 0;
    int playStartFrame_ = 0;
    bool dirty_ = false;
    int64_t lastSaveMs_ = 0;

    int vw_ = 0, vh_ = 0;
    ViewState view_;
    std::vector<uint8_t> screen_;
    std::map<int64_t, uint32_t> versions_;
    std::unique_ptr<dpaint::DocRenderer> vrend_;  // composição à resolução do ecrã
    ViewState painted_;                           // vista com que [vrend_] pintou
    std::vector<float> raw_;                      // pontos do traço em curso (x, y, pressão, ms)
    float rope_[4] = {0, 0, 0, 0};
    bool liveDirty_ = false;
    bool screenInvalid_ = true;

    bool gpu_ = false, liveOn_ = false;
    dpaint::Item live_;
    snap::Shape snapped_;  // a forma em que o traço em curso se tornou (kind = 0: ainda é o da mão)
    float restX_ = 0, restY_ = 0, snapForce_ = 1, snapMs_ = 0;  // onde a caneta parou
    int64_t restT_ = 0;
    bool restTried_ = false;
    uint64_t projectSerial_ = 0, liveSerial_ = 0, liveStroke_ = 0, revision_ = 0, paintedRevision_ = 0, paintedOnion_ = 0;
    int paintedFrame_ = -1;
    std::map<int64_t, uint32_t> rewrites_;

    gesture::Recognizer rec_;
    std::map<int, Ptr> ptrs_;
    float navRaw0_ = 0.f;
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
