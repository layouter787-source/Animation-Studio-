// A mesa de som do editor de vídeo, com os dedos: gravar uma voz, tratá-la, compará-la, cortar as pausas, juntar efeitos sonoros, exportar o que se ouve e
// voltar a abrir. [letra] [pasta das imagens]
#include <chrono>
#include <cstdio>
#include <fstream>
#include <string>
#include <thread>
#include "fake_clip.hpp"
#include "pro_on.hpp"
#include "studio_desk.hpp"
using namespace studio;
using home::Btn;
using Act = ui::suite::Act;
#define OK(x) do { if (!(x)) { std::printf("falhou na linha %d: %s\n", __LINE__, #x); return 1; } } while (0)
namespace {
int W = 1640, H = 720;
int64_t t = 1000;
std::string shots;
ui::Ui U;
struct Opened : media::Reel { bool load(size_t, media::Loaded*) override { return false; } };
struct Phone : media::Source {
    std::vector<media::Entry> chosen;
    bool nothing = false;
    int opened = 0;
    std::pair<int, int> size{1080, 1920};
    bool allowed() override { return true; }
    void ask() override {}
    void browse() override {}
    bool pick(bool) override { ++opened; return true; }
    Choice picked(std::vector<media::Entry>* out) override { if (!nothing) *out = chosen; return Choice::Made; }
    void refresh() override {}
    media::List list() override { return nullptr; }
    std::shared_ptr<const media::Thumb> thumb(int64_t) override { return nullptr; }
    bool news() override { return false; }
    bool read(int64_t, std::vector<uint8_t>*) override { return false; }
    std::shared_ptr<media::Reel> video(const media::Entry& e) override {
        if (e.id == 99) return nullptr;  // um que não se consegue abrir
        auto r = std::make_shared<Opened>();
        r->name = e.name; r->w = size.first; r->h = size.second;
        for (int i = 0; i < 90; ++i) r->times.push_back(i * int64_t{1000000} / 30);
        return r;
    }
    bool fetch(const media::Entry& e, const std::string& path, int64_t, std::atomic<int>* part, const std::atomic<bool>&) override {
        if (e.id == 99) return false;
        std::ofstream(path) << "video " << e.id;
        *part = 1000;
        return true;
    }
};
struct Book : out::Sink {
    int *w, *h, *fps, *frames; bool* heard; std::shared_ptr<const sound::Mix>* mix;
    bool start(int a, int b, int f) override { *w = a; *h = b; *fps = f; return true; }
    void sound(std::shared_ptr<const sound::Mix> m, int64_t) override { *heard = m != nullptr; *mix = m; }
    bool frame(const std::vector<uint8_t>&, int hold) override { *frames += hold; return true; }
    bool finish() override { return true; }
};
struct Out : out::Device {
    int w = 0, h = 0, fps = 0, frames = 0;
    bool heard = false;
    std::shared_ptr<const sound::Mix> mix;
    bool ready() override { return true; }
    std::unique_ptr<out::Sink> film(const std::string&) override { frames = 0; auto b = std::make_unique<Book>(); b->w = &w; b->h = &h; b->fps = &fps; b->frames = &frames; b->heard = &heard; b->mix = &mix; return b; }
    bool project(const std::string&, const std::string&) override { return false; }
    std::string room() override { return "/tmp"; }
    bool keep(const std::string&, const std::string&) override { return true; }
};
bool tap(home::Home& h, Btn b, int i = -1) {
    const ui::Box z = h.boxOf(b, i);
    if (z.w <= 0) return false;
    h.tick(t += 300);
    h.touch(app::Down, 1, z.x + z.w * 0.5f, z.y + z.h * 0.4f, t);
    h.touch(app::Up, 1, z.x + z.w * 0.5f, z.y + z.h * 0.4f, t + 30);
    return true;
}
bool at(app::Session& S, const ui::Box& b, float k = 0.5f) {
    if (b.w <= 0) return false;
    const float x = b.x + b.w * k, y = b.y + b.h * 0.5f;
    U.touch(S, app::Down, 0, x, y, t += 400); U.touch(S, app::Up, 0, x, y, t += 40);
    return true;
}
void picture(app::Session& S, const char* name) {
    std::vector<uint8_t> px(static_cast<size_t>(W) * H * 4);
    for (int i = 0; i < 30; ++i) { std::fill(px.begin(), px.end(), 0); U.draw(px.data(), W * 4, S); std::this_thread::sleep_for(std::chrono::milliseconds(2)); }
    if (shots.empty()) return;
    std::ofstream f(shots + "/" + name + ".ppm", std::ios::binary);
    f << "P6\n" << W << " " << H << "\n255\n";
    for (size_t i = 0; i < px.size(); i += 4) f.write(reinterpret_cast<const char*>(&px[i]), 3);
}
}  // namespace

