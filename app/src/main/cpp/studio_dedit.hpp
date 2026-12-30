// Edição do documento com histórico (desfazer/refazer) em C++: cada alteração é um comando que se pode desfazer, agrupável num só
// passo. É o único sítio que muda camadas, frames e desenhos de um projeto aberto; a interface só pede operações.
//
// Camadas independentes: inserir, apagar, duplicar ou expor um frame mexe só na camada pedida. Uma camada nova nasce com UM frame
// vazio e segura-o até ao fim da animação; a duração da animação é a da camada mais longa. As outras camadas nunca crescem sozinhas.
//
// Cada passo guarda só o que mudou: um traço acrescentado ou apagado guarda esse traço; uma mudança de estrutura (frames, camadas)
// guarda as camadas antes e depois (pequenas) e os desenhos criados ou apagados. Os ids novos nunca se reutilizam, por isso desfazer
// e refazer não colidem com o que veio depois.
#pragma once
#include <algorithm>
#include <cstdint>
#include <functional>
#include <map>
#include <iterator>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "studio_pstore.hpp"

namespace studio::dedit {

class Editor {
public:
    explicit Editor(pstore::Project* project, size_t maxSteps = 500) : P_(project), maxSteps_(maxSteps) {}

    /** Chamado (com o id do desenho) sempre que um desenho muda, para a cache de composição o esquecer. */
    std::function<void(int64_t)> onDrawingChanged;
    /** Traços acrescentados no fim de um desenho (id, primeiro índice, quantos): se estiver definido é chamado em vez de [onDrawingChanged]
     *  nesses casos, para a composição só pintar o que é novo. */
    std::function<void(int64_t, size_t, size_t)> onStrokesAppended;
    /** Traços tirados do fim de um desenho (id, novo tamanho): a composição pode voltar atrás só no que o último acrescento pintou. */
    std::function<void(int64_t, size_t)> onStrokesTruncated;
    /** Traços que mudaram só de lugar (id): nada do que já se leu ou calculou deles se perde. */
    std::function<void(int64_t)> onStrokesPlaced;

    // ---------- histórico ----------

    bool canUndo() const { return !undo_.empty(); }
    bool canRedo() const { return !redo_.empty(); }
    size_t undoCount() const { return undo_.size(); }
    size_t redoCount() const { return redo_.size(); }
    void clearHistory() { undo_.clear(); redo_.clear(); group_ = {}; depth_ = 0; floor_ = ++lastStep_; }
    /** Identifica o ponto do histórico em que se está: volta a ser o mesmo quando se desfaz ou refaz até ele. */
    uint64_t state() const { return undo_.empty() ? floor_ : undo_.back().id; }

    /** Tudo o que se fizer até ao [endGroup] correspondente é um só passo de desfazer (pode aninhar). */
    void beginGroup() { ++depth_; }
    void endGroup() {
        if (depth_ == 0) return;
        if (--depth_ == 0) flushGroup();
    }
    /** Deita fora o grupo em curso: tudo volta ao que era e o histórico não chega a saber. */
    void cancelGroup() {
        depth_ = 0;
        for (size_t i = group_.changes.size(); i-- > 0;) apply(group_.changes[i], /*forward=*/false);
        group_ = {};
    }

    /** Junta a [used] os blobs (tinta do balde, imagens) de que o histórico ainda precisa para desfazer e refazer. */
    void blobs(std::set<uint64_t>& used) const {
        auto add = [&](const pdoc::Stroke& s) {
            if (s.fillBlob >= 0) used.insert(static_cast<uint64_t>(s.fillBlob));
            if (s.imageBlob >= 0) used.insert(static_cast<uint64_t>(s.imageBlob));
        };
        for (const auto* steps : {&undo_, &redo_})
            for (const Step& step : *steps)
                for (const Change& c : step.changes) {
                    for (const auto& it : c.items) add(it.second);
                    pdoc::blobsOf(c.tracksBefore, &used);
                    pdoc::blobsOf(c.tracksAfter, &used);
                    for (const auto* list : {&c.drawingsBefore, &c.drawingsAfter})
                        for (const auto& kv : *list)
                            if (kv.second) for (const pdoc::Stroke& s : kv.second->strokes) add(s);
                }
    }

    bool undo() {
        if (undo_.empty()) return false;
        Step s = std::move(undo_.back());
        undo_.pop_back();
        for (size_t i = s.changes.size(); i-- > 0;) apply(s.changes[i], /*forward=*/false);
        redo_.push_back(std::move(s));
        return true;
    }
    bool redo() {
        if (redo_.empty()) return false;
        Step s = std::move(redo_.back());
        redo_.pop_back();
        for (size_t i = 0; i < s.changes.size(); ++i) apply(s.changes[i], /*forward=*/true);
        undo_.push_back(std::move(s));
        return true;
    }

    // ---------- traços ----------

    /** Acrescenta um traço no fim do desenho. false se o desenho não existe. */
    bool addStroke(int64_t drawingId, pdoc::Stroke s) {
        std::vector<pdoc::Stroke> one;
        one.push_back(std::move(s));
        return addStrokes(drawingId, std::move(one));
    }
    /** Acrescenta vários, pela ordem, num só passo. */
    bool addStrokes(int64_t drawingId, std::vector<pdoc::Stroke> all) {
        auto d = P_->doc.drawings.find(drawingId);
        if (d == P_->doc.drawings.end() || all.empty()) return false;
        Change c;
        c.kind = Change::StrokeDelta;
        c.drawing = drawingId;
        c.added = true;
        const size_t first = d->second.strokes.size();
        for (pdoc::Stroke& s : all) {
            c.items.emplace_back(d->second.strokes.size(), s);
            d->second.strokes.push_back(std::move(s));
        }
        touchAppended(drawingId, first, all.size());
        record(std::move(c));
        return true;
    }

