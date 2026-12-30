// As camadas de uma fotografia. Uma fotografia é um filme de um só instante em que cada faixa tem um pedaço: a faixa é a camada, e a ordem das
// faixas é a ordem em que se veem, de baixo para cima. Assim tudo o que se faz a um pedaço de vídeo (cor, efeitos, máscaras, texto) serve aqui.
#pragma once
#include <cstdint>
#include <utility>
#include <vector>

#include "studio_film.hpp"

namespace studio::film::layers {

/** As faixas com camadas, de baixo para cima. */
inline std::vector<size_t> list(const Film& f) {
    std::vector<size_t> v;
    for (size_t l = 0; l < f.lanes.size(); ++l) if (!f.lanes[l].sound && !f.lanes[l].pieces.empty()) v.push_back(l);
    return v;
}
/** Uma camada nova por cima da camada [above]; sem ela, por cima de todas. */
inline bool put(Film& f, Piece p, int64_t above = 0) {
    p.start = 0;
    if (f.lanes.empty()) f.lanes.resize(1);
    size_t at = 0;
    for (const size_t l : list(f)) at = l + 1;
    if (Where w; above && find(f, above, &w)) at = w.lane + 1;
    if (at == 0 && f.lanes[0].pieces.empty()) { f.lanes[0].pieces.push_back(std::move(p)); return true; }
    Lane one;
    one.pieces.push_back(std::move(p));
    f.lanes.insert(f.lanes.begin() + static_cast<std::ptrdiff_t>(at), std::move(one));
    return true;
}
/** Leva a camada [id] para o lugar [to] (0 = a de baixo de todas). */
inline bool move(Film& f, int64_t id, int to) {
    const std::vector<size_t> all = list(f);
    int from = -1;
    for (size_t i = 0; i < all.size(); ++i) if (f.lanes[all[i]].pieces.front().id == id) from = static_cast<int>(i);
    to = std::max(0, std::min(static_cast<int>(all.size()) - 1, to));
    if (from < 0 || from == to) return false;
    for (const int way = to > from ? 1 : -1; from != to; from += way) std::swap(f.lanes[all[static_cast<size_t>(from)]], f.lanes[all[static_cast<size_t>(from + way)]]);
    return true;
}
/** Tira a camada; se era a de baixo, a seguinte passa para o lugar dela. */
inline bool remove(Film& f, int64_t id) {
    Where w;
    if (!find(f, id, &w)) return false;
    f.lanes[w.lane].pieces.erase(f.lanes[w.lane].pieces.begin() + static_cast<std::ptrdiff_t>(w.at));
    f.lanes[w.lane].hidden = false;
    if (w.lane == 0 && f.lanes[0].pieces.empty()) if (const auto all = list(f); !all.empty()) std::swap(f.lanes[0], f.lanes[all.front()]);
    return true;
}
inline bool hide(Film& f, int64_t id) {
    Where w;
    if (!find(f, id, &w)) return false;
    f.lanes[w.lane].hidden = !f.lanes[w.lane].hidden;
    return true;
}
inline bool hidden(const Film& f, int64_t id) { Where w; return find(f, id, &w) && f.lanes[w.lane].hidden; }
/** Uma cópia, logo por cima, um pouco ao lado para se ver que são duas. */
inline bool twice(Film& f, int64_t id, int64_t fresh, float step) {
    Where w;
    if (!find(f, id, &w)) return false;
    Piece p = f.lanes[w.lane].pieces[w.at];
    p.id = fresh; p.group = 0;
    if (p.kind != Coat) { p.base.dx += step; p.base.dy += step; }
    return put(f, std::move(p), id);
}

}  // namespace studio::film::layers
