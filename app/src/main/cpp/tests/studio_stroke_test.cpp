#include <cmath>
#include <cstdio>
#include "../studio_stroke.hpp"
using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

static std::vector<stroke::Pt> line(float x0, float y0, float x1, float y1, int n = 24) {
    std::vector<stroke::Pt> v;
    for (int i = 0; i <= n; ++i) {
        float t = (float)i / n;
        v.push_back({x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, 1.f, 10.f * i});
    }
    return v;
}
static int alphaAt(const canvas::Layer& L, int x, int y) { uint8_t p[4]; L.pixel(x, y, p); return p[3]; }
static double totalAlpha(const canvas::Layer& L) {
    double s = 0;
    for (int y = 0; y < L.height(); ++y) for (int x = 0; x < L.width(); ++x) s += alphaAt(L, x, y) / 255.0;
    return s;
}

int main() {
    // --- texturas: deterministas, em 0..1, com o mesmo valor ao gerar duas vezes; o ruído varia de verdade.
    for (int k = 0; k < grain::kKinds; ++k) {
        std::vector<float> a = grain::generate(k), b = grain::generate(k);
        CHECK(a.size() == 65536 && a == b);
        float lo = 9, hi = -9, mean = 0;
        for (float v : a) { lo = std::min(lo, v); hi = std::max(hi, v); mean += v / a.size(); }
        CHECK(lo >= 0.f && hi <= 1.f && hi - lo > 0.5f);
        CHECK(mean > 0.05f && mean < 0.95f);
    }
    // java.util.Random: sequência conhecida da semente 42 (nextInt: -1170105035, 234785527, -1360544799 -> nextFloat 0.7275637, 0.0546652, 0.6832234).
    {
        grain::JRand r(42);
        CHECK(std::fabs(r.nextFloat() - 0.7275637f) < 1e-6f);
        CHECK(std::fabs(r.nextFloat() - 0.0546652f) < 1e-6f);
        CHECK(std::fabs(r.nextFloat() - 0.6832234f) < 1e-6f);
    }

    stroke::Spec S;
    S.rgb[0] = 200; S.rgb[1] = 30; S.rgb[2] = 30;

    // --- SOLID: área ~ largura * comprimento (+ pontas redondas), cor certa, opacidade de grupo sem escurecer nas sobreposições.
    {
        canvas::Layer L(220, 120);
        S.kind = stroke::SOLID; S.width = 10.f; S.taper = 0.f; S.alpha = 1.f;
        canvas::Rect r = stroke::render(L, S, line(20, 50, 180, 50));
        CHECK(!r.empty());
        double a = totalAlpha(L);
        CHECK(a > 160 * 10 * 0.95 && a < (160 * 10 + 80) * 1.05);
        uint8_t p[4]; L.pixel(100, 50, p);
        CHECK(p[3] == 255 && p[0] == 200 && p[1] == 30);
        CHECK(alphaAt(L, 100, 30) == 0);
    }
    {
        // Um traço que se cruza a si próprio com opacidade 50%: onde cruza fica igual (grupo), não mais escuro.
        canvas::Layer L(120, 120);
        S.kind = stroke::SOLID; S.width = 12.f; S.alpha = 0.5f;
        std::vector<stroke::Pt> pts = line(10, 60, 110, 60, 12);
        std::vector<stroke::Pt> back = line(60, 10, 60, 110, 12);
        for (auto& q : back) { q.t += 200.f; pts.push_back(q); }  // continua com uma risca vertical: cruz
        stroke::render(L, S, pts);
        int onlyH = alphaAt(L, 20, 60), cross = alphaAt(L, 60, 60);
        CHECK(std::abs(onlyH - 128) <= 2 && std::abs(cross - 128) <= 2);
    }
    // --- SOFT_STACK: o miolo é cheio e a borda é suave (alfa intermédio), mais larga do que o miolo.
    {
        canvas::Layer L(220, 120);
        S.kind = stroke::SOFT_STACK; S.width = 20.f; S.hardness = 0.2f; S.alpha = 1.f;
        stroke::render(L, S, line(30, 60, 190, 60));
        CHECK(alphaAt(L, 110, 60) == 255);
        int edge = alphaAt(L, 110, 60 - 9);  // dentro da borda suave
        CHECK(edge > 10 && edge < 245);
        CHECK(alphaAt(L, 110, 60 - 12) == 0);
    }
    // --- DABS_SOFT e cerdas: pintam ao longo do traço, com a opacidade de grupo como teto.
    {
        canvas::Layer L(220, 120);
        S.kind = stroke::DABS_SOFT; S.width = 16.f; S.hardness = 0.5f; S.flow = 1.f; S.alpha = 0.6f; S.spacing = 0.08f;
        stroke::render(L, S, line(30, 60, 190, 60));
        int mid = alphaAt(L, 110, 60);
        CHECK(std::abs(mid - 153) <= 3);  // 0,6 * 255
        CHECK(alphaAt(L, 110, 60 - 14) == 0);
        canvas::Layer B(220, 120);
        S.kind = stroke::DABS_BRISTLE; S.width = 24.f; S.bristle = 0.7f; S.variant = 2; S.alpha = 1.f;
        stroke::render(B, S, line(30, 60, 190, 60));
        CHECK(totalAlpha(B) > 100);
        CHECK(alphaAt(B, 110, 60 - 30) == 0);
    }
    // --- Lápis: a ponta é mais fraca do que o meio.
    {
        canvas::Layer L(220, 120);
        S.kind = stroke::DABS_PEN; S.width = 8.f; S.hardness = 0.6f; S.flow = 0.5f; S.penSpacing = 0.1f; S.penFade = 3.f; S.penJitter = 0.05f; S.seed = 5; S.alpha = 1.f;
        stroke::render(L, S, line(20, 60, 200, 60));
        CHECK(alphaAt(L, 110, 60) > alphaAt(L, 21, 60));
        CHECK(alphaAt(L, 110, 60) > 60);
    }
    // --- Linhas paralelas: três faixas separadas por vazios.
    {
        canvas::Layer L(220, 120);
        S.kind = stroke::LINES; S.width = 30.f; S.lines = 3; S.lineJitter = 0.f; S.seed = 1; S.alpha = 1.f;
        stroke::render(L, S, line(20, 60, 200, 60));
        int bands = 0, prev = 0;
        for (int y = 30; y <= 90; ++y) { int a = alphaAt(L, 110, y); if (a > 128 && prev <= 128) ++bands; prev = a; }
        CHECK(bands == 3);
    }
    // --- Borracha: tira o que existe ao longo do traço e nada mais.
    {
        canvas::Layer L(220, 120);
        S.kind = stroke::SOLID; S.width = 30.f; S.alpha = 1.f; S.erase = false;
        stroke::render(L, S, line(20, 60, 200, 60));
        S.erase = true; S.width = 10.f;
        stroke::render(L, S, line(20, 60, 200, 60));
        CHECK(alphaAt(L, 110, 60) == 0);
        CHECK(alphaAt(L, 110, 60 - 11) == 255);   // fora da borracha (raio 5,5) continua cheio
        S.erase = false;
    }
    // --- Modos: "só onde há tinta" não pinta o vazio; "por trás" pinta só no vazio.
    {
        canvas::Layer L(220, 120);
        S.kind = stroke::SOLID; S.width = 20.f; S.alpha = 1.f; S.mode = stroke::ATOP;
        stroke::render(L, S, line(20, 60, 200, 60));
        CHECK(totalAlpha(L) == 0);
        S.mode = stroke::NORMAL; S.rgb[0] = 10; S.rgb[1] = 10; S.rgb[2] = 200;
        stroke::render(L, S, line(20, 60, 110, 60));   // azul só na metade esquerda
        S.mode = stroke::UNDER; S.rgb[0] = 200; S.rgb[1] = 30; S.rgb[2] = 30;
        stroke::render(L, S, line(20, 60, 200, 60));    // vermelho por trás
        uint8_t l[4], r[4]; L.pixel(60, 60, l); L.pixel(160, 60, r);
        CHECK(l[3] == 255 && l[2] == 200 && l[0] == 10);   // à esquerda o azul manda
        CHECK(r[3] == 255 && r[0] == 200 && r[2] == 30);   // à direita só o vermelho
        S.mode = stroke::ATOP; S.rgb[0] = 0; S.rgb[1] = 200; S.rgb[2] = 0;
        stroke::render(L, S, line(20, 80, 200, 80));    // fora do traço: continua vazio
        CHECK(alphaAt(L, 100, 80) == 0 || alphaAt(L, 100, 80) == 255);
        S.mode = stroke::NORMAL;
    }
    // --- Grão: a textura corta a cobertura (menos tinta) mas continua a haver traço.
    {
        canvas::Layer A(220, 120), G(220, 120);
        S.kind = stroke::SOLID; S.width = 20.f; S.alpha = 1.f; S.erase = false;
        stroke::render(A, S, line(20, 60, 200, 60));
        S.grain = 0.8f; S.grainKind = 4;
        stroke::render(G, S, line(20, 60, 200, 60));
        S.grain = 0.f;
        CHECK(totalAlpha(G) < totalAlpha(A) * 0.97 && totalAlpha(G) > totalAlpha(A) * 0.3);
    }
    // --- Um só ponto: um disco; traço vazio: nada.
    {
        canvas::Layer L(80, 80);
        S.kind = stroke::SOLID; S.width = 20.f; S.alpha = 1.f;
        stroke::render(L, S, {{40.f, 40.f, 1.f, 0.f}});
        CHECK(alphaAt(L, 40, 40) == 255 && alphaAt(L, 40, 60) == 0);
        CHECK(stroke::render(L, S, {}).empty());
    }
    // --- Carimbos procedurais: pintam com a cor escolhida, são deterministas e respeitam a borracha e o fim da folha.
    {
        stroke::Spec T;
        T.kind = stroke::STAMPS; T.stampKind = 3; T.width = 30.f; T.rgb[0] = 200; T.rgb[1] = 20; T.rgb[2] = 30; T.stampRot = 0.5f; T.seed = 7;
        canvas::Layer A(300, 120), B(300, 120);
        const canvas::Rect r = stroke::render(A, T, line(20, 60, 280, 60));
        stroke::render(B, T, line(20, 60, 280, 60));
        CHECK(!r.empty() && totalAlpha(A) > 500.0);
        uint8_t pa[4], pb[4];
        bool same = true, colored = false;
        for (int y = 0; y < 120; ++y)
            for (int x = 0; x < 300; ++x) {
                A.pixel(x, y, pa); B.pixel(x, y, pb);
                if (pa[0] != pb[0] || pa[3] != pb[3]) same = false;
                if (pa[3] == 255 && pa[0] == 200 && pa[1] == 20 && pa[2] == 30) colored = true;
            }
        CHECK(same);
        CHECK(colored);
        T.erase = true;
        const double before = totalAlpha(A);
        stroke::render(A, T, line(20, 60, 280, 60));
        CHECK(totalAlpha(A) < before * 0.5);
        canvas::Layer C(60, 40);   // o traço sai da folha: só pinta o que cabe, sem falhar
        T.erase = false;
        stroke::render(C, T, line(-100, 20, 400, 20));
        CHECK(totalAlpha(C) > 0.0);
        CHECK(stroke::render(C, T, {}).empty());
    }
    {  // caneta natural: acabar devagar dá uma ponta redonda, sair rápido dá uma ponta afiada; a caneta antiga não muda
        auto widthNearEnd = [](float msPerStep, bool pen) {  // largura da tinta 2 px antes do fim de um traço de 200 px
            std::vector<stroke::Pt> pts;
            for (int i = 0; i <= 50; ++i) pts.push_back({20.f + 4.f * i, 30.f, 1.f, msPerStep * i});
            stroke::Spec S;
            S.width = 10.f; S.pen = pen; S.taper = pen ? 0.5f : 1.f; S.endTaper = pen ? 0.6f : 1.f;
            const stroke::Cov c = stroke::coverage(S, pts, 260, 60);
            float w = 0.f;
            for (int y = 0; y < 60; ++y) w += c.at(218, y);
            return w;
        };
        CHECK(widthNearEnd(40.f, true) > 6.f);                       // 0,1 px/ms: redonda
        CHECK(widthNearEnd(2.f, true) < 4.f);                        // 2 px/ms: afiada
        CHECK(widthNearEnd(40.f, false) < widthNearEnd(40.f, true));  // sem a caneta, o fim continua em bico
    }
    std::printf(fails ? "FALHOU (%d)\n" : "OK\n", fails);
    return fails ? 1 : 0;
}
