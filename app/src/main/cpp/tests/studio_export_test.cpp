// Exportar: nomes, tamanhos, que frames se pintam, o fio que escreve (acabar, parar, falhar), as cores do vídeo e o ZIP do projeto.
#include <unistd.h>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>

#include "../studio_export.hpp"
#include "../studio_media.hpp"
#include "../studio_reel.hpp"
#include "../studio_yuv.hpp"

using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

struct Log { std::vector<int> holds; std::vector<std::vector<uint8_t>> pictures; int w = 0, h = 0, fps = 0; int64_t length = 0; bool finished = false, gone = false; };
struct Fake : out::Sink {
    Log* log; int failAt; int slow;
    Fake(Log* l, int f = -1, int ms = 0) : log(l), failAt(f), slow(ms) {}
    ~Fake() override { log->gone = true; }
    void sound(std::shared_ptr<const sound::Mix>, int64_t length) override { log->length = length; }
    bool start(int w, int h, int fps) override { log->w = w; log->h = h; log->fps = fps; return failAt != 0; }
    bool frame(const std::vector<uint8_t>& p, int hold) override {
        if (slow) std::this_thread::sleep_for(std::chrono::milliseconds(slow));
        log->holds.push_back(hold); log->pictures.push_back(p);
        return static_cast<int>(log->holds.size()) != failAt;
    }
    bool finish() override { return log->finished = true; }
};
struct Bare : Fake { using Fake::Fake; bool clear() const override { return true; } };
static void line(app::Session& s, float y, int64_t& t) {
    s.pointer(app::Down, 1, 40, y, 1.f, t += 500);
    for (int i = 1; i <= 20; ++i) s.pointer(app::Move, 1, 40.f + 12 * i, y, 1.f, t += 8);
    s.pointer(app::Up, 1, 280, y, 1.f, t += 8);
}

