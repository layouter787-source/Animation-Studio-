// O que um projeto ocupa no telemóvel: o que se tirou dele sai do disco quando se fecha, e nada do que se usa se perde.
#include <cstdio>
#include <fstream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

#include "studio_app.hpp"
#include "studio_clip.hpp"
#include "studio_shelf.hpp"
using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)
static uint64_t size(const std::string& p) { struct stat st{}; return ::stat(p.c_str(), &st) == 0 ? static_cast<uint64_t>(st.st_size) : 0; }
static std::vector<uint8_t> noise(size_t n, uint32_t s) { std::vector<uint8_t> v(n); for (uint8_t& b : v) { s = s * 1664525u + 1013904223u; b = static_cast<uint8_t>(s >> 24); } return v; }
static void store(const std::string& p, const std::vector<uint8_t>& b) { std::ofstream(p, std::ios::binary).write(reinterpret_cast<const char*>(b.data()), static_cast<std::streamsize>(b.size())); }

int main() {
    const std::string root = "/tmp/studio_space_" + std::to_string(::getpid());
    ::mkdir(root.c_str(), 0700);
    constexpr size_t MB = 1u << 20;
    std::string id;
    {
        shelf::Shelf shelf(root);
        id = shelf.reserve();
        const std::string path = shelf.file(id);
        app::Session S;
        S.setViewport(800, 400);
        CHECK(S.create(path, 640, 360, 12));
        // três ficheiros grandes; no fim só um é preciso
        const std::vector<uint8_t> good = noise(3 * MB, 7);
        const int64_t kept = S.project()->keepFile(good);
        for (uint32_t i = 0; i < 4; ++i) {
            const int64_t other = S.project()->keepFile(noise(5 * MB, 100 + i));
            S.keepFilm({1, 2, 3, static_cast<uint8_t>(i)}, {kept, other});
            CHECK(S.save());
        }
        S.keepFilm({1, 2, 3, 9}, {kept});
        CHECK(S.save());
        CHECK(size(path) > 22 * MB);
        S.close();
        CHECK(!S.isOpen());
        // espera-se que acabe, sem o cancelar
        for (int i = 0; i < 400 && (size(path) > 4 * MB || size(safety::copyOf(path)) > 4 * MB); ++i) ::usleep(20000);
        CHECK(size(path) < 4 * MB && size(safety::copyOf(path)) < 4 * MB);
        CHECK(size(path + ".bak") == 0 && size(path + ".compact") == 0);
        // abre-se inteiro, sem recuperação
        CHECK(S.open(path) && !S.rescued().ok);
        std::vector<uint8_t> back;
        CHECK(S.project()->openFile(kept, &back) && back == good);
        CHECK(S.project()->doc.film.size() == 4 && S.project()->doc.film[3] == 9);
        // fechar e abrir logo não espera pela limpeza, nem estraga nada
        for (int k = 0; k < 6; ++k) {
            const int64_t other = S.project()->keepFile(noise(5 * MB, 300 + static_cast<uint32_t>(k)));
            S.keepFilm({4, static_cast<uint8_t>(k)}, {kept, other});
            CHECK(S.save());
            S.keepFilm({5, static_cast<uint8_t>(k)}, {kept});
            S.close();
            CHECK(S.open(path) && !S.rescued().ok);
            CHECK(S.project()->doc.film.size() == 2 && S.project()->doc.film[1] == k);
            CHECK(S.project()->openFile(kept, &back) && back == good);
        }
        S.close();
        safety::keeper().settle(path);
        // restos de versões anteriores da app: saem quando o ficheiro e a cópia estão a par...
        store(path + ".bak", noise(MB, 1));
        store(safety::copyOf(path) + ".tmp", noise(MB, 2));
        CHECK(shelf.list().size() == 1 && shelf.list()[0].bytes > size(path) * 2);  // conta-se tudo o que está na pasta
    }
    {
        shelf::Shelf shelf(root);
        const std::string path = shelf.file(id);
        for (int i = 0; i < 200 && size(path + ".bak"); ++i) ::usleep(10000);
        CHECK(size(path + ".bak") == 0 && size(safety::copyOf(path) + ".tmp") == 0 && size(path) > 3 * MB && size(safety::copyOf(path)) == size(path));
        // ... e ficam se o ficheiro estiver estragado
        store(path + ".bak", noise(MB, 1));
        { std::fstream f(path, std::ios::binary | std::ios::in | std::ios::out); f.seekp(200); f.write("estragado", 9); }
        safety::keeper().tidy(path);
        ::usleep(300000);
        CHECK(size(path + ".bak") == MB);
    }
    {   // o mesmo vídeo duas vezes
        const std::string at = root + "/";
        store(at + clip::nameOf(3), noise(MB, 5));
        store(at + clip::nameOf(4), noise(MB, 6));
        store(at + clip::nameOf(9), noise(MB, 5));
        CHECK(clip::twin(at, 9) == 3 && clip::twin(at, 4) == -1 && clip::twin(at, 77) == -1);
        clip::tidy(at, {4});
        CHECK(clip::filesIn(at).size() == 1);
    }
    CHECK(shelf::weight(300) == "1 MB" && shelf::weight(340200000) == "340 MB" && shelf::weight(1430000000) == "1,4 GB");
    safety::clear(root);
    if (!fails) std::printf("studio_space_test OK\n");
    return fails ? 1 : 0;
}
