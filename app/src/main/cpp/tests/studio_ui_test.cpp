// Teste da interface (a do desenho original): toques nos botões mudam a sessão; a área de desenho fica livre.
// argv[1] grava uma imagem PPM; argv[2] = ficheiro de letras (TrueType).
#include <chrono>
#include <cstdio>
#include <cmath>
#include <string>
#include <thread>
#include <vector>
#include "../studio_meter.hpp"
#include "../studio_ui.hpp"

using namespace studio;
using ui::Btn;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)
#include "font_cases.hpp"

/** Um vídeo a fingir: 3 segundos a 30 por segundo. */
struct Clip : media::Reel {
    Clip() { name = "Praia"; w = 64; h = 48; for (int i = 0; i < 90; ++i) times.push_back(i * 100000 / 3); }
    bool load(size_t i, media::Loaded* o) override { if (i == 45) return false; o->file = {'C', 'R', 'U', static_cast<uint8_t>(i)}; return o->open(); }
};
/** Um telemóvel a fingir: um vídeo e 40 imagens. */
struct Phone : media::Source {
    bool ok = false, asked = false, browsed = false;
    std::shared_ptr<std::vector<media::Entry>> all = std::make_shared<std::vector<media::Entry>>();
    std::shared_ptr<media::Thumb> look = std::make_shared<media::Thumb>();
    std::vector<uint8_t> file;
    int64_t broken = -1;
    Phone() {
        for (int i = 0; i < 40; ++i) all->push_back({100 + i, "foto.jpg", 0, -1});
        all->insert(all->begin() + 4, {7, "praia.mp4", 0, 65000});
        look->w = 40; look->h = 30; look->rgba.assign(40 * 30 * 4, 180);
        for (int i = 0; i < 40 * 30; ++i) look->rgba[static_cast<size_t>(i) * 4] = static_cast<uint8_t>(i % 40 * 6);
        file = {'C', 'R', 'U'};
        photo::others() = [](const uint8_t* d, size_t n, png::Image* img) {
            if (n < 3 || d[0] != 'C') return false;
            img->w = 64; img->h = 48;
            img->rgba.assign(64 * 48 * 4, 255);
            return true;
        };
    }
    bool allowed() override { return ok; }
    void ask() override { asked = true; }
    void refresh() override {}
    // a galeria do telemóvel, quando a há
    bool device = false, waiting = false, single = false;
    std::vector<media::Entry> picks;
    bool pick(bool image) override { single = image; waiting = device; return device; }
    Choice picked(std::vector<media::Entry>* out) override { if (waiting) return Choice::Waiting; *out = picks; return Choice::Made; }
    void browse() override { browsed = true; }
    std::shared_ptr<media::Reel> video(const media::Entry& e) override { return e.id == 7 ? std::make_shared<Clip>() : nullptr; }
    media::List list() override { return ok ? all : nullptr; }
    std::shared_ptr<const media::Thumb> thumb(int64_t) override { return look; }
    bool news() override { return false; }
    bool read(int64_t id, std::vector<uint8_t>* f) override { if (id == broken) return false; *f = file; return true; }
};

static int64_t t = 1000;
static bool tapAt(ui::Ui& U, app::Session& S, float x, float y) {
    t += 500;
    const bool a = U.touch(S, app::Down, 1, x, y, t);
    const bool b = U.touch(S, app::Up, 1, x, y, t + 30);
    return a && b;
}
static bool tap(ui::Ui& U, app::Session& S, Btn b, int layer = -1, int frame = -1) {
    const ui::Box z = U.boxOf(S, b, layer, frame);
    if (z.w <= 0) return false;
    return tapAt(U, S, z.x + z.w * 0.5f, z.y + z.h * 0.5f);
}
static void drag(ui::Ui& U, app::Session& S, float x0, float y0, float x1, float y1) {
    t += 500;
    CHECK(U.touch(S, app::Down, 1, x0, y0, t));
    for (int i = 1; i <= 8; ++i) U.touch(S, app::Move, 1, x0 + (x1 - x0) * i / 8, y0 + (y1 - y0) * i / 8, t + 10 * i);
    U.touch(S, app::Up, 1, x1, y1, t + 100);
}
static void line(app::Session& S, float x0, float y0, float x1, float y1) {
    t += 500;
    S.pointer(app::Down, 1, x0, y0, 1.f, t);
    for (int i = 1; i <= 40; ++i) S.pointer(app::Move, 1, x0 + (x1 - x0) * i / 40, y0 + (y1 - y0) * i / 40 + 60 * std::sin(i * 0.16f), 1.f, t + 8 * i);
    S.pointer(app::Up, 1, x1, y1, 1.f, t + 400);
}