int main() {
    // ---- nomes e tamanhos ----
    CHECK(out::fileName("Cena 1/2: a \"fuga\"?") == "Cena 1-2- a -fuga--" && out::fileName(" ..") == "Animação" && out::fileName("Coração") == "Coração");
    const std::string longer = out::fileName(std::string(79, 'a') + "çççç");
    CHECK(longer.size() == 79);
    const auto size = [](int w, int h, int side) { const out::Frame f = out::frameFor(w, h, side); return std::to_string(f.w) + "x" + std::to_string(f.h); };
    CHECK(size(1920, 1080, 1080) == "1920x1080" && size(1080, 1920, 1080) == "1080x1920" && size(1080, 1920, 720) == "720x1280" && size(1080, 1080, 1080) == "1080x1080");
    CHECK(size(2560, 1080, 1080) == "1920x810" && size(640, 360, 1080) == "1920x1080" && size(1080, 1350, 720) == "720x900");
    for (int w = 64; w < 3000; w += 173) for (int h = 64; h < 3000; h += 131) for (const int side : {720, 1080}) {
        const out::Frame f = out::frameFor(w, h, side);
        CHECK(f.w % 2 == 0 && f.h % 2 == 0 && std::min(f.w, f.h) <= side && std::max(f.w, f.h) <= side * 16 / 9);
        // a folha enche a imagem toda, sem uma beira de fora
        CHECK(f.view.ox < 0.01f && f.view.oy < 0.01f && f.view.ox + f.view.scale * w > f.w - 0.01f && f.view.oy + f.view.scale * h > f.h - 0.01f);
    }

    // ---- um projeto: 1 desenho por 3 frames, 1 por 2, 1 vazio ----
    const std::string path = "/tmp/studio_export_" + std::to_string(::getpid()) + ".studio";
    app::Session S;
    CHECK(S.create(path, 320, 180, 12));
    S.setViewport(320, 180);
    S.setView(Xform{});
    S.tool = app::Tool::Pen; S.color = 0xFFFF0000u; S.width = 12;
    int64_t t = 1000;
    line(S, 40, t);
    S.holdStep(1); S.holdStep(1);
    S.selectCell(S.layer(), 2); S.addFrame(); line(S, 90, t); S.holdStep(1);
    S.selectCell(S.layer(), 4); S.addFrame();
    CHECK(S.length() == 6);
    const std::vector<out::Take> takes = out::takesOf(S.project()->doc);
    CHECK(takes.size() == 3 && takes[0].frame == 0 && takes[0].hold == 3 && takes[1].frame == 3 && takes[1].hold == 2 && takes[2].hold == 1);

    const auto run = [&](out::Exporter& e, const out::Paint& paint) {
        out::Exporter::End end = out::Exporter::End::None;
        for (int i = 0; i < 5000 && end == out::Exporter::End::None; ++i) { if (!e.step(S, paint)) std::this_thread::sleep_for(std::chrono::milliseconds(1)); end = e.poll(); }
        return end;
    };
    const auto run2 = [&](out::Exporter& e, const out::PaintFilm& paint) {
        out::Exporter::End end = out::Exporter::End::None;
        for (int i = 0; i < 5000 && end == out::Exporter::End::None; ++i) { if (!e.step(S, nullptr, paint)) std::this_thread::sleep_for(std::chrono::milliseconds(1)); end = e.poll(); }
        return end;
    };
    {   // na CPU: a linha está onde se desenhou, ao tamanho do vídeo
        Log log; out::Exporter e;
        e.film(S, 720, std::make_unique<Fake>(&log));
        CHECK(e.active() && e.total() == 6);
        CHECK(run(e, nullptr) == out::Exporter::End::Done && !e.active() && e.written() == 6 && log.finished && log.gone);
        CHECK(log.w == 1280 && log.h == 720 && log.fps == 12 && log.holds == (std::vector<int>{3, 2, 1}));
        const auto red = [&](size_t i, int x, int y) { const uint8_t* p = &log.pictures[i][(static_cast<size_t>(y) * 1280 + x) * 4]; return p[0] > 200 && p[1] < 60 && p[3] == 255; };
        CHECK(red(0, 640, 160) && !red(0, 640, 360) && red(1, 640, 360) && !red(1, 640, 160) && !red(2, 640, 160) && log.pictures[2][0] == 255);
    }
    {   // com quem pinte por fora; se ele falhar a meio, a CPU continua
        Log log; out::Exporter e;
        int calls = 0;
        e.film(S, 720, std::make_unique<Fake>(&log));
        CHECK(run(e, [&](app::Session&, int64_t, const Xform&, int w, int h, bool, std::vector<uint8_t>* p) { p->assign(static_cast<size_t>(w) * h * 4, 7); return ++calls == 1; }) == out::Exporter::End::Done);
        CHECK(calls == 2 && log.pictures.size() == 3 && log.pictures[0][0] == 7 && log.pictures[1][0] == 255);
    }
    for (const int at : {0, 1, 3}) {  // sem espaço, sem codificador...
        Log log; out::Exporter e;
        e.film(S, 720, std::make_unique<Fake>(&log, at));
        CHECK(run(e, nullptr) == out::Exporter::End::Failed && !log.finished && log.gone && !e.active());
    }
    {   // parar não espera pelo resto, e volta-se a poder começar
        Log log; out::Exporter e;
        e.film(S, 720, std::make_unique<Fake>(&log, -1, 5));
        e.step(S, nullptr);
        e.stop();
        CHECK(log.gone && !log.finished && !e.active() && e.poll() == out::Exporter::End::None);
        e.task([] { return true; });
        CHECK(run(e, nullptr) == out::Exporter::End::Done && e.total() == 0);
        e.task([] { return false; });
        CHECK(run(e, nullptr) == out::Exporter::End::Failed);
    }

    // ---- o filme do modo Studio: o desenho parado 1 s, depois a andar durante 1 s, com som por baixo ----
    {
        film::Reel reel;
        reel.open(S);
        CHECK(reel.length() == film::kRate / 2);
        const int64_t id = reel.film().lanes[0].pieces[0].id;
        sound::Heard h;
        h.name = "Som"; h.file.assign(100, 1);
        const std::vector<int16_t> wave(96000, 900);
        CHECK(h.pcm->begin("/tmp") && h.pcm->add(wave.data(), 48000));
        h.pcm->end(true);
        CHECK(reel.add(S, h));
        Log log; out::Exporter e;
        e.film(S, reel.film(), 720, std::make_unique<Fake>(&log));
        CHECK(e.total() == 24);  // 1 s a 24: o som acaba depois da imagem
        CHECK(run(e, nullptr) == out::Exporter::End::Done && e.written() == 24 && log.finished && log.fps == 24 && log.w == 1280 && log.h == 720);
        CHECK(log.holds == (std::vector<int>{6, 4, 14}));  // o frame vazio e a folha em branco depois dele são a mesma imagem
        CHECK(log.length == 48000);
        const auto redAt = [&](const std::vector<uint8_t>& px, int y) { for (int x = 0; x < 1280; ++x) { const uint8_t* p = &px[(static_cast<size_t>(y) * 1280 + static_cast<size_t>(x)) * 4]; if (p[0] > 200 && p[1] < 60) return x; } return -1; };
        const int home = redAt(log.pictures[0], 160);
        CHECK(home > 100 && home < 200);
        // com movimento: cada imagem é outra, e anda sempre para a direita
        CHECK(reel.edit(S, [&](film::Film& f) { film::Piece* p = film::pieceOf(f, id); if (p) { motion::put(p->move, 0, {}); motion::put(p->move, 15, {100.f, 0.f, 1.f, 0.f, 1.f}); p->move.keys[0].ease = motion::Linear; } return p != nullptr; }));
        Log two; int calls = 0;
        e.film(S, reel.film(), 720, std::make_unique<Fake>(&two));
        CHECK(run2(e, [&](app::Session& s, const film::Scene& now, int w, int h, bool, std::vector<uint8_t>* px) { px->assign(static_cast<size_t>(w) * static_cast<size_t>(h) * 4, 255); cover::paintFilm(cover::shotOf(s, now), px->data(), w * 4, w, h); return ++calls < 4; }) == out::Exporter::End::Done);
        // sem o papel e com as guias
        const auto pixel = [](const std::vector<uint8_t>& px, int x, int y) { return &px[(static_cast<size_t>(y) * 1280 + static_cast<size_t>(x)) * 4]; };
        for (const bool studio : {false, true}) for (const bool guides : {false, true}) {
            Log bare, paper;
            for (Log* l : {&bare, &paper}) {
                std::unique_ptr<out::Sink> to;
                if (l == &bare) to = std::make_unique<Bare>(l); else to = std::make_unique<Fake>(l);
                if (studio) e.film(S, reel.film(), 720, std::move(to), guides); else e.film(S, 720, std::move(to), guides);
                CHECK(run(e, nullptr) == out::Exporter::End::Done && l->pictures.size() > 1);
            }
            const int x = redAt(paper.pictures[0], 160);
            CHECK(x > 0 && std::abs(x - redAt(bare.pictures[0], 160)) < 4 && pixel(bare.pictures[0], x + 4, 160)[3] == 255);
            CHECK(pixel(bare.pictures[0], 900, 600)[3] == 0 && pixel(paper.pictures[0], 900, 600)[3] == 255 && pixel(paper.pictures[0], 900, 600)[0] == 255);
            CHECK((pixel(bare.pictures[0], 900, 0)[3] > 200) == guides && (pixel(paper.pictures[0], 900, 0)[0] < 120) == guides);  // a linha do quadro
        }
        CHECK(calls == 4 && two.pictures.size() >= 8 && two.holds[0] == 1);
        for (int i = 0; i < 6; ++i) CHECK(std::abs(redAt(two.pictures[static_cast<size_t>(i)], 160) - home - i * 1280 * 100 / 320 / 6) < 8);
        int sum = 0;
        for (const int k : two.holds) sum += k;
        CHECK(sum == 24);
        reel.close(S);
    }

    // ---- cores: ida e volta, com linhas mais largas do que a imagem, intercaladas ou em planos ----
    for (const bool mixed : {true, false}) for (const int bt : {601, 709}) {
        constexpr int W = 16, H = 8, ROW = 24;
        std::vector<uint8_t> rgba(W * H * 4, 255), y(ROW * H, 1), c(ROW * H, 1);
        const uint8_t colours[4][3] = {{220, 30, 30}, {30, 200, 40}, {40, 50, 220}, {255, 255, 255}};
        for (int j = 0; j < H; ++j) for (int i = 0; i < W; ++i) std::copy(colours[i / 4], colours[i / 4] + 3, &rgba[static_cast<size_t>((j * W + i) * 4)]);
        yuv::Target to;
        to.y = y.data(); to.row = ROW;
        to.u = c.data(); to.v = mixed ? to.u + 1 : to.u + ROW * H / 2; to.colourRow = mixed ? ROW : ROW / 2; to.pixel = mixed ? 2 : 1;
        yuv::fromRgba(rgba.data(), W, H, bt, to);
        CHECK(y[W] == 1 && y[12] == 235);  // a folga fica como estava; o branco é 235
        yuv::Picture p;
        p.y = {y.data(), ROW, 1}; p.u = {to.u, to.colourRow, to.pixel}; p.v = {to.v, to.colourRow, to.pixel}; p.w = W; p.h = H; p.bt = bt;
        png::Image back;
        yuv::toRgba(p, 0, &back);
        int worst = 0;
        for (size_t i = 0; i < rgba.size(); ++i) worst = std::max(worst, std::abs(rgba[i] - back.rgba[i]));
        CHECK(worst <= 3);
    }

    // ---- o projeto num ZIP, e de volta, byte a byte ----
    CHECK(S.save());
    const std::string packed = path + ".zip";
    CHECK(zip::pack(packed, media::ZipReel::kProject, path));
    const std::string look = "unzip -tq '" + packed + "' > /dev/null 2>&1";
    const int seen = std::system(look.c_str());
    CHECK(seen == 0 || WEXITSTATUS(seen) == 127);  // outro programa também o abre (se houver um)
    const auto slurp = [](const std::string& p) { std::ifstream f(p, std::ios::binary); return std::string(std::istreambuf_iterator<char>(f), {}); };
    std::string own;
    {
        const std::shared_ptr<media::Reel> r = media::ZipReel::open(packed, "Cena");
        CHECK(r && !r->project.empty() && r->name == "Cena");
        if (r) { own = r->project; CHECK(slurp(own) == slurp(path) && !slurp(own).empty()); }
    }
    CHECK(::access(own.c_str(), F_OK) != 0 && ::access(packed.c_str(), F_OK) != 0);  // as cópias não ficam para trás
    CHECK(!zip::pack(packed, "x", path + ".nada") && ::access(packed.c_str(), F_OK) != 0);

    S.close();
    std::remove(path.c_str());
    std::remove((path + ".info").c_str());
    std::remove((path + ".copia").c_str());
    std::printf(fails ? "%d falhas\n" : "studio_export_test OK\n", fails);
    return fails ? 1 : 0;
}
