// Desenhar por cima de um vídeo: a animação nasce por cima dele e do tamanho dele, no flipbook vê-se e ouve-se o filme que lá está por baixo,
// e rolar os frames mostra e ouve tudo como se tocasse. Também com um vídeo de dez minutos.
#include <sys/stat.h>

#include <chrono>
#include <cstdio>
#include <fstream>

#include "fake_clip.hpp"
#include "studio_ui.hpp"

using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

template <class F> static bool soon(F ok, int ms = 5000) {
    for (int i = 0; i < ms; ++i) { if (ok()) return true; std::this_thread::sleep_for(std::chrono::milliseconds(1)); }
    return false;
}
template <class F> static double took(F f) {
    const auto a = std::chrono::steady_clock::now();
    f();
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count();
}
struct Phone : media::Source {
    std::vector<media::Entry> chosen;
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
    bool fetch(const media::Entry& e, const std::string& path, int64_t, std::atomic<int>* part, const std::atomic<bool>&) override { std::ofstream(path) << "video " << e.id; *part = 1000; return true; }
};
struct Tape : sound::Speaker {  // um altifalante que se puxa à mão
    static std::function<void(float*, int)>& fill() { static std::function<void(float*, int)> f; return f; }
    static std::atomic<bool>& on() { static std::atomic<bool> b{false}; return b; }
    bool start(std::function<void(float*, int)> f) override { fill() = std::move(f); on() = true; return true; }
    void stop() override { on() = false; }
    int64_t heard() override { return 0; }
    static float loud(int n) { std::vector<float> v(static_cast<size_t>(n) * 2, 0.f); fill()(v.data(), n); float m = 0.f; for (const float x : v) m = std::max(m, std::fabs(x)); return m; }
};