int main(int argc, char** argv) {
    if (argc > 2) shots = argv[2];
    char dir[] = "/tmp/mesa-XXXXXX";
    OK(::mkdtemp(dir));
    clip::opener() = [](const std::string&) { return std::make_shared<FakeClip>(90, 36, 64); };
    app::Session S;
    U.density = 2.f;
    U.loadFont(argc > 1 ? argv[1] : "/system/fonts/Roboto-Regular.ttf");
    S.setViewport(W, H);
    U.layout(W, H);
    proOn(dir);  // o editor de vídeo e gravar voz são do Pro
    auto D = std::make_unique<desk::Desk>(dir, S, U);
    home::Home& h = D->home();
    h.layout(W, H);
    Phone phone;
    Out out;
    U.photos = h.photos = &phone;
    D->device = &out;
    const auto run = [&](int n = 6) { for (int i = 0; i < n; ++i) { t += 16; S.tick(t); if (S.isOpen()) U.tick(S, t); D->tick(t); } };
    const auto settle = [&] { for (int i = 0; i < 2000; ++i) { run(1); if (S.isOpen() && !U.waitingImport() && !U.busy() && !D->waiting()) return true; std::this_thread::sleep_for(std::chrono::milliseconds(1)); } return false; };
    ui::suite::Suite& Z = U.studio();
    film::Reel& R = Z.reel();
    /** Toca numa ferramenta; se está dentro de uma família, abre-a primeiro, como quem usa a app. */
    const auto reach = [&](Act a, int64_t i = 0) {
        if (Z.boxOf(S, a, i).w > 0) return;
        if (Z.homeOf(S, a) == Act::None) { at(S, Z.boxOf(S, Act::Shut)); return; }
        if (Z.boxOf(S, Z.homeOf(S, a)).w <= 0) at(S, Z.boxOf(S, Act::Shut));
        at(S, Z.boxOf(S, Z.homeOf(S, a)));
    };
    const auto act = [&](Act a, int64_t i = 0) { reach(a, i); return at(S, Z.boxOf(S, a, i)); };

    using Ctl = ui::console::Ctl;
    const ui::console::Console& K = Z.desk();
    const auto on = [&](Ctl c, int i = 0) { return at(S, K.boxOf(c, i)); };
    const auto drag = [&](const ui::Box& b, float dx) {
        const float x = b.x + b.w * 0.5f, y = b.y + b.h * 0.4f;
        U.touch(S, app::Down, 0, x, y, t += 500);
        for (int i = 1; i <= 10; ++i) U.touch(S, app::Move, 0, x + dx * static_cast<float>(i) / 10.f, y, t += 16);
        U.touch(S, app::Up, 0, x + dx, y, t += 16);
    };
    /** Espera que a voz fique pronta. */
    const auto cooked = [&] { for (int i = 0; i < 20000 && (i < 3 || S.sound().working()); ++i) { run(1); std::this_thread::sleep_for(std::chrono::milliseconds(1)); } run(3); return !S.sound().working(); };
    struct Mic : sound::Microphone {  // três frases com pausas, e ruído por baixo o tempo todo
        std::function<void(const float*, int, double)> in;
        int64_t n = 0;
        uint32_t r = 1;
        void start(std::function<void(const float*, int, double)> to) override { in = std::move(to); }
        void stop() override { in = nullptr; }
        void speak(int64_t now) {
            if (!in) return;
            std::vector<float> s(sound::kRate * 16 / 1000);
            for (float& v : s) {
                const double at = static_cast<double>(n++) / sound::kRate, part = std::fmod(at, 2.);
                r = r * 1664525u + 1013904223u;
                v = 0.006f * (static_cast<float>(r >> 16) / 32768.f - 1.f);
                if (part > 0.2 && part < 1.1) for (int k = 1; k < 12; ++k) v += static_cast<float>(0.16 / k * std::sin(6.283185 * 140. * k * at) * (0.6 + 0.4 * std::sin(6.283185 * 4. * at)));
            }
            in(s.data(), static_cast<int>(s.size()), static_cast<double>(now - 16));
        }
    };
    auto made = std::make_unique<Mic>();
    Mic* const mic = made.get();
    U.voice().microphone(std::move(made));

    // 1. um vídeo, e as vozes e os sons numa família só
    OK(tap(h, Btn::Sector, 2));
    phone.chosen = {{1, "um.mp4", 5, 9000}};
    OK(tap(h, Btn::New) && settle() && Z.on() && Z.edits() && R.length() > 0);
    R.chosen = 0;
    OK(act(Act::Audio) && Z.boxOf(S, Act::Mic).w > 0 && Z.boxOf(S, Act::Foley).w > 0 && Z.boxOf(S, Act::Sound).w > 0);
    picture(S, "mesa_familia");

    // 2. gravar: o filme anda calado, a agulha volta ao sítio, e a voz entra já limpa com a mesa aberta
    R.seek(film::kRate / 2);
    OK(act(Act::Mic));
    run(2);
    OK(at(S, U.boxOf(S, ui::Btn::VoiceGo)));
    for (int i = 0; i < 380; ++i) { mic->speak(t); run(1); }
    picture(S, "mesa_gravar");
    OK(at(S, U.boxOf(S, ui::Btn::VoiceGo)) && settle());
    const film::Piece* p = R.picked();
    if (p) std::printf("voz: tipo %d, começa %.3f, dura %.3f, agulha %.3f, a tocar %d, limpa %d\n", static_cast<int>(p->kind), static_cast<double>(p->start) / film::kRate, static_cast<double>(p->length) / film::kRate, static_cast<double>(R.needle()) / film::kRate, R.playing(), p->voice == vocal::recipeOf(1));
    OK(p && p->kind == film::Sound && p->start == film::kRate / 2 && p->length > film::kRate * 5 && p->voice == vocal::recipeOf(1) && R.needle() == p->start && !R.playing());
    OK(K.work() == ui::console::Console::Work::Voice && cooked() && S.sound().treated(p->source, p->voice) >= 1.f);
    const int64_t id = p->id, blob = p->source;
    picture(S, "mesa_vozes");
    {   // a pausa ficou calada, e o comprimento é o mesmo
        const auto raw = S.sound().pcm(blob), fine = S.sound().pcm(blob, p->voice);
        OK(raw != fine && raw->ready() == fine->ready());
        const int64_t a = film::kRate * 14 / 10, b = film::kRate * 19 / 10;
        std::printf("pausa: %d antes, %d depois\n", raw->peak(a, b), fine->peak(a, b));
        OK(fine->peak(a, b) * 3 <= raw->peak(a, b) + 1);
    }

    // 3. escolher outra voz: um passo de desfazer, e ouve-se assim que está pronta; depois a agulha volta
    OK(on(Ctl::Pad, 10) && R.picked()->voice == vocal::recipeOf(10));
    OK(cooked() && R.playing());
    run(30);
    picture(S, "mesa_toca");
    run(500);
    OK(!R.playing() && R.needle() == film::kRate / 2);
    OK(at(S, Z.boxOf(S, Act::Undo)) && R.piece(id)->voice == vocal::recipeOf(1) && at(S, Z.boxOf(S, Act::Redo)) && R.piece(id)->voice == vocal::recipeOf(10) && K.on());
    OK(on(Ctl::Pad, 1) && cooked());

    // 4. os botões: rodar muda, dois toques repõem, e cada família tem os seus à vista e sem se taparem
    for (int k = 1; k < ui::console::Console::kTabs; ++k) {
        OK(on(Ctl::Tab, k) && K.tab() == k);
        std::vector<ui::Box> all;
        for (int i = 0; i < vocal::kKnobs; ++i) if (const ui::Box b = K.boxOf(Ctl::Knob, i); b.w > 0) all.push_back(b);
        if (k == 1) all.push_back(K.boxOf(Ctl::Pauses));
        OK(all.size() >= 4);
        const ui::Box q = K.panel();
        for (size_t i = 0; i < all.size(); ++i) { OK(all[i].w > 80 && all[i].x >= q.x && all[i].x + all[i].w <= q.x + q.w && all[i].y >= q.y && all[i].y + all[i].h <= q.y + q.h); for (size_t j = 0; j < i; ++j) OK(all[i].x >= all[j].x + all[j].w - 1 || all[j].x >= all[i].x + all[i].w - 1 || all[i].y >= all[j].y + all[j].h - 1); }
        char n[16]; std::snprintf(n, sizeof n, "mesa_%d", k); picture(S, n);
    }
    OK(on(Ctl::Tab, 3));
    drag(K.boxOf(Ctl::Knob, vocal::Pitch), 60.f);
    OK(R.piece(id)->voice[vocal::Pitch] > 20 && R.piece(id)->voice[vocal::Clean] == vocal::recipeOf(1)[vocal::Clean]);
    OK(cooked());
    run(500);
    for (int i = 0; i < 2; ++i) { const ui::Box b = K.boxOf(Ctl::Knob, vocal::Pitch); U.touch(S, app::Down, 0, b.x + b.w * 0.5f, b.y + 40, t += 80); U.touch(S, app::Up, 0, b.x + b.w * 0.5f, b.y + 40, t += 40); }
    OK(R.piece(id)->voice[vocal::Pitch] == 0 && cooked());
    run(500);

    // 5. segurar no "como era": o filme é o mesmo e a voz tratada não se perde
    {
        const auto was = film::encode(R.film());
        const auto fine = S.sound().pcm(blob, R.piece(id)->voice);
        const ui::Box b = K.boxOf(Ctl::Before);
        U.touch(S, app::Down, 0, b.x + b.w * 0.5f, b.y + b.h * 0.5f, t += 400);
        run(5);
        OK(R.playing());
        picture(S, "mesa_antes");
        U.touch(S, app::Up, 0, b.x + b.w * 0.5f, b.y + b.h * 0.5f, t += 100);
        OK(film::encode(R.film()) == was && S.sound().pcm(blob, R.piece(id)->voice) == fine && !S.sound().working());
        run(500);
    }

    // 6. gravar e ler o filme: a receita volta igual; e um filme sem voz tratada não cresce
    {
        film::Film g;
        OK(film::decode(film::encode(R.film()), &g) && g.lanes.size() == R.film().lanes.size() && film::encode(g) == film::encode(R.film()));
        film::Film plain = R.film();
        for (film::Lane& l : plain.lanes) for (film::Piece& q : l.pieces) q.voice = {};
        OK(film::encode(plain).size() < film::encode(R.film()).size());
    }

    // 7. cortar as pausas: ficam as três frases, encostadas, todas com a mesma voz; mudar uma muda as três
    const auto voices = [&] { std::vector<film::Piece> v; for (const film::Lane& l : R.film().lanes) for (const film::Piece& q : l.pieces) if (q.kind == film::Sound && q.source == blob) v.push_back(q); return v; };
    const int64_t long_ = R.piece(id)->length;
    OK(on(Ctl::Tab, 1) && on(Ctl::Pauses));
    for (int i = 0; i < 3000 && (i < 2 || K.waiting()); ++i) { run(1); std::this_thread::sleep_for(std::chrono::milliseconds(1)); }
    {
        const auto v = voices();
        int64_t left = 0;
        for (size_t i = 0; i < v.size(); ++i) { left += v[i].length; if (i) OK(v[i].start == v[i - 1].end() && v[i].from > v[i - 1].from + v[i - 1].length); }
        std::printf("%d frases, %.2f de %.2f s\n", static_cast<int>(v.size()), static_cast<double>(left) / film::kRate, static_cast<double>(long_) / film::kRate);
        OK(v.size() == 3 && left < long_ * 7 / 10 && left > long_ * 4 / 10);
        OK(on(Ctl::Tab, 0) && on(Ctl::Pad, 12));
        for (const film::Piece& q : voices()) OK(q.voice == vocal::recipeOf(12));
        OK(cooked());
        run(500);
        picture(S, "mesa_cortada");
    }
    // o mesmo num vídeo: a imagem salta com a voz e o que vem depois chega-se à frente
    {
        film::Film f;
        f.lanes.resize(1);
        film::Piece a, b;
        a.id = 1; a.kind = film::Video; a.length = a.total = film::kRate * 10; a.start = 0;
        b = a; b.id = 2; b.start = a.end();
        f.lanes[0].pieces = {a, b};
        int64_t n = 10;
        const int64_t out_ = film::dense(f, 1, {{film::kRate, film::kRate * 3}, {film::kRate * 5, film::kRate * 9}}, [&] { return n++; });
        const auto& v = f.lanes[0].pieces;
        OK(out_ == film::kRate * 4 && v.size() == 3 && v[0].id == 1 && v[0].from == film::kRate && v[1].start == film::kRate * 2 && v[1].from == film::kRate * 5 && v[2].id == 2 && v[2].start == film::kRate * 6);
        OK(film::dense(f, 2, {{0, film::kRate * 10}}, [&] { return n++; }) == 0);
    }

    // 8. fechar com o visto ou com o botão de voltar; e os efeitos sonoros
    OK(on(Ctl::Ok) && !K.on() && Z.boxOf(S, Act::Trash).w + Z.boxOf(S, Act::Shut).w > 0);
    OK(act(Act::Vocal) && K.on());
    Z.back(S);
    OK(!K.on() && R.chosen);
    R.chosen = 0;
    R.seek(film::kRate);
    const size_t before = [&] { size_t n = 0; for (const film::Lane& l : R.film().lanes) n += l.pieces.size(); return n; }();
    OK(act(Act::Foley) && K.work() == ui::console::Console::Work::Sounds && on(Ctl::Join) && K.on());
    OK(on(Ctl::Pad, 6) && K.pad() == 6);
    picture(S, "mesa_sons");
    OK(on(Ctl::Join) && !K.on() && R.picked() && R.picked()->kind == film::Sound && R.picked()->start == film::kRate);
    { size_t n = 0; for (const film::Lane& l : R.film().lanes) n += l.pieces.size(); OK(n == before + 1); }
    for (int i = 0; i < foley::kCount; ++i) {  // todos soam, nenhum rebenta, e acabam calados
        const std::vector<int16_t> s = foley::make(i);
        int most = 0;
        double sum = 0;
        for (const int16_t v : s) { most = std::max(most, std::abs(static_cast<int>(v))); sum += v; }
        OK(s.size() > 2000 && s.size() <= static_cast<size_t>(foley::kRate) * 7 && most > 20000 && most < 24000 && std::abs(s.back()) < 400 && std::fabs(sum / static_cast<double>(s.size())) < 400. && s == foley::make(i));
    }

    // 9. ao alto cabe tudo, e virar não fecha a mesa
    R.chosen = id;
    OK(act(Act::Vocal));
    W = 720; H = 1640;
    S.setViewport(W, H); U.layout(W, H);
    run();
    OK(K.on());
    picture(S, "mesa_alto");
    for (int i = 0; i < static_cast<int>(vocal::ready().size()); ++i) { const ui::Box b = K.boxOf(Ctl::Pad, i); OK(b.w > 80 && b.h > 60 && b.x >= 0 && b.x + b.w <= static_cast<float>(W) && b.y + b.h <= static_cast<float>(H)); }
    OK(on(Ctl::Tab, 4));
    picture(S, "mesa_alto_efeitos");
    for (int i = vocal::Echo; i < vocal::Ring; ++i) OK(K.boxOf(Ctl::Knob, i).w > 80);
    W = 1640; H = 720;
    S.setViewport(W, H); U.layout(W, H);
    run();

    // 10. o que se exporta é o que se ouve: amostra a amostra, com a voz tratada; mesmo mandando exportar com a voz ainda por fazer
    OK(on(Ctl::Tab, 0) && on(Ctl::Pad, 11) && on(Ctl::Ok) && !K.on());
    R.chosen = 0;
    OK(act(Act::Export));
    U.tick(S, t += 16);
    const auto press = [&](ui::Btn b, int i = -1) { return at(S, U.boxOf(S, b, -1, i)); };
    OK(press(ui::Btn::ExportSide, 0) && press(ui::Btn::ExportGo));
    for (int i = 0; i < 60000 && (i < 5 || D->exporting()); ++i) { run(1); std::this_thread::sleep_for(std::chrono::milliseconds(1)); }
    OK(!D->exporting() && out.mix && !out.mix->waiting() && cooked());
    {
        const auto heard = S.sound().mix();
        std::vector<float> a(9600 * 2), b(9600 * 2), c(9600 * 2);
        film::Film plain = R.film();
        for (film::Lane& l : plain.lanes) for (film::Piece& q : l.pieces) q.voice = {};
        const sound::Mix raw(film::tracksOf(plain, S.document()), [&](int64_t n) { return S.sound().pcm(n); });
        double off = 0, turn = 0;
        for (int64_t s = 0; s < R.length(); s += 9600) {
            for (auto* v : {&a, &b, &c}) std::fill(v->begin(), v->end(), 0.f);
            out.mix->add(s, 9600, a.data()); heard->add(s, 9600, b.data()); raw.add(s, 9600, c.data());
            for (size_t i = 0; i < a.size(); ++i) { off += std::fabs(a[i] - b[i]); turn += std::fabs(a[i] - c[i]); }
        }
        OK(off == 0. && turn > 100.);
    }

    // 11. sair com a mesa aberta e voltar: está tudo como se deixou
    R.chosen = id;
    OK(act(Act::Vocal) && K.on());
    const auto film_ = film::encode(R.film());
    OK(D->leave(t) && D->atHome());
    D->finish();
    run();
    { std::vector<uint8_t> px(static_cast<size_t>(W) * H * 4); h.draw(px.data(), W * 4); }
    OK(tap(h, Btn::Card, 0));
    run();
    OK(Z.on() && !K.on() && film::encode(R.film()) == film_ && cooked() && S.sound().treated(blob, vocal::recipeOf(11)) >= 1.f);
    std::printf("studio_console_test OK\n");
    return 0;
}
