// A nuvem sem internet: os pedaços e o manifesto (o que se envia volta igual, e o que vem estragado recusa-se), a sincronização com um servidor a fingir, e o
// painel das Definições mexido com os dedos. Com uma cópia verdadeira do servidor corre o studio_cloud_live_test, à mão.
#include <cstdio>
#include <random>
#include <string>

#include "seal_cases.hpp"
#include "studio_desk.hpp"
using namespace studio;
using cloud::Mark;
using cloud::Pane;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)
static const std::string kBase = "/tmp/studio_cloud_" + std::to_string(::getpid());
static std::atomic<int64_t> gTime{1800000000};
static ui::Ui U;
static int64_t t = 1000;

/** O servidor, com uma só conta: as mesmas respostas do verdadeiro (servidor/nuvem/index.ts), sem contas nem assinaturas. */
struct Server {
    struct Version { std::string manifest; std::vector<std::string> pieces; uint64_t bytes = 0; int64_t made = 0; };
    struct Project { std::string card; std::vector<Version> all; int64_t deleted = 0; };
    std::mutex m;
    std::map<std::string, cloud::Bytes> store;
    std::map<std::string, Project> projects;
    uint64_t quota = 200000000;
    int puts = 0, calls = 0, spoil = 0;  // [spoil]: estraga um byte do que se pede
    std::atomic<bool> down{false}, off{false};
    static std::vector<std::string> names(const json::Value& v) { std::vector<std::string> o; for (size_t i = 0; i < v.size(); ++i) o.push_back(v.at(i).str()); return o; }
    uint64_t used() const { std::set<std::string> s; uint64_t n = 0; for (const auto& [id, p] : projects) for (const auto& h : p.all.back().pieces) if (s.insert(h).second) n += store.at(h).size(); return n; }
    cloud::Reply operator()(const cloud::Ask& a) {
        std::lock_guard<std::mutex> g(m);
        if (down) return {};
        const std::string box = "https://caixa/";
        if (a.url.compare(0, box.size(), box) == 0) {
            const std::string h = a.url.substr(box.size());
            if (a.method == "PUT") { ++puts; store[h] = *a.body; return {200, {}}; }
            cloud::Bytes b = store.at(h);
            if (spoil > 0) { --spoil; b[b.size() / 2] ^= 0x40; }
            return {200, b};
        }
        ++calls;
        if (off) return {503, {}};
        bool in = false;
        for (const auto& [k, v] : a.heads) in = in || (k == "Authorization" && v == "Bearer A");
        if (!in) return {401, {}};
        const std::string q(a.body->begin(), a.body->end());
        json::Value v;
        if (!json::parse(q.data(), q.size(), &v)) return {400, {}};
        const std::string what = v["do"].str(), id = v["project"].str();
        std::string o = "{\"ok\":true}";
        const auto get = [&](const std::string& h) { return "\"get\":\"" + box + h + "\",\"size\":" + std::to_string(store.at(h).size()); };
        if (what == "estado") {
            o = "{\"quota\":" + std::to_string(quota) + ",\"used\":" + std::to_string(used()) + ",\"projects\":[";
            bool first = true;
            for (const auto& [k, p] : projects) { o += std::string(first ? "" : ",") + "{\"id\":\"" + k + "\",\"card\":" + p.card + ",\"version\":" + std::to_string(p.all.size()) + ",\"bytes\":" + std::to_string(p.all.back().bytes) + ",\"manifest\":\"" + p.all.back().manifest + "\",\"changed\":" + std::to_string(p.all.back().made) + ",\"deleted\":" + (p.deleted ? std::to_string(p.deleted) : "null") + "}"; first = false; }
            o += "]}";
        } else if (what == "faltam" || what == "chegou") {
            o = "{\"have\":\"";
            for (const auto& h : names(v["pieces"])) o += store.count(h) ? '1' : '0';
            o += "\"}";
        } else if (what == "enviar") {
            uint64_t more = static_cast<uint64_t>(v["more"].index());
            for (size_t i = 0; i < v["sizes"].size(); ++i) more += static_cast<uint64_t>(v["sizes"].at(i).index());
            if (used() + more > quota) return {507, {}};
            o = "{\"pieces\":[";
            bool first = true;
            for (const auto& h : names(v["pieces"])) { o += std::string(first ? "" : ",") + (store.count(h) ? "{}" : "{\"put\":\"" + box + h + "\"}"); first = false; }
            o += "]}";
        } else if (what == "guardar") {
            const auto p = projects.find(id);
            if (v["base"].index() != (p == projects.end() ? 0 : static_cast<int64_t>(p->second.all.size()))) return {409, {}};
            Version n;
            n.manifest = v["manifest"].str(); n.pieces = names(v["pieces"]); n.pieces.push_back(n.manifest); n.made = gTime;
            for (const auto& h : n.pieces) { if (!store.count(h)) return {412, {}}; n.bytes += store[h].size(); }
            Project& w = projects[id];
            const size_t c = q.find(",\"card\":") + 8;
            w.card = q.substr(c, q.size() - 1 - c); w.deleted = 0; w.all.push_back(n);
            o = "{\"version\":" + std::to_string(w.all.size()) + ",\"used\":" + std::to_string(used()) + "}";
        } else if (what == "trazer") {
            const auto p = projects.find(id);
            if (p == projects.end()) return {404, {}};
            const size_t n = v["version"].index() > 0 ? static_cast<size_t>(v["version"].index()) : p->second.all.size();
            const std::string h = p->second.all.at(n - 1).manifest;
            o = "{\"version\":" + std::to_string(n) + ",\"hash\":\"" + h + "\"," + get(h) + "}";
        } else if (what == "pecas") {
            o = "{\"pieces\":[";
            bool first = true;
            for (const auto& h : names(v["pieces"])) { o += std::string(first ? "" : ",") + "{" + get(h) + "}"; first = false; }
            o += "]}";
        } else if (what == "versoes") {
            o = "{\"versions\":[";
            const Project& p = projects[id];
            for (size_t n = p.all.size(); n > 0; --n) o += std::string(n == p.all.size() ? "" : ",") + "{\"n\":" + std::to_string(n) + ",\"bytes\":" + std::to_string(p.all[n - 1].bytes) + ",\"made\":" + std::to_string(p.all[n - 1].made) + "}";
            o += "]}";
        } else if (what == "apagar") { if (static_cast<size_t>(v["base"].index()) != projects[id].all.size()) return {409, {}}; projects[id].deleted = gTime; }
        else if (what == "recuperar") projects[id].deleted = 0;
        else if (what == "esvaziar") { for (auto it = projects.begin(); it != projects.end();) it = it->second.deleted ? projects.erase(it) : std::next(it); }
        else return {400, {}};
        return {200, cloud::Bytes(o.begin(), o.end())};
    }
};
static Server cloudy;

