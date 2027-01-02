// A nuvem a funcionar, no computador: um telemóvel com projetos entra na conta e guarda-os; fica sem internet, muda um, e continua quando ela volta; outro
// telemóvel, vazio, entra com a mesma conta e encontra lá tudo; abre um. O servidor é a cópia de testes (servidor/testes/montar.sh), nunca o verdadeiro.
// De app/src/main/cpp:  g++ -std=c++17 -O2 -pthread -I. -Itests ../../../../ferramentas/montra/nuvem.cpp -o /tmp/nuvem
//                       /tmp/nuvem <pasta> Roboto-Regular.ttf http://127.0.0.1:7100
#include <chrono>
#include <cstdio>
#include <functional>
#include <string>
#include <thread>
#include <unistd.h>

#include "cloud_wire.hpp"
#include "seal_cases.hpp"
#include "studio_desk.hpp"
using namespace studio;

static constexpr int W = 1640, H = 720, TOP = 72;
static std::string S0, kOut, kId, kToken;
static std::atomic<int> gNet{static_cast<int>(cloud::Net::Free)};
static std::atomic<unsigned> gSlow{150000};
static ui::Ui U;
static font::Font F;
static std::string caption;
static FILE* pipe_ = nullptr;
static std::vector<uint8_t> frame(static_cast<size_t>(W) * (H + TOP) * 4);
static float mx = -99, my = -99, press = 0;
static ui::MaskCache masks;
using Way = std::vector<std::array<float, 2>>;
constexpr float PI = 3.14159265f;

static int64_t now() { static const auto t0 = std::chrono::steady_clock::now(); return 1000 + std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count(); }
static std::string part(const std::string& j, const char* k) { json::Value v; json::parse(j.data(), j.size(), &v); return v[k].str(); }

