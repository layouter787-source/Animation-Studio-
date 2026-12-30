// A app inteira nas mãos de quem carrega em tudo: toques, arrastos, dois e três dedos, carregar e ficar, voltar, sair e voltar a entrar, rodar o ecrã,
// escrever, ao acaso, no flipbook, no editor de vídeo e no 3D, com projetos vazios e com projetos enormes. Nada pode fechar a app, nem deixá-la parada,
// e o projeto tem de se voltar a abrir.
// Sem argumentos faz a volta curta. <semente> <segundos> [caso]: anda até ao tempo acabar e diz o que demorou mais. DIZ=1 conta cada passo; LIMITE=100 diz os que passam disso.
#include <sys/stat.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <random>

#include "fake_clip.hpp"
#include "studio_desk.hpp"

using namespace studio;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static double ms() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static std::string doing;                       // o último gesto, para se saber onde parou
static std::atomic<double> since{0};            // desde quando se está nele (0 = em nada)
static constexpr double kStuck = 20000;         // mais do que isto num gesto: a app parou

struct Phone : media::Source {
    std::vector<media::Entry> chosen{{4, "a.mp4", 10, 20000}};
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
struct Mute : sound::Speaker {  // toca para ninguém, noutro fio, como o do telemóvel
    std::thread thread;
    std::atomic<bool> on{false};
    std::atomic<int64_t> n{0};
    bool start(std::function<void(float*, int)> f) override {
        stop();
        on = true; n = 0;
        thread = std::thread([this, f] { std::vector<float> v(960 * 2); while (on) { f(v.data(), 960); n += 960; for (const float x : v) if (!std::isfinite(x)) { std::printf("som estragado\n"); std::abort(); } std::this_thread::sleep_for(std::chrono::milliseconds(2)); } });
        return true;
    }
    void stop() override { on = false; if (thread.joinable()) thread.join(); }
    int64_t heard() override { return n; }
    ~Mute() override { stop(); }
};

constexpr const char* kCases[] = {"vazio", "enorme", "por cima de um vídeo de dez minutos", "3D", "do princípio"};
constexpr int kMany = 5;

struct Hand {
    std::mt19937 r;
    int64_t t = 1000;
    int w = 1640, h = 720;
    app::Session S;
    ui::Ui U;
    Phone phone;
    std::unique_ptr<desk::Desk> D;
    std::vector<uint8_t> px;
    double worst = 0;
    std::string said;
    int steps = 0, seed = 0;

