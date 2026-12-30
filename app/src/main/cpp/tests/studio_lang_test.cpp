// As línguas: tudo o que a app diz está na tabela, em todas as línguas, com os mesmos sítios para números; e escolher, cancelar e repor nas
// definições. Lê o código da app à procura de textos que ficaram por traduzir. Com <letras.ttf> <pasta> guarda imagens.
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <unistd.h>

#include "pro_on.hpp"
#include "studio_desk.hpp"
#include "studio_workshop.hpp"
using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

static void need(const std::string& text, const std::string& where) {
    if (!text.empty() && !lang::knows(text)) { std::printf("FALHA: sem tradução em %s: %s\n", where.c_str(), text.c_str()); ++fails; }
}
/** Os textos entre aspas de uma linha, já sem as barras. [asked]: vem dentro de tr(). */
template <class Each> static void literals(const std::string& l, const Each& each) {
    for (size_t i = 0; i < l.size(); ++i) {
        if (l[i] == '/' && i + 1 < l.size() && l[i + 1] == '/') return;
        if (l[i] == '\'' && i + 2 < l.size() && (l[i + 2] == '\'' || l[i + 1] == '\\')) { i += l[i + 1] == '\\' ? 3 : 2; continue; }
        if (l[i] != '"') continue;
        const bool asked = i >= 3 && l.compare(i - 3, 3, "tr(") == 0;
        std::string s;
        for (++i; i < l.size() && l[i] != '"'; ++i) { if (l[i] == '\\') ++i; if (i < l.size()) s += l[i]; }
        each(s, asked);
    }
}

