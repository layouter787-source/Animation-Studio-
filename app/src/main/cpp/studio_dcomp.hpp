// Composição do documento em C++: o frame de uma animação com camadas independentes (cada uma com os seus frames e o seu "depois do
// fim": segurar, vazio ou repetir) juntado num buffer RGBA, a partir de desenhos já pintados em tiles.
//
// Três ideias, como nos programas profissionais:
//  1. O desenho é um dado (um "cel"): pinta-se UMA vez para uma camada de tiles e fica em cache; mudar de frame não repinta nada.
//  2. Só se refaz o que mudou: compara-se o que cada camada mostra agora com o que mostrava na última composição e refazem-se
//     apenas os píxeis onde o antigo ou o novo desenho tem tinta (retângulo sujo).
//  3. A cache tem orçamento de memória: sai primeiro o desenho usado há mais tempo, nunca um que esteja no ecrã.
//
// Depende só do canvas (tiles) e do modelo do documento; quem pinta um desenho é um "pintor" entregue por quem chama (ver
// studio_dpaint.hpp), por isso o núcleo testa-se sem pincéis.
#pragma once
#include <algorithm>
#include <atomic>
#include <thread>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <vector>

#include "studio_canvas.hpp"
#include "studio_pdoc.hpp"

namespace studio::dcomp {

using canvas::kTile;
using canvas::Rect;

/** Pinta o desenho [id] na camada (vazia). Devolve false se o desenho não existe ou não se conseguiu pintar (fica transparente). */
using Painter = std::function<bool(int64_t id, canvas::Layer& into)>;

/** Retângulo (em píxeis, arredondado aos tiles) que contém tudo o que a camada tem pintado. */
inline Rect bounds(const canvas::Layer& L) {
    Rect r;
    const int tx = (L.width() + kTile - 1) / kTile, ty = (L.height() + kTile - 1) / kTile;
    for (int y = 0; y < ty; ++y)
        for (int x = 0; x < tx; ++x)
            if (L.tile(x, y)) r.add(Rect{x * kTile, y * kTile, std::min((x + 1) * kTile, L.width()), std::min((y + 1) * kTile, L.height())});
    return r;
}

/** Cache de desenhos pintados, com orçamento de memória. */
class DrawingCache {
public:
    explicit DrawingCache(size_t budgetBytes = size_t{256} << 20) : budget_(budgetBytes) {}

    /** Desenho pintado (pinta se ainda não está em cache). Nunca nulo. */
    std::shared_ptr<const canvas::Layer> get(int64_t id, int w, int h, const Painter& paint) {
        auto it = map_.find(id);
        if (it != map_.end() && it->second.w == w && it->second.h == h) {
            it->second.used = ++tick_;
            return it->second.layer;
        }
        if (it != map_.end()) { bytes_ -= it->second.bytes; map_.erase(it); }
        auto layer = std::make_shared<canvas::Layer>(w, h);
        if (paint) paint(id, *layer);
        return insert(id, w, h, std::move(layer));
    }

    /**
     * Pinta em paralelo os desenhos de [ids] que ainda não estão em cache (cada thread pinta o seu, sem partilhar nada que se escreva:
     * o documento só é lido) e guarda-os. Com menos de dois em falta não faz nada (o [get] seguinte pinta). O resultado é igual ao de pintar um a um.
     */
    void prefetch(const std::vector<int64_t>& ids, int w, int h, const Painter& paint, unsigned maxThreads) {
        if (!paint) return;
        std::vector<int64_t> miss;
        for (int64_t id : ids) {
            auto it = map_.find(id);
            if (it != map_.end() && it->second.w == w && it->second.h == h) continue;
            if (std::find(miss.begin(), miss.end(), id) == miss.end()) miss.push_back(id);
        }
        if (miss.size() < 2 || maxThreads < 2) return;
        std::vector<std::shared_ptr<canvas::Layer>> out(miss.size());
        std::atomic<size_t> next{0};
        auto work = [&]() {
            for (size_t i = next.fetch_add(1); i < miss.size(); i = next.fetch_add(1)) {
                auto layer = std::make_shared<canvas::Layer>(w, h);
                paint(miss[i], *layer);
                out[i] = std::move(layer);
            }
        };
        const unsigned n = static_cast<unsigned>(std::min<size_t>(maxThreads, miss.size()));
        std::vector<std::thread> pool;
        for (unsigned t = 1; t < n; ++t) pool.emplace_back(work);
        work();
        for (auto& th : pool) th.join();
        for (size_t i = 0; i < miss.size(); ++i) {
            auto it = map_.find(miss[i]);
            if (it != map_.end()) { bytes_ -= it->second.bytes; map_.erase(it); }
            insert(miss[i], w, h, std::move(out[i]));
        }
    }