    int any(int n) { return static_cast<int>(r() % static_cast<unsigned>(std::max(1, n))); }
    void feed(int action, int id, float x, float y) {
        if (D->making()) { D->workshop().touch(action, id, x, y, t); return; }
        if (D->atHome()) { D->home().touch(action, id, x, y, t); return; }
        if ((!S.strokeActive() || U.holding()) && U.touch(S, action, id, x, y, t)) return;
        if (U.holding()) {
            int first = 0; float fx = 0, fy = 0;
            if (action == app::Down && U.yieldToCanvas(S, x, y, t, &first, &fx, &fy)) S.beginNavigation(first, fx, fy, id, x, y, t);
            return;
        }
        S.pointer(action, id, x, y, 0.3f + static_cast<float>(any(70)) * 0.01f, t);
    }
    void show() {
        if (px.size() != static_cast<size_t>(w) * h * 4) px.assign(static_cast<size_t>(w) * h * 4, 0);
        if (D->making()) { D->workshop().layout(w, h); D->workshop().draw(px.data(), w * 4); }
        else if (D->atHome()) { D->home().layout(w, h); D->home().draw(px.data(), w * 4); }
        else { S.render(); U.layout(w, h); U.draw(px.data(), w * 4, S); }
    }
    void turn(int dt = 16) {
        t += dt;
        S.tick(t);
        if (S.isOpen()) U.tick(S, t);
        D->tick(t);
    }
    /** Um gesto, medido, com o que a app faz a seguir. */
    template <class F> void step(const std::string& what, F f) {
        doing = std::string(D->making() ? "3D" : D->atHome() ? "lista" : U.studio().on() ? "editor" : "flipbook") + ": " + what;
        if (std::getenv("DIZ")) { std::fprintf(stderr, "%d %s\n", steps, doing.c_str()); }
        const double a = ms();
        since = a;
        f();
        turn();
        show();
        since = 0;
        const double b = ms() - a;
        ++steps;
        if (static const char* const slow = std::getenv("LIMITE"); slow && b > std::atof(slow)) std::printf("  %.0f ms %s (semente %d, passo %d)\n", b, doing.c_str(), seed, steps - 1);
        if (b > worst) { worst = b; said = doing + " (passo " + std::to_string(steps - 1) + ")"; }
    }
    void press(float x, float y, int held = 30) { t += 60; feed(app::Down, 0, x, y); for (int i = 0; i < held; i += 100) turn(std::min(100, held - i)); feed(app::Up, 0, x, y); }
    void slide(int fingers, float x, float y, float dx, float dy, int many) {
        t += 60;
        for (int i = 0; i < fingers; ++i) feed(app::Down, i, x + static_cast<float>(i) * 90.f, y);
        for (int k = 1; k <= many; ++k) {
            t += 12;
            for (int i = 0; i < fingers; ++i) feed(app::Move, i, x + static_cast<float>(i) * 90.f + dx * static_cast<float>(k) * (i ? 1.3f : 1.f), y + dy * static_cast<float>(k));
            if (k % 3 == 0) turn(1);
        }
        for (int i = 0; i < fingers; ++i) feed(app::Up, i, x + static_cast<float>(i) * 90.f + dx * static_cast<float>(many), y + dy * static_cast<float>(many));
    }
    std::string aimed;
    ui::Box button() {
        for (int go = 0; go < 60; ++go) {
            const int i = any(3) ? any(9) - 1 : any(40), j = any(3) ? any(9) - 1 : any(60);
            ui::Box b{};
            int which = 0;
            if (D->making()) { which = any(static_cast<int>(ui::workshop::Act::Photo) + 1); b = D->workshop().wayTo(static_cast<ui::workshop::Act>(which), i).box; }
            else if (D->atHome()) { which = any(static_cast<int>(home::Btn::Empty) + 1); b = D->home().boxOf(static_cast<home::Btn>(which), i); }
            else if (U.studio().on()) { which = any(static_cast<int>(ui::suite::Act::Shut) + 1); b = U.studio().boxOf(S, static_cast<ui::suite::Act>(which), i); }
            else { which = 1 + any(static_cast<int>(ui::Btn::Solid)); b = U.boxOf(S, static_cast<ui::Btn>(which), i, j); if (b.w <= 0) b = U.boxOf(S, static_cast<ui::Btn>(which)); }
            if (b.w > 0) { aimed = std::to_string(which) + "/" + std::to_string(i) + "/" + std::to_string(j); return b; }
        }
        return {};
    }
    void one() {
        // os botões estão quase todos nas bordas e nos painéis do meio
        const int where = any(10);
        const float W = static_cast<float>(w), H = static_cast<float>(h);
        const float x = static_cast<float>(any(w)), y = where < 4 ? H - static_cast<float>(any(260)) : where < 6 ? static_cast<float>(any(110)) : static_cast<float>(any(h));
        const int n = any(100);
        if (n < 45) if (const ui::Box b = button(); b.w > 0) {  // com pontaria: um botão dos que estão à vista
            const float bx = b.x + b.w * 0.5f, by = b.y + b.h * 0.5f;
            const std::string where = aimed + " " + std::to_string(static_cast<int>(bx)) + "," + std::to_string(static_cast<int>(by));
            if (n < 36) step("botão " + where, [&] { press(bx, by); });
            else if (n < 39) step("botão, a ficar, " + where, [&] { press(bx, by, 700); });
            else { const float dx = static_cast<float>(any(41) - 20), dy = static_cast<float>(any(21) - 10); step("puxar " + where, [&] { slide(1, bx, by, dx, dy, 3 + any(20)); }); }
            return;
        }
        const auto at = [&](const char* s) { return std::string(s) + " " + std::to_string(static_cast<int>(x)) + "," + std::to_string(static_cast<int>(y)); };
        if (n < 58) step(at("tocar"), [&] { press(x, y); });
        else if (n < 64) step(at("carregar e ficar"), [&] { press(x, y, 700); });
        else if (n < 68) step(at("dois toques"), [&] { press(x, y); press(x, y); });
        else if (n < 84) { const float dx = static_cast<float>(any(61) - 30), dy = where < 4 ? 0.f : static_cast<float>(any(41) - 20); step(at("arrastar"), [&] { slide(1, x, y, dx, dy, 4 + any(20)); }); }
        else if (n < 88) { const float dx = static_cast<float>(any(21) - 10), dy = static_cast<float>(any(21) - 10); step(at("dois dedos"), [&] { slide(2, x * 0.8f, y, dx, dy, 8); }); }
        else if (n < 90) step("desfazer com dois dedos", [&] { slide(2, W * 0.5f, H * 0.4f, 0, 0, 1); });
        else if (n < 91) step("refazer com três dedos", [&] { slide(3, W * 0.5f, H * 0.4f, 0, 0, 1); });
        else if (n < 94) step("voltar", [&] { D->back(t); });
        else if (n < 95) step("largar tudo", [&] { feed(app::Down, 0, x, y); feed(app::Cancel, 0, 0, 0); });
        else if (n < 96) step("sair e entrar", [&] { D->pause(t); turn(400); });
        else if (n < 97) step("rodar", [&] { std::swap(w, h); S.setViewport(w, h); });
        else if (n < 98) step("escrever", [&] { if (D->typing()) { static const char* const kSaid[] = {"", "Olá", "12", "99999999999", "-3", "çãé 👋", "a a a a a a a a a a a a a a a a a a a a a a"}; const std::string s = kSaid[any(7)]; D->typed(s, s.size(), false); if (any(2)) D->endTyping(); } });
        else step("esperar", [&] { for (int i = 0; i < 30; ++i) turn(50); });
    }
    void home(bool solid) {  // entra no primeiro projeto, ou numa cena 3D, se não se está em nada
        if (!D->atHome()) return;
        if (solid) {
            const auto go = [&](home::Btn b, int i) { const ui::Box z = D->home().boxOf(b, i); if (z.w > 0) press(z.x + z.w * 0.5f, z.y + z.h * 0.4f); for (int k = 0; k < 8; ++k) turn(100); return z.w > 0; };
            for (int i = 0; i < 8 && D->atHome() && !go(home::Btn::Sector, 1); ++i) { D->back(t); turn(100); }
            if (D->atHome() && !go(home::Btn::Card, 0)) go(home::Btn::New, -1);
            if (D->making() && D->workshop().bench().scene().things.empty()) for (const auto& [a, i] : {std::pair{ui::workshop::Act::Add, 0}, std::pair{ui::workshop::Act::Shape, 4}}) {
                D->workshop().layout(w, h);
                if (const ui::Box z = D->workshop().wayTo(a, i).box; z.w > 0) press(z.x + z.w * 0.5f, z.y + z.h * 0.5f);
            }
            return;
        }
        for (int i = 0; i < 30 && D->atHome(); ++i) {
            const ui::Box b = D->home().boxOf(home::Btn::Card, 0);
            if (b.w <= 0) { D->back(t); D->home().show(); turn(100); continue; }
            press(b.x + b.w * 0.5f, b.y + b.h * 0.4f);
            for (int k = 0; k < 6; ++k) turn(100);
        }
    }
};

static void line(app::Session& S, std::mt19937& r, int64_t& t) {
    const float x = 300.f + static_cast<float>(r() % 900), y = 150.f + static_cast<float>(r() % 350);
    S.pointer(app::Down, 1, x, y, 1.f, t += 300);
    for (int i = 1; i <= 25; ++i) S.pointer(app::Move, 1, x + static_cast<float>(i) * 9.f, y + 60.f * std::sin(static_cast<float>(i) * 0.3f), 1.f, t += 8);
    S.pointer(app::Up, 1, x + 225.f, y, 1.f, t += 8);
}

/** Uma vida de [many] gestos (ou até [until]). */
static void live(int seed, int which, int many, double until) {
    const std::string root = "/tmp/studio_monkey_" + std::to_string(::getpid()) + "_" + std::to_string(seed);
    { std::error_code e; std::filesystem::remove_all(root, e); }
    ::mkdir(root.c_str(), 0700);
    std::string kept;
    {
        auto h = std::make_unique<Hand>();
        h->r.seed(static_cast<unsigned>(seed));
        h->seed = seed;
        h->U.density = 2.f;
        for (const char* p : {"/system/fonts/Roboto-Regular.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"}) if (h->U.loadFont(p)) break;
        h->S.sound().speaker(std::make_unique<Mute>());
        h->S.sound().folder() = root;
        h->S.setViewport(h->w, h->h);
        h->U.layout(h->w, h->h);
        h->U.photos = &h->phone;
        const double begun = ms();
        if (which != 3 && which != 4) {
            app::Session& S = h->S;
            CHECK(S.create(root + "/projeto.studio", 1920, 1080, which == 2 ? 30 : 12, {{"name", "v"}}));
            if (which == 1) {  // trinta camadas de quatrocentos frames, seiscentos traços
                while (S.layerCount() < 30 && S.addLayer()) {}
                while (S.length() < 400 && S.addFrame()) {}
                for (int k = 0; k < 600; ++k) { S.setLayer(k % S.layerCount()); S.setFrame(k * 7 % S.length()); line(S, h->r, h->t); }
                CHECK(S.length() >= 400 && S.layerCount() == 30);
            } else line(S, h->r, h->t);
            S.save();
            S.close();
        }
        h->D = std::make_unique<desk::Desk>(root, h->S, h->U);
        h->D->home().photos = &h->phone;
        h->D->workshop().photos = &h->phone;
        h->D->home().layout(h->w, h->h);
        h->turn();
        if (which < 4) h->home(which == 3);
        if (which == 2 && h->S.isOpen()) {  // o vídeo, e um desenho por cima dele
            using ui::suite::Act;
            const auto tap = [&](const ui::Box& b) { if (b.w > 0) h->press(b.x + b.w / 2, b.y + b.h / 2); h->turn(); h->show(); };
            h->phone.chosen[0].ms = 600000;
            h->show();
            tap(h->U.boxOf(h->S, ui::Btn::Studio));
            film::Reel& R = h->U.studio().reel();
            R.chosen = R.film().lanes[0].pieces[0].id;
            R.erase(h->S);
            tap(h->U.studio().boxOf(h->S, Act::Add)); tap(h->U.studio().boxOf(h->S, Act::Picture));
            const double asked = ms();
            while (ms() - asked < 120000 && (h->U.waitingImport() || h->U.busy())) { h->turn(5); std::this_thread::sleep_for(std::chrono::microseconds(200)); }
            if (R.film().lanes[0].pieces.empty()) std::printf("o vídeo não entrou em %.0f ms: a importar %d, ocupada %d, no editor %d\n", ms() - asked, h->U.waitingImport(), h->U.busy(), h->U.studio().on());
            CHECK(!R.film().lanes[0].pieces.empty());
            if (const film::Piece* v = R.video()) { R.chosen = v->id; R.seek(300 * film::kRate); tap(h->U.studio().boxOf(h->S, Act::Draw)); }
            CHECK(!h->U.studio().on() && h->S.length() == 18000);
        }
        h->t += 1000;
        h->worst = 0;
        std::printf("semente %d, %s: pronto em %.0f ms\n", seed, kCases[which], ms() - begun);
        for (int i = 0; i < many && ms() < until; ++i) {
            if (which < 4 && h->D->atHome() && i % 12 == 11) h->home(which == 3);
            h->one();
        }
        std::printf("semente %d, %s: %d gestos, o pior %.0f ms: %s\n", seed, kCases[which], h->steps, h->worst, h->said.c_str());
        since = ms();
        doing = "sair";
        h->D->pause(h->t);
        if (!h->D->atHome()) h->D->leave(h->t);
        h->D->stopExport();
        h->U.stopImport(h->S);
        h->D->finish();
        h->S.close();
        h->U.studio().drop();
        clip::booth().clear();
        h->D.reset();
        since = 0;
    }
    // tudo o que ficou gravado volta a abrir-se
    int opened = 0;
    for (const auto& e : std::filesystem::recursive_directory_iterator(root)) if (e.path().extension() == ".studio") {
        app::Session S;
        S.setViewport(1640, 720);
        CHECK(S.open(e.path().string()));
        CHECK(!S.rescued().ok);  // não foi preciso recuperar nada
        ++opened;
        S.close();
    }
    if (which < 3) CHECK(opened > 0);
    { std::error_code e; std::filesystem::remove_all(root, e); }
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::thread([] {
        for (;;) {
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
            const double a = since;
            if (a > 0 && ms() - a > kStuck * (std::getenv("LENTO") ? 40 : 1)) { std::printf("PAROU em: %s\n", doing.c_str()); std::abort(); }
        }
    }).detach();
    clip::opener() = [](const std::string&) { return std::make_shared<FakeClip>(18000, 64, 36); };
    if (argc > 2) {
        const int base = std::atoi(argv[1]), only = argc > 3 ? std::atoi(argv[3]) : -1;
        const double until = ms() + std::atof(argv[2]) * 1000;
        for (int s = base; ms() < until; ++s) live(s, only >= 0 ? only : s % kMany, 400, until);
    } else for (int s = 0; s < kMany; ++s) live(s, s, 120, 1e18);
    std::printf(fails ? "studio_monkey_test: %d falhas\n" : "studio_monkey_test OK\n", fails);
    std::fflush(stdout);
    std::_Exit(fails ? 1 : 0);
}