int main(int argc, char** argv) {
    std::set<std::string> seen;
    for (const lang::Word& w : lang::kWords) {
        const std::string key = w.in[0];
        if (!seen.insert(key).second) { std::printf("FALHA: repetido: %s\n", key.c_str()); ++fails; }
        for (const char* s : w.in) {
            const std::string t = s ? s : "";
            if (t.empty() || std::count(t.begin(), t.end(), '%') != std::count(key.begin(), key.end(), '%')) { std::printf("FALHA: %s -> %s\n", key.c_str(), t.c_str()); ++fails; }
        }
    }
    // o código: tudo o que está em tr(), e tudo o que tem acentos fora das razões técnicas dos ficheiros
    const std::filesystem::path code = std::filesystem::absolute(__FILE__).parent_path().parent_path();
    const std::set<std::string> technical{"studio_words.hpp", "studio_lang.hpp", "studio_pimport.hpp", "studio_pfile.hpp", "studio_pdoc.hpp", "studio_pstore.hpp", "studio_meter.hpp", "studio_rescue.hpp", "studio_brushlist.hpp"};
    int files = 0, asks = 0;
    for (const auto& e : std::filesystem::directory_iterator(code)) {
        const std::string name = e.path().filename().string();
        if (name.compare(0, 7, "studio_") != 0 || e.path().extension() != ".hpp" || name == "studio_lang.hpp") continue;
        ++files;
        std::ifstream f(e.path());
        for (std::string l; std::getline(f, l);) {
            const size_t first = l.find_first_not_of(' ');
            if (first == std::string::npos || l[first] == '*' || l.compare(first, 2, "/*") == 0) continue;
            literals(l, [&](const std::string& s, bool asked) {
                const bool accents = std::any_of(s.begin(), s.end(), [](char c) { return static_cast<unsigned char>(c) == 0xC3; }) && s.find("×") == std::string::npos;
                asks += asked;
                if (asked || (accents && !technical.count(name) && l.find("gl_") == std::string::npos)) need(s, name);
            });
        }
    }
    CHECK(files > 40 && asks > 200);
    // as listas de nomes
    for (const library::Brush& b : library::kBrushes) need(b.name, "pincéis");
    for (const char* n : library::kCategoryNames) need(n, "categorias");
    for (const colors::Palette& p : colors::kPalettes) need(p.name, "paletas");
    for (const auto& a : tones::kAccents) need(a.name, "destaques");
    for (int i = 0; i <= tones::kOwn; ++i) need(tones::Tone{i, 0}.is().name, "temas");
    for (const char* n : style::kNames) need(n, "mistura");
    for (const char* n : motion::kEaseNames) need(n, "ritmos");
    for (const char* n : field::kNames) need(n, "folhas");
    for (const char* n : foley::kNames) need(n, "efeitos sonoros");
    for (const auto& k : vocal::kRange) need(k.name, "botões da voz");
    for (const auto& r : vocal::ready()) need(r.name, "vozes prontas");
    for (const char* n : tune::kTabNames) need(n, "afinar");
    for (const auto& k : tune::kFields) need(k.name, "afinar");
    for (const auto& k : home::kFormats) need(k.name, "formatos");
    for (const auto& k : ui::workshop::kShapes) need(k.name, "formas");
    for (const learn::Lesson& l : learn::lessons()) { need(l.name, "lições"); need(l.about, "lições"); for (const learn::Step& s : l.steps) need(s.text, "lições"); }

    CHECK(lang::spoken("pt") == lang::kPortuguese && lang::spoken("pt-BR") == lang::kPortuguese && lang::spoken("es") == lang::kSpanish);
    CHECK(lang::spoken("en-US") == lang::kEnglish && lang::spoken("ja") == lang::kEnglish && lang::spoken("") == lang::kEnglish);
    lang::state().device = lang::kEnglish;
    CHECK(std::string(tr("Camada 1")) == "Layer 1" && std::string(tr("o meu desenho")) == "o meu desenho");
    CHECK(lang::with(tr("há % min"), 5) == "5 min ago" && lang::with(tr("Está em “%”"), {"100%"}) == "Now in “100%”");
    CHECK(lang::reason("texto por fechar") == "unreadable file" && lang::reason("o ficheiro não é um projeto") == "the file is not a project");

    // nas definições
    const std::string root = "/tmp/studio_lang_" + std::to_string(::getpid());
    std::filesystem::create_directories(root);
    {
        app::Session S;
        ui::Ui U;
        if (argc > 1) U.loadFont(argv[1]);
        U.density = 2.f;
        proOn(root);
        desk::Desk d(root, S, U);
        home::Home& h = d.home();
        constexpr int W = 1640, H = 720;
        h.layout(W, H);
        U.layout(W, H);
        int64_t t = 1000;
        std::vector<uint8_t> px(static_cast<size_t>(W) * H * 4);
        const auto keep = [&](const char* name) {
            h.draw(px.data(), W * 4);
            if (argc < 3) return;
            std::ofstream f(std::string(argv[2]) + "/" + name + ".ppm", std::ios::binary);
            f << "P6 " << W << " " << H << " 255\n";
            for (size_t i = 0; i < px.size(); i += 4) f.write(reinterpret_cast<const char*>(&px[i]), 3);
        };
        const auto tap = [&](const ui::Box& b) { CHECK(b.w > 0); t += 400; h.tick(t); h.touch(app::Down, 1, b.x + b.w * 0.5f, b.y + b.h * 0.5f, t); h.touch(app::Up, 1, b.x + b.w * 0.5f, b.y + b.h * 0.5f, t += 30); };
        using B = settings::Btn;
        const auto speak = [&](int i) { tap(h.options().boxOf(B::Tongue)); keep("lista"); tap(h.options().boxOf(B::Speak, i)); };
        keep("casa_en");
        tap(h.boxOf(home::Btn::Settings));
        CHECK(lang::state().chosen == lang::kAuto && lang::now() == lang::kEnglish);
        speak(1 + lang::kSpanish);
        CHECK(lang::now() == lang::kSpanish);
        keep("definicoes_es");
        tap(h.options().boxOf(B::Back));  // sair sem confirmar
        CHECK(lang::state().chosen == lang::kAuto);
        tap(h.boxOf(home::Btn::Settings));
        speak(1 + lang::kSpanish);
        tap(h.options().boxOf(B::Tongue));
        tap(ui::Box{0, H - 20.f, 20, 20});  // tocar fora fecha a lista e não muda nada
        CHECK(lang::now() == lang::kSpanish && h.options().boxOf(B::Speak, 1).w <= 0);
        tap(h.options().boxOf(B::Done));
        CHECK(lang::state().chosen == lang::kSpanish);
        keep("casa_es");
        tap(h.boxOf(home::Btn::Settings));
        CHECK(lang::now() == lang::kSpanish);
        tap(h.options().boxOf(B::Reset));
        CHECK(lang::state().chosen == lang::kAuto);
        tap(h.options().boxOf(B::Back));
        CHECK(lang::state().chosen == lang::kSpanish);
        // um projeto criado nesta língua nasce com os nomes dela, e o que a pessoa vê procura-se nela
        CHECK(S.create(root + "/a.studio", 640, 360, 12));
        CHECK(S.document().layers[1].name == "Capa 1");
        CHECK(brushlist::matches(tr("Lápis de cor"), tr("Lápis"), "color"));
        S.close();
        safety::keeper().settle(root + "/a.studio");
    }
    std::filesystem::remove_all(root);
    std::printf(fails ? "%d falhas\n" : "studio_lang_test OK\n", fails);
    return fails ? 1 : 0;
}
