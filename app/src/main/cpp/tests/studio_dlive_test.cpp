// Traço em curso (live) == traço acabado: a textura não muda ao levantar a caneta.
// Para todos os pincéis do catálogo compara, longe da ponta, o prefixo do traço (live, sem ponta final) com o traço completo.
#include <cmath>
#include <cstdio>
#include <algorithm>
#include "studio_dpaint.hpp"
#include "studio_catalog.hpp"
using namespace studio;
int main() {
    const int W = 1000, H = 700;
    int bad = 0, total = 0;
    for (const auto& pr : catalog::kPresets) {
        pdoc::Stroke s; s.color = 0xFF204080u; s.width = std::max(4.f, pr.size); s.taper = pr.taper; s.brush = pr.id;
        const int N = 260;
        for (int i = 0; i < N; ++i) s.pts.push_back({80.f + i * 3.2f, 350.f + std::sin(i * 0.045f) * 160.f, 0.35f + 0.5f * std::fabs(std::sin(i * 0.08f)), i * 8.f});
        // final
        dpaint::Item fin; brushspec::StrokeInfo info;
        auto make = [&](const pdoc::Stroke& st, bool live, dpaint::Item* out) {
            std::vector<stroke::Pt> pts(st.pts.size());
            for (size_t k = 0; k < pts.size(); ++k) { pts[k].x = st.pts[k].x; pts[k].y = st.pts[k].y; pts[k].p = st.pts[k].p; pts[k].t = st.pts[k].t; }
            brushspec::StrokeInfo in; in.colorArgb = st.color; in.width = st.width; in.taper = st.taper; in.hardness = 0.8f; in.erase = false; in.mode = 0; in.brush = st.brush.c_str();
            stroke::Spec S; if (!brushspec::make(in, pts, true, live, &S)) return false;
            out->el = render::Element{}; out->el.kind = render::Element::INK; out->el.spec = S; out->el.pts = pts; return true;
        };
        if (!make(s, false, &fin)) continue;
        canvas::Layer A(W, H); dpaint::paintItem(A, fin);
        float worst = 0; 
        for (int prefix : {90, 180}) {
            pdoc::Stroke p = s; p.pts.resize(prefix);
            dpaint::Item live; if (!make(p, true, &live)) continue;
            canvas::Layer B(W, H); dpaint::paintItem(B, live);
            // compara só longe da ponta: pontos com índice < prefix-25 (≈ 80 px antes do fim)
            const float xcut = p.pts[prefix - 1].x - 4.f * s.width - 60.f;
            for (int y = 0; y < H; ++y) for (int x = 0; x < (int)std::max(0.f, xcut); ++x) {
                uint8_t a[4], b[4]; A.pixel(x, y, a); B.pixel(x, y, b);
                for (int c = 0; c < 4; ++c) worst = std::max(worst, (float)std::abs(a[c] - b[c]));
            }
        }
        ++total; if (worst > 16) { ++bad; stroke::Spec SS; std::vector<stroke::Pt> pp(s.pts.size()); brushspec::StrokeInfo in2; in2.colorArgb = s.color; in2.width = s.width; in2.taper = s.taper; in2.hardness = 0.8f; in2.brush = s.brush.c_str(); brushspec::make(in2, pp, true, false, &SS); std::printf("%-22s dif máx = %.0f  kind=%d grain=%.2f\n", pr.id, worst, (int)SS.kind, SS.grain); }
    }
    std::printf("%d pincéis testados, %d com diferença > 16/255 longe da ponta\n", total, bad);
    if (total < 100) { std::printf("FALHA: poucos pincéis testados\n"); return 1; }
    if (bad) { std::printf("FALHA: o traço em curso difere do final\n"); return 1; }
    std::printf("tudo certo\n");
    return 0;
}
