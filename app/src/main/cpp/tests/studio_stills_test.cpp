// Testes de exportar em imagens (studio_deflate.hpp, studio_gif.hpp, studio_stills.hpp): o que se escreve lê-se de volta, igual.
// argv[1]: pasta onde deixar um GIF, um GIF transparente e um ZIP, para os abrir com outros programas.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <random>

#include "studio_stills.hpp"

using namespace studio;
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "FALHOU %s:%d: %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)

typedef std::vector<uint8_t> Bytes;
static Bytes load(const std::string& p) { std::ifstream f(p, std::ios::binary); return Bytes(std::istreambuf_iterator<char>(f), {}); }

/** Lê um GIF como um navegador: cada imagem já composta, e quanto dura. */
struct Shown { Bytes px; int time; };
static std::vector<Shown> read(const Bytes& b, int* W, int* H) {
    size_t p = 6;
    const auto two = [&](size_t i) { return b[i] | b[i + 1] << 8; };
    CHECK(b.size() > 20 && std::string(b.begin(), b.begin() + 6) == "GIF89a");
    *W = two(6); *H = two(8); CHECK(!(b[10] & 0x80)); p = 13;
    std::vector<Shown> out;
    Bytes screen(static_cast<size_t>(*W * *H) * 4, 0);
    int time = 0, hole = -1, after = 0;
    for (;;) {
        CHECK(p < b.size());
        if (b[p] == 0x3B) { CHECK(p + 1 == b.size()); return out; }
        if (b[p] == 0x21) {
            if (b[p + 1] == 0xF9) { after = b[p + 3] >> 2 & 7; time = two(p + 4); hole = b[p + 3] & 1 ? b[p + 6] : -1; }
            for (p += 2; b[p]; p += size_t{b[p]} + 1) {}
            ++p;
            continue;
        }
        CHECK(b[p] == 0x2C);
        const int x0 = two(p + 1), y0 = two(p + 3), w = two(p + 5), h = two(p + 7), n = 2 << (b[p + 9] & 7);
        CHECK((b[p + 9] & 0x80) && x0 + w <= *W && y0 + h <= *H);
        const size_t colours = p + 10;
        p = colours + static_cast<size_t>(n) * 3;
        const int size = b[p++];
        Bytes d;
        for (; b[p]; p += size_t{b[p]} + 1) d.insert(d.end(), b.begin() + static_cast<std::ptrdiff_t>(p) + 1, b.begin() + static_cast<std::ptrdiff_t>(p + 1 + b[p]));
        ++p;
        std::vector<std::pair<int, uint8_t>> table(4096);
        int wide = size + 1, next = (1 << size) + 2, old = -1; size_t bit = 0;
        Bytes px, run;
        const int wipe = 1 << size;
        for (;;) {
            int c = 0;
            for (int k = 0; k < wide; ++k, ++bit) { CHECK(bit / 8 < d.size()); c |= (d[bit / 8] >> (bit % 8) & 1) << k; }
            if (c == wipe) { wide = size + 1; next = wipe + 2; old = -1; continue; }
            if (c == wipe + 1) break;
            CHECK(c < next || (c == next && old >= 0));
            run.clear();
            int k = c;
            if (c == next) { run.push_back(0); k = old; }
            while (k >= wipe) { run.push_back(table[static_cast<size_t>(k)].second); k = table[static_cast<size_t>(k)].first; }
            run.push_back(static_cast<uint8_t>(k));
            if (c == next) run[0] = static_cast<uint8_t>(k);
            if (old >= 0 && next < 4096) { table[static_cast<size_t>(next)] = {old, static_cast<uint8_t>(k)}; if (++next == 1 << wide && wide < 12) ++wide; }
            px.insert(px.end(), run.rbegin(), run.rend());
            old = c;
        }
        CHECK(px.size() == static_cast<size_t>(w) * static_cast<size_t>(h));
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
            const int v = px[static_cast<size_t>(y * w + x)];
            if (v == hole) continue;
            uint8_t* to = &screen[static_cast<size_t>((y0 + y) * *W + x0 + x) * 4];
            for (int k = 0; k < 3; ++k) to[k] = b[colours + static_cast<size_t>(v * 3 + k)];
            to[3] = 255;
        }
        out.push_back({screen, time});
        if (after == 2) for (int y = y0; y < y0 + h; ++y) std::fill_n(screen.begin() + (y * *W + x0) * 4, w * 4, uint8_t{0});
    }
}

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : std::getenv("TMPDIR") ? std::getenv("TMPDIR") : "/tmp", mark = dir + "/studio_stills_";
    std::mt19937 rnd(7);

    // comprimir: o que sai volta a dar o que entrou, seja o que for
    {
        deflate::Packer p;
        std::vector<Bytes> all(9);
        all[1] = {42};
        all[2].assign(1000000, 255);
        for (int i = 0; i < 300000; ++i) all[3].push_back(static_cast<uint8_t>(rnd()));                         // sem nada que se repita
        for (int i = 0; i < 300000; ++i) all[4].push_back(static_cast<uint8_t>(i % 7 * (i / 1000)));
        for (int i = 0; i < 200000; ++i) all[5].push_back(static_cast<uint8_t>("abacaxi com banana "[rnd() % 19]));
        for (int i = 0, a = 1, b = 1; i < 26; ++i) { all[6].insert(all[6].end(), static_cast<size_t>(a), static_cast<uint8_t>(i * 9)); const int c = a + b; a = b; b = c; }  // códigos muito desiguais
        std::shuffle(all[6].begin(), all[6].end(), rnd);
        for (int i = 0; i < 70000; ++i) all[7].push_back(all[3][static_cast<size_t>(i % 33000)]);               // repete-se longe de mais
        for (int i = 0; i < 70000; ++i) all[8].push_back(all[3][static_cast<size_t>(i % 32760)]);               // e no limite
        for (const Bytes& in : all) {
            Bytes z, back;
            p.pack(in.data(), in.size(), &z);
            CHECK(png::detail::inflate(z.data(), z.size(), back, in.size() + 1) && back == in);
        }
        Bytes z; p.pack(all[2].data(), all[2].size(), &z); CHECK(z.size() < 2000);
        z.clear(); p.pack(all[8].data(), all[8].size(), &z); CHECK(z.size() < 45000);
        for (const int most : {7, 15}) {  // os comprimentos nunca passam do limite e enchem a árvore
            std::vector<uint32_t> f; for (uint32_t i = 0, a = 1, b = 1; i < 19; ++i) { f.push_back(a); const uint32_t c = a + b; a = b; b = c; }
            int64_t used = 0; for (const uint8_t l : deflate::lengths(f, most)) { CHECK(l > 0 && l <= most); used += int64_t{1} << (most - l); }
            CHECK(used == int64_t{1} << most);
        }
    }

    // uma cena: um disco com sombra e borda macia que passa sobre o papel
    const int W = 320, H = 180;
    const auto scene = [&](float cx, bool clear) {
        Bytes p(static_cast<size_t>(W * H) * 4, clear ? 0 : 255);
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
            const float d = std::hypot(static_cast<float>(x) - cx, static_cast<float>(y) - 90.f), a = std::max(0.f, std::min(1.f, 40.5f - d));
            if (a <= 0) continue;
            uint8_t* q = &p[static_cast<size_t>(y * W + x) * 4];
            const float c[3] = {220.f - d, 60.f + 2 * d, static_cast<float>(x % 256)};
            for (int k = 0; k < 3; ++k) q[k] = static_cast<uint8_t>(clear ? c[k] : c[k] * a + 255.f * (1 - a));
            q[3] = clear ? static_cast<uint8_t>(a * 255) : 255;
        }
        return p;
    };
    // PNG: igual ao que entrou, com e sem transparência
    {
        stills::Png e;
        for (const bool clear : {false, true}) {
            const Bytes in = scene(100, clear);
            const Bytes& z = e.encode(in.data(), W, H, clear);
            png::Image img;
            CHECK(png::decode(z.data(), z.size(), &img) && img.w == W && img.h == H && img.rgba == in && z.size() < in.size() / 5);
        }
    }
    // GIF: poucas cores passam sem perda; muitas ficam perto; o tempo soma certo
    int w = 0, h = 0;
    {
        gif::Writer g;
        const auto flat = [&](int i) { Bytes p(static_cast<size_t>(W * H) * 4, 255); for (int y = 20 + i; y < 60 + i; ++y) for (int x = 10 * i; x < 10 * i + 50; ++x) { uint8_t* q = &p[static_cast<size_t>(y * W + x) * 4]; q[0] = 200; q[1] = static_cast<uint8_t>(i * 20); q[2] = static_cast<uint8_t>(y); } return p; };
        CHECK(g.open(mark + "a.gif", W, H, 24, false));
        for (int i = 0; i < 10; ++i) CHECK(g.frame(flat(i), i == 4 ? 3 : 1));
        CHECK(g.finish());
        const std::vector<Shown> s = read(load(mark + "a.gif"), &w, &h);
        CHECK(w == W && h == H && s.size() == 10);
        int time = 0;
        for (size_t i = 0; i < s.size(); ++i) { CHECK(s[i].px == flat(static_cast<int>(i))); time += s[i].time; }
        CHECK(time == 50 && s[4].time >= 12);
    }
    {
        gif::Writer g;
        CHECK(g.open(mark + "b.gif", W, H, 12, false));
        for (int i = 0; i < 12; ++i) CHECK(g.frame(scene(50.f + 18.f * static_cast<float>(i), false), 1));
        CHECK(g.finish());
        const std::vector<Shown> s = read(load(mark + "b.gif"), &w, &h);
        CHECK(s.size() == 12);
        for (size_t i = 0; i < s.size(); ++i) {
            const Bytes in = scene(50.f + 18.f * static_cast<float>(i), false);
            double sum = 0; int worst = 0;
            for (size_t k = 0; k < in.size(); ++k) { const int d = std::abs(in[k] - s[i].px[k]); sum += d; worst = std::max(worst, d); }
            CHECK(sum / static_cast<double>(in.size()) < 1.0 && worst < 40);
        }
    }
    {  // sem o papel: o que se apaga desaparece mesmo, e uma imagem vazia também conta
        gif::Writer g;
        CHECK(g.open(mark + "c.gif", W, H, 12, true));
        for (int i = 0; i < 6; ++i) CHECK(g.frame(i == 3 ? Bytes(static_cast<size_t>(W * H) * 4, 0) : scene(50.f + 40.f * static_cast<float>(i), true), 1));
        CHECK(g.finish());
        const std::vector<Shown> s = read(load(mark + "c.gif"), &w, &h);
        CHECK(s.size() == 6);
        for (size_t i = 0; i < 6; ++i) { const Bytes in = scene(50.f + 40.f * static_cast<float>(i), true); for (size_t k = 3; k < in.size(); k += 4) CHECK((s[i].px[k] != 0) == (i != 3 && in[k] >= 128)); }
    }
    {  // ruído: o dicionário enche muitas vezes. 60 por segundo: há imagens que não cabem, mas dura o mesmo. E uma pausa de vinte minutos.
        gif::Writer g;
        CHECK(g.open(mark + "d.gif", 200, 200, 60, false));
        Bytes p(200 * 200 * 4, 255);
        for (size_t i = 0; i < p.size(); ++i) if (i % 4 != 3) p[i] = static_cast<uint8_t>(rnd() % 6 * 51);
        CHECK(g.frame(p, 1));
        for (int i = 0; i < 119; ++i) { p[static_cast<size_t>(i) * 4] ^= 0xFF; CHECK(g.frame(p, 1)); }
        CHECK(g.frame(p, 60 * 1200) && g.finish());
        const std::vector<Shown> s = read(load(mark + "d.gif"), &w, &h);
        int64_t time = 0;
        for (const Shown& x : s) { time += x.time; CHECK(x.time >= 2); }
        CHECK(time == 200 + 120000 && s.back().px == p);
    }
    // a sequência: um PNG por frame, também dos que se repetem; e o ficheiro de trabalho não fica para trás
    for (const bool clear : {false, true}) {
        const std::string at = mark + "e.zip", copy = mark + "f.zip";
        {
            stills::Sequence q(at, clear, [&] { std::ofstream(copy, std::ios::binary) << std::ifstream(at, std::ios::binary).rdbuf(); return true; });
            CHECK(q.clear() == clear && q.start(W, H, 24) && q.frame(scene(80, clear), 1) && q.frame(scene(120, clear), 3) && q.finish());
        }
        CHECK(load(at).empty());
        zip::Archive a;
        CHECK(a.open(copy) && a.list().size() == 4);
        for (size_t i = 0; i < 4; ++i) {
            Bytes z; png::Image img;
            CHECK(a.list()[i].name == "frame_000" + std::to_string(i + 1) + ".png" && a.read(a.list()[i], &z) && png::decode(z.data(), z.size(), &img) && img.rgba == scene(i ? 120 : 80, clear));
        }
    }
    {  // parar a meio não deixa nada; onde não se pode escrever, diz-se
        { stills::Gif g(mark + "x.gif", false, [] { return true; }); CHECK(g.start(8, 8, 24) && g.frame(Bytes(256, 9), 1)); }
        CHECK(load(mark + "x.gif").empty());
        zip::Writer z; CHECK(!z.open("/nao/existe/x.zip"));
        stills::Gif g("/nao/existe/x.gif", false, [] { return true; }); CHECK(!g.start(8, 8, 24));
    }
    if (argc < 2) for (const char* x : {"a.gif", "b.gif", "c.gif", "d.gif", "f.zip"}) std::remove((mark + x).c_str());
    std::puts("studio_stills_test OK");
}