    /**
     * Pinta por cima do desenho [id] em cache (traços acrescentados no fim, a partir do traço [first]): [fn] recebe a camada e o passo fica
     * guardado (só os tiles tocados) para o desfazer poder voltar atrás sem repintar. Devolve false se o desenho não está em cache com este
     * tamanho; [changed] fica com a zona alterada.
     */
    bool patch(int64_t id, int w, int h, size_t first, const std::function<void(canvas::Layer&)>& fn, Rect* changed) {
        auto it = map_.find(id);
        if (it == map_.end() || it->second.w != w || it->second.h != h) return false;
        Entry& e = it->second;
        e.used = ++tick_;
        e.layer->clearDirty();
        e.layer->beginStroke();
        fn(*e.layer);
        Step st;
        st.first = first;
        st.undo = e.layer->endStroke();
        *changed = e.layer->dirty();
        e.layer->clearDirty();
        e.steps.push_back(std::move(st));
        while (e.steps.size() > kMaxSteps) e.steps.pop_front();
        reaccount(e);
        evict(id);
        return true;
    }

    /** Os traços do fim do desenho [id] (a partir do [newSize]) foram tirados: se o último passo guardado foi o que os pintou, desfaz-se só ele. */
    bool unpatch(int64_t id, int w, int h, size_t newSize, Rect* changed) {
        auto it = map_.find(id);
        if (it == map_.end() || it->second.w != w || it->second.h != h) return false;
        Entry& e = it->second;
        if (e.steps.empty() || e.steps.back().first != newSize) return false;
        e.used = ++tick_;
        e.layer->clearDirty();
        e.layer->apply(std::move(e.steps.back().undo));
        e.steps.pop_back();
        *changed = e.layer->dirty();
        e.layer->clearDirty();
        reaccount(e);
        return true;
    }

    /** O desenho mudou (ou deixou de existir): a próxima vez pinta-se de novo. */
    void invalidate(int64_t id) {
        auto it = map_.find(id);
        if (it == map_.end()) return;
        bytes_ -= it->second.bytes;
        map_.erase(it);
    }
    void clear() { map_.clear(); bytes_ = 0; }

    size_t bytes() const { return bytes_; }
    size_t count() const { return map_.size(); }
    /** Quantas vezes se pintou um desenho desde o início (para medir a cache). */
    uint64_t painted() const { return painted_; }
    void setBudget(size_t b) { budget_ = b; }

private:
    static constexpr size_t kMaxSteps = 64;  // passos de pintura incremental guardados por desenho
    struct Step {
        size_t first = 0;  // nº de traços que o desenho tinha antes do passo
        canvas::Layer::UndoStep undo;
        size_t bytes() const { size_t n = 0; for (const auto& kv : undo.before) if (kv.second) n += sizeof(canvas::Tile); return n; }
    };
    struct Entry {
        std::shared_ptr<canvas::Layer> layer;
        int w = 0, h = 0;
        size_t bytes = 0;
        uint64_t used = 0;
        std::deque<Step> steps;
    };
    std::shared_ptr<const canvas::Layer> insert(int64_t id, int w, int h, std::shared_ptr<canvas::Layer> layer) {
        ++painted_;
        layer->clearDirty();
        Entry e;
        e.layer = layer;
        e.w = w; e.h = h;
        e.bytes = layer->tileCount() * sizeof(canvas::Tile);
        e.used = ++tick_;
        bytes_ += e.bytes;
        map_[id] = std::move(e);
        evict(id);
        return layer;
    }
    void reaccount(Entry& e) {
        size_t now = e.layer->tileCount() * sizeof(canvas::Tile);
        for (const Step& st : e.steps) now += st.bytes();
        bytes_ = bytes_ - e.bytes + now;
        e.bytes = now;
    }
    /** Tira o menos usado, mas só quem ninguém mais está a usar (use_count 1) e nunca o que acabou de entrar. */
    void evict(int64_t keep) {
        while (bytes_ > budget_) {
            auto victim = map_.end();
            for (auto it = map_.begin(); it != map_.end(); ++it) {
                if (it->first == keep || it->second.layer.use_count() > 1) continue;
                if (victim == map_.end() || it->second.used < victim->second.used) victim = it;
            }
            if (victim == map_.end()) return;
            bytes_ -= victim->second.bytes;
            map_.erase(victim);
        }
    }
    std::map<int64_t, Entry> map_;
    size_t budget_;
    size_t bytes_ = 0;
    uint64_t tick_ = 0, painted_ = 0;
};

/** Mantém o buffer RGBA da folha e refaz só o que mudou entre duas composições. */
class Compositor {
public:
    Compositor(int w, int h, size_t cacheBudget = size_t{256} << 20) : cache(cacheBudget), w_(w), h_(h), px_(static_cast<size_t>(w) * h * 4, 255) {}

