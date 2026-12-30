// As camadas de uma fotografia (pôr, ordenar, esconder, duplicar, tirar), o corte no ficheiro, e o JPEG que se guarda: abre-se outra vez aqui e compara-se.
#include <cstdio>
#include <cstdlib>
#include "studio_jpeg.hpp"
#include "studio_layers.hpp"
using namespace studio;
#define OK(x) do { if (!(x)) { std::printf("falhou na linha %d: %s\n", __LINE__, #x); return 1; } } while (0)
namespace {
/** Um leitor de JPEG mínimo: só o que o nosso escreve (modo de base, três cores do mesmo tamanho). */
bool read(const std::vector<uint8_t>& f, int* W, int* H, std::vector<float>* rgb) {
    if (f.size() < 4 || f[0] != 0xFF || f[1] != 0xD8 || f[f.size() - 2] != 0xFF || f.back() != 0xD9) return false;
    float quant[2][64] = {};
    int which[3] = {0, 1, 1};
    struct Huff { int least[17] = {}, first[17] = {}, count[17] = {}; std::vector<uint8_t> symbols; } huff[4];
    size_t p = 2;
    for (;;) {
        if (p + 4 > f.size() || f[p] != 0xFF) return false;
        const int mark = f[p + 1];
        const size_t n = static_cast<size_t>(f[p + 2]) << 8 | f[p + 3], end = p + 2 + n;
        const uint8_t* d = &f[p + 4];
        const uint8_t* const last = f.data() + end;
        if (mark == 0xDB) while (d < last) { const int id = *d++; for (int i = 0; i < 64; ++i) quant[id & 1][jpeg::detail::kZig[i]] = *d++; }
        if (mark == 0xC4) while (d < last) {
            Huff& h = huff[(*d >> 4) * 2 + (*d & 1)];
            ++d;
            int code = 0, at = 0;
            for (int i = 1; i <= 16; ++i) { h.count[i] = *d++; h.least[i] = code; h.first[i] = at; code = (code + h.count[i]) << 1; at += h.count[i]; }
            h.symbols.assign(d, d + at); d += at;
        }
        if (mark == 0xC0) { *H = d[1] << 8 | d[2]; *W = d[3] << 8 | d[4]; for (int c = 0; c < 3; ++c) { if (d[7 + c * 3] != 0x11) return false; which[c] = d[8 + c * 3]; } }
        p = end;
        if (mark == 0xDA) break;
    }
    int left = 0, prev[3] = {};
    uint32_t hold = 0;
    const auto bit = [&] { if (!left) { hold = p < f.size() ? f[p++] : 0; if (hold == 0xFF) ++p; left = 8; } return static_cast<int>(hold >> --left & 1); };
    const auto bits = [&](int n) { int v = 0; for (int i = 0; i < n; ++i) v = v << 1 | bit(); return n && v < 1 << (n - 1) ? v - (1 << n) + 1 : v; };
    const auto symbol = [&](const Huff& h) { int code = 0; for (int i = 1; i <= 16; ++i) { code = code << 1 | bit(); if (code - h.least[i] < h.count[i]) return static_cast<int>(h.symbols[static_cast<size_t>(h.first[i] + code - h.least[i])]); } return -1; };
    rgb->assign(static_cast<size_t>(*W) * static_cast<size_t>(*H) * 3, 0.f);
    float wave[8][8];
    for (int x = 0; x < 8; ++x) for (int u = 0; u < 8; ++u) wave[x][u] = (u ? 0.5f : 0.35355339f) * std::cos(static_cast<float>((2 * x + 1) * u) * 0.19634954f);
    for (int by = 0; by < *H; by += 8) for (int bx = 0; bx < *W; bx += 8) {
        if (by && !bx) { if (p + 1 >= f.size() || f[p] != 0xFF || f[p + 1] != 0xD0 + (by / 8 - 1) % 8) return false; p += 2; left = 0; prev[0] = prev[1] = prev[2] = 0; }  // cada fila recomeça do zero
        float part[3][64];
        for (int c = 0; c < 3; ++c) {
            float in[64] = {};
            const int s = symbol(huff[c > 0]);
            if (s < 0) return false;
            prev[c] += bits(s);
            in[0] = static_cast<float>(prev[c]) * quant[which[c]][0];
            for (int k = 1; k < 64; ++k) {
                const int r = symbol(huff[2 + (c > 0)]);
                if (r < 0) return false;
                if (!r) break;
                k += r >> 4;
                if (k > 63) return false;
                if (r & 15) { const int z = jpeg::detail::kZig[k]; in[z] = static_cast<float>(bits(r & 15)) * quant[which[c]][z]; }
            }
            for (int y = 0; y < 8; ++y) for (int x = 0; x < 8; ++x) { float v = 0.f; for (int j = 0; j < 8; ++j) for (int i = 0; i < 8; ++i) v += in[j * 8 + i] * wave[y][j] * wave[x][i]; part[c][y * 8 + x] = v; }
        }
        for (int y = 0; y < 8 && by + y < *H; ++y) for (int x = 0; x < 8 && bx + x < *W; ++x) {
            const float Y = part[0][y * 8 + x] + 128.f, b = part[1][y * 8 + x], r = part[2][y * 8 + x];
            float* o = &(*rgb)[static_cast<size_t>((by + y) * *W + bx + x) * 3];
            o[0] = Y + 1.402f * r; o[1] = Y - 0.344136f * b - 0.714136f * r; o[2] = Y + 1.772f * b;
        }
    }
    return true;
}
film::Piece piece(int64_t id) { film::Piece p; p.id = id; p.kind = film::Picture; p.source = 1; p.length = 1000; return p; }
}  // namespace
int main() {
    namespace L = film::layers;
    // as camadas
    film::Film f;
    const auto order = [&] { std::vector<int64_t> v; for (const size_t l : L::list(f)) v.push_back(f.lanes[l].pieces.front().id); return v; };
    using V = std::vector<int64_t>;
    OK(order().empty() && L::put(f, piece(1)) && L::put(f, piece(2)) && L::put(f, piece(3)) && order() == (V{1, 2, 3}));
    OK(L::put(f, piece(4), 1) && order() == (V{1, 4, 2, 3}));
    OK(L::move(f, 1, 3) && order() == (V{4, 2, 3, 1}) && L::move(f, 1, 0) && order() == (V{1, 4, 2, 3}) && !L::move(f, 1, 0) && !L::move(f, 1, -5) && !L::move(f, 99, 2) && L::move(f, 1, 50) && order() == (V{4, 2, 3, 1}));
    OK(L::hide(f, 2) && L::hidden(f, 2) && !L::hidden(f, 3) && L::move(f, 2, 0) && L::hidden(f, 2) && order() == (V{2, 4, 3, 1}));  // vai escondida com ela
    OK(L::twice(f, 4, 9, 20.f) && order() == (V{2, 4, 9, 3, 1}) && film::pieceOf(f, 9)->base.dx == 20.f && !L::twice(f, 77, 10, 1.f));
    OK(L::remove(f, 2) && order() == (V{4, 9, 3, 1}) && !L::hidden(f, 4) && !f.lanes[0].pieces.empty() && L::remove(f, 9) && L::remove(f, 1) && L::remove(f, 3) && order() == V{4} && !L::remove(f, 3));
    OK(L::remove(f, 4) && order().empty() && L::put(f, piece(5)) && order() == V{5});
    // o corte vai e volta no ficheiro; sem ele, o filme grava-se como dantes
    {
        const auto plain = film::encode(f);
        film::Film g;
        OK(film::decode(plain, &g) && !g.cut.on);
        f.cut = {true, 300.5f, 200.25f, 400.f, 260.f, 0.3f};
        const auto with = film::encode(f);
        OK(with != plain && film::decode(with, &g) && g.cut == f.cut && film::encode(g) == with);
        for (size_t n = 0; n < with.size(); ++n) { film::Film bad; film::decode({with.begin(), with.begin() + static_cast<std::ptrdiff_t>(n)}, &bad); }  // cortado a meio não fecha a app
        // o meio do corte cai no meio do que se mostra, e os cantos batem certo
        float x, y;
        f.cut.out().apply(300.5f, 200.25f, &x, &y);
        OK(std::fabs(x - 200.f) < 0.01f && std::fabs(y - 130.f) < 0.01f);
        f.cut.out().apply(300.5f + 100.f * std::cos(0.3f), 200.25f + 100.f * std::sin(0.3f), &x, &y);
        OK(std::fabs(x - 300.f) < 0.01f && std::fabs(y - 130.f) < 0.01f);
    }
    // o JPEG: cores cheias, degradês, linhas finas e ruído, em tamanhos que não são múltiplos de 8
    std::srand(7);
    for (const auto& [w, h] : std::vector<std::pair<int, int>>{{1, 1}, {8, 8}, {17, 9}, {250, 131}}) for (const int look : {0, 1, 2, 3}) {
        std::vector<uint8_t> px(static_cast<size_t>(w * h) * 4, 255);
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) for (int c = 0; c < 3; ++c)
            px[static_cast<size_t>((y * w + x) * 4 + c)] = static_cast<uint8_t>(look == 0 ? (c == 0 ? 255 : 0) : look == 1 ? (x * (c + 1) + y * 2) * 255 / (w * 3 + h * 2) : look == 2 ? ((x + y) % 9 == 0 ? 0 : 255) : std::rand() % 256);
        int W = 0, H = 0;
        std::vector<float> got;
        const auto file = jpeg::encode(px.data(), w, h, 95);
        OK(read(file, &W, &H, &got) && W == w && H == h);
        double sum = 0;
        for (size_t i = 0; i < got.size(); ++i) sum += std::fabs(std::max(0.f, std::min(255.f, got[i])) - static_cast<float>(px[i / 3 * 4 + i % 3]));
        OK(sum / static_cast<double>(got.size()) < (look == 3 ? 6. : look == 2 ? 3. : 1.5));
        OK(jpeg::encode(px.data(), w, h, 50).size() <= file.size());
    }
    std::puts("studio_layers_test OK");
    return 0;
}
