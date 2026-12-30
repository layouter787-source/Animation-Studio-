// Os efeitos do editor de vídeo: cada um mexe na imagem, sem força não mexe, dá sempre o mesmo no mesmo instante, e os keyframes levam de um valor ao outro.
#include <cstdio>
#include <cstring>
#include <set>
#include <string>

#include "studio_film.hpp"
using namespace studio;
#define OK(x) do { if (!(x)) { std::printf("falhou na linha %d: %s\n", __LINE__, #x); return 1; } } while (0)

int main() {
    constexpr int W = 96, H = 64;
    std::vector<uint8_t> rgba(W * H * 4, 255);
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) for (int c = 0; c < 3; ++c) rgba[static_cast<size_t>((y * W + x) * 4 + c)] = static_cast<uint8_t>(128 + 110 * std::sin(static_cast<float>(x) * 0.2f + static_cast<float>(y * (c + 1)) * 0.07f));
    std::set<std::string> names;
    for (int k = 0; k < fx::kKinds; ++k) {
        OK(names.insert(fx::kEntries[k].name).second);
        const auto a = fx::tinted(k, 1.3f, rgba, W, H), b = fx::tinted(k, 1.3f, rgba, W, H);
        OK(a == b && a.size() == rgba.size());
        // com transparência: nunca sai cor sem opacidade, nem números que não o são
        std::vector<float> px(rgba.size());
        for (size_t i = 0; i < px.size(); i += 4) { const float al = i % 28 ? 0.6f : 0.f; for (size_t c = 0; c < 4; ++c) px[i + c] = static_cast<float>(c < 3 ? rgba[i + c] : 255) / 255.f * al; }
        fx::Where at;
        at.in.w = at.in.iw = W; at.in.h = at.in.ih = H;
        bool changed = false;
        for (const double when : {0.8, 1.05, 1.3, 2.1}) {  // alguns só batem de vez em quando
            std::vector<float> now = px;
            fx::apply(fx::liveOf({fx::fresh(k)}, when, 0.f), at, now, 0, 0, W, H);
            for (size_t i = 0; i < now.size(); ++i) { OK(std::isfinite(now[i]) && now[i] >= 0.f && now[i] <= 1.0001f && now[i] <= now[i | 3] + 1e-4f); changed = changed || std::fabs(now[i] - px[i]) > 0.01f; }
        }
        const bool rests = k == fx::kCropping || k == fx::kFolding;  // sem medidas, o recorte e a dobra não mexem em nada
        if (changed == rests) std::printf("%s: %s\n", rests ? "mexe sem medidas" : "não mexe", fx::kEntries[k].name);
        OK(changed != rests);
        fx::Effect off = fx::fresh(k);
        off.force = 0;
        OK(fx::liveOf({off}, 1., 0.f).empty());
    }
    // o que não se conhece não entra, nem mais do que cabem
    fx::List many(9, fx::fresh(3));
    many[0].kind = 9999; many[1].force = 400; many[1].knots = {{30, 10, 10}, {5, 900, 10}, {30, 20, 20}};
    many = fx::tidy(many);
    OK(many.size() == fx::kMost && many[0].force == 100 && many[0].knots.size() == 2 && many[0].knots[0].at == 5 && many[0].knots[0].force == 100);
    // keyframes
    fx::Effect e = fx::fresh(0);
    fx::mark(e, 0).force = 0; fx::mark(e, 60).force = 100;
    OK(fx::valueAt(e, 0, -5.f) == 0.f && std::fabs(fx::valueAt(e, 0, 30.f) - 50.f) < 0.01f && fx::valueAt(e, 0, 90.f) == 100.f && fx::moves(e));
    OK(fx::mark(e, 30).force == 50 && e.knots.size() == 3 && fx::knotNear(e, 32, 2) == 1 && fx::knotNear(e, 40, 2) < 0);
    while (!e.knots.empty()) fx::unmark(e, 0);
    OK(e.force == 100);
    // um filme sem efeitos grava-se como antes; com eles, volta tudo
    film::Film f;
    f.lanes.resize(1);
    film::Piece p;
    p.id = 1; p.kind = film::Picture; p.length = film::kRate * 2;
    f.lanes[0].pieces = {p};
    const auto plain = film::encode(f);
    fx::mark(e, 10).force = 33;
    e.speed = 70;
    f.lanes[0].pieces[0].effects = {fx::fresh(4), e};
    const auto dressed = film::encode(f);
    film::Film g;
    OK(plain != dressed && film::decode(plain, &g) && g.lanes[0].pieces[0].effects.empty());
    OK(film::decode(dressed, &g) && g.lanes[0].pieces[0].effects == f.lanes[0].pieces[0].effects && film::encode(g) == dressed);
    for (size_t n = 0; n < dressed.size(); ++n) { film::Film q; film::decode(std::vector<uint8_t>(dressed.begin(), dressed.begin() + static_cast<std::ptrdiff_t>(n)), &q); }  // cortado a meio não rebenta
    std::printf("studio_effects_test OK\n");
    return 0;
}
