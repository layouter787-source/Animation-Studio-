// Teste do ZIP (ordem das imagens, lixo, estragados) e das cores do vídeo (contra os valores certos, e as quatro rotações).
#include <unistd.h>
#include <cstdio>
#include "../studio_media.hpp"
#include "../studio_yuv.hpp"

using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

struct File { std::string name; std::vector<uint8_t> data; uint32_t size = 0; int method = 0, flags = 0; };
static std::vector<uint8_t> pack(const std::vector<File>& all) {
    std::vector<uint8_t> z, dir;
    const auto put = [](std::vector<uint8_t>& v, uint32_t x, int n) { while (n--) { v.push_back(x & 255); x >>= 8; } };
    for (const File& f : all) {
        const uint32_t at = static_cast<uint32_t>(z.size()), size = f.method ? f.size : static_cast<uint32_t>(f.data.size());
        put(z, 0x04034b50, 4); put(z, 20, 2); put(z, f.flags, 2); put(z, f.method, 2); put(z, 0, 4); put(z, 0, 4); put(z, 0, 8); put(z, static_cast<uint32_t>(f.name.size()), 2); put(z, 0, 2);
        z.insert(z.end(), f.name.begin(), f.name.end());
        z.insert(z.end(), f.data.begin(), f.data.end());
        put(dir, 0x02014b50, 4); put(dir, 20, 2); put(dir, 20, 2); put(dir, f.flags, 2); put(dir, f.method, 2); put(dir, 0, 4); put(dir, 0, 4);
        put(dir, static_cast<uint32_t>(f.data.size()), 4); put(dir, size, 4); put(dir, static_cast<uint32_t>(f.name.size()), 2); put(dir, 0, 4); put(dir, 0, 8); put(dir, at, 4);
        dir.insert(dir.end(), f.name.begin(), f.name.end());
    }
    const uint32_t at = static_cast<uint32_t>(z.size());
    z.insert(z.end(), dir.begin(), dir.end());
    put(z, 0x06054b50, 4); put(z, 0, 4); put(z, static_cast<uint32_t>(all.size()), 2); put(z, static_cast<uint32_t>(all.size()), 2);
    put(z, static_cast<uint32_t>(dir.size()), 4); put(z, at, 4); put(z, 2, 2); z.push_back('o'); z.push_back('i');
    return z;
}
static const std::string path = "/tmp/studio_zip_" + std::to_string(::getpid()) + ".zip";
static void write(const std::vector<uint8_t>& v) { FILE* f = std::fopen(path.c_str(), "wb"); std::fwrite(v.data(), 1, v.size(), f); std::fclose(f); }