int main(int argc, char** argv) {
    fontCases();
    const int W = 1640, H = 720;  // o ecrã da captura original (densidade 2)
    const std::string file = "/tmp/studio_ui_test.studio";
    std::remove(file.c_str());
    app::Session S;
    CHECK(S.create(file, 1920, 1080, 12));
    CHECK(S.layerCount() == 2 && S.layer() == 1);
    S.setViewport(W, H);
    ui::Ui U;
    U.density = 2.f;
    U.layout(W, H);
    U.loadFont(argc > 2 ? argv[2] : "/system/fonts/Roboto-Regular.ttf");  // sem letras a interface funciona na mesma
    U.fit(S);

    // as medidas do desenho original, em píxeis da captura (a barra tem mais 3 dp: a pega ao lado do frame, sem o tapar)
    const ui::Box menu = U.boxOf(S, Btn::Menu), brush = U.boxOf(S, Btn::Brush), cam = U.boxOf(S, Btn::Camera);
    CHECK(std::fabs(menu.x - 582) <= 1 && std::fabs(menu.y - 16) <= 1 && menu.w == 60);
    CHECK(std::fabs(cam.x - 932) <= 1);
    CHECK(std::fabs(brush.x - 20) <= 1 && std::fabs(brush.y - 310) <= 1);

    // o centro (área de desenho) não é consumido pela interface
    CHECK(!U.touch(S, app::Down, 1, W / 2.f, H / 2.f, t));
    line(S, 300, 300, 1300, 420);
    CHECK(S.canUndo());

    CHECK(tap(U, S, Btn::Undo) && !S.canUndo() && S.canRedo());
    CHECK(tap(U, S, Btn::Redo) && S.canUndo());
    CHECK(tap(U, S, Btn::Eraser) && S.tool == app::Tool::Eraser);
    for (const Btn which : {Btn::Brush, Btn::Eraser}) {  // um toque escolhe a ferramenta; já escolhida, abre a biblioteca; dois, as configurações; segurar, a biblioteca
        const app::Tool mine = which == Btn::Brush ? app::Tool::Pen : app::Tool::Eraser;
        const ui::Box q = U.boxOf(S, which);
        const auto touch = [&](int64_t wait) { U.touch(S, app::Down, 1, q.x + q.w / 2, q.y + q.h / 2, t += wait); U.touch(S, app::Up, 1, q.x + q.w / 2, q.y + q.h / 2, t += 30); };
        CHECK(S.tool != mine);
        touch(500);
        CHECK(S.tool == mine && U.popup() == ui::Popup::None);
        touch(120);
        CHECK(U.popup() == ui::Popup::Size && U.back(S));  // de seguida: configurações, viesse de onde viesse
        touch(500);
        CHECK(U.popup() == ui::Popup::Library);
        touch(120);
        CHECK(U.popup() == ui::Popup::Size && U.back(S));
        touch(500);
        touch(500);
        CHECK(U.popup() == ui::Popup::None);  // tocar outra vez, mais tarde, fecha
        U.touch(S, app::Down, 1, q.x + 9, q.y + 9, t += 500);
        CHECK(U.tick(S, t += 500) && U.popup() == ui::Popup::Library);
        U.touch(S, app::Up, 1, q.x + 9, q.y + 9, t += 10);
        CHECK(U.popup() == ui::Popup::Library);
        touch(120);
        CHECK(U.popup() == ui::Popup::None);
    }
    CHECK(tap(U, S, Btn::Brush) && S.tool == app::Tool::Pen);

    // "+" acrescenta um frame só na camada ativa
    CHECK(tap(U, S, Btn::AddFrame));
    CHECK(S.length() == 2 && S.frame() == 1);
    CHECK(S.project()->doc.layers[0].frames.size() == 1);
    CHECK(tap(U, S, Btn::Prev) && S.frame() == 0);
    CHECK(tap(U, S, Btn::Frame, 1, 1) && S.frame() == 1);
    CHECK(tap(U, S, Btn::Frame, 1, 1) && U.popup() == ui::Popup::FrameMenu);  // tocar no atual abre o menu
    CHECK(tap(U, S, Btn::Item, -1, ui::frames::Erase) && S.length() == 1);                    // apagar frame

    // pega do fim da exposição: arrastar um frame para a direita alonga só esta camada
    const ui::Box hold = U.boxOf(S, Btn::Hold);
    drag(U, S, hold.x + hold.w / 2, hold.y + 30, hold.x + hold.w / 2 + 90, hold.y + 30);
    CHECK(S.length() == 2 && S.holdEnd() == 1);
    CHECK(S.undo() && S.length() == 1);

    // dois dedos na linha do tempo: esticam e comprimem os frames sem mudar quantos há
    {
        S.addFrame(); S.addFrame(); S.addFrame(); S.addFrame();
        const int length = S.length(), frame = S.frame();
        const ui::Box a = U.boxOf(S, Btn::Frame, 1, 0), b = U.boxOf(S, Btn::Frame, 1, 3);
        CHECK(a.w == 62 && b.w == 62);  // 31 dp
        const float y = a.y + a.h / 2;
        auto two = [&](float from0, float from1, float to0, float to1) {
            t += 500;
            CHECK(U.touch(S, app::Down, 1, from0, y, t));
            CHECK(U.touch(S, app::Down, 2, from1, y, t + 5));
            for (int i = 1; i <= 8; ++i) {
                U.touch(S, app::Move, 1, from0 + (to0 - from0) * i / 8, y, t + 10 * i);
                U.touch(S, app::Move, 2, from1 + (to1 - from1) * i / 8, y, t + 10 * i);
            }
            U.touch(S, app::Up, 2, to1, y, t + 100);
            CHECK(U.touch(S, app::Move, 1, to0 + 200, y, t + 110));  // o dedo que fica não desliza nem escolhe
            CHECK(U.touch(S, app::Up, 1, to0 + 200, y, t + 120));
        };
        const float mid = a.x + 120;
        two(mid - 60, mid + 60, mid - 120, mid + 120);  // afastar: dobro da largura
        CHECK(U.frameWidth > 66.f && U.boxOf(S, Btn::Frame, 1, 3).w > 124);
        CHECK(S.length() == length && S.frame() == frame && U.popup() == ui::Popup::None);
        two(mid - 200, mid + 200, mid - 20, mid + 20);  // juntar: comprime até ao mínimo
        CHECK(U.frameWidth == ui::Ui::kCellMin);
        CHECK(U.boxOf(S, Btn::Frame, 1, 3).w == 22);
        CHECK(S.length() == length && !U.holding());
        std::vector<uint8_t> img(static_cast<size_t>(W) * H * 4, 0);
        U.draw(img.data(), W * 4, S);
        CHECK(tap(U, S, Btn::Frame, 1, 2) && S.frame() == 2);  // comprimido, continua a escolher-se o frame certo
        {  // comprimida: a meio é fina e fica sobre a divisão; no último frame assenta a seguir, sem o tapar nem invadir os botões
            const ui::Box mid_ = U.boxOf(S, Btn::Hold), cur = U.boxOf(S, Btn::Frame, 1, S.holdEnd());
            CHECK(std::fabs(mid_.x + mid_.w / 2 - (cur.x + cur.w)) <= 4);
            CHECK(tap(U, S, Btn::Frame, 1, length - 1) && S.frame() == length - 1);
            const ui::Box g = U.boxOf(S, Btn::Hold), last = U.boxOf(S, Btn::Frame, 1, length - 1), cam = U.boxOf(S, Btn::Camera);
            CHECK(g.x + g.w / 2 >= last.x + last.w);
            CHECK(g.x + g.w / 2 + 10 <= cam.x);
            U.draw(img.data(), W * 4, S);
            S.setFrame(frame);
        }
        U.frameWidth = ui::Ui::kCellDefault;
        for (int i = 0; i < 4; ++i) CHECK(S.undo());
        CHECK(S.length() == 1);
    }

    // a pega é fácil de apanhar (zona de 40 dp), fica debaixo do dedo, e um toque nela escolhe o frame de baixo
    {
        const ui::Box z = U.boxOf(S, Btn::Hold), bar = U.boxOf(S, Btn::Menu);
        CHECK(z.w == 80 && z.h == 80);
        const float y = z.y + z.h / 2;
        t += 500;
        CHECK(U.touch(S, app::Down, 1, z.x + 6, y, t));  // na beira da zona, longe do desenho da pega
        for (int i = 1; i <= 20; ++i) U.touch(S, app::Move, 1, z.x + 6 + i * 68 * 3 / 20.f, y, t + 10 * i);
        CHECK(S.length() == 4 && S.holdEnd() == 3);
        CHECK(U.boxOf(S, Btn::Menu).x == bar.x);  // a barra não foge enquanto se arrasta
        CHECK(std::fabs(U.boxOf(S, Btn::Hold).x - (z.x + 3 * 68)) <= 1);
        std::vector<uint8_t> img(static_cast<size_t>(W) * H * 4, 0);
        U.draw(img.data(), W * 4, S);
        U.touch(S, app::Up, 1, z.x + 6 + 3 * 68, y, t + 300);
        CHECK(U.boxOf(S, Btn::Menu).x < bar.x);  // largada, a barra volta ao centro
        const ui::Box e = U.boxOf(S, Btn::Hold), last = U.boxOf(S, Btn::Frame, 1, 3);
        CHECK(tapAt(U, S, last.x + last.w - 6, e.y + e.h / 2) && S.frame() == 3 && S.length() == 4);
        for (int i = 0; i < 3; ++i) CHECK(S.undo());
        S.setFrame(0);
        CHECK(S.length() == 1);
    }

    // ⋮: camada e cenário
    CHECK(tap(U, S, Btn::More) && U.popup() == ui::Popup::LayerMenu);
    CHECK(tap(U, S, Btn::Item, -1, 0) && S.layerCount() == 3);
    CHECK(S.undo() && S.layerCount() == 2);
    S.setLayer(1);

    // ⋮: o 3D do filme por trás da folha: a linha só existe quando há cenários
    {
        CHECK(tap(U, S, Btn::More) && U.boxOf(S, Btn::Item, -1, 5).w <= 0.f && U.boxOf(S, Btn::Item, -1, 4).w > 0.f);
        const float tall = U.boxOf(S, Btn::Item, -1, 4).y;
        U.back(S);
        const std::vector<uint8_t> had = S.document().film;
        const std::vector<int64_t> files = S.document().filmBlobs;
        film::Film f;
        f.w = S.field().fw; f.h = S.field().fh;
        f.lanes.resize(2);
        f.lanes[0].id = 1; f.lanes[1].id = 2;
        film::Piece world, a, b;
        world.id = 10; world.kind = film::World; world.source = 77; world.length = film::kRate * 20;
        // a mesma animação cortada em dois: a segunda metade está noutro instante e noutro sítio
        const int64_t one = sound::atFrame(1, S.fps());
        a.id = 11; a.kind = film::Animation; a.source = S.document().number; a.total = one * 4; a.length = one * 2;
        b = a; b.id = 12; b.start = one * 10; b.from = one * 2; b.base.dx = 50;
        f.lanes[0].pieces = {world}; f.lanes[1].pieces = {a, b};
        S.keepFilm(film::encode(f), {});
        const auto at = [&](int64_t frame) { film::Backdrop q; q.piece = 11; pdoc::Doc d; d.number = S.document().number; d.film = S.document().film; d.sceneLength = 4; d.layers.resize(1); return q.at(d, S.field(), S.fps(), frame, {}); };
        CHECK(at(1).parts.size() == 1 && at(1).parts[0].us == film::microseconds(one) && std::fabs(at(1).view.ox) < 1e-3f);
        CHECK(at(3).parts.size() == 1 && at(3).parts[0].us == film::microseconds(one * 11) && std::fabs(at(3).view.ox + 50.f) < 1e-3f);
        {   // os frames dele na linha do tempo: também os que há depois do fim da animação, e os keyframes onde calham
            film::Film k = f;
            const auto key = [&](film::Piece& p, int64_t t, float turn) { motion::Key q; q.at = static_cast<int32_t>(t / film::kStep); q.pose.turn = turn; p.move.keys.push_back(q); };
            key(k.lanes[0].pieces[0], one, 0.f); key(k.lanes[0].pieces[0], one * 5, 0.5f); key(k.lanes[0].pieces[0], one * 14, 1.f);
            S.keepFilm(film::encode(k), {});
            film::Backdrop q; q.piece = 11;
            pdoc::Doc d; d.number = S.document().number; d.film = S.document().film; d.sceneLength = 4; d.layers.resize(1);
            CHECK(q.marks(d, S.fps()) == (std::vector<int64_t>{1, 6}));     // o que calha onde a animação não está não se mostra
            CHECK(q.frames(d, S.fps()) == 20 * S.fps() - 10 + 2);
            CHECK(q.at(d, S.field(), S.fps(), 6, {}).parts[0].us == film::microseconds(one * 14));
            CHECK(q.at(d, S.field(), S.fps(), 100000, {}).parts.size() == 1);  // muito para lá do fim: o último que há
            CHECK(U.boxOf(S, Btn::Solid, 0).w > 0.f && U.boxOf(S, Btn::Solid, 1, 0).w > 0.f && U.boxOf(S, Btn::Solid, 1, 3).w > 0.f);
            CHECK(tap(U, S, Btn::Solid, 1, 3) && S.frame() == std::min<int64_t>(3, S.length() - 1));
            const ui::Box row = U.boxOf(S, Btn::Solid, 1, 1);
            S.backdrop.shown = false;
            CHECK(U.boxOf(S, Btn::Solid, 0).w <= 0.f && row.w > 0.f);
            S.backdrop.shown = true;
            S.keepFilm(film::encode(f), {});
            S.setFrame(0);
        }
        CHECK(tap(U, S, Btn::More) && U.boxOf(S, Btn::Item, -1, 5).w > 0.f && U.boxOf(S, Btn::Item, -1, 5).y > tall);
        CHECK(tap(U, S, Btn::Item, -1, 5) && !S.backdrop.shown && U.popup() == ui::Popup::None);
        CHECK(tap(U, S, Btn::More) && tap(U, S, Btn::Item, -1, 5) && S.backdrop.shown);
        S.keepFilm(had, files);
    }

    // ⋮: o tempo do conta-gotas: cursor, um centésimo de cada vez, e OK
    CHECK(tap(U, S, Btn::More) && tap(U, S, Btn::Item, -1, 4) && U.popup() == ui::Popup::Dropper && S.dropMs == 500);
    { const ui::Box b = U.boxOf(S, Btn::Slider, 0); drag(U, S, b.x + b.w / 2, b.y + b.h / 2, b.x - 60, b.y + b.h / 2); }
    CHECK(S.dropMs == app::Session::kDropLeast && tap(U, S, Btn::Item, -1, 0) && S.dropMs == app::Session::kDropLeast);
    for (int i = 0; i < 15; ++i) CHECK(tap(U, S, Btn::Item, -1, 1) && U.popup() == ui::Popup::Dropper);
    CHECK(S.dropMs == 250);
    { const ui::Box b = U.boxOf(S, Btn::Slider, 0); drag(U, S, b.x + b.w / 2, b.y + b.h / 2, b.x + b.w + 60, b.y + b.h / 2); }
    CHECK(S.dropMs == app::Session::kDropMost && tap(U, S, Btn::Item, -1, 2) && U.popup() == ui::Popup::None);
    S.dropMs = 500;

    // ⋮: configurar onion (interruptor, deslizadores 0..3 e OK)
    CHECK(S.onion && S.onionBefore == 1 && S.onionAfter == 1);
    CHECK(tap(U, S, Btn::More) && tap(U, S, Btn::Item, -1, 3) && U.popup() == ui::Popup::Onion);
    CHECK(tap(U, S, Btn::Item, -1, 0) && !S.onion && U.popup() == ui::Popup::Onion);
    CHECK(tap(U, S, Btn::Item, -1, 0) && S.onion);
    ui::Box os = U.boxOf(S, Btn::Slider, 0);
    drag(U, S, os.x + os.w / 2, os.y + os.h / 2, os.x + os.w + 40, os.y + os.h / 2);
    CHECK(S.onionBefore == 3);
    os = U.boxOf(S, Btn::Slider, 1);
    drag(U, S, os.x + os.w / 2, os.y + os.h / 2, os.x - 40, os.y + os.h / 2);
    CHECK(S.onionAfter == 0);
    if (argc > 3) {  // imagem do diálogo, para conferir
        S.render();
        std::vector<uint8_t> shot(S.screen());
        U.draw(shot.data(), W * 4, S);
        std::FILE* f = std::fopen(argv[3], "wb");
        std::fprintf(f, "P6 %d %d 255\n", W, H);
        for (size_t i = 0; i < shot.size(); i += 4) std::fwrite(&shot[i], 1, 3, f);
        std::fclose(f);
    }
    S.onionBefore = 1;
    S.onionAfter = 1;
    CHECK(tap(U, S, Btn::Item, -1, 1) && !U.popoverOpen());

    // cor: tocar abre a paleta; tocar fora fecha sem desenhar
    CHECK(tap(U, S, Btn::Swatch) && U.popup() == ui::Popup::Colors);
    CHECK(tapAt(U, S, 1200, 690) && !U.popoverOpen());
    {
        auto now = [&] { return S.color & 0xFFFFFFu; };
        auto shot = [&](const char* name) {
            if (argc <= 8) return;
            std::vector<uint8_t> o(S.screen());
            U.draw(o.data(), W * 4, S);
            std::FILE* f = std::fopen((std::string(argv[8]) + name + ".ppm").c_str(), "wb");
            std::fprintf(f, "P6 %d %d 255\n", W, H);
            for (size_t i = 0; i < o.size(); i += 4) std::fwrite(&o[i], 1, 3, f);
            std::fclose(f);
        };
        const uint32_t first = now();
        CHECK(tap(U, S, Btn::Swatch) && now() == first);  // abrir não muda a cor
        CHECK(tap(U, S, Btn::ColorTab, -1, 0));
        const ui::Box w = U.boxOf(S, Btn::Wheel);
        const float cx = w.x + w.w / 2, cy = w.y + w.h / 2, r = w.w / 2 - 16, q = w.w * 0.25f;
        // canto de cima à direita do quadrado: a cor pura da matiz
        drag(U, S, cx, cy, cx + w.w, cy - w.h);
        CHECK(U.popup() == ui::Popup::Colors && now() == 0xFF0000);
        // o anel: à direita é um quarto de volta (90°); o dedo pode sair do anel e atravessar o quadrado sem mudar de parte
        drag(U, S, cx, cy - r, cx + r, cy);
        CHECK(std::fabs(colors::hsv(now()).h - 0.25f) < 0.01f && colors::hsv(now()).s > 0.99f);
        drag(U, S, cx + r, cy, cx - 10, cy);
        CHECK(std::fabs(colors::hsv(now()).h - 0.75f) < 0.01f && colors::hsv(now()).v > 0.99f);
        // passar pelo branco não perde a matiz
        drag(U, S, cx, cy, cx - w.w, cy - w.h);
        CHECK(now() == 0xFFFFFF);
        drag(U, S, cx, cy, cx + q, cy - q);
        CHECK(std::fabs(colors::hsv(now()).h - 0.75f) < 0.01f);
        shot("roda");
        {  // arrastar na roda redesenha o painel a cada imagem: tem de ser leve
            std::vector<uint8_t> o(S.screen());
            const uint32_t c0 = S.color;
            const auto from = std::chrono::steady_clock::now();
            for (int i = 0; i < 20; ++i) { S.color = 0xFF000000u | colors::rgb({i / 20.f, 0.7f, 0.8f}); U.draw(o.data(), W * 4, S); }
            std::printf("roda de cores: %.2f ms por imagem\n", std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - from).count() / 20);
            S.color = c0;
        }
        // um segundo dedo cancela o toque e devolve a cor
        const uint32_t kept = now();
        U.touch(S, app::Down, 1, cx, cy, t += 500);
        U.touch(S, app::Move, 1, cx - q, cy + q, t += 10);
        CHECK(now() != kept);
        U.touch(S, app::Cancel, 1, cx, cy, t += 10);
        CHECK(now() == kept);
        // guardar, voltar à de antes
        CHECK(tap(U, S, Btn::KeepColor) && U.inks.has(now()) && U.inks.mine.size() == 1);
        CHECK(tap(U, S, Btn::ColorBack) && now() == first && U.popup() == ui::Popup::Colors);

        // HSB e RGB
        CHECK(tap(U, S, Btn::ColorTab, -1, 3));
        auto bar = [&](int i, float u) {
            const ui::Box b = U.boxOf(S, Btn::Slider, i);
            drag(U, S, b.x + b.w / 2, b.y + b.h / 2, u > 0.5f ? b.x + b.w + 50 : b.x - 50, b.y + b.h / 2);
        };
        bar(0, 1); bar(1, 0); bar(2, 1);
        CHECK(now() == 0xFF00FF);
        shot("rgb");
        CHECK(tap(U, S, Btn::ColorTab, -1, 2));
        bar(2, 0);
        CHECK(now() == 0x000000);
        bar(2, 1);
        CHECK(now() == 0xFF00FF);  // o preto não esquece a matiz nem a saturação
        bar(1, 0);
        CHECK(now() == 0xFFFFFF);
        bar(1, 1);
        CHECK(now() == 0xFF00FF);
        shot("hsb");

        // harmonia: o disco escolhe matiz e saturação, a faixa o brilho, e a bola pequena é a cor oposta
        {
            const uint32_t was = S.color;
            CHECK(tap(U, S, Btn::ColorTab, -1, 1) && S.color == was);
            const ui::Box d = U.boxOf(S, Btn::Wheel), v = U.boxOf(S, Btn::Slider, 0);
            const float x = d.x + d.w / 2, y = d.y + d.h / 2, R = d.w / 2 - 16;  // a zona do dedo passa 8 dp para lá do disco
            auto on = [&](float u) { drag(U, S, v.x + v.w / 2, v.y + v.h / 2, u > 0.5f ? v.x + v.w + 50 : v.x - 50, v.y + v.h / 2); };
            drag(U, S, x + 20, y + 20, x, y - R - 60);  // para lá da beira: saturação toda
            CHECK(now() == 0xFF0000);
            drag(U, S, x - 60, y + 40, x + R / 2, y);
            CHECK(std::fabs(colors::hsv(now()).h - 0.25f) < 0.01f && std::fabs(colors::hsv(now()).s - 0.5f) < 0.02f);
            const uint32_t one = now();
            CHECK(tapAt(U, S, x + R / 2 + 9, y + 5) && now() == one);  // tocar na bola não a faz saltar
            CHECK(tapAt(U, S, x - R / 2 + 5, y - 4) && std::fabs(colors::hsv(now()).h - 0.75f) < 0.01f);  // a cor que combina
            CHECK(tapAt(U, S, x + R / 2, y) && std::fabs(colors::hsv(now()).h - 0.25f) < 0.01f);
            shot("harmonia");
            on(0);
            CHECK(now() == 0x000000);
            on(1);
            CHECK(std::fabs(colors::hsv(now()).h - 0.25f) < 0.01f && std::fabs(colors::hsv(now()).s - 0.5f) < 0.02f && colors::hsv(now()).v > 0.99f);
            on(0);
            shot("harmonia-preto");
            CHECK(tapAt(U, S, x, y + R - 6) && colors::hsv(now()).v > 0.99f && std::fabs(colors::hsv(now()).h - 0.5f) < 0.02f);  // a partir do preto acende
            std::vector<uint8_t> o(S.screen());
            const uint32_t c0 = S.color;
            const auto from = std::chrono::steady_clock::now();
            for (int i = 0; i < 20; ++i) { S.color = 0xFF000000u | colors::rgb({0.3f, 0.7f, 0.4f + i / 40.f}); U.draw(o.data(), W * 4, S); }
            std::printf("harmonia: %.2f ms por imagem\n", std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - from).count() / 20);
            S.color = 0xFFFF00FFu;
            CHECK(c0 != S.color);
        }
        // paletas: rolar não escolhe; tocar escolhe e fecha
        CHECK(tap(U, S, Btn::ColorTab, -1, 4) && now() == 0xFF00FF);
        shot("paletas");
        const ui::Box p0 = U.boxOf(S, Btn::Item, -1, 14);
        drag(U, S, p0.x + p0.w / 2, p0.y + p0.h / 2, p0.x + p0.w / 2, p0.y + p0.h / 2 - 60);
        CHECK(U.popup() == ui::Popup::Colors && now() == 0xFF00FF && U.boxOf(S, Btn::Item, -1, 14).y < p0.y - 30);
        CHECK(tap(U, S, Btn::Item, -1, 14) && now() == colors::kPalettes[1].c[2] && !U.popoverOpen());
        // fechar o painel põe a cor nova e a de antes nas usadas há pouco; tocar nelas escolhe
        CHECK(U.inks.recent.size() == 2 && U.inks.recent[0] == now() && U.inks.recent[1] == first);
        CHECK(tap(U, S, Btn::Swatch) && tap(U, S, Btn::RecentColor, -1, 1) && now() == first && !U.popoverOpen());
        // o painel cabe inteiro no ecrã
        CHECK(tap(U, S, Btn::Swatch));
        const ui::Box in = U.boxOf(S, Btn::RecentColor, -1, 0);
        CHECK(in.y + in.h < H);
        CHECK(tapAt(U, S, 900, 700) && !U.popoverOpen());
        U.inks = colors::Lists{};
    }
    S.color = 0xFF111111u;

    {   // definições avançadas: cada pincel guarda as suas, o traço leva-as e Repor volta ao de origem
        const auto dabs = [&](Btn b, int l, int f) { return tap(U, S, b, l, f); };
        const auto open = [&](Btn tool) {
            const ui::Box b = U.boxOf(S, tool);
            t += 500;
            for (int i = 0; i < 2; ++i) { U.touch(S, app::Down, 1, b.x + 9, b.y + 9, t += 90); U.touch(S, app::Up, 1, b.x + 9, b.y + 9, t += 30); }
            return tap(U, S, Btn::Advanced) && U.popup() == ui::Popup::Tune;
        };
        const std::string was = S.brush;
        CHECK(open(Btn::Brush) && !S.penTune && !tap(U, S, Btn::TuneReset));
        CHECK(dabs(Btn::TuneTab, -1, tune::Ends) && dabs(Btn::TuneStep, tune::Tapered, 0) && S.penTune && !S.penTune->on(tune::Tapered));
        CHECK(U.boxOf(S, Btn::Tune, tune::In).w == 0);  // sem pontas não há medidas de pontas
        CHECK(dabs(Btn::TuneStep, tune::Tapered, 0) && !S.penTune);  // igual ao de origem = sem afinação
        CHECK(dabs(Btn::TuneTab, -1, tune::Motion) && dabs(Btn::Tune, tune::PressWide, -1) && S.penTune && std::fabs((*S.penTune)[tune::PressWide] - 0.5f) < 0.03f);
        CHECK(dabs(Btn::TuneStep, tune::PressWide, 1) && dabs(Btn::TuneStep, tune::PressWide, -1));
        CHECK(U.boxOf(S, Btn::Tune, tune::PressDark).w == 0);  // só o que mexe na tinta de contorno
        const tune::Ref mine = S.penTune;
        CHECK(U.back(S));
        line(S, 300, 300, 1300, 420);
        bool carried = false;
        for (const auto& d : S.project()->doc.drawings) carried = carried || (!d.second.strokes.empty() && d.second.strokes.back().tune == mine);
        CHECK(carried);
        CHECK(tap(U, S, Btn::Undo));
        // outro pincel tem as suas; ao voltar, este traz as que lhe demos
        U.restoreBrushes(S, library::kBrushes[20].preset.id, library::kBrushes[20].preset.size, 1.f, "-", 20.f, 1.f);
        CHECK(!S.penTune);
        U.restoreBrushes(S, was.empty() ? "-" : was.c_str(), 6.f, 1.f, "-", 20.f, 1.f);
        CHECK(S.penTune == mine);
        CHECK(open(Btn::Brush) && dabs(Btn::TuneTab, -1, tune::Stroke) && dabs(Btn::DrawMode, -1, 2) && S.drawMode == 2 && dabs(Btn::DrawMode, -1, 0));
        CHECK(tap(U, S, Btn::TuneReset) && !S.penTune && U.penLists.tunes.empty() && U.back(S));
        // em todos os pincéis cabe tudo dentro do painel
        for (int i = 0; i < library::kCount; i += 7) {
            U.restoreBrushes(S, library::kBrushes[i].preset.id, library::kBrushes[i].preset.size, 1.f, "-", 24.f, 1.f);
            CHECK(open(Btn::Brush));
            for (int k = 0; k < tune::kTabs; ++k) {
                if (!dabs(Btn::TuneTab, -1, k)) continue;
                for (int f = 0; f <= ui::tuning::Mode; ++f) { const ui::Box b = U.boxOf(S, Btn::Tune, f); CHECK(b.w == 0 || (b.y + b.h <= H && b.x >= 0 && b.x + b.w <= W)); }
            }
            CHECK(U.back(S));
        }
        U.restoreBrushes(S, was.empty() ? "-" : was.c_str(), 6.f, 1.f, "-", 24.f, 1.f);
    }

    // dois toques no pincel: as configurações
    const auto twice = [&] {
        const ui::Box b = U.boxOf(S, Btn::Brush);
        t += 500;
        for (int i = 0; i < 2; ++i) { U.touch(S, app::Down, 1, b.x + 9, b.y + 9, t += 90); U.touch(S, app::Up, 1, b.x + 9, b.y + 9, t += 30); }
        return U.popup() == ui::Popup::Size;
    };
    CHECK(twice());
    {
        S.width = 9.9f;
        CHECK(tap(U, S, Btn::SizeStep, -1, 1) && std::fabs(S.width - 10.f) < 0.01f && tap(U, S, Btn::SizeStep, -1, 1) && std::fabs(S.width - 11.f) < 0.01f);
        CHECK(tap(U, S, Btn::SizeStep, -1, 0) && tap(U, S, Btn::SizeStep, -1, 0) && std::fabs(S.width - 9.9f) < 0.01f);
        const float even = S.smoothing, rope = S.stabilizer;
        const ui::Box a = U.boxOf(S, Btn::Slider, 3), b = U.boxOf(S, Btn::Slider, 4);
        drag(U, S, a.x + 40, a.y + a.h / 2, a.x + a.w + 40, a.y + a.h / 2);
        drag(U, S, b.x + 40, b.y + b.h / 2, b.x - 40, b.y + b.h / 2);
        CHECK(S.smoothing == 1.f && S.stabilizer == 0.f);
        S.smoothing = even; S.stabilizer = rope;
    }
    const ui::Box sl = U.boxOf(S, Btn::Slider);
    drag(U, S, sl.x + 60, sl.y + sl.h / 2, sl.x - 40, sl.y + sl.h / 2);
    CHECK(std::fabs(S.width - ui::Ui::kMinSize) < 0.01f);
    S.width = 6.f;
    CHECK(tapAt(U, S, 900, 500));

    // biblioteca: do nome do pincel às categorias, às amostras e à escolha
    {
        CHECK(tap(U, S, Btn::Brush) && U.popup() == ui::Popup::Library && U.back(S));
        CHECK(twice());
        const ui::Box op = U.boxOf(S, Btn::Slider, 1);
        drag(U, S, op.x + op.w * 0.5f, op.y + op.h / 2, op.x + op.w * 0.4f, op.y + op.h / 2);
        CHECK(S.opacity > 0.3f && S.opacity < 0.5f);
        CHECK(tap(U, S, Btn::OpenLibrary) && U.popup() == ui::Popup::Library);
        CHECK(U.boxOf(S, Btn::BrushItem, -1, 0).w > 0);  // a caneta de base está na Tinta
        const ui::Box cat = U.boxOf(S, Btn::Category, -1, library::PENCIL);
        CHECK(cat.h > 0 && tap(U, S, Btn::Category, -1, library::PENCIL) && U.popup() == ui::Popup::Library);
        std::vector<uint8_t> shot(static_cast<size_t>(W) * H * 4, 0);
        int frames = 0;
        float worst = 0;
        do {
            const auto a = std::chrono::steady_clock::now();
            U.draw(shot.data(), W * 4, S);
            worst = std::max(worst, std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - a).count());
        } while (U.pending() && ++frames < 200);
        CHECK(!U.pending());
        std::printf("biblioteca: %d imagens até às amostras todas, a pior %.1f ms\n", frames + 1, worst);
        if (argc > 4) {
            std::FILE* f = std::fopen(argv[4], "wb");
            std::fprintf(f, "P6 %d %d 255\n", W, H);
            for (size_t i = 0; i < shot.size(); i += 4) std::fwrite(&shot[i], 1, 3, f);
            std::fclose(f);
        }
        int pick = -1;
        for (int i = 0; i < library::kCount && pick < 0; ++i) if (library::kBrushes[i].category == library::PENCIL) pick = i;
        const ui::Box item = U.boxOf(S, Btn::BrushItem, -1, pick + 1);
        drag(U, S, item.x + 40, item.y + 40, item.x + 40, item.y - 60);  // deslizar não escolhe
        CHECK(U.popup() == ui::Popup::Library && S.brush.empty());
        drag(U, S, item.x + 40, item.y + 40, item.x + 40, item.y + 400);
        CHECK(tap(U, S, Btn::BrushItem, -1, pick + 1) && !U.popoverOpen());
        CHECK(S.brush == library::kBrushes[pick].preset.id && std::fabs(S.width - library::kBrushes[pick].preset.size) < 0.01f);
        CHECK(S.eraserBrush.empty());  // a borracha tem o seu
        U.restoreBrushes(S, "nao.existe", 9.f, 0.5f, "borracha.macia", 30.f, 1.f);
        CHECK(S.brush.empty() && S.width == 9.f && S.opacity == 0.5f && S.eraserBrush == "borracha.macia" && S.eraserWidth == 30.f && S.tool == app::Tool::Pen);
        U.restoreBrushes(S, "-", 6.f, 1.f, "-", 24.f, 1.f);

        // o painel fica ao centro e cabe no ecrã
        auto openLib = [&] {
            CHECK(twice());
            CHECK(tap(U, S, Btn::OpenLibrary) && U.popup() == ui::Popup::Library);
        };
        auto shoot = [&](int arg) {
            if (argc <= arg) return;
            do U.draw(shot.data(), W * 4, S); while (U.pending());
            std::FILE* f = std::fopen(argv[arg], "wb");
            std::fprintf(f, "P6 %d %d 255\n", W, H);
            for (size_t i = 0; i < shot.size(); i += 4) std::fwrite(&shot[i], 1, 3, f);
            std::fclose(f);
        };
        openLib();
        const ui::Box left = U.boxOf(S, Btn::LibraryTab, -1, 0), right = U.boxOf(S, Btn::LibraryTab, -1, 2);
        CHECK(std::fabs((left.x + right.x + right.w) * 0.5f - W * 0.5f) < 3.f && left.y > 0);

        // pesquisa: as teclas aparecem, as categorias saem, e ficam só os pincéis com o que se escreveu, sem ligar a acentos
        CHECK(!U.typing() && tap(U, S, Btn::Search) && U.typing() && U.boxOf(S, Btn::Category).w <= 0);
        U.typed(S, "Lápisx", 7, false);
        CHECK(U.query() == "Lápisx" && U.boxOf(S, Btn::BrushItem).w <= 0);
        U.typed(S, "lapis", 5, false);
        CHECK(U.query() == "lapis" && U.boxOf(S, Btn::BrushItem, -1, pick + 1).w > 0);
        shoot(5);
        {  // o painel fica todo acima do teclado, digam-nos ou não a altura dele
            for (const float k : {0.f, H * 0.6f}) {
                U.covered(k);
                const ui::Box b = U.boxOf(S, Btn::BrushItem, -1, pick + 1);
                CHECK(b.w > 0 && b.y + b.h <= H - typing::covered(k, H));
            }
            U.covered(0);
        }
        CHECK(tap(U, S, Btn::SearchClear) && U.query().empty());
        U.endTyping(S);
        CHECK(!U.typing() && U.popup() == ui::Popup::Library && U.boxOf(S, Btn::Category).w > 0);

        // recentes: o último escolhido vem primeiro
        U.penLists = {};
        CHECK(tap(U, S, Btn::BrushItem, -1, 0) && !U.popoverOpen());
        openLib();
        CHECK(tap(U, S, Btn::Category, -1, library::PENCIL) && tap(U, S, Btn::BrushItem, -1, pick + 1));
        openLib();
        CHECK(tap(U, S, Btn::LibraryTab, -1, 1));
        const ui::Box first = U.boxOf(S, Btn::BrushItem, -1, pick + 1), second = U.boxOf(S, Btn::BrushItem, -1, 0);
        CHECK(first.w > 0 && second.w > 0 && second.x > first.x && second.y == first.y && U.penLists.recent.size() == 2);

        // personalizados: guardar o atual, voltar a ele, tirá-lo
        S.width = 17.5f; S.opacity = 0.4f;
        CHECK(tap(U, S, Btn::LibraryTab, -1, 2) && tap(U, S, Btn::KeepBrush) && tap(U, S, Btn::KeepBrush) && U.penLists.mine.size() == 1);
        shoot(6);
        U.restoreBrushes(S, "-", 6.f, 1.f, "-", 24.f, 1.f);
        const ui::Box own = U.boxOf(S, Btn::MyBrush, -1, 0);
        CHECK(tapAt(U, S, own.x + 20, own.y + own.h - 20) && !U.popoverOpen());
        CHECK(S.brush == library::kBrushes[pick].preset.id && S.width == 17.5f && S.opacity == 0.4f);
        openLib();
        CHECK(tap(U, S, Btn::LibraryTab, -1, 2) && tap(U, S, Btn::ForgetBrush, -1, 0) && U.penLists.mine.empty() && U.popup() == ui::Popup::Library);
        CHECK(tapAt(U, S, 5, H - 5) && !U.popoverOpen());  // tocar fora fecha
        U.restoreBrushes(S, "-", 6.f, 1.f, "-", 24.f, 1.f);
    }

    // pegas: a barra vai para baixo e o painel para a direita, e voltam
    ui::Box g = U.boxOf(S, Btn::BarTab);
    drag(U, S, g.x + 14, g.y + 30, g.x + 14, H - 60);
    CHECK(U.timelineBottom);
    g = U.boxOf(S, Btn::BarTab);
    drag(U, S, g.x + 14, g.y + 30, g.x + 14, 60);
    CHECK(!U.timelineBottom);
    g = U.boxOf(S, Btn::PanelTab);
    drag(U, S, g.x + 30, g.y + 14, W - 100, g.y + 14);
    CHECK(U.toolsRight);
    g = U.boxOf(S, Btn::PanelTab);
    drag(U, S, g.x + 30, g.y + 14, 100, g.y + 14);
    CHECK(!U.toolsRight);

    // largar a cor na folha pinta a região (o balde do desenho original)
    const size_t strokes = S.project()->doc.drawings[S.project()->doc.layers[1].frames[0]].strokes.size();
    const ui::Box sw = U.boxOf(S, Btn::Swatch);
    drag(U, S, sw.x + 30, sw.y + 30, 800, 600);
    CHECK(S.project()->doc.drawings[S.project()->doc.layers[1].frames[0]].strokes.size() == strokes + 1);
    CHECK(S.undo());

    S.render();
    std::vector<uint8_t> out(S.screen());
    const auto a = std::chrono::steady_clock::now();
    for (int i = 0; i < 20; ++i) { out = S.screen(); U.draw(out.data(), W * 4, S); }
    const float ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - a).count() / 20;
    std::printf("interface: %.2f ms por imagem\n", ms);
    const size_t c = (static_cast<size_t>(H / 2) * W + W / 2) * 4;
    CHECK(out[c] == S.screen()[c]);

    if (argc > 1) {
        std::FILE* f = std::fopen(argv[1], "wb");
        std::fprintf(f, "P6\n%d %d\n255\n", W, H);
        for (size_t i = 0; i < out.size(); i += 4) std::fwrite(&out[i], 1, 3, f);
        std::fclose(f);
    }
    {  // sobre uma imagem vazia a interface sai premultiplicada (é o que a GPU põe por cima do desenho)
        std::vector<uint8_t> over(static_cast<size_t>(W) * H * 4, 0);
        U.draw(over.data(), W * 4, S);
        size_t clear = 0, solid = 0, wrong = 0;
        for (size_t i = 0; i + 3 < over.size(); i += 4) {
            const int al = over[i + 3];
            clear += al == 0;
            solid += al == 255;
            wrong += over[i] > al + 1 || over[i + 1] > al + 1 || over[i + 2] > al + 1;
        }
        CHECK(clear > static_cast<size_t>(W) * H / 2 && solid > 1000 && wrong == 0);
    }
    // um zoom em que o primeiro dedo caiu num botão: o botão larga-se sem atuar e os dois dedos mexem a vista
    {
        const ui::Box b = U.boxOf(S, Btn::Frame, 1, 0);
        const int frame = S.frame(), length = S.length();
        const float scale = S.view().scale;
        int id = 0;
        float x = 0, y = 0;
        t += 2000;
        CHECK(U.touch(S, app::Down, 1, b.x + b.w / 2, b.y + b.h / 2, t));
        CHECK(!U.touch(S, app::Down, 2, W * 0.5f, H * 0.4f, t + 40));
        CHECK(U.yieldToCanvas(S, W * 0.5f, H * 0.4f, t + 40, &id, &x, &y));
        CHECK(id == 1 && std::fabs(x - (b.x + b.w / 2)) < 0.5f && !U.holding());
        S.beginNavigation(id, x, y, 2, W * 0.5f, H * 0.4f, t + 40);
        CHECK(S.navigating());
        S.pointer(app::Move, 2, W * 0.5f + 90, H * 0.4f - 90, 0.5f, t + 80);
        CHECK(S.view().scale != scale);
        S.pointer(app::Up, 2, W * 0.5f + 90, H * 0.4f - 90, 0.f, t + 90);
        S.pointer(app::Up, 1, x, y, 0.f, t + 100);
        CHECK(!S.navigating() && S.frame() == frame && S.length() == length);  // nem escolheu, nem desfez
        // tarde demais já não é um zoom
        t += 2000;
        CHECK(U.touch(S, app::Down, 1, b.x + b.w / 2, b.y + b.h / 2, t));
        CHECK(!U.yieldToCanvas(S, W * 0.5f, H * 0.4f, t + 900, &id, &x, &y) && U.holding());
        U.touch(S, app::Cancel, 1, 0, 0, t + 910);
    }

    // camadas: rolar, segurar e arrastar, pega, menu, nome
    {
        while (S.layerCount() < 7) CHECK(S.addLayer());
        const std::vector<pdoc::Layer>& ls = S.project()->doc.layers;
        std::vector<uint8_t> px(static_cast<size_t>(W) * H * 4, 0);
        auto frame = [&](int ms) { for (int i = 0; i < ms; i += 10) U.tick(S, t += 10); U.draw(px.data(), W * 4, S); };
        auto shot = [&](const char* name) {
            if (argc <= 7) return;
            S.render();
            std::vector<uint8_t> all(S.screen());
            U.draw(all.data(), W * 4, S);
            const std::string at = std::string(argv[7]) + name + ".ppm";
            std::FILE* f = std::fopen(at.c_str(), "wb");
            if (!f) return;
            std::fprintf(f, "P6\n%d %d\n255\n", W, H);
            for (size_t i = 0; i < all.size(); i += 4) std::fwrite(&all[i], 1, 3, f);
            std::fclose(f);
        };
        auto order = [&]() { std::vector<int64_t> v; for (const pdoc::Layer& l : ls) v.push_back(l.id); return v; };
        auto seen = [&](int l) { return U.boxOf(S, Btn::Layer, l).h > 50; };
        frame(20);
        const std::vector<int64_t> was = order();
        CHECK(S.layer() == 6 && seen(6) && seen(5) && !seen(4));
        // deslizar logo só rola: acompanha o dedo, assenta numa linha certa e não muda a camada nem a ordem
        ui::Box b = U.boxOf(S, Btn::Layer, 5);
        t += 500;
        U.touch(S, app::Down, 1, b.x + 40, b.y + 30, t);
        for (int i = 1; i <= 10; ++i) U.touch(S, app::Move, 1, b.x + 40, b.y + 30 - 10 * i, t += 16);
        CHECK(!U.lifting());
        U.touch(S, app::Up, 1, b.x + 40, b.y - 70, t += 8);
        CHECK(U.pending());
        frame(1200);
        CHECK(!U.pending() && !seen(6) && order() == was && S.layer() == 6);
        int whole = 0;
        for (int l = 0; l < 7; ++l) whole += U.boxOf(S, Btn::Layer, l).h == 60;
        CHECK(whole == 2);  // duas linhas inteiras, nenhuma cortada
        // segurar e largar sem mexer: a lista abre e fecha, nada muda de sítio
        S.setLayer(0);
        frame(20);
        b = U.boxOf(S, Btn::Layer, 0);
        t += 500;
        U.touch(S, app::Down, 1, b.x + 40, b.y + 30, t);
        frame(500);
        CHECK(U.lifting());
        U.touch(S, app::Up, 1, b.x + 40, b.y + 30, t);
        frame(20);
        CHECK(!U.lifting() && order() == was && U.popup() == ui::Popup::None && seen(0));
        // segurar e levar para cima de todas: a lista rola sozinha junto à beira
        b = U.boxOf(S, Btn::Layer, 0);
        t += 500;
        U.touch(S, app::Down, 1, b.x + 40, b.y + 30, t);
        frame(500);
        const ui::Box menuBox = U.boxOf(S, Btn::Menu);
        for (int i = 1; i <= 10; ++i) { U.touch(S, app::Move, 1, b.x + 40, b.y + 30 + (menuBox.y + 6 - b.y - 30) * i / 10, t += 16); frame(10); }
        shot("levantada");
        frame(2500);
        U.touch(S, app::Up, 1, b.x + 40, menuBox.y + 6, t);
        frame(20);
        CHECK(ls[6].id == was[0] && ls[0].id == was[1] && ls[5].id == was[6]);  // as outras chegaram-se, pela mesma ordem
        CHECK(S.layerId() == was[0] && seen(6));
        CHECK(S.undo() && order() == was && S.layerId() == was[0]);
        frame(20);
        // pela pega não é preciso esperar; com o toque cancelado fica tudo como estava
        S.setLayer(5);
        frame(20);
        b = U.boxOf(S, Btn::LayerGrip, 5);
        CHECK(b.w > 0);
        for (const bool cancel : {true, false}) {
            t += 500;
            U.touch(S, app::Down, 1, b.x + 20, b.y + 30, t);
            for (int i = 1; i <= 6; ++i) U.touch(S, app::Move, 1, b.x + 20, b.y + 30 - 11 * i, t += 10);
            CHECK(U.lifting());
            U.touch(S, cancel ? app::Cancel : app::Up, 1, b.x + 20, b.y - 36, t += 10);
            CHECK(!U.lifting() && (order() == was) == cancel);
            frame(20);
        }
        CHECK(ls[6].id == was[5] && ls[5].id == was[6] && S.undo());
        // tocar escolhe; tocar na escolhida abre o menu
        S.setLayer(6);
        frame(20);
        CHECK(tap(U, S, Btn::Layer, 5) && S.layer() == 5 && U.popup() == ui::Popup::None);
        CHECK(tap(U, S, Btn::Layer, 5) && U.popup() == ui::Popup::LayerProps);
        shot("menu");
        // opacidade: um arrasto inteiro é um passo
        b = U.boxOf(S, Btn::Slider, 2);
        drag(U, S, b.x + b.w * 0.9f, b.y + b.h / 2, b.x + b.w * 0.5f, b.y + b.h / 2);
        CHECK(std::abs(ls[5].opacity - 50) <= 1 && S.undo() && ls[5].opacity == 100);
        t += 500;
        U.touch(S, app::Down, 1, b.x + b.w * 0.3f, b.y + b.h / 2, t);
        CHECK(ls[5].opacity < 40);
        U.touch(S, app::Cancel, 1, 0, 0, t + 10);
        CHECK(ls[5].opacity == 100);
        // esconder: não se desenha às cegas
        CHECK(tap(U, S, Btn::Item, -1, 1) && !ls[5].visible && U.popup() == ui::Popup::None);
        line(S, 800, 400, 1000, 500);
        U.tick(S, t += 10);
        CHECK(U.busy());
        shot("escondida");
        CHECK(tap(U, S, Btn::Layer, 5) && tap(U, S, Btn::Item, -1, 1) && ls[5].visible);
        // nome: com o teclado do telemóvel; OK, a tecla dele e tocar fora guardam
        auto key = [&](const char* s) { U.typed(S, s, std::strlen(s), false); return U.typing() != nullptr; };
        CHECK(tap(U, S, Btn::Layer, 5) && tap(U, S, Btn::Item, -1, 0) && U.popup() == ui::Popup::Rename);
        CHECK(U.typing()->all && key("Água"));
        shot("nome");
        CHECK(tap(U, S, Btn::Done) && ls[5].name == "Água" && U.popup() == ui::Popup::None);
        CHECK(tap(U, S, Btn::Layer, 5) && tap(U, S, Btn::Item, -1, 0) && key("Cor"));
        CHECK(tapAt(U, S, W * 0.5f, H - 10.f) && ls[5].name == "Cor" && U.popup() == ui::Popup::None);
        CHECK(tap(U, S, Btn::Layer, 5) && tap(U, S, Btn::Item, -1, 0) && key("") && (U.endTyping(S), true) && ls[5].name == "Cor");  // vazio não vale
        // duplicar, duplicar vazia e apagar
        CHECK(tap(U, S, Btn::Layer, 5) && tap(U, S, Btn::Item, -1, 2) && S.layerCount() == 8 && S.layer() == 6 && ls[6].name == "Cor 2" && S.undo());
        frame(20);
        CHECK(S.layer() == 5 && tap(U, S, Btn::Layer, 5) && tap(U, S, Btn::Item, -1, 3) && S.layer() == 5 && ls[6].name == "Cor");
        frame(20);
        CHECK(tap(U, S, Btn::Layer, 5) && tap(U, S, Btn::Item, -1, 4) && S.layerCount() == 7 && U.busy());
        // barra em baixo: a lista cresce para cima e a camada continua debaixo do dedo
        U.timelineBottom = true;
        S.setLayer(6);
        frame(20);
        {
            const std::vector<int64_t> now = order();
            b = U.boxOf(S, Btn::LayerGrip, 6);
            t += 500;
            U.touch(S, app::Down, 1, b.x + 20, b.y + 30, t);
            U.touch(S, app::Move, 1, b.x + 20, b.y + 12, t += 10);
            U.touch(S, app::Move, 1, b.x + 20, b.y + 10, t += 10);
            const ui::Box up = U.boxOf(S, Btn::Layer, 6);
            CHECK(U.lifting() && std::fabs(up.y - (b.y - 20)) <= 2);
            U.touch(S, app::Up, 1, b.x + 20, b.y + 10, t += 10);
            frame(20);
            CHECK(order() == now);  // mexeu só um bocadinho: não muda de lugar, apesar de a lista ter aberto debaixo do dedo
            U.touch(S, app::Down, 1, b.x + 20, b.y + 30, t += 500);
            for (int i = 1; i <= 8; ++i) U.touch(S, app::Move, 1, b.x + 20, b.y + 30 + 5 * i, t += 10);
            for (int i = 8; i >= 0; --i) U.touch(S, app::Move, 1, b.x + 20, b.y + 30 + 5 * i, t += 10);
            U.touch(S, app::Up, 1, b.x + 20, b.y + 30, t += 10);
            frame(20);
            CHECK(ls[3].id == now[6] && seen(3));  // onde estava o dedo: a quarta linha
        }
        U.timelineBottom = false;
        frame(20);
        while (S.layerCount() > 1) S.removeLayer(S.layerCount() - 1);
        frame(20);
        CHECK(U.boxOf(S, Btn::LayerGrip).w == 0);
        CHECK(tap(U, S, Btn::Layer, 0) && tap(U, S, Btn::Item, -1, 4) && S.layerCount() == 1);
    }

    // o laço: o botão liga-o, e o que se pode fazer só aparece com alguma coisa apanhada
    {
        S.tool = app::Tool::Pen;
        S.snapShapes = false;
        S.addFrame();
        CHECK(U.boxOf(S, Btn::Picked).w == 0);
        const Xform X = S.view();
        float x, y;
        X.apply(S.sheetW() * 0.5f, S.sheetH() * 0.5f, &x, &y);
        t += 500;
        S.pointer(app::Down, 1, x, y, 1.f, t);
        for (int i = 1; i <= 10; ++i) S.pointer(app::Move, 1, x + 8 * i, y, 1.f, t += 8);
        S.pointer(app::Up, 1, x + 80, y, 1.f, t += 8);
        CHECK(tap(U, S, Btn::Lasso) && S.tool == app::Tool::Lasso && U.boxOf(S, Btn::Picked, -1, 0).w > 0);
        // sem nada escolhido: a forma e escolher tudo; com alguma coisa escolhida: copiar e escolher nada; colar só depois de copiar
        const auto has = [&](int i) { return U.boxOf(S, Btn::Picked, -1, i).w > 0; };
        CHECK(has(0) && has(1) && !has(2) && !has(3) && has(4) && !has(5));
        CHECK(!S.lassoRect && tap(U, S, Btn::Picked, -1, 1) && S.lassoRect && tap(U, S, Btn::Picked, -1, 0) && !S.lassoRect);
        CHECK(tap(U, S, Btn::Picked, -1, 7) && S.lassoWand && !S.lassoRect && tap(U, S, Btn::Picked, -1, 0) && !S.lassoWand);
        CHECK(tap(U, S, Btn::Picked, -1, 4) && S.pickedCount() == 1);
        CHECK(!has(0) && !has(1) && has(2) && !has(3) && has(4) && has(5) && has(6) && !has(8) && has(9) && !has(10) && has(11) && has(12) && tap(U, S, Btn::Picked, -1, 6) && S.lassoLean);
        CHECK(tap(U, S, Btn::Picked, -1, 2) && has(3) && tap(U, S, Btn::Picked, -1, 5) && !S.picked());
        CHECK(has(3) && tap(U, S, Btn::Picked, -1, 3) && S.pickedCount() == 1 && S.undo());
        S.unpick();
        U.tick(S, t);
        S.pointer(app::Down, 1, x + 40, y, 1.f, t += 500);
        S.pointer(app::Up, 1, x + 40, y, 1.f, t += 8);
        CHECK(S.pickedCount() == 1);
        S.unpick();
        // os botões não saem do ecrã, e com o painel à direita ficam do outro lado dele
        const ui::Box l = U.boxOf(S, Btn::Picked, -1, 0);
        U.toolsRight = true;
        const ui::Box r = U.boxOf(S, Btn::Picked, -1, 0), panel = U.boxOf(S, Btn::Lasso);
        CHECK(l.x > 0 && l.y > 0 && r.x + r.w < panel.x);
        U.toolsRight = false;
        S.tool = app::Tool::Pen;
        CHECK(U.boxOf(S, Btn::Picked).w == 0);
    }

    // importar imagens
    {
        Phone phone;
        U.photos = &phone;
        const auto bring = [&] { return tap(U, S, Btn::Menu) && U.popup() == ui::Popup::Main && tap(U, S, Btn::Item, -1, 0); };
        CHECK(bring() && U.popup() == ui::Popup::Photos && phone.asked);
        CHECK(U.boxOf(S, Btn::Photo).w == 0 && tap(U, S, Btn::PhotoAsk));  // sem autorização só há o pedido
        phone.ok = true;
        U.tick(S, t);
        const auto shot = [&](const char* name) {
            std::vector<uint8_t> px(static_cast<size_t>(W) * H * 4, 90);
            U.draw(px.data(), W * 4, S);
            if (argc <= 9) return;
            FILE* f = std::fopen((std::string(argv[9]) + "/" + name + ".ppm").c_str(), "wb");
            if (!f) return;
            std::fprintf(f, "P6 %d %d 255\n", W, H);
            for (int i = 0; i < W * H; ++i) std::fwrite(&px[static_cast<size_t>(i) * 4], 1, 3, f);
            std::fclose(f);
        };
        const auto finish = [&] { for (int i = 0; i < 2000 && U.popup() == ui::Popup::Photos; ++i) { std::this_thread::sleep_for(std::chrono::milliseconds(1)); U.tick(S, t += 16); } };
        // deslizar a lista não escolhe nada, e o que fica fora dela não se toca
        const ui::Box first = U.boxOf(S, Btn::Photo, -1, 0);
        drag(U, S, first.x + 30, first.y + 150, first.x + 30, first.y + 20);
        CHECK(U.boxOf(S, Btn::Photo, -1, 0).h < first.h && U.boxOf(S, Btn::PhotoDone).w == 0);
        drag(U, S, first.x + 30, first.y + 20, first.x + 30, first.y + 300);
        CHECK(U.boxOf(S, Btn::Photo, -1, 0) .h == first.h);
        // uma imagem: entra no frame atual, já agarrada pelo laço
        const int frames = S.length();
        const auto here = [&] { const int64_t d = S.project()->doc.layers[static_cast<size_t>(S.layer())].drawingAt(S.frame()); return d < 0 ? size_t{0} : S.project()->doc.drawings.at(d).strokes.size(); };
        const size_t before = here();
        CHECK(tap(U, S, Btn::Photo, -1, 0) && tap(U, S, Btn::PhotoDone));
        finish();
        CHECK(U.popup() == ui::Popup::None && S.length() == frames && S.picked() && S.tool == app::Tool::Lasso);
        CHECK(here() == before + 1);
        S.unpick();
        CHECK(S.undo() && here() == before);
        S.unpick();
        // um vídeo: diz o que é, e vai para uma camada só dele por baixo da atual, a durar o mesmo que durava
        while (S.addLayer() && S.layerCount() < 3) {}
        const size_t l = static_cast<size_t>(S.layer());
        const int64_t mine = S.project()->doc.layers[l].id;
        const std::vector<int64_t> was = S.project()->doc.layers[l].frames;
        const int layers = S.layerCount(), at = S.frame();
        bring();
        shot("escolher");
        U.back(S);
        tap(U, S, Btn::Menu);
        shot("menu");
        CHECK(tap(U, S, Btn::Item, -1, 1) && U.popup() == ui::Popup::Zip);
        shot("zip");
        CHECK(tap(U, S, Btn::ZipFiles) && phone.browsed);
        U.back(S);
        bring();
        CHECK(tap(U, S, Btn::Photo, -1, 4) && U.popup() == ui::Popup::Film && U.seeking() && U.boxOf(S, Btn::FilmLayer).w == 0);
        U.offer(S, U.takeSeek()(), t);
        shot("video");
        CHECK(tap(U, S, Btn::FilmLayer) && U.waitingImport());
        shot("a_importar");
        CHECK(U.touch(S, app::Down, 1, 800, 700, t));  // a folha não se toca
        U.touch(S, app::Up, 1, 800, 700, t + 20);
        const uint64_t revision = S.revision();
        for (int i = 0; i < 20; ++i) { std::this_thread::sleep_for(std::chrono::milliseconds(1)); U.tick(S, t += 1); if (i == 2) CHECK(S.layerCount() == layers && S.revision() == revision); }  // nada aparece até ao fim
        finish();
        CHECK(U.popup() == ui::Popup::None && S.layerCount() == layers + 1 && S.frame() == at && S.project()->doc.layers[l + 1].id == mine && S.layer() == static_cast<int>(l) + 1);
        const pdoc::Layer film = S.project()->doc.layers[l];
        const size_t frames12 = static_cast<size_t>(3 * S.fps());
        CHECK(film.name == "Praia" && film.frames.size() == frames12 && film.timing == pdoc::TimeFree && film.start == at);  // independente, para nunca se desencontrar do som
        for (int64_t i = 0; i <= at + static_cast<int64_t>(frames12); ++i) CHECK((S.document().drawingAt(film, i) >= 0) == (i >= at && i < at + static_cast<int64_t>(frames12)));
        CHECK(S.undo() && S.layerCount() == layers && S.redo() && S.layerCount() == layers + 1 && S.undo());
        // parar a meio não deixa nada
        bring(); tap(U, S, Btn::Photo, -1, 4); U.offer(S, U.takeSeek()(), t); tap(U, S, Btn::FilmLayer);
        for (int i = 0; i < 5; ++i) U.tick(S, t += 1);
        CHECK(tap(U, S, Btn::PhotoStop) && !U.waitingImport() && S.layerCount() == layers && S.images() == 0);
        // sem espaço diz-se antes de começar; um ficheiro que não presta também se diz; e quem fecha a meio da leitura já não o recebe
        U.room = [] { return int64_t{1} << 20; };
        bring(); tap(U, S, Btn::Photo, -1, 4); U.offer(S, U.takeSeek()(), t); tap(U, S, Btn::FilmLayer);
        CHECK(!U.waitingImport() && U.popup() == ui::Popup::None);
        U.room = nullptr;
        U.reading(S); U.offer(S, nullptr, t); CHECK(U.popup() == ui::Popup::None);
        U.reading(S); U.back(S); U.tick(S, t += 16); U.offer(S, std::make_shared<Clip>(), t); CHECK(U.popup() == ui::Popup::None);
        while (S.layer() > static_cast<int>(l)) S.setLayer(S.layer() - 1);
        CHECK(S.project()->doc.layers[l].id == mine);
        // uma que não se abre: entram as outras; e voltar atrás a meio pára
        phone.broken = 101;
        bring();
        for (const int i : {0, 1, 3}) CHECK(tap(U, S, Btn::Photo, -1, i));
        tap(U, S, Btn::PhotoDone);
        finish();
        int with = 0;
        for (const int64_t d : S.project()->doc.layers[l].frames) if (d >= 0 && !S.project()->doc.drawings.at(d).strokes.empty()) ++with;
        CHECK(with == 2);
        CHECK(S.undo() && S.project()->doc.layers[l].frames == was);
        bring();
        for (int i = 5; i < 15; ++i) tap(U, S, Btn::Photo, -1, i);
        tap(U, S, Btn::PhotoDone);
        CHECK(U.back(S) && U.popup() == ui::Popup::None && S.isOpen());
        CHECK(!U.back(S));

        // com a galeria do próprio telemóvel não há painel: fecha-se e fica só o que se escolheu
        phone.device = true; phone.broken = -1;
        const auto none = [&] { return U.popup() == ui::Popup::None && !U.waitingImport(); };
        CHECK(bring() && none() && phone.waiting && !phone.single && U.busy());
        U.tick(S, t += 16);
        CHECK(none());
        phone.waiting = false;  // voltou-se sem escolher nada
        U.tick(S, t += 16);
        CHECK(none() && !U.seeking());
        bring(); phone.waiting = false; phone.picks = {{101, "b.jpg", 20, -1}, {102, "a.jpg", 10, -1}};
        U.tick(S, t += 16);
        CHECK(U.waitingImport());
        finish();
        with = 0;
        for (const int64_t d : S.project()->doc.layers[l].frames) if (d >= 0 && !S.project()->doc.drawings.at(d).strokes.empty()) ++with;
        CHECK(with >= 2 && S.undo() && S.project()->doc.layers[l].frames == was);
        S.unpick();
        bring(); phone.waiting = false; phone.picks = {{7, "praia.mp4", 0, 65000}};
        U.tick(S, t += 16);
        CHECK(U.popup() == ui::Popup::Film && U.seeking());
        U.takeSeek(); U.back(S);
        // acabada de autorizar, o painel que pedia a autorização dá lugar à galeria
        phone.ok = false;
        CHECK(bring() && U.popup() == ui::Popup::Photos);
        phone.ok = true;
        U.tick(S, t += 16);
        CHECK(none() && phone.waiting);
        phone.waiting = false; phone.picks.clear();
        U.tick(S, t += 16);

        // o botão da referência: escolhe-se uma imagem, que fica numa janela; depois só mostra e esconde
        std::remove(reference::beside(S.project()->path()).c_str());
        CHECK(tap(U, S, Btn::Reference) && phone.waiting && phone.single);
        phone.waiting = false; phone.picks = {{103, "gato.jpg", 0, -1}};
        const uint64_t drawn = S.revision();
        for (int i = 0; i < 500 && !U.reference().shown(); ++i) { std::this_thread::sleep_for(std::chrono::milliseconds(1)); U.tick(S, t += 16); }
        CHECK(U.reference().shown() && S.revision() == drawn);
        const ui::Box r = U.reference().box();
        shot("referencia");
        const float mx = r.x + r.w * 0.5f, my = r.y + r.h * 0.5f;
        drag(U, S, mx, my, mx - 200, my + 60);
        CHECK(std::fabs(U.reference().box().x - r.x + 200) < 20 && S.revision() == drawn && !U.holding());
        CHECK(tap(U, S, Btn::Reference) && !U.reference().shown() && tap(U, S, Btn::Reference) && U.reference().shown() && !phone.waiting);
        // segurar escolhe outra
        const ui::Box rb = U.boxOf(S, Btn::Reference);
        U.touch(S, app::Down, 1, rb.x + 9, rb.y + 9, t += 500);
        U.tick(S, t += 600);
        U.touch(S, app::Up, 1, rb.x + 9, rb.y + 9, t += 10);
        CHECK(phone.waiting && U.reference().shown());
        phone.waiting = false; phone.picks.clear();
        U.tick(S, t += 16);
        // fechado e aberto outra vez, a imagem continua no projeto
        U.enter(S);
        CHECK(!U.reference().has());
        tap(U, S, Btn::Reference);
        for (int i = 0; i < 500 && !U.reference().shown(); ++i) { std::this_thread::sleep_for(std::chrono::milliseconds(1)); U.tick(S, t += 16); }
        CHECK(U.reference().shown() && !phone.waiting);
        U.enter(S);
        std::remove(reference::beside(S.project()->path()).c_str());
        // o resto do menu
        // arrumado nas definições (studio_desk_test trata delas): em baixo, à direita, com o pincel na timeline
        organize::Look moved;
        moved.bottom = moved.right = true;
        std::swap(moved.places[6], moved.places[4]);
        std::swap(moved.places[12], moved.places[0]);
        const auto centred = [&] { const ui::Box m = U.boxOf(S, Btn::Item, -1, 0); return std::fabs(m.x + m.w / 2 - W / 2) < 90; };
        CHECK(tap(U, S, Btn::Menu) && centred() && U.boxOf(S, Btn::Item, -1, 5).w <= 0 && U.back(S));
        U.setLook(moved);
        U.fit(S);
        tap(U, S, Btn::Layer, -1); if (U.popup() == ui::Popup::None) tap(U, S, Btn::Layer, S.layer());
        shot("camada");
        U.back(S);
        CHECK(twice());  // o tamanho abre junto do pincel, agora na timeline
        shot("tamanho");
        U.back(S);
        tap(U, S, Btn::More);
        shot("camadas");
        U.back(S);
        tap(U, S, Btn::Lasso);
        // tudo continua a funcionar no sítio novo, e o que se abre abre junto do botão
        CHECK(tap(U, S, Btn::Brush) && S.tool == app::Tool::Pen && tap(U, S, Btn::Menu) && U.popup() == ui::Popup::Main);
        U.back(S);
        U.setLook(organize::Look{});
        U.fit(S);
        { organize::Look bad; int twice[organize::kSlots] = {}; CHECK(!bad.arrange(twice) && bad == organize::Look{}); }
        CHECK(!U.takeLeaving() && tap(U, S, Btn::Menu) && tap(U, S, Btn::Item, -1, 4) && U.takeLeaving());
        // uma camada mais curta segura o último frame até ao fim: esses também se veem e se escolhem, e a pega fica no fim do que é dela
        {
            S.addLayer();
            const int mine_ = S.layer();
            for (int i = 0; i < 3; ++i) S.addFrame();
            S.setLayer(mine_ - 1);
            S.addLayer();
            const int top = S.layer();
            CHECK(S.length() >= 4 && tap(U, S, Btn::Frame, top, 3) && S.frame() == 3 && S.holdEnd() == 0);
            const ui::Box own = U.boxOf(S, Btn::Frame, top, 0), hold = U.boxOf(S, Btn::Hold);
            CHECK(hold.x < own.x + own.w + 20 && hold.x + hold.w > own.x + own.w - 4);
            CHECK(tap(U, S, Btn::Frame, top, 3) && U.popup() == ui::Popup::None);
            CHECK(S.holdStep(1) && S.holdEnd() == 1 && S.project()->doc.layers[static_cast<size_t>(top)].frames.size() == 2);
            S.setFrame(0);
            CHECK(S.bucketAt(1640 / 2.f, 360));
            S.setFrame(3);
            CHECK(S.bucketAt(1640 / 2.f, 360));  // desenhar mais à frente não apaga o que durava até lá
            const auto& fr = S.project()->doc.layers[static_cast<size_t>(top)].frames;
            CHECK(fr.size() == 4 && fr[2] == fr[0] && fr[3] != fr[0]);
        }
        U.photos = nullptr;
        S.tool = app::Tool::Pen;
    }

    // o medidor do zoom
    {
        meter::Zoom m;
        CHECK(!m.active() && m.finish("x").empty());
        for (int i = 0; i < 30; ++i) {
            m.touch(2, 1000 + i * 16);
            const double at = 1000.0 + i * 20 + (i == 29 ? 30 : 0);  // um quadro atrasado
            m.frame(at, at + (i == 29 ? 45 : 8), 3.0, i % 8 == 7 ? 4.0 : -1.0);
        }
        const std::string line = m.finish("GPU 16x");
        CHECK(line.find("Zoom ") == 0 && line.find("pior 45 ms") != std::string::npos);
        CHECK(line.find("CPU 3 ") != std::string::npos && line.find("GPU 4 ms") != std::string::npos && line.find("GPU 16x") != std::string::npos);
        CHECK(!m.active());
    }
    std::remove(file.c_str());
    std::printf(fails ? "%d falhas\n" : "studio_ui_test OK\n", fails);
    return fails ? 1 : 0;
}
