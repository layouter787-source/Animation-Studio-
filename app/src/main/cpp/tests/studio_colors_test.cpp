// Cor: contas de ida e volta, recentes, guardadas, paletas e ficheiro.
#include "../studio_colors.hpp"

#include <set>
#include <unistd.h>
using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

int main() {
    using colors::Hsv;
    CHECK(colors::rgb({0.f, 1.f, 1.f}) == 0xFF0000 && colors::rgb({1.f / 3, 1.f, 1.f}) == 0x00FF00 && colors::rgb({2.f / 3, 1.f, 1.f}) == 0x0000FF);
    CHECK(colors::rgb({1.f / 6, 1.f, 1.f}) == 0xFFFF00 && colors::rgb({1.f, 1.f, 1.f}) == 0xFF0000 && colors::rgb({0.4f, 0.f, 1.f}) == 0xFFFFFF);
    // abrir a roda nunca muda a cor: ida e volta certa em todas (de 3 em 3)
    int wrong = 0;
    for (uint32_t r = 0; r < 256; r += 3) for (uint32_t g = 0; g < 256; g += 3) for (uint32_t b = 0; b < 256; b += 3) {
        const uint32_t c = r << 16 | g << 8 | b;
        wrong += colors::rgb(colors::hsv(c)) != c;
    }
    CHECK(wrong == 0);
    // passar pelo cinzento ou pelo preto não perde a matiz
    const Hsv blue{0.6f, 0.8f, 0.9f}, grey = colors::hsv(0x808080, blue), black = colors::hsv(0, blue);
    CHECK(grey.h == blue.h && grey.s == 0.f && black.h == blue.h && black.s == blue.s && black.v == 0.f);
    CHECK(colors::light(0xFFFFFF) > 0.99f && colors::light(0) == 0.f && colors::light(0xFFFF00) > colors::light(0x0000FF));

    std::set<std::string> names;
    for (const colors::Palette& p : colors::kPalettes) {
        CHECK(names.insert(p.name).second);
        CHECK(std::set<uint32_t>(std::begin(p.c), std::end(p.c)).size() == 12);
        for (const uint32_t c : p.c) CHECK(c <= 0xFFFFFF);
    }

    colors::Lists l;
    for (uint32_t i = 0; i < 12; ++i) l.used(0xFF000000u | i);
    l.used(8);
    CHECK(l.recent.size() == colors::kRecents && l.recent[0] == 8 && l.recent[1] == 11 && std::count(l.recent.begin(), l.recent.end(), 8u) == 1);
    CHECK(l.toggle(0xFF123456u) && l.has(0x123456) && l.toggle(0xABCDEF) && l.mine[0] == 0xABCDEF);
    CHECK(!l.toggle(0x123456) && !l.has(0x123456) && l.mine.size() == 1);

    const std::string path = "/tmp/studio_colors_" + std::to_string(::getpid()) + ".txt";
    uint32_t now = 0xFF111111u;
    colors::Lists back;
    colors::load(path, &back, &now);
    CHECK(back.recent.empty() && back.mine.empty() && now == 0xFF111111u);  // da primeira vez não há ficheiro
    CHECK(colors::save(path, l, 0xFF00AA55u));
    colors::load(path, &back, &now);
    CHECK(back.recent == l.recent && back.mine == l.mine && now == 0xFF00AA55u);
    std::FILE* f = std::fopen(path.c_str(), "w");
    std::fputs("lixo\nu GGGGGG\nm 1FFFFFFF\nx 001122\nu 001122\nu 001122\n", f);
    std::fclose(f);
    colors::load(path, &back, &now);
    CHECK(back.recent == std::vector<uint32_t>{0x001122} && back.mine.empty() && now == 0xFF00AA55u);
    ::unlink(path.c_str());
    if (fails) { std::printf("%d falhas\n", fails); return 1; }
    std::printf("studio_colors_test OK\n");
    return 0;
}
