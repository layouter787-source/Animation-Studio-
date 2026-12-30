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
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "studio_lang.hpp"
#include "studio_backdrop.hpp"
#include "studio_intake.hpp"
#include "studio_dedit.hpp"
#include "studio_derase.hpp"
#include "studio_dlasso.hpp"
#include "studio_wand.hpp"
#include "studio_pick.hpp"
#include "studio_snap.hpp"
#include "studio_dfill.hpp"
#include "studio_dpaint.hpp"
#include "studio_dthumb.hpp"
#include "studio_field.hpp"
#include "studio_gesture.hpp"
#include "studio_lips.hpp"
#include "studio_midway.hpp"
#include "studio_pstore.hpp"
#include "studio_rescue.hpp"
#include "studio_smooth.hpp"
#include "studio_stage.hpp"
#include "studio_take.hpp"
#include "studio_xform.hpp"

namespace studio::app {

enum class Tool : int { Pen = 0, Eraser = 1, Bucket = 2, EraseStroke = 3, Lasso = 4, Move = 5 };  // Move: o dedo durante [Session::moving]; nunca se escolhe
enum PointerAction : int { Down = 0, Move = 1, Up = 2, Cancel = 3 };

/** O papel no ecrã: o que está fora dele leva a cor de fora. */
struct Paper { Xform view; float w = 0.f, h = 0.f; };

/** O que o laço tem na mão enquanto o dedo o mexe: esses traços veem-se mudados por [move]; o documento só muda ao largar. */
struct Lifted {
    int64_t drawing = -1;
    std::vector<size_t> strokes;
    Xform move;
};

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
    tune::Ref penTune, eraserTune;  // a afinação do pincel e da borracha (studio_tune.hpp); vazia = tal como são
    int drawMode = 0;               // 0 normal, 1 só dentro do que já está pintado, 2 por trás
    float stabilizer = 0.25f; // corda: a ponta segue o dedo puxada por 40 px * valor (tira o tremor)
    bool snapShapes = true;   // segurar no fim do traço vira a forma que parece ser (studio_snap.hpp)
    float smoothing = 0.4f;   // alisamento dos pontos, igual durante o desenho e no fim
    film::Backdrop backdrop;  // o 3D do filme, por trás da folha
    bool onion = true;        // frames vizinhos transparentes (nunca durante a reprodução nem na exportação)
    int onionBefore = 1, onionAfter = 1;  // 0 a 3 de cada lado
    bool rotationEnabled = true;
    uint8_t outside[3] = {39, 42, 47};  // cor fora da folha
    float minScale = 0.05f, maxScale = 40.f;
    float dp = 2.f;           // píxeis por dp: o tamanho das pegas do laço e a folga do dedo

    // ---------- projeto ----------
    /** [extra]: mais dados do projeto (id, nome, quando nasceu). */
    bool create(const std::string& path, int w, int h, int fps, const std::map<std::string, std::string>& extra = {}, bool puppet = false) {
        close();
        P_ = std::make_unique<pstore::Project>();
        if (!P_->create(path)) { err_ = P_->err; P_.reset(); return false; }
        P_->setMeta("w", std::to_string(w));
        P_->setMeta("h", std::to_string(h));
        P_->setMeta("fps", std::to_string(fps));
        for (const auto& kv : extra) P_->setMeta(kv.first, kv.second);
        ed_ = std::make_unique<dedit::Editor>(P_.get());
        wire();
        ed_->addLayer(0, tr("Cenário 1"), 1);
        ed_->addLayer(1, tr("Camada 1"), 0);
        P_->doc.puppet = puppet;
        ed_->clearHistory();
        P_->setScene(0, 0, P_->doc.nextId);
        if (!P_->commit().ok) { err_ = tr("não foi possível gravar"); P_.reset(); ed_.reset(); return false; }
        P_->protect();
        start(w, h, fps);
        layer_ = topDrawingLayer();
        return true;
    }

    /** Abre um projeto. Se o ficheiro não abrir, ou abrir com falhas, recupera-o antes ([rescued] diz como correu). */
    bool open(const std::string& path, const std::map<std::string, std::string>& known = {}) {
        close();
        rescued_ = {};
        safety::keeper().settle(path);
        P_ = std::make_unique<pstore::Project>();
        bool ok = P_->open(path);
        if (!ok || P_->badRecords() || P_->missingDrawings() || rescue::copyIsAhead(path, P_->journal().index())) {
            err_ = P_->err;
            P_ = std::make_unique<pstore::Project>();
            rescued_ = rescue::recover(path, known);
            ok = (rescued_.ok || ok) && P_->open(path);
        }
        if (!ok) { P_.reset(); return false; }
        P_->protect();
        auto geti = [&](const char* k, int d) {
            auto it = P_->doc.meta.find(k);
            if (it == P_->doc.meta.end()) return d;
            const int v = std::atoi(it->second.c_str());
            return v > 0 ? v : d;
        };
        ed_ = std::make_unique<dedit::Editor>(P_.get());
        wire();
        if (P_->doc.layers.empty()) { ed_->addLayer(0, tr("Camada 1"), 0); ed_->clearHistory(); }
        start(geti("w", 1920), geti("h", 1080), geti("fps", 12));
        frame_ = std::max(0, std::min(P_->doc.currentFrame, length() - 1));
        layer_ = topDrawingLayer();
        return true;
    }

    /** Grava o que mudou (incremental). Com [sync] só volta com tudo no disco; sem ele quem espera é outro fio. */
    bool save(bool sync = true) {
        if (!P_) return false;
        P_->setScene(frame_, soundFrom_ ? sceneFrom_ : P_->doc.sceneLength, P_->doc.nextId);
        if (!P_->commit(sync).ok) { unsaved_ = true; return false; }
        dirty_ = unsaved_ = false;
        return true;
    }
    /** A última gravação falhou (falta de espaço, quase sempre). O que se fez continua em memória e volta-se a tentar. */
    bool unsaved() const { return unsaved_; }
    /** Como correu a recuperação, se o último [open] precisou dela. */
    const rescue::Report& rescued() const { return rescued_; }

    void close() {
        endBetween();
        const bool kept = P_ && !strokeActive_ && save();
        rend_.reset();
        vrend_.reset();
        ed_.reset();
        kept_.clear();
        keepMore = nullptr;
        film_.clear();
        stage_.close();
        soundFrom_.reset();
        pour_.clear(); pouring_ = false;
        if (kept) P_->lighten();
        P_.reset();
        strokeActive_ = opened_ = false;
        copy_ = {-1, -1};
        liveOn_ = false;
        versions_.clear();
        rewrites_.clear();
        ++revision_;
        screenInvalid_ = true;
        ptrs_.clear();
    }

    bool isOpen() const { return P_ != nullptr; }
    /** O balde ainda está a ler a folha, um bocadinho em cada imagem. */
    bool pouring() const { return pouring_; }
    const std::string& error() const { return err_; }
    int sheetW() const { return W_; }
    int sheetH() const { return H_; }
    /** O quadro do vídeo dentro da folha, e se as guias se veem (studio_field.hpp). */
    const field::Field& field() const { return field_; }
    void showGuides(bool on) {
        if (!P_ || field_.shown == on) return;
        field_.shown = on;
        P_->setMeta("guides", on ? "1" : "0");
        dirty_ = true;
        screenInvalid_ = true;
    }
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

    // ---------- as animações do projeto ----------
    /** Abre a animação [n]; a que estava aberta fica à espera, com o seu histórico. */
    bool openAnimation(int64_t n) {
        if (!P_ || strokeActive_ || !P_->doc.animation(n)) return false;
        if (n == P_->doc.number) return true;
        if (playing_) play(false, 0);
        endOpacity(true);
        endTracks(true);
        endMoving();
        unpick();
        P_->doc.currentFrame = frame_;
        kept_[P_->doc.number] = Kept{std::move(ed_), std::move(picks_), std::move(origin_), layer_, ++keptAt_};
        P_->doc.swapTo(n);
        picks_.clear();
        origin_.clear();
        layer_ = -1;
        if (const auto k = kept_.find(n); k != kept_.end()) {
            ed_ = std::move(k->second.editor);
            picks_ = std::move(k->second.picks);
            origin_ = std::move(k->second.origin);
            layer_ = k->second.layer;
            kept_.erase(k);
        } else {
            ed_ = std::make_unique<dedit::Editor>(P_.get());
        }
        while (kept_.size() > kKept) kept_.erase(std::min_element(kept_.begin(), kept_.end(), [](const auto& a, const auto& b) { return a.second.at < b.second.at; }));
        wire();
        if (P_->doc.layers.empty()) { ed_->addLayer(0, tr("Camada 1"), 0); ed_->clearHistory(); }
        if (layer_ < 0 || layer_ >= layerCount()) layer_ = topDrawingLayer();
        frame_ = std::max(0, std::min(P_->doc.currentFrame, length() - 1));
        boxOf_ = -1;
        refused_ = refusing_ = false;
        rend_ = std::make_unique<dpaint::DocRenderer>(P_.get(), W_, H_);
        makeViewRenderer();
        listen();
        screenInvalid_ = true;
        touched();
        return true;
    }
    /** Uma animação nova, em branco, à espera de se abrir. */
    int64_t newAnimation() { return idle() ? park({}) : -1; }
    /** O mesmo, só com uma camada livre e já com [frames] frames de duração: para se desenhar por cima de um vídeo. */
    int64_t newOverlay(int frames) {
        if (!idle()) return -1;
        const int64_t n = park({});
        for (pdoc::Animation& a : P_->doc.parked) if (a.number == n) {
            for (const int64_t id : a.layers.front().drawingIds) P_->doc.drawings.erase(id);
            a.layers.erase(a.layers.begin());
            a.sceneLength = std::max(1, frames);
        }
        return n;
    }
    /** A fotografia de uma animação parada: em que desenho está, e como assenta na folha. */
    struct Shot {
        int64_t drawing = -1, blob = -1, first = -1;  // [first]: a imagem de antes de se retocar; -1 = é a que se vê
        size_t stroke = 0;
        float w = 0.f, h = 0.f, m[6] = {1.f, 0.f, 0.f, 1.f, 0.f, 0.f};
        Xform place;
        void to(float x, float y, float* a, float* b) const { place.apply(m[0] * x + m[2] * y + m[4], m[1] * x + m[3] * y + m[5], a, b); }
        bool from(float x, float y, float* a, float* b) const {
            float u, v;
            place.invert(x, y, &u, &v);
            const float d = m[0] * m[3] - m[1] * m[2];
            if (std::fabs(d) < 1e-9f) return false;
            u -= m[4]; v -= m[5];
            *a = (m[3] * u - m[2] * v) / d; *b = (m[0] * v - m[1] * u) / d;
            return true;
        }
    };
    /** O desenho com a imagem de antes de se retocar, que vai escondido por baixo de tudo; -1 = nunca se retocou. */
    int64_t firstShot(int64_t animation) const {
        const pdoc::Animation* a = P_ ? P_->doc.animation(animation) : nullptr;
        if (!a || a->layers.empty() || a->layers.front().visible) return -1;
        const int64_t d = a->layers.front().drawingAt(0);
        const auto it = P_->doc.drawings.find(d);
        return it != P_->doc.drawings.end() && it->second.strokes.size() == 1 && it->second.strokes[0].imageBlob >= 0 ? d : -1;
    }
    /** A imagem de cima das que se veem. false = não tem nenhuma. */
    bool shotOf(int64_t animation, Shot* out) {
        const pdoc::Animation* a = P_ ? P_->doc.animation(animation) : nullptr;
        if (!a) return false;
        for (size_t l = a->layers.size(); l-- > 0;) {
            if (!a->layers[l].visible) continue;
            const int64_t d = a->layers[l].drawingAt(0);
            const auto it = P_->doc.drawings.find(d);
            if (it == P_->doc.drawings.end()) continue;
            for (size_t i = it->second.strokes.size(); i-- > 0;) {
                pstore::StrokeOut s;
                if (it->second.strokes[i].imageBlob < 0 || !P_->strokeAt(d, i, &s) || !s.hasImage) continue;
                out->drawing = d; out->stroke = i; out->blob = s.s.imageBlob; out->place = s.s.place;
                out->w = static_cast<float>(s.image.w); out->h = static_cast<float>(s.image.h);
                for (int k = 0; k < 6; ++k) out->m[k] = s.image.m[k];
                if (const int64_t f = firstShot(animation); f >= 0) out->first = P_->doc.drawings.at(f).strokes[0].imageBlob;
                return true;
            }
        }
        return false;
    }
    /** O ficheiro de uma imagem do projeto. */
    std::vector<uint8_t> fileOf(int64_t blob) {
        std::vector<uint8_t> v;
        pimport::ImageBlob im;
        if (!P_ || !P_->openFile(blob, &v) || !pimport::decodeImage(v, &im)) return {};
        return std::move(im.png);
    }
    /** A mesma animação com a imagem [was] trocada por outra ([file], de [w] x [h]). A de antes de se retocar fica guardada, escondida por baixo. -1 = não deu. */
    int64_t reshoot(int64_t animation, const Shot& was, const std::vector<uint8_t>& file, int w, int h, png::Image* opened) {
        const pdoc::Animation* from = P_ && idle() ? P_->doc.animation(animation) : nullptr;
        if (!from || file.empty() || w < 1 || h < 1) return -1;
        pdoc::Doc& doc = P_->doc;
        pdoc::Animation a = *from;
        a.number = doc.nextId++;
        const float u = was.w / static_cast<float>(w), v = was.h / static_cast<float>(h);
        const float img[8] = {static_cast<float>(w), static_cast<float>(h), was.m[0] * u, was.m[1] * u, was.m[2] * v, was.m[3] * v, was.m[4], was.m[5]};
        pstore::StrokeIn in;
        in.png = file.data(); in.pngLen = file.size(); in.img = img;
        pdoc::Stroke fresh;
        P_->makeStroke(in, &fresh);
        fresh.place = was.place;
        if (gpu_ && opened && !opened->rgba.empty()) photo::opener().put({projectSerial_, fresh.imageBlob}, std::move(*opened));
        const auto keep = [&](std::vector<pdoc::Stroke> strokes) {
            pdoc::Drawing d;
            d.id = doc.nextId++;
            d.strokes = std::move(strokes);
            for (pdoc::Stroke& s : d.strokes) s.uid = 0;
            P_->touchDrawing(d.id);
            const int64_t id = d.id;
            doc.drawings[id] = std::move(d);
            return id;
        };
        const auto old = doc.drawings.find(was.drawing);
        if (old == doc.drawings.end() || was.stroke >= old->second.strokes.size()) return -1;
        const pdoc::Stroke before = old->second.strokes[was.stroke];
        for (pdoc::Layer& l : a.layers) {
            std::map<int64_t, int64_t> now;
            for (int64_t& id : l.drawingIds) {
                std::vector<pdoc::Stroke> s = doc.drawings.count(id) ? doc.drawings.at(id).strokes : std::vector<pdoc::Stroke>{};
                if (id == was.drawing) s[was.stroke] = fresh;
                const int64_t n = keep(std::move(s));
                now[id] = n;
                id = n;
            }
            for (int64_t& id : l.frames) if (now.count(id)) id = now[id];
        }
        if (firstShot(animation) < 0) {
            pdoc::Layer l;
            l.id = doc.nextId++;
            l.name = tr("Original");
            l.tail = pdoc::TailHold;
            l.visible = false;
            l.frames = l.drawingIds = {keep({before})};
            a.layers.insert(a.layers.begin(), std::move(l));
        }
        doc.parked.push_back(std::move(a));
        touched();
        return doc.parked.back().number;
    }
    /** Deita fora as animações guardadas que não estão em [used]. */
    void sweep(const std::set<int64_t>& used) {
        if (!P_ || !idle()) return;
        pdoc::Doc& doc = P_->doc;
        const size_t had = doc.parked.size();
        doc.parked.erase(std::remove_if(doc.parked.begin(), doc.parked.end(), [&](const pdoc::Animation& a) {
            if (used.count(a.number)) return false;
            for (const pdoc::Layer& l : a.layers) for (const int64_t id : l.drawingIds) doc.drawings.erase(id);
            return true;
        }), doc.parked.end());
        if (doc.parked.size() != had) touched();
    }
    /** A imagem em que se está a mexer com o dedo: a placa gráfica mostra-a em vez da que está guardada, e só recebe o bocado que mudou. */
    struct Live {
        int64_t blob = -1;
        const png::Image* image = nullptr;
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0;  // o que mudou e ainda não se mostrou
        void add(int a0, int b0, int a1, int b1) {
            if (a1 <= a0 || b1 <= b0) return;
            if (x1 <= x0) { x0 = a0; y0 = b0; x1 = a1; y1 = b1; return; }
            x0 = std::min(x0, a0); y0 = std::min(y0, b0); x1 = std::max(x1, a1); y1 = std::max(y1, b1);
        }
    } live;
    /** Refaz o que se ouve: o som da animação e, por cima de um vídeo, o dele. */
    void listen() { if (P_) stage_.changed(*P_, backdrop.songs(P_->doc, fps_)); }
    /** As imagens que se importaram ([addImage]) passam a ser uma animação cada uma, com uma camada livre por cima para se desenhar. */
    std::vector<int64_t> endPictures() {
        std::vector<dedit::Editor::Film> film = std::move(film_);
        film_.clear();
        std::vector<int64_t> made;
        if (idle()) for (dedit::Editor::Film& f : film) made.push_back(park(std::move(f.strokes)));
        return made;
    }
    /** O filme mudou ([bytes]: studio_film.hpp; [blobs]: os ficheiros de que precisa). */
    void keepFilm(std::vector<uint8_t> bytes, std::vector<int64_t> blobs) {
        if (!P_ || (bytes == P_->doc.film && blobs == P_->doc.filmBlobs)) return;
        P_->doc.film = std::move(bytes);
        P_->doc.filmBlobs = std::move(blobs);
        touched();
    }
    /** Mais ficheiros guardados que ainda fazem falta (o histórico do filme). */
    std::function<void(std::set<uint64_t>&)> keepMore;

    // ---------- quadros e camadas ----------
    int frame() const { return frame_; }
    int length() const { return P_ ? P_->doc.length() : 1; }
    int layer() const { return layer_; }
    int layerCount() const { return P_ ? static_cast<int>(P_->doc.layers.size()) : 0; }
    void setFrame(int f) {
        if (!P_ || strokeActive_) return;
        f = std::max(0, std::min(f, moving_ != Moving::Off && !playing_ ? motion::kLastFrame : length() - 1));  // com um keyframe para lá do fim, a animação cresce
        if (f != frame_) { frame_ = f; }
    }
    void setLayer(int l) { if (P_ && !strokeActive_) endMotion(true); if (P_ && !strokeActive_) layer_ = std::max(0, std::min(l, layerCount() - 1)); }

    /** Novo frame vazio na camada atual, logo depois do frame atual; passa a ele. */
    bool addFrame() {
        if (!P_ || strokeActive_) return false;
        if (blocked()) { refused_ = true; return false; }
        const pdoc::Layer& l = P_->doc.layers[static_cast<size_t>(layer_)];
        const int64_t here = localFrame(), round = pdoc::Doc::roundOf(l, frame_);
        ed_->beginGroup();
        if (l.tail == pdoc::TailHold && !l.frames.empty()) ed_->stretchLayer(static_cast<size_t>(layer_), static_cast<size_t>(here) + 1);  // o que durava até aqui fica, e o novo vem a seguir
        const size_t at = std::min(static_cast<size_t>(here) + 1, l.frames.size());
        const bool ok = freshFrame(at) >= 0;
        ed_->endGroup();
        if (!ok) return false;
        goTo(round, static_cast<int64_t>(at));
        touched();
        return true;
    }
    bool duplicateFrame() {
        if (!P_ || strokeActive_ || localFrame() < 0) return false;
        const int64_t here = localFrame(), round = pdoc::Doc::roundOf(P_->doc.layers[static_cast<size_t>(layer_)], frame_);
        if (ed_->duplicateFrame(static_cast<size_t>(layer_), static_cast<size_t>(here)) < 0) return false;
        goTo(round, here + 1);
        touched();
        return true;
    }
    bool removeFrame() {
        if (!P_ || strokeActive_ || localFrame() < 0) return false;
        const pdoc::Layer& l = P_->doc.layers[static_cast<size_t>(layer_)];
        const int64_t here = localFrame(), round = pdoc::Doc::roundOf(l, frame_);
        if (!ed_->removeFrame(static_cast<size_t>(layer_), static_cast<size_t>(here))) return false;
        goTo(round, pdoc::Doc::loops(l) ? std::min(here, static_cast<int64_t>(l.frames.size()) - 1) : here);
        touched();
        return true;
    }
    /** Vários frames da camada ativa, de [from] a [to] (contados dentro dela): copiar ou levar para antes de [at], e apagar. As outras camadas não mudam. */
    bool copyFrames(int from, int to, int at) {
        if (!idle() || from < 0 || to < from || at < 0 || !ed_->copyFrames(static_cast<size_t>(layer_), static_cast<size_t>(from), static_cast<size_t>(to), static_cast<size_t>(at))) return false;
        goTo(0, at);
        touched();
        return true;
    }
    bool moveFrames(int from, int to, int at) {
        if (!idle() || from < 0 || to < from || at < 0 || !ed_->moveFrames(static_cast<size_t>(layer_), static_cast<size_t>(from), static_cast<size_t>(to), static_cast<size_t>(at))) return false;
        goTo(0, at < from ? at : at - (to - from + 1));
        touched();
        return true;
    }
    /** Larga-os (eles, ou uma cópia) na camada [onto], o primeiro no lugar [at] dela; passa a ser a camada ativa (ver [dedit::Editor::dropFrames]). */
    bool dropFrames(int from, int to, int onto, int at, bool copy) {
        if (!idle() || from < 0 || to < from || at < 0 || onto < 0 || onto >= layerCount()) return false;
        const int64_t fell = ed_->dropFrames(static_cast<size_t>(layer_), static_cast<size_t>(from), static_cast<size_t>(to), static_cast<size_t>(onto), static_cast<size_t>(at), copy);
        if (fell < 0) return false;
        setLayer(onto);
        goTo(0, fell);
        touched();
        return true;
    }
    /** Largados aí, empurram os que lá estão (em vez de ficarem no lugar deles)? */
    bool pushes(int from, int to, int onto, int at, bool copy) const {
        return !copy && (onto == layer_ || !dedit::Editor::vacant(P_->doc, P_->doc.layers[static_cast<size_t>(onto)], static_cast<size_t>(at), static_cast<size_t>(to - from + 1)));
    }
    /** Guarda-os para se colarem (também noutra camada). */
    bool keepFrames(int from, int to) {
        if (!P_ || localFrame() < 0) return false;
        const std::vector<int64_t>& f = P_->doc.layers[static_cast<size_t>(layer_)].frames;
        if (from < 0 || to < from || to >= static_cast<int>(f.size())) return false;
        cels_.clear();
        for (int i = from; i <= to; ++i) {
            if (i > from && f[static_cast<size_t>(i)] == f[static_cast<size_t>(i - 1)]) { ++cels_.back().hold; continue; }  // dura vários frames: um desenho só
            const auto d = P_->doc.drawings.find(f[static_cast<size_t>(i)]);
            cels_.push_back({d == P_->doc.drawings.end() ? std::vector<pdoc::Stroke>{} : d->second.strokes, 1});
        }
        return true;
    }
    bool hasFrames() const { return !cels_.empty(); }
    /** Cola o que se guardou antes do frame [at] da camada ativa, empurrando os seguintes. */
    bool pasteFrames(int at) {
        if (!idle() || cels_.empty() || localFrame() < 0 || at < 0 || !ed_->insertFilm(static_cast<size_t>(layer_), static_cast<size_t>(at), cels_)) return false;
        goTo(0, at);
        touched();
        return true;
    }
    /** Frame em branco antes do frame [at] da camada ativa. */
    bool newFrame(int at) {
        if (!idle() || localFrame() < 0 || at < 0 || freshFrame(static_cast<size_t>(at)) < 0) return false;
        goTo(0, at);
        touched();
        return true;
    }
    bool removeFrames(int from, int to) {
        if (!idle() || from < 0 || to < from || !ed_->removeFrames(static_cast<size_t>(layer_), static_cast<size_t>(from), static_cast<size_t>(to))) return false;
        goTo(0, std::min<int64_t>(from, static_cast<int64_t>(P_->doc.layers[static_cast<size_t>(layer_)].frames.size()) - 1));
        touched();
        return true;
    }
    bool addLayer() {
        if (!P_ || strokeActive_) return false;
        if (ed_->addLayer(P_->doc.layers.size(), freeName(tr("Camada 1")), 0) < 0) return false;
        layer_ = layerCount() - 1;
        touched();
        return true;
    }