static void run(int seconds) {
    clip::opener() = [seconds](const std::string&) { return std::make_shared<FakeClip>(seconds * 30, 64, 36); };
    const std::string dir = "/tmp/overlay_test_" + std::to_string(::getpid()) + "_" + std::to_string(seconds);
    ::mkdir(dir.c_str(), 0700);
    app::Session S;
    S.sound().speaker(std::make_unique<Tape>());
    S.setViewport(1640, 720);
    CHECK(S.create(dir + "/p.studio", 1280, 720, 30, {{"name", "v"}}));
    ui::Ui U;
    U.density = 2.f;
    U.layout(1640, 720);
    Phone phone;
    phone.chosen = {{4, "a.mp4", 10, seconds * 1000}};
    U.photos = &phone;
    U.enter(S);
    std::vector<uint8_t> px(1640 * 720 * 4);
    int64_t t = 1000;
    const auto look = [&] { std::fill(px.begin(), px.end(), 0); U.draw(px.data(), 1640 * 4, S); };
    using Act = ui::suite::Act;
    using ui::Btn;
    const auto tapAt = [&](const ui::Box& b) { CHECK(b.w > 0); t += 400; U.touch(S, app::Down, 0, b.x + b.w / 2, b.y + b.h / 2, t); t += 40; U.touch(S, app::Up, 0, b.x + b.w / 2, b.y + b.h / 2, t); };
    const auto settle = [&] { return soon([&] { t += 5; U.tick(S, t); return !U.waitingImport() && !U.busy(); }, 20000); };
    look();
    tapAt(U.boxOf(S, Btn::Studio));
    ui::suite::Suite& Z = U.studio();
    film::Reel& R = Z.reel();
    CHECK(Z.on());
    R.chosen = R.film().lanes[0].pieces[0].id;
    R.erase(S);
    tapAt(Z.boxOf(S, Act::Add)); tapAt(Z.boxOf(S, Act::Picture));
    CHECK(settle());
    CHECK(R.film().lanes[0].pieces.size() == 1 && R.film().lanes[0].pieces[0].kind == film::Video);
    if (R.film().lanes[0].pieces.empty()) { ++fails; return; }
    const int64_t K = film::kRate, video = R.film().lanes[0].pieces[0].id, length = R.film().lanes[0].pieces[0].length;

    // 1. desenhar: nasce por cima, começa e acaba com o vídeo, e abre-se no frame da agulha
    R.chosen = video;
    const int64_t here = seconds * K / 2;
    R.seek(here);
    const size_t before = S.document().parked.size();
    std::printf("%d s: abrir o desenho por cima %.1f ms\n", seconds, took([&] { tapAt(Z.boxOf(S, Act::Draw)); U.tick(S, t += 16); }));
    CHECK(!Z.on() && S.document().parked.size() == before + 1);
    const int64_t made = S.document().number;
    CHECK(R.film().lanes.size() >= 2 && R.film().lanes[1].pieces.size() == 1 && R.film().lanes[1].pieces[0].source == made && R.film().lanes[1].pieces[0].kind == film::Animation);
    CHECK(R.film().lanes[1].pieces[0].start == 0 && std::llabs(R.film().lanes[1].pieces[0].length - length) <= K / 30);
    CHECK(S.length() == seconds * 30 && S.layerCount() == 1);
    CHECK(S.frame() == seconds * 15);

    // 2. por trás da folha está o vídeo, na imagem certa
    CHECK(S.backdrop.filmed(S.document()));
    const auto under = [&](int64_t f) { return S.backdrop.at(S.document(), S.field(), S.fps(), f, S.seen()); };
    film::Scene now = under(S.frame());
    CHECK(now.parts.size() == 1 && now.parts[0].file >= 0 && now.parts[0].us == film::microseconds(sound::atFrame(S.frame(), 30)));
    look();
    CHECK(U.boxOf(S, Btn::Solid, 0).w > 0.f);

    // 3. ouve-se o som dele
    const sound::Tracks songs = S.backdrop.songs(S.document(), S.fps());
    CHECK(songs.size() == S.tracks().size() + 1 && !songs.empty() && songs.back().clips.size() == 1);
    if (!songs.empty() && !songs.back().clips.empty()) CHECK(songs.back().clips[0].start == K / 10);
    CHECK(soon([&] { return S.sound().mix() != nullptr; }));

    // 4. desenha-se a meio, sem espera, e desfaz-se
    const auto stroke = [&] {
        t += 400;
        S.pointer(app::Down, 1, 700, 250, 1.f, t);
        for (int i = 1; i <= 20; ++i) S.pointer(app::Move, 1, 700 + i * 10.f, 250 + i * 3.f, 1.f, t += 8);
        S.pointer(app::Up, 1, 900, 310, 1.f, t += 8);
        for (int i = 0; i < 4; ++i) { S.tick(t += 200); U.tick(S, t); }
    };
    const double first = took(stroke), second = took(stroke);
    std::printf("%d s: primeiro traço a meio %.1f ms, o seguinte %.1f ms\n", seconds, first, second);
    const auto strokes = [&] { size_t n = 0; for (const auto& d : S.document().drawings) n += d.second.strokes.size(); return n; };
    CHECK(strokes() == 2);
    CHECK(first < 700 && second < 300);
    CHECK(S.undo() && S.undo() && strokes() == 0 && S.redo() && strokes() == 1);
    CHECK(S.length() == seconds * 30);

    // 5. rolar a linha do tempo: o frame anda com o dedo, sem parar em cada um, e ouve-se; largar em andamento continua um pouco
    S.setFrame(seconds * 15);
    U.tick(S, t += 16);
    look();
    const ui::Box strip = U.boxOf(S, Btn::Solid, 1, S.frame());
    CHECK(strip.w > 0.f);
    const auto roll = [&](float from, float step, int many) {
        const float y = strip.y + strip.h * 0.5f;
        U.touch(S, app::Down, 0, from, y, t += 400);
        double worst = 0;
        std::vector<int> seen{S.frame()};
        for (int i = 1; i <= many; ++i) {
            worst = std::max(worst, took([&] { U.touch(S, app::Move, 0, from + step * static_cast<float>(i), y, t += 16); U.tick(S, t); look(); }));
            if (S.frame() != seen.back()) seen.push_back(S.frame());
        }
        std::printf("%d s: rolar, pior imagem %.1f ms, %zu frames vistos\n", seconds, worst, seen.size());
        CHECK(worst < 120);
        return seen;
    };
    const int start = S.frame();
    std::vector<int> seen = roll(900, -12, 30);
    CHECK(seen.size() > 4 && S.frame() > start);
    CHECK(U.waiting() && !S.playing());
    CHECK(soon([] { return Tape::on().load(); }));
    if (Tape::on()) { float most = 0.f; for (int i = 0; i < 20; ++i) most = std::max(most, Tape::loud(480)); CHECK(most > 0.02f); }
    const int let = S.frame();
    U.touch(S, app::Up, 0, 900 - 12 * 30, strip.y + strip.h * 0.5f, t += 4);
    int turns = 0;
    while (U.waiting() && ++turns < 400) { U.tick(S, t += 16); }
    CHECK(S.frame() > let && turns < 200 && S.frame() < S.length());
    CHECK(soon([] { return !Tape::on().load(); }));  // parou: cala-se
    seen = roll(400, 14, 20);  // para trás
    U.touch(S, app::Up, 0, 400 + 14 * 20, strip.y + strip.h * 0.5f, t += 200);
    U.tick(S, t += 16);
    for (size_t i = 1; i < seen.size(); ++i) CHECK(seen[i] < seen[i - 1]);
    for (int i = 0; i < 400 && U.waiting(); ++i) U.tick(S, t += 16);

    // 6. esconder o vídeo tira a imagem e o som; mostrar devolve-os
    const auto more = [&] { tapAt(U.boxOf(S, Btn::More)); tapAt(U.boxOf(S, Btn::Item, -1, 5)); U.tick(S, t += 16); };
    more();
    CHECK(!S.backdrop.shown && under(S.frame()).parts.empty() && !S.sound().mix());
    more();
    CHECK(S.backdrop.shown && soon([&] { return S.sound().mix() != nullptr; }));

    // 7. voltar ao editor e tocar outra vez em Desenhar abre o mesmo desenho; desfazer lá tira-o do filme
    tapAt(U.boxOf(S, Btn::Studio));
    CHECK(Z.on());
    R.chosen = video; R.seek(K);
    look();
    const size_t held = S.document().parked.size();
    tapAt(Z.boxOf(S, Act::Draw)); U.tick(S, t += 16);
    CHECK(!Z.on() && S.document().number == made && S.document().parked.size() == held && S.frame() == 30);

    // 8. um vídeo cortado, acelerado e mais à frente no filme: a imagem e o som continuam acertados
    tapAt(U.boxOf(S, Btn::Studio));
    R.edit(S, [&](film::Film& f) {
        film::Piece* v = film::pieceOf(f, video);
        v->from = K; v->speed = 2000; v->length = (length - K) / 2;
        return true;
    });
    for (const int64_t at : {int64_t{0}, K / 3, K}) {
        const film::Scene film = R.scene(S, at, {});
        const film::Scene low = under(sound::frameAt(at, 30));
        CHECK(!film.parts.empty() && !low.parts.empty());
        if (!film.parts.empty() && !low.parts.empty()) CHECK(std::llabs(film.parts[0].us - low.parts[0].us) < 40000 && film.parts[0].file == low.parts[0].file);
    }

    // 9. grava-se e abre-se igual
    CHECK(S.save());
    S.close();
    U.studio().drop();
    clip::booth().clear();
    CHECK(S.open(dir + "/p.studio"));
    U.enter(S);
    CHECK(S.document().number == made || S.document().animation(made));
    S.close();
    for (const std::string& v : clip::filesIn(dir)) std::remove((dir + "/" + v).c_str());
}

int main() {
    run(20);
    run(600);
    clip::opener() = nullptr;
    std::printf(fails ? "studio_overlay_test: %d falhas\n" : "studio_overlay_test OK\n", fails);
    return fails ? 1 : 0;
}