static Way ring(float cx, float cy, float rx, float ry, float a0 = -PI / 2, float a1 = 1.5f * PI + 0.05f) { Way w; for (int i = 0; i <= 56; ++i) { const float a = a0 + (a1 - a0) * i / 56; w.push_back({cx + rx * std::cos(a), cy + ry * std::sin(a)}); } return w; }
static Way poly(Way p) { p.push_back(p[0]); Way w; for (size_t i = 1; i < p.size(); ++i) for (int k = 0; k <= 10; ++k) w.push_back({p[i - 1][0] + (p[i][0] - p[i - 1][0]) * k / 10.f, p[i - 1][1] + (p[i][1] - p[i - 1][1]) * k / 10.f}); return w; }
struct Pen {
    app::Session& S; int64_t t = 1000;
    std::array<float, 2> scr(float x, float y) const { float a, b; S.view().apply(x, y, &a, &b); return {a, b}; }
    void ink(const Way& w, uint32_t c, float width) { S.tool = app::Tool::Pen; S.color = c; S.width = width; t += 400; for (size_t i = 0; i < w.size(); ++i) { auto q = scr(w[i][0], w[i][1]); t += 8; S.pointer(i ? app::Move : app::Down, 1, q[0], q[1], 1.f, t); } auto z = scr(w.back()[0], w.back()[1]); S.pointer(app::Up, 1, z[0], z[1], 1.f, t += 8); }
    void pour(float x, float y, uint32_t c) { S.color = c; auto q = scr(x, y); S.bucketAt(q[0], q[1]); }
};
constexpr uint32_t K = 0xFF1D1F2Au;
/** Um desenho simples, diferente em cada projeto e em cada frame. */
static void scene(Pen& p, int which, int f) {
    const float s = std::sin(f * 1.0472f);
    if (which == 0) {  // um gato
        const float y = 380 + 14 * s;
        p.ink(poly({{470, y - 90}, {500, y - 230}, {585, y - 150}, {695, y - 150}, {780, y - 230}, {810, y - 90}, {790, y + 90}, {640, y + 160}, {490, y + 90}}), K, 9);
        p.pour(640, y, 0xFFF2A65Au); p.pour(20, 20, 0xFFDDEFE6u);
        for (float e : {-75.f, 75.f}) { p.ink(ring(640 + e, y - 20, 24, f == 2 ? 4 : 28), K, 8); p.pour(640 + e, y - 20, K); p.ink({{640 + e * 1.5f, y + 55}, {640 + e * 2.9f, y + 40 + 8 * s}}, K, 5); }
        p.ink(ring(640, y + 40, 32, 24, 0.2f, PI - 0.2f), K, 7);
    } else if (which == 1) {  // um planeta
        p.pour(640, 360, 0xFF1F2547u);
        p.ink(ring(640, 360, 170, 170), 0xFF2D356Bu, 6); p.pour(640, 360, 0xFF7C6CF2u);
        p.ink(ring(640, 360, 290, 62, 0.35f, 2 * PI - 3.4f + 3.05f), 0xFFF4D06Fu, 15);
        for (int i = 0; i < 14; ++i) p.ink(ring(90 + 87.f * i, 90 + 73.f * ((i * 5 + f) % 9), 4, 4), 0xFFFFFFFFu, 6);
    } else if (which == 2) {  // uma bola que salta
        const float u = f / 6.f, y = 170 + 320 * std::fabs(2 * u - 1);
        p.ink({{0, 590}, {1280, 590}}, K, 7); p.pour(640, 680, 0xFF8BC48Au); p.pour(20, 20, 0xFFBFE3F7u);
        p.ink(ring(260 + 130.f * f, y, 74, 74), K, 9); p.pour(260 + 130.f * f, y, 0xFFE4572Eu);
    } else if (which == 3) {  // uma casa à noite
        p.ink({{0, 570}, {1280, 570}}, K, 8); p.pour(20, 20, 0xFF26345Cu); p.pour(20, 690, 0xFF35563Cu);
        p.ink(poly({{480, 570}, {480, 360}, {800, 360}, {800, 570}}), K, 9); p.pour(520, 540, 0xFFE8D9B8u);
        p.ink(poly({{440, 360}, {640, 210}, {840, 360}}), K, 9); p.pour(640, 300, 0xFFB5483Bu);
        p.ink(poly({{590, 570}, {590, 450}, {690, 450}, {690, 570}}), K, 7); p.pour(640, 520, f % 2 ? 0xFFF4C95Du : 0xFFFFE08Au);
        p.ink(ring(1020, 150, 62, 62), 0xFFF7F0CFu, 6); p.pour(1020, 150, 0xFFF7F0CFu);
    } else {  // um foguetão
        const float y = 400 - 34.f * f;
        p.pour(640, 360, 0xFF0F1B33u);
        p.ink(poly({{590, y + 130}, {590, y - 60}, {640, y - 170}, {690, y - 60}, {690, y + 130}}), 0xFF8FA4C8u, 8); p.pour(640, y + 60, 0xFFEFF3FAu);
        p.ink(ring(640, y - 30, 25, 25), 0xFF2F6FDEu, 9); p.ink(poly({{610, y + 136}, {640, y + 230 + 30 * s}, {670, y + 136}}), 0xFFFF9F1Cu, 9); p.pour(640, y + 170, 0xFFFFD166u);
        for (int i = 0; i < 12; ++i) p.ink(ring(70 + 103.f * i, 60 + 79.f * ((i * 5 + f) % 9), 4, 4), 0xFFFFFFFFu, 6);
    }
}
static void fill(const std::string& root) {
    static const char* kNames[] = {"Gato curioso", "Planeta", "Bola a saltar", "Casa à noite", "Foguetão"};
    shelf::Shelf shelf(root);
    cover::Studio covers;
    for (int k = 4; k >= 0; --k) {
        app::Session s; s.setViewport(W, H);
        const std::string id = shelf.reserve();
        s.create(shelf.file(id), 1280, 720, 12, shelf::Shelf::birth(id, kNames[k]));
        s.snapShapes = false;
        Pen p{s};
        for (int f = 0; f < 6; ++f) { if (f) s.addFrame(); scene(p, k, f); }
        s.setFrame(0);
        s.save();
        covers.shoot(s, shelf.cover(id)); covers.wait();
        s.close();
        safety::keeper().settle(shelf.file(id));
        ::usleep(1100000);  // cada um com a sua hora
    }
}

