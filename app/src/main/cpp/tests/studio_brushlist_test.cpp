// Pesquisa de pincéis, usados há pouco e guardados.
#include "../studio_brushlist.hpp"

#include <unistd.h>
using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

int main() {
    CHECK(brushlist::fold("Lápis de Óleo ÇÃÉ") == "lapis de oleo cae");
    CHECK(brushlist::fold("ÀÿßñÜ") == "aysnu");
    CHECK(brushlist::matches("Lápis 6B", "Lápis", "LAPIS") && brushlist::matches("Lápis 6B", "Lápis", "6b lá"));
    CHECK(brushlist::matches("Névoa em fios", "Céu e clima", "ceu nev") && brushlist::matches("x", "y", "") && brushlist::matches("x", "y", "  "));
    CHECK(!brushlist::matches("Lápis 6B", "Lápis", "lapis oleo"));
    // cada pincel encontra-se pelo seu nome
    for (const library::Brush& b : library::kBrushes) CHECK(brushlist::matches(b.name, library::kCategoryNames[b.category], brushlist::fold(b.name)));

    brushlist::Lists pen, rubber;
    for (int i = 0; i < 20; ++i) pen.used(library::kBrushes[i].preset.id);
    pen.used(library::kBrushes[10].preset.id);
    pen.used("");
    CHECK(pen.recent.size() == brushlist::kRecents && pen.recent[0].empty() && pen.recent[1] == library::kBrushes[10].preset.id);
    CHECK(std::count(pen.recent.begin(), pen.recent.end(), std::string(library::kBrushes[10].preset.id)) == 1);
    CHECK(pen.keep({library::kBrushes[3].preset.id, 12.5f, 0.75f}) && !pen.keep({library::kBrushes[3].preset.id, 12.5f, 0.75f}) && pen.keep({"", 3.f, 1.f}));
    const library::Brush* e = nullptr;
    for (const library::Brush& b : library::kBrushes) if (b.category == library::ERASER) e = &b;
    CHECK(e);
    rubber.used(e->preset.id);
    tune::Tune fine;
    fine.set(tune::Angle, 41.f); fine.set(tune::PressWide, 0.37f); fine.set(tune::Tapered, 0.f);
    pen.tunes[library::kBrushes[5].preset.id] = std::make_shared<tune::Tune>(fine);
    pen.tunes[""] = std::make_shared<tune::Tune>(fine);

    const std::string path = "/tmp/studio_brushlist_" + std::to_string(::getpid()) + ".txt";
    CHECK(brushlist::save(path, pen, rubber));
    if (std::FILE* f = std::fopen(path.c_str(), "a")) { std::fprintf(f, "u 0 nao.existe 0 0\nlixo\nm 0 - -4 9\nu 1 %s 0 0\n", library::kBrushes[0].preset.id); std::fclose(f); }
    brushlist::Lists p2, r2;
    brushlist::load(path, &p2, &r2);
    CHECK(p2.recent == pen.recent && p2.mine == pen.mine && r2.recent == rubber.recent && r2.mine.empty());
    CHECK(p2.tunes.size() == 2 && r2.tunes.empty() && p2.tuneOf(library::kBrushes[5].preset.id) && *p2.tuneOf(library::kBrushes[5].preset.id) == fine && p2.tuneOf("") && !p2.tuneOf(library::kBrushes[6].preset.id));
    p2.remove(0); p2.remove(9);
    CHECK(p2.mine.size() == 1 && p2.mine[0].width == 12.5f);
    ::unlink(path.c_str());
    brushlist::load(path, &p2, &r2);
    CHECK(p2.recent.empty() && p2.mine.empty());
    if (!fails) std::printf("studio_brushlist_test OK\n");
    return fails ? 1 : 0;
}
