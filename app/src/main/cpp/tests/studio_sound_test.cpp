// O som: as contas das faixas, abrir e passar a 48 kHz, a mistura, quem toca, e guardar, desfazer e recuperar no projeto.
#include <chrono>
#include <cmath>
#include <cstdio>
#include <thread>

#include "studio_dedit.hpp"
#include "studio_rescue.hpp"
#include "studio_sound.hpp"

using namespace studio;
using namespace studio::sound;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHOU %s:%d: %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static std::vector<uint8_t> wav(int rate, int channels, double seconds, double hz, double level = 0.5) {
    std::vector<uint8_t> f;
    const uint32_t n = static_cast<uint32_t>(rate * seconds), bytes = n * static_cast<uint32_t>(channels) * 2;
    const auto put = [&](uint32_t v, int k) { for (int i = 0; i < k; ++i) f.push_back(static_cast<uint8_t>(v >> (8 * i))); };
    const auto tag = [&](const char* s) { f.insert(f.end(), s, s + 4); };
    tag("RIFF"); put(36 + bytes, 4); tag("WAVE"); tag("fmt "); put(16, 4); put(1, 2); put(static_cast<uint32_t>(channels), 2); put(static_cast<uint32_t>(rate), 4);
    put(static_cast<uint32_t>(rate * channels * 2), 4); put(static_cast<uint32_t>(channels * 2), 2); put(16, 2); tag("data"); put(bytes, 4);
    for (uint32_t i = 0; i < n; ++i) for (int c = 0; c < channels; ++c) put(static_cast<uint16_t>(static_cast<int16_t>(std::lround(std::sin(2 * M_PI * hz * i / rate) * level * 32767))), 2);
    return f;
}
static Raw rawOf(const std::vector<uint8_t>& f) {
    char name[] = "/tmp/studio-sound-XXXXXX";
    const int fd = ::mkstemp(name);
    ::unlink(name);
    CHECK(::write(fd, f.data(), f.size()) == static_cast<ssize_t>(f.size()));
    return Raw(fd, 0, static_cast<int64_t>(f.size()));
}
static std::shared_ptr<Pcm> opened(const std::vector<uint8_t>& f) {
    auto p = std::make_shared<Pcm>();
    const std::atomic<bool> no{false};
    openInto(rawOf(f), "/tmp", p.get(), no);
    return p;
}
static Clip clip(int64_t id, int64_t start, int64_t length, int64_t from = 0, int64_t total = 480000) {
    Clip c;
    c.id = id; c.blob = 7; c.start = start; c.from = from; c.length = length; c.total = total;
    return c;
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    // frames e amostras: ir e vir dá o mesmo frame em todas as velocidades
    for (const int fps : {1, 7, 12, 24, 25, 30, 60}) for (int f = 0; f < 3000; ++f) { const int64_t at = atFrame(f, fps); if (frameAt(at, fps) != f || (at > 0 && frameAt(at - 1, fps) != f - 1)) { CHECK(false); break; } }

    // as faixas: nunca uns por cima dos outros
    {
        Tracks t(2);
        t[0].id = 1; t[1].id = 2;
        t[0].clips = {clip(10, 0, 48000), clip(11, 96000, 48000)};
        t[1].clips = {clip(12, 0, 24000)};
        CHECK(fit(t[0], 48000, 60000) == 48000 && fit(t[0], 48001, 60000) == 144000 && fit(t[0], 10, 500000) == 500000);
        CHECK(move(t, 10, 60000, 0) && clipOf(t, 10)->start == 48000 && move(t, 10, -500, 0) && clipOf(t, 10)->start == 0);
        CHECK(move(t, 12, 50000, 0) && t[1].clips.empty() && t[0].clips.size() == 3 && t[0].clips[1].id == 12 && clipOf(t, 12)->start == 50000);
        CHECK(move(t, 12, 0, 1) && t[1].clips.size() == 1);
        // aparar: o som não anda, não passa do que há nem do vizinho, e fica sempre qualquer coisa
        CHECK(trim(t, 11, true, 100000) && clipOf(t, 11)->from == 4000 && clipOf(t, 11)->length == 44000);
        CHECK(trim(t, 11, true, 0) && clipOf(t, 11)->start == 96000 && clipOf(t, 11)->from == 0);
        CHECK(trim(t, 10, false, 1000000) && clipOf(t, 10)->length == 96000);
        CHECK(trim(t, 11, false, 100000000) && clipOf(t, 11)->length == 480000);
        CHECK(trim(t, 11, false, 0) && clipOf(t, 11)->length == kShortest);
        CHECK(trim(t, 11, false, 144000) && trim(t, 11, true, 200000) && clipOf(t, 11)->length == kShortest && clipOf(t, 11)->start == 144000 - kShortest);
        t[0].clips[1].fadeIn = 100000; t[0].clips[1].fadeOut = 5;
        trim(t, 11, false, 200000);
        const Clip was = *clipOf(t, 11);
        CHECK(was.fadeIn + was.fadeOut <= was.length);
        // partir: as duas metades são o mesmo
        CHECK(!split(t, 11, was.start + 10, 20) && split(t, 11, was.start + 20000, 20));
        CHECK(clipOf(t, 20)->start == was.start + 20000 && clipOf(t, 20)->from == was.from + 20000 && clipOf(t, 11)->length + clipOf(t, 20)->length == was.length);
        CHECK(duplicate(t, 12, 30) && clipOf(t, 30)->start == 24000 && remove(t, 30) && t.size() == 2 && remove(t, 12) && t.size() == 1 && !remove(t, 12));
    }

    // abrir: 44,1 kHz passa a 48 sem perder a altura, a força nem o comprimento; um canal dá os dois lados
    for (const int rate : {8000, 22050, 44100, 48000, 96000}) for (const int ch : {1, 2}) {
        const auto p = opened(wav(rate, ch, 1.0, 1000));
        CHECK(p->state() == Pcm::Open && std::llabs(p->ready() - 48000) <= 40);
        double e = 0, a = 0, b = 0;
        for (int64_t i = 4000; i < 40000; ++i) { const int16_t* s = p->at(i); e += static_cast<double>(s[0]) * s[0]; a += s[0] * std::sin(2 * M_PI * 1000 * i / 48000); b += s[0] * std::cos(2 * M_PI * 1000 * i / 48000); CHECK(s[0] == s[1]); }
        const double rms = std::sqrt(e / 36000), tone = 2 * std::hypot(a, b) / 36000;
        CHECK(std::fabs(rms / (0.5 * 32767 / std::sqrt(2)) - 1) < 0.02 && tone / (rms * std::sqrt(2)) > 0.9999);  // só aquele som, nada inventado
        CHECK(p->peak(4800, 9600) >= 126 && p->peak(4800, 9600) <= 129);
    }
    {   // o que não cabe em 48 kHz desaparece em vez de virar outro som
        const auto p = opened(wav(96000, 1, 0.5, 34000));
        int most = 0;
        for (int64_t i = 500; i < 20000; ++i) most = std::max(most, std::abs(static_cast<int>(p->at(i)[0])));
        CHECK(most < 60);
        CHECK(opened({1, 2, 3})->state() == Pcm::Broken);
        auto cut = wav(48000, 2, 1.0, 500);
        cut.resize(cut.size() / 2);
        const auto half = opened(cut);
        CHECK(half->state() == Pcm::Open && std::llabs(half->ready() - 24000) < 40);
        const auto lengthy = opened(wav(48000, 2, 7.0, 500));  // passa de um bocado para o outro
        CHECK(lengthy->ready() == 48000 * 7 && std::abs(lengthy->at(Pcm::kChunk)[0] - static_cast<int>(std::lround(std::sin(2 * M_PI * 500 * Pcm::kChunk / 48000.0) * 0.5 * 32767))) <= 1);
    }

    // a mistura
    const auto tone = opened(wav(48000, 2, 10.0, 440));
    const auto open = [&](int64_t) -> std::shared_ptr<const Pcm> { return tone; };
    Tracks t(1);
    t[0].clips = {clip(1, 1000, 100000, 5000)};
    std::vector<float> a(400000), b(400000);
    const auto render = [&](const Tracks& tr, std::vector<float>* out) { std::fill(out->begin(), out->end(), 0.f); Mix(tr, open).add(0, 200000, out->data()); };
    render(t, &a);
    CHECK(a[2 * 999] == 0.f && a[2 * 101000] == 0.f && std::fabs(a[2 * 50000] - tone->at(54000)[0] / 32768.f) < 1e-6);
    Tracks two = t;
    split(two, 1, 40000, 2);
    render(two, &b);
    float worst = 0;
    for (size_t i = 0; i < a.size(); ++i) worst = std::max(worst, std::fabs(a[i] - b[i]));
    CHECK(worst < 1e-6f);  // partido sem mexer ouve-se igual
    b.assign(b.size(), 0.f);
    { const Mix m(t, open); for (int at = 0; at < 200000; at += 777) m.add(at, std::min(777, 200000 - at), &b[static_cast<size_t>(at) * 2]); }
    CHECK(a == b);  // aos bocados é o mesmo
    t[0].volume = 50; t[0].clips[0].volume = 50; t[0].clips[0].fadeIn = 20000;
    render(t, &b);
    CHECK(std::fabs(b[2 * 60000] - a[2 * 60000] * 0.25f) < 1e-5 && std::fabs(b[2 * 11000] - a[2 * 11000] * 0.125f) < 1e-4);
    t[0].muted = true;
    CHECK(Mix(t, open).empty());
    t[0].muted = false; t[0].volume = 200; t[0].clips[0].volume = 200;
    std::vector<int16_t> s16(2000);
    Mix(t, open).take(50000, 1000, s16.data());
    CHECK(*std::max_element(s16.begin(), s16.end()) == 32767);  // demasiado alto fica no máximo, não dá a volta

    // quem toca: dá a volta na duração certa e diz onde vai
    {
        struct Fake : Speaker {
            std::function<void(float*, int)> fill; std::atomic<bool> on{false}; std::vector<float> all; std::mutex m;
            bool start(std::function<void(float*, int)> f) override { std::lock_guard<std::mutex> g(m); fill = std::move(f); all.clear(); on = true; return true; }
            void stop() override { on = false; }
            int64_t heard() override { std::lock_guard<std::mutex> g(m); return static_cast<int64_t>(all.size() / 2); }
            void pull(int n) { std::lock_guard<std::mutex> g(m); all.resize(all.size() + static_cast<size_t>(n) * 2); fill(&all[all.size() - static_cast<size_t>(n) * 2], n); }
        };
        auto fake = std::make_unique<Fake>();
        Fake* const f = fake.get();
        Player p(std::move(fake));
        const auto on = [&] { for (int i = 0; i < 2000 && !f->on; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1)); std::this_thread::sleep_for(std::chrono::milliseconds(5)); };
        Tracks x(1);
        x[0].clips = {clip(1, 0, 100000)};
        const auto mix = std::make_shared<const Mix>(x, open);
        CHECK(p.heard() == 0);
        p.play(mix, 90000, 100000);
        on();
        for (int i = 0; i < 100; ++i) f->pull(333);
        CHECK(p.heard() == 33300 && std::fabs(f->all[2 * 20000] - tone->at(10000)[0] / 32768.f) < 1e-6);
        // mudar a mistura muitas vezes enquanto outro fio toca: nada rebenta
        std::thread hear([&] { for (int i = 0; i < 3000; ++i) f->pull(64); });
        for (int i = 0; i < 3000; ++i) p.change(std::make_shared<const Mix>(x, open));
        hear.join();
        p.change(std::make_shared<const Mix>());
        f->pull(100);
        CHECK(f->all.back() == 0.f);
        p.stop();
        for (int i = 0; i < 2000 && f->on; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        CHECK(!f->on);
        p.play(mix, 1000, 0, 4000);  // só um bocadinho
        on();
        f->pull(10000);
        CHECK(std::fabs(f->all[2 * 300] - tone->at(1300)[0] / 32768.f) < 1e-6 && f->all[2 * 4000] == 0.f && std::fabs(f->all[2 * 3999]) < 0.01f);
    }

    // no projeto: guardar, abrir, desfazer, limpar o ficheiro e recuperar
    {
        const std::string path = "/tmp/studio_sound_test.studio";
        const auto clean = [&] { for (const char* e : {"", ".bak", ".info", ".copia", ".compact", ".novo"}) std::remove((path + e).c_str()); };
        clean();
        const std::vector<uint8_t> file = wav(44100, 2, 1.0, 300);
        std::vector<uint8_t> before;
        int64_t blob = -1;
        {
            pstore::Project p;
            CHECK(p.create(path));
            dedit::Editor ed(&p);
            ed.addLayer(0, "Camada 1", 0);
            blob = p.keepFile(file);
            const std::vector<uint8_t>* staged = nullptr;
            uint64_t off = 0; uint32_t len = 0;
            CHECK(p.whereIs(blob, &off, &len, &staged) && staged && *staged == file && !p.whereIs(blob + 1, &off, &len, &staged));
            Tracks tr(1);
            tr[0].id = p.doc.nextId++; tr[0].name = "Voz";
            tr[0].clips = {clip(p.doc.nextId++, 4800, 30000)};
            tr[0].clips[0].blob = blob; tr[0].clips[0].name = "olá.wav"; tr[0].clips[0].fadeOut = 77; tr[0].clips[0].volume = 130;
            ed.setTracks(tr);
            CHECK(ed.undo() && p.doc.tracks.empty() && p.commit().ok);
            std::set<uint64_t> used;
            ed.blobs(used);
            CHECK(used.count(static_cast<uint64_t>(blob)));  // ainda se pode refazer: não se deita fora
            CHECK(ed.redo() && p.doc.tracks.size() == 1);
            p.compactMinBytes = 0; p.compactFactor = 0;
            CHECK(p.commit().compacted);
            before = pdoc::canonical(p.doc);
            CHECK(p.whereIs(blob, &off, &len, &staged) && !staged && len == file.size());
            Raw r(::open(path.c_str(), O_RDONLY), static_cast<int64_t>(off), len);
            std::vector<uint8_t> back(len);
            CHECK(r.read(0, back.data(), len) && back == file && !r.read(1, back.data(), len));
            CHECK(ed.stretchLayer(0, 40) && p.doc.length() == 40 && ed.undo() && p.doc.length() == 1);
        }
        {
            pstore::Project p;
            CHECK(p.open(path) && pdoc::canonical(p.doc) == before && p.doc.tracks[0].clips[0].name == "olá.wav" && p.doc.tracks[0].clips[0].volume == 130);
        }
        FILE* f = std::fopen(path.c_str(), "r+b");
        std::fputc(0, f);  // o cabeçalho estragado
        std::fclose(f);
        std::remove((path + ".bak").c_str());
        const rescue::Report rep = rescue::recover(path);
        pstore::Project p;
        CHECK(rep.err.empty() && p.open(path) && p.doc.tracks.size() == 1 && p.doc.tracks[0].clips[0].blob == blob);
        const std::vector<uint8_t>* staged = nullptr;
        uint64_t off; uint32_t len;
        CHECK(p.whereIs(blob, &off, &len, &staged) && len == file.size());
        // acabaram-se os sons: na próxima vez também não há
        dedit::Editor ed(&p);
        ed.setTracks({});
        CHECK(p.commit().ok);
        p.close();
        pstore::Project q;
        CHECK(q.open(path) && q.doc.tracks.empty());
        clean();
    }
    // a velocidade: o mesmo som no dobro do tempo ou em metade, sem estalos nem buracos, igual aos bocados e de uma vez
    {
        const std::shared_ptr<Pcm> one = opened(wav(48000, 1, 1.0, 400));
        CHECK(one->state() == Pcm::Open);
        const auto rate = [&](int32_t speed, int64_t length, int block) {
            Tracks t(1);
            Clip c;
            c.id = 1; c.total = 48000; c.length = length; c.speed = speed; c.start = 100;
            t[0].clips = {c};
            const Mix m(t, [&](int64_t) -> std::shared_ptr<const Pcm> { return one; });
            std::vector<float> out(2 * 110000, 0.f);
            for (int64_t at = 0; at < 110000; at += block) m.add(at, static_cast<int>(std::min<int64_t>(block, 110000 - at)), &out[static_cast<size_t>(at) * 2]);
            return out;
        };
        for (const int32_t speed : {500, 750, 1500, 2000, 4000}) {
            const int64_t length = 48000LL * 1000 / speed;
            const std::vector<float> all = rate(speed, length, 110000), bits = rate(speed, length, 333);
            CHECK(all == bits);
            int turns = 0;
            float most = 0.f, jump = 0.f;
            for (int64_t i = 101; i < 100 + length; ++i) {
                const float a = all[static_cast<size_t>(i - 1) * 2], b = all[static_cast<size_t>(i) * 2];
                turns += a <= 0.f && b > 0.f; most = std::max(most, std::fabs(b)); jump = std::max(jump, std::fabs(b - a));
            }
            CHECK(std::abs(turns - 400) <= 3 && most > 0.45f && most < 0.52f && jump < 0.03f * static_cast<float>(speed) / 1000.f + 0.02f);
            CHECK(all[static_cast<size_t>(100 + length + 5) * 2] == 0.f && all[50] == 0.f);
        }
    }
    std::printf(failures ? "%d falhas\n" : "studio_sound_test OK\n", failures);
    return failures ? 1 : 0;
}
