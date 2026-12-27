// A biblioteca de pincéis: ids e nomes únicos, todos desenham, a geometria é válida e o traço cresce sem mudar o que já está.
#include <chrono>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include "studio_brushspec.hpp"
using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHOU %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static std::vector<stroke::Pt> wave(int n) {
    std::vector<stroke::Pt> p;
    for (int i = 0; i < n; ++i) p.push_back({60.f + static_cast<float>(i) * 6.f, 150.f + 40.f * std::sin(static_cast<float>(i) * 0.1f), 1.f, static_cast<float>(i) * 8.f});
    return p;
}

int main() {
    std::set<std::string> ids, names;
    int per[library::kCategories] = {};
    for (const library::Brush& b : library::kBrushes) {
        CHECK(ids.insert(b.preset.id).second);
        if (!names.insert(b.name).second) { std::printf("nome repetido: %s\n", b.name); ++fails; }
        CHECK(catalog::find(b.preset.id) == nullptr);  // nunca muda um desenho antigo
        CHECK(library::find(b.preset.id) == &b && library::preset(b.preset.id) == &b.preset);
        CHECK(b.preset.size > 0.f && b.preset.size <= 300.f && b.preset.opacity > 0.f && b.preset.opacity <= 1.f);
        ++per[b.category];
    }
    for (int c = 0; c < library::kCategories; ++c) CHECK(per[c] >= 5 && library::kCategoryNames[c]);
    CHECK(library::find("") == nullptr && library::find(nullptr) == nullptr && library::preset("pencil_8b") != nullptr);

    const auto pts = wave(80);
    int drawn = 0;
    for (const library::Brush& b : library::kBrushes) {
        brushspec::StrokeInfo st;
        st.brush = b.preset.id; st.width = std::min(b.preset.size, 90.f); st.taper = b.preset.taper; st.hardness = b.preset.hardness;
        stroke::Spec S;
        CHECK(brushspec::make(st, pts, true, false, &S));
        const stroke::Cov c = stroke::coverage(S, pts, 640, 300);
        double sum = 0;
        for (const float v : c.a) { if (!(v >= 0.f && v <= 1.001f)) { std::printf("cobertura inválida: %s\n", b.name); ++fails; break; } sum += v; }
        if (sum < 60) { std::printf("quase não pinta: %s (%.0f)\n", b.name, sum); ++fails; }
        if (S.kind == stroke::SHAPES) {
            const std::vector<float> g = stroke::shapePolys(S, pts);
            bool ok = !g.empty();
            for (size_t i = 0; i < g.size() && ok;) {
                const size_t n = static_cast<size_t>(g[i]);
                ok = n >= 3 && i + 2 * n < g.size() + 0;
                for (size_t k = 1; ok && k <= 2 * n; ++k) ok = std::isfinite(g[i + k]) && std::fabs(g[i + k]) < 5000.f;
                i += 1 + 2 * n;
            }
            if (!ok) { std::printf("geometria inválida: %s\n", b.name); ++fails; }
        }
        // um só toque também não pode falhar
        const std::vector<stroke::Pt> dot(1, pts[0]);
        (void)stroke::coverage(S, dot, 640, 300);
        ++drawn;
    }
    CHECK(drawn == library::kCount);

    // raio: o que já saiu não se mexe enquanto o traço cresce, e avança sempre para a frente
    std::vector<brush::P2> line;
    for (int i = 0; i < 200; ++i) line.push_back({static_cast<float>(i) * 5.f, 100.f});
    const auto whole = tip::strands(line, 40.f, tip::BOLT, 77);
    line.resize(150);
    const auto part = tip::strands(line, 40.f, tip::BOLT, 77);
    CHECK(!whole.empty() && !part.empty());
    const auto &A = whole.back().p, &B = part.back().p;
    for (size_t i = 0; i + 4 < B.size(); ++i) CHECK(std::fabs(A[i].x - B[i].x) < 0.6f && std::fabs(A[i].y - B[i].y) < 0.6f);
    CHECK(whole.size() > 2);  // tem ramos
    for (size_t k = 0; k + 1 < whole.size(); ++k) CHECK(whole[k].p.back().x > whole[k].p.front().x - 40.f);

    // luz: monótona, de 0 a 1
    float last = 0.f;
    for (int i = 0; i <= 100; ++i) { const float v = dabs::detail::lamp(static_cast<float>(i) / 100.f, 0.5f); CHECK(v >= last - 1e-6f && v <= 1.0001f); last = v; }
    CHECK(last > 0.99f);
    if (fails) { std::printf("%d falhas\n", fails); return 1; }
    std::printf("studio_library_test OK (%d pincéis)\n", library::kCount);
    return 0;
}
