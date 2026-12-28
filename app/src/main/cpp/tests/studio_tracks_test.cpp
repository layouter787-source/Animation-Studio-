// O som dentro da app: importar da lista do telemóvel, a reprodução ao ritmo do som, mexer nas faixas com o dedo, desfazer, gravar e voltar a abrir.
// Com <letras.ttf> <pasta> guarda imagens.
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <thread>

#include "studio_ui.hpp"

using namespace studio;
constexpr float kFrame = 2.f * ui::Ui::kCellDefault;  // um frame da fita, em píxeis (densidade 2)
using ui::Btn;
using tracks_part = ui::tracks::Part;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHOU %s:%d: %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static std::vector<uint8_t> wav(double seconds, double hz) {
    std::vector<uint8_t> f;
    const uint32_t rate = 24000, n = static_cast<uint32_t>(rate * seconds), bytes = n * 2;
    const auto put = [&](uint32_t v, int k) { for (int i = 0; i < k; ++i) f.push_back(static_cast<uint8_t>(v >> (8 * i))); };
    const auto tag = [&](const char* s) { f.insert(f.end(), s, s + 4); };
    tag("RIFF"); put(36 + bytes, 4); tag("WAVE"); tag("fmt "); put(16, 4); put(1, 2); put(1, 2); put(rate, 4); put(rate * 2, 4); put(2, 2); put(16, 2); tag("data"); put(bytes, 4);
    for (uint32_t i = 0; i < n; ++i) put(static_cast<uint16_t>(static_cast<int16_t>(std::lround(std::sin(2 * M_PI * hz * i / rate) * (0.55 + 0.4 * std::sin(i * 0.0011)) * 32000))), 2);
    return f;
}
struct Box9 : sound::Speaker {  // um altifalante que só anda quando se manda
    static std::atomic<int64_t>& now() { static std::atomic<int64_t> n{0}; return n; }
    static std::atomic<int>& runs() { static std::atomic<int> n{0}; return n; }
    static std::atomic<bool>& gone() { static std::atomic<bool> n{false}; return n; }
    bool start(std::function<void(float*, int)>) override { now() = 0; gone() = false; ++runs(); return true; }
    void stop() override {}
    int64_t heard() override { return now(); }
    bool lost() override { return gone(); }
};
struct Phone : media::Source {
    bool ok = false; int asked = 0;
    int own = 0;  // os ficheiros do telemóvel: 0 = não há; 1 = abertos; 2 = já se escolheu; 3 = afinal não abriram
    std::vector<media::Entry> got;
    bool pickSound() override { return own != 0; }
    Choice picked(std::vector<media::Entry>* out) override { if (own == 1) return Choice::Waiting; *out = got; return own == 2 ? Choice::Made : Choice::Broken; }
    std::vector<uint8_t> song = wav(2.0, 440);
    std::shared_ptr<std::vector<media::Entry>> all = std::make_shared<std::vector<media::Entry>>();
    Phone() {
        all->push_back({1, "Kizomba da avó.mp3", 0, 2000});
        all->push_back({2, "estragado.mp3", 0, 90000});
        for (int i = 3; i < 20; ++i) all->push_back({i, "Gravação " + std::to_string(i) + ".m4a", 0, i * 7000});
    }
    bool allowed() override { return true; }
    void ask() override {}
    void refresh() override {}
    media::List list() override { return nullptr; }
    std::shared_ptr<const media::Thumb> thumb(int64_t) override { return nullptr; }
    bool news() override { return false; }
    bool read(int64_t, std::vector<uint8_t>*) override { return false; }
    std::shared_ptr<media::Reel> video(const media::Entry&) override { return nullptr; }
    void browse() override {}
    bool soundsAllowed() override { return ok; }
    void askSounds() override { ++asked; }
    media::List sounds() override { return ok ? all : nullptr; }
    bool readSound(int64_t id, std::vector<uint8_t>* f) override { if (id == 2) *f = {'n', 'a', 'd', 'a'}; else *f = song; return true; }
};
struct Film : media::Reel {  // um vídeo com som, que começa 100 ms depois
    std::vector<uint8_t> audio;
    bool locked = false;  // tem som, mas não se consegue tirar
    Film() { name = "praia"; w = 64; h = 48; for (int i = 0; i < 12; ++i) times.push_back(i * 41667); }
    bool load(size_t, media::Loaded* out) override {
        out->ok = true; out->file = {'C'}; out->w = 64; out->h = 48; out->img.w = 64; out->img.h = 48; out->img.rgba.assign(64 * 48 * 4, 200);
        return true;
    }
    bool sound(std::vector<uint8_t>* f, int64_t* late) override { *f = audio; *late = locked ? sound::kUnread : 100000; return !audio.empty(); }
};