    /** Apaga os traços com estes índices (de um desenho). */
    bool removeStrokes(int64_t drawingId, std::vector<size_t> indices) {
        auto d = P_->doc.drawings.find(drawingId);
        if (d == P_->doc.drawings.end()) return false;
        std::sort(indices.begin(), indices.end());
        indices.erase(std::unique(indices.begin(), indices.end()), indices.end());
        Change c;
        c.kind = Change::StrokeDelta;
        c.drawing = drawingId;
        c.added = false;
        auto& v = d->second.strokes;
        for (size_t i : indices) if (i < v.size()) c.items.emplace_back(i, v[i]);
        if (c.items.empty()) return false;
        bool tail = true;
        for (size_t k = 0; k < c.items.size(); ++k) tail = tail && c.items[k].first == v.size() - c.items.size() + k;
        for (size_t k = c.items.size(); k-- > 0;) v.erase(v.begin() + static_cast<std::ptrdiff_t>(c.items[k].first));
        if (tail) touchTruncated(drawingId, v.size()); else touch(drawingId);
        record(std::move(c));
        return true;
    }

    /** Move, roda, aumenta ou espelha traços ([move], por cima do lugar onde já estavam), sem tocar no original de nenhum. */
    bool placeStrokes(int64_t drawingId, const std::vector<size_t>& indices, const Xform& move) {
        auto d = P_->doc.drawings.find(drawingId);
        if (d == P_->doc.drawings.end() || move.identity()) return false;
        auto& v = d->second.strokes;
        Change c;
        c.kind = Change::Place;
        c.drawing = drawingId;
        for (const size_t i : indices) {
            if (i >= v.size()) continue;
            const Xform was = v[i].place;
            v[i].place = move.after(was);
            c.places.push_back({i, was, v[i].place});
        }
        if (c.places.empty()) return false;
        touchPlaced(drawingId);
        record(std::move(c));
        return true;
    }

    /** Põe [all] a partir da posição [at], sem mudar a ordem dos outros. */
    bool insertStrokes(int64_t drawingId, size_t at, std::vector<pdoc::Stroke> all) {
        auto d = P_->doc.drawings.find(drawingId);
        if (d == P_->doc.drawings.end() || all.empty()) return false;
        auto& v = d->second.strokes;
        if (at >= v.size()) return addStrokes(drawingId, std::move(all));
        Change c;
        c.kind = Change::StrokeDelta;
        c.drawing = drawingId;
        c.added = true;
        for (size_t k = 0; k < all.size(); ++k) c.items.emplace_back(at + k, all[k]);
        v.insert(v.begin() + static_cast<std::ptrdiff_t>(at), std::make_move_iterator(all.begin()), std::make_move_iterator(all.end()));
        touch(drawingId);
        record(std::move(c));
        return true;
    }

    /** Apaga todos os traços do desenho (limpar o frame). */
    bool clearDrawing(int64_t drawingId) {
        auto d = P_->doc.drawings.find(drawingId);
        if (d == P_->doc.drawings.end() || d->second.strokes.empty()) return false;
        std::vector<size_t> all(d->second.strokes.size());
        for (size_t i = 0; i < all.size(); ++i) all[i] = i;
        return removeStrokes(drawingId, all);
    }

    // ---------- frames (sempre de UMA camada) ----------

    /** Insere um frame vazio na camada, na posição [at] (0..frames.size()). Devolve o id do desenho novo, ou -1. */
    /** Um desenho já feito e quantos frames dura. */
    struct Film { std::vector<pdoc::Stroke> strokes; int hold = 1; };
    /** Põe vários de seguida na camada, a partir de [at], num só passo (e com uma só foto das camadas, por muitos que sejam). */
    bool insertFilm(size_t layer, size_t at, std::vector<Film> film) {
        if (layer >= P_->doc.layers.size() || film.empty()) return false;
        Snap before = snap();
        std::vector<int64_t> ids;
        pour(P_->doc.layers[layer], at, std::move(film), &ids);
        finishStructure(std::move(before), ids);
        return true;
    }
    /** O mesmo numa camada nova, independente, na posição [index]: começa no frame [at] da animação e depois do fim está vazia. */
    bool addFilm(size_t index, const std::string& name, int32_t at, std::vector<Film> film) {
        if (film.empty()) return false;
        Snap before = snap();
        pdoc::Layer l;
        l.id = P_->doc.nextId++;
        l.name = name;
        l.tail = pdoc::TailEmpty;
        l.timing = pdoc::TimeFree;
        l.start = std::max(0, std::min(pdoc::kMostStart, at));
        std::vector<int64_t> ids;
        pour(l, 0, std::move(film), &ids);
        P_->doc.layers.insert(P_->doc.layers.begin() + static_cast<std::ptrdiff_t>(std::min(index, P_->doc.layers.size())), std::move(l));
        finishStructure(std::move(before), ids);
        return true;
    }
    int64_t insertFrame(size_t layer, size_t at) {
        if (layer >= P_->doc.layers.size()) return -1;
        Snap before = snap();
        pdoc::Layer& l = P_->doc.layers[layer];
        at = std::min(at, l.frames.size());
        const int64_t id = P_->doc.nextId++;
        pdoc::Drawing nd;
        nd.id = id;
        P_->doc.drawings[id] = std::move(nd);
        l.frames.insert(l.frames.begin() + static_cast<std::ptrdiff_t>(at), id);
        l.drawingIds.push_back(id);
        finishStructure(std::move(before), {id});
        return id;
    }

