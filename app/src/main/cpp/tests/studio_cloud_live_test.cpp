// A nuvem de ponta a ponta: vários "aparelhos" (cada um com a sua estante e o seu Ferry) a falar com uma cópia verdadeira do servidor. Corre à mão, porque
// precisa dela: servidor/testes/montar.sh <postgres> 7100 <pasta nova>; depois este teste com http://127.0.0.1:7100. O que não precisa de servidor está em
// studio_cloud_test.cpp, na CI.
#include <signal.h>
#include <sys/wait.h>
#include <random>
#include "cloud_wire.hpp"
#include "studio_app.hpp"
using namespace studio;
using cloud::Ferry; using cloud::Mark; using cloud::Phase;
static int fails = 0;
static std::string S;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)
static std::atomic<int64_t> gTime{1800000000};
static std::atomic<int> gPlain{0};
struct User { std::string id, token; };
static std::string part(const std::string& j, const char* k) { json::Value v; json::parse(j.data(), j.size(), &v); return v[k].str(); }
static User person(const std::string& email, const std::string& id = {}) { const std::string r = wire::post(S, "/teste/pessoa", id.empty() ? "{\"email\":\"" + email + "\"}" : "{\"id\":\"" + id + "\"}"); return {part(r, "id"), part(r, "token")}; }
static void sql(const std::string& q) { wire::post(S, "/teste/sql", q); }
static void fault(const std::string& j) { wire::post(S, "/teste/avaria", j); }
static int64_t count(const char* k) { const std::string r = wire::post(S, "/teste/contas", ""); json::Value v; json::parse(r.data(), r.size(), &v); return v[k].index(); }
static const std::string kBase = "/tmp/studio_cloud_live_" + std::to_string(::getpid());

