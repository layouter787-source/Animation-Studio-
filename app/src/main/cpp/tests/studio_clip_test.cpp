// Os vídeos do Studio: ler à frente da agulha, saltar no tempo, as cores, as miniaturas; pô-los no filme, cortar, separar o som, gravar e exportar.
#include <sys/stat.h>

#include <cstdio>
#include <fstream>

#include "fake_clip.hpp"
#include "studio_desk.hpp"
#include "studio_export.hpp"
#include "studio_ui.hpp"

using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

template <class F> static bool soon(F ok, int ms = 3000) {
    for (int i = 0; i < ms; ++i) { if (ok()) return true; std::this_thread::sleep_for(std::chrono::milliseconds(1)); }
    return false;
}
static int number(const std::shared_ptr<const clip::Shot>& s) { return s ? static_cast<int>(s->index) : -1; }
struct Phone : media::Source {  // uma galeria com dois vídeos
    std::vector<media::Entry> chosen;
    bool full = false;
    bool allowed() override { return true; }
    void ask() override {}
    void browse() override {}
    bool pick(bool) override { return true; }
    Choice picked(std::vector<media::Entry>* out) override { *out = chosen; return Choice::Made; }
    void refresh() override {}
    media::List list() override { return nullptr; }
    std::shared_ptr<const media::Thumb> thumb(int64_t) override { return nullptr; }
    bool news() override { return false; }
    bool read(int64_t, std::vector<uint8_t>*) override { return false; }
    std::shared_ptr<media::Reel> video(const media::Entry&) override { return nullptr; }
    bool fetch(const media::Entry& e, const std::string& path, int64_t, std::atomic<int>* part, const std::atomic<bool>&) override {
        if (full) return false;
        std::ofstream(path) << "video " << e.id;
        *part = 1000;
        return true;
    }
};
struct Book : out::Sink {
    std::vector<std::vector<uint8_t>>* all; int* fps; bool* heard;
    bool start(int, int, int f) override { *fps = f; return true; }
    void sound(std::shared_ptr<const sound::Mix> m, int64_t) override { *heard = m != nullptr; }
    bool frame(const std::vector<uint8_t>& px, int hold) override { while (hold--) all->push_back(px); return true; }
    bool finish() override { return true; }
};