    /** Cenário novo por baixo de tudo; a camada ativa continua a mesma. */
    bool addScenery() {
        if (!P_ || strokeActive_) return false;
        if (ed_->addLayer(0, freeName(tr("Cenário 1")), 1) < 0) return false;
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
    /** Como a camada entra no tempo (pdoc::Timing), quantas vezes se repete (0 = até ao fim) e em que frame começa, a contar do 0. O cenário começa sempre no primeiro. */
    bool timeLayer(int l, int32_t timing, int32_t repeats, int32_t start) {
        if (!editable(l)) return false;
        const pdoc::Layer& y = P_->doc.layers[static_cast<size_t>(l)];
        repeats = std::max(0, std::min(pdoc::kMostRepeats, repeats));
        start = std::max(0, std::min(pdoc::kMostStart, start));
        if (y.kind != 0 || (y.timing == timing && y.repeats == repeats && y.start == start)) return false;
        dedit::Editor::Props p;
        p.timing = &timing; p.repeats = &repeats; p.start = &start;
        motion::Motion move = y.move;  // quando muda o frame em que ela começa, os keyframes dela vão atrás
        const int32_t by = (timing == pdoc::TimeFree ? start : 0) - static_cast<int32_t>(pdoc::Doc::startOf(y));
        motion::shift(move, by);
        p.move = &move;
        bones::Rig rig = y.bones;
        for (bones::Bone& b : rig) { motion::shift(b.move, by); motion::shift(b.goal, by); }
        p.bones = &rig;
        net::Net mesh = y.net;
        net::shift(mesh, by);
        p.net = &mesh;
        if (!ed_->setLayerProps(static_cast<size_t>(l), p)) return false;
        frame_ = std::min(frame_, length() - 1);
        touched();
        return true;
    }
    /** Cada frame da camada continua do desenho do anterior? (-1 = a ativa) */
    bool keeps(int l = -1) const {
        if (l < 0) l = layer_;
        return P_ && l >= 0 && l < layerCount() && P_->doc.layers[static_cast<size_t>(l)].keep;
    }
    bool keepDrawing(int l, bool on) {
        if (!editable(l) || keeps(l) == on) return false;
        dedit::Editor::Props p;
        p.keep = &on;
        return ed_->setLayerProps(static_cast<size_t>(l), p) && (touched(), true);
    }
    /** De que desenho saiu a cópia [id] que se acabou de fazer, para quem os pinta aproveitar o que já tem; -1 = não se sabe. */
    int64_t copiedFrom(int64_t id) const { return id >= 0 && id == copy_.first ? copy_.second : -1; }
    const pdoc::Doc& document() const { return P_->doc; }
    /** Pode-se desenhar no frame atual da camada ativa? */
    bool drawable() const { return P_ && !blocked(); }
    /** O frame atual visto de dentro da camada ativa; -1 = ela ainda não começou, ou o loop já acabou. */
    int64_t localFrame() const { return P_ && layer_ >= 0 && layer_ < layerCount() ? P_->doc.localOf(P_->doc.layers[static_cast<size_t>(layer_)], frame_) : -1; }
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
    /** Muda o aspeto da camada. [live]: ainda com o dedo no ecrã; vê-se logo e só conta como um passo em [endOpacity]. */
    void styleLayer(int l, style::Style s, bool live = false) {
        if (!editable(l)) return;
        s = style::tidy(s);
        pdoc::Layer& y = P_->doc.layers[static_cast<size_t>(l)];
        if (live) {
            if (styling_ != y.id) { endOpacity(true); styling_ = y.id; styledFrom_ = y.style; }
            if (y.style == s) return;
            y.style = s;
        } else {
            endOpacity(true);
            if (y.style == s) return;
            dedit::Editor::Props p;
            p.style = &s;
            ed_->setLayerProps(static_cast<size_t>(l), p);
        }
        touched();
    }
    void endStyle(bool keep) {
        const int l = styling_ >= 0 ? indexOfLayer(styling_) : -1;
        styling_ = -1;
        if (l < 0) return;
        pdoc::Layer& y = P_->doc.layers[static_cast<size_t>(l)];
        const style::Style now = y.style;
        if (now == styledFrom_) return;
        y.style = styledFrom_;
        if (keep) {
            dedit::Editor::Props p;
            p.style = &now;
            ed_->setLayerProps(static_cast<size_t>(l), p);
        }
        touched();
    }
    /** Na camada ativa só se pinta onde já há tinta? */
    bool alphaLocked() const { return P_ && layer_ >= 0 && layer_ < layerCount() && P_->doc.layers[static_cast<size_t>(layer_)].style.lock; }
    /** [keep] = false: volta ao que era (o toque foi cancelado). */
    void endOpacity(bool keep) {
        endStyle(keep);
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
    /** Quis-se desenhar onde não se pode (camada escondida, ou fora do tempo dela) e nada se fez. Lê-se uma vez. */
    bool takeRefused() { const bool r = refused_; refused_ = false; return r; }
    /** Porque não se pode desenhar aqui. */
    std::string refusal() const {
        if (!P_ || hidden()) return tr("A camada está escondida");
        if (bentOut_) return tr("Desenho em repouso: já podes desenhar. Noutro frame volta a dobrar");
        if (lockedOut_) return tr("Alpha bloqueado: não se apaga nesta camada");
        const pdoc::Layer& l = P_->doc.layers[static_cast<size_t>(layer_)];
        return pdoc::Doc::loops(l) ? lang::with(tr("O loop acaba no frame %"), l.repeats * static_cast<int64_t>(l.frames.size())) : lang::with(tr("A camada começa no frame %"), P_->doc.startOf(l) + 1);
    }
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
        if (localFrame() < 0) return frame_;
        const pdoc::Layer& l = P_->doc.layers[static_cast<size_t>(layer_)];
        return static_cast<int>(P_->doc.startOf(l) + pdoc::Doc::roundOf(l, frame_) * static_cast<int64_t>(l.frames.size()) + holdLast());
    }
    /** A pega do fim da exposição só existe onde a camada tem frames seus (não nas repetições nem fora do tempo dela). */
    bool holdable() const { return localFrame() >= 0 && pdoc::Doc::roundOf(P_->doc.layers[static_cast<size_t>(layer_)], frame_) == 0; }
    /** Arrastar a pega do fim do frame: +1 alonga a exposição, -1 encurta (só na camada ativa). */
    bool holdStep(int step) {
        if (!P_ || strokeActive_ || playing_ || !holdable()) return false;
        const size_t l = static_cast<size_t>(layer_);
        const int end = holdLast();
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
        toLayer(x, y, &cx, &cy);
        const int sx = static_cast<int>(std::floor(cx)), sy = static_cast<int>(std::floor(cy));
        if (sx < 0 || sy < 0 || sx >= W_ || sy >= H_) return false;
        if (blocked()) { refused_ = true; return false; }
        return inOne([&] {
            const int64_t d = currentDrawing();
            return d >= 0 && dfill::bucket(*ed_, *P_, d, W_, H_, sx, sy, color, {}, alphaLocked(), within(true), &pour_);
        }) && (touched(), true);
    }
    /** Muda sempre que o desenho [id] muda (para refazer só as miniaturas que mudaram). */
    uint32_t drawingVersion(int64_t id) const {
        const auto it = versions_.find(id);
        return it == versions_.end() ? 0u : it->second;
    }

    void play(bool on, int64_t nowMs) {
        if (!P_ || strokeActive_) return;
        if (shoot_ != Shoot::Off) { const bool rolling = shoot_ == Shoot::Rolling; aim(false); if (rolling) return; }
        endMotion(true);
        if (on && frame_ >= length()) frame_ = 0;
        playing_ = on;
        dubbing_ = false;
        playStartMs_ = nowMs;
        playStartFrame_ = frame_;
        playLength_ = length();
        if (on) endTracks(true);
        byEar_ = on && stage_.play(sound::atFrame(frame_, fps_), sound::atFrame(playLength_, fps_), nowMs);
        if (!on) stage_.stop();
    }
    bool playing() const { return playing_; }
    /** Reproduz a partir deste frame para se gravar a voz por cima: calada, sem voltar ao princípio (fica no último frame). [on] = false: volta aqui. */
    void dub(bool on, int64_t nowMs) {
        if (!P_ || on == dubbing_) return;
        if (on) { play(false, nowMs); endTracks(true); playStartMs_ = nowMs; playStartFrame_ = frame_ = std::min(frame_, length() - 1); }
        else frame_ = std::min(playStartFrame_, length() - 1);
        playing_ = dubbing_ = on;
    }

    // ---------- desenhos do meio (studio_tween.hpp, studio_midway.hpp) ----------
    static constexpr int kMostBetween = 12;
    /** Entre que desenhos se está: o deste frame e o que vem a seguir na camada. */
    bool gap(tween::Gap* g) const { return P_ && layer_ < layerCount() && localFrame() >= 0 && tween::gapAt(P_->doc.layers[static_cast<size_t>(layer_)], localFrame(), g); }
    tween::Plan tweenPlan(const tween::Gap& g, const tween::Links& links) const {
        const auto a = P_->doc.drawings.find(g.a), b = P_->doc.drawings.find(g.b);
        return a == P_->doc.drawings.end() || b == P_->doc.drawings.end() ? tween::Plan{} : tween::plan(a->second, b->second, links);
    }
    /**
     * Faz [n] desenhos entre este e o seguinte. As linhas ficam logo; os baldes pintam-se um desenho de cada vez, em [tickBetween], para a app
     * nunca parar. É tudo um só passo de desfazer, e até acabar não se mexe em mais nada. [soft]: começa e acaba devagar.
     */
    bool startBetween(int n, bool soft, const tween::Links& links) {
        tween::Gap g;
        if (!idle() || filling_ || !gap(&g) || n < 1) return false;
        n = std::min(n, kMostBetween);
        const tween::Plan plan = tweenPlan(g, links);
        const pdoc::Drawing &A = P_->doc.drawings.at(g.a), &B = P_->doc.drawings.at(g.b);
        const tween::Carry carry(plan);
        const std::vector<tween::Paint> pa = tween::paintsOf(*P_, g.a, W_, H_), pb = tween::paintsOf(*P_, g.b, W_, H_);
        const std::vector<tween::Bath> baths = tween::match(pa, pb, carry, std::hypot(W_, H_) * 0.5);
        std::vector<std::vector<pdoc::Stroke>> art;
        toFill_.clear();
        for (int k = 1; k <= n; ++k) {
            const double t = static_cast<double>(k) / (n + 1), u = soft ? t * t * (3. - 2. * t) : t;
            art.push_back(tween::at(A, B, plan, u));
            toFill_.push_back({-1, tween::dips(pa, pb, baths, carry, u)});
        }
        unpick();
        ed_->beginGroup();
        const std::vector<int64_t> made = ed_->putBetween(static_cast<size_t>(layer_), static_cast<size_t>(g.from), static_cast<size_t>(g.to), std::move(art));
        for (size_t i = 0; i < made.size(); ++i) toFill_[i].drawing = made[i];
        filling_ = true;
        unpainted_ = 0;
        touched();
        return true;
    }
    bool betweening() const { return filling_; }
    /** Pinta mais um. true = acabou agora; [missed]: os baldes que não se puderam pintar. */
    bool tickBetween(int* missed = nullptr) {
        if (!filling_) return false;
        if (!toFill_.empty()) {
            unpainted_ += tween::bathe(*ed_, *P_, toFill_.front().drawing, W_, H_, toFill_.front().dips);
            toFill_.erase(toFill_.begin());
        }
        if (toFill_.empty()) { ed_->endGroup(); filling_ = false; }
        if (missed) *missed = unpainted_;
        touched();
        return !filling_;
    }
    /** Acaba já (a app vai para trás, ou quer-se sair). */
    void endBetween() { while (filling_) tickBetween(); }
    /** Onde o movimento mostra, no ecrã, um ponto da camada ativa. */
    void layerToScreen(float x, float y, float* sx, float* sy) const { placeOfLayer().apply(x, y, &x, &y); sheetToScreen(x, y, sx, sy); }

    // ---------- a boca que fala (studio_lips.hpp) ----------
    bool speaks(int l) const { return P_ && l >= 0 && l < layerCount() && !P_->doc.layers[static_cast<size_t>(l)].mouths.empty(); }
    /** A camada que fala: a ativa, se for uma, ou a de cima de todas; -1 = não há. */
    int speaker() const {
        if (speaks(layer_)) return layer_;
        for (int l = layerCount() - 1; l >= 0; --l) if (speaks(l)) return l;
        return -1;
    }
    /** Os pedaços da faixa onde está o som [clip], já abertos. Vazio = ainda não estão. */
    std::vector<lips::Part> voiceParts(int64_t clip) const {
        std::vector<lips::Part> out;
        size_t t, k;
        if (!P_ || !sound::find(tracks(), clip, &t, &k)) return out;
        for (const pdoc::Clip& c : tracks()[t].clips) {
            const auto pcm = stage_.pcm(c.blob);
            if (!pcm || pcm->state() == sound::Pcm::Opening) return {};
            if (pcm->ready() > c.from) out.push_back({pcm, c.start, c.from, c.length});
        }
        return out;
    }
    /** Põe a camada a falar o que se ouviu, num passo; sem nenhuma que fale, faz uma com bocas prontas a usar. Fica a ativa. */
    bool speak(const std::vector<lips::Said>& said) {
        if (!idle()) return false;
        size_t loud = 0;
        for (const lips::Said& s : said) loud += static_cast<size_t>(std::count_if(s.shapes.begin(), s.shapes.end(), [](int k) { return k != mouth::Closed; }));
        if (!loud) return false;
        const auto art = [this](int k) { return mouthArt(k); };
        ed_->beginGroup();
        int l = speaker();
        if (l < 0) {
            std::vector<std::vector<pdoc::Stroke>> all;
            for (int k = 0; k < mouth::kShapes; ++k) all.push_back(art(k));
            l = std::min(layerCount(), layer_ + 1);
            ed_->addMouths(static_cast<size_t>(l), freeName(tr("Boca")), std::move(all));
        }
        const pdoc::Layer& me = P_->doc.layers[static_cast<size_t>(l)];
        for (const lips::Said& s : said) ed_->say(static_cast<size_t>(l), static_cast<size_t>(std::max(0, s.first)), s.shapes, art);
        if (me.frames.back() != me.mouths[mouth::Closed]) ed_->say(static_cast<size_t>(l), me.frames.size(), {mouth::Closed}, art);  // depois de falar, cala-se
        ed_->endGroup();
        layer_ = l;
        touched();
        return true;
    }
    /** A boca que a camada ativa mostra no frame atual, ou -1. */
    int mouthNow() const {
        if (!speaks(layer_)) return -1;
        const std::vector<int64_t>& m = P_->doc.layers[static_cast<size_t>(layer_)].mouths;
        const auto it = std::find(m.begin(), m.end(), drawingShown());
        return it == m.end() ? -1 : static_cast<int>(it - m.begin());
    }
    /** Troca a boca à mão, do frame atual até onde a que lá estava durava. */
    bool setMouth(int shape) {
        const int at = localFrame();
        if (!idle() || !speaks(layer_) || at < 0 || shape < 0 || shape >= mouth::kShapes) return false;
        const std::vector<int64_t>& f = P_->doc.layers[static_cast<size_t>(layer_)].frames;
        size_t n = 1;
        for (size_t i = static_cast<size_t>(at); i + 1 < f.size() && f[i + 1] == f[static_cast<size_t>(at)]; ++i) ++n;
        if (!ed_->say(static_cast<size_t>(layer_), static_cast<size_t>(at), std::vector<int>(n, shape), [this](int k) { return mouthArt(k); })) return false;
        touched();
        return true;
    }

    // ---------- som ----------
    sound::Stage& sound() { return stage_; }
    const sound::Stage& sound() const { return stage_; }
    const sound::Tracks& tracks() const { static const sound::Tracks none; return P_ ? P_->doc.tracks : none; }
    /** Ouve-se o frame atual. */
    void hear() { if (P_ && !playing_) stage_.snip(sound::atFrame(frame_, fps_), std::max<int64_t>(sound::kRate / fps_, sound::kRate / 12)); }
    /** Um som acabado de abrir fica numa faixa nova, a começar em [start]. Devolve o pedaço; -1 = não dá. */
    int64_t addSound(sound::Heard& h, int64_t start) {
        if (!idle() || h.file.empty() || h.pcm->ready() < sound::kShortest) return -1;
        endTracks(true);
        pdoc::Track t;
        t.id = P_->doc.nextId++;
        t.name = h.name;
        pdoc::Clip c;
        c.id = P_->doc.nextId++;
        c.blob = P_->keepFile(std::move(h.file));
        c.name = h.name;
        c.start = std::max<int64_t>(0, start);
        c.length = c.total = h.pcm->ready();
        stage_.put(c.blob, h.pcm);
        t.clips.push_back(c);
        sound::Tracks all = tracks();
        all.push_back(std::move(t));
        setTracks(std::move(all));
        return c.id;
    }
    /** Enquanto se arrasta: vê-se e ouve-se logo, e só conta como um passo em [endTracks]. */
    void previewTracks(sound::Tracks now) {
        if (!P_ || strokeActive_) return;
        if (!soundFrom_) { soundFrom_ = std::make_unique<sound::Tracks>(tracks()); sceneFrom_ = P_->doc.sceneLength; grows_ = followsSound(); }
        P_->doc.tracks = std::move(now);
        if (grows_) P_->doc.sceneLength = std::max(sceneFrom_, soundLength());  // a timeline cresce com o som; só encolhe quando se larga
        listen();
    }
    /** Como estavam quando se pegou nelas. */
    const sound::Tracks& tracksBefore() const { return soundFrom_ ? *soundFrom_ : tracks(); }
    /** [keep] = false: volta tudo ao que era. */
    void endTracks(bool keep) {
        if (!soundFrom_ || !P_) return;
        sound::Tracks now = std::move(P_->doc.tracks);
        P_->doc.tracks = std::move(*soundFrom_);
        P_->doc.sceneLength = sceneFrom_;
        soundFrom_.reset();
        if (keep) setTracks(std::move(now));
        else { listen(); touched(); }
    }
    /** Muda as faixas com [how], num passo de desfazer. */
    bool editTracks(const std::function<bool(sound::Tracks&)>& how) {
        if (!P_ || strokeActive_) return false;
        endTracks(true);
        sound::Tracks now = tracks();
        if (!how(now)) return false;
        setTracks(std::move(now));
        return true;
    }
    int64_t freshId() { return P_->doc.nextId++; }
    /** Em quantos frames cabe o som todo. */
    int soundLength() const { return static_cast<int>((sound::endOf(tracks()) * fps_ + sound::kRate - 1) / sound::kRate); }
    bool followsSound() const { return P_ && !tracks().empty() && P_->doc.sceneLength > 0 && P_->doc.sceneLength == soundLength(); }
    /** A animação passa a durar até ao fim do som, ou volta a durar o que duram os desenhos. */
    void followSound(bool on) {
        if (!P_ || strokeActive_) return;
        ed_->setSceneLength(on ? soundLength() : 0);
        frame_ = std::min(frame_, length() - 1);
        touched();
    }

    // ---------- histórico ----------
    bool undo() { return step(&dedit::Editor::undo); }
    bool redo() { return step(&dedit::Editor::redo); }
    bool canUndo() const { return ed_ && ed_->canUndo(); }
    bool canRedo() const { return ed_ && ed_->canRedo(); }

    // ---------- toques ----------
    void pointer(int action, int id, float x, float y, float pressure, int64_t tMs) {
        if (!P_) return;
        if (shoot_ != Shoot::Off) { shootTouch(action, id, x, y, tMs); return; }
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
        pouring_ = tool == Tool::Bucket && idle() && ptrs_.empty() && currentDrawing() >= 0 && !pour_.follow(*P_, currentDrawing(), W_, H_, 5);  // o balde adianta a leitura da folha
        holdStill(tMs);
        holdPivot(tMs);
        kneadOn(tMs);
        holdDrop(tMs);
        grip();
        if (shoot_ == Shoot::Rolling) shootOn(tMs);
        else if (dubbing_) frame_ = static_cast<int>(std::min<int64_t>(length() - 1, playStartFrame_ + (tMs - playStartMs_) * fps_ / 1000));
        else if (playing_) {
            const int n = length();
            if (n != playLength_) { frame_ = std::min(frame_, n - 1); play(true, tMs); }
            const int64_t heard = byEar_ ? stage_.heard(tMs) : -1;
            if (heard >= 0) {  // quem manda é o som: a imagem mostra o que se está a ouvir
                frame_ = static_cast<int>(std::min<int64_t>(n - 1, sound::frameAt((sound::atFrame(playStartFrame_, fps_) + heard) % sound::atFrame(n, fps_), fps_)));
            } else {
                if (byEar_) { byEar_ = false; playStartMs_ = tMs; playStartFrame_ = frame_; }
                frame_ = static_cast<int>((playStartFrame_ + (tMs - playStartMs_) * fps_ / 1000) % n);
            }
        }
        // grava-se quando a mão pára um bocadinho; a desenhar sem parar, entre dois traços, de poucos em poucos segundos
        if (seenRevision_ != revision_) { seenRevision_ = revision_; changedMs_ = tMs; }
        if (dirty_ && !strokeActive_ && ptrs_.empty() && tMs - lastSaveMs_ > kSaveGapMs && (tMs - changedMs_ > kSaveIdleMs || tMs - lastSaveMs_ > kSaveMaxMs)) {
            save(false);
            lastSaveMs_ = tMs;
        }
    }

    // ---------- imagem ----------
    /**
     * Compõe o que mudou e atualiza o buffer do ecrã. Devolve o retângulo do ecrã que mudou (vazio se nada).
     * Os desenhos pintam-se sempre em vetor à resolução do ecrã, também durante o zoom e a rotação.
     */
    /** A cor à volta da folha (0xAARRGGBB). */
    void setOutside(uint32_t c) {
        for (int k = 0; k < 3; ++k) outside[k] = static_cast<uint8_t>(c >> (16 - 8 * k));
        screenInvalid_ = true;
    }

    canvas::Rect render() {
        canvas::Rect none;
        if (gpu_) return renderGpu();
        if (!P_ || !vrend_) return none;
        if (seen() != painted_) {
            painted_ = seen();
            vrend_->viewChanged();
            livePatched_ = false;
            liveDirty_ = strokeActive_ && (used_ == Tool::Pen || used_ == Tool::Eraser);
            screenInvalid_ = true;
        }
        const bool ghosts = onion && !playing_;
        vrend_->compositor().onionBefore = ghosts ? onionBefore : 0;
        vrend_->compositor().onionAfter = ghosts ? onionAfter : 0;
        vrend_->resting = restingLayer();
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
        rend_->resting = restingLayer();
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
        liveDirty_ = strokeActive_ && (used_ == Tool::Pen || used_ == Tool::Eraser);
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

    // ---------- laço ----------
    /** O que o laço tem na mão (nulo se nada). */
    const Lifted* lifted() const { return dragging_ ? &lifted_ : nullptr; }
    /** Sobe sempre que o lugar de algum traço muda, no documento ou na mão do laço. */
    uint64_t placedSerial() const { return placed_; }
    /** Há traços escolhidos no desenho que está à vista? */
    bool picked() const {
        return P_ && tool == Tool::Lasso && !playing_ && moving_ == Moving::Off && pick_.drawing >= 0 && !hidden() && !posed() && pick_.drawing == drawingHere() && pick_.version == drawingVersion(pick_.drawing);
    }
    /** O desenho do frame atual na camada ativa; -1 = não há. */
    int64_t drawingShown() const { return P_ ? drawingHere() : -1; }
    size_t pickedCount() const { return picked() ? pick_.what.seen.size() : 0; }
    const pick::Frame& pickedFrame() const { return pick_.frame; }
    bool canPaste() const { return P_ && !clip_.empty() && !blocked(); }
    void unpick() { if (!P_ || strokeActive_) return; lassoLean = false; pick_ = {}; area_ = nullptr; lassoJoin = dlasso::Join::New; remember(); screenInvalid_ = true; }
    /** O laço corta pelo risco, ou leva os traços inteiros que têm pelo menos metade dentro. */
    bool lassoWhole = false;
    /** O próximo risco (ou toque) escolhe de novo, junta ou tira. */
    dlasso::Join lassoJoin = dlasso::Join::New;
    /** O laço não apanhou nada. Lê-se uma vez. */
    bool takeMissed() { const bool m = missed_; missed_ = false; return m; }

    /** Uma cópia ao lado, que fica escolhida. */
    bool duplicatePicked() {
        if (!idle() || !picked()) return false;
        const dlasso::Loose copy = dlasso::loosen(*P_, pick_.drawing, pick_.what, 1);
        const Xform by = aside();
        if (!inOne([&] { ownPick(); return dlasso::paste(*ed_, *P_, pick_.drawing, copy, by, &pick_.what); })) return false;
        return placedPick(by);
    }
    /** Vira o que está escolhido, sem sair do sítio: da esquerda para a direita, ou de cima para baixo ([upright]). */
    bool mirrorPicked(bool upright = false) {
        if (!idle() || !picked()) return false;
        const pick::Frame& f = pick_.frame;
        float x, y;
        f.pose.apply((f.x0 + f.x1) * 0.5f, (f.y0 + f.y1) * 0.5f, &x, &y);
        const Xform by = Xform::around(x, y, 1.f, upright ? 3.14159265f : 0.f, true);
        if (!inOne([&] { ownPick(); return dlasso::transform(*ed_, *P_, pick_.drawing, &pick_.what, by); })) return false;
        return placedPick(by);
    }
    bool copyPicked() {
        if (!idle() || !picked()) return false;
        clip_ = dlasso::loosen(*P_, pick_.drawing, pick_.what, 1);
        clipFrame_ = pick_.frame;
        clipFrom_ = pick_.drawing;
        return !clip_.empty();
    }
    /** Põe uma imagem ([w] x [h], o ficheiro tal como é) no frame atual, inteira e ao centro, já escolhida com o laço para se ajustar. */
    bool placeImage(const std::vector<uint8_t>& file, int w, int h) {
        beginImages();
        return addImage(file, w, h) && endImages();
    }
    /**
     * Importar: [beginImages], uma [addImage] por imagem, e no fim [endImages] ou [endFilm]. Até lá o projeto não muda (só se vai pondo no
     * disco o que chega, para não encher a memória), e tudo junto é um só passo de desfazer. [cancelImages] deita tudo fora.
     */
    void beginImages() { film_.clear(); staged_ = 0; }
    void cancelImages() { film_.clear(); }
    /** [hold]: quantos frames dura; [opened]: a imagem, se já está aberta (assim não se abre outra vez). false = falta espaço ou não presta. */
    bool addImage(const std::vector<uint8_t>& file, int w, int h, int hold = 1, png::Image* opened = nullptr) {
        if (!P_ || file.empty() || w < 1 || h < 1) return false;
        intake::Spot at = intake::spotFor(w, h, field_.fw, field_.fh);  // o que se importa enche o quadro
        at.x += static_cast<float>(field_.fx); at.y += static_cast<float>(field_.fy);
        const float img[8] = {static_cast<float>(w), static_cast<float>(h), at.scale, 0.f, 0.f, at.scale, at.x, at.y};
        pstore::StrokeIn in;
        in.png = file.data(); in.pngLen = file.size(); in.img = img;
        dedit::Editor::Film f;
        f.hold = std::max(1, hold);
        f.strokes.resize(1);
        P_->makeStroke(in, &f.strokes[0]);
        if (gpu_ && opened && film_.size() < 3 && !opened->rgba.empty()) photo::opener().put({projectSerial_, f.strokes[0].imageBlob}, std::move(*opened));
        film_.push_back(std::move(f));
        staged_ += file.size();
        if (staged_ < kStage) return true;
        staged_ = 0;
        return save(false);
    }
    /** Quantas já entraram. */
    size_t images() const { return film_.size(); }
    /** A última dura mais [n] frames (no lugar de uma que não se conseguiu ler). */
    void extendImage(int n) { if (!film_.empty()) film_.back().hold += n; }
    /** Na camada atual: a primeira no frame atual, as outras em frames novos a seguir. Uma só fica escolhida com o laço, para se ajustar. */
    bool endImages() {
        std::vector<dedit::Editor::Film> film = std::move(film_);
        film_.clear();
        if (!idle() || blocked() || film.empty()) return false;
        ed_->beginGroup();
        const int64_t d = currentDrawing();
        const bool one = film.size() == 1;
        if (one) film[0].strokes[0].place = motion::xformAt(P_->doc.layers[static_cast<size_t>(layer_)].move, frame_).inverse().after(film[0].strokes[0].place);  // numa camada que anda, vê-se ao centro na mesma
        const bool ok = d >= 0 && ed_->addStroke(d, std::move(film[0].strokes[0]));
        if (ok && !one) {
            film.erase(film.begin());
            ed_->insertFilm(static_cast<size_t>(layer_), static_cast<size_t>(holdLast()) + 1, std::move(film));
        }
        ed_->endGroup();
        touched();
        if (!ok || !one) return ok;
        tool = Tool::Lasso;
        lassoJoin = dlasso::Join::New;
        dlasso::Picked what;
        dlasso::tap(&what, P_->doc.drawings.at(d).strokes.size() - 1, true);
        take(d, what, dlasso::seenBox(*P_, d, what));
        return true;
    }
    /** Numa camada só delas (independente: fica onde está o som dela, sejam quais forem os loops), a partir do frame atual e por baixo da camada em que se está: desenha-se logo por cima. */
    /** [heard]: o som que vinha com as imagens (ou nulo). */
    bool endFilm(const std::string& name, sound::Heard* heard = nullptr) {
        std::vector<dedit::Editor::Film> film = std::move(film_);
        film_.clear();
        if (!idle() || film.empty()) return false;
        ed_->beginGroup();
        const bool ok = ed_->addFilm(static_cast<size_t>(layer_), freeName(name), frame_, std::move(film));
        if (ok && heard) addSound(*heard, sound::atFrame(frame_, fps_) + heard->late * sound::kRate / 1000000);
        ed_->endGroup();
        if (!ok) return false;
        ++layer_;
        touched();
        return true;
    }
    /** Cola no mesmo sítio (noutro frame ou noutra camada) ou ao lado (no desenho de onde se copiou). */
    bool paste() {
        if (!idle() || !canPaste()) return false;
        ed_->beginGroup();
        const int64_t d = currentDrawing();
        const Xform by = d == clipFrom_ ? aside() : Xform{};
        dlasso::Picked what;
        const bool ok = d >= 0 && dlasso::paste(*ed_, *P_, d, clip_, by, &what);
        ed_->endGroup();
        if (!ok) return false;
        pick_.drawing = d;
        pick_.what = std::move(what);
        pick_.frame = clipFrame_;
        area_ = nullptr;
        return placedPick(by);
    }
    // ---------- conta-gotas ----------
    /**
     * Segurar o dedo parado na folha, com qualquer ferramenta, abre a lupa: a cor que está debaixo do dedo passa a ser a do pincel, e
     * ao arrastar vai mudando. [warm]: já falta pouco, prepare-se a imagem. [done]: largou-se agora. Quem lê a cor é a interface.
     */
    static constexpr int kDropLeast = 100, kDropMost = 3000;
    int dropMs = 500;  // quanto se segura até a lupa abrir: escolhe-o a pessoa
    /** O dedo que mal se mexe conta como parado; quanto menos se espera, menos se perdoa, para um traço devagar não abrir a lupa. */
    float dropSlack() const { return std::clamp(16.f * static_cast<float>(dropMs) / 1000.f - 1.f, 3.f, 8.f) * dp; }
    struct Dropper { bool warm = false, on = false, done = false; float x = 0.f, y = 0.f; uint32_t before = 0; int id = -1; };
    const Dropper& dropper() const { return dropper_; }
    void dropped() { dropper_.done = false; ++drops_; }
    /** Quantas cores já se apanharam. */
    int drops() const { return drops_; }

    // ---------- a área da varinha ----------
    /** A área marcada neste frame (nula se não há). Fica até se largar: noutra camada é a mesma. */
    const wand::Area* area() const { return P_ && area_ && areaFrame_ == frame_ && !playing_ && !posed() && moving_ == Moving::Off && shoot_ == Shoot::Off ? area_.get() : nullptr; }
    /** Enche a área com a cor. */
    bool fillArea() {
        if (!idle() || !area()) return false;
        if (blocked()) { refused_ = true; return false; }
        const bool had = picked();
        Pick was;
        int64_t d = -1;
        if (!inOne([&] {
            d = currentDrawing();
            was = pick_;
            return d >= 0 && wand::fill(*ed_, *P_, d, within(true)[0], W_, H_, color, alphaLocked());
        })) return false;
        touched();
        if (had && was.drawing == d) {  // a tinta nova vai com o que já estava escolhido
            dlasso::Picked what = was.what;
            what.all.clear();
            what.seen.push_back(P_->doc.drawings.at(d).strokes.size() - 1);
            if (!what.part.empty()) what.part.push_back(nullptr);
            const dlasso::Box box = dlasso::seenBox(*P_, d, what);
            take(d, std::move(what), box, area_);
        } else grip();
        return true;
    }
    /** Apaga o que está escolhido; com uma área, só o que está dentro dela. */
    bool eraseHere() {
        if (alphaLocked()) { refused_ = lockedOut_ = true; return false; }
        grip();
        return erasePicked();
    }
    /** Passa a estar escolhido tudo o que não estava. */
    bool invertArea() {
        if (!idle() || !area()) return false;
        const auto next = std::make_shared<const wand::Area>(wand::inverse(*area_, W_, H_));
        const int64_t d = drawingHere();
        dlasso::Box box;
        dlasso::Picked what;
        if (d >= 0 && !blocked()) {
            if (picked()) { what = wand::others(*P_, d, pick_.what); box = dlasso::seenBox(*P_, d, what); }
            else what = wand::inside(*P_, d, local(*next), &box);
        }
        take(d, std::move(what), box, next);
        return true;
    }
    /** Muda a semelhança; o último toque da varinha refaz-se com ela. */
    void setWandLoose(float v) {
        v = std::clamp(std::round(v * 100.f) * 0.01f, 0.f, 1.f);
        if (v == wandLoose) return;
        wandLoose = v;
        if (idle() && !last_.spot.empty() && area() && last_.gave == area_ && last_.drawing == drawingHere() && last_.version == drawingVersion(last_.drawing)) markArea();
    }

    bool erasePicked() {
        if (!idle() || !picked() || !inOne([&] { ownPick(); return dlasso::erase(*ed_, *P_, pick_.drawing, pick_.what); })) return false;
        pick_ = {};
        remember();
        touched();
        return true;
    }
    /** O que se vê por cima da folha sem ser desenho: as guias e o laço. Deste, uma coisa de cada vez: o risco enquanto se desenha, a caixa depois de largar. */
    std::vector<marks::Mark> marks() const {
        std::vector<marks::Mark> out;
        if (!P_) return out;
        if (field_.shown) field::show(out, field_, view_, dp, static_cast<float>(vw_), static_cast<float>(vh_));
        if (shoot_ != Shoot::Off) { showShot(out); return out; }
        if (moving_ != Moving::Off) { if (playing_) return out; if (moving_ == Moving::Bones) showBones(out); else if (moving_ == Moving::Net) showNet(out); else showMotion(out); return out; }
        if (const wand::Area* a = area()) {
            const Xform to = dragging_ ? view_.after(onSheet(lifted_.move)) : view_;
            for (const pdoc::Loop& l : a->edge) {
                std::vector<float> xy(l.xy.size());
                for (size_t i = 0; i + 1 < xy.size(); i += 2) to.apply(l.xy[i], l.xy[i + 1], &xy[i], &xy[i + 1]);
                marks::line(out, xy, 0.5f * dp, 0.4f * dp, 5.f * dp, true, static_cast<float>(vw_), static_cast<float>(vh_));
            }
        }
        if (tool != Tool::Lasso) return out;
        const Xform lens = this->lens();
        if (strokeActive_ && grab_ == pick::None && lassoWand) {
            for (const pdoc::Loop& l : wandLoops_) {
                std::vector<float> xy(l.xy.size());
                for (size_t i = 0; i + 1 < xy.size(); i += 2) lens.apply(l.xy[i], l.xy[i + 1], &xy[i], &xy[i + 1]);
                marks::line(out, xy, 0.5f * dp, 0.4f * dp, 5.f * dp, true, static_cast<float>(vw_), static_cast<float>(vh_));
            }
        } else if (strokeActive_ && grab_ == pick::None) {
            std::vector<float> xy = lassoLine();
            for (size_t i = 0; i + 1 < xy.size(); i += 2) lens.apply(xy[i], xy[i + 1], &xy[i], &xy[i + 1]);
            marks::line(out, xy, 0.5f * dp, 0.4f * dp, 5.f * dp, lassoRect, static_cast<float>(vw_), static_cast<float>(vh_));
        } else if (dragging_) {
            pick::Frame f = pick_.frame;
            f.pose = lifted_.move.after(f.pose);
            pick::show(out, f, lens, dp, true);
        } else if (picked()) {
            pick::show(out, pick_.frame, lens, dp, false);
        }
        return out;
    }
    /** Perspetiva: cada canto da caixa mexe-se sozinho. */
    bool lassoLean = false;
    /** Em vez do risco livre, um retângulo de canto a canto. */
    bool lassoRect = false;
    /** Em vez do risco, a varinha: um toque marca a área dessa cor ou o vazio fechado por linhas (ou tira-a), arrastar para o lado muda a semelhança. */
    bool lassoWand = false;
    /** Que diferença de cor a varinha aceita, de 0 a 1. */
    float wandLoose = 0.12f;
    /** A pessoa está agora a escolher a semelhança com o dedo. */
    bool wandTuning() const { return strokeActive_ && lassoWand && tool == Tool::Lasso && grab_ == pick::None && roamed_ && !spot_.empty(); }
    /** Escolhe tudo o que se vê no desenho atual. */
    bool pickAll() {
        if (!idle() || blocked()) return false;
        tool = Tool::Lasso;
        lassoJoin = dlasso::Join::New;
        const int64_t d = drawingHere();
        const float x0 = -8.f * W_, y0 = -8.f * H_, x1 = 9.f * W_, y1 = 9.f * H_, all[8] = {x0, y0, x1, y0, x1, y1, x0, y1};
        dlasso::Box box;
        dlasso::Picked in;
        if (d >= 0) in = dlasso::select(*P_, d, all, 4, {}, dlasso::Join::New, false, &box);
        missed_ = in.seen.empty();
        take(d, std::move(in), box);
        return picked();
    }

    // ---------- movimento por keyframes (studio_motion.hpp): da camada ativa ou da câmara ----------
    /** Enquanto está ligado, o dedo na folha move, aumenta e roda; cada mudança fica marcada no frame em que se está. */
    enum class Moving : int { Off, Layer, Camera, Bones, Net };  // Bones e Net: os ossos e a malha da camada ativa (studio_bones.hpp, studio_net.hpp)
    Moving moving() const { return moving_; }
    bool beginMoving(Moving what) {
        if (!idle() || what == Moving::Off) return false;
        if (what != Moving::Camera && !(what == Moving::Bones && puppet()) && hidden()) { refused_ = true; return false; }
        endMotion(true);
        unpick();
        netDraft_ = {};
        moving_ = what;
        cameFrom_ = frame_;
        rest_ = {};
        bone_ = -1;
        tying = false;
        knitting_ = what == Moving::Net && !meshed();            // sem malha, começa-se por a fazer
        trail_.clear();
        building_ = what == Moving::Bones && rig().empty();  // sem ossos, começa-se por os pôr
        screenInvalid_ = true;
        return true;
    }
    void endMoving() {
        if (moving_ == Moving::Off || strokeActive_) return;
        aim(false);
        endMotion(true);
        moving_ = Moving::Off;
        building_ = knitting_ = false;
        frame_ = std::min(frame_, length() - 1);
        screenInvalid_ = true;
    }
    /** O movimento em que se está a mexer; sem keyframes, roda à volta do meio do que se vê. */
    motion::Motion motionNow() const {
        if (moving_ == Moving::Bones) return bones::timeline(rig());  // estão todos marcados nos mesmos frames
        if (moving_ == Moving::Net) return net::timeline(mesh());
        motion::Motion m = moving_ == Moving::Camera ? P_->doc.camera : P_->doc.layers[static_cast<size_t>(layer_)].move;
        if (m.empty()) { const pick::Frame f = contents(); m.px = (f.x0 + f.x1) * 0.5f; m.py = (f.y0 + f.y1) * 0.5f; }
        return m;
    }
    motion::Pose poseNow() const { return motion::at(motionNow(), static_cast<float>(frame_)); }
    bool keyHere() const { return motionNow().find(frame_) >= 0; }
    /** Marca este frame tal como está, ou desmarca-o. */
    void toggleKey() {
        if (!canMove()) return;
        const float t = static_cast<float>(frame_);
        const bool off = keyHere();
        change([&](motion::Motion& m) { if (off) motion::remove(m, frame_); else motion::put(m, frame_, motion::at(m, t)); });
        endMotion(true);
    }
    /** O keyframe a seguir (1) ou o de trás (-1). */
    bool jumpKey(int way) {
        if (!canMove()) return false;
        const motion::Motion m = motionNow();
        int to = -1;
        for (const motion::Key& k : m.keys) if (k.at >= 0 && (way > 0 ? k.at > frame_ && to < 0 : k.at < frame_)) to = k.at;
        if (to < 0) return false;
        setFrame(to);
        return true;
    }
    /** Como se anda no troço em que se está; -1 = ainda não há dois keyframes. */
    int easeNow() const { const motion::Motion m = motionNow(); const int i = m.segment(frame_); return i < 0 ? -1 : m.keys[static_cast<size_t>(i)].ease; }
    void setEase(int ease) {
        if (!canMove() || easeNow() < 0) return;
        change([&](motion::Motion& m) { m.keys[static_cast<size_t>(m.segment(frame_))].ease = std::max(0, std::min(motion::kEases - 1, ease)); });
        endMotion(true);
    }
    /** Tira os keyframes todos: volta ao sítio de sempre. */
    bool resetMotion() {
        if (!canMove() || motionNow().empty()) return false;
        cameFrom_ = frame_;
        change([](motion::Motion& m) { m = {}; });
        endMotion(true);
        return true;
    }
    /** Enquanto se arrasta vê-se logo, e só conta como um passo em [endMotion]. */
    void previewFade(float alpha) {
        if (!canMove() || moving_ == Moving::Bones || moving_ == Moving::Net) return;
        motion::Motion m = started(motionNow());
        motion::Pose p = poseNow();
        p.alpha = alpha;
        motion::put(m, frame_, p);
        previewMotion(std::move(m));
    }
    /** O keyframe [i] vai para o frame [to] (não passa pelos vizinhos), e o frame atual vai com ele. */
    void previewSlide(int i, int to) {
        if (!canMove() || i < 0) return;
        if (static_cast<size_t>(i) >= motionNow().keys.size()) return;
        int at = frame_;
        change([&](motion::Motion& m) { at = std::max(0, motion::slide(m, i, to)); });
        frame_ = at;
    }
    void endMotion(bool keep) {
        if (!moveHeld_ || !P_) return;
        moveHeld_ = false;
        if (moving_ == Moving::Bones) {
            bones::Rig& r = ownRig();
            bones::Rig now = std::move(r);
            r = std::move(rigFrom_);
            screenInvalid_ = true;
            if (!keep || now == r) return;
            if (puppet()) { ed_->setSkeleton(std::move(now)); touched(); return; }
            dedit::Editor::Props p;
            p.bones = &now;
            ed_->setLayerProps(static_cast<size_t>(layer_), p);
            touched();
            return;
        }
        if (moving_ == Moving::Net) {
            net::Net& n = P_->doc.layers[static_cast<size_t>(layer_)].net;
            net::Net now = std::move(n);
            n = std::move(netFrom_);
            screenInvalid_ = true;
            if (!keep || now == n) return;
            dedit::Editor::Props p;
            p.net = &now;
            ed_->setLayerProps(static_cast<size_t>(layer_), p);
            touched();
            return;
        }
        motion::Motion& at = moving_ == Moving::Camera ? P_->doc.camera : P_->doc.layers[static_cast<size_t>(layer_)].move;
        motion::Motion now = std::move(at);
        at = std::move(moveFrom_);
        screenInvalid_ = true;
        if (!keep || now == at) return;
        if (moving_ == Moving::Camera) ed_->setCamera(std::move(now));
        else {
            dedit::Editor::Props p;
            p.move = &now;
            ed_->setLayerProps(static_cast<size_t>(layer_), p);
        }
        touched();
    }

    // ---------- os ossos (studio_bones.hpp) ----------
    /** Como os ossos dobram a camada [l] no frame [frame]. Em repouso enquanto se desenha nela ([rest]). */
    bones::Ref skinOf(const pdoc::Layer& l, int64_t frame) const { const int64_t still = restingLayer(); return l.id == still || still == dpaint::DocRenderer::kAll ? nullptr : P_->doc.skinOf(l, static_cast<float>(frame), posing(l)); }
    /** Está-se a mexer nos ossos desta camada: vê-se a pose tal como se marca, sem as molas (que se veem a reproduzir). */
    bool posing(const pdoc::Layer& l) const { return (moving_ == Moving::Bones || moving_ == Moving::Net) && !playing_ && (l.id == layerId() || puppet()); }
    /** A camada que se vê sem os ossos a dobrarem: a pô-los, ou a desenhar nela neste frame. -1 = nenhuma. */
    int64_t restingLayer() const {
        if (!P_ || playing_ || layer_ < 0 || layer_ >= layerCount()) return -1;
        if (puppet()) return building() || knitting() || (moving_ != Moving::Bones && moving_ != Moving::Net) ? dpaint::DocRenderer::kAll : -1;  // o Boneco desenha-se em repouso e anima-se à parte
        const int64_t id = P_->doc.layers[static_cast<size_t>(layer_)].id;
        return building() || knitting() || (rest_.layer == id && rest_.frame == frame_) ? id : -1;
    }
    /** Volta a ver-se tudo dobrado (antes de exportar). */
    void unrest() { if (rest_.layer >= 0) { rest_ = {}; screenInvalid_ = true; } }
    /** O desenho em que se está vê-se dobrado: aqui não se desenha. */
    bool posed() const { return P_ && layer_ >= 0 && layer_ < layerCount() && skinOf(P_->doc.layers[static_cast<size_t>(layer_)], frame_) != nullptr; }
    /** A pô-los: o desenho e os ossos vêem-se em repouso, e o dedo faz um osso novo. Se não, o dedo mexe-os. */
    bool building() const { return moving_ == Moving::Bones && (building_ || rig().empty()); }
    void build(bool on) {
        if (!canMove() || moving_ != Moving::Bones || (!on && rig().empty())) return;
        building_ = on;
        tying = false;
        if (!on && puppet() && std::all_of(P_->doc.layers.begin(), P_->doc.layers.end(), [](const pdoc::Layer& l) { return l.binds.empty(); })) autoTie();  // da primeira vez, sozinho
        screenInvalid_ = true;
    }
    const bones::Rig& rig() const { static const bones::Rig none; return !P_ ? none : puppet() ? P_->doc.skeleton : P_->doc.layers[static_cast<size_t>(layer_)].bones; }
    bones::Rig& ownRig() { return puppet() ? P_->doc.skeleton : P_->doc.layers[static_cast<size_t>(layer_)].bones; }

    // ---------- a malha (studio_net.hpp) ----------
    net::Brush kneader = net::Brush::Pull;                     // o que o dedo faz à malha
    float netReach = 56.f, netForce = 0.5f;                    // o raio do pincel (dp) e a força dele (0 a 1)
    static constexpr float kLeastReach = 16.f, kMostReach = 180.f;
    /** A malha da camada; se ainda não tem, a que ficará logo que se mexer nela, à volta do que está desenhado. */
    const net::Net& mesh() const {
        const pdoc::Layer& l = P_->doc.layers[static_cast<size_t>(layer_)];
        if (!l.net.empty()) return l.net;
        if (netDraft_.empty() || draftOf_ != drawingHere()) {
            draftOf_ = drawingHere();
            const pick::Frame f = contents();
            netDraft_ = net::make(f.x0, f.y0, f.x1, f.y1, 8);
        }
        return netDraft_;
    }
    bool meshed() const { return P_ && !P_->doc.layers[static_cast<size_t>(layer_)].net.empty(); }
    /** A fazer a malha: o desenho vê-se em repouso, e o dedo põe, tira ou corta. Se não, o dedo mexe-lhe. */
    enum class Knit : int { Loop, Point, Drop, Cut, kCount };
    Knit knitter = Knit::Loop;
    int netMany = 8;                                           // quantos pontos ao longo do lado maior do desenho, ao fazer uma
    static constexpr int kFewMesh = 3;
    bool knitting() const { return moving_ == Moving::Net && knitting_; }
    void knit(bool on) { if (!canMove() || moving_ != Moving::Net) return; knitting_ = on; if (on && meshed()) netMany = net::across(mesh()); trail_.clear(); screenInvalid_ = true; }
    int meshAcross() const { return knitting() || mesh().web ? netMany : net::across(mesh()); }
    int meshKind() const { return meshed() ? mesh().kind : -1; }
    /** Uma malha feita sozinha: a que segue a forma do desenho, ou uma grade à volta dele. O que já se animou continua. */
    void generate(int kind) { if (!canMove() || !knitting()) return; previewNet(generated(meshed() ? mesh() : net::Net{}, kind, netMany)); endMotion(true); }
    /** Mais ou menos pontos. Numa malha feita à mão, só conta para os que ainda se vão pôr. Vê-se logo, e só fica em [endMotion]. */
    void previewMesh(int across) {
        if (!canMove() || moving_ != Moving::Net) return;
        netMany = std::max(kFewMesh, std::min(net::kMost, across));
        if (!meshed() && knitting()) return;
        const net::Net from = moveHeld_ && !netFrom_.empty() ? netFrom_ : mesh();
        if (from.kind == net::Own) return;
        if (from.kind == net::Auto) { previewNet(generated(from, net::Auto, netMany)); return; }
        previewNet(net::dense(from, netMany));
    }
    /** Tira a malha toda, com o que se animou com ela. */
    void dropMesh() { if (canMove() && meshed()) { previewNet({}); endMotion(true); } }
    /** Põe na malha o que está dentro do contorno [loop] (na folha da camada). */
    bool enclose(const std::vector<float>& loop) {
        if (!canMove() || !knitting()) return false;
        const float step = knitStep();
        float area = 0.f;
        for (size_t i = 0, n = loop.size() / 2, j = n - 1; i < n; j = i++) area += loop[j * 2] * loop[i * 2 + 1] - loop[i * 2] * loop[j * 2 + 1];
        if (loop.size() < 6 || std::fabs(area) * 0.5f < step * step * 0.5f) return false;
        const net::Net had = meshed() ? net::loosened(mesh()) : net::Net{};
        size_t rim = 0;
        const std::vector<float> none, more = net::seed({loop}, step, &rim, had.web ? had.web->pts : none);
        if (more.empty()) return false;
        net::Net n = net::added(had, more);
        n.many = netMany;
        const int first = static_cast<int>(had.size());
        std::vector<int> ring;
        for (size_t i = 0; i < rim; ++i) ring.push_back(first + static_cast<int>(i));
        if (had.empty()) net::fasten(n, ring, ink());
        // o que se liga a estes pontos por fora do contorno corta-se; e as ligações novas entre os que já lá estavam também
        const auto close = [&](float x, float y) {
            if (net::inside(loop, x, y)) return true;
            for (size_t i = 0, m = loop.size() / 2, j = m - 1; i < m; j = i++) {
                const float ex = loop[i * 2] - loop[j * 2], ey = loop[i * 2 + 1] - loop[j * 2 + 1], u = std::max(0.f, std::min(1.f, ((x - loop[j * 2]) * ex + (y - loop[j * 2 + 1]) * ey) / std::max(1e-9f, ex * ex + ey * ey)));
                if (std::hypot(loop[j * 2] + ex * u - x, loop[j * 2 + 1] + ey * u - y) < step * 0.3f) return true;
            }
            return false;
        };
        net::Net o = n;
        o.cuts.clear();
        net::trim(o, close);
        for (const auto& e : o.cuts) {
            const bool old = e.second < first;
            if (old && std::find(had.web->edges.begin(), had.web->edges.end(), e) != had.web->edges.end()) continue;
            if (!net::cut(n, e.first, e.second)) { n.cuts.push_back(e); std::inplace_merge(n.cuts.begin(), n.cuts.end() - 1, n.cuts.end()); }
        }
        previewNet(std::move(n));
        return true;
    }
    /** A distância entre os pontos que se vão pôr. */
    float knitStep() const { const pick::Frame f = contents(); return std::max(4.f, std::max(f.x1 - f.x0, f.y1 - f.y0) / static_cast<float>(netMany)); }
    void previewNet(net::Net n) {
        net::Net& at = P_->doc.layers[static_cast<size_t>(layer_)].net;
        if (!moveHeld_) { moveHeld_ = true; netFrom_ = at; }
        at = std::move(n);
        screenInvalid_ = true;
    }
    /** Onde há tinta no desenho, por alto. Lê-se uma vez por cada estado dele. */
    const net::Ink& ink() const {
        const int64_t d = drawingHere();
        if (inkOf_ == d && inkVersion_ == drawingVersion(d) && inkPlaced_ == placed_ && inkProject_ == projectSerial_ && !ink_.on.empty()) return ink_;
        inkOf_ = d; inkVersion_ = drawingVersion(d); inkPlaced_ = placed_; inkProject_ = projectSerial_;
        const pick::Frame f = contents();
        const float side = std::max(8.f, std::max(f.x1 - f.x0, f.y1 - f.y0));
        constexpr float kFine = 220.f, kRoom = 50.f;            // quadradinhos ao longo do desenho, e à volta dele
        ink_.cell = side / kFine;
        ink_.x0 = f.x0 - kRoom * ink_.cell; ink_.y0 = f.y0 - kRoom * ink_.cell;
        ink_.w = static_cast<int>(std::ceil((f.x1 - f.x0) / ink_.cell + 2.f * kRoom)); ink_.h = static_cast<int>(std::ceil((f.y1 - f.y0) / ink_.cell + 2.f * kRoom));
        ink_.on.assign(static_cast<size_t>(ink_.w) * static_cast<size_t>(ink_.h), 0);
        Xform X;
        X.scale = 1.f / ink_.cell; X.ox = -ink_.x0 / ink_.cell; X.oy = -ink_.y0 / ink_.cell;
        canvas::Layer L(ink_.w, ink_.h);
        dpaint::paintDrawing(*P_, d, L, true, &X);
        wand::detail::eachInk(L, [&](int x, int y, const uint8_t* p) { if (p[3] > 20) ink_.on[static_cast<size_t>(y) * static_cast<size_t>(ink_.w) + static_cast<size_t>(x)] = 1; });
        return ink_;
    }
    net::Net generated(const net::Net& from, int kind, int many) const {
        const pick::Frame f = contents();
        if (kind == net::Grid) return net::carried(from, net::make(f.x0, f.y0, f.x1, f.y1, many));
        const net::Ink& k = ink();
        const float step = std::max(4.f, std::max(f.x1 - f.x0, f.y1 - f.y0) / static_cast<float>(many)), margin = std::min(40.f, std::max(2.5f, 0.28f * step / k.cell));
        const std::vector<uint8_t> in = net::body(k, margin), wide = net::body(k, std::min(46.f, margin + 0.3f * step / k.cell));
        std::vector<std::vector<float>> loops;
        for (pdoc::Loop& l : wand::detail::outline(wand::detail::soften(in, k.w, k.h), k.w, k.h, 0.7f)) {
            if (l.off) continue;
            for (size_t i = 0; i < l.xy.size(); i += 2) { l.xy[i] = k.x0 + l.xy[i] * k.cell; l.xy[i + 1] = k.y0 + l.xy[i + 1] * k.cell; }
            loops.push_back(std::move(l.xy));
        }
        std::vector<float> p = net::seed(loops, step, nullptr);
        if (p.size() < 6) return net::carried(from, net::make(f.x0, f.y0, f.x1, f.y1, many));
        net::Net n = net::loose(net::Auto, std::move(p), many);
        net::trim(n, [&](float x, float y) {
            const int i = static_cast<int>((x - k.x0) / k.cell), j = static_cast<int>((y - k.y0) / k.cell);
            return i >= 0 && j >= 0 && i < k.w && j < k.h && wide[static_cast<size_t>(j) * static_cast<size_t>(k.w) + static_cast<size_t>(i)];
        });
        return net::carried(from, std::move(n));
    }
    bool kneading() const { return moving_ == Moving::Net && strokeActive_; }
    /** Onde se vê cada ponto da malha, na folha da camada, e como um passo ali se traduz num dela. */
    net::Look netLook(const net::Net& n) const {
        const bones::Ref skin = skinOf(P_->doc.layers[static_cast<size_t>(layer_)], frame_);
        return [&n, skin](size_t i, float x, float y) {
            net::Seen s{x, y, {1.f, 0.f, 0.f, 1.f}};
            if (!skin) return s;
            float rx, ry, ax, ay, bx, by;
            n.rest(i, &rx, &ry);
            skin->carry(rx, ry, x, y, &s.x, &s.y);
            skin->carry(rx, ry, x + 1.f, y, &ax, &ay); skin->carry(rx, ry, x, y + 1.f, &bx, &by);
            ax -= s.x; ay -= s.y; bx -= s.x; by -= s.y;
            const float det = ax * by - bx * ay;
            if (std::fabs(det) > 1e-4f) s.back = {by / det, -bx / det, -ay / det, ax / det};
            return s;
        };
    }
    /** O raio do pincel na folha da camada. Numa malha larga nunca é tão pequeno que não apanhe ponto nenhum. */
    float netRadius() const { const net::Net& n = mesh(); return std::max(netReach * dp / std::max(1e-6f, lens().scale), std::max(n.cellW(), n.cellH()) * 0.75f); }

    // ---------- o modo Boneco: um esqueleto para todas as camadas ----------
    bool puppet() const { return P_ && P_->doc.puppet; }
    /** Ao pôr os ossos: tocar neles diz quais mexem a camada escolhida. */
    bool tying = false;
    /** O osso [id] mexe a camada escolhida? */
    bool tied(int id) const { const std::vector<int32_t>& b = P_->doc.layers[static_cast<size_t>(layer_)].binds; return b.empty() || std::find(b.begin(), b.end(), id) != b.end(); }
    bool loose() const { const std::vector<int32_t>& b = P_->doc.layers[static_cast<size_t>(layer_)].binds; return !b.empty() && b.front() == pdoc::Doc::kLoose; }
    /** Liga ou desliga o osso [id] à camada; de "todos" passa a ser só esse. */
    void toggleTie(int id) {
        if (!canMove() || !puppet() || bones::find(rig(), id) < 0) return;
        const pdoc::Layer& l = P_->doc.layers[static_cast<size_t>(layer_)];
        std::vector<int32_t> b = loose() ? std::vector<int32_t>{} : l.binds;
        if (const auto it = std::find(b.begin(), b.end(), id); it != b.end()) b.erase(it); else b.push_back(id);
        if (b.empty()) b = {pdoc::Doc::kLoose};
        tie({{l.id, std::move(b)}});
    }
    const std::string& layerName() const { return P_->doc.layers[static_cast<size_t>(layer_)].name; }
    /** Passa à parte do corpo de cima (1) ou de baixo (-1). */
    void stepPart(int way) { for (int i = layer_ + way; i >= 0 && i < layerCount(); i += way) if (P_->doc.layers[static_cast<size_t>(i)].kind == 0) { setLayer(i); screenInvalid_ = true; return; } }
    /** Solta a camada do esqueleto, ou volta a segui-lo todo. */
    void toggleLoose() { if (canMove() && puppet()) tie({{layerId(), loose() ? std::vector<int32_t>{} : std::vector<int32_t>{pdoc::Doc::kLoose}}}); }
    void tie(const std::map<int64_t, std::vector<int32_t>>& ties) { ed_->setSkeleton(P_->doc.skeleton, ties); touched(); screenInvalid_ = true; }
    /** As partes do corpo: as camadas de desenho que têm alguma coisa, com a caixa do que têm. */
    std::vector<std::pair<int, dlasso::Box>> parts() const {
        std::vector<std::pair<int, dlasso::Box>> out;
        for (int i = 0; i < layerCount(); ++i) {
            const pdoc::Layer& l = P_->doc.layers[static_cast<size_t>(i)];
            if (l.kind != 0 || (!puppet() && i != layer_)) continue;
            const int64_t d = P_->doc.drawingAt(l, frame_);
            const float x0 = -8.f * W_, y0 = -8.f * H_, x1 = 9.f * W_, y1 = 9.f * H_, all[8] = {x0, y0, x1, y0, x1, y1, x0, y1};
            dlasso::Box b;
            if (d >= 0) dlasso::select(*P_, d, all, 4, {}, dlasso::Join::New, false, &b);
            if (!b.empty()) out.push_back({i, b});
        }
        return out;
    }
    /** Liga cada parte aos ossos que estão em cima dela; um osso que caiba em várias é da mais pequena. */
    bool autoTie() {
        if (!canMove() || !puppet() || rig().empty()) return false;
        const auto all = parts();
        if (all.size() < 2) return false;
        std::map<int64_t, std::vector<int32_t>> ties;
        const auto id = [&](size_t k) { return P_->doc.layers[static_cast<size_t>(all[k].first)].id; };
        for (const bones::Bone& b : rig()) {
            int best = -1;
            float most = 0.45f, least = 0.f;
            for (size_t k = 0; k < all.size(); ++k) {
                const dlasso::Box& x = all[k].second;
                int in = 0;
                for (int i = 0; i <= 20; ++i) { const float u = static_cast<float>(i) / 20.f, px = b.x0 + (b.x1 - b.x0) * u, py = b.y0 + (b.y1 - b.y0) * u; in += px >= x.x0 && px <= x.x1 && py >= x.y0 && py <= x.y1; }
                const float part = static_cast<float>(in) / 21.f, size = (x.x1 - x.x0) * (x.y1 - x.y0);
                if (part > most + 0.15f || (part > most - 0.15f && part >= 0.45f && (best < 0 || size < least))) { most = std::max(most, part); best = static_cast<int>(k); least = size; }
            }
            if (best >= 0) ties[id(static_cast<size_t>(best))].push_back(b.id);
        }
        for (size_t k = 0; k < all.size(); ++k) if (!ties.count(id(k))) {  // sem osso em cima: vai com o mais perto
            const dlasso::Box& x = all[k].second;
            const float cx = (x.x0 + x.x1) * 0.5f, cy = (x.y0 + x.y1) * 0.5f;
            float near = 1e30f;
            for (const bones::Bone& b : rig()) {
                const float dx = b.x1 - b.x0, dy = b.y1 - b.y0, u = std::max(0.f, std::min(1.f, ((cx - b.x0) * dx + (cy - b.y0) * dy) / std::max(1e-3f, dx * dx + dy * dy)));
                if (const float d = std::hypot(b.x0 + u * dx - cx, b.y0 + u * dy - cy); d < near) { near = d; ties[id(k)] = {b.id}; }
            }
        }
        tie(ties);
        return true;
    }
    /** Os ossos passam a ser estes. */
    void adopt(bones::Rig r) { if (canMove() && moving_ == Moving::Bones) keepRig(std::move(r)); }
    /** O osso escolhido (o id); -1 = nenhum. */
    int bone() const { return moving_ == Moving::Bones && bones::find(rig(), bone_) >= 0 ? bone_ : -1; }
    const bones::Bone* chosenBone() const { const int i = bones::find(rig(), bone()); return i < 0 ? nullptr : &rig()[static_cast<size_t>(i)]; }
    /** O que faz o dedo na ponta de um osso: leva-a com a cadeia toda, roda só esse osso, ou estica-o. */
    enum class Rigging : int { IK, FK, Stretch };
    Rigging rigging = Rigging::IK;
    /** Ao pôr os ossos: o dedo ajusta as juntas que já há, em vez de fazer ossos novos. */
    bool jointing = false;
    /** A ponta do osso escolhido está presa à folha neste frame? */
    bool pinnedHere() const { const bones::Bone* b = chosenBone(); return b && !b->goal.empty() && motion::at(b->goal, static_cast<float>(frame_)).alpha > 0.5f; }
    /** Prende ou solta a ponta do osso escolhido, deste frame em diante. */
    bool togglePin() {
        const int i = bones::find(rig(), bone());
        if (!canMove() || building() || i < 0) return false;
        bones::Rig r = started(rig());
        bones::pin(r, static_cast<size_t>(i), frame_, !pinnedHere());
        return keepRig(std::move(r));
    }
    /** O osso escolhido e os de trás dele dobram para algum lado? */
    bool canFlip() const { const int i = bones::find(rig(), bone()); return i >= 0 && !building() && bones::chain(rig(), static_cast<size_t>(i)).size() > 1; }
    /** Muda a pose deste frame com [f], que recebe os ossos e a pose; as pontas presas continuam presas (com [loose], o alvo vai com elas). */
    template <class F> bool repose(bool loose, const F& f) {
        if (!canMove() || moving_ != Moving::Bones || building()) return false;
        bones::Rig r = started(rig());
        const bones::Stance was = bones::stanceAt(r, static_cast<float>(frame_));
        bones::Stance now = was;
        f(r, now.poses);
        if (loose) {
            const std::vector<bones::Place> at = bones::places(r, now.poses);
            for (size_t i = 0; i < r.size(); ++i) { now.goals[i].dx = at[i].x1; now.goals[i].dy = at[i].y1; }
        } else bones::hold(r, was, now);
        bones::put(r, frame_, now);
        return keepRig(std::move(r));
    }
    bool flipBend() { if (!canFlip()) return false; const size_t i = static_cast<size_t>(bones::find(rig(), bone())); return repose(false, [&](const bones::Rig& r, std::vector<motion::Pose>& p) { bones::flip(r, p, bones::chain(r, i)); }); }
    bool copyPose() { if (moving_ != Moving::Bones || building()) return false; poseCopy_ = bones::stanceAt(rig(), static_cast<float>(frame_)).poses; return true; }
    bool canPastePose() const { return !poseCopy_.empty() && poseCopy_.size() == rig().size(); }
    bool pastePose() { return canPastePose() && repose(true, [&](const bones::Rig&, std::vector<motion::Pose>& p) { p = poseCopy_; }); }
    bool swapPose(bool mirror) { return repose(true, [&](const bones::Rig& r, std::vector<motion::Pose>& p) { p = bones::swapped(r, p, mirror); }); }
    bool restPose() { return repose(true, [&](const bones::Rig& r, std::vector<motion::Pose>& p) { p.assign(r.size(), {}); }); }
    /** Muda o osso escolhido (força, mola, limites…) com [f]; vê-se logo e só conta como um passo em [endMotion]. */
    template <class F> void previewBone(const F& f) {
        const int i = bones::find(rig(), bone());
        if (!canMove() || i < 0) return;
        bones::Rig r = rig();
        f(r[static_cast<size_t>(i)]);
        previewRig(std::move(r));
    }
    /** Tira o osso escolhido; os que saíam dele ficam. */
    bool removeBone() {
        if (!canMove() || !building() || bone() < 0) return false;
        bones::Rig r = rig();
        bones::remove(r, bone_);
        previewRig(std::move(r));
        endMotion(true);
        bone_ = -1;
        return true;
    }

    // ---------- a câmara em tempo real ----------
    /** Pronta: vê-se por ela, à espera do dedo. A rodar: a animação anda, o dedo leva a câmara, e tudo o que se vê fica gravado. */
    enum class Shoot : int { Off, Ready, Rolling };
    struct Finger { int id; float x, y; };
    Shoot shoot() const { return shoot_; }
    /** O frame em que se começou a gravar. */
    int shootFrom() const { return shot_.empty() ? frame_ : shot_.front().at; }
    void aim(bool on) {
        if (shoot_ == Shoot::Rolling) { cut(true); return; }
        if (on && !(canMove() && moving_ == Moving::Camera)) return;
        endMotion(true);
        shoot_ = on ? Shoot::Ready : Shoot::Off;
        shotFingers_.clear();
        screenInvalid_ = true;
    }

    /** [view] mostrava a folha; passa a mostrá-la pela câmara, no frame [frame]. Sem keyframes de câmara fica igual. */
    Xform through(const Xform& view, int64_t frame) const { return !P_ || P_->doc.camera.empty() ? view : view.after(motion::xformAt(P_->doc.camera, frame).inverse()); }
    /** Por onde se vê a folha: a vista e, a reproduzir, a câmara. */
    Xform seen() const { return shoot_ != Shoot::Off ? view_.after(shotXform().inverse()) : playing_ ? through(view_, frame_) : view_; }
    /** O papel no ecrã. A reproduzir com câmara vê-se só o quadro do vídeo, que não sai do sítio. */
    Paper paper() const {
        if (shoot_ == Shoot::Off && (!playing_ || P_->doc.camera.empty())) return {view_, static_cast<float>(W_), static_cast<float>(H_)};
        return {view_.after(Xform::shift(static_cast<float>(field_.fx), static_cast<float>(field_.fy))), static_cast<float>(field_.fw), static_cast<float>(field_.fh)};
    }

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
        const bool changed = screenInvalid_ || seen() != painted_ || frame_ != paintedFrame_ || revision_ != paintedRevision_ || onionKey != paintedOnion_;
        painted_ = seen();
        paintedFrame_ = frame_;
        paintedRevision_ = revision_;
        paintedOnion_ = onionKey;
        screenInvalid_ = false;
        return changed ? canvas::Rect{0, 0, vw_, vh_} : canvas::Rect{};
    }

    void touched() { dirty_ = true; ++revision_; }

    // ---------- laço ----------
    /** O que está escolhido: o desenho, a versão dele em que os índices valem, e a caixa. */
    struct Pick {
        int64_t drawing = -1;
        uint32_t version = 0;
        dlasso::Picked what;
        pick::Frame frame;
        std::shared_ptr<const wand::Area> area;  // a área da varinha nessa altura, e o frame dela
        int areaFrame = 0;
    };
    /** Por onde se corta (na folha): o risco em curva, ou o retângulo direito no ecrã. O que se vê é isto. */
    std::vector<float> lassoLine() const {
        if (!lassoRect || path_.size() < 4) return cut::smooth(path_, 0.2f / lens().scale);
        float ax, ay, bx, by;
        lens().apply(path_[0], path_[1], &ax, &ay);
        lens().apply(path_[path_.size() - 2], path_.back(), &bx, &by);
        std::vector<float> r = {ax, ay, bx, ay, bx, by, ax, by};
        for (size_t i = 0; i < 8; i += 2) toLayer(r[i], r[i + 1], &r[i], &r[i + 1]);
        return r;
    }
    bool idle() const { return P_ && !strokeActive_ && !playing_; }


    /** Por onde se desenha na camada ativa: a vista e o sítio para onde o movimento a levou neste frame. */
    Xform lens() const {
        if (!P_ || layer_ < 0 || layer_ >= layerCount() || (moving_ == Moving::Bones && puppet())) return view_;
        const motion::Motion& m = P_->doc.layers[static_cast<size_t>(layer_)].move;
        return m.empty() ? view_ : view_.after(motion::xformAt(m, frame_));
    }
    void toLayer(float x, float y, float* cx, float* cy) const { lens().invert(x, y, cx, cy); }

    // ---------- a câmara em tempo real ----------
    /** Onde está a câmara: onde o dedo a pôs ou, antes de se começar, onde está marcada neste frame. */
    Xform shotXform() const { const motion::Motion m = motionNow(); return motion::xform(shoot_ == Shoot::Rolling ? shotPose_ : motion::at(m, static_cast<float>(frame_)), m.px, m.py); }
    /** Até onde se grava: o fim do que está animado. Uma imagem parada não tem fim: grava-se enquanto houver dedo. */
    int shotEnd() const {
        pdoc::Animation a;
        a.layers = P_->doc.layers;
        a.sceneLength = P_->doc.sceneLength;
        const int n = a.length();
        return n > 1 && frame_ < n - 1 ? n - 1 : motion::kLastFrame;
    }
    void shootTouch(int action, int id, float x, float y, int64_t t) {
        if (action == Cancel) { if (shoot_ == Shoot::Rolling) cut(true); shotFingers_.clear(); return; }
        const auto f = std::find_if(shotFingers_.begin(), shotFingers_.end(), [&](const Finger& k) { return k.id == id; });
        if (action == Down) {
            if (f != shotFingers_.end() || shotFingers_.size() >= 2) return;
            shotFingers_.push_back({id, x, y});
            shotTurn_ = 0.f; shotTurning_ = false;
            if (shoot_ == Shoot::Ready) roll(t);
            return;
        }
        if (f == shotFingers_.end()) return;
        if (action == Move) {
            const std::vector<Finger> was = shotFingers_;
            f->x = x; f->y = y;
            follow(was);
            return;
        }
        shotFingers_.erase(f);
        shotTurn_ = 0.f; shotTurning_ = false;
        if (shotFingers_.empty()) {
            shotLeft_ = t; shotRest_ = frame_;
            if (!shot_.empty() && shot_.back().at == frame_) shot_.back().pose = shotPose_;  // fica onde o dedo a deixou
        }
    }
    /** O que se vê acompanha os dedos, como uma fotografia em cima da mesa: um arrasta, dois também aproximam e rodam. */
    void follow(const std::vector<Finger>& was) {
        if (shoot_ != Shoot::Rolling) return;
        const std::vector<Finger>& now = shotFingers_;
        Xform by;
        float turn = 0.f;
        if (now.size() == 1) by = Xform::shift(now[0].x - was[0].x, now[0].y - was[0].y);
        else {
            const float ax = was[1].x - was[0].x, ay = was[1].y - was[0].y, bx = now[1].x - now[0].x, b_y = now[1].y - now[0].y, near = 24.f * dp;
            const float cx = (was[0].x + was[1].x) * 0.5f, cy = (was[0].y + was[1].y) * 0.5f;
            turn = std::remainder(std::atan2(b_y, bx) - std::atan2(ay, ax), 6.2831853f);
            if (!shotTurning_) {  // aproximar nunca é bem a direito: só roda quando se vê que é isso que se quer
                shotTurn_ += turn;
                turn = 0.f;
                if (std::fabs(shotTurn_) > 0.2f) shotTurning_ = true;
            }
            by = Xform::shift((now[0].x + now[1].x) * 0.5f - cx, (now[0].y + now[1].y) * 0.5f - cy).after(Xform::around(cx, cy, std::max(near, std::hypot(bx, b_y)) / std::max(near, std::hypot(ax, ay)), turn));
        }
        const Xform cam = by.after(seen()).inverse().after(view_);
        if (cam.scale < 0.05f || cam.scale > 8.f) return;
        const motion::Motion m = motionNow();
        shotPose_ = motion::poseOf(cam, m.px, m.py, shotPose_.angle - turn, 1.f);
        shotMoved_ = true;
        screenInvalid_ = true;
    }
    void roll(int64_t t) {
        shotPose_ = poseNow();
        shot_.assign(1, motion::Key{});
        shot_[0].at = frame_; shot_[0].pose = shotPose_;
        shotEnd_ = shotEnd();
        shotMoved_ = false;
        shotLeft_ = t; shotRest_ = frame_;
        shoot_ = Shoot::Rolling;
        playing_ = true;
        playStartMs_ = t;
        playStartFrame_ = frame_;
        byEar_ = stage_.play(sound::atFrame(frame_, fps_), sound::atFrame(std::max(length(), shotEnd_ < motion::kLastFrame ? shotEnd_ + 1 : 0), fps_), t);
    }
    void shootOn(int64_t t) {
        const int64_t heard = byEar_ ? stage_.heard(t) : -1;
        if (heard < 0 && byEar_) { byEar_ = false; playStartMs_ = t; playStartFrame_ = frame_; }
        const int64_t f = heard >= 0 ? sound::frameAt(sound::atFrame(playStartFrame_, fps_) + heard, fps_) : playStartFrame_ + (t - playStartMs_) * fps_ / 1000;
        const int to = static_cast<int>(std::min<int64_t>(shotEnd_, f));
        if (to > shot_.back().at) { motion::Key k; k.at = to; k.pose = shotPose_; shot_.push_back(k); }
        frame_ = std::max(frame_, to);
        if (to >= shotEnd_) cut(true);
        else if (shotFingers_.empty() && t - shotLeft_ > 450) cut(true);  // há tempo de trocar de dedos sem parar de gravar
    }
    /** Corta: o que se gravou fica com poucos keyframes, num só passo de desfazer, e volta-se ao princípio para o ver. */
    void cut(bool keep) {
        stage_.stop();
        byEar_ = playing_ = false;
        shoot_ = Shoot::Off;
        if (shotFingers_.empty()) while (shot_.size() > 1 && shot_.back().at > shotRest_) shot_.pop_back();
        else if (shot_.back().at == frame_) shot_.back().pose = shotPose_;
        shotFingers_.clear();
        frame_ = shot_.front().at;
        screenInvalid_ = true;
        if (keep && shotMoved_ && shot_.size() > 1) {
            motion::Motion m = motionNow();
            const float size = std::hypot(static_cast<float>(field_.fw), static_cast<float>(field_.fh)) * 0.5f;
            motion::record(m, shot_, 0.5f, size, size * 0.004f, static_cast<float>(fps_) * 0.5f);
            previewMotion(std::move(m));
            endMotion(true);
        }
        shot_.clear();
    }
    /** O quadro do vídeo: branco à espera, vermelho a gravar. */
    void showShot(std::vector<marks::Mark>& out) const {
        const float x = static_cast<float>(field_.fx), y = static_cast<float>(field_.fy), w = static_cast<float>(field_.fw), h = static_cast<float>(field_.fh);
        float q[8];
        view_.apply(x, y, &q[0], &q[1]); view_.apply(x + w, y, &q[2], &q[3]); view_.apply(x + w, y + h, &q[4], &q[5]); view_.apply(x, y + h, &q[6], &q[7]);
        for (int i = 0; i < 4; ++i) { const int j = (i + 1) % 4; out.push_back({q[2 * i], q[2 * i + 1], q[2 * j], q[2 * j + 1], 1.2f * dp, shoot_ == Shoot::Rolling ? 0xFFE5483Du : 0xFF6E96FFu}); }
    }

    // ---------- movimento ----------
    bool canMove() const { return idle() && moving_ != Moving::Off; }
    /** Sem keyframes, o frame de onde se veio fica marcado tal como estava: basta mudar de frame e mexer para haver movimento. */
    motion::Motion started(motion::Motion m) const {
        if (m.empty() && cameFrom_ != frame_) motion::put(m, cameFrom_, {});
        return m;
    }
    /** O dedo parou em cima do ponto de rodar: leva-o a ele, e não ao desenho. */
    void holdPivot(int64_t t) {
        if (!strokeActive_ || used_ != Tool::Move || !onPivot_ || roamed_ || ptrs_.size() != 1 || t - heldFrom_ < 350) return;
        onPivot_ = false;
        grab_ = pick::Hinge;
        screenInvalid_ = true;
    }
    /** Muda o movimento em que se está a mexer: o da camada, o da câmara, ou o de cada osso. */
    template <class F> void change(const F& f) {
        if (moving_ == Moving::Bones) {
            bones::Rig r = rig();
            for (bones::Bone& b : r) { f(b.move); if (!b.goal.empty()) f(b.goal); }
            previewRig(std::move(r));
            return;
        }
        if (moving_ == Moving::Net) {
            net::Net n = mesh();
            if (n.keys.empty()) net::put(n, frame_, std::vector<float>(n.size() * 2, 0.f));  // só se marca, em repouso
            motion::Motion m = net::timeline(n);
            if (mesh().keys.empty() && !m.empty()) m.keys.clear();
            f(m);
            net::timed(n, m);
            previewNet(std::move(n));
            return;
        }
        motion::Motion m = motionNow();
        f(m);
        previewMotion(std::move(m));
    }
    void previewRig(bones::Rig r) {
        bones::Rig& at = ownRig();
        if (!moveHeld_) { moveHeld_ = true; rigFrom_ = at; }
        at = std::move(r);
        screenInvalid_ = true;
    }
    bool keepRig(bones::Rig r) { previewRig(std::move(r)); endMotion(true); return true; }
    /** Sem keyframes, o frame de onde se veio fica marcado em repouso: muda-se de frame, mexe-se, e já anda. */
    bones::Rig started(bones::Rig r) const {
        if (!r.empty() && r.front().move.empty() && cameFrom_ != frame_) bones::put(r, cameFrom_, std::vector<motion::Pose>(r.size()));
        return r;
    }
    /** Onde se vêem os ossos: em repouso a pô-los, na pose do frame a mexê-los. */
    std::vector<bones::Place> bonesNow() const { const bones::Rig& r = rig(); return building() ? bones::places(r, std::vector<motion::Pose>(r.size())) : bones::placesAt(r, static_cast<float>(frame_), !playing_); }
    enum class Hold : int { None, New, Joint, Tip, Turn, Reach, Carry };
    static constexpr float kGrab = 20.f;  // dp
    /** O que está debaixo do dedo: a ponta de um osso, onde começa um que não sai de outro, ou o meio dele. */
    struct Grip { int bone = -1; Hold what = Hold::None; };
    Grip gripAt(float x, float y) const {
        const bones::Rig& r = rig();
        const std::vector<bones::Place> at = bonesNow();
        const Xform X = lens();
        Grip g;
        float near = kGrab * dp;
        const auto spot = [&](float px, float py, int i, Hold what, float more) {
            X.apply(px, py, &px, &py);
            const float d = std::hypot(px - x, py - y) + more;
            if (d < near) { near = d; g = {i, what}; }
        };
        for (size_t i = 0; i < r.size(); ++i) {
            spot(at[i].x1, at[i].y1, static_cast<int>(i), Hold::Reach, 0.f);
            if (r[i].parent < 0) spot(at[i].x0, at[i].y0, static_cast<int>(i), Hold::Carry, 0.f);
        }
        if (g.bone >= 0) return g;
        for (size_t i = 0; i < r.size(); ++i) {
            float ax, ay, bx, by;
            X.apply(at[i].x0, at[i].y0, &ax, &ay); X.apply(at[i].x1, at[i].y1, &bx, &by);
            const float dx = bx - ax, dy = by - ay, u = std::max(0.f, std::min(1.f, ((x - ax) * dx + (y - ay) * dy) / std::max(1e-3f, dx * dx + dy * dy)));
            const float d = std::hypot(ax + u * dx - x, ay + u * dy - y);
            if (d < near) { near = d; g = {static_cast<int>(i), Hold::Turn}; }
        }
        return g;
    }
    void beginBone(int id, float x, float y) {
        const Grip g = gripAt(x, y);
        rigBase_ = rig();
        hold_ = Hold::None;
        if (building() && tying) {
            grabbed_ = g.bone < 0 ? -1 : rigBase_[static_cast<size_t>(g.bone)].id;
        } else if (building()) {
            // da ponta de um osso sai outro, preso a ele; no início de um osso mexe-se a junta; no meio escolhe-se; no vazio começa um solto
            hold_ = g.what == Hold::Carry ? Hold::Joint : g.what == Hold::Turn ? Hold::None : !jointing ? Hold::New : g.what == Hold::Reach ? Hold::Tip : Hold::None;
            grabbed_ = g.bone < 0 ? -1 : rigBase_[static_cast<size_t>(g.bone)].id;
            toLayer(x, y, &fromX_, &fromY_);
            if (g.what == Hold::Reach) { fromX_ = rigBase_[static_cast<size_t>(g.bone)].x1; fromY_ = rigBase_[static_cast<size_t>(g.bone)].y1; }
        } else if (g.bone >= 0) {
            hold_ = g.what;
            grabbed_ = rigBase_[static_cast<size_t>(g.bone)].id;
            bone_ = grabbed_;
            rigBase_ = started(std::move(rigBase_));
            bent_ = bones::stanceAt(rigBase_, static_cast<float>(frame_));
            toLayer(x, y, &fromX_, &fromY_);
        }
        used_ = Tool::Move;
        strokeId_ = id;
        strokeActive_ = true;
        roamed_ = false;
        downX_ = x; downY_ = y;
        turned_ = turnedAt_ = 0.f;
        screenInvalid_ = true;
    }
    void followBone(float x, float y) {
        if (!roamed_) {
            if (std::hypot(x - downX_, y - downY_) <= 4.f * dp) return;
            roamed_ = true;
        }
        float px, py;
        toLayer(x, y, &px, &py);
        bones::Rig r = rigBase_;
        if (building()) {
            if (hold_ == Hold::New) {
                bone_ = bones::add(r, grabbed_, fromX_, fromY_, px, py);
                if (bone_ < 0) r = rigBase_;
            } else if (hold_ == Hold::Joint) {
                bones::Bone& b = r[static_cast<size_t>(bones::find(r, grabbed_))];
                if (std::hypot(b.x1 - px, b.y1 - py) >= bones::kShortest) { b.x0 = px; b.y0 = py; }
                bone_ = grabbed_;
            } else if (hold_ == Hold::Tip) {  // a junta: a ponta de um e o começo dos que saem dela
                const size_t i = static_cast<size_t>(bones::find(r, grabbed_));
                const float ox = r[i].x1, oy = r[i].y1;
                r[i].x1 = px; r[i].y1 = py;
                bool fine = r[i].length() >= bones::kShortest;
                for (bones::Bone& b : r) if (b.parent == grabbed_ && std::hypot(b.x0 - ox, b.y0 - oy) < 0.01f) { b.x0 = px; b.y0 = py; fine = fine && b.length() >= bones::kShortest; }
                if (!fine) return;
                bone_ = grabbed_;
            }
            previewRig(std::move(r));
            return;
        }
        if (hold_ == Hold::None) return;
        const size_t i = static_cast<size_t>(bones::find(r, grabbed_));
        bones::Stance now = bent_;
        const bones::Place at = bones::places(r, bent_.poses)[i];
        const float tx = at.x1 + px - fromX_, ty = at.y1 + py - fromY_;
        if (hold_ == Hold::Carry) bones::carry(r, now.poses, i, at.x0 + px - fromX_, at.y0 + py - fromY_);
        else if (hold_ == Hold::Reach && bones::pinned(bent_, static_cast<int>(i)) > 0.f) { now.goals[i].dx = tx; now.goals[i].dy = ty; }  // presa: leva-se o sítio a que está presa
        else if (hold_ == Hold::Reach && rigging == Rigging::IK) bones::reach(r, now.poses, i, tx, ty);
        else if (hold_ == Hold::Reach && rigging == Rigging::Stretch) bones::stretch(r, now.poses, i, tx, ty);
        else {  // roda com o dedo, contando as voltas todas
            const float to = std::atan2(py - at.y0, px - at.x0) - std::atan2(fromY_ - at.y0, fromX_ - at.x0);
            turned_ += std::remainder(to - turnedAt_, 6.2831853f);
            turnedAt_ = to;
            now.poses[i].angle = bones::held(r[i], now.poses[i].angle + turned_);
        }
        bones::hold(r, bent_, now);
        bones::put(r, frame_, now);
        previewRig(std::move(r));
    }
    void endBone(float x, float y) {
        followBone(x, y);
        if (building() && tying) { strokeActive_ = false; if (!roamed_ && grabbed_ >= 0) toggleTie(grabbed_); hold_ = Hold::None; return; }
        if (building() && !roamed_) { const Grip g = gripAt(x, y); bone_ = g.bone < 0 || rig()[static_cast<size_t>(g.bone)].id == bone_ ? -1 : rig()[static_cast<size_t>(g.bone)].id; }
        if (!building() && !roamed_ && hold_ == Hold::None) bone_ = -1;  // tocar no vazio larga o osso
        hold_ = Hold::None;
        endMotion(true);
    }
    /** Cada osso é uma forma larga onde começa e fina na ponta, com uma bola em cada junta. */
    void showBones(std::vector<marks::Mark>& out) const {
        const bones::Rig& r = rig();
        const std::vector<bones::Place> at = bonesNow();
        const Xform X = lens();
        const auto shape = [&](size_t i, float more, uint32_t c) {
            float ax, ay, bx, by;
            X.apply(at[i].x0, at[i].y0, &ax, &ay); X.apply(at[i].x1, at[i].y1, &bx, &by);
            const float len = std::max(1e-3f, std::hypot(bx - ax, by - ay)), ux = (bx - ax) / len, uy = (by - ay) / len, wide = std::min(5.f * dp, len * 0.2f), k = std::min(12.f * dp, len * 0.25f);
            const float kx = ax + ux * k, ky = ay + uy * k;
            for (const float s : {-1.f, 1.f}) {
                out.push_back({ax, ay, kx - uy * wide * s, ky + ux * wide * s, 0.6f * dp + more, c});
                out.push_back({kx - uy * wide * s, ky + ux * wide * s, bx, by, 0.6f * dp + more, c});
            }
        };
        for (size_t i = 0; i < r.size(); ++i) shape(i, 0.7f * dp, 0xD0101318u);
        for (size_t i = 0; i < r.size(); ++i) shape(i, 0.f, building() && tying ? (tied(r[i].id) ? 0xFFFFC53Du : 0xFF6A6E78u) : r[i].id == bone_ ? 0xFFFFFFFFu : 0xFF6E96FFu);
        for (size_t i = 0; i < r.size(); ++i) {
            float x, y;
            X.apply(at[i].x1, at[i].y1, &x, &y);
            marks::dot(out, x, y, 3.5f * dp, 0.8f * dp);
            if (!building() && !r[i].goal.empty() && motion::at(r[i].goal, static_cast<float>(frame_)).alpha > 0.5f) {  // presa: um quadrado à volta
                const float k = 7.f * dp;
                for (const auto& [w, c] : {std::pair<float, uint32_t>{1.8f * dp, 0xD0101318u}, {1.f * dp, 0xFFFFC53Du}})
                    for (const auto& [ax, ay, bx, by] : {std::tuple<float, float, float, float>{-k, -k, k, -k}, {k, -k, k, k}, {k, k, -k, k}, {-k, k, -k, -k}}) out.push_back({x + ax, y + ay, x + bx, y + by, w, c});
            }
            if (building() && r[i].limited && r[i].id == bone_) {  // até onde roda
                float jx, jy;
                X.apply(at[i].x0, at[i].y0, &jx, &jy);
                const float base = std::atan2(y - jy, x - jx), len = std::min(34.f * dp, std::hypot(x - jx, y - jy));
                float lx = jx, ly = jy;
                for (int k = 0; k <= 24; ++k) {
                    const float a = base + r[i].low + (r[i].high - r[i].low) * static_cast<float>(k) / 24.f, nx = jx + len * std::cos(a), ny = jy + len * std::sin(a);
                    out.push_back({lx, ly, nx, ny, 0.9f * dp, 0xFFFFC53Du});
                    lx = nx; ly = ny;
                }
                out.push_back({lx, ly, jx, jy, 0.9f * dp, 0xFFFFC53Du});
            }
            if (r[i].parent >= 0) continue;
            X.apply(at[i].x0, at[i].y0, &x, &y);
            marks::dot(out, x, y, 5.f * dp, 0.8f * dp);
            out.push_back({x, y, x, y, 3.f * dp, 0xFF6E96FFu});
        }
    }
    // ---------- o dedo na malha ----------
    /** A fazer a malha: contornar, pôr (um toque, ou uma fila deles a arrastar), levar, tirar e cortar. */
    void beginKnit(int id, float x, float y) {
        used_ = Tool::Move;
        strokeId_ = id;
        strokeActive_ = true;
        roamed_ = false;
        downX_ = x; downY_ = y;
        toLayer(x, y, &kneadX_, &kneadY_);
        trail_ = {kneadX_, kneadY_};
        kneaded_ = -1;
        if (knitter == Knit::Point) {
            const net::Net n = meshed() ? net::loosened(mesh()) : net::Net{};
            kneaded_ = grabbedPoint(n, kGrab * dp);
            if (kneaded_ < 0 && n.size() < net::kMostPoints) previewNet(net::added(n, {kneadX_, kneadY_}));
        } else if (knitter == Knit::Drop) dropPoints();
        screenInvalid_ = true;
    }
    int grabbedPoint(const net::Net& n, float reach) const {
        if (n.empty()) return -1;
        return net::nearest(n, std::vector<float>(n.size() * 2, 0.f), [](size_t, float px, float py) { return net::Seen{px, py, {1.f, 0.f, 0.f, 1.f}}; }, kneadX_, kneadY_, reach / std::max(1e-6f, lens().scale));
    }
    void dropPoints() {
        while (meshed()) {
            const net::Net n = net::loosened(mesh());
            const int i = grabbedPoint(n, 12.f * dp);
            if (i < 0) return;
            previewNet(net::without(n, static_cast<size_t>(i)));
        }
    }
    void followKnit(float x, float y) {
        float px, py;
        toLayer(x, y, &px, &py);
        const float wasX = kneadX_, wasY = kneadY_;
        screenInvalid_ = true;
        if (knitter == Knit::Point && kneaded_ >= 0) {
            if (!roamed_ && std::hypot(x - downX_, y - downY_) <= 4.f * dp) return;
            if (!roamed_) { roamed_ = true; kneadX_ = px; kneadY_ = py; return; }
            const net::Net n = net::loosened(mesh());
            const size_t i = static_cast<size_t>(kneaded_);
            float rx, ry;
            n.rest(i, &rx, &ry);
            previewNet(net::placed(n, i, rx + px - kneadX_, ry + py - kneadY_));
            kneadX_ = px; kneadY_ = py;
            return;
        }
        if (knitter == Knit::Point) {                            // uma fila de pontos atrás do dedo
            const float step = knitStep(), far = std::hypot(px - wasX, py - wasY);
            for (int k = 1; k <= static_cast<int>(far / step) && meshed() && mesh().size() < net::kMostPoints; ++k) {
                kneadX_ = wasX + (px - wasX) * step * static_cast<float>(k) / far; kneadY_ = wasY + (py - wasY) * step * static_cast<float>(k) / far;
                if (grabbedPoint(mesh(), step * 0.4f * lens().scale) < 0) previewNet(net::added(net::loosened(mesh()), {kneadX_, kneadY_}));
            }
            return;
        }
        const float far = std::hypot(px - wasX, py - wasY);
        if (far * lens().scale < 2.f * dp) return;
        const int steps = knitter == Knit::Drop ? std::max(1, std::min(64, static_cast<int>(far * lens().scale / (8.f * dp)))) : 1;
        for (int k = 1; k <= steps; ++k) {
            kneadX_ = wasX + (px - wasX) * static_cast<float>(k) / static_cast<float>(steps); kneadY_ = wasY + (py - wasY) * static_cast<float>(k) / static_cast<float>(steps);
            if (knitter == Knit::Drop) dropPoints();
        }
        trail_.push_back(px); trail_.push_back(py);
        if (knitter == Knit::Cut && meshed()) { net::Net n = net::loosened(mesh()); if (net::snip(n, wasX, wasY, px, py)) previewNet(std::move(n)); }
    }
    void beginKnead(int id, float x, float y, int64_t t) {
        used_ = Tool::Move;
        strokeId_ = id;
        strokeActive_ = true;
        roamed_ = false;
        downX_ = x; downY_ = y;
        toLayer(x, y, &kneadX_, &kneadY_);
        kneadMs_ = t;
        clay_ = net::formAt(mesh(), static_cast<float>(frame_));
        kneaded_ = -1;
        { const net::Net& n = mesh(); part_ = net::island(n, n.cuts.empty() ? -1 : net::nearest(n, clay_, netLook(n), kneadX_, kneadY_, 1e30f)); }
        if (kneader == net::Brush::Pull) {
            const net::Net n = mesh();
            kneaded_ = net::nearest(n, clay_, netLook(n), kneadX_, kneadY_, std::max(kGrab * dp / std::max(1e-6f, lens().scale), std::max(n.cellW(), n.cellH()) * 0.6f));
            if (kneaded_ >= 0 && n.stuck(static_cast<size_t>(kneaded_))) kneaded_ = -1;
        } else {
            if (kneader == net::Brush::Hold) {                    // começar num ponto preso solta; num solto prende
                const net::Net& n = mesh();
                const int near = net::nearest(n, clay_, netLook(n), kneadX_, kneadY_, netRadius());
                freeing_ = near >= 0 && n.stuck(static_cast<size_t>(near));
            }
            knead(0.f, 0.f, 0.03f);
        }
        screenInvalid_ = true;
    }
    void followKnead(float x, float y) {
        float px, py;
        toLayer(x, y, &px, &py);
        if (kneader == net::Brush::Pull) {
            if (!roamed_ && std::hypot(x - downX_, y - downY_) <= 4.f * dp) return;
            if (!roamed_) { roamed_ = true; kneadX_ = px; kneadY_ = py; }
            if (kneaded_ < 0) return;
            const net::Net n = mesh();
            const size_t i = static_cast<size_t>(kneaded_);
            float rx, ry;
            n.rest(i, &rx, &ry);
            const net::Seen s = netLook(n)(i, rx + clay_[i * 2], ry + clay_[i * 2 + 1]);
            clay_[i * 2] += s.back[0] * (px - kneadX_) + s.back[1] * (py - kneadY_);
            clay_[i * 2 + 1] += s.back[2] * (px - kneadX_) + s.back[3] * (py - kneadY_);
            kneadX_ = px; kneadY_ = py;
            mould();
            return;
        }
        // de passos curtos, para um dedo depressa fazer o mesmo que um devagar
        const float r = netRadius(), dx = px - kneadX_, dy = py - kneadY_, far = std::hypot(dx, dy);
        if (far <= 0.f) return;
        const int steps = std::max(1, std::min(64, static_cast<int>(std::ceil(far / (r * 0.2f)))));
        for (int k = 0; k < steps; ++k) { kneadX_ += dx / static_cast<float>(steps); kneadY_ += dy / static_cast<float>(steps); knead(dx / static_cast<float>(steps), dy / static_cast<float>(steps), 0.f); }
    }
    /** Inchar, encolher, torcer, alisar e repor fazem mais enquanto o dedo lá está. */
    void kneadOn(int64_t t) {
        if (moving_ != Moving::Net || knitting() || !strokeActive_ || used_ != Tool::Move || kneader == net::Brush::Pull || kneader == net::Brush::Smudge || kneader == net::Brush::Hold) return;
        const float dt = static_cast<float>(std::max<int64_t>(0, std::min<int64_t>(50, t - kneadMs_))) * 0.001f;
        kneadMs_ = t;
        if (dt > 0.f) knead(0.f, 0.f, dt);
    }
    void knead(float dx, float dy, float dt) {
        const net::Net& n = mesh();
        const net::Look look = netLook(n);
        net::Dab d{kneadX_, kneadY_, netRadius(), dx, dy, 1.f};
        if (kneader == net::Brush::Hold) {                          // prende, ou solta, os pontos por onde passa
            net::Net o = started(n);
            if (o.held.empty()) o.held.assign(o.size(), 0);
            for (size_t i = 0; i < o.size(); ++i) {
                float x, y;
                o.rest(i, &x, &y);
                const net::Seen s = look(i, x + clay_[i * 2], y + clay_[i * 2 + 1]);
                if (std::hypot(s.x - d.x, s.y - d.y) < d.r) o.held[i] = freeing_ ? 0 : 1;
            }
            if (std::none_of(o.held.begin(), o.held.end(), [](uint8_t v) { return v != 0; })) o.held.clear();
            previewNet(std::move(o));
            return;
        }
        const float force = 0.1f + 0.9f * netForce;
        d.much = kneader == net::Brush::Smudge ? force : 1.f - std::exp(-dt * force * (kneader == net::Brush::Relax || kneader == net::Brush::Restore ? 14.f : 2.f));
        if (d.much <= 0.f) return;
        if (!n.cuts.empty()) {                                    // só a parte onde o dedo pousou
            net::Net part = n;
            part.held.resize(n.size(), 0);
            for (size_t i = 0; i < n.size(); ++i) if (!part_[i]) part.held[i] = 1;
            net::paint(part, clay_, kneader, d, look);
        } else net::paint(n, clay_, kneader, d, look);
        mould();
    }
    net::Net started(net::Net n) const {
        if (n.keys.empty() && cameFrom_ != frame_ && kneader != net::Brush::Hold) net::put(n, cameFrom_, std::vector<float>(n.size() * 2, 0.f));
        return n;
    }
    /** A forma que está na mão fica marcada neste frame. */
    void mould() {
        net::Net n = started(mesh());
        net::put(n, frame_, clay_);
        previewNet(std::move(n));
    }
    void showNet(std::vector<marks::Mark>& out) const {
        if (knitting() && trail_.size() > 2 && knitter != Knit::Point) {   // o risco do dedo
            const Xform T = lens();
            for (size_t i = 0; i + 3 < trail_.size(); i += 2) { float a, b, c, d; T.apply(trail_[i], trail_[i + 1], &a, &b); T.apply(trail_[i + 2], trail_[i + 3], &c, &d); out.push_back({a, b, c, d, 1.6f * dp, 0x80101418u}); out.push_back({a, b, c, d, 0.9f * dp, knitter == Knit::Loop ? 0xFF4F7BF2u : 0xFFE5483Du}); }
        }
        if (knitting() && !meshed()) return;                       // ainda não há nenhuma
        const net::Net& n = mesh();
        const std::vector<float> d = knitting() ? std::vector<float>(n.size() * 2, 0.f) : strokeActive_ && clay_.size() == n.size() * 2 ? clay_ : net::formAt(n, static_cast<float>(frame_));
        const net::Bent bent(n, d);
        const bones::Ref skin = skinOf(P_->doc.layers[static_cast<size_t>(layer_)], frame_);
        const Xform X = lens();
        const auto at = [&](float x, float y, float* p) {
            float mx, my;
            bent.apply(x, y, &mx, &my);
            if (skin) skin->carry(x, y, mx, my, &mx, &my);
            X.apply(mx, my, &p[0], &p[1]);
        };
        const int parts = std::max(n.cols, n.rows) <= 10 ? 4 : std::max(n.cols, n.rows) <= 18 ? 2 : 1;
        const auto line = [&](float x0, float y0, float x1, float y1, int cells, float r, uint32_t c) {
            float p[2], q[2];
            at(x0, y0, p);
            for (int k = 1; k <= cells * parts; ++k) { const float u = static_cast<float>(k) / static_cast<float>(cells * parts); at(x0 + (x1 - x0) * u, y0 + (y1 - y0) * u, q); out.push_back({p[0], p[1], q[0], q[1], r, c}); p[0] = q[0]; p[1] = q[1]; }
        };
        for (const bool dark : {true, false}) {                   // escuro por baixo e claro por cima: vê-se em qualquer desenho
            const float r = (dark ? 0.9f : 0.45f) * dp;
            const uint32_t c = dark ? 0x50101418u : 0xE66E96FFu;
            if (n.web) {
                const net::Weave& w = *n.web;
                const int pieces = knitting() || w.edges.size() > 900 ? 1 : w.edges.size() > 350 ? 2 : 4;
                for (const auto& [a, b] : w.edges) {
                    if (net::cut(n, a, b)) continue;
                    float p[2], q[2];
                    at(w.x(a), w.y(a), p);
                    for (int k = 1; k <= pieces; ++k) { const float u = static_cast<float>(k) / static_cast<float>(pieces); at(w.x(a) + (w.x(b) - w.x(a)) * u, w.y(a) + (w.y(b) - w.y(a)) * u, q); out.push_back({p[0], p[1], q[0], q[1], r, c}); p[0] = q[0]; p[1] = q[1]; }
                }
                continue;
            }
            for (int i = 0; i <= n.cols; ++i) { const float x = n.x0 + n.cellW() * static_cast<float>(i); line(x, n.y0, x, n.y1, n.rows, r, c); }
            for (int j = 0; j <= n.rows; ++j) { const float y = n.y0 + n.cellH() * static_cast<float>(j); line(n.x0, y, n.x1, y, n.cols, r, c); }
        }
        for (size_t i = 0; i < n.size(); ++i) {
            const bool stuck = n.stuck(i), mine = static_cast<int>(i) == kneaded_ && strokeActive_;
            if (!stuck && !knitting() && kneader != net::Brush::Pull) continue;
            float x, y, p[2];
            n.rest(i, &x, &y);
            at(x, y, p);
            const float r = (mine ? 5.5f : stuck ? 3.6f : n.size() > 200 ? 2.f : 3.f) * dp;
            out.push_back({p[0], p[1], p[0], p[1], r + 0.8f * dp, 0xFF16181Cu});
            out.push_back({p[0], p[1], p[0], p[1], r, stuck ? 0xFFFFC53Du : mine ? 0xFF4F7BF2u : 0xFFFFFFFFu});
        }
        if (strokeActive_ && !knitting() && kneader != net::Brush::Pull) {         // até onde chega o pincel
            float cx, cy;
            X.apply(kneadX_, kneadY_, &cx, &cy);
            const float r = netRadius() * X.scale;
            for (const bool dark : {true, false}) for (int k = 0; k < 48; ++k) {
                const float a = 6.2831853f * static_cast<float>(k) / 48.f, b = 6.2831853f * static_cast<float>(k + 1) / 48.f;
                out.push_back({cx + r * std::cos(a), cy + r * std::sin(a), cx + r * std::cos(b), cy + r * std::sin(b), (dark ? 1.2f : 0.6f) * dp, dark ? 0x80101418u : 0xFFFFFFFFu});
            }
        }
    }
    void previewMotion(motion::Motion m) {
        motion::Motion& at = moving_ == Moving::Camera ? P_->doc.camera : P_->doc.layers[static_cast<size_t>(layer_)].move;
        if (!moveHeld_) { moveHeld_ = true; moveFrom_ = at; }
        at = std::move(m);
        screenInvalid_ = true;
    }
    /** A caixa do que se move, no sítio de onde partiu: o quadro do vídeo, ou o desenho que se vê (em branco, o quadro também). */
    pick::Frame contents() const {
        pick::Frame f;
        f.sides = false;
        f.pad = 0.f;
        f.x0 = static_cast<float>(field_.fx); f.y0 = static_cast<float>(field_.fy);
        f.x1 = f.x0 + static_cast<float>(field_.fw); f.y1 = f.y0 + static_cast<float>(field_.fh);
        if (moving_ == Moving::Camera) { f.pivot = false; return f; }
        const int64_t d = drawingHere();
        if (d < 0) return f;
        if (d != boxOf_ || drawingVersion(d) != boxVersion_) {
            boxOf_ = d; boxVersion_ = drawingVersion(d);
            const float x0 = -8.f * W_, y0 = -8.f * H_, x1 = 9.f * W_, y1 = 9.f * H_, all[8] = {x0, y0, x1, y0, x1, y1, x0, y1};
            box_ = {};
            dlasso::select(*P_, d, all, 4, {}, dlasso::Join::New, false, &box_);
        }
        if (box_.empty()) return f;
        f.pad = 8.f;
        f.x0 = box_.x0; f.y0 = box_.y0; f.x1 = box_.x1; f.y1 = box_.y1;
        return f;
    }
    /** A mesma caixa onde ela está agora. */
    pick::Frame moveFrame() const {
        const motion::Motion m = motionNow();
        pick::Frame f = contents();
        f.pose = motion::xformAt(m, frame_);
        f.hinged = moving_ == Moving::Layer;
        f.hx = m.px; f.hy = m.py;
        return f;
    }
    /** O caminho (um ponto por frame, uma bola por keyframe) e a caixa com as pegas. */
    void showMotion(std::vector<marks::Mark>& out) const {
        const motion::Motion m = motionNow();
        const bool busy = strokeActive_;
        if (m.keys.size() > 1) {
            const auto spot = [&](float t, float* x, float* y) { motion::xform(motion::at(m, t), m.px, m.py).apply(m.px, m.py, x, y); view_.apply(*x, *y, x, y); };
            const int from = m.keys.front().at, to = m.keys.back().at, step = std::max(1, (to - from) / 240);
            std::vector<float> xy;
            for (int t = from; t < to + step; t += step) {
                float x, y;
                spot(static_cast<float>(std::min(t, to)), &x, &y);
                xy.push_back(x); xy.push_back(y);
            }
            marks::line(out, xy, 0.4f * dp, 0.3f * dp, 0.f, false, static_cast<float>(vw_), static_cast<float>(vh_));
            float wx = -1e9f, wy = -1e9f;
            for (size_t i = 0; i + 1 < xy.size(); i += 2) {  // os pontos dizem a velocidade: juntos, devagar
                if (std::hypot(xy[i] - wx, xy[i + 1] - wy) < 3.f * dp) continue;
                wx = xy[i]; wy = xy[i + 1];
                marks::dot(out, wx, wy, 1.1f * dp, 0.6f * dp);
            }
            for (const motion::Key& k : m.keys) {
                float x, y;
                spot(static_cast<float>(k.at), &x, &y);
                marks::dot(out, x, y, 3.5f * dp, 0.8f * dp);
                if (k.at == frame_) out.push_back({x, y, x, y, 2.f * dp, 0xFF6E96FFu});
            }
        }
        const pick::Frame f = moveFrame();
        pick::show(out, f, view_, dp, busy);
        if (busy && grab_ == pick::Hinge) {  // o ponto vai com o dedo
            const pick::OnScreen o = pick::onScreen(f, view_, dp);
            marks::dot(out, o.p[18], o.p[19], 7.f * dp, 0.9f * dp);
            out.push_back({o.p[18], o.p[19], o.p[18], o.p[19], 4.5f * dp, 0xFF6E96FFu});
        }
    }
    void beginMove(int id, float x, float y, int64_t t) {
        if (playing_) return;
        if (moving_ != Moving::Camera && hidden()) { refusing_ = true; return; }
        endMotion(true);
        if (moving_ == Moving::Bones) { beginBone(id, x, y); return; }
        if (moving_ == Moving::Net) { if (knitting()) beginKnit(id, x, y); else beginKnead(id, x, y, t); return; }
        used_ = Tool::Move;
        moveBox_ = moveFrame();
        grab_ = pick::hit(moveBox_, view_, dp, x, y);
        onPivot_ = grab_ == pick::Hinge;  // arrastar pelo meio do desenho move-o; o ponto, só depois de parar em cima dele
        heldFrom_ = t;
        if (grab_ == pick::None || onPivot_) grab_ = pick::Body;  // o dedo não precisa de acertar no desenho
        strokeId_ = id;
        strokeActive_ = true;
        roamed_ = false;
        turned_ = turnedAt_ = 0.f;
        downX_ = x; downY_ = y;
        moveBase_ = started(motionNow());
        movePose_ = poseNow();
    }
    void followMove(float x, float y) {
        if (moving_ == Moving::Bones) { followBone(x, y); return; }
        if (moving_ == Moving::Net) { if (knitting()) followKnit(x, y); else followKnead(x, y); return; }
        if (!roamed_) {
            if (std::hypot(x - downX_, y - downY_) <= 4.f * dp) return;
            roamed_ = true;
            downX_ = x; downY_ = y;
        }
        float ax, ay, bx, by;
        screenToSheet(downX_, downY_, &ax, &ay);
        screenToSheet(x, y, &bx, &by);
        motion::Motion m = moveBase_;
        if (grab_ == pick::Hinge) {
            pick::Frame f = moveBox_;
            pick::setHinge(&f, bx, by, 8.f * dp / view_.scale);
            f.hinge(&f.hx, &f.hy);
            if (m.empty()) motion::put(m, frame_, movePose_);
            motion::repivot(m, f.hx, f.hy);
            previewMotion(std::move(m));
            return;
        }
        Xform by_;
        if (moving_ == Moving::Camera && grab_ <= pick::Corner3) {  // o quadro cresce à volta do meio
            float cx, cy;
            moveBox_.pose.apply(m.px, m.py, &cx, &cy);
            const float d2 = (ax - cx) * (ax - cx) + (ay - cy) * (ay - cy);
            by_ = Xform::around(cx, cy, std::max(0.05f, ((bx - cx) * (ax - cx) + (by - cy) * (ay - cy)) / std::max(1e-3f, d2)), 0.f);
        } else by_ = pick::moveFor(moveBox_, grab_, ax, ay, bx, by);
        turned_ += std::remainder(by_.angle - turnedAt_, 6.2831853f);  // conta as voltas todas
        turnedAt_ = by_.angle;
        motion::put(m, frame_, motion::poseOf(by_.after(moveBox_.pose), m.px, m.py, movePose_.angle + turned_, movePose_.alpha));
        previewMotion(std::move(m));
    }
    /** O desenho do frame atual na camada atual, sem criar nada. -1 se não há. */
    int64_t drawingHere() const {
        return layer_ >= 0 && layer_ < layerCount() ? P_->doc.drawingAt(P_->doc.layers[static_cast<size_t>(layer_)], frame_) : -1;
    }
    /** Um bocado para o lado e para baixo, igual no ecrã com qualquer zoom. */
    Xform aside() const {
        float ax, ay, bx, by;
        toLayer(0.f, 0.f, &ax, &ay);
        toLayer(16.f * dp, 16.f * dp, &bx, &by);
        return Xform::shift(bx - ax, by - ay);
    }
    /** O que estava escolhido mudou de lugar por [by]: a caixa vai atrás. */
    bool placedPick(const Xform& by) {
        pick_.frame.pose = by.after(pick_.frame.pose);
        pick_.version = drawingVersion(pick_.drawing);
        if (area_) area_ = std::make_shared<const wand::Area>(wand::moved(*area_, onSheet(by)));
        gripped_ = {pick_.drawing, pick_.version};
        remember();
        touched();
        screenInvalid_ = true;
        return true;
    }
    /** Guarda o que está escolhido neste ponto do histórico: desfazer e refazer voltam a mostrá-lo. */
    void remember() {
        pick_.area = area_; pick_.areaFrame = areaFrame_;
        if (pick_.drawing < 0 && !area_) picks_.erase(ed_->state());
        else picks_[ed_->state()] = pick_;
        while (picks_.size() > 200) picks_.erase(picks_.begin());
    }
    void recall() {
        const auto it = picks_.find(ed_->state());
        pick_ = it == picks_.end() ? Pick{} : it->second;
        pick_.version = drawingVersion(pick_.drawing);
        if (it != picks_.end()) { area_ = pick_.area; areaFrame_ = pick_.areaFrame; }  // o que se pintou dentro dela não a larga
        gripped_ = {};
    }
    /** [area]: o que se marcou com a varinha; o laço e o resto escolhem sem área nenhuma. */
    void take(int64_t drawing, dlasso::Picked what, const dlasso::Box& box, std::shared_ptr<const wand::Area> area = nullptr) {
        pick_ = {};
        area_ = std::move(area); areaFrame_ = frame_;
        gripped_ = {drawing, drawingVersion(drawing)};
        if (!what.seen.empty() && !box.empty()) {
            pick_.drawing = drawing;
            pick_.version = drawingVersion(drawing);
            pick_.what = std::move(what);
            pick_.frame.x0 = box.x0; pick_.frame.y0 = box.y0; pick_.frame.x1 = box.x1; pick_.frame.y1 = box.y1;
        } else lassoJoin = dlasso::Join::New;
        remember();
        screenInvalid_ = true;
    }

    void beginLasso(int id, float x, float y) {
        if (playing_) return;
        if (!picked()) lassoJoin = dlasso::Join::New;
        grab_ = picked() && lassoJoin == dlasso::Join::New ? pick::hit(pick_.frame, lens(), dp, x, y) : pick::None;
        drawing_ = drawingHere();
        strokeId_ = id;
        strokeActive_ = true;
        downX_ = x; downY_ = y;
        roamed_ = false;
        path_.clear();
        spot_ = {};
        wandLoops_.clear();
        followLasso(x, y);
    }
    /** O desenho visto pela varinha: lê-se uma vez por cada estado do desenho. */
    const wand::Sheet& wandSheet() {
        if (wandOf_ != drawing_ || wandVersion_ != drawingVersion(drawing_) || wandPlaced_ != placed_ || wandProject_ != projectSerial_) {
            wandSheet_ = wand::read(*P_, drawing_, W_, H_);
            wandOf_ = drawing_; wandVersion_ = drawingVersion(drawing_); wandPlaced_ = placed_; wandProject_ = projectSerial_;
        }
        return wandSheet_;
    }
    /** A mancha debaixo do sítio onde o dedo pousou. */
    void aimWand() {
        if (!spot_.empty()) return;
        float cx, cy;
        toLayer(downX_, downY_, &cx, &cy);
        if (cx < 0.f || cy < 0.f || cx >= static_cast<float>(W_) || cy >= static_cast<float>(H_)) return;
        spot_ = wand::grow(wandSheet(), cx, cy, 4.f * dp / lens().scale);
        if (spot_.empty()) spot_ = wand::growBlank(*P_, drawing_, wandSheet_, W_, H_, cx, cy);
    }
    void tuneWand(float x) {
        if (spot_.empty()) return;
        wandLoose = std::clamp(std::round((looseFrom_ + (x - downX_) / (300.f * dp)) * 100.f) * 0.01f, 0.f, 1.f);
        if (!wandLoops_.empty() && wandShown_ == wandLoose) return;
        wandShown_ = wandLoose;
        wandLoops_ = wand::outline(wandSheet_, spot_, wandLoose);
        screenInvalid_ = true;
    }
    void endWand() {
        aimWand();
        if (spot_.empty()) {  // fora da folha larga o que estava escolhido
            if (grab_ == pick::None) { missed_ = !picked() && !area(); take(drawing_, {}, {}); }
            return;
        }
        const bool had = area() != nullptr;
        last_ = {};
        last_.drawing = drawing_;
        last_.was = had ? area_ : nullptr;
        if (had && picked()) last_.picked = pick_.what;
        const float x = (static_cast<float>(spot_.x) + 0.5f) / wandSheet_.scale, y = (static_cast<float>(spot_.y) + 0.5f) / wandSheet_.scale;
        last_.join = !had ? dlasso::Join::New : !roamed_ && local(*area_).has(x, y) ? dlasso::Join::Take : dlasso::Join::Add;
        last_.spot = std::move(spot_);
        markArea();
    }
    /** Marca a área do último toque, com a semelhança que está. */
    void markArea() {
        const int64_t d = last_.drawing;
        drawing_ = d;
        const wand::Sheet& s = wandSheet();
        const wand::Area was = last_.was ? local(*last_.was) : wand::Area{};
        const wand::Area here = wand::area(s, last_.spot, wandLoose, was, last_.join);
        dlasso::Box box;
        dlasso::Picked what = last_.picked;
        if (here.empty()) what = {};
        else if (!last_.spot.blank && d >= 0) what = wand::select(*P_, d, s, last_.spot, wandLoose, last_.picked, last_.join, lassoWhole, &box);
        else if (last_.join != dlasso::Join::New && wand::limit(wandLoose) < wand::kClosed) box = dlasso::seenBox(*P_, d, what);  // vazio a mais ou a menos: a tinta é a mesma
        else what = wand::inside(*P_, d, here, &box);
        const Xform m = placeOfLayer();
        take(d, std::move(what), box, here.empty() ? nullptr : std::make_shared<const wand::Area>(wand::moved(here, m)));
        last_.gave = area_;
        last_.version = drawingVersion(d);
    }
    /** Onde o movimento pôs a camada ativa neste frame. */
    Xform placeOfLayer() const {
        const motion::Motion& m = P_->doc.layers[static_cast<size_t>(layer_)].move;
        return m.empty() ? Xform{} : motion::xformAt(m, frame_);
    }
    /** Uma mudança feita na camada, vista na folha. */
    Xform onSheet(const Xform& by) const {
        const Xform m = placeOfLayer();
        return m.identity() ? by : m.after(by.after(m.inverse()));
    }
    /** A área no sistema da camada ativa. */
    wand::Area local(const wand::Area& a) const { return wand::moved(a, placeOfLayer().inverse()); }
    /** O recorte para o que se pinta agora: dentro da área, ou nenhum. Os traços seguidos partilham-no. [filling]: por baixo das linhas também. */
    cut::Cuts within(bool filling) {
        if (!area()) return {};
        const Xform m = placeOfLayer();
        if (trimOf_ != area_ || !(trimAt_ == m)) {
            const wand::Area a = local(*area_);
            trimOf_ = area_; trimAt_ = m;
            trim_[0] = std::make_shared<const pdoc::Cut>(pdoc::Cut{true, *a.seen});
            trim_[1] = std::make_shared<const pdoc::Cut>(pdoc::Cut{true, *a.under});
        }
        return {trim_[filling ? 1 : 0]};
    }
    /** Com uma área marcada, tem-se na mão o que está desenhado dentro dela: noutra camada, ou depois de se pintar, é outra coisa. */
    void grip() {
        if (!idle() || tool != Tool::Lasso || !area() || picked() || blocked()) return;
        const int64_t d = drawingHere();
        const std::pair<int64_t, uint32_t> now{d, drawingVersion(d)};
        if (d < 0 || gripped_ == now) return;
        dlasso::Box box;
        dlasso::Picked what = wand::inside(*P_, d, local(*area_), &box);
        take(d, std::move(what), box, area_);
    }
    void followLasso(float x, float y) {
        if (!roamed_ && std::hypot(x - downX_, y - downY_) > (grab_ == pick::None ? 8.f : 4.f) * dp) {
            roamed_ = true;
            if (grab_ == pick::None && lassoWand) { aimWand(); looseFrom_ = wandLoose; downX_ = x; }
            else if (grab_ == pick::None) { if (lassoJoin == dlasso::Join::New) pick_ = {}; }
            else if (grab_ == pick::Hinge) held_ = pick_;
            else {  // daqui para a frente mexe-se: até aqui era o dedo a pousar
                downX_ = x; downY_ = y;
                held_ = pick_;
                ed_->beginGroup();
                ownPick();
                if (!dlasso::lift(*ed_, *P_, pick_.drawing, &pick_.what)) { ed_->cancelGroup(); pick_ = held_; strokeActive_ = false; return; }
                lifted_ = Lifted{pick_.drawing, pick_.what.all, {}};
                dragging_ = true;
            }
        }
        float cx, cy;
        toLayer(x, y, &cx, &cy);
        screenInvalid_ = true;
        if (grab_ == pick::None && lassoWand) { if (roamed_) tuneWand(x); return; }
        if (grab_ == pick::None) {
            const size_t n = path_.size();
            if (n < 2 || std::hypot(cx - path_[n - 2], cy - path_[n - 1]) * lens().scale >= 2.f) { path_.push_back(cx); path_.push_back(cy); }
            return;
        }
        if (grab_ == pick::Hinge && roamed_) pick::setHinge(&pick_.frame, cx, cy, 8.f * dp / lens().scale);  // o desenho não muda: não é um passo de desfazer
        if (!dragging_) return;
        float ax, ay;
        toLayer(downX_, downY_, &ax, &ay);
        const Xform move = lassoLean && grab_ >= pick::Corner0 && grab_ <= pick::Corner3 ? pick::leanFor(pick_.frame, grab_, lens(), dp, ax, ay, cx, cy) : pick::moveFor(pick_.frame, grab_, ax, ay, cx, cy);
        if (move == lifted_.move) return;
        lifted_.move = move;
        showLifted();
    }
    void showLifted() {
        ++placed_;
        if (vrend_) vrend_->lift(lifted_.drawing, lifted_.strokes, lifted_.move);
    }
    void cancelLasso() {
        path_.clear();
        if (dragging_) {
            dragging_ = false;
            ++placed_;
            ed_->cancelGroup();
            if (vrend_) vrend_->strokesPlaced(lifted_.drawing);
            pick_ = held_;
            pick_.version = drawingVersion(pick_.drawing);
        } else if (grab_ == pick::Hinge && roamed_) pick_ = held_;
        grab_ = pick::None;
        screenInvalid_ = true;
    }
    void endLasso(float x, float y) {
        followLasso(x, y);
        if (!strokeActive_) return;
        if (dragging_) {
            const Xform move = lifted_.move;
            if (move.identity()) { cancelLasso(); strokeActive_ = false; return; }
            ed_->placeStrokes(pick_.drawing, pick_.what.all, move);
            ed_->endGroup();
            dragging_ = false;
            ++placed_;
            placedPick(move);
        } else if (grab_ == pick::Hinge && roamed_) {
            remember();
        } else if (lassoWand) {
            if (grab_ == pick::None || (!roamed_ && (grab_ == pick::Body || grab_ == pick::Hinge))) endWand();
        } else if (roamed_) {
            std::vector<float> line = lassoLine();
            if (lassoRect && line.size() == 8) { line.push_back(line[0]); line.push_back(line[1]); }
            else line = dlasso::withoutTails(line);
            dlasso::Box box;
            const dlasso::Join join = lassoJoin;
            dlasso::Picked in;
            if (drawing_ >= 0) in = dlasso::select(*P_, drawing_, line.data(), line.size() / 2, pick_.what, join, lassoWhole, &box, true);
            missed_ = in.seen.empty();
            take(drawing_, std::move(in), box);
        } else if (drawing_ >= 0 && (grab_ == pick::None || grab_ == pick::Body || grab_ == pick::Hinge)) {
            // um toque escolhe o que está debaixo do dedo; no vazio, fora da caixa, larga o que estava escolhido
            float cx, cy;
            toLayer(x, y, &cx, &cy);
            std::vector<size_t> at = dlasso::selectAt(*P_, drawing_, cx, cy, 10.f * dp / lens().scale);
            const bool inside = grab_ != pick::None;
            if (!inside || (!at.empty() && !std::binary_search(pick_.what.seen.begin(), pick_.what.seen.end(), at[0]))) {
                dlasso::Picked what;
                if (picked() && lassoJoin != dlasso::Join::New) what = pick_.what;
                if (!at.empty()) dlasso::tap(&what, at[0], lassoJoin != dlasso::Join::Take);
                if (!at.empty() || lassoJoin == dlasso::Join::New) take(drawing_, what, dlasso::seenBox(*P_, drawing_, what));
            }
        }
        strokeActive_ = false;
        grab_ = pick::None;
        path_.clear();
        wandLoops_.clear();
        spot_ = {};
        screenInvalid_ = true;
    }

    void start(int w, int h, int fps) {
        static uint64_t opened = 0;
        projectSerial_ = ++opened;
        backdrop = {};
        W_ = w; H_ = h; fps_ = std::max(1, fps);
        field_ = field::fromMeta(P_->doc.meta, W_, H_);
        rend_ = std::make_unique<dpaint::DocRenderer>(P_.get(), W_, H_);
        wire();
        frame_ = 0;
        layer_ = 0;
        fading_ = -1;
        refusing_ = refused_ = false;
        origin_.clear();
        pick_ = {};
        area_ = nullptr;
        last_ = {};
        gripped_ = {};
        dropper_ = {};
        picks_.clear();
        moving_ = Moving::Off;
        moveHeld_ = false;
        shoot_ = Shoot::Off;
        shot_.clear();
        shotFingers_.clear();
        boxOf_ = -1;
        clip_ = {};
        cels_.clear();
        dragging_ = false;
        playing_ = false;
        strokeActive_ = false;
        dirty_ = false;
        listen();
        makeViewRenderer();
        screenInvalid_ = true;
        if (vw_ > 0) fitView();
    }

    void makeViewRenderer() {
        if (!P_ || vw_ < 1 || gpu_) return;
        vrend_ = std::make_unique<dpaint::DocRenderer>(P_.get(), vw_, vh_, size_t{192} << 20, &painted_);
        painted_ = seen();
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
        ed_->onStrokesPlaced = [this](int64_t id) {
            ++versions_[id];
            ++placed_;
            ++revision_;
            if (rend_) rend_->strokesPlaced(id);
            if (vrend_) vrend_->strokesPlaced(id);
        };
        P_->keepBlobs = [this](std::set<uint64_t>& used) {
            if (ed_) ed_->blobs(used);
            for (const auto& k : kept_) k.second.editor->blobs(used);
            if (keepMore) keepMore(used);
            if (soundFrom_) pdoc::blobsOf(*soundFrom_, &used);
            for (const auto& f : film_) used.insert(static_cast<uint64_t>(f.strokes[0].imageBlob));
            const auto keep = [&](const pdoc::Stroke& s) {
                if (s.fillBlob >= 0) used.insert(static_cast<uint64_t>(s.fillBlob));
                if (s.imageBlob >= 0) used.insert(static_cast<uint64_t>(s.imageBlob));
            };
            for (const pdoc::Stroke& s : clip_.strokes) keep(s);
            for (const auto& f : cels_) for (const pdoc::Stroke& s : f.strokes) keep(s);
        };
    }

    int64_t park(std::vector<pdoc::Stroke> picture) {
        pdoc::Doc& doc = P_->doc;
        pdoc::Animation a;
        a.number = doc.nextId++;
        a.puppet = doc.puppet && picture.empty();
        a.title = lang::with(tr("Animação %"), static_cast<long long>(doc.parked.size() + 2));
        const auto layer = [&](const char* name, int32_t kind, std::vector<pdoc::Stroke> strokes) {
            pdoc::Layer l;
            l.id = doc.nextId++;
            l.name = name;
            l.kind = kind;
            l.tail = pdoc::TailHold;
            pdoc::Drawing d;
            d.id = doc.nextId++;
            d.strokes = std::move(strokes);
            l.frames = {d.id};
            l.drawingIds = {d.id};
            P_->touchDrawing(d.id);
            doc.drawings[d.id] = std::move(d);
            a.layers.push_back(std::move(l));
        };
        if (picture.empty()) layer(tr("Cenário 1"), 1, {}); else layer(tr("Imagem"), 0, std::move(picture));
        layer(tr("Camada 1"), 0, {});
        doc.parked.push_back(std::move(a));
        touched();
        return doc.parked.back().number;
    }

    bool editable(int l) const { return P_ && !strokeActive_ && l >= 0 && l < layerCount(); }
    std::vector<pdoc::Stroke> mouthArt(int k) {
        pimport::FillBlob page;
        page.w = W_; page.h = H_;
        page.runs = {0, W_ * H_};
        const float w = static_cast<float>(W_), h = static_cast<float>(H_);
        return lips::strokes(k, w * 0.5f, h * 0.5f, std::min(w, h) * 0.11f, P_->keepFile(pimport::encodeFill(page)));
    }
    /** Não se desenha às cegas nem fora do tempo da camada. */
    bool blocked() const { return hidden() || localFrame() < 0; }
    /** O mesmo que [holdEnd], visto de dentro da camada. */
    int holdLast() const {
        const std::vector<int64_t>& f = P_->doc.layers[static_cast<size_t>(layer_)].frames;
        int e = static_cast<int>(std::min<int64_t>(localFrame(), std::max(0, static_cast<int>(f.size()) - 1)));  // para lá do fim, o que se vê é o último a durar
        while (e + 1 < static_cast<int>(f.size()) && f[static_cast<size_t>(e)] >= 0 && f[static_cast<size_t>(e + 1)] == f[static_cast<size_t>(e)]) ++e;
        return e;
    }
    /** Passa ao frame [local] da camada ativa, na repetição [round] do ciclo (0 numa camada que não é loop). */
    void goTo(int64_t round, int64_t local) {
        const pdoc::Layer& l = P_->doc.layers[static_cast<size_t>(layer_)];
        frame_ = static_cast<int>(std::max<int64_t>(0, std::min<int64_t>(P_->doc.startOf(l) + round * static_cast<int64_t>(l.frames.size()) + local, length() - 1)));
    }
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
        if (!ed_ || strokeActive_ || filling_) return false;
        endOpacity(true);
        endTracks(true);
        endMotion(true);
        const int64_t active = layerId();
        std::vector<int64_t> were;
        for (const pdoc::Layer& l : P_->doc.layers) were.push_back(l.id);
        const bool ok = (ed_.get()->*fn)();
        if (ok) {
            frame_ = std::max(0, moving_ != Moving::Off ? frame_ : std::min(frame_, length() - 1));
            // a camada ativa é a mesma, esteja onde estiver; uma que apareceu (voltou de apagada, ou refez-se) passa a ser a ativa
            int at = indexOfLayer(active);
            for (int i = 0; i < layerCount(); ++i)
                if (P_->doc.layers[static_cast<size_t>(i)].kind == 0 && std::find(were.begin(), were.end(), layerId(i)) == were.end()) at = i;
            // a que era ativa deixou de existir: a que ficou no lugar dela, ou a de baixo se era uma cópia por cima
            if (at < 0) at = indexOfLayer(origin_.count(active) ? origin_[active] : -1);
            layer_ = std::max(0, std::min(at >= 0 ? at : layer_, layerCount() - 1));
            recall();
            listen();
            touched();
        }
        return ok;
    }
    void setTracks(sound::Tracks now) {
        now.erase(std::remove_if(now.begin(), now.end(), [](const pdoc::Track& t) { return t.clips.empty(); }), now.end());
        ed_->beginGroup();
        const bool followed = followsSound();
        ed_->setTracks(std::move(now));
        if (followed && P_->doc.sceneLength != soundLength()) ed_->setSceneLength(soundLength());  // continua a durar o que dura o som
        ed_->endGroup();
        frame_ = std::min(frame_, length() - 1);
        listen();
        touched();
    }