int main() {
    CHECK(zip::before("cena 2", "cena 10") && zip::before("Cena_009.png", "cena_10.png") && !zip::before("cena 10", "cena 2"));
    CHECK(zip::before("a", "a1") && zip::before("a/2", "a/10") && !zip::before("a", "a") && (zip::before("a1", "a01") != zip::before("a01", "a1")));
    CHECK(zip::before("20261231235959999999999", "20261231235960000000000"));

    photo::others() = [](const uint8_t* d, size_t n, png::Image* m) { if (n < 2 || d[0] != 'I') return false; m->w = d[1]; m->h = 1; m->rgba.resize(static_cast<size_t>(d[1]) * 4); return true; };
    // "I\x05" comprimido (bloco de códigos fixos)
    const std::vector<uint8_t> small = {0xf3, 0x64, 0x05, 0x00};
    const std::vector<uint8_t> good = pack({{"cenas/", {}}, {"cenas/f10.jpg", {'I', 10}}, {"cenas/f2.JPG", {'I', 2}}, {"__MACOSX/cenas/._f2.JPG", {1}}, {"cenas/.oculta.png", {1}}, {"cenas/notas.txt", {1}},
        {"cenas/f5.png", small, 2, 8}, {"cenas/f3.png", {'I', 3}, 0, 0, 1}});
    write(good);
    {
        const auto r = media::ZipReel::open(path, "cenas");
        CHECK(r && r->count == 4 && r->w == 2 && r->h == 1 && !r->video() && r->fps() == 12);
        if (r) {
            CHECK(r->plan(24).size() == 4 && r->plan(24)[3].hold == 1);
            media::Loaded l;
            CHECK(r->load(0, &l) && l.w == 2 && !r->load(1, &l) && r->load(2, &l) && l.w == 5 && r->load(3, &l) && l.w == 10 && !r->load(4, &l));  // a 1 tem palavra-passe
        }
    }
    CHECK(::access(path.c_str(), F_OK) != 0);  // a cópia apaga-se com ele
    // cortado ou estragado em qualquer sítio não rebenta
    for (size_t n = 0; n < good.size(); n += 3) { write({good.begin(), good.begin() + static_cast<std::ptrdiff_t>(n)}); zip::Archive a; a.open(path); }
    for (size_t n = 0; n < good.size(); ++n) {
        std::vector<uint8_t> bad = good;
        bad[n] ^= 0xFF;
        write(bad);
        zip::Archive a;
        std::vector<uint8_t> v;
        if (a.open(path)) for (const zip::Entry& e : a.list()) a.read(e, &v);
    }
    std::remove(path.c_str());
    CHECK(!media::ZipReel::open(path, "nada"));

    // ---- cores: branco, preto, e o vermelho puro de cada norma ----
    const auto colour = [](int Y, int U, int V, int bt, bool full) {
        uint8_t y[4] = {static_cast<uint8_t>(Y), static_cast<uint8_t>(Y), static_cast<uint8_t>(Y), static_cast<uint8_t>(Y)}, u = static_cast<uint8_t>(U), v = static_cast<uint8_t>(V);
        yuv::Picture p;
        p.y = {y, 2, 1}; p.u = {&u, 1, 1}; p.v = {&v, 1, 1}; p.w = p.h = 2; p.bt = bt; p.full = full;
        png::Image o;
        yuv::toRgba(p, 0, &o);
        return std::vector<int>{o.rgba[0], o.rgba[1], o.rgba[2]};
    };
    const auto near = [](const std::vector<int>& a, int r, int g, int b) { return std::abs(a[0] - r) <= 3 && std::abs(a[1] - g) <= 3 && std::abs(a[2] - b) <= 3; };
    CHECK(near(colour(235, 128, 128, 709, false), 255, 255, 255) && near(colour(16, 128, 128, 709, false), 0, 0, 0) && near(colour(16, 128, 128, 709, true), 16, 16, 16));
    CHECK(near(colour(63, 102, 240, 709, false), 255, 0, 0) && near(colour(81, 90, 240, 601, false), 255, 0, 0) && near(colour(76, 85, 255, 601, true), 255, 0, 0));
    CHECK(near(colour(145, 54, 34, 601, false), 0, 255, 0) && near(colour(32, 240, 118, 709, false), 0, 0, 255));

    // ---- 4 x 2 com sobra à volta e a cor intercalada, nas quatro voltas ----
    std::vector<uint8_t> y(8 * 6, 99), uv(8 * 3, 128);
    for (int j = 0; j < 2; ++j) for (int i = 0; i < 4; ++i) y[static_cast<size_t>((j + 2) * 8 + i + 2)] = static_cast<uint8_t>(j * 4 + i);
    yuv::Picture p;
    p.y = {y.data(), 8, 1}; p.u = {uv.data(), 8, 2}; p.v = {uv.data() + 1, 8, 2};
    p.x0 = p.y0 = 2; p.w = 4; p.h = 2; p.full = true;
    const auto turned = [&](int d) { png::Image o; yuv::toRgba(p, d, &o); std::string s = std::to_string(o.w) + ":"; for (size_t i = 0; i < o.rgba.size(); i += 4) s += static_cast<char>('0' + o.rgba[i]); return s; };
    CHECK(turned(0) == "4:01234567" && turned(90) == "2:40516273" && turned(180) == "4:76543210" && turned(270) == "2:37261504");
    std::printf(fails ? "%d falhas\n" : "studio_zip_test OK\n", fails);
    return fails ? 1 : 0;
}
