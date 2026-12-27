// A biblioteca de pincéis da app: nome, categoria e os números que o motor usa. Nenhum pincel é uma imagem.
// Cada família tem uma função que põe os valores comuns; a linha do pincel só diz o que o distingue.
//  - tinta:   contorno da caneta natural da app (a qualidade de referência)
//  - grafite: toques calculados que depositam nos dentes do papel
//  - aparo e formas: geometria, nítida em qualquer zoom
// O traço guarda o id: um id já publicado não muda de aspeto nem desaparece.
#pragma once
#include <cstring>

#include "studio_catalog.hpp"
#include "studio_shapes.hpp"
#include "studio_tip.hpp"

namespace studio::library {

enum Category : int { PENCIL, CHARCOAL, INK, MARKER, CALLIGRAPHY, AIRBRUSH, WATERCOLOR, PAINT, TEXTURE, LINES, MANGA, NATURE, LIGHT, SKY, SHAPES, ERASER, kCategories };
inline constexpr const char* kCategoryNames[kCategories] = {"Lápis", "Carvão e giz", "Tinta", "Marcador", "Caligrafia", "Aerógrafo", "Aquarela", "Óleo e acrílica",
                                                            "Texturas", "Linhas", "Mangá", "Natureza", "Luz e neon", "Céu e clima", "Formas", "Borracha"};

struct Brush {
    const char* name;
    Category category;
    catalog::Preset preset;
};

/** Papéis (studio_grain.hpp). */
enum Paper : int { OLD_PAPER, CANVAS, WOOD, STONE, CLOUDS, LEATHER, SAND, GRUNGE, METAL, CONCRETE, SHEET, ROUGH, WEAVE, MIST };

namespace make {

constexpr Brush base(Category c, const char* id, const char* name, float size) {
    Brush b{name, c, {}};
    b.preset.id = id;
    b.preset.kind = c == ERASER ? 1 : 0;
    b.preset.lines = 1;
    b.preset.hardness = 1.f;
    b.preset.size = size;
    b.preset.opacity = 1.f;
    b.preset.proc = -1;
    return b;
}
/** Tinta: [taper] 0 = pontas redondas; [speed] 0..1 = quanto a mão rápida afina. */
constexpr Brush pen(Category c, const char* id, const char* name, float size, float taper, float speed, float opacity = 1.f, float hardness = 1.f) {
    Brush b = base(c, id, name, size);
    b.preset.taper = taper;
    b.preset.hardness = hardness;
    b.preset.opacity = opacity;
    b.preset.tip.mode = tip::PEN;
    b.preset.tip.speed = speed;
    return b;
}
/** Toques: [density] 0..1, papel [paper] com força [grain]. */
constexpr Brush dabs(Category c, const char* id, const char* name, float size, float hardness, float density, float grain = 0.f, int paper = SHEET, float opacity = 1.f) {
    Brush b = base(c, id, name, size);
    b.preset.hardness = hardness;
    b.preset.opacity = opacity;
    b.preset.grain = grain;
    b.preset.texture = paper;
    b.preset.tip.mode = tip::DABS;
    b.preset.tip.density = density;
    return b;
}
/** Lápis: grafite nos dentes do papel, pontas que esbatem e afinam, mão ligeiramente irregular. */
constexpr Brush pencil(Category c, const char* id, const char* name, float size, float hardness, float density, float grain, int paper = SHEET) {
    Brush b = dabs(c, id, name, size, hardness, density, grain, paper);
    b.preset.tip.sizeJitter = 0.1f;
    b.preset.tip.alphaJitter = 0.25f;
    b.preset.tip.scatter = 0.08f;
    b.preset.tip.fade = 2.5f;
    b.preset.tip.taper = 2.f;
    return b;
}
/** A mesma ponta, achatada e a um ângulo (ou a virar com o traço). */
constexpr Brush flat(Brush b, float round, float angle, bool follow = false, bool square = false) {
    b.preset.tip.round = round;
    b.preset.tip.angle = angle;
    b.preset.tip.follow = follow;
    b.preset.tip.square = square;
    if (follow) b.preset.tip.spacing = round < 0.4f ? round * 0.35f : 0.08f;
    return b;
}
constexpr Brush wet(Brush b, float amount, float jitter = 0.15f) {
    b.preset.tip.wet = amount;
    b.preset.tip.sizeJitter = jitter;
    b.preset.tip.scatter = jitter * 0.8f;
    b.preset.tip.spacing = 0.07f;
    return b;
}
/** Cerdas através do traço: [gaps] falhas, [dry] tinta que acaba. */
constexpr Brush bristle(Category c, const char* id, const char* name, float size, float round, float gaps, float dry, float density, float grain, int paper = WEAVE, bool square = false) {
    Brush b = flat(dabs(c, id, name, size, 1.f, density, grain, paper), round, 0.f, true, square);
    b.preset.tip.bristle = gaps;
    b.preset.tip.dry = dry;
    b.preset.tip.taper = 0.35f;
    b.preset.tip.spacing = round * 0.12f;
    return b;
}
/** Spray: [count] pontos de tamanho [dot] por posição, num disco. */
constexpr Brush spray(Category c, const char* id, const char* name, float size, int count, float dot, float spread, float spacing, float sizeJitter = 0.6f, float alphaJitter = 0.3f, float opacity = 1.f) {
    Brush b = dabs(c, id, name, size, 1.f, 0.97f, 0.f, SHEET, opacity);
    b.preset.tip.count = count;
    b.preset.tip.dot = dot;
    b.preset.tip.scatter = spread;
    b.preset.tip.spacing = spacing;
    b.preset.tip.sizeJitter = sizeJitter;
    b.preset.tip.alphaJitter = alphaJitter;
    return b;
}
constexpr Brush nib(Category c, const char* id, const char* name, float size, float round, float angle, bool square, float taper = 0.f, float opacity = 1.f, bool follow = false) {
    Brush b = base(c, id, name, size);
    b.preset.opacity = opacity;
    b.preset.taper = taper;
    b.preset.tip.mode = tip::SHAPES;
    b.preset.tip.shape = shapes::NIB;
    b.preset.tip.round = round;
    b.preset.tip.angle = angle;
    b.preset.tip.square = square;
    b.preset.tip.follow = follow;
    return b;
}
constexpr Brush line(Category c, const char* id, const char* name, float size, int shape) {
    Brush b = base(c, id, name, size);
    b.preset.tip.mode = tip::SHAPES;
    b.preset.tip.shape = shape;
    return b;
}
/** Com volume: sombra e luz tiradas da cor escolhida. */
constexpr Brush solid(Brush b) { b.preset.tip.dye = tone::VOLUME; return b; }
/** Nuvem: [density] do aerógrafo, [fleece] e [edge] da beira, [relief] a sombra das dobras. */
constexpr Brush cloud(const char* id, const char* name, float size, float density, float fleece, float edge, float relief, int count = 4, float dot = 1.f) {
    Brush b = dabs(SKY, id, name, size, 0.f, density);
    b.preset.tip.path = tip::BILLOW;
    b.preset.tip.dye = tone::VOLUME;
    b.preset.tip.count = count;
    b.preset.tip.dot = dot;
    b.preset.tip.relief = relief;
    b.preset.tip.fleece = fleece;
    b.preset.tip.edge = edge;
    b.preset.tip.alphaJitter = 0.5f;
    b.preset.tip.spacing = 0.09f;
    return b;
}
/** A Lua verdadeira: a cor muda, o desenho não. */
constexpr Brush moon(const char* id, const char* name, float size) {
    Brush b = dabs(SKY, id, name, size, 1.f, 0.997f);
    b.preset.tip.path = tip::MOON;
    b.preset.tip.dye = tone::STONE;
    b.preset.tip.spacing = 1.5f;
    return b;
}
/** Folha de fumo em fios: [angle] graus da folha, [twist] quanto ela roda pelo caminho (radianos). */
constexpr Brush silk(const char* id, const char* name, float size, float density, float angle, float twist) {
    Brush b = dabs(SKY, id, name, size, 1.f, density);
    b.preset.tip.path = tip::SILK;
    b.preset.tip.round = 0.02f;
    b.preset.tip.angle = angle;
    b.preset.tip.scatter = twist;
    b.preset.tip.fade = 0.4f;
    return b;
}
/** Fogo: [tall] altura das línguas, [wisp] turbulência miúda, [sparks] fagulhas, [round] < 1 = fios compridos. */
constexpr Brush fire(const char* id, const char* name, float size, int dye, float tall, float wisp, float sparks, float round, float density) {
    Brush b = dabs(LIGHT, id, name, size, 0.f, density);
    b.preset.tip.path = tip::FLAMES;
    b.preset.tip.dye = dye;
    b.preset.tip.dot = tall;
    b.preset.tip.scatter = wisp;
    b.preset.tip.sizeJitter = sparks;
    b.preset.tip.round = round;
    b.preset.tip.spacing = 0.045f;
    return b;
}
/** Formas espalhadas: distância, afastamento, variação de tamanho, rotação livre (graus), quantas por posição. */
constexpr Brush stamp(Category c, const char* id, const char* name, float size, int shape, float spacing, float scatter = 0.f, float sizeJitter = 0.f, float turn = 0.f, int count = 1, bool follow = false) {
    Brush b = line(c, id, name, size, shape);
    b.preset.tip.spacing = spacing;
    b.preset.tip.scatter = scatter;
    b.preset.tip.sizeJitter = sizeJitter;
    b.preset.tip.turn = turn;
    b.preset.tip.count = count;
    b.preset.tip.follow = follow;
    return b;
}
/** Pontos de beira macia que se somam aos poucos (nuvens, fumo). */
constexpr Brush fluffy(Brush b, float hardness, float density) { b.preset.hardness = hardness; b.preset.tip.density = density; return b; }
/** Luz: miolo branco e halo da cor escolhida. [core] 0..1 = largura do miolo; [path] = caminho dos fios (tip::Path). */
constexpr Brush light(const char* id, const char* name, float size, float core, float density = 0.985f, int path = tip::LINE) {
    Brush b = dabs(LIGHT, id, name, size, 0.f, density);
    b.preset.tip.spacing = 0.06f;
    b.preset.tip.glow = core;
    b.preset.tip.path = path;
    return b;
}
constexpr Brush lit(Brush b, float core) { b.preset.hardness = 0.f; b.preset.tip.density = 0.985f; b.preset.tip.glow = core; return b; }
/** Discos de beira mais acesa do que o meio. */
constexpr Brush rim(Brush b, float amount) { b.preset.tip.wet = amount; return b; }
constexpr Brush ends(Brush b, float taper, float fade = 0.f) { b.preset.tip.taper = taper; b.preset.tip.fade = fade; return b; }
constexpr Brush spaced(Brush b, float spacing, float sizeJitter = 0.f, float alphaJitter = 0.f) { b.preset.tip.spacing = spacing; b.preset.tip.sizeJitter = sizeJitter; b.preset.tip.alphaJitter = alphaJitter; return b; }
constexpr Brush leaned(Brush b, float angle) { b.preset.tip.angle = angle; return b; }
constexpr Brush soft(Brush b, float opacity) { b.preset.opacity = opacity; return b; }

}  // namespace make

inline constexpr Brush kBrushes[] = {
    // ---- Lápis
    make::pencil(PENCIL, "lapis.hb", "Lápis HB", 4.5f, 0.75f, 0.78f, 0.5f),
    make::pencil(PENCIL, "lapis.2h", "Lápis 2H", 3.f, 0.85f, 0.55f, 0.4f),
    make::pencil(PENCIL, "lapis.6h", "Lápis 6H", 2.5f, 0.9f, 0.4f, 0.35f),
    make::pencil(PENCIL, "lapis.9h", "Lápis 9H", 2.f, 0.95f, 0.32f, 0.3f),
    make::pencil(PENCIL, "lapis.2b", "Lápis 2B", 6.f, 0.65f, 0.86f, 0.55f),
    make::pencil(PENCIL, "lapis.4b", "Lápis 4B", 9.f, 0.6f, 0.9f, 0.65f),
    make::pencil(PENCIL, "lapis.6b", "Lápis 6B", 12.f, 0.5f, 0.93f, 0.75f),
    make::pencil(PENCIL, "lapis.8b", "Lápis 8B", 17.f, 0.45f, 0.96f, 0.8f),
    make::pencil(PENCIL, "lapis.lapiseira", "Lapiseira", 2.2f, 0.95f, 0.85f, 0.35f),
    make::pencil(PENCIL, "lapis.esboco", "Lápis de esboço", 5.f, 0.6f, 0.72f, 0.55f),
    make::pencil(PENCIL, "lapis.azul", "Lápis de animação", 6.f, 0.7f, 0.6f, 0.45f),
    make::flat(make::pencil(PENCIL, "lapis.deitado", "Lápis deitado", 34.f, 0.5f, 0.8f, 0.9f), 0.3f, 25.f),
    make::flat(make::pencil(PENCIL, "lapis.carpinteiro", "Lápis de carpinteiro", 14.f, 0.8f, 0.88f, 0.6f), 0.3f, 40.f, false, true),
    make::pencil(PENCIL, "lapis.cor", "Lápis de cor", 7.f, 0.65f, 0.86f, 0.7f),
    make::pencil(PENCIL, "lapis.cor-cera", "Lápis de cor macio", 11.f, 0.55f, 0.85f, 0.7f),
    make::pencil(PENCIL, "lapis.aquarelavel", "Lápis aquarelável", 10.f, 0.35f, 0.7f, 0.5f),
    make::pencil(PENCIL, "lapis.grafite", "Bastão de grafite", 22.f, 0.55f, 0.8f, 0.95f),
    make::pencil(PENCIL, "lapis.aspero", "Lápis áspero", 10.f, 0.6f, 0.86f, 1.f),

    // ---- Carvão e giz
    make::pencil(CHARCOAL, "carvao.vinha", "Carvão de vinha", 20.f, 0.4f, 0.84f, 0.9f),
    make::pencil(CHARCOAL, "carvao.comprimido", "Carvão comprimido", 16.f, 0.65f, 0.95f, 0.8f),
    make::pencil(CHARCOAL, "carvao.lapis", "Lápis carvão", 7.f, 0.6f, 0.96f, 0.7f),
    make::flat(make::pencil(CHARCOAL, "carvao.deitado", "Carvão deitado", 46.f, 0.7f, 0.85f, 0.95f), 0.32f, 20.f, false, true),
    make::pencil(CHARCOAL, "carvao.po", "Pó de carvão", 48.f, 0.f, 0.72f, 0.7f),
    make::flat(make::pencil(CHARCOAL, "giz.bastao", "Giz", 18.f, 0.9f, 0.94f, 0.85f, ROUGH), 0.7f, 30.f, false, true),
    make::pencil(CHARCOAL, "giz.lousa", "Giz de lousa", 12.f, 0.85f, 0.9f, 0.9f),
    make::flat(make::pencil(CHARCOAL, "giz.conte", "Conté sanguínea", 14.f, 0.85f, 0.85f, 0.85f), 0.5f, 35.f, false, true),
    make::pencil(CHARCOAL, "giz.cera", "Giz de cera", 14.f, 0.8f, 0.8f, 1.f),
    make::pencil(CHARCOAL, "pastel.seco", "Pastel seco macio", 32.f, 0.35f, 0.94f, 0.7f),
    make::flat(make::pencil(CHARCOAL, "pastel.duro", "Pastel seco duro", 16.f, 0.9f, 0.88f, 0.8f), 0.4f, 30.f, false, true),
    make::pencil(CHARCOAL, "pastel.oleo", "Pastel oleoso", 20.f, 0.8f, 0.99f, 0.6f, ROUGH),

    // ---- Tinta
    make::pen(INK, "tinta.tecnica", "Caneta técnica", 3.f, 0.f, 0.f),
    make::pen(INK, "tinta.fina", "Fineliner", 2.f, 0.15f, 0.05f),
    make::pen(INK, "tinta.gpen", "Pena G", 7.f, 0.9f, 0.45f),
    make::pen(INK, "tinta.maru", "Pena maru", 3.5f, 0.9f, 0.35f),
    make::pen(INK, "tinta.mapa", "Pena de mapa", 2.5f, 1.f, 0.3f),
    make::pen(INK, "tinta.pincel", "Pincel de tinta", 15.f, 1.f, 0.6f),
    make::pen(INK, "tinta.pincel-fino", "Pincel fino", 8.f, 1.f, 0.55f),
    make::pen(INK, "tinta.tinteiro", "Caneta-tinteiro", 5.f, 0.4f, 0.25f),
    make::pen(INK, "tinta.gel", "Caneta de gel", 4.f, 0.1f, 0.05f),
    make::pen(INK, "tinta.pena", "Pena de molhar", 6.f, 0.8f, 0.5f),
    make::pen(INK, "tinta.contorno", "Contorno afinado", 9.f, 1.f, 0.2f),
    make::pen(INK, "tinta.pesada", "Contorno grosso", 14.f, 0.5f, 0.15f),
    make::pencil(INK, "tinta.esferografica", "Esferográfica", 2.8f, 0.9f, 0.88f, 0.25f),
    make::bristle(INK, "tinta.sumie", "Sumi-ê", 24.f, 0.6f, 0.3f, 0.75f, 0.99f, 0.25f, SHEET),
    make::bristle(INK, "tinta.seco", "Pincel seco de nanquim", 22.f, 0.4f, 0.7f, 0.6f, 0.98f, 0.35f, SHEET),
    make::pencil(INK, "tinta.papel", "Tinta em papel áspero", 8.f, 0.95f, 0.99f, 0.7f),
    make::soft(make::wet(make::dabs(INK, "tinta.aguada", "Aguada de nanquim", 34.f, 0.4f, 0.97f, 0.4f), 0.8f), 0.6f),

    // ---- Marcador
    make::pen(MARKER, "marcador.redondo", "Marcador", 16.f, 0.f, 0.f, 0.88f),
    make::nib(MARKER, "marcador.chanfrado", "Marcador chanfrado", 22.f, 0.32f, 40.f, true, 0.f, 0.9f),
    make::nib(MARKER, "marcador.texto", "Marca-texto", 26.f, 0.4f, 90.f, true, 0.f, 0.45f),
    make::pen(MARKER, "marcador.alcool", "Marcador a álcool", 24.f, 0.f, 0.f, 0.55f, 0.85f),
    make::pen(MARKER, "marcador.pincel", "Marcador pincel", 12.f, 0.9f, 0.35f, 0.9f),
    make::pen(MARKER, "marcador.feltro", "Caneta de feltro", 6.f, 0.1f, 0.05f, 0.95f),
    make::pen(MARKER, "marcador.opaco", "Marcador de tinta opaca", 11.f, 0.f, 0.f),
    make::pencil(MARKER, "marcador.giz", "Marcador de giz líquido", 12.f, 0.95f, 0.96f, 0.6f),
    make::bristle(MARKER, "marcador.gasto", "Marcador gasto", 24.f, 0.3f, 0.55f, 0.45f, 0.97f, 0.3f, SHEET, true),

    // ---- Caligrafia
    make::nib(CALLIGRAPHY, "caligrafia.chata", "Pena chata", 22.f, 0.14f, 40.f, true),
    make::nib(CALLIGRAPHY, "caligrafia.gotica", "Pena gótica", 28.f, 0.2f, 45.f, true),
    make::nib(CALLIGRAPHY, "caligrafia.fina", "Pena italiana", 11.f, 0.18f, 35.f, true),
    make::nib(CALLIGRAPHY, "caligrafia.oval", "Pena oval", 14.f, 0.4f, 35.f, false, 0.4f),
    make::nib(CALLIGRAPHY, "caligrafia.cobre", "Copperplate", 10.f, 0.16f, 55.f, false, 0.6f),
    make::nib(CALLIGRAPHY, "caligrafia.fita", "Fita", 34.f, 0.03f, 45.f, true),
    make::nib(CALLIGRAPHY, "caligrafia.letreiro", "Pincel de letreiro", 30.f, 0.3f, 25.f, true, 0.25f),
    make::bristle(CALLIGRAPHY, "caligrafia.cana", "Cana", 14.f, 0.35f, 0.35f, 0.4f, 0.98f, 0.3f, SHEET, true),
    make::line(CALLIGRAPHY, "caligrafia.pauta", "Pena de cinco linhas", 26.f, shapes::COMB),

    // ---- Aerógrafo
    make::dabs(AIRBRUSH, "aero.suave", "Aerógrafo suave", 70.f, 0.f, 0.6f),
    make::dabs(AIRBRUSH, "aero.medio", "Aerógrafo médio", 50.f, 0.4f, 0.75f),
    make::dabs(AIRBRUSH, "aero.definido", "Aerógrafo definido", 34.f, 0.75f, 0.92f),
    make::dabs(AIRBRUSH, "aero.nevoa", "Névoa", 130.f, 0.f, 0.3f),
    make::dabs(AIRBRUSH, "aero.papel", "Aerógrafo no papel", 56.f, 0.1f, 0.62f, 0.8f),
    make::dabs(AIRBRUSH, "aero.nuvem", "Aerógrafo nublado", 90.f, 0.f, 0.75f, 0.8f, MIST),
    make::dabs(AIRBRUSH, "aero.brilho", "Brilho suave", 44.f, 0.05f, 0.9f),
    make::spray(AIRBRUSH, "aero.graos", "Spray granulado", 60.f, 26, 0.035f, 1.f, 0.14f),
    make::spray(AIRBRUSH, "aero.lata", "Lata de spray", 48.f, 60, 0.05f, 0.85f, 0.12f, 0.7f),
    make::spray(AIRBRUSH, "aero.pontos", "Spray pontilhado", 50.f, 8, 0.08f, 1.f, 0.3f, 0.5f, 0.f),
    make::spray(AIRBRUSH, "aero.poeira", "Poeira", 70.f, 14, 0.022f, 1.1f, 0.2f, 0.7f, 0.6f),
    make::spray(AIRBRUSH, "aero.respingo", "Respingos", 60.f, 5, 0.16f, 1.2f, 0.45f, 0.88f, 0.f),
    make::spray(AIRBRUSH, "aero.grossos", "Respingo grosso", 80.f, 3, 0.3f, 1.2f, 0.7f, 0.85f, 0.f),

    // ---- Aquarela
    make::soft(make::wet(make::dabs(WATERCOLOR, "aquarela.redondo", "Aquarela redonda", 34.f, 0.45f, 0.97f, 0.35f), 0.85f), 0.65f),
    make::soft(make::wet(make::dabs(WATERCOLOR, "aquarela.lavado", "Lavado plano", 90.f, 0.6f, 0.97f, 0.3f), 0.55f, 0.08f), 0.5f),
    make::soft(make::wet(make::dabs(WATERCOLOR, "aquarela.umido", "Úmido sobre úmido", 60.f, 0.f, 0.9f, 0.25f), 0.45f, 0.35f), 0.6f),
    make::soft(make::wet(make::dabs(WATERCOLOR, "aquarela.seco", "Úmido sobre seco", 30.f, 0.75f, 0.99f, 0.35f), 1.f, 0.12f), 0.7f),
    make::soft(make::wet(make::dabs(WATERCOLOR, "aquarela.granulada", "Pigmento granulado", 46.f, 0.45f, 0.96f, 1.f, ROUGH), 0.7f), 0.75f),
    make::soft(make::wet(make::dabs(WATERCOLOR, "aquarela.floracao", "Floração", 56.f, 0.3f, 0.97f, 0.4f), 1.f, 0.6f), 0.6f),
    make::soft(make::wet(make::dabs(WATERCOLOR, "aquarela.veladura", "Veladura", 60.f, 0.5f, 0.95f, 0.2f), 0.4f, 0.1f), 0.28f),
    make::soft(make::wet(make::dabs(WATERCOLOR, "aquarela.detalhe", "Aquarela de detalhe", 9.f, 0.7f, 0.98f, 0.25f), 0.6f, 0.08f), 0.8f),
    make::soft(make::bristle(WATERCOLOR, "aquarela.pincel-seco", "Aquarela pincel seco", 34.f, 0.4f, 0.6f, 0.6f, 0.9f, 0.85f, SHEET), 0.7f),
    make::dabs(WATERCOLOR, "aquarela.guache", "Guache", 28.f, 0.9f, 0.99f, 0.25f),
    make::soft(make::spray(WATERCOLOR, "aquarela.pingos", "Pingos de aquarela", 60.f, 3, 0.2f, 1.3f, 0.6f, 0.85f, 0.4f), 0.65f),

    // ---- Óleo e acrílica
    make::bristle(PAINT, "oleo.chato", "Óleo: pincel chato", 40.f, 0.18f, 0.35f, 0.35f, 0.99f, 0.3f, WEAVE, true),
    make::bristle(PAINT, "oleo.redondo", "Óleo: pincel redondo", 26.f, 0.8f, 0.3f, 0.3f, 0.98f, 0.25f),
    make::bristle(PAINT, "oleo.filbert", "Óleo: filbert", 34.f, 0.4f, 0.3f, 0.3f, 0.99f, 0.25f),
    make::bristle(PAINT, "oleo.leque", "Óleo: leque", 54.f, 0.1f, 0.85f, 0.35f, 0.95f, 0.2f),
    make::bristle(PAINT, "oleo.seco", "Óleo: pincel seco", 42.f, 0.3f, 0.7f, 0.75f, 0.95f, 0.75f),
    make::bristle(PAINT, "oleo.impasto", "Óleo: impasto", 44.f, 0.35f, 0.45f, 0.1f, 1.f, 0.1f, WEAVE, true),
    make::nib(PAINT, "oleo.espatula", "Espátula", 50.f, 0.06f, 0.f, true, 0.15f, 1.f, true),
    make::bristle(PAINT, "acrilica.chata", "Acrílica: pincel chato", 38.f, 0.2f, 0.18f, 0.2f, 1.f, 0.35f, WEAVE, true),
    make::bristle(PAINT, "acrilica.aspera", "Acrílica áspera", 46.f, 0.3f, 0.5f, 0.5f, 0.97f, 0.85f, WEAVE, true),
    make::dabs(PAINT, "tinta-opaca.redonda", "Redondo macio", 36.f, 0.45f, 0.97f),
    make::dabs(PAINT, "tinta-opaca.chapada", "Tinta chapada", 40.f, 0.95f, 0.99f, 0.15f),
    make::dabs(PAINT, "oleo.veladura", "Velatura seca", 60.f, 0.3f, 0.8f, 0.9f, WEAVE),
    make::bristle(PAINT, "oleo.linhas", "Cerdas soltas", 30.f, 0.2f, 1.f, 0.2f, 0.98f, 0.f),

    // ---- Texturas
    make::dabs(TEXTURE, "textura.papel", "Papel", 70.f, 0.7f, 0.85f, 1.f, ROUGH),
    make::dabs(TEXTURE, "textura.tela", "Tela", 70.f, 0.7f, 0.85f, 1.f, CANVAS),
    make::dabs(TEXTURE, "textura.madeira", "Madeira", 70.f, 0.7f, 0.85f, 1.f, WOOD),
    make::dabs(TEXTURE, "textura.pedra", "Pedra", 70.f, 0.7f, 0.85f, 1.f, STONE),
    make::dabs(TEXTURE, "textura.nuvem", "Nuvem", 100.f, 0.2f, 0.9f, 0.9f, MIST),
    make::dabs(TEXTURE, "textura.couro", "Couro", 70.f, 0.7f, 0.85f, 1.f, LEATHER),
    make::dabs(TEXTURE, "textura.areia", "Areia", 70.f, 0.7f, 0.85f, 1.f, SAND),
    make::dabs(TEXTURE, "textura.gasto", "Parede gasta", 70.f, 0.7f, 0.85f, 1.f, GRUNGE),
    make::dabs(TEXTURE, "textura.metal", "Metal", 70.f, 0.7f, 0.85f, 1.f, METAL),
    make::dabs(TEXTURE, "textura.concreto", "Concreto", 70.f, 0.7f, 0.85f, 1.f, CONCRETE),
    make::spray(TEXTURE, "textura.esponja", "Esponja", 60.f, 16, 0.2f, 0.9f, 0.4f, 0.85f, 0.2f),
    make::spray(TEXTURE, "textura.pontilhado", "Pontilhismo", 60.f, 4, 0.1f, 1.f, 0.25f, 0.4f, 0.f),
    make::stamp(TEXTURE, "textura.rachas", "Terra rachada", 80.f, shapes::CRACK, 0.8f, 0.3f, 0.3f, 360.f),

    // ---- Linhas
    make::line(LINES, "linha.pontilhada", "Pontilhada", 5.f, shapes::DOTS),
    make::line(LINES, "linha.tracejada", "Tracejada", 4.f, shapes::DASHES),
    make::line(LINES, "linha.traco-ponto", "Traço e ponto", 4.f, shapes::DASH_DOT),
    make::line(LINES, "linha.dupla", "Dupla", 12.f, shapes::DOUBLE_LINE),
    make::line(LINES, "linha.tripla", "Tripla", 18.f, shapes::TRIPLE_LINE),
    make::line(LINES, "linha.onda", "Ondulada", 16.f, shapes::WAVE),
    make::line(LINES, "linha.ziguezague", "Ziguezague", 16.f, shapes::ZIGZAG),
    make::line(LINES, "linha.seta", "Seta", 14.f, shapes::ARROW),
    make::line(LINES, "linha.regua", "Régua", 20.f, shapes::TICKS),
    make::line(LINES, "linha.corrente", "Corrente", 22.f, shapes::CHAIN),
    make::line(LINES, "linha.corda", "Corda trançada", 24.f, shapes::BRAID),
    make::line(LINES, "linha.costura", "Costura", 8.f, shapes::STITCH),
    make::line(LINES, "linha.ponto-cruz", "Ponto cruz", 14.f, shapes::CROSS_STITCH),
    make::line(LINES, "linha.ziper", "Zíper", 24.f, shapes::ZIPPER),
    make::line(LINES, "linha.perolas", "Fio de pérolas", 16.f, shapes::PEARLS),
    make::line(LINES, "linha.farpado", "Arame farpado", 26.f, shapes::BARBED),
    make::line(LINES, "linha.renda", "Renda", 34.f, shapes::LACE),
    make::line(LINES, "linha.festao", "Festão", 20.f, shapes::SCALLOP),
    make::line(LINES, "linha.grega", "Meandro grego", 28.f, shapes::MEANDER),
    make::line(LINES, "linha.bandeirinhas", "Bandeirinhas", 34.f, shapes::FLAGS),
    make::line(LINES, "linha.luzes", "Cordão de luzes", 34.f, shapes::LIGHTS),
    make::line(LINES, "linha.trilho", "Trilho de trem", 40.f, shapes::RAIL),
    make::line(LINES, "linha.escada", "Escada", 34.f, shapes::LADDER),
    make::line(LINES, "linha.cerca", "Cerca", 50.f, shapes::FENCE),

    // ---- Mangá
    make::line(MANGA, "manga.velocidade", "Linhas de velocidade", 90.f, shapes::SPEED_LINES),
    make::line(MANGA, "manga.hachura", "Hachura", 40.f, shapes::HATCH),
    make::line(MANGA, "manga.hachura-cruzada", "Hachura cruzada", 40.f, shapes::CROSS_HATCH),
    make::stamp(MANGA, "manga.kakeami", "Kakeami", 40.f, shapes::HATCH_PATCH, 0.75f, 0.1f, 0.f, 360.f, 2),
    make::stamp(MANGA, "manga.impacto", "Impacto", 90.f, shapes::IMPACT, 1.4f, 0.f, 0.2f, 40.f),
    make::stamp(MANGA, "manga.poeira", "Nuvenzinha de poeira", 60.f, shapes::PUFF, 1.1f, 0.3f, 0.4f, 8.f),
    make::stamp(MANGA, "manga.suor", "Gotas de suor", 44.f, shapes::SWEAT, 1.3f, 0.2f, 0.2f, 30.f),
    make::stamp(MANGA, "manga.raiva", "Veia de raiva", 44.f, shapes::ANGER, 1.6f, 0.f, 0.f, 20.f),
    make::stamp(MANGA, "manga.vento", "Redemoinho", 60.f, shapes::SWIRL, 1.3f, 0.2f, 0.3f, 90.f),
    make::line(MANGA, "manga.cabelo", "Mechas de cabelo", 40.f, shapes::HAIR),
    make::line(MANGA, "manga.pelo", "Pelo curto", 40.f, shapes::FUR),

    // ---- Natureza
    make::solid(make::stamp(NATURE, "natureza.grama", "Grama", 70.f, shapes::GRASS, 0.22f, 0.3f, 0.4f, 12.f)),
    make::solid(make::stamp(NATURE, "natureza.capim", "Capim alto", 130.f, shapes::TALL_GRASS, 0.2f, 0.2f, 0.45f, 12.f)),
    make::solid(make::stamp(NATURE, "natureza.folhagem", "Folhagem", 60.f, shapes::FOLIAGE, 0.3f, 1.1f, 0.45f, 50.f, 2)),
    make::solid(make::line(NATURE, "natureza.tronco", "Tronco", 60.f, shapes::TRUNK)),
    make::solid(make::line(NATURE, "natureza.madeira", "Madeira com veios", 60.f, shapes::WOOD_GRAIN)),
    make::solid(make::stamp(NATURE, "natureza.campo", "Campo florido", 70.f, shapes::MEADOW, 0.45f, 0.3f, 0.35f, 8.f)),
    make::solid(make::stamp(NATURE, "natureza.juncos", "Juncos", 110.f, shapes::REEDS, 0.45f, 0.2f, 0.3f, 8.f)),
    make::solid(make::stamp(NATURE, "natureza.trigo", "Trigo", 110.f, shapes::WHEAT, 0.2f, 0.25f, 0.3f, 16.f)),
    make::solid(make::stamp(NATURE, "natureza.folhas", "Folhas", 40.f, shapes::LEAF, 0.6f, 0.9f, 0.4f, 360.f)),
    make::stamp(NATURE, "natureza.folhas-linha", "Folhas em contorno", 44.f, shapes::LEAF_OUTLINE, 0.7f, 0.9f, 0.35f, 360.f),
    make::solid(make::stamp(NATURE, "natureza.bordo", "Folhas de bordo", 50.f, shapes::MAPLE, 0.8f, 0.9f, 0.45f, 360.f)),
    make::solid(make::stamp(NATURE, "natureza.ginkgo", "Folhas de ginkgo", 44.f, shapes::GINKGO, 0.8f, 0.9f, 0.4f, 360.f)),
    make::solid(make::stamp(NATURE, "natureza.trevo", "Trevos", 34.f, shapes::CLOVER, 0.8f, 1.f, 0.35f, 90.f)),
    make::solid(make::stamp(NATURE, "natureza.galho", "Galho de folhas", 100.f, shapes::BRANCH, 0.9f, 0.f, 0.15f, 24.f, 1, true)),
    make::solid(make::stamp(NATURE, "natureza.samambaia", "Samambaia", 100.f, shapes::FERN, 0.55f, 0.2f, 0.35f, 90.f)),
    make::stamp(NATURE, "natureza.pinho", "Agulhas de pinho", 60.f, shapes::PINE_NEEDLES, 0.5f, 0.2f, 0.3f, 60.f, 1, true),
    make::solid(make::stamp(NATURE, "natureza.palma", "Folha de palmeira", 110.f, shapes::PALM_LEAF, 0.7f, 0.2f, 0.3f, 80.f)),
    make::solid(make::line(NATURE, "natureza.copa", "Copa à mão", 34.f, shapes::LEAF_EDGE)),
    make::line(NATURE, "natureza.agua", "Água à mão", 60.f, shapes::WATER_LINES),
    make::solid(make::line(NATURE, "natureza.trepadeira", "Trepadeira", 44.f, shapes::VINE)),
    make::solid(make::line(NATURE, "natureza.bambu", "Bambu", 22.f, shapes::BAMBOO)),
    make::solid(make::stamp(NATURE, "natureza.sakura", "Flor de cerejeira", 40.f, shapes::SAKURA, 0.9f, 0.9f, 0.45f, 360.f)),
    make::solid(make::stamp(NATURE, "natureza.petalas", "Chuva de pétalas", 18.f, shapes::PETAL, 1.2f, 4.f, 0.5f, 360.f)),
    make::stamp(NATURE, "natureza.margarida", "Margaridas", 38.f, shapes::DAISY, 0.95f, 0.8f, 0.4f, 360.f),
    make::stamp(NATURE, "natureza.rosa", "Rosas", 44.f, shapes::ROSE, 0.95f, 0.5f, 0.3f, 360.f),
    make::solid(make::stamp(NATURE, "natureza.tulipa", "Tulipas", 80.f, shapes::TULIP, 0.5f, 0.25f, 0.25f, 12.f)),
    make::stamp(NATURE, "natureza.dente-de-leao", "Sementes ao vento", 30.f, shapes::DANDELION, 1.4f, 3.f, 0.45f, 70.f),
    make::solid(make::stamp(NATURE, "natureza.arbusto", "Arbusto", 90.f, shapes::BUSH, 0.5f, 0.1f, 0.3f, 6.f)),
    make::solid(make::stamp(NATURE, "natureza.arvore", "Árvore folhosa", 170.f, shapes::TREE, 0.75f, 0.1f, 0.25f, 4.f)),
    make::solid(make::stamp(NATURE, "natureza.pinheiro", "Pinheiro", 170.f, shapes::PINE, 0.6f, 0.1f, 0.35f, 2.f)),
    make::solid(make::stamp(NATURE, "natureza.seca", "Árvore seca", 170.f, shapes::BARE_TREE, 0.8f, 0.1f, 0.25f, 5.f)),
    make::solid(make::stamp(NATURE, "natureza.palmeira", "Palmeira", 170.f, shapes::PALM, 0.7f, 0.1f, 0.25f, 6.f)),
    make::solid(make::stamp(NATURE, "natureza.cacto", "Cacto", 110.f, shapes::CACTUS, 0.9f, 0.1f, 0.35f, 4.f)),
    make::stamp(NATURE, "natureza.cogumelo", "Cogumelos", 50.f, shapes::MUSHROOM, 0.8f, 0.2f, 0.5f, 16.f),
    make::stamp(NATURE, "natureza.pedras", "Rochas", 60.f, shapes::ROCK, 0.85f, 0.2f, 0.45f, 0.f),
    make::stamp(NATURE, "natureza.seixos", "Seixos", 60.f, shapes::PEBBLES, 0.8f, 0.4f, 0.2f, 360.f),
    make::stamp(NATURE, "natureza.borboleta", "Borboletas", 50.f, shapes::BUTTERFLY, 1.4f, 1.2f, 0.4f, 100.f),
    make::stamp(NATURE, "natureza.passaros", "Pássaros", 40.f, shapes::BIRD, 1.2f, 2.f, 0.5f, 30.f),
    make::stamp(NATURE, "natureza.pena", "Penas", 70.f, shapes::FEATHER, 1.f, 0.6f, 0.3f, 360.f),
    make::stamp(NATURE, "natureza.pegadas", "Pegadas", 34.f, shapes::PAW, 1.3f, 0.6f, 0.05f, 24.f, 1, true),
    make::stamp(NATURE, "natureza.peixes", "Cardume", 34.f, shapes::FISH, 1.1f, 2.f, 0.4f, 24.f),

    // ---- Luz e neon
    make::light("luz.neon", "Neon", 34.f, 0.55f),
    make::light("luz.neon-fino", "Neon fino", 20.f, 0.6f),
    make::light("luz.neon-largo", "Letreiro neon", 60.f, 0.75f),
    make::light("luz.sabre", "Sabre de luz", 46.f, 1.f),
    make::light("luz.laser", "Laser", 14.f, 0.7f),
    make::ends(make::light("luz.rastro", "Rastro de luz", 34.f, 0.5f), 7.f),
    make::light("luz.raio", "Raio elétrico", 60.f, 0.5f, 0.985f, tip::BOLT),
    make::light("luz.raio-ramos", "Raio ramificado", 60.f, 0.5f, 0.985f, tip::FORKED),
    make::light("luz.arco", "Arco elétrico", 44.f, 0.5f, 0.985f, tip::ARC),
    make::light("luz.cintilar", "Brilho em estrela", 90.f, 0.6f, 0.985f, tip::GLINT),
    make::spaced(make::light("luz.lampadas", "Fio de lâmpadas", 30.f, 0.7f), 1.15f, 0.12f),
    make::lit(make::spray(LIGHT, "luz.vagalumes", "Vaga-lumes", 130.f, 1, 0.3f, 1.2f, 0.28f, 0.7f, 0.f), 0.5f),
    make::lit(make::spray(LIGHT, "luz.glitter", "Purpurina", 80.f, 5, 0.07f, 1.f, 0.14f, 0.8f, 0.f), 0.9f),
    make::rim(make::fluffy(make::spray(LIGHT, "luz.bokeh", "Bokeh", 150.f, 1, 0.42f, 1.1f, 0.3f, 0.6f, 0.6f, 0.8f), 0.95f, 0.5f), 0.55f),
    make::fire("luz.fogo", "Fogo", 110.f, tone::FIRE, 1.f, 1.2f, 0.7f, 0.42f, 0.3f),
    make::fire("luz.labareda", "Labareda", 130.f, tone::FIRE, 1.7f, 2.2f, 1.f, 0.24f, 0.3f),
    make::fire("luz.brasa", "Fogo baixo", 70.f, tone::FIRE, 0.6f, 0.9f, 0.5f, 0.6f, 0.4f),
    make::fire("luz.fogo-anime", "Fogo de anime", 120.f, tone::CEL, 1.9f, 0.9f, 1.f, 0.6f, 0.2f),
    make::dabs(LIGHT, "luz.halo", "Halo suave", 120.f, 0.f, 0.5f),
    make::dabs(LIGHT, "luz.brilho", "Luz forte", 70.f, 0.f, 0.95f),
    make::spaced(make::flat(make::dabs(LIGHT, "luz.feixe", "Raios de sol", 260.f, 0.f, 0.5f), 0.07f, 62.f), 0.05f, 0.35f, 0.95f),
    make::spaced(make::flat(make::dabs(LIGHT, "luz.aurora", "Aurora", 200.f, 0.f, 0.75f), 0.06f, 90.f), 0.03f, 0.45f, 0.7f),

    // ---- Céu e clima
    make::cloud("ceu.nuvens", "Nuvem cheia", 140.f, 0.3f, 0.85f, 0.6f, 0.05f),
    make::cloud("ceu.nuvem-macia", "Nuvem macia", 150.f, 0.17f, 0.75f, 1.f, 0.05f),
    make::cloud("ceu.nuvem-pintada", "Nuvem de verão", 150.f, 0.36f, 0.95f, 0.3f, 0.08f, 5),
    make::cloud("ceu.farrapos", "Farrapos de nuvem", 90.f, 0.17f, 1.f, 0.6f, 0.04f, 3, 1.2f),
    make::cloud("ceu.fumaca", "Fumaça", 150.f, 0.12f, 0.75f, 1.2f, 0.2f, 4),
    make::silk("ceu.nevoa-fios", "Névoa em fios", 220.f, 0.86f, 30.f, 0.8f),
    make::silk("ceu.fio-fumo", "Fio de fumaça", 90.f, 0.88f, 20.f, 1.3f),
    make::silk("ceu.veu", "Véu", 300.f, 0.6f, 40.f, 0.6f),
    make::moon("ceu.lua-real", "Lua cheia", 260.f),
    make::leaned(make::stamp(SKY, "ceu.chuva", "Chuva", 46.f, shapes::RAIN, 0.3f, 4.f, 0.5f, 3.f, 2), 8.f),
    make::stamp(SKY, "ceu.neve", "Flocos de neve", 26.f, shapes::SNOWFLAKE, 1.f, 3.f, 0.6f, 60.f),
    make::spray(SKY, "ceu.nevasca", "Nevasca", 130.f, 5, 0.045f, 1.1f, 0.18f, 0.7f, 0.3f),
    make::line(SKY, "ceu.raio", "Raio", 50.f, shapes::BOLT),
    make::stamp(SKY, "ceu.estrelas", "Campo de estrelas", 16.f, shapes::SPARK4, 0.9f, 7.f, 0.85f, 0.f),
    make::stamp(SKY, "ceu.brilho", "Cintilar", 44.f, shapes::SPARK8, 1.f, 1.f, 0.6f, 0.f),
    make::stamp(SKY, "ceu.gotas", "Gotas", 26.f, shapes::DROP, 1.f, 2.f, 0.5f, 10.f),
    make::stamp(SKY, "ceu.bolhas", "Bolhas", 50.f, shapes::BUBBLE, 0.7f, 1.f, 0.6f, 0.f),
    make::spray(SKY, "ceu.fagulhas", "Fagulhas", 80.f, 3, 0.05f, 1.2f, 0.25f, 0.8f, 0.4f),

    // ---- Formas
    make::stamp(SHAPES, "forma.estrela", "Estrelas", 34.f, shapes::STAR, 1.15f, 0.5f, 0.35f, 72.f),
    make::stamp(SHAPES, "forma.estrela-macia", "Estrela arredondada", 34.f, shapes::STAR_SOFT, 1.15f, 0.4f, 0.3f, 72.f),
    make::stamp(SHAPES, "forma.estrela-linha", "Estrela em contorno", 38.f, shapes::STAR_OUTLINE, 1.15f, 0.4f, 0.3f, 72.f),
    make::stamp(SHAPES, "forma.coracao", "Corações", 32.f, shapes::HEART, 1.15f, 0.6f, 0.4f, 50.f),
    make::stamp(SHAPES, "forma.coracao-linha", "Coração em contorno", 36.f, shapes::HEART_OUTLINE, 1.15f, 0.5f, 0.35f, 50.f),
    make::stamp(SHAPES, "forma.circulo", "Círculos", 24.f, shapes::DISC, 1.2f),
    make::stamp(SHAPES, "forma.quadrado", "Quadrados", 24.f, shapes::SQUARE, 1.1f),
    make::stamp(SHAPES, "forma.triangulo", "Triângulos", 26.f, shapes::TRIANGLE, 1.1f, 0.f, 0.f, 0.f, 1, true),
    make::stamp(SHAPES, "forma.hexagono", "Hexágonos", 28.f, shapes::HEXAGON, 1.05f),
    make::stamp(SHAPES, "forma.confete", "Confete", 14.f, shapes::CONFETTI, 1.f, 5.f, 0.4f, 360.f, 2),
    make::stamp(SHAPES, "forma.notas", "Notas musicais", 44.f, shapes::NOTE, 1.1f, 0.8f, 0.25f, 24.f),
    make::stamp(SHAPES, "forma.coroa", "Coroas", 46.f, shapes::CROWN, 1.3f, 0.f, 0.f, 10.f),
    make::stamp(SHAPES, "forma.engrenagem", "Engrenagens", 60.f, shapes::GEAR, 1.02f, 0.f, 0.f, 40.f),
    make::stamp(SHAPES, "forma.diamante", "Diamantes", 40.f, shapes::DIAMOND, 1.2f, 0.3f, 0.2f, 20.f),
    make::stamp(SHAPES, "forma.osso", "Ossos", 44.f, shapes::BONE, 1.2f, 0.4f, 0.2f, 180.f),
    make::stamp(SHAPES, "forma.mancha", "Manchas de tinta", 60.f, shapes::SPLAT, 1.1f, 0.6f, 0.6f, 360.f),
    make::stamp(SHAPES, "forma.teia", "Teia de aranha", 120.f, shapes::COBWEB, 1.2f, 0.f, 0.2f, 45.f),

    // ---- Borracha
    make::pen(ERASER, "borracha.dura", "Borracha dura", 24.f, 0.f, 0.f),
    make::dabs(ERASER, "borracha.macia", "Borracha macia", 44.f, 0.1f, 0.9f),
    make::pen(ERASER, "borracha.precisao", "Borracha de precisão", 6.f, 0.f, 0.f),
    make::pen(ERASER, "borracha.afilada", "Borracha afilada", 18.f, 1.f, 0.3f),
    make::nib(ERASER, "borracha.bloco", "Borracha em bloco", 34.f, 0.6f, 20.f, true),
    make::nib(ERASER, "borracha.cinzel", "Borracha cinzel", 24.f, 0.25f, 45.f, true),
    make::dabs(ERASER, "borracha.aerografo", "Borracha aerógrafo", 60.f, 0.f, 0.4f),
    make::pencil(ERASER, "borracha.lapis", "Borracha de lápis", 14.f, 0.7f, 0.8f, 0.7f),
    make::dabs(ERASER, "borracha.maleavel", "Borracha maleável", 40.f, 0.3f, 0.45f, 0.6f, ROUGH),
    make::pencil(ERASER, "borracha.giz", "Apagador de lousa", 40.f, 0.8f, 0.75f, 0.9f, CONCRETE),
    make::bristle(ERASER, "borracha.cerdas", "Borracha de cerdas", 36.f, 0.25f, 0.6f, 0.4f, 0.98f, 0.3f),
    make::spray(ERASER, "borracha.respingo", "Borracha de respingos", 60.f, 8, 0.1f, 1.f, 0.3f, 0.7f, 0.f),
    make::stamp(ERASER, "borracha.estrelas", "Borracha de estrelas", 34.f, shapes::STAR, 1.15f, 0.5f, 0.35f, 72.f),
    make::stamp(ERASER, "borracha.folhas", "Borracha de folhas", 40.f, shapes::LEAF, 0.7f, 0.8f, 0.35f, 360.f),
};
inline constexpr int kCount = static_cast<int>(sizeof(kBrushes) / sizeof(kBrushes[0]));

/** O pincel da biblioteca com este id, ou nullptr. */
inline const Brush* find(const char* id) {
    if (!id || !*id) return nullptr;
    for (const Brush& b : kBrushes)
        if (std::strcmp(b.preset.id, id) == 0) return &b;
    return nullptr;
}

/** Os números de um pincel, da biblioteca ou dos desenhos antigos. */
inline const catalog::Preset* preset(const char* id) {
    if (const Brush* b = find(id)) return &b->preset;
    return catalog::find(id);
}

}  // namespace studio::library