    /** Desenho do frame atual na camada atual (cria o frame se a camada é mais curta). -1 se não dá. */
    int64_t currentDrawing() {
        const int64_t here = localFrame();
        if (here < 0) return -1;
        pdoc::Layer& l = P_->doc.layers[static_cast<size_t>(layer_)];
        if (l.keep) {
            const int64_t was = drawingHere(), id = ed_->continueFrame(static_cast<size_t>(layer_), static_cast<size_t>(here));
            if (id >= 0) {
                if (id == was) return id;
                copy_ = {id, was};
                // o que estava escolhido é o mesmo, agora no desenho deste frame
                if (pick_.drawing == was) { pick_.drawing = id; pick_.version = drawingVersion(id); }
                if (gripped_.first == was) gripped_ = {id, drawingVersion(id)};
                touched();
                return id;
            }
        }
        if (here >= static_cast<int64_t>(l.frames.size())) {
            // A camada acaba antes: acrescenta frames vazios até ao atual (só esta camada cresce).
            ed_->beginGroup();
            const auto last = l.frames.empty() || l.tail != pdoc::TailHold ? P_->doc.drawings.end() : P_->doc.drawings.find(l.frames.back());
            if (last != P_->doc.drawings.end() && !last->second.strokes.empty()) ed_->stretchLayer(static_cast<size_t>(layer_), static_cast<size_t>(here));  // o que durava até aqui continua a ver-se
            ed_->padLayer(static_cast<size_t>(layer_), static_cast<size_t>(here));
            ed_->endGroup();
            touched();
        }
        return P_->doc.layers[static_cast<size_t>(layer_)].frames[static_cast<size_t>(here)];
    }
    /** Um frame novo antes do [at] da camada ativa: em branco ou, se ela mantém o desenho, igual ao que vem antes. */
    int64_t freshFrame(size_t at) {
        const size_t l = static_cast<size_t>(layer_);
        if (keeps() && at > 0) {
            const int64_t id = ed_->duplicateFrame(l, at - 1);
            if (id >= 0) { copy_ = {id, P_->doc.layers[l].frames[at - 1]}; return id; }
        }
        return ed_->insertFrame(l, at);
    }
    /** Antes de mexer no que está escolhido: numa camada que mantém o desenho, mexe-se no deste frame. */
    void ownPick() { if (keeps()) currentDrawing(); }
    /** Um só passo de desfazer; se [what] não fez nada, é como se não se tivesse tentado. */
    template <class What> bool inOne(What&& what) {
        const Pick held = pick_;
        const auto grip = gripped_;
        ed_->beginGroup();
        if (what()) { ed_->endGroup(); return true; }
        ed_->cancelGroup();
        pick_ = held;
        gripped_ = grip;
        return false;
    }