/** Um aparelho. */
struct Phone {
    std::string root, open;
    std::unique_ptr<shelf::Shelf> shelf;
    std::unique_ptr<Ferry> ferry;
    User who;
    std::atomic<int> net{static_cast<int>(cloud::Net::Free)};
    explicit Phone(const std::string& name) : root(kBase + "/" + name) { ::mkdir(kBase.c_str(), 0700); ::mkdir(root.c_str(), 0700); start(); }
    ~Phone() { ferry.reset(); }
    void start() {
        ferry.reset();
        shelf = std::make_unique<shelf::Shelf>(root);
        ferry = std::make_unique<Ferry>(root);
        ferry->patient = true;
        ferry->clock = [] { return gTime.load(); };
        ferry->trusted = [](const std::string& u) { return u.compare(0, S.size() + 1, S + "/") == 0; };
        ferry->wire([](const cloud::Ask& a) { ++gPlain; return wire::send(a); }, [this] { return static_cast<cloud::Net>(net.load()); }, S + "/functions/v1/nuvem");
    }
    void tick() { ferry->tick(*shelf, who.id, who.token, open); }
    std::string make(const std::string& name, int strokes = 3, uint32_t color = 0xFF202020u) {
        const std::string id = shelf->reserve();
        app::Session s;
        s.setViewport(800, 400);
        CHECK(s.create(shelf->file(id), 640, 360, 12, shelf::Shelf::birth(id, name)));
        ink(s, strokes, color);
        CHECK(s.save());
        s.close();
        return id;
    }
    static void ink(app::Session& s, int strokes, uint32_t color) {
        static int64_t t = 1000;
        s.tool = app::Tool::Pen; s.color = color; s.width = 5;
        for (int k = 0; k < strokes; ++k) {
            const float x = 300.f + static_cast<float>((t / 7) % 150);
            s.pointer(app::Down, 1, x, 120, .6f, t += 20);
            for (int i = 1; i < 12; ++i) s.pointer(app::Move, 1, x + 9.f * static_cast<float>(i), 120.f + 6.f * static_cast<float>(i * k % 13), .6f, t += 8);
            s.pointer(app::Up, 1, x + 110, 150, .6f, t += 8);
        }
    }
    void draw(const std::string& id, uint32_t color, int n = 1) { app::Session s; s.setViewport(800, 400); CHECK(s.open(shelf->file(id)) && !s.rescued().ok); ink(s, n, color); CHECK(s.save()); s.close(); safety::keeper().settle(shelf->file(id)); }
    std::set<uint32_t> colors(const std::string& id) const {
        pstore::Project p;
        std::set<uint32_t> out;
        if (!p.open(shelf->file(id))) return out;
        for (const auto& d : p.doc.drawings) for (const auto& s : d.second.strokes) out.insert(s.color);
        return out;
    }
    std::string named(const std::string& name) const { for (const auto& c : shelf->list()) if (c.name == name) return c.id; return {}; }
    void tell(const char* what) const {
        std::printf("  [%s] %s:", what, root.c_str() + kBase.size() + 1);
        for (const auto& c : shelf->list()) std::printf(" %s=%s", c.id.c_str(), c.name.c_str());
        for (const auto& i : ferry->status().items) std::printf(" | %s m%d v%d d%d", i.id.c_str(), static_cast<int>(i.mark), i.version, i.deleted > 0);
        std::printf(" fase %d\n", static_cast<int>(ferry->status().phase));
    }
    Mark mark(const std::string& id) const { for (const auto& i : ferry->status().items) if (i.id == id) return i.mark; return Mark::None; }
};
/** Deixa andar até todos estarem em dia (ou passar o tempo). O relógio anda mais depressa do que o verdadeiro. */
static bool run(std::vector<Phone*> all, int most = 1500) {
    for (Phone* p : all) { p->tick(); p->ferry->nudge(); }
    int still = 0;
    for (int i = 0; i < most; ++i) {
        bool calm = true;
        for (Phone* p : all) { p->tick(); calm = p->ferry->calm() && calm; }
        still = calm ? still + 1 : 0;
        if (still > 12) return true;
        ::usleep(10000);
        if (i % 4 == 3) ++gTime;
    }
    return false;
}
/** Como [run], mas voltando a perguntar: o que um envia, o outro só vê quando pergunta. */
static bool both(std::vector<Phone*> all) { bool ok = true; for (int i = 0; i < 3; ++i) { ok = run(all); if (std::getenv("VER")) for (Phone* p : all) p->tell(ok ? "ok" : "tempo"); } return ok; }
/** Até não faltar enviar nada, com avarias pelo meio. */
static bool sent(Phone& p, int most = 3000) { p.ferry->nudge(); for (int i = 0; i < most; ++i) { p.tick(); ::usleep(10000); ++gTime; if (i % 20 == 19 && p.ferry->pending() == 0 && p.ferry->calm()) return true; } return false; }
static cloud::Bytes distilled(const std::string& file) { const std::string to = kBase + "/x"; cloud::Bytes b; CHECK(cloud::distil(file, to)); cloud::detail::read(to, &b, 1u << 28); return b; }
static void file(const std::string& p, size_t n, uint32_t s) { cloud::Bytes v(n); for (uint8_t& b : v) { s = s * 1664525u + 1013904223u; b = static_cast<uint8_t>(s >> 24); } cloud::detail::write(p, v.data(), n); }

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    S = argv[1];
    const std::string only = argc > 2 ? argv[2] : "";
    const auto want = [&](const char* n) { if (!only.empty() && only != n) return false; std::printf("- %s\n", n); std::fflush(stdout); return true; };
    fault("{\"cut\":0,\"fail\":0,\"slow\":0,\"lose\":0,\"offline\":false}");

    if (want("outro aparelho")) {  // o que o dono pediu: terminar a sessão, entrar noutro sítio, e está lá tudo
        const User ana = person("ana@exemplo.com");
        Phone a("a1"), b("b1");
        const std::string one = a.make("Boneco a saltar", 6), two = a.make("Ação: \"ç\" & <b>", 2);
        file(a.shelf->folder(one) + "/video-77.mp4", 9500000, 5);  // maior do que dois pedaços
        file(a.shelf->reference(one), 30000, 6); file(a.shelf->cover(one), 5000, 8);
        const std::string folder = a.shelf->makeFolder("Curtas");
        a.shelf->put(one, folder);
        const std::string solid = a.shelf->reserve();
        { maker::Scene s; maker::Thing t; t.id = 1; t.mesh = std::make_shared<const solid::Mesh>(solid::torus(16, 8)); t.name = "Argola"; s.things.push_back(t); CHECK(maker::writeSafe(a.shelf->scene(solid), maker::encode(s, maker::Eye{}))); auto m = shelf::Shelf::birth(solid, "Cena 3D"); m["w"] = "1920"; m["h"] = "1080"; m["frames"] = "1"; CHECK(pstore::Project::saveInfo(a.shelf->file(solid), m)); }
        CHECK(a.ferry->status().phase == Phase::Out);
        a.who = ana;
        CHECK(run({&a}));
        CHECK(a.mark(one) == Mark::Kept && a.mark(two) == Mark::Kept && a.mark(solid) == Mark::Kept && a.ferry->pending() == 0);
        const cloud::Status st = a.ferry->status();
        CHECK(st.quota == 200000000 && st.used > 9000000 && st.used < 10500000);
        a.who = {};  // terminar a sessão
        a.tick();
        CHECK(a.shelf->list().size() == 3 && a.ferry->status().phase == Phase::Out);
        b.who = person("", ana.id);
        CHECK(run({&b}));
        const auto got = b.shelf->list();
        CHECK(got.size() == 3);
        CHECK(distilled(b.shelf->file(one)) == distilled(a.shelf->file(one)) && distilled(b.shelf->file(two)) == distilled(a.shelf->file(two)));
        CHECK(b.named("Ação: \"ç\" & <b>") == two && b.named("Boneco a saltar") == one && b.shelf->solid(solid));
        for (const char* n : {"/video-77.mp4", "/referencia.img", "/capa.img"}) { cloud::Bytes x, y; CHECK(cloud::detail::read(a.shelf->folder(one) + n, &x, 1u << 27) && cloud::detail::read(b.shelf->folder(one) + n, &y, 1u << 27) && x == y); }
        { maker::Scene s; maker::Eye e; CHECK(maker::load(b.shelf->scene(solid), &s, &e) && s.things.size() == 1 && s.things[0].mesh->faces.size() == 128); }
        CHECK(b.shelf->folders().size() == 1 && b.shelf->folders()[0].name == "Curtas");
        for (const auto& c : got) CHECK((c.id == one) == !c.folder.empty());
        CHECK(b.colors(one) == a.colors(one));
        // o segundo desenha, e o primeiro, ao voltar, recebe só o que mudou
        wire::post(S, "/teste/zero", "");
        b.draw(one, 0xFF0000AAu);
        CHECK(run({&b}));
        CHECK(count("putBytes") < 200000);
        a.who = person("", ana.id);
        CHECK(run({&a}));
        CHECK(a.colors(one).count(0xFF0000AAu) && a.shelf->list().size() == 3);
        CHECK(count("getBytes") < 200000);
        // mudar o nome e a pasta também vai
        b.shelf->rename(two, "Nome novo"); b.shelf->put(two, b.shelf->folders()[0].id);
        CHECK(both({&b, &a}));
        CHECK(a.named("Nome novo") == two);
        for (const auto& c : a.shelf->list()) if (c.id == two) CHECK(!c.folder.empty());
        // em dia, não se pede nada a não ser as novidades
        const int asked = gPlain;
        for (int i = 0; i < 60; ++i) { a.tick(); b.tick(); ::usleep(5000); ++gTime; }
        CHECK(gPlain == asked);
    }
    if (want("dois ao mesmo tempo")) {
        const User u = person("rui@exemplo.com");
        Phone a("a2"), b("b2");
        a.who = u; b.who = person("", u.id);
        const std::string id = a.make("Luta");
        CHECK(both({&a, &b}));
        CHECK(b.shelf->list().size() == 1);
        a.net = b.net = static_cast<int>(cloud::Net::None);
        a.draw(id, 0xFFAA0000u); b.draw(id, 0xFF00AA00u);
        for (int i = 0; i < 30; ++i) { a.tick(); b.tick(); ::usleep(3000); ++gTime; }
        CHECK(a.ferry->pending() == 1 && a.mark(id) == Mark::Waiting);
        a.net = b.net = static_cast<int>(cloud::Net::Free);
        CHECK(both({&a, &b}));
        for (Phone* p : {&a, &b}) {
            CHECK(p->shelf->list().size() == 2);
            const std::string x = p->named("Luta"), y = p->named("Luta (outra versão)");
            CHECK(!x.empty() && !y.empty());
            std::set<uint32_t> all = p->colors(x);
            CHECK(all.count(0xFFAA0000u) + all.count(0xFF00AA00u) == 1);
            for (const uint32_t c : p->colors(y)) all.insert(c);
            CHECK(all.count(0xFFAA0000u) && all.count(0xFF00AA00u));
        }
        Ferry::News n; bool told = false;
        for (Phone* p : {&a, &b}) while (p->ferry->take(&n)) told = told || n.kind == Ferry::News::Forked;
        CHECK(told);
        // o mesmo dos dois lados, sem diferença nenhuma, não faz cópias
        Phone c("c2");
        c.who = person("", u.id);
        CHECK(run({&c}));
        std::remove((c.root + "/nuvem/lista.txt").c_str());
        c.start();
        CHECK(run({&c}));
        CHECK(c.shelf->list().size() == 2);
        // aberto num sítio e mudado no outro: não se troca debaixo da mão
        const std::string l = a.named("Luta");
        b.open = l;
        a.draw(l, 0xFF777777u);
        CHECK(run({&a}));
        for (int i = 0; i < 60; ++i) { b.tick(); ::usleep(5000); if (i % 9 == 0) { ++gTime; b.ferry->nudge(); } }
        CHECK(!b.colors(l).count(0xFF777777u));
        b.open.clear();
        CHECK(run({&b}));
        CHECK(b.colors(l).count(0xFF777777u) && b.shelf->list().size() == 2);
    }
    if (want("dados móveis")) {
        Phone a("a3");
        a.who = person("m@exemplo.com");
        a.net = static_cast<int>(cloud::Net::Metered);
        a.make("Um");
        const int before = gPlain;
        for (int i = 0; i < 80; ++i) { a.tick(); ::usleep(4000); ++gTime; }
        CHECK(gPlain == before && a.ferry->status().phase == Phase::Wifi && a.ferry->pending() == 1);  // nem um byte
        a.ferry->now();
        for (int i = 0; i < 400 && a.ferry->pending(); ++i) { a.tick(); ::usleep(4000); if (i % 4 == 0) ++gTime; }
        CHECK(a.ferry->pending() == 0);
        a.make("Dois");
        const int then = gPlain;
        for (int i = 0; i < 80; ++i) { a.tick(); ::usleep(4000); ++gTime; }
        CHECK(gPlain == then && a.ferry->pending() == 1);  // só valeu daquela vez
        a.ferry->setMobile(true);
        CHECK(run({&a}));
        CHECK(a.ferry->pending() == 0);
        a.start();
        CHECK(a.ferry->status().mobile);
        a.ferry->setOn(false);
        a.make("Três");
        const int off = gPlain;
        for (int i = 0; i < 50; ++i) { a.tick(); ::usleep(4000); ++gTime; }
        CHECK(gPlain == off && a.ferry->status().phase == Phase::Off);
    }
    if (want("avarias")) {  // cortes, recusas e respostas perdidas: acaba por chegar, e sem repetir o que já foi
        const User u = person("av@exemplo.com");
        Phone a("a4"), b("b4");
        a.who = u; b.who = person("", u.id);
        const std::string id = a.make("Filme", 4);
        file(a.shelf->folder(id) + "/video-5.mp4", 60u << 20, 9);
        wire::post(S, "/teste/zero", "");
        fault("{\"cut\":4,\"fail\":4,\"lose\":4}");
        CHECK(sent(a));
        CHECK(count("putBytes") < (60 << 20) + 12 * 4300000);
        // a app morre a meio de um envio: continua de onde ia
        const std::string big = a.make("Outro", 4);
        file(a.shelf->folder(big) + "/video-6.mp4", 80u << 20, 10);
        fault("{\"slow\":60}");
        wire::post(S, "/teste/zero", "");
        a.ferry->nudge();
        for (int i = 0; i < 2000 && count("put") < 9; ++i) { a.tick(); ::usleep(4000); if (i % 2 == 0) ++gTime; }
        a.start();
        const int64_t had = count("putBytes");
        CHECK(had > 0 && had < (80 << 20));
        fault("{\"slow\":0}");
        CHECK(sent(a));
        CHECK(count("putBytes") < (80 << 20) + 6 * 4300000);
        // e a trazer
        fault("{\"cut\":5,\"fail\":5}");
        for (int i = 0; i < 3000 && b.shelf->list().size() < 2; ++i) { if (std::getenv("VER") && i % 200 == 0) { b.tell("b"); for (const auto& x : b.ferry->status().items) std::printf("   %.2f\n", static_cast<double>(x.part)); } b.tick(); ::usleep(10000); ++gTime; }
        if (std::getenv("VER")) { a.tell("a"); b.tell("b"); }
        cloud::Bytes x, y;
        CHECK(b.shelf->list().size() == 2 && cloud::detail::read(a.shelf->folder(big) + "/video-6.mp4", &x, 1u << 27) && cloud::detail::read(b.shelf->folder(big) + "/video-6.mp4", &y, 1u << 27) && x == y);
        // sem internet nenhuma: diz-se, e depois segue
        fault("{\"cut\":0,\"fail\":0,\"lose\":0,\"offline\":true}");
        a.draw(id, 0xFF123456u);
        a.ferry->nudge();
        for (int i = 0; i < 150; ++i) { a.tick(); ::usleep(4000); if (i % 3 == 0) ++gTime; }
        CHECK(a.ferry->pending() == 1 && (a.ferry->status().phase == Phase::NoNet || a.ferry->status().phase == Phase::Failed));
        fault("{\"offline\":false}");
        CHECK(both({&a, &b}));
        CHECK(b.colors(id).count(0xFF123456u));
    }
    if (want("apagar")) {
        const User u = person("ap@exemplo.com");
        Phone a("a5"), b("b5");
        a.who = u; b.who = person("", u.id);
        const std::string id = a.make("Velho"), keep = a.make("Fica"), fight = a.make("Discutido");
        CHECK(both({&a, &b}));
        CHECK(b.shelf->list().size() == 3);
        CHECK(a.shelf->discard(id));
        CHECK(both({&a, &b}));
        CHECK(b.shelf->list().size() == 2 && b.shelf->trash().size() == 1 && b.shelf->trash()[0].id == id);
        CHECK(b.shelf->restore(id));  // e recuperar num recupera nos dois
        CHECK(both({&b, &a}));
        CHECK(a.shelf->list().size() == 3 && a.shelf->trash().empty() && b.shelf->list().size() == 3);
        // um apaga, o outro tinha desenhado: fica o desenho
        b.net = static_cast<int>(cloud::Net::None);
        b.draw(fight, 0xFF909090u);
        CHECK(a.shelf->discard(fight));
        CHECK(run({&a}));
        b.net = static_cast<int>(cloud::Net::Free);
        CHECK(both({&b, &a}));
        CHECK(b.colors(fight).count(0xFF909090u) && !a.named("Discutido").empty());
        // apagar de vez aqui põe nos apagados lá, e dá para trazer de volta
        CHECK(a.shelf->discard(keep) && a.shelf->destroy(keep));
        CHECK(both({&a, &b}));
        CHECK(b.named("Fica").empty());
        bool seen = false;
        for (const auto& i : a.ferry->status().items) seen = seen || (i.id == keep && i.deleted > 0);
        CHECK(seen);
        a.ferry->revive(keep);
        CHECK(both({&a, &b}));
        CHECK(!a.named("Fica").empty() && !b.named("Fica").empty());
        // os projetos desapareceram todos do telemóvel (limparam-se os dados, um disco estragado): não é apagar, e voltam
        for (const auto& c : a.shelf->list()) safety::clear(a.shelf->folder(c.id));
        CHECK(a.shelf->list().empty());
        CHECK(both({&a, &b}));
        CHECK(a.shelf->list().size() == 3 && b.shelf->list().size() == 3);
    }
    if (want("espaço")) {
        sql("create or replace function public.cloud_quota(who uuid) returns bigint language sql stable set search_path='' as $$ select case when exists (select 1 from public.plans where user_id = who and pro) then 90000000::bigint else 6000000::bigint end $$");
        const User u = person("es@exemplo.com");
        Phone a("a6"), b("b6");
        a.who = u;
        const std::string small = a.make("Pequeno"), big = a.make("Grande"), other = a.make("Outro");
        file(a.shelf->folder(big) + "/video-1.mp4", 20000000, 3);
        CHECK(run({&a}));
        CHECK(a.mark(big) == Mark::Full && a.mark(small) == Mark::Kept && a.mark(other) == Mark::Kept && a.ferry->status().full);
        CHECK(a.shelf->list().size() == 3);
        const int quiet = gPlain;
        for (int i = 0; i < 60; ++i) { a.tick(); ::usleep(4000); ++gTime; }
        CHECK(gPlain - quiet < 4);  // não se põe a tentar sem parar
        sql("insert into public.plans (user_id, pro, kind) values ('" + u.id + "', true, 'mensal')");  // passou ao Pro
        CHECK(both({&a}));
        CHECK(a.mark(big) == Mark::Kept && !a.ferry->status().full);
        sql("update public.plans set pro = false where user_id = '" + u.id + "'");  // deixou o Pro
        a.draw(small, 0xFF313131u, 2);
        CHECK(both({&a}));
        CHECK(a.ferry->status().used > a.ferry->status().quota && a.mark(big) == Mark::Kept);
        b.who = person("", u.id);
        CHECK(run({&b}));
        CHECK(b.shelf->list().size() == 3);  // continua a poder trazer tudo
        CHECK(a.shelf->discard(big));
        CHECK(run({&a}));
        a.ferry->emptyTrash();
        CHECK(both({&a}));
        CHECK(a.ferry->status().used < 6000000 && a.mark(small) == Mark::Kept);
        sql("create or replace function public.cloud_quota(who uuid) returns bigint language sql stable set search_path='' as $$ select case when exists (select 1 from public.plans where user_id = who and pro) then 5000000000 else 200000000 end $$");
    }
    if (want("contas")) {  // dois irmãos no mesmo telemóvel
        const User x = person("x@exemplo.com"), y = person("y@exemplo.com");
        Phone a("a7"), b("b7"), c("c7");
        a.who = x;
        const std::string mine = a.make("Do X");
        CHECK(run({&a}));
        a.who = y;
        const std::string his = a.make("Do Y");
        CHECK(run({&a}));
        CHECK(a.mark(mine) == Mark::Other && a.mark(his) == Mark::Kept && a.shelf->list().size() == 2);
        b.who = person("", y.id); c.who = person("", x.id);
        CHECK(run({&b, &c}));
        CHECK(b.shelf->list().size() == 1 && b.named("Do X").empty() && !b.named("Do Y").empty());
        CHECK(c.shelf->list().size() == 1 && !c.named("Do X").empty());
        // a conta apaga-se: os projetos do telemóvel ficam
        sql("delete from auth.users where id = '" + y.id + "'");
        for (int i = 0; i < 100; ++i) { a.tick(); ::usleep(4000); if (i % 5 == 0) { ++gTime; a.ferry->nudge(); } }
        CHECK(a.shelf->list().size() == 2);
    }
    if (want("estragados")) {
        const User u = person("e@exemplo.com");
        Phone a("a8"), b("b8");
        a.who = u;
        const std::string id = a.make("Inteiro", 20);
        CHECK(run({&a}));
        CHECK(a.mark(id) == Mark::Kept);
        cloud::Bytes good;
        cloud::detail::read(a.shelf->file(id), &good, 1u << 27);
        { cloud::Bytes bad = good; bad[300] ^= 0x55; cloud::detail::write(a.shelf->file(id), bad.data(), bad.size()); }
        CHECK(run({&a}));
        CHECK(a.mark(id) == Mark::Broken);
        // o que está guardado continua bom
        b.who = person("", u.id);
        CHECK(run({&b}));
        CHECK(b.shelf->list().size() == 1 && b.colors(id).size() >= 1);
        // versões anteriores: uma volta como projeto novo, e o de agora fica
        cloud::detail::write(a.shelf->file(id), good.data(), good.size());
        a.draw(id, 0xFF555555u);
        CHECK(run({&a}));
        a.ferry->versions(id);
        CHECK(run({&a}));
        const auto v = a.ferry->versions(id);
        CHECK(v.size() == 2 && v[0].n == 2);
        a.ferry->bringVersion(id, 1);
        CHECK(both({&a}));
        CHECK(a.shelf->list().size() == 2);
        for (const auto& c : a.shelf->list()) CHECK((c.id == id) == (a.colors(c.id).count(0xFF555555u) == 1));
    }
    if (want("mata")) {  // a app é morta à força, a qualquer altura, dezenas de vezes: nunca falta nada
        const User u = person("k@exemplo.com");
        const std::string root = kBase + "/a9";
        std::set<std::string> names;
        std::vector<std::string> ids;
        { Phone a("a9"); for (int i = 0; i < 5; ++i) { const std::string n = "P" + std::to_string(i); names.insert(n); ids.push_back(a.make(n, 8)); file(a.shelf->folder(ids.back()) + "/video-3.mp4", 5u << 20, 40 + static_cast<uint32_t>(i)); } }
        Phone b("b9");
        b.who = person("", u.id);
        std::mt19937 r(5);
        std::vector<uint32_t> made;
        for (int k = 0; k < 30; ++k) {
            const pid_t p = ::fork();
            if (p == 0) { Phone a("a9"); a.who = u; for (int i = 0;; ++i) { a.tick(); ::usleep(2000); if (i % 2 == 0) ++gTime; if (i % 50 == 0) a.ferry->nudge(); } }
            ::usleep(20000 + r() % 400000);
            ::kill(p, SIGKILL);
            ::waitpid(p, nullptr, 0);
            if (k % 5 == 4) {  // entretanto o outro desenha
                for (int i = 0; i < 300 && !b.ferry->calm(); ++i) { b.tick(); ::usleep(4000); if (i % 4 == 0) ++gTime; }
                const auto l = b.shelf->list();
                if (!l.empty()) { made.push_back(0xFF000000u | (r() & 0xFFFFFF)); b.draw(l[r() % l.size()].id, made.back()); }
            }
        }
        sql("delete from public.hits");  // trinta arranques seguidos passam do limite de pedidos por hora: aqui o que se mede é se falta alguma coisa
        Phone a("a9");
        a.who = u;
        CHECK(both({&b, &a}));
        for (Phone* p : {&a, &b}) {
            std::set<std::string> got;
            std::set<uint32_t> c;
            for (const auto& x : p->shelf->list()) { got.insert(x.name); for (const uint32_t k : p->colors(x.id)) c.insert(k); CHECK(cloud::detail::there(p->shelf->folder(x.id) + "/video-3.mp4")); }
            for (const auto& n : names) CHECK(got.count(n));
            for (const uint32_t k : made) CHECK(c.count(k));
        }
        CHECK(cloud::detail::names(root + "/nuvem/antes").empty());
    }
    if (want("acaso")) {  // três aparelhos, avarias, sem rede, mudanças ao acaso: cada traço feito tem de estar em todos no fim
        const int turns = std::getenv("TUDO") ? 400 : 60;
        for (uint32_t seed = 1; seed <= 3; ++seed) {
            const User u = person("z" + std::to_string(seed) + "@exemplo.com");
            std::vector<std::unique_ptr<Phone>> p;
            for (int i = 0; i < 3; ++i) { p.push_back(std::make_unique<Phone>("z" + std::to_string(seed) + "-" + std::to_string(i))); p.back()->who = person("", u.id); }
            std::mt19937 r(seed);
            std::set<uint32_t> made;
            uint32_t ink = 0xFF100000u;
            for (int k = 0; k < turns; ++k) {
                Phone& a = *p[r() % 3];
                const auto l = a.shelf->list();
                switch (r() % 9) {
                    case 0: if (l.size() < 8) { made.insert(++ink); a.make("N" + std::to_string(ink & 0xFFFF), 2, ink); } break;
                    case 1: case 2: case 3: if (!l.empty()) { made.insert(++ink); a.draw(l[r() % l.size()].id, ink); } break;
                    case 4: a.net = static_cast<int>(r() % 3 ? cloud::Net::Free : cloud::Net::None); break;
                    case 5: fault("{\"cut\":" + std::to_string(r() % 3) + ",\"fail\":" + std::to_string(r() % 3) + ",\"lose\":" + std::to_string(r() % 2) + "}"); break;
                    case 6: a.start(); break;
                    case 7: if (!l.empty()) a.shelf->rename(l[r() % l.size()].id, "R" + std::to_string(r() % 1000)); break;
                    default: a.ferry->nudge();
                }
                for (unsigned i = 0, n = r() % 60; i < n; ++i) { for (auto& x : p) x->tick(); ::usleep(2000); if (i % 3 == 0) ++gTime; }
            }
            fault("{\"cut\":0,\"fail\":0,\"lose\":0}");
            for (auto& x : p) x->net = static_cast<int>(cloud::Net::Free);
            for (int i = 0; i < 4; ++i) CHECK(both({p[0].get(), p[1].get(), p[2].get()}));
            std::set<std::string> first;
            for (size_t i = 0; i < 3; ++i) {
                std::set<uint32_t> c;
                std::set<std::string> what;
                for (const auto& x : p[i]->shelf->list()) { for (const uint32_t k : p[i]->colors(x.id)) c.insert(k); const cloud::Bytes d = distilled(p[i]->shelf->file(x.id)); what.insert(x.id + cloud::nameOf(d)); }
                size_t lost = 0;
                for (const uint32_t k : made) lost += !c.count(k);
                if (lost) std::printf("  semente %u, aparelho %zu: faltam %zu de %zu\n", seed, i, lost, made.size());
                CHECK(lost == 0);
                if (i == 0) first = what; else CHECK(what == first);
            }
        }
    }
    safety::clear(kBase);
    std::printf(fails ? "%d falhas\n" : "studio_cloud_live_test OK\n", fails);
    return fails ? 1 : 0;
}