int main(int argc, char** argv) {
    studio::pro::flag() = true;
    // 1. que imagem, e por onde se lá chega
    {
        FakeClip c(300, 8, 8);
        for (size_t i = 0; i < 300; ++i) CHECK(clip::indexAt(c.t, film::microseconds(sound::atFrame(static_cast<int64_t>(i), 30))) == i);
        CHECK(clip::indexAt(c.t, -5) == 0 && clip::indexAt(c.t, int64_t{1} << 40) == 299);
        CHECK(clip::stepTo(-1, 0, 0) == 0 && clip::stepTo(5, 7, 0) == 7 && clip::stepTo(5, 29, 0) == 15);  // para a frente, aos bocados
        CHECK(clip::stepTo(5, 95, 90) == 95 && clip::stepTo(5, 119, 90) == 90 && clip::stepTo(50, 45, 30) == 30);  // salta-se
        CHECK(clip::numberOf("video-12.mp4") == 12 && clip::numberOf(clip::nameOf(7)) == 7);
        for (const char* n : {"video-.mp4", "video-1/2.mp4", "video-../x.mp4", "projeto.studio", "video-1.mp4.x", "xvideo-1.mp4"}) CHECK(clip::numberOf(n) < 0);
    }
    // 2. copiar do descodificador e rodar: as mesmas cores de quem importa
    for (const int turn : {0, 90, 180, 270}) {
        std::vector<uint8_t> Y(20 * 14), U(20 * 7), V(20 * 7);
        for (size_t i = 0; i < Y.size(); ++i) Y[i] = static_cast<uint8_t>(40 + (i % 20) * 5 + i / 20 * 6);
        for (size_t i = 0; i < U.size(); ++i) { U[i] = 110; V[i] = 160; }
        yuv::Picture p;
        p.y = {Y.data(), 20, 1}; p.u = {U.data(), 20, 2}; p.v = {V.data(), 20, 2};
        p.x0 = 2; p.y0 = 2; p.w = 16; p.h = 10; p.bt = 601;
        clip::Shot s;
        clip::gather(p, turn, 1, &s);
        png::Image want;
        yuv::toRgba(p, turn, &want);
        const std::vector<uint8_t> got = clip::small(s, want.w, want.h);
        int worst = 0;
        for (size_t i = 0; i < got.size() && got.size() == want.rgba.size(); ++i) worst = std::max(worst, std::abs(got[i] - want.rgba[i]));
        CHECK(got.size() == want.rgba.size() && worst <= 2);
        clip::Shot half;
        clip::gather(p, turn, 2, &half);
        CHECK(half.w == 8 && half.h == 5 && half.c.size() == 4u * 3 * 2);
    }
    // 3. a andar: sempre a imagem certa, sem voltar a ler do princípio
    clip::opener() = [](const std::string&) { return std::make_shared<FakeClip>(300, 64, 36, 0, 300); };
    {
        std::atomic<uint64_t> news{0};
        clip::Player p("x", &news);
        p.want(0, true);
        CHECK(number(p.wait(2000)) == 0);
        FakeClip::skips() = 0;
        int late = 0;
        for (int i = 0; i < 90; ++i) {
            p.want(i * int64_t{1000000} / 30, true);
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
            bool exact = false;
            CHECK(p.shown(&exact) != nullptr);
            late += !exact;
        }
        CHECK(late <= 3 && FakeClip::skips() == 0);
        // salta para longe, para trás e para o fim
        for (const int i : {250, 249, 251, 10, 299, 0}) { p.want(i * int64_t{1000000} / 30, false); CHECK(number(p.wait(3000)) == i); }
        CHECK(soon([&] { return !p.working(); }));
        // a correr com o dedo: muda-se de ideias a meio e fica-se na última
        for (int i = 0; i < 280; i += 7) p.want(i * int64_t{1000000} / 30, false);
        p.want(200 * int64_t{1000000} / 30, false);
        CHECK(number(p.wait(3000)) == 200);
    }
    CHECK(FakeClip::alive() == 0);
    // um vídeo que não abre, ou que acaba antes do que diz, não prende ninguém
    clip::opener() = [](const std::string&) { return std::shared_ptr<clip::Source>(); };
    { std::atomic<uint64_t> news{0}; clip::Player p("x", &news); p.want(0, true); CHECK(!p.wait(2000) && p.broken() && !p.working()); }
    struct Short : FakeClip { using FakeClip::FakeClip; bool shot(size_t i, clip::Shot* s) override { return i < 50 && FakeClip::shot(i, s); } };
    clip::opener() = [](const std::string&) { return std::make_shared<Short>(60, 8, 8); };
    { std::atomic<uint64_t> news{0}; clip::Player p("x", &news); p.want(int64_t{1950000}, true); const int got = number(p.wait(3000)); CHECK(got >= 30 && got < 50); p.want(0, true); CHECK(number(p.wait(3000)) == 0); }
    // 4. poucos abertos de cada vez
    clip::opener() = [](const std::string&) { return std::make_shared<FakeClip>(300, 64, 36); };
    {
        clip::Booth b;
        bool late = false;
        for (int i = 0; i < 8; ++i) { b.turn(); b.look(i, 1, 0, &late); CHECK(b.open() <= 4); }
        for (int i = 0; i < 5; ++i) b.look(100 + i, 1, 0, &late);
        b.turn();
        CHECK(b.open() >= 5);  // os que estão à vista ao mesmo tempo ficam todos
        b.clear();
    }
    CHECK(soon([] { return FakeClip::alive() == 0; }));

    // 5. no Studio: escolhe-se na galeria, entra com o som
    const std::string dir = "/tmp/clip_test_" + std::to_string(::getpid());
    ::mkdir(dir.c_str(), 0700);
    std::ofstream(dir + "/video-999.mp4") << "sobra";
    app::Session S;
    S.setViewport(1280, 720);
    CHECK(S.create(dir + "/projeto.studio", 640, 360, 12, {{"name", "v"}}));
    ui::Ui U;
    U.density = 2.f;
    if (argc > 1) U.loadFont(argv[1]);
    U.layout(1280, 720);
    Phone phone;
    U.photos = &phone;
    U.enter(S);
    std::vector<uint8_t> px(1280 * 720 * 4);
    int64_t t = 1000;
    const auto look = [&](const char* name) {
        if (name) for (int i = 0; i < 40; ++i) { std::fill(px.begin(), px.end(), 0); U.draw(px.data(), 1280 * 4, S); std::this_thread::sleep_for(std::chrono::milliseconds(3)); }
        std::fill(px.begin(), px.end(), 0); U.draw(px.data(), 1280 * 4, S);
        if (argc > 2 && name) { std::ofstream f(std::string(argv[2]) + "/" + name + ".ppm", std::ios::binary); f << "P6 1280 720 255\n"; for (size_t i = 0; i < px.size(); i += 4) f.write(reinterpret_cast<const char*>(&px[i]), 3); }
    };
    const auto tapAt = [&](const ui::Box& b) { CHECK(b.w > 0); t += 400; U.touch(S, app::Down, 0, b.x + b.w / 2, b.y + b.h / 2, t); t += 40; U.touch(S, app::Up, 0, b.x + b.w / 2, b.y + b.h / 2, t); };
    using Act = ui::suite::Act;
    look(nullptr);
    tapAt(U.boxOf(S, ui::Btn::Studio));
    ui::suite::Suite& Z = U.studio();
    film::Reel& R = Z.reel();
    CHECK(Z.on() && clip::filesIn(dir).empty());  // o que sobrava foi-se
    R.chosen = R.film().lanes[0].pieces[0].id; R.erase(S);
    phone.chosen = {{5, "b.mp4", 20, 10000}, {4, "a.mp4", 10, 10000}};
    const auto bring = [&] { tapAt(Z.boxOf(S, Act::Add)); tapAt(Z.boxOf(S, Act::Picture)); };
    const auto settle = [&] { return soon([&] { t += 5; U.tick(S, t); return !U.waitingImport() && !U.busy(); }); };
    bring();
    CHECK(settle());
    const auto main = [&]() -> const std::vector<film::Piece>& { return R.film().lanes[0].pieces; };
    CHECK(main().size() == 2 && clip::filesIn(dir).size() == 2);
    if (main().size() != 2) return 1;
    CHECK(main()[0].name == "a" && main()[1].name == "b" && main()[0].kind == film::Video);  // pela ordem em que foram filmados
    CHECK(std::llabs(main()[0].length - 10 * film::kRate) < 100 && main()[0].video.w == 64 && main()[0].video.fps == 30 && main()[0].video.voice >= 0);
    CHECK(film::rate(R.film(), 12) == 30);
    look("a_dois");
    // sem espaço: nada muda
    phone.full = true; bring(); soon([&] { t += 5; U.tick(S, t); return !U.waitingImport(); });
    CHECK(main().size() == 2 && U.message().find("espaço") != std::string::npos);
    phone.full = false;

    // 6. o que se vê, e o som no sítio dele
    const int64_t K = film::kRate;
    film::Scene now = R.scene(S, K, {});
    CHECK(now.parts.size() == 1 && now.parts[0].file == main()[0].source && now.parts[0].us == 1000000 && now.parts[0].sheets.empty());
    CHECK(number(clip::booth().exact(now.parts[0].piece, now.parts[0].file, now.parts[0].us)) == 30);
    sound::Tracks heard = film::tracksOf(R.film(), S.document());
    CHECK(heard.size() == 1 && heard[0].clips.size() == 2);
    if (heard.size() == 1 && heard[0].clips.size() == 2) CHECK(heard[0].clips[0].start == K / 10 && heard[0].clips[0].from == 0 && heard[0].clips[0].length == main()[0].length - K / 10);
    // cortar não os desacerta
    R.chosen = main()[0].id; R.seek(2 * K);
    CHECK(R.cut(S) && main().size() == 3 && main()[1].from == 2 * K && main()[1].video.voice == main()[0].video.voice);
    now = R.scene(S, 2 * K + K / 30, {});
    CHECK(now.parts.size() == 1 && clip::indexAt(FakeClip(300, 8, 8).t, now.parts[0].us) == 61);
    heard = film::tracksOf(R.film(), S.document());
    CHECK(heard[0].clips.size() == 3 && heard[0].clips[1].start == 2 * K && heard[0].clips[1].from == 2 * K - K / 10);
    // separar o som: ouve-se igual, e o do vídeo cala-se
    CHECK(Z.boxOf(S, Act::Voice).w > 0 && Z.boxOf(S, Act::Draw).w > 0 && Z.boxOf(S, Act::Volume).w > 0);
    look("b_cortado");
    const int64_t cutId = main()[1].id;
    tapAt(Z.boxOf(S, Act::Voice));
    CHECK(R.piece(cutId)->video.voice < 0 && Z.boxOf(S, Act::Voice).w <= 0);
    const film::Lane& low = R.film().lanes.back().pieces.empty() ? R.film().lanes[R.film().lanes.size() - 2] : R.film().lanes.back();
    CHECK(low.sound && low.pieces.size() == 1 && low.pieces[0].start == 2 * K && low.pieces[0].from == 2 * K - K / 10 && low.pieces[0].length == R.piece(cutId)->length);
    look("c_separado");
    CHECK(R.undo(S) && R.piece(cutId)->video.voice >= 0);

    // 7. reproduzir: o seguinte já está aberto quando chega a vez dele
    R.seek(K);
    R.play(S, true, t);
    int late = 0, seen = 0;
    for (int i = 0; i < 90; ++i) {
        t += 33; U.tick(S, t);
        bool wait = false;
        clip::booth().turn();
        const film::Scene s = R.scene(S, R.shown(), {});
        for (const film::Part& p : s.parts) if (p.file >= 0) { clip::booth().look(p.piece, p.file, p.us, &wait); ++seen; }
        late += wait;
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }
    CHECK(seen == 90 && late <= 6);
    R.play(S, false, t);

    // 8. exportar: 30 por segundo, cada imagem uma vez e por ordem
    R.edit(S, [](film::Film& f) { f.lanes[0].pieces.resize(1); return true; });
    std::vector<std::vector<uint8_t>> all;
    int fps = 0; bool sounded = false;
    {
        auto sink = std::make_unique<Book>();
        sink->all = &all; sink->fps = &fps; sink->heard = &sounded;
        out::Exporter E;
        E.film(S, R.film(), 90, std::move(sink));
        out::Exporter::End end = out::Exporter::End::None;
        soon([&] { E.step(S, nullptr); end = E.poll(); return end != out::Exporter::End::None; }, 20000);
        CHECK(end == out::Exporter::End::Done);
    }
    CHECK(fps == 30 && all.size() == 60 && sounded);
    const yuv::Weights k = yuv::weights(709, false);
    for (size_t i = 0; i < all.size(); ++i) {
        const uint8_t* c = &all[i][(45 * 160 + 80) * 4];
        CHECK(std::abs(c[2] - k.y * (FakeClip::light(i) - 16)) < 2.5);
    }

    // 9. grava-se, abre-se igual; o que já não se usa sai do disco
    const std::vector<uint8_t> film = S.document().film;
    CHECK(S.document().filmBlobs.size() == 1 && S.save());
    S.close();
    CHECK(S.open(dir + "/projeto.studio"));
    U.enter(S);
    look(nullptr);
    tapAt(U.boxOf(S, ui::Btn::Studio));
    CHECK(film::encode(R.film()) == film && main().size() == 1 && clip::filesIn(dir).size() == 1);
    CHECK(film[0] == 2);
    { film::Film f = R.film(); f.lanes[0].pieces.clear(); CHECK(film::encode(f)[0] == 1); }

    // 10. as miniaturas aparecem sozinhas
    int w = 0, h = 0;
    const std::string path = dir + "/" + clip::nameOf(main()[0].source);
    CHECK(soon([&] { return clip::stills().at(path, 5000000, &w, &h) != nullptr; }) && h == clip::Stills::kTall);
    CHECK(soon([&] { return clip::stills().close(path, 3000000, 200, &w, &h) != nullptr; }) && h == 200 && w > clip::Stills::kTall);  // e uma só, vista de perto
    CHECK(soon([&] { return !clip::stills().working(); }) && clip::stills().close(path, 3000000, 200, &w, &h) != nullptr);
    CHECK(!clip::stills().close("nao-existe.mp4", 0, 200, &w, &h) && soon([&] { return !clip::stills().working(); }));
    U.studio().drop();
    clip::booth(true).clear();
    CHECK(soon([] { clip::booth().turn(); clip::booth(true).turn(); return FakeClip::alive() == 0; }));
    S.close();
    // 11. levar o projeto para outro lado leva os vídeos
    {
        const std::string zip = dir + "/p.zip";
        std::vector<std::pair<std::string, std::string>> files{{"projeto.studio", dir + "/projeto.studio"}};
        for (const std::string& v : clip::filesIn(dir)) files.push_back({v, dir + "/" + v});
        CHECK(files.size() == 2 && zip::pack(zip, files));
        const auto reel = media::ZipReel::open(zip, "p");
        CHECK(reel && !reel->project.empty() && reel->videos.size() == 1);
        if (reel && !reel->videos.empty()) { std::ifstream f(reel->project + "." + reel->videos[0]); std::string s; std::getline(f, s); CHECK(s.rfind("video ", 0) == 0); }
        const std::string root = dir + "/raiz";
        ::mkdir(root.c_str(), 0700);
        shelf::Shelf shelf(root);
        ui::Ui V; app::Session T;
        const std::string id = shelf.reserve();
        safety::copyFile(dir + "/projeto.studio", shelf.file(id));
        safety::copyFile(dir + "/" + files[1].first, shelf.folder(id) + "/" + files[1].first);
        const std::string twin = shelf.duplicate(id, "outro");
        CHECK(!twin.empty() && clip::filesIn(shelf.folder(twin)).size() == 1);
    }
    (void)!std::system(("rm -rf " + dir).c_str());
    if (!fails) std::printf("studio_clip_test OK\n");
    return fails ? 1 : 0;
}
