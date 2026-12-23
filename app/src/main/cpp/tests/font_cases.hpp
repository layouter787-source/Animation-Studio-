// Testes do módulo de letras (studio_font.hpp), incluídos pelo teste da interface (usam o CHECK dele).
// Um TrueType mínimo construído aqui (um quadrado para 'A') e ficheiros estragados.
#pragma once

using Bytes = std::vector<uint8_t>;
static void u16(Bytes& b, uint32_t v) { b.push_back(static_cast<uint8_t>(v >> 8)); b.push_back(static_cast<uint8_t>(v)); }
static void u32(Bytes& b, uint32_t v) { u16(b, v >> 16); u16(b, v & 0xFFFF); }

static Bytes tinyFont() {
    Bytes head(54, 0), maxp, hhea(36, 0), hmtx, loca, glyf, cmap;
    head[18] = 0x03; head[19] = 0xE8;  // 1000 unidades por em; loca curta
    u32(maxp, 0x00010000); u16(maxp, 2);
    hhea[35] = 2;
    u16(hmtx, 500); u16(hmtx, 0); u16(hmtx, 800); u16(hmtx, 0);
    // glifo 1: quadrado 100..700 (um contorno, 4 pontos na curva)
    u16(glyf, 1); u16(glyf, 100); u16(glyf, 0); u16(glyf, 700); u16(glyf, 600);
    u16(glyf, 3); u16(glyf, 0);
    for (int i = 0; i < 4; ++i) glyf.push_back(1);
    for (const int d : {100, 0, 600, 0}) u16(glyf, static_cast<uint16_t>(d));
    for (const int d : {0, 600, 0, -600}) u16(glyf, static_cast<uint16_t>(d));
    u16(loca, 0); u16(loca, 0); u16(loca, static_cast<uint32_t>(glyf.size() / 2));
    u16(cmap, 0); u16(cmap, 1); u16(cmap, 3); u16(cmap, 1); u32(cmap, 12);
    u16(cmap, 4); u16(cmap, 32); u16(cmap, 0); u16(cmap, 4); u16(cmap, 4); u16(cmap, 1); u16(cmap, 0);
    u16(cmap, 65); u16(cmap, 0xFFFF); u16(cmap, 0);
    u16(cmap, 65); u16(cmap, 0xFFFF);
    u16(cmap, static_cast<uint16_t>(1 - 65)); u16(cmap, 1);
    u16(cmap, 0); u16(cmap, 0);
    const char* tags[7] = {"cmap", "glyf", "head", "hhea", "hmtx", "loca", "maxp"};
    const Bytes* tabs[7] = {&cmap, &glyf, &head, &hhea, &hmtx, &loca, &maxp};
    Bytes f;
    u32(f, 0x00010000); u16(f, 7); u16(f, 0); u16(f, 0); u16(f, 0);
    size_t off = 12 + 16 * 7;
    for (int i = 0; i < 7; ++i) {
        for (int k = 0; k < 4; ++k) f.push_back(static_cast<uint8_t>(tags[i][k]));
        u32(f, 0); u32(f, static_cast<uint32_t>(off)); u32(f, static_cast<uint32_t>(tabs[i]->size()));
        off += tabs[i]->size();
    }
    for (const Bytes* t : tabs) f.insert(f.end(), t->begin(), t->end());
    return f;
}

static void fontCases() {
    size_t i = 0;
    const std::string utf = "á…";
    CHECK(font::nextCp(utf, i) == 0xE1);
    CHECK(font::nextCp(utf, i) == 0x2026);

    font::Font f;
    CHECK(f.loadData(tinyFont()));
    CHECK(f.glyphIndex('A') == 1 && f.glyphIndex('B') == 0);
    CHECK(std::fabs(f.width("AA", 100.f) - 160.f) < 0.01f);
    std::vector<float> p;
    f.outline("A", 10.f, 90.f, 100.f, &p);
    const raster::Mask m = raster::fillNonZero(p, 200, 200);
    CHECK(!m.empty());
    int ink = 0;
    for (const uint8_t c : m.cov) ink += c;
    CHECK(std::fabs(ink / 255.f - 3600.f) < 5.f);  // quadrado de 60 x 60 píxeis

    // ficheiros cortados ou lixo: nunca rebentam
    const Bytes whole = tinyFont();
    for (size_t n = 0; n < whole.size(); n += 3) {
        font::Font g;
        g.loadData(Bytes(whole.begin(), whole.begin() + static_cast<std::ptrdiff_t>(n)));
        std::vector<float> q;
        g.outline("A", 0.f, 50.f, 50.f, &q);
    }
    font::Font none;
    CHECK(!none.load("/nao/existe.ttf") && none.width("A", 10.f) == 0.f);

}