int main(int argc, char** argv) {
    app::Session S;
    ui::Ui U;
    Phone phone;
    const std::string file = "/tmp/studio-tracks-test.studio";
    std::remove(file.c_str());
    const int W = 1640, H = 720;
    S.setViewport(W, H);
    CHECK(S.create(file, 1280, 720, 24, {}));
    S.sound().speaker(std::make_unique<Box9>());
    U.density = 2.f;
    if (argc > 1) U.loadFont(argv[1]);
    U.layout(W, H);
    U.photos = &phone;
    U.enter(S);
    int64_t t = 10000;
    std::vector<uint8_t> px(static_cast<size_t>(W) * H * 4);
    const auto draw = [&] { for (size_t i = 0; i < px.size(); ++i) px[i] = i % 4 == 3 ? 255 : 170; U.draw(px.data(), W * 4, S); };
    const auto shot = [&](const char* n) {
        draw();
        if (argc < 3) return;
        if (std::FILE* f = std::fopen((std::string(argv[2]) + "/" + n + ".ppm").c_str(), "wb")) {
            std::fprintf(f, "P6\n%d %d\n255\n", W, H);
            for (size_t i = 0; i < px.size(); i += 4) std::fwrite(&px[i], 1, 3, f);
            std::fclose(f);
        }
    };
    const auto press = [&](float x, float y) { U.touch(S, app::Down, 1, x, y, t += 400); U.touch(S, app::Up, 1, x, y, t += 30); draw(); };
    const auto tap = [&](Btn b, int layer = -1, int frame = -1) {
        const ui::Box z = U.boxOf(S, b, layer, frame);
        if (z.w <= 0) return false;
        press(z.x + z.w * 0.5f, z.y + z.h * 0.5f);
        return true;
    };
    const auto part = [](tracks_part p) { return static_cast<int>(p); };
    const auto dragTo = [&](float x0, float y0, float x1, float y1) {
        U.touch(S, app::Down, 1, x0, y0, t += 400);
        for (int i = 1; i <= 10; ++i) U.touch(S, app::Move, 1, x0 + (x1 - x0) * i / 10.f, y0 + (y1 - y0) * i / 10.f, t += 16);
        U.touch(S, app::Up, 1, x1, y1, t += 16);
        draw();
    };
    const auto wait = [&] { for (int i = 0; i < 3000 && (U.popup() == ui::Popup::Hearing || U.popup() == ui::Popup::Photos || S.sound().working()); ++i) { std::this_thread::sleep_for(std::chrono::milliseconds(2)); U.tick(S, t += 16); } draw(); };
    const auto clip = [&](size_t a, size_t b) -> const pdoc::Clip& { return S.tracks()[a].clips[b]; };

    // importar: pede autorização, mostra a lista, e o som entra numa faixa nova; um projeto por começar passa a durar o que ele dura
    draw();
    CHECK(tap(Btn::More) && tap(Btn::Item, -1, 2) && U.popup() == ui::Popup::Sounds && phone.asked == 1);
    CHECK(U.boxOf(S, Btn::SongAsk).w > 0 && U.boxOf(S, Btn::Song).w <= 0);
    shot("som-autorizar");
    phone.ok = true;
    U.tick(S, t += 16);
    CHECK(U.boxOf(S, Btn::Song, -1, 0).w > 0);
    shot("som-lista");
    CHECK(tap(Btn::Song, -1, 1) && U.popup() == ui::Popup::Hearing);
    shot("som-importar");
    wait();
    CHECK(S.tracks().empty() && !U.message().empty());  // não é um som: diz, e nada muda
    CHECK(tap(Btn::More) && tap(Btn::Item, -1, 2));
    U.tick(S, t += 16);
    CHECK(tap(Btn::Song, -1, 0));
    wait();
    CHECK(U.popup() == ui::Popup::None && S.tracks().size() == 1 && S.tracks()[0].name == "Kizomba da avó" && std::llabs(clip(0, 0).length - 96000) < 200);
    CHECK(S.length() >= 48 && S.length() <= 49 && S.followsSound());
    shot("som-timeline");

    // nos ficheiros do próprio telemóvel: nada nosso no ecrã; o que se escolhe entra; desistir não muda nada
    phone.own = 1;
    CHECK(tap(Btn::More) && tap(Btn::Item, -1, 2) && U.popup() == ui::Popup::None && U.busy());
    U.tick(S, t += 16);
    CHECK(U.popup() == ui::Popup::None);
    phone.own = 2;
    U.tick(S, t += 16);
    CHECK(U.popup() == ui::Popup::None && S.tracks().size() == 1 && U.message() == "Nenhum som escolhido");
    phone.got = {{-7, "Batida", 0, 0}};
    CHECK(tap(Btn::More) && tap(Btn::Item, -1, 2));
    U.tick(S, t += 16);
    CHECK(U.popup() == ui::Popup::Hearing);
    wait();
    CHECK(S.tracks().size() == 2 && S.tracks()[1].name == "Batida" && S.undo() && S.tracks().size() == 1);
    phone.own = 3;
    CHECK(tap(Btn::More) && tap(Btn::Item, -1, 2));
    U.tick(S, t += 16);
    CHECK(U.popup() == ui::Popup::Sounds);  // este Android não os tem: a nossa lista
    U.back(S);
    phone.own = 0;
    {
        const auto a = media::addresses(42, "/storage/emulated/0/Music/Kizomba da avó (1).mp3");
        CHECK(a.size() == 4 && a[0] == "content://com.android.providers.media.documents/document/audio%3A42" && a[1] == "content://com.android.providers.downloads.documents/document/msf%3A42");
        CHECK(a[3] == "content://com.android.externalstorage.documents/document/primary%3AMusic%2FKizomba%20da%20av%C3%B3%20(1).mp3");
        CHECK(media::addresses(1, "/storage/1A2B-3C4D/a.ogg")[3] == "content://com.android.externalstorage.documents/document/1A2B-3C4D%3Aa.ogg" && media::addresses(1, "").size() == 2);
    }

    // a reprodução segue o que se ouve, não o relógio
    S.setFrame(0);
    const int runs = Box9::runs();
    S.play(true, t);
    for (int i = 0; i < 1000 && Box9::runs() == runs; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    S.tick(t += 300);
    CHECK(S.frame() == 0);
    Box9::now() = 24000;
    S.tick(t += 16);
    CHECK(S.frame() == 12);
    Box9::now() = 48000 + sound::atFrame(S.length(), 24);  // deu a volta
    S.tick(t += 16);
    CHECK(S.frame() == 24);
    Box9::now() = 60000;
    S.tick(t += 16);
    Box9::gone() = true;  // tiraram os auscultadores: volta a começar no novo sítio, sem recuar
    const int back = S.frame(), again = Box9::runs();
    S.tick(t += 16);
    for (int i = 0; i < 1000 && Box9::runs() == again; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    CHECK(Box9::runs() == again + 1 && S.frame() == back);
    S.play(false, t);
    // um altifalante que não anda: ao fim de um instante vai pelo relógio
    S.setFrame(0);
    S.play(true, t);
    S.tick(t += 500);
    CHECK(S.frame() == 0);
    S.tick(t += 500);
    S.tick(t += 500);
    CHECK(S.frame() >= 11 && S.frame() <= 13);
    S.play(false, t);
    // só com o projeto calado: pelo relógio desde o princípio
    CHECK(tap(Btn::Sound, part(tracks_part::Mute), 0) && S.tracks()[0].muted);
    S.setFrame(0);
    S.play(true, t);
    S.tick(t += 500);
    CHECK(S.frame() == 12);
    S.play(false, t);
    CHECK(S.undo() && !S.tracks()[0].muted);

    // arrastar um pedaço que não está escolhido desliza a fita; o escolhido mexe-se, e é um só passo de desfazer
    S.setFrame(0);
    draw();
    ui::Box b = U.boxOf(S, Btn::Sound, part(tracks_part::Clip), 0);
    U.enter(S);  // como quem acaba de abrir o projeto: nada escolhido
    draw();
    dragTo(b.x + 400, b.y + 10, b.x + 300, b.y + 10);
    CHECK(clip(0, 0).start == 0);
    draw();
    S.setFrame(5); draw(); S.setFrame(0); draw();
    CHECK(tap(Btn::Sound, part(tracks_part::Clip), 0) && U.popup() == ui::Popup::None && U.sounds().chosen == clip(0, 0).id);
    b = U.boxOf(S, Btn::Sound, part(tracks_part::Clip), 0);
    dragTo(b.x + 200, b.y + 10, b.x + 200 + kFrame * 3 + 4, b.y + 10);
    CHECK(clip(0, 0).start == sound::atFrame(3, 24));  // encostou ao frame
    CHECK(S.followsSound() && S.length() >= 51);        // e a animação continua a durar o que dura o som
    CHECK(S.undo() && clip(0, 0).start == 0 && S.length() <= 49 && S.redo() && S.undo());
    // o sistema tira o toque a meio: nada muda
    b = U.boxOf(S, Btn::Sound, part(tracks_part::Clip), 0);
    U.touch(S, app::Down, 1, b.x + 200, b.y + 10, t += 400);
    U.touch(S, app::Move, 1, b.x + 500, b.y + 10, t += 16);
    CHECK(clip(0, 0).start > 0);
    U.touch(S, app::Cancel, 1, 0, 0, t += 16);
    CHECK(clip(0, 0).start == 0);
    // aparar o princípio
    b = U.boxOf(S, Btn::Sound, part(tracks_part::Left), 0);
    CHECK(b.w >= 54 && b.h >= 78);  // do tamanho de um dedo, como a pega dos frames
    shot("som-pegas");
    dragTo(b.x + 6, b.y + 10, b.x + 6 + kFrame * 2, b.y + 10);
    CHECK(clip(0, 0).start == sound::atFrame(2, 24) && clip(0, 0).from == clip(0, 0).start);
    CHECK(S.undo() && clip(0, 0).from == 0);
    // aparar o fim, e depois voltar a esticar: a timeline cresce debaixo do dedo e a pega não lhe foge
    {
        const int64_t whole = clip(0, 0).length;
        sound::Tracks cut = S.tracks();
        sound::trim(cut, clip(0, 0).id, false, sound::atFrame(6, 24));
        S.previewTracks(cut); S.endTracks(true);
        S.setFrame(0);
        draw();
        CHECK(S.length() == 6 && S.followsSound());
        b = U.boxOf(S, Btn::Sound, part(tracks_part::Right), 0);
        CHECK(b.w >= 58 && b.h >= 78);
        const float x = b.x + b.w * 0.5f, y = b.y + b.h * 0.5f;
        const float off = b.x + b.w - x;
        U.touch(S, app::Down, 1, x, y, t += 400);
        for (int i = 1; i <= 3; ++i) {
            U.touch(S, app::Move, 1, x + kFrame * i, y, t += 16);
            draw();
            CHECK(clip(0, 0).length == sound::atFrame(6 + i, 24) && S.length() == 6 + i);
            const ui::Box r = U.boxOf(S, Btn::Sound, part(tracks_part::Right), 0);
            CHECK(std::fabs(r.x + r.w - off - (x + kFrame * i)) < 4.f);
        }
        shot("som-esticar");
        U.touch(S, app::Up, 1, x + kFrame * 3, y, t += 16);
        draw();
        CHECK(S.length() == 9 && S.followsSound() && S.undo() && S.length() == 6);
        // o sistema tira o toque a meio: a duração também volta
        draw();
        b = U.boxOf(S, Btn::Sound, part(tracks_part::Right), 0);
        U.touch(S, app::Down, 1, b.x + 20, b.y + 40, t += 400);
        U.touch(S, app::Move, 1, b.x + 300, b.y + 40, t += 16);
        CHECK(S.length() > 6);
        U.touch(S, app::Cancel, 1, 0, 0, t += 16);
        CHECK(S.length() == 6 && S.undo() && clip(0, 0).length == whole);
        draw();
    }

    // o menu: volume, entrada suave, partir, duplicar, apagar
    S.setFrame(6);
    draw();
    CHECK(tap(Btn::Sound, part(tracks_part::Clip), 0) && U.popup() == ui::Popup::Sound);
    shot("som-menu");
    b = U.boxOf(S, Btn::Slider, 6);
    press(b.x + b.w * 0.25f, b.y + b.h * 0.5f);
    CHECK(clip(0, 0).volume > 35 && clip(0, 0).volume < 60);
    b = U.boxOf(S, Btn::Slider, 7);
    press(b.x + b.w * 0.5f, b.y + b.h * 0.5f);
    CHECK(clip(0, 0).fadeIn > 40000 && clip(0, 0).fadeIn < 56000);
    CHECK(S.undo() && clip(0, 0).fadeIn == 0 && S.undo() && clip(0, 0).volume == 100);
    CHECK(tap(Btn::SoundFollow) && !S.followsSound() && S.length() == 1);
    CHECK(tap(Btn::SoundFollow) && S.followsSound());
    S.setFrame(6);
    draw();
    CHECK(tap(Btn::SoundAct, -1, 0) && S.tracks()[0].clips.size() == 2 && clip(0, 1).start == sound::atFrame(6, 24) && U.popup() == ui::Popup::None);
    const int64_t second = clip(0, 1).id;
    CHECK(tap(Btn::Sound, part(tracks_part::Clip), 1) && U.sounds().chosen == second && tap(Btn::Sound, part(tracks_part::Clip), 1) && tap(Btn::SoundAct, -1, 2));
    CHECK(S.tracks()[0].clips.size() == 1 && S.undo() && S.undo() && S.tracks()[0].clips.size() == 1);

    // um vídeo traz o som dele, num só passo com as imagens
    phone.song = wav(1.0, 200);
    photo::others() = [](const uint8_t* d, size_t n, png::Image* img) { if (n < 1 || d[0] != 'C') return false; img->w = 64; img->h = 48; img->rgba.assign(64 * 48 * 4, 200); return true; };
    auto film = std::make_shared<Film>();
    film->audio = phone.song;
    S.setFrame(2);
    U.bring(S, film, t);
    wait();
    CHECK(S.layerCount() == 3 && S.tracks().size() == 2 && S.tracks()[1].name == "praia" && clip(1, 0).start == sound::atFrame(2, 24) + 4800);
    CHECK(U.sounds().chosen == clip(1, 0).id && U.boxOf(S, Btn::Sound, part(tracks_part::Clip), 1).w > 0);  // a faixa dele fica à vista
    CHECK(S.undo() && S.layerCount() == 2 && S.tracks().size() == 1 && S.redo() && S.tracks().size() == 2);
    // parar a meio não deixa nada
    U.bring(S, film, t);
    U.back(S);
    CHECK(S.layerCount() == 3 && S.tracks().size() == 2 && U.popup() == ui::Popup::None);
    // sem som entra calado; com um som que não se consegue tirar, avisa
    for (const bool locked : {false, true}) {
        U.tick(S, t += 10000);
        auto silent = std::make_shared<Film>();
        silent->locked = locked;
        U.bring(S, silent, t);
        wait();
        CHECK(S.layerCount() == 4 && S.tracks().size() == 2);
        CHECK((U.message() == "O vídeo entrou, mas não se conseguiu ler o som dele") == locked);
        CHECK((U.message() == "Este vídeo não tem som") == !locked);
        CHECK(S.undo() && S.layerCount() == 3);
    }
    // um som que outra app mandou vai direto para a timeline
    {
        const std::string sent = "/tmp/studio-tracks-sent.wav";
        std::FILE* f = std::fopen(sent.c_str(), "wb");
        std::fwrite(phone.song.data(), 1, phone.song.size(), f);
        std::fclose(f);
        U.reading(S);
        U.offer(S, std::make_shared<media::Tune>(sent, "voz.wav"), t);
        CHECK(U.popup() == ui::Popup::Hearing);
        wait();
        CHECK(S.tracks().size() == 3 && S.tracks()[2].name == "voz" && !(f = std::fopen(sent.c_str(), "rb")));
    }
    // mais faixas do que cabem: a nova fica à vista; aberta, veem-se todas; um pedaço passa para outra faixa e a que ficou vazia some-se
    CHECK(U.boxOf(S, Btn::Sound, part(tracks_part::Name), 2).h > 30 && U.boxOf(S, Btn::Sound, part(tracks_part::Name), 0).h < 10);
    shot("som-tres");
    CHECK(tap(Btn::Expand) && U.boxOf(S, Btn::Sound, part(tracks_part::Name), 0).h > 30);
    b = U.boxOf(S, Btn::Sound, part(tracks_part::Clip), 2);
    const ui::Box up = U.boxOf(S, Btn::Sound, part(tracks_part::Empty), 1);
    CHECK(b.w > 0);
    dragTo(b.x + b.w * 0.5f, b.y + 10, b.x + b.w * 0.5f + 700, up.y + 10);
    CHECK(S.tracks().size() == 2 && S.tracks()[1].clips.size() == 2);
    shot("som-aberta");

    // gravar e voltar a abrir: as faixas e os sons estão lá
    const auto mix = S.sound().mix();
    CHECK(mix);
    std::vector<int16_t> before(9600), after(9600);
    mix->take(30000, 4800, before.data());
    CHECK(S.save(false));
    S.close();
    CHECK(S.open(file) && S.tracks().size() == 2);
    for (int i = 0; i < 2000 && S.sound().working(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(2));
    CHECK(S.sound().mix());
    if (S.sound().mix()) S.sound().mix()->take(30000, 4800, after.data());
    CHECK(before == after && std::any_of(after.begin(), after.end(), [](int16_t v) { return v > 3000; }));
    S.close();
    std::remove(file.c_str());
    std::printf(failures ? "studio_tracks_test: %d falhas\n" : "studio_tracks_test OK\n", failures);
    return failures ? 1 : 0;
}