static void scribble(app::Session& s, int n, uint32_t color) {
    s.tool = app::Tool::Pen; s.color = color; s.width = 5;
    for (int k = 0; k < n; ++k) {
        const float x = 300.f + static_cast<float>((t / 7) % 150);
        s.pointer(app::Down, 1, x, 220, .6f, t += 20);
        for (int i = 1; i < 12; ++i) s.pointer(app::Move, 1, x + 9.f * static_cast<float>(i), 220.f + 6.f * static_cast<float>(i * k % 13), .6f, t += 8);
        s.pointer(app::Up, 1, x + 110, 250, .6f, t += 8);
    }
}
static size_t strokes(const std::string& file) { pstore::Project p; size_t n = 0; if (!p.open(file)) return 0; for (const auto& d : p.doc.drawings) n += d.second.strokes.size(); return n; }

/** Um telemóvel com a app toda. */
struct Phone {
    app::Session S;
    std::unique_ptr<desk::Desk> D;
    std::string root;
    std::atomic<int> net{static_cast<int>(cloud::Net::Free)}, asked{0}, lasts{3600};  // [asked]: quantas vezes se falou com as contas; [lasts]: quanto dura a sessão
    std::atomic<bool> lost{false};
    explicit Phone(const std::string& name) : root(kBase + "/" + name) {
        ::mkdir(root.c_str(), 0700);
        S.setViewport(1640, 720);
        D = std::make_unique<desk::Desk>(root, S, U);
        pro::Account& k = D->account();
        k.device = cases::kPhone; k.key = cases::kTestKey; k.base = "https://contas.teste";
        k.send = [this](const std::string& url, const std::string*, const pro::Heads&) -> pro::Reply {
            ++asked;
            if (lost) return {};
            if (url.find("/auth/v1/token") != std::string::npos) return {200, "{\"access_token\":\"A\",\"refresh_token\":\"R\",\"expires_in\":" + std::to_string(lasts.load()) + ",\"user\":{\"id\":\"" + std::string(cases::kUser) + "\",\"email\":\"ana@exemplo.com\"}}", ""};
            return {url.find("/functions/v1/conta") != std::string::npos ? 200 : 404, "{\"pro\":false}", ""};
        };
        k.open(root + "/conta.txt");
        cloud::Ferry& f = D->ferry();
        f.patient = true;
        f.clock = [] { return gTime.load(); };
        f.trusted = [](const std::string& u) { return u.compare(0, 14, "https://caixa/") == 0; };
        f.wire([](const cloud::Ask& a) { return cloudy(a); }, [this] { return static_cast<cloud::Net>(net.load()); }, "https://servidor/nuvem");
        D->home().layout(1640, 720);
    }
    ~Phone() { D.reset(); }
    cloud::Ferry& f() { return D->ferry(); }
    home::Home& h() { return D->home(); }
    Pane& pane() { return h().options().cloud; }
    void tick() { t += 16; S.tick(t); if (S.isOpen()) U.tick(S, t); D->tick(t); }
    /** Deixa andar até estar tudo em dia. */
    bool calm(int most = 2000) {
        tick(); f().nudge();
        int still = 0;
        for (int i = 0; i < most; ++i) { tick(); still = f().calm() ? still + 1 : 0; if (still > 12) return true; ::usleep(4000); if (i % 4 == 3) ++gTime; }
        return false;
    }
    template <class F> bool until(const F& ok, int most = 1500) { for (int i = 0; i < most; ++i) { tick(); if (ok()) return true; ::usleep(4000); if (i % 4 == 3) ++gTime; } return false; }
    std::string make(const char* name, int n = 3) {
        const std::string id = D->shelf().reserve();
        app::Session s; s.setViewport(800, 400);
        CHECK(s.create(D->shelf().file(id), 640, 360, 12, shelf::Shelf::birth(id, name)));
        scribble(s, n, 0xFF202020u); CHECK(s.save()); s.close();
        return id;
    }
    void change(const std::string& id) { app::Session s; s.setViewport(800, 400); CHECK(s.open(D->shelf().file(id))); scribble(s, 1, 0xFFAA0000u); CHECK(s.save()); s.close(); f().hint(); }  // como ao sair de um projeto
    void press(const ui::Box& z) { CHECK(z.w > 0); const float x = z.x + z.w * 0.5f, y = z.y + z.h * 0.5f; h().touch(app::Down, 1, x, y, t += 200); tick(); h().touch(app::Up, 1, x, y, t += 30); tick(); }
    void part(settings::Part p) { press(h().options().boxOf(settings::Btn::Part, static_cast<int>(p))); }
    void look() { h().draw(std::vector<uint8_t>(1640u * 720 * 4).data(), 1640 * 4); }
    /** Entra na conta pelo painel da nuvem, como a pessoa. */
    void enter() {
        press(pane().boxOf(Pane::Key::Enter));
        CHECK(h().options().part() == settings::Part::Account);
        press(h().options().boxOf(settings::Btn::Mail));
        press(h().pro().boxOf(counter::Act::Email)); h().typing()->receive("ana@exemplo.com", 15, false); h().endTyping(); tick();
        press(h().pro().boxOf(counter::Act::Password)); h().typing()->receive("uma senha boa", 13, false); h().endTyping();
        CHECK(until([&] { return h().page() == home::Page::Settings; }));
        part(settings::Part::Cloud);
    }
    Mark mark(const std::string& id) { for (const auto& i : f().status().items) if (i.id == id) return i.mark; return Mark::None; }
    const cloud::Item item(const std::string& id) { for (const auto& i : f().status().items) if (i.id == id) return i; return {}; }
    bool has(const std::string& id) const { for (const auto& c : D->shelf().list()) if (c.id == id) return true; return false; }
};