struct Phone {
    app::Session S;
    std::unique_ptr<desk::Desk> D;
    std::string root;
    explicit Phone(std::string r) : root(std::move(r)) {
        ::mkdir(root.c_str(), 0700);
        S.setViewport(W, H);
        D = std::make_unique<desk::Desk>(root, S, U);
        pro::Account& k = D->account();
        k.device = cases::kPhone; k.key = cases::kTestKey; k.base = "https://contas.teste";
        k.send = [](const std::string& url, const std::string*, const pro::Heads&) -> pro::Reply {
            if (gNet == static_cast<int>(cloud::Net::None)) return {};
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
            if (url.find("/auth/v1/token") != std::string::npos) return {200, "{\"access_token\":\"" + kToken + "\",\"refresh_token\":\"R\",\"expires_in\":3600,\"user\":{\"id\":\"" + kId + "\",\"email\":\"ana@exemplo.com\"}}", ""};
            if (url.find("/functions/v1/conta") != std::string::npos) return {200, "{\"pro\":false}", ""};
            return {404, "{}", ""};
        };
        k.open(root + "/conta.txt");
        D->home().pro().outside = [](const std::string&) {};
        D->ferry().trusted = [](const std::string& u) { return u.compare(0, S0.size() + 1, S0 + "/") == 0; };
        D->ferry().patient = true;
        D->ferry().wire([](const cloud::Ask& a) { if (gNet == static_cast<int>(cloud::Net::None)) return cloud::Reply{}; if (a.method == "PUT" || a.method == "GET") ::usleep(gSlow.load()); return ::wire::send(a); }, [] { return static_cast<cloud::Net>(gNet.load()); }, S0 + "/functions/v1/nuvem");
        D->home().layout(W, H);
    }
    ~Phone() { D.reset(); }
    home::Home& h() { return D->home(); }
    void paint() {
        ui::Painter c(frame.data(), W * 4, W, TOP, &masks);
        c.rrect(ui::Box{0, 0, W, TOP}, 0, 0xFF0E0F12u);
        c.text(F, caption, (W - F.width(caption, 27)) * 0.5f, 46, 27, 0xFFFFFFFFu);
        uint8_t* at = frame.data() + static_cast<size_t>(W) * TOP * 4;
        if (D->atHome()) h().draw(at, W * 4);
        else { S.render(); std::copy(S.screen().begin(), S.screen().end(), at); U.draw(at, W * 4, S); }
        if (mx > -50) { ui::Painter g(at, W * 4, W, H, &masks); g.circle(mx, my, 15 - 2 * press, press > 0 ? 0xE05B86FFu : 0x905B86FFu); g.border(ui::Box{mx - 16, my - 16, 32, 32}, 16, 2.5f, 0xFFFFFFFFu); }
    }
    void frames(int n) {
        static auto next = std::chrono::steady_clock::now();
        for (int i = 0; i < n; ++i) {
            next = std::max(next + std::chrono::microseconds(33333), std::chrono::steady_clock::now() - std::chrono::milliseconds(200));
            const int64_t t = now();
            S.tick(t); if (S.isOpen()) U.tick(S, t); D->tick(t);
            paint();
            std::fwrite(frame.data(), 1, frame.size(), pipe_);
            std::this_thread::sleep_until(next);
        }
    }
    void keep(const std::string& name) {
        const float x = mx; mx = -99; paint(); mx = x;
        if (FILE* f = std::fopen((kOut + "/" + name + ".ppm").c_str(), "wb")) { std::fprintf(f, "P6 %d %d 255\n", W, H); for (size_t i = static_cast<size_t>(W) * TOP * 4; i < frame.size(); i += 4) std::fwrite(&frame[i], 1, 3, f); std::fclose(f); }
    }
    void tap(const ui::Box& z) {
        if (z.w <= 0) { std::printf("sem botão (%s)\n", caption.c_str()); return; }
        const float x = z.x + z.w * 0.5f, y = z.y + z.h * 0.5f, x0 = mx < -50 ? x + 80 : mx, y0 = my < -50 ? y + 160 : my;
        for (int j = 1; j <= 12; ++j) { const float u = j / 12.f, e = u * u * (3 - 2 * u); mx = x0 + (x - x0) * e; my = y0 + (y - y0) * e; frames(1); }
        press = 1; h().touch(app::Down, 1, x, y, now()); frames(4); h().touch(app::Up, 1, x, y, now()); press = 0; frames(2);
    }
    void away() { mx = my = -99; }
    void write(const std::string& s) { for (size_t i = 1; i <= s.size(); ++i) { if (h().typing()) h().typing()->receive(s.substr(0, i), i, false); frames(1); } }
    cloud::Pane& pane() { return h().options().cloud; }
    void cloudPage() { tap(h().boxOf(home::Btn::Settings)); frames(8); tap(h().options().boxOf(settings::Btn::Part, static_cast<int>(settings::Part::Cloud))); }
    void enter() {
        tap(pane().boxOf(cloud::Pane::Key::Enter)); frames(12);
        tap(h().options().boxOf(settings::Btn::Mail)); away(); frames(18);
        tap(h().pro().boxOf(counter::Act::Email)); write("ana@exemplo.com"); h().endTyping(); frames(4);
        tap(h().pro().boxOf(counter::Act::Password)); write("uma senha boa"); h().endTyping(); away();
        for (int i = 0; i < 200 && h().page() != home::Page::Settings; ++i) frames(1);
        frames(20);
        tap(h().options().boxOf(settings::Btn::Part, static_cast<int>(settings::Part::Cloud)));
    }
    bool until(const std::string& head, int most = 1500) { for (int i = 0; i < most; ++i) { if (pane().headline() == head) return true; frames(1); } std::printf("não chegou a: %s (%s)\n", head.c_str(), pane().headline().c_str()); return false; }
    void out() { tap(h().options().boxOf(settings::Btn::Back)); away(); }
};