    DrawingCache cache;
    uint8_t background[3] = {255, 255, 255};
    /** Threads para pintar desenhos em falta (1 = sem paralelismo). */
    unsigned threads = std::max(1u, std::min(4u, std::thread::hardware_concurrency()));
    /**
     * Onion skin: quantos desenhos vizinhos de cada camada de desenho se mostram, numa só cor, por cima do cenário e
     * por baixo dos desenhos do frame. Um frame prolongado conta uma vez só (mostra-se o desenho diferente mais próximo).
     */
    int onionBefore = 0, onionAfter = 0;
    static constexpr uint32_t kOnionBefore = 0xFFFF5C7Au, kOnionAfter = 0xFF3DD9A0u;  // vermelho e verde

    int width() const { return w_; }
    int height() const { return h_; }
    /** RGBA8 opaco, w*h*4, linhas seguidas. */
    const std::vector<uint8_t>& pixels() const { return px_; }

    /** Esquece o que foi composto: a próxima composição refaz tudo (por exemplo, depois de mudar a cor de fundo). */
    void invalidateAll() { prev_.clear(); }

    /** O desenho foi editado: sai da cache e a próxima composição refaz as zonas onde ele aparece. */
    void invalidateDrawing(int64_t id) { cache.invalidate(id); }

    /** Traços acrescentados no fim do desenho [id]: se ele está em cache pinta só os novos por cima (custa o que se pinta, não o desenho todo). */
    bool patchDrawing(int64_t id, size_t first, const std::function<void(canvas::Layer&)>& paint) {
        Rect r;
        if (!cache.patch(id, w_, h_, first, paint, &r)) return false;
        pending_.add(r);
        return true;
    }
    /** Traços tirados do fim do desenho [id]: devolve true se se voltou atrás só nos tiles tocados; senão o chamador invalida o desenho. */
    bool unpatchDrawing(int64_t id, size_t newSize) {
        Rect r;
        if (!cache.unpatch(id, w_, h_, newSize, &r)) return false;
        pending_.add(r);
        return true;
    }

    /** Compõe o frame [frame] do documento. Devolve o retângulo de píxeis que mudou desde a composição anterior
     *  (vazio se nada mudou; a folha toda na primeira vez ou se as camadas mudaram de número ou ordem). */
    Rect compose(const pdoc::Doc& doc, int64_t frame, const Painter& paint) {
        const std::vector<Ghost> ghosts = onionGhosts(doc, frame);
        if (threads > 1) {
            std::vector<int64_t> want;
            for (const pdoc::Layer& l : doc.layers) {
                const int op = std::max(0, std::min(100, static_cast<int>(l.opacity)));
                const int64_t d = (l.visible && op > 0) ? l.drawingAt(frame) : -1;
                if (d >= 0) want.push_back(d);
            }
            for (const Ghost& g : ghosts) want.push_back(g.drawing);
            cache.prefetch(want, w_, h_, paint, threads);
        }
        std::vector<State> now;
        now.reserve(doc.layers.size() + ghosts.size());
        bool ghostsPlaced = false;
        auto placeGhosts = [&]() {
            ghostsPlaced = true;
            for (const Ghost& g : ghosts) {
                State s;
                s.layerId = g.layerId;
                s.drawing = g.drawing;
                s.opacity = g.opacity;
                s.tint = g.tint;
                s.layer = cache.get(g.drawing, w_, h_, paint);
                now.push_back(std::move(s));
            }
        };
        for (const pdoc::Layer& l : doc.layers) {
            if (!ghostsPlaced && l.kind == 0) placeGhosts();
            State s;
            s.layerId = l.id;
            s.opacity = std::max(0, std::min(100, static_cast<int>(l.opacity)));
            s.drawing = (l.visible && s.opacity > 0) ? l.drawingAt(frame) : -1;
            if (s.drawing >= 0) s.layer = cache.get(s.drawing, w_, h_, paint);
            now.push_back(std::move(s));
        }
        bool structural = prev_.size() != now.size();
        for (size_t i = 0; !structural && i < now.size(); ++i)
            structural = prev_[i].layerId != now[i].layerId || prev_[i].tint != now[i].tint;
        Rect dirty;
        if (structural) {
            dirty = Rect{0, 0, w_, h_};
        } else {
            for (size_t i = 0; i < now.size(); ++i) {
                const State& a = prev_[i];
                const State& b = now[i];
                if (a.layer == b.layer && a.opacity == b.opacity) continue;
                if (a.layer) dirty.add(bounds(*a.layer));
                if (b.layer) dirty.add(bounds(*b.layer));
            }
        }
        dirty.add(pending_);
        pending_ = Rect{};
        for (int k = 0; k < 3; ++k) if (bg_[k] != background[k]) { dirty = Rect{0, 0, w_, h_}; break; }
        for (int k = 0; k < 3; ++k) bg_[k] = background[k];
        dirty.x0 = std::max(dirty.x0, 0); dirty.y0 = std::max(dirty.y0, 0);
        dirty.x1 = std::min(dirty.x1, w_); dirty.y1 = std::min(dirty.y1, h_);
        prev_ = std::move(now);
        if (dirty.empty()) return Rect{};
        paintRect(dirty);
        return dirty;
    }

private:
    struct State {
        int64_t layerId = 0;
        int64_t drawing = -1;
        int opacity = 100;
        uint32_t tint = 0;                            // 0 = cores do desenho; senão é onion skin nesta cor
        std::shared_ptr<const canvas::Layer> layer;  // nulo = a camada não mostra nada
    };