    /** Frames em branco no fim da camada, cada um com o seu desenho, até ela chegar ao frame [until]: de uma vez, que por cima de um vídeo podem ser milhares. */
    void padLayer(size_t layer, size_t until) {
        if (layer >= P_->doc.layers.size() || P_->doc.layers[layer].frames.size() > until) return;
        Snap before = snap();
        pdoc::Layer& l = P_->doc.layers[layer];
        std::vector<int64_t> made;
        while (l.frames.size() <= until) {
            pdoc::Drawing nd;
            nd.id = P_->doc.nextId++;
            l.frames.push_back(nd.id); l.drawingIds.push_back(nd.id); made.push_back(nd.id);
            P_->doc.drawings[nd.id] = std::move(nd);
        }
        finishStructure(std::move(before), made);
    }

    /** Duplica o frame [at] numa cópia independente, logo a seguir. Devolve o id do desenho novo, ou -1 se o frame está vazio/não existe. */
    int64_t duplicateFrame(size_t layer, size_t at) {
        if (layer >= P_->doc.layers.size()) return -1;
        pdoc::Layer& l0 = P_->doc.layers[layer];
        if (at >= l0.frames.size() || l0.frames[at] < 0) return -1;
        auto src = P_->doc.drawings.find(l0.frames[at]);
        if (src == P_->doc.drawings.end()) return -1;
        Snap before = snap();
        pdoc::Layer& l = P_->doc.layers[layer];
        const int64_t id = P_->doc.nextId++;
        pdoc::Drawing nd = P_->doc.drawings[l.frames[at]];
        nd.id = id;
        P_->doc.drawings[id] = std::move(nd);
        l.frames.insert(l.frames.begin() + static_cast<std::ptrdiff_t>(at + 1), id);
        l.drawingIds.push_back(id);
        finishStructure(std::move(before), {id});
        return id;
    }

    /**
     * O frame [at] passa a ter um desenho seu, igual ao que lá se via a durar, e é ele que dura daí para a frente; os de trás ficam como estavam.
     * Para lá do fim da camada, ela cresce até ele. Devolve o desenho do frame (o mesmo, se já começava aí), ou -1 se não há lá nada para continuar.
     */
    int64_t continueFrame(size_t layer, size_t at) {
        if (layer >= P_->doc.layers.size()) return -1;
        pdoc::Layer& l = P_->doc.layers[layer];
        if (l.frames.empty() || (at >= l.frames.size() && l.tail != pdoc::TailHold)) return -1;
        const int64_t was = l.frames[std::min(at, l.frames.size() - 1)];
        const auto src = P_->doc.drawings.find(was);
        if (src == P_->doc.drawings.end()) return -1;
        if (at < l.frames.size() && (at == 0 || l.frames[at - 1] != was)) return was;
        Snap before = snap();
        if (at >= l.frames.size()) l.frames.resize(at + 1, was);
        pdoc::Drawing nd = src->second;
        const int64_t id = nd.id = P_->doc.nextId++;
        P_->doc.drawings[id] = std::move(nd);
        for (size_t i = at; i < l.frames.size() && l.frames[i] == was; ++i) l.frames[i] = id;
        l.drawingIds.push_back(id);
        finishStructure(std::move(before), {id});
        return id;
    }

    /** Alarga a exposição: acrescenta, a seguir ao frame [at], mais uma vez o MESMO desenho (editar um altera o outro). */
    bool exposeFrame(size_t layer, size_t at) {
        if (layer >= P_->doc.layers.size()) return false;
        if (at >= P_->doc.layers[layer].frames.size()) return false;
        Snap before = snap();
        pdoc::Layer& l = P_->doc.layers[layer];
        l.frames.insert(l.frames.begin() + static_cast<std::ptrdiff_t>(at + 1), l.frames[at]);
        finishStructure(std::move(before), {});
        return true;
    }

    /** Tira o frame [at] da camada. Um desenho que deixa de aparecer na camada é apagado. A camada fica com pelo menos 1 frame. */
    bool removeFrame(size_t layer, size_t at) {
        if (layer >= P_->doc.layers.size()) return false;
        pdoc::Layer& l0 = P_->doc.layers[layer];
        if (at >= l0.frames.size() || l0.frames.size() <= 1) return false;
        Snap before = snap();
        pdoc::Layer& l = P_->doc.layers[layer];
        const int64_t gone = l.frames[at];
        l.frames.erase(l.frames.begin() + static_cast<std::ptrdiff_t>(at));
        std::vector<int64_t> touched;
        if (gone >= 0 && std::find(l.frames.begin(), l.frames.end(), gone) == l.frames.end()) {
            discard(before, gone);
            l.drawingIds.erase(std::remove(l.drawingIds.begin(), l.drawingIds.end(), gone), l.drawingIds.end());
            touched.push_back(gone);
        }
        finishStructure(std::move(before), touched);
        return true;
    }

    /** Move o frame [from] da camada para a posição [to] (depois de tirado). */
    bool moveFrame(size_t layer, size_t from, size_t to) {
        if (layer >= P_->doc.layers.size()) return false;
        pdoc::Layer& l0 = P_->doc.layers[layer];
        if (from >= l0.frames.size() || to >= l0.frames.size() || from == to) return false;
        Snap before = snap();
        pdoc::Layer& l = P_->doc.layers[layer];
        const int64_t v = l.frames[from];
        l.frames.erase(l.frames.begin() + static_cast<std::ptrdiff_t>(from));
        l.frames.insert(l.frames.begin() + static_cast<std::ptrdiff_t>(to), v);
        finishStructure(std::move(before), {});
        return true;
    }

    // ---------- vários frames seguidos, [from] a [to] inclusive (sempre de UMA camada, cada um num só passo) ----------