int main(int argc, char** argv) {
    if (argc < 4) { std::printf("nuvem <pasta> <letras.ttf> <servidor de testes>\n"); return 1; }
    kOut = argv[1]; S0 = argv[3];
    lang::state().chosen = 0;
    if (!F.load(argv[2]) || !U.loadFont(argv[2])) return 2;
    U.density = 2.f; U.layout(W, H);
    const std::string who = ::wire::post(S0, "/teste/pessoa", "{\"email\":\"ana@exemplo.com\"}");
    kId = part(who, "id"); kToken = part(who, "token");
    if (kId.empty()) { std::printf("sem servidor de testes\n"); return 3; }
    char dir[] = "/tmp/nuvem-XXXXXX";
    if (!::mkdtemp(dir)) return 4;
    const std::string a = std::string(dir) + "/um", b = std::string(dir) + "/dois";
    ::mkdir(a.c_str(), 0700);
    fill(a);
    pipe_ = popen(("ffmpeg -loglevel error -y -f rawvideo -pix_fmt rgba -s 1640x792 -r 30 -i - -c:v libx264 -preset medium -crf 21 -pix_fmt yuv420p -movflags +faststart " + kOut + "/nuvem.mp4").c_str(), "w");
    std::string changed;
    {
        Phone p(a);
        caption = "Primeiro telemóvel, com cinco projetos";
        p.frames(40);
        p.cloudPage(); p.frames(30); p.keep("1-sem-conta");
        caption = "Entra na conta, e os projetos guardam-se sozinhos";
        p.enter(); p.away();
        for (int i = 0; i < 400 && p.pane().headline() != tr("A guardar"); ++i) p.frames(1);
        p.frames(40); p.keep("2-a-guardar");
        p.until(tr("Tudo guardado")); p.frames(45); p.keep("3-tudo-guardado");
        caption = "Sem internet: muda um projeto";
        gNet = static_cast<int>(cloud::Net::None);
        {   // desenha-se por cima do gato, como se tivesse sido aberto
            for (const auto& c : p.D->shelf().list()) if (c.name == "Gato curioso") changed = c.id;
            app::Session s; s.setViewport(W, H); s.open(p.D->shelf().file(changed)); s.snapShapes = false; s.setFrame(0);
            Pen q{s}; q.t = 900000; q.ink(ring(640, 560, 60, 30), 0xFFC0392Bu, 16); s.save();
            cover::Studio covers; covers.shoot(s, p.D->shelf().cover(changed)); covers.wait(); s.close(); safety::keeper().settle(p.D->shelf().file(changed));
        }
        p.pane().open();
        p.until(tr("Sem internet")); p.frames(60); p.keep("4-sem-internet");
        caption = "A internet volta, e vai só o que mudou";
        gNet = static_cast<int>(cloud::Net::Free);
        p.D->ferry().nudge();
        p.until(tr("Tudo guardado")); p.frames(50);
        p.tap(p.pane().boxOf(cloud::Pane::Key::Row, changed)); p.away(); p.frames(60); p.keep("5-versoes");
        caption = "As versões anteriores ficam lá, e podem voltar";
        p.frames(50);
        // o espaço acaba (na cópia do servidor finge-se que um pedaço é enorme): nada se apaga, e diz-se
        p.tap(p.pane().boxOf(cloud::Pane::Key::Back)); p.away();
        caption = "Sem espaço: nada se apaga, e diz como ter mais";
        const std::string one = "(select v.manifest from public.cloud_versions v join public.cloud_projects p on p.user_id = v.user_id and p.id = v.project and p.head = v.n where v.user_id = '" + kId + "' and p.card->>'name' = 'Planeta')";
        ::wire::post(S0, "/teste/sql", "alter table public.cloud_pieces drop constraint if exists cloud_pieces_size_check");
        ::wire::post(S0, "/teste/sql", "update public.cloud_pieces set size = size + 200000000 where id = " + one);
        std::string extra;
        { shelf::Shelf& sh = p.D->shelf(); extra = sh.reserve(); app::Session s; s.setViewport(W, H); s.create(sh.file(extra), 1280, 720, 12, shelf::Shelf::birth(extra, "Ideia nova")); s.snapShapes = false; Pen q{s}; q.t = 2000000; scene(q, 1, 3); q.ink(ring(640, 360, 240, 240), 0xFFFF9F1Cu, 9); for (int i = 0; i < 150; ++i) q.ink(ring(100.f + 7.3f * i, 80.f + static_cast<float>(i * 37 % 560), 30, 22), 0xFFFFFFFFu, 2); s.save(); cover::Studio covers; covers.shoot(s, sh.cover(extra)); covers.wait(); s.close(); safety::keeper().settle(sh.file(extra)); }
        p.D->ferry().nudge();
        p.until(tr("Falta espaço")); p.frames(60); p.keep("5b-sem-espaco");
        p.tap(p.pane().boxOf(cloud::Pane::Key::Row, extra)); p.away(); p.frames(75); p.keep("5c-ganhar-espaco");
        p.D->shelf().discard(extra); p.D->shelf().destroy(extra);
        ::wire::post(S0, "/teste/sql", "update public.cloud_pieces set size = size - 200000000 where id = " + one);
    }
    {
        gSlow = 1100000;
        Phone p(b);
        caption = "Outro telemóvel, vazio, com a mesma conta";
        p.frames(50);
        p.cloudPage(); p.frames(10);
        p.enter(); p.away();
        for (int i = 0; i < 400 && p.pane().headline() != tr("A trazer") && p.pane().headline() != tr("Tudo guardado"); ++i) p.frames(1);
        p.frames(25); p.keep("6-a-trazer");
        p.until(tr("Tudo guardado")); p.frames(40); p.keep("7-chegou-tudo");
        caption = "Os projetos estão todos lá";
        p.out(); p.frames(60); p.keep("8-lista");
        caption = "Abre e continua a desenhar";
        int at = -1;
        for (size_t i = 0; i < p.h().cards().size(); ++i) if (p.h().cards()[i].id == changed) at = static_cast<int>(i);
        std::printf("no outro: %zu projetos, o mudado %s\n", p.h().cards().size(), at >= 0 ? "está" : "falta");
        p.tap(p.h().boxOf(home::Btn::Card, at)); p.away();
        for (int i = 0; i < 90 && p.D->atHome(); ++i) p.frames(1);
        p.frames(30); p.S.play(true, now()); p.frames(75); p.S.play(false, now()); p.frames(20); p.keep("9-aberto");
    }
    pclose(pipe_);
    return 0;
}