    struct Ghost { int64_t layerId, drawing; int opacity; uint32_t tint; };

    /** Os desenhos vizinhos a mostrar, do mais distante para o mais próximo (o mais próximo fica por cima). */
    std::vector<Ghost> onionGhosts(const pdoc::Doc& doc, int64_t frame) const {
        std::vector<Ghost> out;
        if (onionBefore <= 0 && onionAfter <= 0) return out;
        const int64_t length = doc.length();
        for (const pdoc::Layer& l : doc.layers) {
            if (l.kind != 0 || !l.visible || l.opacity <= 0) continue;
            const int64_t current = l.drawingAt(frame);
            for (int side = 0; side < 2; ++side) {
                const int want = side == 0 ? onionBefore : onionAfter;
                std::vector<int64_t> found;
                for (int64_t f = frame + (side == 0 ? -1 : 1); f >= 0 && f < length && static_cast<int>(found.size()) < want; f += side == 0 ? -1 : 1) {
                    const int64_t d = l.drawingAt(f);
                    if (d < 0 || d == current || std::find(found.begin(), found.end(), d) != found.end()) continue;
                    found.push_back(d);
                }
                for (size_t k = found.size(); k-- > 0;) {
                    const int alpha = 34 / static_cast<int>(k + 1);
                    out.push_back({l.id, found[k], std::max(1, std::min(100, static_cast<int>(l.opacity)) * alpha / 100),
                                   side == 0 ? kOnionBefore : kOnionAfter});
                }
            }
        }
        return out;
    }

    /** Refaz os píxeis de [r]: fundo e, por cima, cada camada de baixo para cima (premultiplicado, com a opacidade da camada). */
    void paintRect(const Rect& r) {
        for (int ty = r.y0 / kTile; ty <= (r.y1 - 1) / kTile; ++ty)
            for (int tx = r.x0 / kTile; tx <= (r.x1 - 1) / kTile; ++tx) {
                const int xa = std::max(r.x0, tx * kTile), xb = std::min(r.x1, (tx + 1) * kTile);
                const int ya = std::max(r.y0, ty * kTile), yb = std::min(r.y1, (ty + 1) * kTile);
                for (int y = ya; y < yb; ++y) {
                    uint8_t* row = px_.data() + (static_cast<size_t>(y) * w_ + xa) * 4;
                    for (int x = xa; x < xb; ++x, row += 4) { row[0] = bg_[0]; row[1] = bg_[1]; row[2] = bg_[2]; row[3] = 255; }
                }
                for (const State& s : prev_) {
                    if (!s.layer) continue;
                    const canvas::Tile* t = s.layer->tile(tx, ty);
                    if (!t) continue;
                    const int f = s.opacity * 256 / 100;  // 0..256
                    for (int y = ya; y < yb; ++y) {
                        const uint8_t* src = t->data() + ((y % kTile) * kTile + (xa % kTile)) * 4;
                        uint8_t* dst = px_.data() + (static_cast<size_t>(y) * w_ + xa) * 4;
                        for (int x = xa; x < xb; ++x, src += 4, dst += 4) {
                            if (!src[3]) continue;
                            const int sa = (src[3] * f) >> 8;
                            if (sa <= 0) continue;
                            const int k = 255 - sa;
                            for (int c = 0; c < 3; ++c) {
                                const int ink = s.tint ? static_cast<int>((s.tint >> (16 - 8 * c)) & 255u) * sa / 255 : (src[c] * f) >> 8;
                                const int v = ink + (dst[c] * k + 127) / 255;
                                dst[c] = static_cast<uint8_t>(v > 255 ? 255 : v);
                            }
                        }
                    }
                }
            }
    }

    int w_, h_;
    std::vector<uint8_t> px_;
    std::vector<State> prev_;
    Rect pending_;  // zonas pintadas no sítio (patchDrawing) desde a última composição
    uint8_t bg_[3] = {255, 255, 255};
};

}  // namespace studio::dcomp