    /** Põe uma cópia deles antes do frame [at], empurrando os seguintes. Os desenhos são novos; um que dura vários frames continua a ser um só na cópia. */
    bool copyFrames(size_t layer, size_t from, size_t to, size_t at) {
        if (!ranged(layer, from, to) || at > P_->doc.layers[layer].frames.size()) return false;
        Snap before = snap();
        pdoc::Layer& l = P_->doc.layers[layer];
        std::vector<int64_t> some(l.frames.begin() + static_cast<std::ptrdiff_t>(from), l.frames.begin() + static_cast<std::ptrdiff_t>(to + 1)), made;
        std::map<int64_t, int64_t> twin;
        for (int64_t& f : some) {
            const auto src = P_->doc.drawings.find(f);
            if (src == P_->doc.drawings.end()) { f = -1; continue; }
            const auto it = twin.find(f);
            if (it != twin.end()) { f = it->second; continue; }
            pdoc::Drawing d = src->second;
            d.id = P_->doc.nextId++;
            twin[f] = d.id;
            f = d.id;
            made.push_back(d.id);
            l.drawingIds.push_back(d.id);
            P_->doc.drawings[d.id] = std::move(d);
        }
        l.frames.insert(l.frames.begin() + static_cast<std::ptrdiff_t>(at), some.begin(), some.end());
        finishStructure(std::move(before), made);
        return true;
    }
    /** Leva-os para antes do frame [at] (contado como estavam); dentro deles próprios não muda nada. */
    bool moveFrames(size_t layer, size_t from, size_t to, size_t at) {
        if (!ranged(layer, from, to) || at > P_->doc.layers[layer].frames.size() || (at >= from && at <= to + 1)) return false;
        Snap before = snap();
        std::vector<int64_t>& f = P_->doc.layers[layer].frames;
        const auto i = [&](size_t k) { return f.begin() + static_cast<std::ptrdiff_t>(k); };
        if (at < from) std::rotate(i(at), i(from), i(to + 1)); else std::rotate(i(from), i(to + 1), i(at));
        finishStructure(std::move(before), {});
        return true;
    }
    /** Os [n] lugares a partir de [at] estão todos vazios (ou para lá do fim)? */
    static bool vacant(const pdoc::Doc& doc, const pdoc::Layer& l, size_t at, size_t n) {
        for (size_t i = at; i < std::min(at + n, l.frames.size()); ++i) {
            const auto d = doc.drawings.find(l.frames[i]);
            if (d != doc.drawings.end() && !d->second.strokes.empty()) return false;
        }
        return true;
    }
    /**
     * Larga-os na camada [dst], o primeiro no lugar [at]. Numa cópia, ocupam os lugares onde caem, com o que lá estava. A levá-los para outra camada, ficam nos
     * lugares vazios, ou empurram os desenhos que lá estão; donde saíram ficam lugares em branco, para o resto não mudar de tempo.
     * Para lá do fim, o que durava até aí continua a durar. Devolve o lugar onde caiu o primeiro, ou -1.
     */
    int64_t dropFrames(size_t src, size_t from, size_t to, size_t dst, size_t at, bool copy) {
        std::vector<pdoc::Layer>& all = P_->doc.layers;
        if (!ranged(src, from, to) || dst >= all.size() || at > static_cast<size_t>(pdoc::kMostStart)) return -1;
        const size_t n = to - from + 1;
        if (src == dst) {
            if (at == from) return -1;
            if (!copy) {  // aqui [at] é o lugar com que fica
                at = std::min(at, all[src].frames.size() - n);
                return moveFrames(src, from, to, at > from ? at + n : at) ? static_cast<int64_t>(at) : -1;
            }
        }
        const int64_t scene = P_->doc.length();
        const bool goesOn = to + 1 == all[src].frames.size();  // o último da camada dura até ao fim: lá também
        Snap before = snap();
        std::vector<int64_t> made;
        const auto fresh = [&](pdoc::Layer& l, pdoc::Drawing d) {
            d.id = P_->doc.nextId++;
            const int64_t id = d.id;
            P_->doc.drawings[id] = std::move(d);
            l.drawingIds.push_back(id);
            made.push_back(id);
            return id;
        };
        pdoc::Layer &a = all[src], &b = all[dst];
        std::vector<int64_t> some(a.frames.begin() + static_cast<std::ptrdiff_t>(from), a.frames.begin() + static_cast<std::ptrdiff_t>(to + 1));
        if (!copy) for (size_t i = from; i <= to; ++i) a.frames[i] = -1;
        std::map<int64_t, int64_t> twin;
        for (int64_t& f : some) {
            const auto d = P_->doc.drawings.find(f);
            if (d == P_->doc.drawings.end()) { f = -1; continue; }
            const auto it = twin.find(f);
            if (it != twin.end()) { f = it->second; continue; }
            int64_t id = f;
            if (copy || std::find(a.frames.begin(), a.frames.end(), f) != a.frames.end()) id = fresh(b, d->second);  // ainda se vê donde saiu
            else {
                a.drawingIds.erase(std::remove(a.drawingIds.begin(), a.drawingIds.end(), f), a.drawingIds.end());
                b.drawingIds.push_back(f);
            }
            twin[f] = id;
            f = id;
        }
        if (!copy) for (size_t i = from; i <= to; ++i) a.frames[i] = fresh(a, {});
        for (int64_t& f : some) if (f < 0) f = fresh(b, {});
        if (b.timing == pdoc::TimeLoop) at = std::min(at, b.frames.size());  // depois do ciclo vêm as repetições dele: junta-se ao fim
        const bool holds = b.tail == pdoc::TailHold && !b.frames.empty() && !vacant(P_->doc, b, b.frames.size() - 1, 1);
        while (b.frames.size() < at) b.frames.push_back(holds ? b.frames.back() : fresh(b, {}));
        const bool over = copy || vacant(P_->doc, b, at, n);
        std::vector<int64_t> gone;
        if (over) {
            const size_t end = std::min(at + n, b.frames.size());
            gone.assign(b.frames.begin() + static_cast<std::ptrdiff_t>(at), b.frames.begin() + static_cast<std::ptrdiff_t>(end));
            b.frames.erase(b.frames.begin() + static_cast<std::ptrdiff_t>(at), b.frames.begin() + static_cast<std::ptrdiff_t>(end));
        }
        b.frames.insert(b.frames.begin() + static_cast<std::ptrdiff_t>(at), some.begin(), some.end());
        // o que durava um frame não passa a durar até ao fim só por ser o último na camada nova
        if (src != dst && !goesOn && at + n == b.frames.size() && b.tail == pdoc::TailHold && b.timing == pdoc::TimeNormal && static_cast<int64_t>(at + n) < scene) b.frames.push_back(fresh(b, {}));
        for (const int64_t id : gone) {
            if (id < 0 || std::find(b.frames.begin(), b.frames.end(), id) != b.frames.end() || !P_->doc.drawings.count(id)) continue;
            b.drawingIds.erase(std::remove(b.drawingIds.begin(), b.drawingIds.end(), id), b.drawingIds.end());
            const auto m = std::find(made.begin(), made.end(), id);
            if (m != made.end()) { made.erase(m); P_->doc.drawings.erase(id); continue; }  // nasceu e saiu no mesmo passo
            discard(before, id);
            made.push_back(id);
        }
        finishStructure(std::move(before), made);
        return static_cast<int64_t>(at);
    }
    /** Tira-os. Os desenhos que deixam de aparecer na camada apagam-se; se saírem todos fica um frame em branco. */
    bool removeFrames(size_t layer, size_t from, size_t to) {
        if (!ranged(layer, from, to)) return false;
        Snap before = snap();
        pdoc::Layer& l = P_->doc.layers[layer];
        const auto a = l.frames.begin() + static_cast<std::ptrdiff_t>(from), b = l.frames.begin() + static_cast<std::ptrdiff_t>(to + 1);
        const std::set<int64_t> gone(a, b);
        l.frames.erase(a, b);
        const std::set<int64_t> left(l.frames.begin(), l.frames.end());
        std::vector<int64_t> touched;
        for (const int64_t id : gone) if (id >= 0 && !left.count(id)) { discard(before, id); touched.push_back(id); }
        l.drawingIds.erase(std::remove_if(l.drawingIds.begin(), l.drawingIds.end(), [&](int64_t id) { return gone.count(id) && !left.count(id); }), l.drawingIds.end());
        if (l.frames.empty()) {
            pdoc::Drawing d;
            d.id = P_->doc.nextId++;
            l.frames.push_back(d.id);
            l.drawingIds.push_back(d.id);
            touched.push_back(d.id);
            P_->doc.drawings[d.id] = std::move(d);
        }
        finishStructure(std::move(before), touched);
        return true;
    }