/** O que se envia volta igual; o que vem estragado recusa-se, sem rebentar. */
static void pieces() {
    const std::string root = kBase + "/pedacos";
    for (const char* d : {"", "/p", "/quarto", "/pecas", "/volta", "/pastas"}) ::mkdir((root + d).c_str(), 0700);
    std::mt19937 R(5);
    cloud::Bytes film(9000000);
    for (auto& b : film) b = static_cast<uint8_t>(R());
    CHECK(cloud::detail::write(root + "/p/video-1.mp4", film.data(), film.size(), false));
    { app::Session s; s.setViewport(800, 400); CHECK(s.create(root + "/p/projeto.studio", 640, 360, 12, {{"name", "Um"}})); scribble(s, 30, 0xFF112233u); CHECK(s.save()); s.close(); safety::keeper().settle(root + "/p/projeto.studio"); }
    cloud::Pack p;
    CHECK(p.build(root + "/p", root + "/quarto", root + "/pastas"));
    for (const auto& q : p.all()) { cloud::Bytes b; CHECK(p.bytes(q.hash, &b) && b.size() == q.size && cloud::nameOf(b) == q.hash); cloud::detail::write(root + "/pecas/" + q.hash, b.data(), b.size(), false); }
    std::string err;
    CHECK(cloud::rebuild(p.manifest, root + "/pecas", root + "/volta", &err));
    cloud::Bytes again;
    CHECK(cloud::detail::read(root + "/volta/video-1.mp4", &again, 20000000) && again == film);
    CHECK(strokes(root + "/volta/projeto.studio") == 30);
    // um byte trocado num pedaço: não se aceita
    const std::string one = root + "/pecas/" + p.all()[1].hash;
    cloud::Bytes b;
    cloud::detail::read(one, &b, 5000000); b[b.size() / 3] ^= 1; cloud::detail::write(one, b.data(), b.size(), false);
    CHECK(!cloud::rebuild(p.manifest, root + "/pecas", root + "/volta", &err));
    // manifestos estragados ao acaso: ou se recusam ou dizem só ficheiros conhecidos
    const std::string good = p.manifest.text();
    cloud::Manifest m;
    CHECK(m.read(good) && m.text() == good);
    for (int k = 0; k < 4000; ++k) {
        std::string s = good;
        for (int n = 1 + static_cast<int>(R() % 4); n > 0; --n) { const size_t at = R() % s.size(); if (R() % 3 == 0) s.erase(at, 1 + R() % 9); else if (R() % 2) s[at] = static_cast<char>(R()); else s.insert(at, "../"); }
        cloud::Manifest x;
        if (x.read(s)) for (const auto& f : x.files) CHECK(cloud::known(f.name));
    }
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    ::mkdir(kBase.c_str(), 0700);
    lang::state().chosen = 0;
    U.density = 2.f;
    U.loadFont(argc > 1 ? argv[1] : "/system/fonts/Roboto-Regular.ttf");
    U.layout(1640, 720);
    pieces();

    Phone a("um");
    const std::string um = a.make("Um"), dois = a.make("Dois", 5);
    a.h().refresh(); a.tick();
    a.press(a.h().boxOf(home::Btn::Settings));
    a.part(settings::Part::Cloud);
    a.look();
    CHECK(cloudy.calls == 0);  // sem conta não se fala com ninguém
    a.enter();
    CHECK(a.calm() && cloudy.projects.size() == 2 && a.mark(um) == Mark::Kept && a.mark(dois) == Mark::Kept && a.f().pending() == 0);
    a.tick(); a.look();
    CHECK(a.pane().headline() == "Tudo guardado");

    {   // dados móveis: espera, até a pessoa tocar em Guardar agora (só dessa vez)
        a.net = static_cast<int>(cloud::Net::Metered);
        a.change(um);
        CHECK(a.until([&] { return a.pane().headline() == "À espera de Wi-Fi"; }) && a.f().pending() == 1);
        {   // sair com um projeto por guardar na nuvem: pergunta antes, e Cancelar fica dentro
            a.part(settings::Part::Account);
            a.press(a.h().options().boxOf(settings::Btn::SignOut));
            CHECK(a.D->account().signedIn() && a.h().options().boxOf(settings::Btn::Leave).w > 0 && a.h().options().boxOf(settings::Btn::Bring).w <= 0);
            if (const char* dir = std::getenv("ECRAS")) {  // a pergunta, para se ver
                std::vector<uint8_t> px(1640 * 720 * 4);
                a.h().draw(px.data(), 1640 * 4);
                if (FILE* f = std::fopen((std::string(dir) + "/sair-com-nuvem.ppm").c_str(), "wb")) { std::fprintf(f, "P6 1640 720 255\n"); for (size_t i = 0; i < px.size(); i += 4) std::fwrite(&px[i], 1, 3, f); std::fclose(f); }
            }
            a.press(a.h().options().boxOf(settings::Btn::Keep));
            CHECK(a.D->account().signedIn() && a.h().options().boxOf(settings::Btn::Leave).w <= 0);
            a.part(settings::Part::Cloud);
        }
        const int was = cloudy.puts;
        for (int i = 0; i < 100; ++i) { a.tick(); ::usleep(2000); ++gTime; }
        CHECK(cloudy.puts == was);
        a.look();
        a.press(a.pane().boxOf(Pane::Key::Send));
        CHECK(a.until([&] { return a.f().pending() == 0; }) && cloudy.puts > was && cloudy.projects[um].all.size() == 2);
        a.press(a.pane().boxOf(Pane::Key::Mobile));
        CHECK(a.f().status().mobile);
        a.press(a.pane().boxOf(Pane::Key::Mobile));
        CHECK(!a.f().status().mobile);
        a.net = static_cast<int>(cloud::Net::Free);
    }
    {   // sem internet, e o servidor desligado: diz-se, e continua sozinha
        cloudy.down = true; a.net = static_cast<int>(cloud::Net::None);
        a.change(dois);
        CHECK(a.until([&] { return a.pane().headline() == "Sem internet"; }));
        cloudy.down = false; cloudy.off = true; a.net = static_cast<int>(cloud::Net::Free);
        CHECK(a.until([&] { return a.pane().headline() == "Não se conseguiu guardar"; }, 6000));
        a.look();
        cloudy.off = false;
        CHECK(a.calm() && cloudy.projects[dois].all.size() == 2);
    }
    {   // desligada, não sai nada; ligada outra vez, vai
        a.press(a.pane().boxOf(Pane::Key::On));
        a.change(um);
        for (int i = 0; i < 60; ++i) { a.tick(); ::usleep(2000); ++gTime; }
        CHECK(a.pane().headline() == "Desligada" && cloudy.projects[um].all.size() == 2 && a.pane().boxOf(Pane::Key::Send).w == 0);
        a.look();
        a.press(a.pane().boxOf(Pane::Key::On));
        CHECK(a.calm() && cloudy.projects[um].all.size() == 3);
    }

    Phone b("outro");  // noutro sítio, com a mesma conta: aparecem lá
    b.press(b.h().boxOf(home::Btn::Settings));
    b.part(settings::Part::Cloud);
    cloudy.spoil = 2;  // dois pedaços chegam estragados pelo caminho: nota-se, e pedem-se outra vez
    b.enter();
    CHECK(b.calm(4000) && b.has(um) && b.has(dois));
    CHECK(strokes(b.D->shelf().file(um)) == strokes(a.D->shelf().file(um)) && strokes(b.D->shelf().file(dois)) == 6);
    { int64_t ta = 0, tb = 0; for (const auto& c : a.D->shelf().list()) if (c.id == um) ta = c.touched; for (const auto& c : b.D->shelf().list()) if (c.id == um) tb = c.touched; CHECK(ta == tb); }  // e com a hora em que foram mexidos

    {   // uma versão anterior volta como projeto novo, tocando no painel
        b.press(b.pane().boxOf(Pane::Key::Row, um));
        CHECK(b.until([&] { b.look(); return b.pane().boxOf(Pane::Key::Old).w > 0; }));
        b.press(b.pane().boxOf(Pane::Key::Old));
        CHECK(b.calm() && b.D->shelf().list().size() == 3 && b.has(um));
        CHECK(a.calm() && a.D->shelf().list().size() == 3);
    }
    {   // com um projeto apagado: fica nos apagados da nuvem, e volta de lá
        CHECK(a.D->shelf().discard(dois));
        a.h().refresh();
        CHECK(a.calm() && cloudy.projects[dois].deleted > 0 && a.f().onlyThere() == 0);
        CHECK(b.calm() && !b.has(dois));
        b.look();
        ui::Box r = b.pane().boxOf(Pane::Key::Revive, dois);
        if (r.w <= 0) {  // a lista não cabe toda: rola-se
            const ui::Box l = b.h().options().cloudBox();
            const float x = l.x + l.w * 0.7f;
            b.h().touch(app::Down, 1, x, 500, t += 50); for (int i = 1; i < 30; ++i) { b.h().touch(app::Move, 1, x, 500.f - 12.f * static_cast<float>(i), t += 16); b.tick(); } b.h().touch(app::Up, 1, x, 150, t += 200);
            for (int i = 0; i < 20; ++i) b.tick();
            r = b.pane().boxOf(Pane::Key::Revive, dois);
        }
        b.press(r);
        CHECK(b.calm() && cloudy.projects[dois].deleted == 0 && b.has(dois));
        CHECK(a.calm() && a.has(dois));
    }
    {   // mudou nos dois lados: ficam as duas, e diz-se
        a.change(dois); b.change(dois); b.change(dois);
        CHECK(a.calm() && b.calm() && a.calm());
        CHECK(a.D->shelf().list().size() == 4 && b.D->shelf().list().size() == 4);
        int other = 0;
        for (const auto& c : a.D->shelf().list()) other += c.name == "Dois (outra versão)";
        CHECK(other == 1);
    }
    {   // acaba-se o espaço: nada se perde nem se apaga, o botão passa a ser o do Pro, e com espaço continua
        cloudy.quota = cloudy.used() + 1000;
        const std::string grande = a.make("Grande", 400);
        CHECK(a.until([&] { return a.mark(grande) == Mark::Full; }, 4000) && a.has(grande));
        a.tick(); a.look();
        CHECK(a.pane().headline() == "Falta espaço" && cloudy.projects.size() == 4 && !cloudy.projects.count(grande));
        CHECK(a.pane().boxOf(Pane::Key::More).w > 0 && a.pane().boxOf(Pane::Key::Send).w == 0);
        cloudy.quota = 5000000000ull;
        CHECK(a.calm() && a.mark(grande) == Mark::Kept && cloudy.projects.count(grande));
        CHECK(b.calm() && b.has(grande));
    }
    {   // com um projeto aberto, o que chega para ele espera que se feche
        b.h().show();
        int at = -1;
        b.h().refresh();
        for (size_t i = 0; i < b.h().cards().size(); ++i) if (b.h().cards()[i].id == um) at = static_cast<int>(i);
        b.press(b.h().boxOf(home::Btn::Card, at));
        CHECK(b.until([&] { return !b.D->atHome(); }));
        const size_t had = strokes(a.D->shelf().file(um));
        a.change(um);
        CHECK(a.calm());
        b.f().nudge();
        for (int i = 0; i < 200; ++i) { b.tick(); ::usleep(2000); if (i % 4 == 0) ++gTime; }
        CHECK(b.S.isOpen() && strokes(b.D->shelf().file(um)) == had);
        CHECK(b.D->leave(t) && b.calm() && strokes(b.D->shelf().file(um)) == had + 1);
    }
    {   // esvaziar os apagados pergunta primeiro; e sair da conta pára tudo e não apaga nada
        const size_t n = a.D->shelf().list().size();
        CHECK(a.D->shelf().discard(dois) && a.calm());
        a.part(settings::Part::Cloud);
        const auto find = [&](Pane::Key k) { ui::Box r = a.pane().boxOf(k); for (int j = 0; j < 4 && r.w <= 0; ++j) { const ui::Box l = a.h().options().cloudBox(); const float x = l.x + l.w * 0.7f; a.h().touch(app::Down, 1, x, 560, t += 50); for (int i = 1; i < 20; ++i) { a.h().touch(app::Move, 1, x, 560.f - 9.f * static_cast<float>(i), t += 16); a.tick(); } a.h().touch(app::Up, 1, x, 380, t += 200); a.tick(); r = a.pane().boxOf(k); } return r; };
        a.press(find(Pane::Key::Empty)); a.look();
        a.press(a.pane().boxOf(Pane::Key::No));
        CHECK(a.calm() && cloudy.projects.count(dois));
        a.press(find(Pane::Key::Empty));
        a.press(a.pane().boxOf(Pane::Key::Yes));
        CHECK(a.calm() && !cloudy.projects.count(dois));
        a.D->account().signOut();
        CHECK(a.until([&] { return !a.D->account().signedIn(); }));
        const int was = cloudy.calls;
        a.change(um);
        for (int i = 0; i < 80; ++i) { a.tick(); ::usleep(2000); ++gTime; }
        a.look();
        CHECK(cloudy.calls == was);
        CHECK(a.D->shelf().list().size() == n - 1);
    }
    {   // a sessão acabou o prazo e não há rede: tenta-se de vez em quando, não sem parar
        Phone c("prazo");
        c.lasts = 1;
        c.press(c.h().boxOf(home::Btn::Settings));
        c.part(settings::Part::Cloud);
        c.enter();
        c.lost = true;
        ::sleep(2);
        const int was = c.asked;
        for (int i = 0; i < 700; ++i) { c.tick(); ::usleep(1000); }  // uns 11 segundos da app
        CHECK(c.asked - was <= 5);
        c.lost = false; c.lasts = 3600;
        CHECK(c.calm(4000) && c.has(um));
    }
    std::printf(fails ? "%d falhas\n" : "studio_cloud_test OK\n", fails);
    return fails ? 1 : 0;
}
