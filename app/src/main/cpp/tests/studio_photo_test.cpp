// Teste das imagens importadas: endireitar uma fotografia, encontrar a sequência a que uma imagem pertence, e ler sem encher a memória.
#include <chrono>
#include <cstdio>
#include "../studio_media.hpp"

using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

/** O princípio de um JPEG com a marca de orientação [o], com os números na ordem [little]. */
static std::vector<uint8_t> jpeg(int o, bool little) {
    std::vector<uint8_t> t;
    const auto u16 = [&](int v) { if (little) { t.push_back(v & 255); t.push_back(v >> 8); } else { t.push_back(v >> 8); t.push_back(v & 255); } };
    const auto u32 = [&](int v) { if (little) { u16(v & 65535); u16(v >> 16); } else { u16(v >> 16); u16(v & 65535); } };
    t.push_back(little ? 'I' : 'M'); t.push_back(t[0]);
    u16(42); u32(8); u16(2);
    u16(0x010F); u16(2); u32(1); u32(0);
    u16(0x0112); u16(3); u32(1); u16(o); u16(0);
    std::vector<uint8_t> f = {0xFF, 0xD8, 0xFF, 0xE0, 0, 4, 1, 2, 0xFF, 0xE1, 0, static_cast<uint8_t>(t.size() + 8), 'E', 'x', 'i', 'f', 0, 0};
    f.insert(f.end(), t.begin(), t.end());
    f.insert(f.end(), {0xFF, 0xDA, 0, 2});
    return f;
}

struct Disk : media::Source {
    std::atomic<int> reads{0};
    bool allowed() override { return true; }
    void ask() override {}
    void refresh() override {}
    media::List list() override { return nullptr; }
    std::shared_ptr<const media::Thumb> thumb(int64_t) override { return nullptr; }
    bool news() override { return false; }
    bool read(int64_t id, std::vector<uint8_t>* f) override { ++reads; *f = {static_cast<uint8_t>(id)}; return id != 13; }
};

int main() {
    for (int o = 1; o <= 8; ++o) for (const bool little : {true, false}) CHECK(photo::turned(jpeg(o, little).data(), jpeg(o, little).size()) == o);
    CHECK(photo::turned(jpeg(9, true).data(), jpeg(9, true).size()) == 1);
    // um ficheiro cortado em qualquer sítio não rebenta
    const std::vector<uint8_t> whole = jpeg(6, true);
    for (size_t n = 0; n < whole.size(); ++n) { const std::vector<uint8_t> cut(whole.begin(), whole.begin() + static_cast<std::ptrdiff_t>(n)); const int o = photo::turned(cut.data(), n); CHECK(o == 1 || o == 6); }

    // 3 x 2:  0 1 2 / 3 4 5
    const auto turn = [](int o) {
        png::Image m;
        m.w = 3; m.h = 2;
        m.rgba.resize(24);
        for (int i = 0; i < 6; ++i) m.rgba[static_cast<size_t>(i) * 4] = static_cast<uint8_t>(i);
        photo::straighten(&m, o);
        std::string s = std::to_string(m.w) + ":";
        for (int i = 0; i < 6; ++i) s += static_cast<char>('0' + m.rgba[static_cast<size_t>(i) * 4]);
        return s;
    };
    CHECK(turn(1) == "3:012345" && turn(2) == "3:210543" && turn(3) == "3:543210" && turn(4) == "3:345012");
    CHECK(turn(5) == "2:031425" && turn(6) == "2:304152" && turn(7) == "2:524130" && turn(8) == "2:251403");

    // a sequência: só da mesma pasta, por ordem, e o número que falta segura a anterior
    const std::vector<media::Entry> all = {{1, "a_3.png", "x"}, {2, "a_1.png", "x"}, {3, "a_4.png", "x"}, {4, "a_2.png", "y"}, {5, "praia.jpg", "x"}, {6, "b_1.png", "x"}, {7, "b_2.png", "x"}};
    const auto s = media::sequenceOf(all, 3);
    CHECK(s.size() == 3 && s[0].id == 2 && s[0].hold == 2 && s[1].id == 1 && s[1].hold == 1 && s[2].id == 3);
    CHECK(media::sequenceOf(all, 5).empty() && media::sequenceOf(all, 6).empty() && media::sequenceOf(all, 99).empty());

    // lê por ordem, com poucas à espera
    photo::others() = [](const uint8_t* d, size_t, png::Image* m) { m->w = d[0]; m->h = 1; m->rgba.resize(static_cast<size_t>(d[0]) * 4); return true; };
    Disk disk;
    media::Loader l;
    std::vector<media::Loader::Want> want;
    for (int i = 1; i <= 30; ++i) want.push_back({i, 1 + i % 2});
    l.start(disk, want);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    CHECK(disk.reads <= static_cast<int>(media::Loader::kAhead) + 1);
    int n = 0;
    for (int i = 0; i < 5000 && !l.finished(); ++i) {
        media::Loaded one;
        if (!l.take(&one)) { std::this_thread::sleep_for(std::chrono::milliseconds(1)); continue; }
        ++n;
        CHECK(one.ok == (n != 13) && one.hold == 1 + n % 2 && (!one.ok || one.w == n));
    }
    CHECK(n == 30 && l.finished());
    l.start(disk, want);
    l.stop();  // a meio
    CHECK(!l.active());
    // reduzir não mistura a cor do que é transparente
    png::Image big;
    big.w = 400; big.h = 200;
    big.rgba.assign(400 * 200 * 4, 0);
    for (size_t i = 0; i < 400 * 200; i += 2) { big.rgba[i * 4] = 200; big.rgba[i * 4 + 3] = 255; }
    const png::Image less = photo::reduced(big, 100);
    CHECK(less.w == 100 && less.h == 50 && less.rgba[0] == 200 && less.rgba[1] == 0 && less.rgba[3] == 127);

    // abrir noutro fio: a última pedida, uma só vez, e a que não se abre vem vazia
    photo::others() = [](const uint8_t* d, size_t, png::Image* m) { if (d[0] == 99) return false; m->w = d[0]; m->h = 1; m->rgba.resize(static_cast<size_t>(d[0]) * 4); return true; };
    {
        photo::Opener o;
        for (int i = 1; i <= 3; ++i) o.ask({7, i}, {static_cast<uint8_t>(i)});
        o.ask({7, 2}, {2});
        o.ask({7, 50}, {99});
        png::Image m;
        for (int i = 1; i <= 3; ++i) { CHECK(o.has({7, i}) && o.wait({7, i}, 2000) && o.take({7, i}, &m) && m.w == i); CHECK(!o.take({7, i}, &m)); }
        CHECK(o.wait({7, 50}, 2000) && o.take({7, 50}, &m) && m.w == 1 && m.rgba[3] == 0);
        CHECK(!o.has({8, 1}) && o.arrivals() == 4 && !o.wait({8, 1}, 5));
        for (int i = 0; i < 20; ++i) o.put({7, 100 + i}, png::Image{});  // não enche a memória
        CHECK(!o.has({7, 100}) && o.has({7, 119}));
        for (int i = 1; i <= 30; ++i) o.ask({9, i}, {static_cast<uint8_t>(i)});
    }  // e fecha a meio do trabalho

    std::printf(fails ? "%d falhas\n" : "studio_photo_test OK\n", fails);
    return fails ? 1 : 0;
}
