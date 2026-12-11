// Testes da câmera. Compilar e correr:
//   g++ -std=c++17 -O2 -I.. studio_camera_test.cpp -o t && ./t
#include <cmath>
#include <cstdio>

#include "studio_camera.hpp"

using namespace studio::camera;

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHOU %s:%d  %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)
static bool near(float a, float b, float t = 1e-3f) { return std::fabs(a - b) <= t; }

static Key key(float pos, float cx, float cy, float zoom, float rot, int interp = LINEAR) {
    Key k; k.pos = pos; k.cx = cx; k.cy = cy; k.zoom = zoom; k.rot = rot; k.interp = interp; return k;
}

int main() {
    {  // sem keyframes: a folha inteira; fora do intervalo: o mais próximo
        State s = evalKeys({}, 3, 800, 600);
        CHECK(near(s.cx, 400) && near(s.cy, 300) && near(s.zoom, 1) && near(s.rot, 0));
        std::vector<Key> k{key(1, 100, 100, 1, 0), key(4, 400, 100, 4, 1.5f)};
        CHECK(near(evalKeys(k, -5, 800, 600).cx, 100));
        CHECK(near(evalKeys(k, 9, 800, 600).cx, 400));
    }
    {  // linear: meio do caminho; zoom proporcional; rotação pelo caminho mais curto
        std::vector<Key> k{key(1, 100, 100, 1, 0), key(4, 400, 100, 4, 1.5f)};
        State s = evalKeys(k, 2.5f, 800, 600);
        CHECK(near(s.cx, 250) && near(s.zoom, 2.f, 0.01f) && near(s.rot, 0.75f));
        // 0 -> 350°: o caminho curto é -10°
        std::vector<Key> r{key(0, 0, 0, 1, 0), key(10, 0, 0, 1, 350.f * kPi / 180.f)};
        State m = evalKeys(r, 5, 800, 600);
        CHECK(near(m.rot, -5.f * kPi / 180.f, 1e-3f));
        // giros: +1 volta no troço
        std::vector<Key> t{key(0, 0, 0, 1, 0), key(10, 0, 0, 1, 0)};
        t[0].turns = 1;
        CHECK(near(evalKeys(t, 5, 800, 600).rot, kPi, 1e-3f));
        CHECK(near(evalKeys(t, 10, 800, 600).rot, 0, 1e-3f));
    }
    {  // easing: ease in começa devagar, ease out começa depressa, in-out é simétrico; todos acabam em 0 e 1
        for (int i : {EASE_IN, EASE_OUT, EASE_IN_OUT}) {
            Key k; k.interp = i;
            CHECK(near(ease(k, 0), 0) && near(ease(k, 1), 1));
        }
        Key a; a.interp = EASE_IN;
        Key b; b.interp = EASE_OUT;
        Key c; c.interp = EASE_IN_OUT;
        CHECK(ease(a, 0.25f) < 0.25f);
        CHECK(ease(b, 0.25f) > 0.25f);
        CHECK(near(ease(c, 0.5f), 0.5f, 1e-3f));
        CHECK(near(ease(c, 0.25f) + ease(c, 0.75f), 1.f, 1e-3f));
        // monótona nas três curvas
        for (int i : {EASE_IN, EASE_OUT, EASE_IN_OUT}) {
            Key k; k.interp = i;
            float prev = -1;
            for (int s = 0; s <= 100; ++s) { float u = ease(k, s / 100.f); CHECK(u >= prev - 1e-5f); prev = u; }
        }
        // hold: fica no valor inicial até chegar ao seguinte
        std::vector<Key> h{key(0, 0, 0, 1, 0, HOLD), key(10, 100, 0, 1, 0)};
        CHECK(near(evalKeys(h, 9.9f, 800, 600).cx, 0));
        CHECK(near(evalKeys(h, 10, 800, 600).cx, 100));
        // bezier própria igual à linear dá linear
        Key l; l.interp = BEZIER; l.bx1 = 0.3f; l.by1 = 0.3f; l.bx2 = 0.7f; l.by2 = 0.7f;
        CHECK(near(ease(l, 0.37f), 0.37f, 1e-3f));
    }
    {  // trajetória suave passa pelos keyframes e curva entre eles
        std::vector<Key> k{key(0, 0, 0, 1, 0), key(10, 100, 100, 1, 0), key(20, 200, 0, 1, 0)};
        for (auto& x : k) x.smooth = true;
        State at10 = evalKeys(k, 10, 800, 600);
        CHECK(near(at10.cx, 100) && near(at10.cy, 100));
        State mid = evalKeys(k, 5, 800, 600);
        CHECK(mid.cy < 50.f - 1.f || mid.cy > 50.f + 1.f || std::fabs(mid.cx - 50.f) > 1.f);  // não é a reta
        std::vector<float> path = pathPoints(k, 8);
        CHECK(path.size() == 2 * (1 + 2 * 8));
        CHECK(near(path[0], 0) && near(path[path.size() - 2], 200));
        // sem suavização: reta
        for (auto& x : k) x.smooth = false;
        CHECK(near(evalKeys(k, 5, 800, 600).cx, 50) && near(evalKeys(k, 5, 800, 600).cy, 50));
    }
    {  // tremor: determinístico, nulo fora do intervalo, limitado pela amplitude, com entrada progressiva
        Shake s; s.start = 10; s.end = 50; s.posAmp = 20; s.rotAmp = 0.05f; s.freq = 8; s.seed = 3; s.fadeIn = 4; s.fadeOut = 4;
        State base{400, 300, 1, 0};
        State out1 = applyShakes(base, {s}, 30, 12);
        State out2 = applyShakes(base, {s}, 30, 12);
        CHECK(out1.cx == out2.cx && out1.cy == out2.cy && out1.rot == out2.rot);
        State before = applyShakes(base, {s}, 9, 12);
        CHECK(before.cx == 400 && before.rot == 0);
        State edge = applyShakes(base, {s}, 10, 12);
        CHECK(near(edge.cx, 400) && near(edge.rot, 0));       // envelope zero na entrada
        float maxd = 0;
        bool varies = false;
        for (int f = 14; f <= 46; ++f) {
            State o = applyShakes(base, {s}, static_cast<float>(f), 12);
            maxd = std::max(maxd, std::max(std::fabs(o.cx - 400), std::fabs(o.cy - 300)));
            if (std::fabs(o.cx - 400) > 0.5f) varies = true;
            CHECK(std::fabs(o.rot) <= 0.05f + 1e-4f);
        }
        CHECK(maxd <= 20.f + 1e-3f && varies);
        // com zoom 2 o deslocamento na folha é metade
        State z = applyShakes({400, 300, 2, 0}, {s}, 30, 12);
        CHECK(near(std::fabs(z.cx - 400), std::fabs(out1.cx - 400) / 2.f, 1e-3f));
    }
    {  // afim: o centro vai para o meio; cantos voltam aos cantos da saída
        State s{120, 80, 2, 0.5f};
        studio::Affine a = outputAffine(s, 400, 300);
        studio::Pt c = a.map({120, 80});
        CHECK(near(c.x, 200, 0.01f) && near(c.y, 150, 0.01f));
        std::vector<float> r = corners(s, 400, 300);
        CHECK(r.size() == 8);
        const studio::Pt out[4] = {{0, 0}, {400, 0}, {400, 300}, {0, 300}};
        for (int i = 0; i < 4; ++i) {
            studio::Pt o = a.map({r[2 * i], r[2 * i + 1]});
            CHECK(near(o.x, out[i].x, 0.05f) && near(o.y, out[i].y, 0.05f));
        }
        studio::Pt w = outputAffine({200, 150, 1, 0}, 400, 300).map({37, 11});
        CHECK(near(w.x, 37, 0.01f) && near(w.y, 11, 0.01f));
    }
    {  // suavização preserva os extremos e reduz o ruído; simplificação mantém a forma
        std::vector<Key> k;
        for (int i = 0; i <= 40; ++i) {
            float noise = (i % 2 ? 6.f : -6.f);
            k.push_back(key(static_cast<float>(i), i * 10.f + noise, 100, 1, 0));
        }
        std::vector<Key> sm = smoothRange(k, 0, 40, 3);
        CHECK(sm.size() == k.size());
        CHECK(near(sm.front().cx, k.front().cx) && near(sm.back().cx, k.back().cx));
        float errBefore = 0, errAfter = 0;
        for (int i = 5; i < 35; ++i) { errBefore += std::fabs(k[i].cx - i * 10.f); errAfter += std::fabs(sm[i].cx - i * 10.f); }
        CHECK(errAfter < errBefore * 0.5f);
        std::vector<Key> straight;
        for (int i = 0; i <= 40; ++i) straight.push_back(key(static_cast<float>(i), i * 10.f, 50, 1, 0));
        std::vector<Key> simp = simplifyRange(straight, 0, 40, 0.5f, 400);
        CHECK(simp.size() == 2);
        std::vector<Key> bend;
        for (int i = 0; i <= 20; ++i) bend.push_back(key(static_cast<float>(i), i * 10.f, 0, 1, 0));
        for (int i = 21; i <= 40; ++i) bend.push_back(key(static_cast<float>(i), 200.f, (i - 20) * 10.f, 1, 0));
        std::vector<Key> simp2 = simplifyRange(bend, 0, 40, 0.5f, 400);
        CHECK(simp2.size() == 3 && near(simp2[1].pos, 20));
    }
    {  // ida e volta pela lista plana
        Key k = key(3, 1, 2, 3, 4, BEZIER);
        k.bx1 = 0.1f; k.by1 = 0.2f; k.bx2 = 0.3f; k.by2 = 0.4f; k.turns = -2; k.smooth = true;
        std::vector<float> flat = keysToFlat({k});
        CHECK(flat.size() == kKeyStride);
        std::vector<Key> back = keysFromFlat(flat.data(), 1);
        CHECK(back.size() == 1 && back[0].interp == BEZIER && back[0].turns == -2 && back[0].smooth && near(back[0].by2, 0.4f));
    }
    {  // canais independentes: o zoom tem chaves em frames diferentes dos da posição
        Key a = key(0, 0, 0, 1, 0), b = key(10, 100, 0, 1, 0), c = key(20, 200, 0, 1, 0);
        a.channels = CH_POS; b.channels = CH_ZOOM; c.channels = CH_POS | CH_ZOOM;
        b.zoom = 3.f;
        c.zoom = 1.f;
        const std::vector<Key> K = normalized({a, b, c});
        // posição: só a e c (0 → 200 em 20 frames); em 10 está a meio, não em 100
        CHECK(near(evalKeys(K, 10, 800, 600).cx, 100));
        CHECK(near(evalKeys(K, 5, 800, 600).cx, 50));
        // zoom: só b e c; antes de b fica em 3 (o canal ainda não tem chave anterior), em 15 está a meio (log)
        CHECK(near(evalKeys(K, 3, 800, 600).zoom, 3));
        CHECK(near(evalKeys(K, 15, 800, 600).zoom, std::sqrt(3.f), 1e-2f));
        // rotação sem nenhuma chave: valor base
        CHECK(near(evalKeys(K, 7, 800, 600).rot, 0));
        // o caminho só usa as chaves de posição
        CHECK(pathPoints({a, b, c}, 2).size() == 2 * (1 + 2));
        // ida e volta pela lista plana conserva canais e ciclo
        c.cycle = true;
        std::vector<Key> back = keysFromFlat(keysToFlat({a, c}).data(), 2);
        CHECK(back[0].channels == CH_POS && back[1].channels == (CH_POS | CH_ZOOM) && !back[0].cycle && back[1].cycle);
        // lista antiga sem canais (0) conta como todos
        float old[kKeyStride] = {0, 1, 2, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0};
        CHECK(keysFromFlat(old, 1)[0].channels == CH_ALL);
    }
    {  // ciclo: depois do último keyframe o movimento repete-se
        Key a = key(0, 0, 0, 1, 0), b = key(10, 100, 0, 1, 0);
        b.cycle = true;
        const std::vector<Key> K = normalized({a, b});
        CHECK(near(evalKeys(K, 10, 800, 600).cx, 100));
        CHECK(near(evalKeys(K, 14, 800, 600).cx, 40));
        CHECK(near(evalKeys(K, 25, 800, 600).cx, 50));
        b.cycle = false;
        CHECK(near(evalKeys(normalized({a, b}), 25, 800, 600).cx, 100));  // sem ciclo: fica no último
    }
    {  // entradas inválidas não rebentam
        std::vector<Key> k{key(0, 0, 0, 0.f, 0), key(5, 10, 10, std::nanf(""), 0)};
        State s = evalKeys(normalized(k), 2, 800, 600);
        CHECK(std::isfinite(s.zoom) && s.zoom >= kMinZoom && s.zoom <= kMaxZoom);
        CHECK(evalKeys(normalized({key(2, 1, 1, 1, 0), key(2, 9, 9, 1, 0)}), 2, 8, 6).cx == 9);  // mesma posição: fica o último
    }
    if (g_fail == 0) std::printf("TUDO OK\n");
    return g_fail == 0 ? 0 : 1;
}