    // ---------- camadas ----------

    /** Camada nova na posição [index] (de baixo para cima), com UM frame vazio que se segura até ao fim. Devolve o id da camada, ou -1. */
    int64_t addLayer(size_t index, const std::string& name, int32_t kind = 0) {
        Snap before = snap();
        index = std::min(index, P_->doc.layers.size());
        pdoc::Layer l;
        l.id = P_->doc.nextId++;
        l.name = name;
        l.kind = kind;
        l.tail = pdoc::TailHold;
        const int64_t did = P_->doc.nextId++;
        pdoc::Drawing nd;
        nd.id = did;
        P_->doc.drawings[did] = std::move(nd);
        l.frames = {did};
        l.drawingIds = {did};
        const int64_t lid = l.id;
        P_->doc.layers.insert(P_->doc.layers.begin() + static_cast<std::ptrdiff_t>(index), std::move(l));
        finishStructure(std::move(before), {did});
        return lid;
    }

    /**
     * Desenhos novos entre o que os frames [from, to) mostram e o de [to], espalhados por igual. Se não couberem todos, o espaço cresce e o
     * resto da camada chega-se. Devolve os ids deles, pela ordem.
     */
    std::vector<int64_t> putBetween(size_t layer, size_t from, size_t to, std::vector<std::vector<pdoc::Stroke>> art) {
        if (layer >= P_->doc.layers.size() || art.empty() || from >= to || to > P_->doc.layers[layer].frames.size()) return {};
        Snap before = snap();
        pdoc::Layer& l = P_->doc.layers[layer];
        const size_t parts = art.size() + 1;
        if (to - from < parts) {
            const size_t more = parts - (to - from);
            l.frames.insert(l.frames.begin() + static_cast<std::ptrdiff_t>(to), more, l.frames[from]);
            to += more;
        }
        std::vector<int64_t> made;
        for (size_t k = 1; k < parts; ++k) {
            pdoc::Drawing d;
            d.id = P_->doc.nextId++;
            d.strokes = std::move(art[k - 1]);
            for (size_t i = from + (k * (to - from) + parts / 2) / parts; i < to; ++i) l.frames[i] = d.id;
            l.drawingIds.push_back(d.id);
            made.push_back(d.id);
            P_->doc.drawings[d.id] = std::move(d);
        }
        finishStructure(std::move(before), made);
        return made;
    }

    // ---------- a camada que fala (studio_lips.hpp) ----------

