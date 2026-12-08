// Smart Element Selection: agrupamento geométrico de traços e isolamento conservador de elementos.
// Independente da varinha mágica raster e do sistema de rigging.
// Limite deliberado: proximidade não prova pertença; cruzamentos ambíguos são sinalizados.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numeric>
#include <unordered_map>
#include <utility>
#include <vector>

namespace studio::elements {

struct Point { float x = 0.f, y = 0.f; };
struct StrokeView {
    int64_t id = 0;
    std::vector<Point> points;
    float width = 1.f;
};
struct Config {
    float hitRadius = 24.f;       // distância máxima para tocar num traço
    float touchGap = 1.f;         // tolerância de ligação entre pontas/articulações
    float ambiguityDelta = 3.f;   // empate entre dois elementos diferentes
    float visibleJoinScale = 0.f;  // 0 = estrito; >0 liga pontas com sobreposição visual
};
struct Selection {
    bool found = false;
    bool ambiguous = false;
    float confidence = 0.f;       // 0..1; heurística geométrica, não confiança semântica
    int64_t seedStrokeId = 0;
    int64_t elementKey = 0;        // chave provisória: menor ID do grupo
    std::vector<int64_t> strokeIds;
};

inline float sq(float x) { return x * x; }
inline float distance(Point a, Point b) { return std::hypot(a.x - b.x, a.y - b.y); }

inline float pointSegmentDistance(Point p, Point a, Point b) {
    const float dx = b.x - a.x, dy = b.y - a.y;
    const float den = dx * dx + dy * dy;
    if (den <= 1e-12f) return distance(p, a);
    const float t = std::max(0.f, std::min(1.f, ((p.x-a.x)*dx + (p.y-a.y)*dy) / den));
    return std::hypot(p.x - (a.x + t*dx), p.y - (a.y + t*dy));
}

inline float pointPolylineDistance(Point p, const std::vector<Point>& line) {
    if (line.empty()) return std::numeric_limits<float>::infinity();
    if (line.size() == 1) return distance(p, line.front());
    float best = std::numeric_limits<float>::infinity();
    for (size_t i = 1; i < line.size(); ++i)
        best = std::min(best, pointSegmentDistance(p, line[i-1], line[i]));
    return best;
}

inline float endpointToPolyline(const StrokeView& a, const StrokeView& b) {
    if (a.points.empty() || b.points.empty()) return std::numeric_limits<float>::infinity();
    const float first = pointPolylineDistance(a.points.front(), b.points);
    const float last = pointPolylineDistance(a.points.back(), b.points);
    return std::min(first, last);
}

struct Bounds { float minX, minY, maxX, maxY; };
inline Bounds bounds(const StrokeView& s) {
    Bounds b{std::numeric_limits<float>::infinity(), std::numeric_limits<float>::infinity(),
             -std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity()};
    for (const auto& p : s.points) {
        b.minX = std::min(b.minX, p.x); b.maxX = std::max(b.maxX, p.x);
        b.minY = std::min(b.minY, p.y); b.maxY = std::max(b.maxY, p.y);
    }
    return b;
}

class DisjointSet {
public:
    explicit DisjointSet(size_t n) : parent_(n), rank_(n, 0) { std::iota(parent_.begin(), parent_.end(), size_t{0}); }
    size_t find(size_t x) { return parent_[x] == x ? x : parent_[x] = find(parent_[x]); }
    void unite(size_t a, size_t b) {
        a = find(a); b = find(b); if (a == b) return;
        if (rank_[a] < rank_[b]) std::swap(a, b);
        parent_[b] = a; if (rank_[a] == rank_[b]) ++rank_[a];
    }
private:
    std::vector<size_t> parent_;
    std::vector<unsigned char> rank_;
};

// Atribuições explícitas feitas pelo utilizador prevalecem sobre qualquer inferência geométrica.
// owner 0 significa "não associar automaticamente a nenhum elemento".
class OwnershipMap {
public:
    bool assign(int64_t strokeId, int64_t elementId) {
        if (strokeId <= 0 || elementId < 0) return false;
        owners_[strokeId] = elementId;
        return true;
    }
    void forget(int64_t strokeId) { owners_.erase(strokeId); }
    bool hasOverride(int64_t strokeId) const { return owners_.find(strokeId) != owners_.end(); }
    int64_t ownerOf(int64_t strokeId, int64_t inferredOwner) const {
        const auto it = owners_.find(strokeId);
        return it == owners_.end() ? inferredOwner : it->second;
    }
    std::vector<int64_t> members(int64_t elementId, const std::vector<int64_t>& candidates,
                                 int64_t inferredOwner) const {
        std::vector<int64_t> out;
        for (int64_t id : candidates) if (ownerOf(id, inferredOwner) == elementId) out.push_back(id);
        return out;
    }
private:
    std::unordered_map<int64_t, int64_t> owners_;
};

inline Selection selectAt(const std::vector<StrokeView>& strokes, Point tap, const Config& cfg = {},
                          const OwnershipMap* ownership = nullptr) {
    Selection out;
    if (strokes.empty() || !std::isfinite(tap.x) || !std::isfinite(tap.y) ||
        !std::isfinite(cfg.hitRadius) || cfg.hitRadius <= 0.f ||
        !std::isfinite(cfg.touchGap) || !std::isfinite(cfg.ambiguityDelta) ||
        !std::isfinite(cfg.visibleJoinScale) || cfg.visibleJoinScale < 0.f || cfg.visibleJoinScale > 1.f) return out;

    const size_t n = strokes.size();
    std::vector<Bounds> boxes(n);
    std::vector<float> tapDistance(n, std::numeric_limits<float>::infinity());
    std::unordered_map<int64_t, size_t> indexById;
    indexById.reserve(n * 2);
    for (size_t i = 0; i < n; ++i) {
        const auto& s = strokes[i];
        if (s.id <= 0 || s.points.empty() || !std::isfinite(s.width) || s.width < 0.f) return out;
        if (!indexById.emplace(s.id, i).second) return out; // IDs repetidos tornam a propriedade indeterminada.
        boxes[i] = bounds(s);
        for (const auto& p : s.points) if (!std::isfinite(p.x) || !std::isfinite(p.y)) return out;
        tapDistance[i] = pointPolylineDistance(tap, s.points);
    }

    // Sweep simples por caixas: evita comparar geometria de traços espacialmente distantes.
    // A margem máxima é só um limite de pesquisa; a ligação real usa a largura
    // do par de traços, para não fundir strokes finos de personagens vizinhos.
    float broadGap = std::max(cfg.touchGap, 0.5f);
    if (cfg.visibleJoinScale > 0.f) {
        float widest = 0.f;
        for (const auto& stroke : strokes) widest = std::max(widest, stroke.width);
        broadGap = std::max(broadGap, widest * cfg.visibleJoinScale);
    }
    std::vector<size_t> order(n);
    std::iota(order.begin(), order.end(), size_t{0});
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return boxes[a].minX < boxes[b].minX; });

    DisjointSet groups(n);
    for (size_t oi = 0; oi < n; ++oi) {
        const size_t i = order[oi];
        for (size_t oj = oi + 1; oj < n; ++oj) {
            const size_t j = order[oj];
            // Na seleção normal, touchGap permanece estrito. O rigging pode
            // incluir a sobreposição visual das pontas, mas nunca liga cruzamentos
            // no interior dos traços nem ignora a distância entre as extremidades.
            const float visibleGap = cfg.visibleJoinScale > 0.f
                ? 0.5f * (strokes[i].width + strokes[j].width) * cfg.visibleJoinScale
                : 0.f;
            const float linkGap = std::max({cfg.touchGap, 0.5f, visibleGap});
            if (boxes[j].minX > boxes[i].maxX + linkGap) break;
            if (boxes[j].minY > boxes[i].maxY + linkGap || boxes[j].maxY < boxes[i].minY - linkGap) continue;

            // Liga apenas quando a ponta de pelo menos um traço chega ao outro.
            // Cruzar no meio de duas linhas não cria automaticamente pertença.
            const float gap = std::min(endpointToPolyline(strokes[i], strokes[j]),
                                       endpointToPolyline(strokes[j], strokes[i]));
            if (gap <= linkGap) groups.unite(i, j);
        }
    }

    size_t seed = n;
    float best = std::numeric_limits<float>::infinity();
    for (size_t i = 0; i < n; ++i) if (tapDistance[i] < best) { best = tapDistance[i]; seed = i; }
    if (seed == n || best > cfg.hitRadius) return out;

    const size_t root = groups.find(seed);
    float secondComponentDistance = std::numeric_limits<float>::infinity();
    for (size_t i = 0; i < n; ++i) {
        if (groups.find(i) == root) continue;
        secondComponentDistance = std::min(secondComponentDistance, tapDistance[i]);
    }
    out.found = true;
    out.seedStrokeId = strokes[seed].id;
    out.ambiguous = secondComponentDistance <= best + std::max(cfg.ambiguityDelta, 0.f);
    const float proximity = std::max(0.f, 1.f - best / cfg.hitRadius);
    const float separation = std::isfinite(secondComponentDistance)
        ? std::max(0.f, std::min(1.f, (secondComponentDistance - best) / cfg.hitRadius)) : 1.f;
    out.confidence = std::max(0.f, std::min(1.f, 0.65f * proximity + 0.35f * separation));
    if (out.ambiguous) out.confidence = std::min(out.confidence, 0.49f);

    for (size_t i = 0; i < n; ++i)
        if (groups.find(i) == root) out.strokeIds.push_back(strokes[i].id);
    std::sort(out.strokeIds.begin(), out.strokeIds.end());
    out.elementKey = out.strokeIds.empty() ? 0 : out.strokeIds.front();

    // Correções manuais podem retirar traços ou transferi-los para um elemento já conhecido.
    if (ownership != nullptr && !out.strokeIds.empty()) {
        std::vector<int64_t> corrected;
        for (int64_t id : out.strokeIds)
            if (ownership->ownerOf(id, out.elementKey) == out.elementKey) corrected.push_back(id);
        out.strokeIds.swap(corrected);
        if (out.strokeIds.empty()) out.found = false;
    }
    return out;
}

} // namespace studio::elements