    // ---------- toques ----------
    void onDown(int id, float x, float y, float p, int64_t t) {
        const gesture::Result g = rec_.down(id, x, y, t);
        if (g.cancelStroke) cancelStroke();
        ptrs_[id] = Ptr{x, y, p, t};
        if (ptrs_.size() == 1) { pressX_ = x; pressY_ = y; pressT_ = t; strayed_ = false; dropper_ = {}; }
        if (ptrs_.size() >= 2) {
            letDrop();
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
        if (dropper_.on) { if (id == dropper_.id) { dropper_.x = x; dropper_.y = y; } return; }
        if (std::hypot(x - pressX_, y - pressY_) > dropSlack()) strayed_ = true;
        if (ignoreSingle_) return;
        if (strokeActive_ && id == strokeId_) {
            if (used_ == Tool::Move) { followMove(x, y); return; }
            if (used_ == Tool::Lasso) { followLasso(x, y); return; }
            float cx, cy;
            toLayer(x, y, &cx, &cy);
            if ((used_ == Tool::Pen || used_ == Tool::Eraser) && snapped_.kind) pullShape(x, y);
            else if (used_ == Tool::Pen || used_ == Tool::Eraser) {
                if (std::hypot(x - restX_, y - restY_) > kRestPx) { restX_ = x; restY_ = y; restT_ = t; restTried_ = false; }
                follow(x, y, p, t);
            }
            else if (used_ == Tool::EraseStroke) { path_.push_back(cx); path_.push_back(cy); }
            else if (used_ == Tool::Bucket) bucketMoved_ = bucketMoved_ || std::hypot(x - downX_, y - downY_) > 12.f;
        }
    }

    void onUp(int id, float x, float y, float p, int64_t t) {
        const gesture::Result g = rec_.up(id, t);
        if (g.action == gesture::Undo) undo();
        else if (g.action == gesture::Redo) redo();
        auto it = ptrs_.find(id);
        if (it == ptrs_.end()) return;
        dropper_.warm = false;
        if (dropper_.on && id == dropper_.id) { dropper_.x = x; dropper_.y = y; dropper_.on = false; dropper_.done = true; }
        if (refusing_ && !ignoreSingle_ && bentOut_ && P_) { rest_ = {P_->doc.layers[static_cast<size_t>(layer_)].id, frame_}; screenInvalid_ = true; }
        if (refusing_ && !ignoreSingle_) refused_ = true;  // um dedo só: queria desenhar, não mexer a vista
        refusing_ = false;
        if (strokeActive_ && id == strokeId_ && !ignoreSingle_) {
            float cx, cy;
            toLayer(x, y, &cx, &cy);
            if ((used_ == Tool::Pen || used_ == Tool::Eraser) && !snapped_.kind) {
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
        letDrop();
        cancelStroke();
        ptrs_.clear();
        navigating_ = false;
        ignoreSingle_ = false;
        refusing_ = false;
    }

    // ---------- ferramentas ----------
    void beginTool(int id, float x, float y, float p, int64_t t) {
        if (moving_ != Moving::Off) { beginMove(id, x, y, t); return; }
        lockedOut_ = bentOut_ = false;
        if (blocked()) { refusing_ = true; return; }  // não se desenha às cegas
        if (posed()) { refusing_ = bentOut_ = true; return; }  // dobrado, o traço não ficava onde o dedo passou: mostra-se em repouso
        used_ = tool;
        if (alphaLocked() && (used_ == Tool::Eraser || used_ == Tool::EraseStroke)) { refusing_ = lockedOut_ = true; return; }  // apagar mudava a transparência
        if (used_ == Tool::Lasso) { beginLasso(id, x, y); return; }
        if (keeps()) { ed_->beginGroup(); opened_ = true; before_ = pick_; from_ = drawingHere(); }  // a cópia deste frame e o traço são um só passo; sem traço, não há cópia
        drawing_ = currentDrawing();
        if (drawing_ < 0) { closeStep(false); return; }
        strokeId_ = id;
        strokeActive_ = true;
        ++liveStroke_;
        downX_ = x; downY_ = y;
        bucketMoved_ = false;
        float cx, cy;
        toLayer(x, y, &cx, &cy);
        if (used_ == Tool::Pen || used_ == Tool::Eraser) {
            cur_ = pdoc::Stroke{};
            const bool rubber = used_ == Tool::Eraser;
            const float strength = std::min(1.f, std::max(0.f, rubber ? eraserOpacity : opacity)) * static_cast<float>(color >> 24);
            cur_.color = (color & 0xFFFFFFu) | (static_cast<uint32_t>(std::lround(strength)) << 24);
            cur_.width = (rubber ? eraserWidth : width) * view_.scale / lens().scale;  // numa camada aumentada pelo movimento, o traço sai da grossura que se pediu
            cur_.taper = brushspec::taperOf(rubber ? eraserTune : penTune, rubber ? eraserTaper : taper);
            cur_.hardness = rubber ? eraserHardness : hardness;
            cur_.brush = rubber ? eraserBrush : brush.empty() ? std::string(brushspec::kPen) : brush;
            cur_.erase = rubber;
            cur_.mode = rubber ? 0 : alphaLocked() ? 1 : drawMode;
            cur_.tune = rubber ? eraserTune : penTune;
            cur_.cuts = within(false);
            t0_ = t;
            base_ = P_->doc.drawings[drawing_].strokes.size();
            livePatched_ = false;
            raw_.clear();
            snapped_ = snap::Shape{};
            restX_ = x; restY_ = y; restT_ = t; restTried_ = false;
            ink::rope::start(rope_, x, y);
            addScreenPoint(x, y, p, t);
        } else if (used_ == Tool::EraseStroke) {
            path_.clear();
            path_.push_back(cx); path_.push_back(cy);
        }
    }

    // ---------- conta-gotas ----------
    /** Com o dedo parado na folha: ao fim de [dropMs] larga-se a ferramenta e abre-se a lupa da cor. */
    void holdDrop(int64_t t) {
        if (dropper_.on || !strokeActive_ || strayed_ || ptrs_.size() != 1 || moving_ != Moving::Off || playing_ || used_ == Tool::Move) return;
        // a imagem prepara-se a meio da espera, mas nunca logo ao pousar: quem vai desenhar não paga por ela
        dropper_.warm = t - pressT_ >= std::max<int64_t>(dropMs / 2, std::min(dropMs, 120));
        if (t - pressT_ < dropMs) return;
        const Ptr at = ptrs_.begin()->second;
        cancelStroke();
        dropper_ = {true, true, false, at.x, at.y, color, ptrs_.begin()->first};
        screenInvalid_ = true;
    }

    // ---------- desenhar e segurar ----------
    static constexpr float kRestPx = 10.f, kPullPx = 8.f;
    static constexpr int64_t kRestMs = 550;

    /** Com a caneta parada no fim do traço, troca-o pela forma que parece ser. */
    void holdStill(int64_t t) {
        if (!snapShapes || !strokeActive_ || used_ != Tool::Pen || snapped_.kind || restTried_ || ptrs_.size() != 1 || t - restT_ < kRestMs) return;
        restTried_ = true;
        const catalog::Preset* p = library::preset(brush.c_str());
        if (p && tip::physical(p->tip)) return;  // numa nuvem ou num fogo, parar é só parar
        std::vector<snap::V> hand;
        float walked = 0.f;
        for (size_t i = 0; i + 3 < raw_.size(); i += 4) {
            hand.push_back({raw_[i], raw_[i + 1]});
            if (i) walked += std::hypot(raw_[i] - raw_[i - 4], raw_[i + 1] - raw_[i - 3]);
        }
        if (walked * lens().scale < 60.f) return;  // um ponto ou um risquinho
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
        toLayer(restX_, restY_, &ax, &ay);
        toLayer(restX_ + dx * k, restY_ + dy * k, &bx, &by);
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
            toLayer(tail[i], tail[i + 1], &cx, &cy);
            const size_t n = raw_.size();
            if (n >= 4) at = std::max(at, raw_[n - 1]) + std::max(1.f, std::hypot(cx - raw_[n - 4], cy - raw_[n - 3]) / speed);
            addScreenPoint(tail[i], tail[i + 1], p, t0_ + static_cast<int64_t>(at));
        }
    }

    void addScreenPoint(float x, float y, float p, int64_t t) {
        if (!strokeActive_) return;
        float cx, cy;
        toLayer(x, y, &cx, &cy);
        const size_t n = raw_.size();
        // distância mínima medida no ecrã: com zoom não se perde detalhe
        if (n >= 4 && std::hypot(cx - raw_[n - 4], cy - raw_[n - 3]) * lens().scale < 0.4f) return;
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
        livePatched_ = vrend_->compositor().patchDrawing(drawing_, base_, [&](canvas::Layer& L) { const Xform v = painted_.after(motion::xformAt(P_->doc.layers[static_cast<size_t>(layer_)].move, frame_)); dpaint::paintItem(L, it, &v); });
    }

    void dropLive() {
        if (liveOn_) { liveOn_ = false; ++liveSerial_; screenInvalid_ = true; }
        if (!vrend_) return;
        if (livePatched_) { vrend_->strokesTruncated(drawing_, base_); livePatched_ = false; }
    }

    /** Outro dedo ou uma chamada: fica a cor que estava. */
    void letDrop() { if (dropper_.on) color = dropper_.before; dropper_ = {}; }
    void cancelStroke() {
        if (!strokeActive_) return;
        if (used_ == Tool::Pen || used_ == Tool::Eraser) dropLive();
        if (used_ == Tool::Lasso) cancelLasso();
        if (used_ == Tool::Move) { endMotion(false); hold_ = Hold::None; trail_.clear(); }
        strokeActive_ = false;
        liveDirty_ = false;
        cur_ = pdoc::Stroke{};
        raw_.clear();
        path_.clear();
        closeStep(false);
    }
    /** Fecha o passo que [beginTool] abriu numa camada que mantém o desenho. */
    void closeStep(bool done) {
        if (!opened_) return;
        opened_ = false;
        if (done) { ed_->endGroup(); return; }
        ed_->cancelGroup();
        if (drawing_ == from_) return;  // não chegou a haver cópia
        pick_ = before_;
        drawing_ = from_;
        touched();
    }

    void endTool(float x, float y) {
        if (used_ == Tool::Lasso) { endLasso(x, y); return; }
        if (used_ == Tool::Move && moving_ == Moving::Bones) { endBone(x, y); strokeActive_ = false; screenInvalid_ = true; return; }
        if (used_ == Tool::Move && moving_ == Moving::Net) { if (knitting()) { followKnit(x, y); strokeActive_ = false; if (knitter == Knit::Loop) enclose(trail_); trail_.clear(); } else followKnead(x, y); strokeActive_ = false; kneaded_ = -1; screenInvalid_ = true; endMotion(true); return; }
        if (used_ == Tool::Move) { followMove(x, y); strokeActive_ = false; grab_ = pick::None; screenInvalid_ = true; endMotion(true); return; }
        strokeActive_ = false;
        bool done = false;
        if (used_ == Tool::Pen || used_ == Tool::Eraser) {
            dropLive();
            liveDirty_ = false;
            buildPoints();
            raw_.clear();
            if (!cur_.pts.empty()) {
                done = ed_->addStroke(drawing_, std::move(cur_));
            }
            cur_ = pdoc::Stroke{};
        } else if (used_ == Tool::Bucket) {
            if (!bucketMoved_) {
                float cx, cy;
                toLayer(x, y, &cx, &cy);
                const int sx = static_cast<int>(std::floor(cx)), sy = static_cast<int>(std::floor(cy));
                if (sx >= 0 && sy >= 0 && sx < W_ && sy < H_ && dfill::bucket(*ed_, *P_, drawing_, W_, H_, sx, sy, color, {}, alphaLocked(), within(true), &pour_)) done = true;
            }
        } else if (used_ == Tool::EraseStroke) {
            done = !path_.empty() && derase::eraseWhole(*ed_, *P_, drawing_, path_.data(), path_.size() / 2, std::max(2.f, width * 0.5f) * view_.scale / lens().scale) > 0;
            path_.clear();
        }
        closeStep(done);
        if (done) touched();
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
        const Paper sheet = paper();
        const ViewState& v = sheet.view;
        const float c = std::cos(v.angle), s = std::sin(v.angle);
        const uint8_t* img = vrend_->pixels().data();
        const float W = sheet.w, H = sheet.h;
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
    struct Kept { std::unique_ptr<dedit::Editor> editor; std::map<uint64_t, Pick> picks; std::map<int64_t, int64_t> origin; int layer = 0; uint64_t at = 0; };
    static constexpr size_t kKept = 8;  // de quantas animações, além da aberta, se guarda o histórico
    std::map<int64_t, Kept> kept_;
    uint64_t keptAt_ = 0;
    std::unique_ptr<dpaint::DocRenderer> rend_;
    std::string err_;
    int W_ = 0, H_ = 0, fps_ = 12;
    field::Field field_;
    int64_t fading_ = -1;       // camada cuja opacidade se está a arrastar
    int32_t fadedFrom_ = 100;
    bool refusing_ = false, refused_ = false;
    std::map<int64_t, int64_t> origin_;  // cópia -> camada de onde veio
    int frame_ = 0, layer_ = 0;
    bool playing_ = false;
    int64_t playStartMs_ = 0;
    struct ToFill { int64_t drawing; std::vector<tween::Dip> dips; };
    std::vector<ToFill> toFill_;  // desenhos do meio por pintar
    bool filling_ = false;
    int unpainted_ = 0;
    bool dubbing_ = false;  // a gravar a voz por cima
    int playStartFrame_ = 0;
    bool dirty_ = false;
    bool unsaved_ = false;
    rescue::Report rescued_;
    static constexpr int64_t kSaveIdleMs = 700, kSaveGapMs = 1000, kSaveMaxMs = 5000;
    int64_t lastSaveMs_ = 0, changedMs_ = 0;
    uint64_t seenRevision_ = 0;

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
    Tool used_ = Tool::Pen;  // a ferramenta com que o gesto em curso começou (outro dedo pode trocá-la a meio)
    // movimento
    Moving moving_ = Moving::Off;
    struct Rest { int64_t layer = -1; int frame = -1; };
    Rest rest_;              // onde se está a desenhar numa camada que os ossos dobrariam
    bool bentOut_ = false;   // foi por isso que não se desenhou
    bool building_ = false;
    int32_t bone_ = -1;      // o osso na mão, ou o escolhido ao pô-los
    Hold hold_ = Hold::None;
    bones::Rig rigFrom_, rigBase_;
    net::Net netFrom_;               // a malha antes do gesto
    mutable net::Net netDraft_;      // a que a camada terá, se se mexer nela
    mutable int64_t draftOf_ = -1;
    bool knitting_ = false;          // a fazer a malha
    std::vector<float> trail_;       // por onde o dedo passou, a fazê-la
    std::vector<uint8_t> part_;      // os pontos da parte onde o dedo pousou
    mutable net::Ink ink_;           // a tinta do desenho, e de que estado dele é
    mutable int64_t inkOf_ = -1;
    mutable uint32_t inkVersion_ = 0;
    mutable uint64_t inkPlaced_ = 0, inkProject_ = 0;
    std::vector<float> clay_;        // a forma que o dedo está a mudar
    int kneaded_ = -1;               // o ponto que se puxa
    bool freeing_ = false;           // o pincel de prender está a soltar
    float kneadX_ = 0.f, kneadY_ = 0.f;
    int64_t kneadMs_ = 0;
    std::vector<motion::Pose> poseCopy_;  // a pose copiada
    bones::Stance bent_;  // a pose quando se pegou
    Shoot shoot_ = Shoot::Off;
    std::vector<Finger> shotFingers_;
    std::vector<motion::Key> shot_;  // onde a câmara esteve em cada frame, desde que se começou
    motion::Pose shotPose_;
    int shotEnd_ = 0, shotRest_ = 0;  // o último frame que se grava; onde se levantou o dedo
    int64_t shotLeft_ = 0;            // e quando
    float shotTurn_ = 0.f;
    bool shotTurning_ = false, shotMoved_ = false;
    bool moveHeld_ = false;            // o documento mostra um movimento que ainda não conta
    motion::Motion moveFrom_, moveBase_;
    int32_t grabbed_ = -1;           // o osso em que se pegou
    float fromX_ = 0.f, fromY_ = 0.f;  // e onde, na camada
    motion::Pose movePose_;
    pick::Frame moveBox_;
    float turned_ = 0.f, turnedAt_ = 0.f;
    int cameFrom_ = 0;                 // o frame em que se estava ao começar
    bool onPivot_ = false;             // o dedo pousou no ponto de rodar
    int64_t heldFrom_ = 0;
    mutable int64_t boxOf_ = -1;       // a caixa de um desenho calcula-se uma vez
    mutable uint32_t boxVersion_ = 0;
    mutable dlasso::Box box_;
    // laço
    Pick pick_, held_;                 // o que está escolhido; e o que estava antes de o dedo mexer
    std::map<uint64_t, Pick> picks_;   // o que estava escolhido em cada ponto do histórico
    Lifted lifted_;
    std::vector<dedit::Editor::Film> cels_;  // os frames que se copiaram
    dlasso::Loose clip_;               // o que se copiou
    std::vector<dedit::Editor::Film> film_;  // as imagens que se estão a importar
    sound::Stage stage_;
    std::unique_ptr<sound::Tracks> soundFrom_;  // as faixas antes do gesto em curso
    int32_t sceneFrom_ = 0;                     // e a duração que a animação tinha
    bool grows_ = false;                        // a animação dura o que dura o som
    bool byEar_ = false;                        // a reprodução segue o som
    int playLength_ = 1;
    static constexpr size_t kStage = size_t{4} << 20;  // de quantos em quantos bytes se põem no disco
    size_t staged_ = 0;
    pick::Frame clipFrame_;
    int64_t clipFrom_ = -1;
    pick::Grab grab_ = pick::None;
    bool dragging_ = false, roamed_ = false, missed_ = false;
    dfill::Memory pour_;                // a folha como o balde a leu
    bool pouring_ = false;
    wand::Sheet wandSheet_;             // o desenho como a varinha o vê, e de que estado é
    int64_t wandOf_ = -1;
    uint32_t wandVersion_ = 0;
    uint64_t wandPlaced_ = 0, wandProject_ = 0;
    wand::Field spot_;
    std::shared_ptr<const wand::Area> area_;  // a área marcada, na folha (fora do movimento das camadas)
    int areaFrame_ = 0;
    struct Last {                       // o último toque da varinha, para lhe mudar a semelhança depois
        wand::Field spot;
        int64_t drawing = -1;
        uint32_t version = 0;
        std::shared_ptr<const wand::Area> was, gave;
        dlasso::Picked picked;
        dlasso::Join join = dlasso::Join::New;
    } last_;
    std::pair<int64_t, uint32_t> gripped_{-1, 0};  // o desenho em que já se viu o que está dentro da área
    std::shared_ptr<const wand::Area> trimOf_;
    Xform trimAt_;
    std::shared_ptr<const pdoc::Cut> trim_[2];
    std::vector<pdoc::Loop> wandLoops_;  // o contorno que se mostra enquanto se arrasta
    float looseFrom_ = 0.f, wandShown_ = -1.f;
    uint64_t placed_ = 0;
    int64_t drawing_ = -1;
    bool opened_ = false;                         // o traço em curso abriu um passo (closeStep), com isto escolhido e neste desenho
    Pick before_;
    int64_t from_ = -1;
    std::pair<int64_t, int64_t> copy_{-1, -1};    // a última cópia de um desenho, e donde saiu
    size_t base_ = 0;
    bool livePatched_ = false;
    pdoc::Stroke cur_;
    int64_t t0_ = 0;
    std::vector<float> path_;
    float downX_ = 0, downY_ = 0;
    Dropper dropper_;
    int drops_ = 0;
    float pressX_ = 0.f, pressY_ = 0.f;
    int64_t pressT_ = 0;
    bool strayed_ = false;  // o dedo já saiu de onde pousou
    bool bucketMoved_ = false;
    int64_t styling_ = -1;     // a camada cujo aspeto se está a mudar com o dedo
    style::Style styledFrom_;
    bool lockedOut_ = false;
};

}  // namespace studio::app