    /** Camada nova na posição [index] com uma boca por desenho, [art]; mostra a primeira. Devolve o id dela. */
    int64_t addMouths(size_t index, const std::string& name, std::vector<std::vector<pdoc::Stroke>> art) {
        if (art.size() < 2) return -1;
        Snap before = snap();
        pdoc::Layer l;
        l.id = P_->doc.nextId++;
        l.name = name;
        l.tail = pdoc::TailHold;
        for (std::vector<pdoc::Stroke>& one : art) {
            pdoc::Drawing d;
            d.id = P_->doc.nextId++;
            d.strokes = std::move(one);
            l.mouths.push_back(d.id);
            P_->doc.drawings[d.id] = std::move(d);
        }
        l.drawingIds = l.mouths;
        l.frames = {l.mouths[0]};
        const int64_t id = l.id;
        const std::vector<int64_t> made = l.mouths;
        P_->doc.layers.insert(P_->doc.layers.begin() + static_cast<std::ptrdiff_t>(std::min(index, P_->doc.layers.size())), std::move(l));
        finishStructure(std::move(before), made);
        return id;
    }
    /** As bocas [shapes] a partir do frame [at] da camada, que cresce se for preciso. Uma boca apagada volta com [again](qual). */
    template <class Again> bool say(size_t layer, size_t at, const std::vector<int>& shapes, Again&& again) {
        if (layer >= P_->doc.layers.size() || shapes.empty() || P_->doc.layers[layer].mouths.empty()) return false;
        Snap before = snap();
        std::vector<int64_t> made;
        pdoc::Layer& l = P_->doc.layers[layer];
        const std::vector<int64_t> was = l.frames;
        const auto of = [&](int k) {
            int64_t& id = l.mouths[static_cast<size_t>(k) < l.mouths.size() ? static_cast<size_t>(k) : 0];
            if (!P_->doc.drawings.count(id)) {
                pdoc::Drawing d;
                d.id = id = P_->doc.nextId++;
                d.strokes = again(k);
                P_->doc.drawings[id] = std::move(d);
                l.drawingIds.push_back(id);
                made.push_back(id);
            }
            return id;
        };
        if (l.frames.size() < at) l.frames.resize(at, l.frames.empty() ? of(0) : l.frames.back());
        if (l.frames.size() < at + shapes.size()) l.frames.resize(at + shapes.size(), -1);
        for (size_t i = 0; i < shapes.size(); ++i) l.frames[at + i] = of(shapes[i]);
        if (made.empty() && l.frames == was) return false;
        // o que a pessoa tinha desenhado só nesses frames deixa de se ver: apaga-se, como ao tirar frames (as bocas ficam sempre)
        const std::set<int64_t> left(l.frames.begin(), l.frames.end()), keep(l.mouths.begin(), l.mouths.end());
        for (const int64_t id : std::set<int64_t>(was.begin(), was.end()))
            if (id >= 0 && !left.count(id) && !keep.count(id)) { discard(before, id); made.push_back(id); l.drawingIds.erase(std::remove(l.drawingIds.begin(), l.drawingIds.end(), id), l.drawingIds.end()); }
        finishStructure(std::move(before), made);
        return true;
    }

    bool removeLayer(size_t index) {
        if (index >= P_->doc.layers.size() || P_->doc.layers.size() <= 1) return false;
        Snap before = snap();
        std::vector<int64_t> touched;
        for (int64_t d : P_->doc.layers[index].drawingIds) { discard(before, d); touched.push_back(d); }
        P_->doc.layers.erase(P_->doc.layers.begin() + static_cast<std::ptrdiff_t>(index));
        finishStructure(std::move(before), touched);
        return true;
    }

    /**
     * Cópia da camada, logo por cima; [blank]: só os tempos, com desenhos vazios, logo por baixo (para pintar debaixo da linha).
     * Os frames que partilhavam um desenho continuam a partilhá-lo na cópia. Devolve o id da camada nova, ou -1.
     */
    int64_t duplicateLayer(size_t index, const std::string& name, bool blank) {
        if (index >= P_->doc.layers.size()) return -1;
        Snap before = snap();
        pdoc::Layer l = P_->doc.layers[index];
        l.id = P_->doc.nextId++;
        l.name = name;
        for (const int64_t f : l.frames)  // um projeto antigo pode ter frames que a lista de desenhos não refere
            if (f >= 0 && std::find(l.drawingIds.begin(), l.drawingIds.end(), f) == l.drawingIds.end()) l.drawingIds.push_back(f);
        std::map<int64_t, int64_t> twin;
        std::vector<int64_t> made;
        for (int64_t& id : l.drawingIds) {
            const int64_t fresh = P_->doc.nextId++;
            pdoc::Drawing d;
            const auto src = P_->doc.drawings.find(id);
            if (!blank && src != P_->doc.drawings.end()) d = src->second;
            d.id = fresh;
            P_->doc.drawings[fresh] = std::move(d);
            twin[id] = fresh;
            made.push_back(fresh);
            id = fresh;
        }
        for (int64_t& f : l.frames) {
            const auto it = twin.find(f);
            f = it == twin.end() ? -1 : it->second;
        }
        for (int64_t& m : l.mouths) { const auto it = twin.find(m); m = it == twin.end() ? -1 : it->second; }
        const int64_t id = l.id;
        P_->doc.layers.insert(P_->doc.layers.begin() + static_cast<std::ptrdiff_t>(blank ? index : index + 1), std::move(l));
        finishStructure(std::move(before), made);
        return id;
    }

    bool moveLayer(size_t from, size_t to) {
        const size_t n = P_->doc.layers.size();
        if (from >= n || to >= n || from == to) return false;
        Snap before = snap();
        pdoc::Layer l = std::move(P_->doc.layers[from]);
        P_->doc.layers.erase(P_->doc.layers.begin() + static_cast<std::ptrdiff_t>(from));
        P_->doc.layers.insert(P_->doc.layers.begin() + static_cast<std::ptrdiff_t>(to), std::move(l));
        finishStructure(std::move(before), {});
        return true;
    }

