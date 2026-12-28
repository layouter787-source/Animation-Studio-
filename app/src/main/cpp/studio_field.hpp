// O campo da animação: a folha pode ser maior do que o quadro que se vê no vídeo, como o papel de animação com os furos da régua.
// Desenha-se na folha toda; exporta-se, e faz-se a capa e as miniaturas, só com o quadro. As guias são marcas por cima da folha
// (studio_marks.hpp): ajudam a desenhar e nunca fazem parte do desenho.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

#include "studio_marks.hpp"
#include "studio_xform.hpp"

namespace studio::field {

enum Paper : int { Plain, Guided, Animation, kPapers };
constexpr const char* kNames[kPapers] = {"Simples", "Com guias", "Animação"};

struct Field {
    int paper = Plain;
    int w = 0, h = 0;                    // a folha
    int fx = 0, fy = 0, fw = 0, fh = 0;  // o quadro, dentro dela
    bool shown = false;                  // as guias à vista
};

/** A folha para um quadro de [w] x [h]. A de animação tem folga em toda a volta e, em cima, o lugar dos furos. */
inline Field make(int w, int h, int paper) {
    Field f;
    f.paper = std::max(0, std::min(kPapers - 1, paper));
    f.fw = f.w = w; f.fh = f.h = h;
    f.shown = f.paper != Plain;
    if (f.paper != Animation) return f;
    const float s = static_cast<float>(std::min(w, h));
    const int side = static_cast<int>(std::lround(s * 0.12f)), top = static_cast<int>(std::lround(s * 0.24f));
    f.fx = side; f.fy = top;
    f.w = w + 2 * side; f.h = h + top + side;
    return f;
}
/** O que se grava no projeto; numa folha simples, nada. */
inline std::map<std::string, std::string> toMeta(const Field& f) {
    if (f.paper == Plain && !f.shown) return {};
    return {{"paper", std::to_string(f.paper)}, {"fx", std::to_string(f.fx)}, {"fy", std::to_string(f.fy)}, {"fw", std::to_string(f.fw)}, {"fh", std::to_string(f.fh)}, {"guides", f.shown ? "1" : "0"}};
}
/** Lê-o num projeto com a folha de [w] x [h]. O que não fizer sentido é uma folha simples, em que o quadro é a folha toda. */
inline Field fromMeta(const std::map<std::string, std::string>& m, int w, int h) {
    const auto number = [&](const char* k) { const auto it = m.find(k); return it == m.end() ? 0 : std::atoi(it->second.c_str()); };
    Field f = make(w, h, Plain);
    f.shown = number("guides") == 1;
    const int fx = number("fx"), fy = number("fy"), fw = number("fw"), fh = number("fh"), paper = number("paper");
    if (paper <= Plain || paper >= kPapers || fx < 0 || fy < 0 || fw < 1 || fh < 1 || fw > w - fx || fh > h - fy) return f;
    f.paper = paper; f.fx = fx; f.fy = fy; f.fw = fw; f.fh = fh;
    return f;
}

/** [view] mostrava uma folha do tamanho do quadro; passa a mostrar o quadro onde ele está nesta. */
inline Xform onFrame(Xform view, const Field& f) {
    view.apply(-static_cast<float>(f.fx), -static_cast<float>(f.fy), &view.ox, &view.oy);
    return view;
}

/** As linhas das guias, na folha: cada uma é um segmento. */
struct Rule { float x0, y0, x1, y1; int kind; };  // 0 quadro, 1 fina, 2 tracejada
struct Hole { float x0, x1, y, r; };              // um furo comprido ou redondo
inline void rules(const Field& f, std::vector<Rule>* lines, std::vector<Hole>* holes) {
    const float x = static_cast<float>(f.fx), y = static_cast<float>(f.fy), w = static_cast<float>(f.fw), h = static_cast<float>(f.fh), s = std::min(w, h);
    const auto box = [&](float in, int kind) {  // [in]: para dentro do quadro (negativo: para fora)
        const float a = x + in, b = y + in, c = x + w - in, d = y + h - in;
        lines->push_back({a, b, c, b, kind}); lines->push_back({c, b, c, d, kind}); lines->push_back({c, d, a, d, kind}); lines->push_back({a, d, a, b, kind});
    };
    box(0.f, 0);
    box(s * 0.05f, 1);  // o que está aqui dentro vê-se em qualquer ecrã
    const float cx = x + w * 0.5f, cy = y + h * 0.5f, tick = s * 0.035f;
    lines->push_back({cx - tick, cy, cx + tick, cy, 1}); lines->push_back({cx, cy - tick, cx, cy + tick, 1});
    lines->push_back({cx, y, cx, y + 2 * tick, 1}); lines->push_back({cx, y + h - 2 * tick, cx, y + h, 1});
    lines->push_back({x, cy, x + 2 * tick, cy, 1}); lines->push_back({x + w - 2 * tick, cy, x + w, cy, 1});
    if (f.paper != Animation) return;
    box(-s * 0.05f, 2);  // a folga para os movimentos de câmara
    const float r = s * 0.017f, up = y * 0.42f, far = std::min(w * 0.36f, s * 0.64f), half = s * 0.035f;
    holes->push_back({cx - far - half, cx - far + half, up, r}); holes->push_back({cx, cx, up, r * 1.15f}); holes->push_back({cx + far - half, cx + far + half, up, r});
}

/** As guias no ecrã de [vw] x [vh]: linhas finas de espessura certa, seja qual for o zoom. */
inline void show(std::vector<marks::Mark>& out, const Field& f, const Xform& view, float dp, float vw, float vh) {
    constexpr uint32_t kFrame = 0xFF4A6FA5u, kFine = 0xFF8FB0D9u;  // azul de lápis: distingue-se da tinta
    std::vector<Rule> lines;
    std::vector<Hole> holes;
    rules(f, &lines, &holes);
    for (int pass = 1; pass >= 0; --pass)  // o quadro por cima das finas
        for (const Rule& l : lines) {
            if ((l.kind == 0) != (pass == 0)) continue;
            float x0, y0, x1, y1, a, b;
            view.apply(l.x0, l.y0, &x0, &y0); view.apply(l.x1, l.y1, &x1, &y1);
            const float dx = x1 - x0, dy = y1 - y0, len = std::hypot(dx, dy), r = (l.kind == 0 ? 0.5f : 0.3f) * dp;
            if (len <= 0.f || !marks::within(x0, y0, dx, dy, vw, vh, &a, &b)) continue;
            const uint32_t c = l.kind == 0 ? kFrame : kFine;
            if (l.kind != 2) { out.push_back({x0 + dx * a, y0 + dy * a, x0 + dx * b, y0 + dy * b, r, c}); continue; }
            const float dash = 4.f * dp, step = dash * 1.8f;
            for (float at = std::floor(a * len / step) * step; at < b * len; at += step) {
                const float to = std::min(len, at + dash);
                out.push_back({x0 + dx * at / len, y0 + dy * at / len, x0 + dx * to / len, y0 + dy * to / len, r, c});
            }
        }
    for (const Hole& o : holes) {
        float x0, y0, x1, y1;
        view.apply(o.x0, o.y, &x0, &y0); view.apply(o.x1, o.y, &x1, &y1);
        const float r = o.r * view.scale;
        out.push_back({x0, y0, x1, y1, r + 0.5f * dp, kFrame});
        out.push_back({x0, y0, x1, y1, r, 0xFF2A2F36u});
    }
}

}  // namespace studio::field
