// O texto do editor de vídeo: os estilos, o degradê, o contorno, a sombra, o brilho, a placa, o arranjo das linhas e o arco; e que nada disso muda
// os textos que já havia. Com <letras.ttf> <pasta> guarda uma imagem com todos os estilos.
#include <cstdio>
#include <fstream>
#include <string>

#include "studio_film.hpp"
#include "studio_text.hpp"
using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

int main(int argc, char** argv) {
    font::Font f;
    bool ready = false;
    for (const char* p : {argc > 1 ? argv[1] : "", "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf"}) if (!ready && *p) ready = f.load(p);
    if (!ready) { std::puts("studio_lettering_test: sem letras nesta máquina"); return 0; }
    text::faces().base(f);
    constexpr float FW = 1280.f, FH = 720.f;
    constexpr int W = 640, H = 360;
    const Xform half = Xform::around(0.f, 0.f, 0.5f, 0.f);
    const auto draw = [&](const std::string& s, const text::Look& l, const Xform& v) { return text::paint(s, l, -1, FW, FH, v, W, H); };
    const auto sum = [](const text::Painted& p) { size_t n = 0; for (size_t i = 3; i < p.px.size(); i += 4) n += p.px[i]; return n; };
    const auto at = [](const text::Painted& p, int x, int y) -> const uint8_t* { static const uint8_t none[4] = {0, 0, 0, 0}; return x < p.x || y < p.y || x >= p.x + p.w || y >= p.y + p.h ? none : &p.px[(static_cast<size_t>(y - p.y) * static_cast<size_t>(p.w) + static_cast<size_t>(x - p.x)) * 4]; };
    text::Look plain;
    plain.rgb = 0xFFFFFF;
    CHECK(!plain.dressed() && text::styled(plain, 0) == plain);

    // cada estilo é diferente dos outros, e pinta-se dentro do alvo com cores que não passam da transparência
    for (int i = 0; i < text::kStyleCount; ++i) {
        const text::Look l = text::styled(plain, i);
        CHECK(text::tidy(l) == l);
        for (int k = 0; k < i; ++k) CHECK(!(text::styled(plain, k) == l));
        const text::Painted p = draw("Olá", l, half);
        CHECK(p.w > 0 && p.x >= 0 && p.y >= 0 && p.x + p.w <= W && p.y + p.h <= H);
        bool sound = true;
        for (size_t q = 0; q < p.px.size(); q += 4) sound = sound && p.px[q] <= p.px[q + 3] && p.px[q + 1] <= p.px[q + 3] && p.px[q + 2] <= p.px[q + 3];
        CHECK(sound);
        CHECK(i == 0 || sum(p) >= sum(draw("Olá", plain, half)));
    }
    // o degradê vai da cor de cima à de baixo
    {
        text::Look l = plain; l.rgb = 0xFF0000; l.second = 0x0000FF;
        const text::Painted p = draw("IIII", l, half);
        const auto tone = [&](int y) { int r = 0, b = 0; for (int x = p.x; x < p.x + p.w; ++x) { const uint8_t* c = at(p, x, y); r += c[0]; b += c[2]; } return r - b; };
        CHECK(tone(p.y + 2) > 0 && tone(p.y + p.h - 3) < 0);
    }
    // a placa tapa o que tem de tapar, e a sombra cai para baixo e para a direita
    {
        text::Look l = plain; l.board = 0x00FF00; l.cover = 50;
        const text::Painted p = draw("Olá", l, half);
        const uint8_t* c = at(p, p.x + p.w / 2, p.y + 1);
        CHECK(std::abs(c[3] - 127) < 4 && c[1] > 120 && c[0] == 0);
        text::Look s = plain; s.shade = 0x000000; s.drop = 100;
        const text::Painted a = draw("Olá", plain, half), b = draw("Olá", s, half);
        CHECK(b.x + b.w > a.x + a.w + 3 && b.y + b.h > a.y + a.h + 3);
        // cortada pela beira do alvo, continua igual ao que se via
        const Xform moved = Xform::shift(-200.f, 0.f).after(half);
        const text::Painted cut = draw("Olá, tudo bem?", s, moved), whole = draw("Olá, tudo bem?", s, half);
        int far = 0;
        for (int y = 0; y < H; ++y) for (int x = 0; x < W - 200; ++x) far = std::max(far, std::abs(at(cut, x, y)[3] - at(whole, x + 200, y)[3]));
        CHECK(far <= 1);
    }
    // as linhas à esquerda, ao meio e à direita; o espaço entre letras e entre linhas
    {
        const std::string s = "Uma linha comprida\nCurta";
        const auto lines = [&](const text::Look& l) { return text::arrange(s, l, FW, FH); };
        text::Look l = plain;
        const text::Lines mid = lines(l);
        l.side = 1; const text::Lines left = lines(l);
        l.side = 2; const text::Lines right = lines(l);
        CHECK(left.all[1].x == left.all[0].x && right.all[1].x > mid.all[1].x && mid.all[1].x > left.all[1].x);
        CHECK(std::fabs(right.all[1].x + right.all[1].wide - right.all[0].x - right.all[0].wide) < 0.01f);
        l = plain; l.apart = 50; CHECK(text::arrange("Abc", l, FW, FH).w > text::arrange("Abc", plain, FW, FH).w + mid.size * 0.9f);
        l = plain; l.leading = 60; CHECK(lines(l).h > mid.h + mid.size * 0.5f && lines(l).y < mid.y);
    }
    // em arco: para cima o meio fica mais alto do que as pontas, para baixo ao contrário; e a caixa apanha as letras todas
    for (const int way : {60, -60, 100}) {
        text::Look l = plain; l.arch = way;
        const text::Painted p = draw("Texto em arco", l, half);
        const text::Lines b = text::arrange("Texto em arco", l, FW, FH);
        const auto top = [&](int x0, int x1) { for (int y = p.y; y < p.y + p.h; ++y) for (int x = x0; x < x1; ++x) if (at(p, x, y)[3] > 128) return y; return H; };
        if (std::abs(way) < 100) CHECK((top(p.x, p.x + p.w / 6) > top(p.x + p.w * 5 / 12, p.x + p.w * 7 / 12)) == (way > 0));
        CHECK(static_cast<float>(p.x) >= b.x * 0.5f - 2.f && static_cast<float>(p.x + p.w) <= (b.x + b.w) * 0.5f + 2.f && static_cast<float>(p.y) >= b.y * 0.5f - 2.f && static_cast<float>(p.y + p.h) <= (b.y + b.h) * 0.5f + 2.f);
    }
    // as formas: todas diferentes, dentro da caixa, com o meio no meio; esticam-se sem estragar os cantos, e nunca levam o que é das letras
    {
        std::vector<text::Painted> seen;
        for (int k = 0; k < figure::kKinds; ++k) for (const int wide : {0, 60, -60}) {
            text::Look l = plain; l.figure = k; l.stretch = wide;
            const text::Painted p = draw("-", l, half);
            const text::Lines b = text::arrange("-", l, FW, FH);
            CHECK(p.w > 8 && p.h > 8 && static_cast<float>(p.x) >= b.x * 0.5f - b.w * 0.05f - 2.f && static_cast<float>(p.x + p.w) <= (b.x + b.w) * 0.5f + b.w * 0.05f + 2.f);
            if (wide) continue;
            for (const text::Painted& o : seen) CHECK(o.w != p.w || o.h != p.h || o.px != p.px);
            seen.push_back(p);
        }
        text::Look ring = plain; ring.figure = figure::Ring;
        CHECK(at(draw("-", ring, half), W / 2, H / 2)[3] == 0);
        ring.board = 0xFF; ring.typed = true; ring.arch = 40; ring.face = 2;
        ring = text::tidy(ring);
        CHECK(ring.board == -1 && !ring.typed && !ring.arch && !ring.face && ring.figure == figure::Ring);
        CHECK(text::styled(ring, 4).board == -1 && text::styled(ring, 4).rgb == static_cast<uint32_t>(text::kStyles[4].board));
        ring.figure = 999; ring.stretch = 50; ring = text::tidy(ring);
        CHECK(ring.figure == -1 && !ring.stretch);
    }
    // guarda-se tudo; e um texto como os de dantes grava-se como dantes
    {
        film::Film m; m.w = 1280; m.h = 720; m.lanes.resize(1);
        film::Piece p; p.id = 5; p.kind = film::Text; p.name = "Olá"; p.length = film::kRate; p.look = plain; p.look.line = true;
        CHECK(film::insert(m, 0, p));
        CHECK(film::encode(m)[0] == 3 || film::encode(m)[3] == 3);
        film::Piece* q = film::pieceOf(m, 5);
        q->look = text::styled(q->look, 6); q->look.arch = -30; q->look.side = 2; q->look.apart = 12; q->look.leading = -9;
        film::Film g;
        CHECK(film::decode(film::encode(m), &g) && film::pieceOf(g, 5)->look == q->look && film::encode(g) == film::encode(m));
        text::Look bad; bad.thick = 900; bad.arch = -4000; bad.side = 9; bad.halo = -77; bad.shade = 0x7F123456;
        bad = text::tidy(bad);
        CHECK(bad.thick == 100 && bad.arch == -100 && bad.side == 0 && bad.halo == -1 && bad.shade == 0x123456);
    }
    if (argc > 2) {  // todos os estilos numa imagem
        constexpr int CW = 300, CH = 130, COLS = 4;
        const int rows = (text::kStyleCount + 3 + COLS - 1) / COLS, w = CW * COLS, h = CH * rows;
        std::vector<uint8_t> px(static_cast<size_t>(w) * static_cast<size_t>(h) * 3);
        for (size_t i = 0; i < px.size(); i += 3) { px[i] = 92; px[i + 1] = 116; px[i + 2] = 142; }
        for (int i = 0; i < text::kStyleCount + 3; ++i) {
            text::Look l = text::styled(plain, i < text::kStyleCount ? i : i - text::kStyleCount + 6);
            if (i >= text::kStyleCount) l.arch = i == text::kStyleCount ? 45 : i == text::kStyleCount + 1 ? -45 : 20;
            const text::Painted p = text::paint(i < text::kStyleCount ? text::kStyles[i].name : "Em arco!", l, -1, 600.f, 337.f, Xform::shift((CW - 600.f) * 0.5f, (CH - 337.f) * 0.5f).after(Xform::around(300.f, 168.f, 0.8f, 0.f)), CW, CH);
            for (int y = 0; y < p.h; ++y) for (int x = 0; x < p.w; ++x) {
                const uint8_t* s = &p.px[(static_cast<size_t>(y) * static_cast<size_t>(p.w) + static_cast<size_t>(x)) * 4];
                uint8_t* d = &px[(static_cast<size_t>(i / COLS * CH + p.y + y) * static_cast<size_t>(w) + static_cast<size_t>(i % COLS * CW + p.x + x)) * 3];
                for (int c = 0; c < 3; ++c) d[c] = static_cast<uint8_t>(s[c] + d[c] * (255 - s[3]) / 255);
            }
        }
        std::ofstream o(std::string(argv[2]) + "/estilos.ppm", std::ios::binary);
        o << "P6\n" << w << " " << h << "\n255\n";
        o.write(reinterpret_cast<const char*>(px.data()), static_cast<std::streamsize>(px.size()));
    }
    if (argc > 2) {  // e todas as formas, cada uma com o seu estilo
        constexpr int C = 170, COLS = 7;
        const int w = C * COLS, h = C * 3;
        std::vector<uint8_t> px(static_cast<size_t>(w) * static_cast<size_t>(h) * 3, 110);
        for (int i = 0; i < figure::kKinds; ++i) {
            text::Look l = plain; l.figure = i; l = text::styled(l, (i * 5 + 6) % text::kStyleCount); l.figure = i;
            const text::Painted p = text::paint("-", l, -1, 600.f, 337.f, Xform::shift((C - 600.f) * 0.5f, (C - 337.f) * 0.5f), C, C);
            for (int y = 0; y < p.h; ++y) for (int x = 0; x < p.w; ++x) {
                const uint8_t* s = &p.px[(static_cast<size_t>(y) * static_cast<size_t>(p.w) + static_cast<size_t>(x)) * 4];
                uint8_t* d = &px[(static_cast<size_t>(i / COLS * C + p.y + y) * static_cast<size_t>(w) + static_cast<size_t>(i % COLS * C + p.x + x)) * 3];
                for (int c = 0; c < 3; ++c) d[c] = static_cast<uint8_t>(s[c] + d[c] * (255 - s[3]) / 255);
            }
        }
        std::ofstream o(std::string(argv[2]) + "/formas.ppm", std::ios::binary);
        o << "P6\n" << w << " " << h << "\n255\n";
        o.write(reinterpret_cast<const char*>(px.data()), static_cast<std::streamsize>(px.size()));
    }
    if (fails) std::printf("%d falhas\n", fails); else std::puts("studio_lettering_test OK");
    return fails != 0;
}