    /** Muda propriedades da camada; só se aplica o que vier preenchido. */
    struct Props {
        const std::string* name = nullptr;
        const int32_t* opacity = nullptr;
        const bool* visible = nullptr;
        const int32_t* tail = nullptr;
        const int32_t* timing = nullptr;
        const int32_t* repeats = nullptr;  // 0 = até ao fim
        const int32_t* start = nullptr;
        const bool* keep = nullptr;
        const motion::Motion* move = nullptr;
        const bones::Rig* bones = nullptr;
        const net::Net* net = nullptr;
        const style::Style* style = nullptr;
    };
    bool setLayerProps(size_t index, const Props& p) {
        if (index >= P_->doc.layers.size()) return false;
        Snap before = snap();
        pdoc::Layer& l = P_->doc.layers[index];
        if (p.name) l.name = *p.name;
        if (p.opacity) l.opacity = std::max<int32_t>(0, std::min<int32_t>(100, *p.opacity));
        if (p.visible) l.visible = *p.visible;
        if (p.tail) l.tail = std::max<int32_t>(0, std::min<int32_t>(2, *p.tail));
        if (p.timing) l.timing = std::max<int32_t>(0, std::min<int32_t>(2, *p.timing));
        if (p.repeats) l.repeats = std::max(0, std::min(pdoc::kMostRepeats, *p.repeats));
        if (p.start) l.start = std::max(0, std::min(pdoc::kMostStart, *p.start));
        if (p.keep) l.keep = *p.keep;
        if (p.move) l.move = *p.move;
        if (p.bones) l.bones = *p.bones;
        if (p.net) l.net = *p.net;
        if (p.style) l.style = style::tidy(*p.style);
        finishStructure(std::move(before), {});
        return true;
    }

    void setCamera(motion::Motion m) {
        Snap before = snap();
        P_->doc.camera = std::move(m);
        finishStructure(std::move(before), {});
    }
    /** O esqueleto do boneco passa a ser este; [ties]: e estas camadas passam a seguir estes ossos. */
    void setSkeleton(bones::Rig r, const std::map<int64_t, std::vector<int32_t>>& ties = {}) {
        Snap before = snap();
        P_->doc.skeleton = std::move(r);
        for (pdoc::Layer& l : P_->doc.layers) if (const auto t = ties.find(l.id); t != ties.end()) l.binds = t->second;
        finishStructure(std::move(before), {});
    }
    /** As faixas de som passam a ser estas. */
    void setTracks(std::vector<pdoc::Track> tracks) {
        Change c;
        c.kind = Change::Sound;
        c.tracksBefore = std::move(P_->doc.tracks);
        P_->doc.tracks = std::move(tracks);
        c.tracksAfter = P_->doc.tracks;
        record(std::move(c));
    }
    /** A última exposição da camada passa a ir até ao frame [n] (exclusive). */
    bool stretchLayer(size_t index, size_t n) {
        if (index >= P_->doc.layers.size() || P_->doc.layers[index].frames.size() >= n) return false;
        Snap before = snap();
        std::vector<int64_t>& f = P_->doc.layers[index].frames;
        f.resize(n, f.empty() ? -1 : f.back());
        finishStructure(std::move(before), {});
        return true;
    }

    /** Duração fixa da animação (0 = a da camada mais longa). */
    bool setSceneLength(int32_t n) {
        Snap before = snap();
        P_->doc.sceneLength = std::max<int32_t>(0, n);
        finishStructure(std::move(before), {});
        return true;
    }

private:
    bool ranged(size_t layer, size_t from, size_t to) const { return layer < P_->doc.layers.size() && from <= to && to < P_->doc.layers[layer].frames.size(); }

    struct Snap {
        std::vector<pdoc::Layer> layers;
        int32_t sceneLength = 0;
        motion::Motion camera;
        bones::Rig skeleton;
        std::map<int64_t, std::unique_ptr<pdoc::Drawing>> drawings;  // só os desenhos que a operação vai tocar
    };
    struct Change {
        enum Kind { StrokeDelta, Structure, Place, Sound } kind = StrokeDelta;
        // traços
        int64_t drawing = -1;
        bool added = true;
        std::vector<std::pair<size_t, pdoc::Stroke>> items;
        struct Moved { size_t stroke; Xform before, after; };
        std::vector<Moved> places;  // Place
        std::vector<pdoc::Track> tracksBefore, tracksAfter;  // Sound
        // estrutura
        std::vector<pdoc::Layer> layersBefore, layersAfter;
        int32_t sceneBefore = 0, sceneAfter = 0;
        motion::Motion cameraBefore, cameraAfter;
        bones::Rig skeletonBefore, skeletonAfter;
        std::map<int64_t, std::unique_ptr<pdoc::Drawing>> drawingsBefore, drawingsAfter;  // nulo = não existia
    };
    struct Step {
        std::vector<Change> changes;
        uint64_t id = 0;
    };

    /** Foto das camadas (pequenas) antes de uma operação de estrutura. Os desenhos não se copiam: só passam para aqui os apagados. */
    Snap snap() {
        Snap s;
        s.layers = P_->doc.layers;
        s.sceneLength = P_->doc.sceneLength;
        s.camera = P_->doc.camera;
        s.skeleton = P_->doc.skeleton;
        return s;
    }

    void pour(pdoc::Layer& l, size_t at, std::vector<Film> film, std::vector<int64_t>* ids) {
        std::vector<int64_t> frames;
        for (Film& f : film) {
            pdoc::Drawing d;
            d.id = P_->doc.nextId++;
            d.strokes = std::move(f.strokes);
            frames.insert(frames.end(), static_cast<size_t>(std::max(1, f.hold)), d.id);
            l.drawingIds.push_back(d.id);
            ids->push_back(d.id);
            P_->doc.drawings[d.id] = std::move(d);
        }
        l.frames.insert(l.frames.begin() + static_cast<std::ptrdiff_t>(std::min(at, l.frames.size())), frames.begin(), frames.end());
    }

    /** Apaga um desenho do projeto; fica na foto, para se poder desfazer. */
    void discard(Snap& s, int64_t id) {
        auto d = P_->doc.drawings.find(id);
        if (d == P_->doc.drawings.end()) return;
        s.drawings[id] = std::make_unique<pdoc::Drawing>(std::move(d->second));
        P_->doc.drawings.erase(d);
    }

