#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include "studio_brushspec.hpp"
using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHOU %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)
static bool near(float a, float b) { return std::fabs(a - b) < 1e-5f; }

static std::vector<stroke::Pt> line() {
    std::vector<stroke::Pt> p;
    for (int i = 0; i < 20; ++i) p.push_back({10.f + i * 8.f, 40.f + (i % 4) * 3.f, 1.f, i * 12.f});
    return p;
}

int main() {
    // catálogo: 196 pincéis, ids únicos e encontrados
    CHECK(catalog::kPresetCount == 196);
    std::set<std::string> ids;
    for (const auto& p : catalog::kPresets) { CHECK(ids.insert(p.id).second); CHECK(catalog::find(p.id) == &p); }
    CHECK(catalog::find("") == nullptr && catalog::find("nao_existe") == nullptr && catalog::find(nullptr) == nullptr);

    const auto pts = line();
    stroke::Spec S;
    brushspec::StrokeInfo st;
    // tinta contínua / borda suave
    CHECK(brushspec::make(st, pts, true, false, &S) && S.kind == stroke::SOLID && near(S.taper, 1.f) && near(S.endTaper, 1.f));
    CHECK(brushspec::make(st, pts, true, true, &S) && near(S.endTaper, 0.f));   // em curso: a ponta do fim nasce ao levantar
    CHECK(brushspec::make(st, pts, false, false, &S) && near(S.taper, 0.f));
    st.hardness = 0.5f;
    CHECK(brushspec::make(st, pts, true, false, &S) && S.kind == stroke::SOFT_STACK);
    // cor, opacidade, borracha e modo
    st = {}; st.colorArgb = 0x80FF8000u; st.mode = 2;
    CHECK(brushspec::make(st, pts, true, false, &S) && S.rgb[0] == 255 && S.rgb[1] == 128 && S.rgb[2] == 0 && near(S.alpha, 128 / 255.f) && S.mode == stroke::UNDER);
    st.erase = true; st.mode = 1;
    CHECK(brushspec::make(st, pts, true, false, &S) && S.erase && S.mode == stroke::NORMAL);
    // lápis, cerdas
    st = {}; st.brush = "pencil_8b";
    CHECK(brushspec::make(st, pts, true, false, &S) && S.kind == stroke::DABS_PEN && near(S.hardness, 0.45f) && near(S.flow, 0.46f) && near(S.penSpacing, 0.07f) && near(S.penFade, 4.5f));
    st.brush = "oil";
    CHECK(brushspec::make(st, pts, true, false, &S) && S.kind == stroke::DABS_BRISTLE && near(S.bristle, 0.65f) && S.variant >= 0 && S.variant < 6);
    // todos os pincéis do catálogo têm receita válida; os 14 carimbos procedurais (p_*) viram STAMPS
    int made = 0, stamps = 0;
    for (const auto& p : catalog::kPresets) {
        st = {}; st.brush = p.id;
        CHECK(brushspec::make(st, pts, true, false, &S));
        ++made;
        CHECK(S.kind >= 0 && S.kind <= 6);
        if (p.proc >= 0) { ++stamps; CHECK(S.kind == stroke::STAMPS && S.stampKind == p.proc); }
        else CHECK(S.kind != stroke::STAMPS);
    }
    CHECK(made == 196 && stamps == 14);
    st = {}; st.brush = "p_smoke";
    CHECK(brushspec::make(st, pts, true, false, &S) && near(S.stampSpacing, 0.3f) && near(S.stampSizeJitter, 0.3f) && near(S.stampScatter, 0.2f) && near(S.stampRot, 6.2832f) && !S.stampFollow);
    st.brush = "p_paw";
    CHECK(brushspec::make(st, pts, true, false, &S) && S.stampFollow && near(S.stampSpacing, 1.6f));
    st = {}; st.brush = brushspec::kPen;  // a caneta natural é um traço contínuo com o seu próprio aspeto
    CHECK(brushspec::make(st, pts, true, false, &S) && S.pen && S.kind == stroke::SOLID && near(S.taper, 0.5f) && near(S.endTaper, 0.6f));
    CHECK(brushspec::make(st, pts, true, true, &S) && S.endTaper == 0.f);
    st.brush = "";  // os desenhos antigos ficam como estavam
    CHECK(brushspec::make(st, pts, true, false, &S) && !S.pen && near(S.taper, 1.f) && near(S.endTaper, 1.f));
    if (fails) { std::printf("%d falhas\n", fails); return 1; }
    std::printf("studio_brushspec_test OK\n");
    return 0;
}