    void finishStructure(Snap before, const std::vector<int64_t>& touchedIds) {
        Change c;
        c.kind = Change::Structure;
        c.layersBefore = std::move(before.layers);
        c.layersAfter = P_->doc.layers;
        c.sceneBefore = before.sceneLength;
        c.sceneAfter = P_->doc.sceneLength;
        c.cameraBefore = std::move(before.camera);
        c.cameraAfter = P_->doc.camera;
        c.skeletonBefore = std::move(before.skeleton);
        c.skeletonAfter = P_->doc.skeleton;
        // Só guarda o que mudou de facto: desenhos que existiam e já não existem (antes), e os que não existiam e agora existem (depois).
        for (auto& kv : before.drawings)
            if (P_->doc.drawings.find(kv.first) == P_->doc.drawings.end()) c.drawingsBefore[kv.first] = std::move(kv.second);
        for (int64_t id : touchedIds) {
            auto d = P_->doc.drawings.find(id);
            if (d != P_->doc.drawings.end() && c.drawingsBefore.find(id) == c.drawingsBefore.end()) {
                c.drawingsBefore[id] = nullptr;
                c.drawingsAfter[id] = std::make_unique<pdoc::Drawing>(d->second);
            }
        }
        for (const auto& kv : c.drawingsBefore) touch(kv.first);
        for (const auto& kv : c.drawingsAfter) touch(kv.first);
        record(std::move(c));
    }

    void touchTruncated(int64_t id, size_t newSize) {
        P_->touchDrawing(id);
        if (onStrokesTruncated) onStrokesTruncated(id, newSize);
        else if (onDrawingChanged) onDrawingChanged(id);
    }
    void touchAppended(int64_t id, size_t first, size_t count) {
        P_->touchDrawing(id);
        if (onStrokesAppended) onStrokesAppended(id, first, count);
        else if (onDrawingChanged) onDrawingChanged(id);
    }

    void touchPlaced(int64_t id) {
        P_->touchDrawing(id);
        if (onStrokesPlaced) onStrokesPlaced(id);
        else if (onDrawingChanged) onDrawingChanged(id);
    }

    void touch(int64_t id) {
        P_->touchDrawing(id);
        if (onDrawingChanged) onDrawingChanged(id);
    }

    void record(Change c) {
        group_.changes.push_back(std::move(c));
        if (depth_ == 0) flushGroup();
    }
    void flushGroup() {
        if (group_.changes.empty()) return;
        group_.id = ++lastStep_;
        undo_.push_back(std::move(group_));
        group_ = {};
        redo_.clear();
        while (undo_.size() > maxSteps_) { floor_ = undo_.front().id; undo_.erase(undo_.begin()); }
    }

    void setDrawing(int64_t id, const std::unique_ptr<pdoc::Drawing>& d) {
        if (d) P_->doc.drawings[id] = *d; else P_->doc.drawings.erase(id);
        touch(id);
    }

    void apply(Change& c, bool forward) {
        if (c.kind == Change::StrokeDelta) {
            auto d = P_->doc.drawings.find(c.drawing);
            if (d == P_->doc.drawings.end()) return;
            auto& v = d->second.strokes;
            const bool insert = c.added == forward;  // acrescentar ao refazer um "acrescentado"; ao desfazer um "apagado"
            if (insert) {
                const size_t before = v.size();
                bool atEnd = true;
                for (size_t k = 0; k < c.items.size(); ++k) atEnd = atEnd && c.items[k].first == before + k;
                for (auto& it : c.items) v.insert(v.begin() + static_cast<std::ptrdiff_t>(std::min(it.first, v.size())), it.second);
                if (atEnd && !c.items.empty()) { touchAppended(c.drawing, before, c.items.size()); return; }
            } else {
                bool tail = true;
                for (size_t k = 0; k < c.items.size(); ++k) tail = tail && c.items[k].first == v.size() - c.items.size() + k;
                for (size_t k = c.items.size(); k-- > 0;) if (c.items[k].first < v.size()) v.erase(v.begin() + static_cast<std::ptrdiff_t>(c.items[k].first));
                if (tail) { touchTruncated(c.drawing, v.size()); return; }
            }
            touch(c.drawing);
            return;
        }
        if (c.kind == Change::Place) {
            auto d = P_->doc.drawings.find(c.drawing);
            if (d == P_->doc.drawings.end()) return;
            for (const auto& m : c.places)
                if (m.stroke < d->second.strokes.size()) d->second.strokes[m.stroke].place = forward ? m.after : m.before;
            touchPlaced(c.drawing);
            return;
        }
        if (c.kind == Change::Sound) { P_->doc.tracks = forward ? c.tracksAfter : c.tracksBefore; return; }
        P_->doc.layers = forward ? c.layersAfter : c.layersBefore;
        P_->doc.sceneLength = forward ? c.sceneAfter : c.sceneBefore;
        P_->doc.camera = forward ? c.cameraAfter : c.cameraBefore;
        P_->doc.skeleton = forward ? c.skeletonAfter : c.skeletonBefore;
        // desenhos: ao ir para a frente, os "depois" aparecem e os que só existiam "antes" desaparecem; ao voltar, o contrário
        for (auto& kv : c.drawingsBefore) {
            const bool existsAfter = c.drawingsAfter.find(kv.first) != c.drawingsAfter.end();
            if (forward) { if (!existsAfter) { P_->doc.drawings.erase(kv.first); touch(kv.first); } else setDrawing(kv.first, c.drawingsAfter[kv.first]); }
            else setDrawing(kv.first, kv.second);
        }
    }

    pstore::Project* P_;
    size_t maxSteps_;
    std::vector<Step> undo_, redo_;
    Step group_;
    uint64_t lastStep_ = 0, floor_ = 0;  // [floor_]: o ponto antes do passo mais antigo
    int depth_ = 0;
};

}  // namespace studio::dedit
