// A nuvem: leva os projetos para a conta da pessoa e traz os que ela tem noutro sítio. Trabalha noutro fio; quem desenha nunca espera por ele.
// Regras, por esta ordem:
//  1. Nunca se perde trabalho. Quando o mesmo projeto mudou em dois sítios ficam as duas versões, e diz-se. Nunca se troca um projeto do telemóvel que tenha
//     alguma coisa por enviar. Apagar aqui põe de lado na nuvem durante 30 dias; só se apaga aqui (para os apagados) o que outro aparelho apagou e aqui
//     não mudou. Um projeto estragado nunca passa por cima do que está na nuvem.
//  2. Não gasta dados móveis sem a pessoa deixar.
//  3. Envia só os pedaços que mudaram (studio_cloudpack.hpp), e um envio cortado continua de onde ia.
//  4. Diz sempre como está cada projeto: guardado, a enviar, por enviar, falhou (Mark).
// Quem mexe na estante é sempre o fio do ecrã: o outro prepara tudo à parte e deixa em "chegadas"; tick() faz a troca, que são duas mudanças de nome.
// A lista do que já está na nuvem (<raiz>/nuvem/lista.txt) diz, por conta, que versão cada projeto tinha e como estava a pasta dele nessa altura.
#pragma once
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <fcntl.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#include "studio_cloudpack.hpp"
#include "studio_json.hpp"
#include "studio_lang.hpp"
#include "studio_pro.hpp"
#include "studio_shelf.hpp"

namespace studio::cloud {

// ---------- a internet ----------
struct Ask { std::string method = "GET", url; pro::Heads heads; const Bytes* body = nullptr; };
struct Reply { int code = 0; Bytes body; };  // code 0 = não se chegou lá
/** Faz um pedido e espera por ele. Chama-se de vários fios. Nunca segue para outra página. */
using Carry = std::function<Reply(const Ask&)>;
enum class Net : int { None, Metered, Free };

/** O armazém: só se envia e só se traz de endereços destes, venha o que vier do servidor. */
inline bool storeUrl(const std::string& url) {
    const size_t a = 8, b = url.find_first_of("/?#", a);
    static const std::string end = ".r2.cloudflarestorage.com";
    if (url.compare(0, a, "https://") != 0 || b == std::string::npos || url.size() > 2000) return false;
    const std::string h = url.substr(a, b - a);
    return h.size() > end.size() && h.compare(h.size() - end.size(), end.size(), end) == 0 && h.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789.-") == std::string::npos;
}

// ---------- o que se mostra ----------
enum class Mark : int { None, Kept, Waiting, Sending, Coming, Failed, Full, Away, Other, Broken };
//                       -   guardado por enviar a enviar a trazer falhou sem espaço só na nuvem de outra conta ilegível
enum class Phase : int { Off, Out, Idle, Working, NoNet, Wifi, Failed };  // desligada, sem conta, em dia, a trabalhar, sem internet, à espera de Wi-Fi, falhou
struct Item {
    std::string id, name, folder, kind, cover;  // [cover]: o pedaço da capa, se só está na nuvem
    Mark mark = Mark::None;
    float part = 0;            // quanto já foi ou veio, de 0 a 1
    uint64_t bytes = 0;        // na nuvem
    int64_t changed = 0, deleted = 0;
    int version = 0;           // na nuvem; 0 = não está lá
    bool here = false;
};
struct Version { int n = 0; uint64_t bytes = 0; int64_t made = 0; };
struct Status {
    Phase phase = Phase::Out;
    uint64_t quota = 0, used = 0;
    int64_t last = 0;          // a última vez que ficou tudo em dia
    bool full = false;         // há projetos que não cabem
    bool on = true, mobile = false;
    std::vector<Item> items;   // os daqui e os que só lá estão, do que se mexeu há menos tempo para o mais antigo; os apagados no fim
    int count(Mark m) const { int n = 0; for (const Item& i : items) n += i.mark == m; return n; }
};

class Ferry {
public:
    /** O que se passou e merece uma frase no ecrã. */
    struct News { enum Kind : int { Arrived, Forked, Removed } kind; std::string name; };

    static constexpr int64_t kQuiet = 3, kOpenQuiet = 20, kOpenMost = 300;  // segundos parado antes de enviar: fechado; aberto; e no máximo com ele aberto
    static constexpr int64_t kLook = 600;                                  // de quanto em quanto se pergunta se há novidades
    static constexpr uint64_t kSpare = 300000000;                          // o que fica sempre livre no telemóvel

    explicit Ferry(std::string root) : c_(std::make_shared<Core>()) {
        c_->root = std::move(root);
        c_->home = c_->root + "/nuvem";
        for (const char* d : {"", "/partir", "/chegar", "/antes", "/base"}) ::mkdir((c_->home + d).c_str(), 0700);
        c_->mend();
        c_->load();
    }
    ~Ferry() {
        {
            std::lock_guard<std::mutex> g(c_->m);
            c_->quit = true;
        }
        c_->wake.notify_all();
        if (worker_.joinable()) { if (patient) worker_.join(); else worker_.detach(); }
    }
    Ferry(const Ferry&) = delete;
    Ferry& operator=(const Ferry&) = delete;

    /** A ligar antes de tudo: quem faz os pedidos, que rede há, e onde está a função do servidor. */
    void wire(Carry carry, std::function<Net()> net, std::string door = std::string(STUDIO_ACCOUNTS) + "/functions/v1/nuvem") {
        std::lock_guard<std::mutex> g(c_->m);
        c_->carry = std::move(carry); c_->net = std::move(net); c_->door = std::move(door);
    }
    bool wired() const { std::lock_guard<std::mutex> g(c_->m); return static_cast<bool>(c_->carry) && c_->on; }
    std::function<bool(const std::string&)> trusted = storeUrl;  // os testes põem o deles
    std::function<int64_t()> clock = [] { return static_cast<int64_t>(std::time(nullptr)); };
    bool patient = false;  // ao fechar espera pelo fio (os testes)

    /**
     * Uma vez por volta, no fio do ecrã. [user] e [token]: a conta (vazios = sem sessão; só [token] vazio = está a renovar-se). [open]: o projeto
     * aberto. true = a estante mudou, e a lista tem de se ler outra vez.
     */
    bool tick(const shelf::Shelf& shelf, const std::string& user, const std::string& token, const std::string& open) {
        std::vector<Landing> land;
        {
            std::lock_guard<std::mutex> g(c_->m);
            if (!c_->trusted) { c_->trusted = trusted; c_->clock = clock; }
            if (c_->user != user) { c_->user = user; c_->cloud.clear(); c_->seen = false; c_->soon = true; c_->status.items.clear(); c_->status.quota = c_->status.used = 0; c_->status.last = 0; c_->trouble.clear(); c_->landings.clear(); c_->history.clear(); c_->now.clear(); ++c_->turn; c_->show(); c_->wake.notify_all(); }
            if (c_->token != token) { c_->token = token; c_->wake.notify_all(); }
            if (c_->open != open) { c_->open = open; c_->held.clear(); c_->soon = true; c_->wake.notify_all(); }
            land = std::exchange(c_->landings, {});
            c_->settling = !land.empty();
            if (!worker_.joinable() && c_->carry && !user.empty()) worker_ = std::thread([c = c_] { c->loop(); });
        }
        bool moved = false;
        for (const Landing& l : land) if (l.id != open) moved = c_->settle(shelf, l) || moved;  // o que está aberto fica para quando se fechar
        if (!land.empty()) { { std::lock_guard<std::mutex> g(c_->m); c_->settling = false; c_->soon = true; } c_->wake.notify_all(); }
        return moved;
    }
    /** O que se vê mudou desde [since]? */
    uint64_t look() const { std::lock_guard<std::mutex> g(c_->m); return c_->look; }
    Status status() const { std::lock_guard<std::mutex> g(c_->m); return c_->status; }
    bool take(News* out) { std::lock_guard<std::mutex> g(c_->m); if (c_->news.empty()) return false; *out = c_->news.front(); c_->news.erase(c_->news.begin()); return true; }

    /** Está a enviar ou a trazer? */
    bool working() const { std::lock_guard<std::mutex> g(c_->m); return c_->status.phase == Phase::Working || !c_->landings.empty(); }
    /** Guardou-se um projeto: que vá ver já, em vez de esperar pela volta seguinte. */
    void hint() { c_->wake.notify_all(); }
    /** A app voltou à frente, acabou-se de entrar na conta, ou a pessoa puxou para atualizar. */
    void nudge() { poke([&] { c_->soon = true; c_->trouble.clear(); c_->wait = 0; }); }
    /** Enviar já, mesmo com dados móveis, desta vez. */
    void now() { poke([&] { c_->soon = true; c_->trouble.clear(); c_->wait = 0; c_->allowed = true; }); }
    void setOn(bool v) { poke([&] { c_->on = v; c_->soon = true; c_->keepChoices(); }); }
    void setMobile(bool v) { poke([&] { c_->mobile = v; c_->soon = true; c_->keepChoices(); }); }
    /** Traz este projeto (só na nuvem), sem esperar pela vez dele. */
    void bring(const std::string& id) { poke([&] { c_->wanted.insert(id); c_->trouble.erase(id); c_->soon = true; }); }
    /** Traz uma versão anterior, como um projeto novo: o que está não se perde. */
    void bringVersion(const std::string& id, int n) { poke([&] { c_->olds.emplace_back(id, n); c_->soon = true; }); }
    /** Traz tudo o que só está na nuvem, mesmo o que é grande (antes de apagar a conta). */
    void bringAll() { poke([&] { c_->everything = true; c_->soon = true; c_->trouble.clear(); }); }
    /** Apaga da nuvem um projeto que só lá está (30 dias nos apagados); recupera-o; e deita fora os apagados para libertar espaço. */
    void removeFar(const std::string& id) { poke([&] { c_->errands.push_back({Errand::Remove, id}); c_->soon = true; }); }
    void revive(const std::string& id) { poke([&] { c_->errands.push_back({Errand::Revive, id}); c_->soon = true; }); }
    void emptyTrash() { poke([&] { c_->errands.push_back({Errand::Empty, {}}); c_->soon = true; }); }
    /** As versões de um projeto; vazio até chegarem. Pede-as da primeira vez. */
    std::vector<Version> versions(const std::string& id) {
        std::lock_guard<std::mutex> g(c_->m);
        if (const auto it = c_->history.find(id); it != c_->history.end()) return it->second;
        c_->errands.push_back({Errand::History, id});
        c_->history[id] = {};
        c_->soon = true;
        c_->wake.notify_all();
        return {};
    }
    /** Quantos projetos daqui têm alguma coisa que a nuvem ainda não tem; e quantos só lá estão. Para avisar antes de sair ou de apagar a conta. */
    int pending() const { const Status s = fresh(); return s.count(Mark::Waiting) + s.count(Mark::Sending) + s.count(Mark::Failed) + s.count(Mark::Full) + s.count(Mark::Broken); }
    int onlyThere() const { const Status s = fresh(); int n = 0; for (const Item& i : s.items) n += !i.here && !i.deleted && i.version > 0; return n; }
    /** Está tudo igual dos dois lados? (os testes esperam por isto) */
    bool calm() const { std::lock_guard<std::mutex> g(c_->m); return !c_->busy && !c_->soon && (!c_->retry || c_->wait > 0) && c_->seen && !c_->settling && c_->landings.empty() && c_->errands.empty() && c_->olds.empty() && (c_->settled || c_->wait > 0); }

private:
    struct Entry { int version = 0; std::string stamp, hash, core; bool trashed = false; };  // o que se sabe de um projeto já enviado: a versão, como estava a pasta, o manifesto, e ele sem a capa
    struct Far { std::string name, folder, kind, cover, hash; int version = 0; uint64_t bytes = 0; int64_t changed = 0, deleted = 0; };  // [changed]: quando a pessoa o mexeu pela última vez
    struct Landing { enum Kind : int { Place, Replace, Fork, Trash, Back } kind; std::string id, user, hash, stamp; int version = 0; std::string name; int64_t edited = 0; std::string core{}; };
    struct Errand { enum Kind : int { Remove, Revive, Empty, History } kind; std::string id; };
    using Key = std::pair<std::string, std::string>;  // (conta, projeto)
    enum class Went : int { Ok, Again, NoNet, Out, Slow, Changed, Full, Bad, Halt };

    /** O estado de agora mesmo, e não o da última vez que o outro fio olhou. */
    Status fresh() const { std::lock_guard<std::mutex> g(c_->m); c_->show(); return c_->status; }
    template <class F> void poke(F f) { { std::lock_guard<std::mutex> g(c_->m); f(); c_->show(); } c_->wake.notify_all(); }

    /** Tudo o que os dois fios partilham. O outro fio tem a sua parte nisto: fechar a app não fica à espera da internet. */
    struct Core {
        mutable std::mutex m;
        std::condition_variable wake;
        bool quit = false, busy = false, settling = false, retry = false, soon = true, seen = false, settled = false, allowed = false, everything = false;
        bool on = true, mobile = false;
        unsigned turn = 0;  // muda com a conta: o que vinha da anterior já não conta
        uint64_t look = 1;
        std::string root, home, door, user, token, open;
        Carry carry;
        std::function<Net()> net;
        std::function<bool(const std::string&)> trusted;
        std::function<int64_t()> clock;
        std::map<Key, Entry> list;
        std::map<std::string, Far> cloud;
        std::map<std::string, Mark> trouble;         // o que não correu bem, até mudar alguma coisa
        std::map<std::string, std::string> where;    // com que pasta aconteceu (stampOf)
        std::map<std::string, std::pair<Mark, float>> now;
        std::map<std::string, std::vector<Version>> history;
        std::set<std::string> wanted;
        std::set<std::string> held;                  // mudou noutro sítio, mas está aberto aqui: espera-se que se feche
        std::vector<std::pair<std::string, int>> olds;
        std::vector<Errand> errands;
        std::vector<Landing> landings;
        std::vector<News> news;
        Status status;
        int64_t wait = 0, asked = 0;  // não se volta a tentar antes de; a última vez que se perguntou pelas novidades
        int tries = 0;

        // ---------- o disco ----------
        std::string shelfAt(const std::string& id) const { return root + "/projetos/" + id; }
        std::string binAt(const std::string& id) const { return root + "/apagados/" + id; }
        /** Uma troca que ficou a meio (a app fechou-se entre as duas mudanças de nome): o projeto volta ao sítio. */
        void mend() const {
            for (const std::string& id : detail::names(home + "/antes")) {
                if (!detail::there(shelfAt(id)) && isId(id)) std::rename((home + "/antes/" + id).c_str(), shelfAt(id).c_str());
                else safety::keeper().discard(home + "/antes/" + id);
            }
        }
        void load() {
            if (std::FILE* f = std::fopen((home + "/lista.txt").c_str(), "r")) {
                char u[80], id[40], stamp[80], hash[80], core[80];
                int v = 0, t = 0;
                while (std::fscanf(f, "%79s %39s %d %79s %79s %79s %d", u, id, &v, stamp, hash, core, &t) == 7) if (isId(id) && isHash(hash) && v > 0) list[{u, id}] = {v, stamp, hash, core, t != 0};
                std::fclose(f);
            }
            Bytes b;
            if (detail::read(home + "/escolhas.txt", &b, 200)) { const std::string s(b.begin(), b.end()); on = s.find("ligada 0") == std::string::npos; mobile = s.find("moveis 1") != std::string::npos; }
            status.on = on; status.mobile = mobile;
        }
        void keepList() const {
            std::string s;
            for (const auto& [k, e] : list) s += k.first + " " + k.second + " " + std::to_string(e.version) + " " + (e.stamp.empty() ? "-" : e.stamp) + " " + e.hash + " " + (e.core.empty() ? "-" : e.core) + " " + (e.trashed ? "1" : "0") + "\n";
            detail::write(home + "/lista.txt", s.data(), s.size());
        }
        void keepChoices() const { const std::string s = std::string("ligada ") + (on ? "1" : "0") + "\nmoveis " + (mobile ? "1" : "0") + "\n"; detail::write(home + "/escolhas.txt", s.data(), s.size()); }
        int64_t room() const { struct statvfs s{}; return ::statvfs(root.c_str(), &s) == 0 ? static_cast<int64_t>(s.f_bavail) * static_cast<int64_t>(s.f_frsize) : -1; }

        // ---------- a estante (fio do ecrã) ----------
        /** Faz a troca que o outro fio preparou. Volta a ver se ainda é verdade: entretanto a pessoa pode ter mexido. */
        bool settle(const shelf::Shelf& shelf, const Landing& l) {
            const std::string at = shelfAt(l.id), ready = home + "/chegar/" + l.id + "/pronto";
            std::unique_lock<std::mutex> g(m);
            if (l.user != user) return false;
            const Key key{l.user, l.id};
            bool moved = false;
            const auto folderOf = [&](const std::string& name) -> std::string {
                if (name.empty()) return {};
                for (const shelf::Folder& f : shelf.folders()) if (f.name == name) return f.id;
                return shelf.makeFolder(name);
            };
            const auto arrive = [&] {  // já está na estante: o nome, a pasta, e fica na lista
                shelf.rename(l.id, l.name);
                shelf.put(l.id, folderOf(detail::line(at + "/nuvem-pasta")));
                ::unlink((at + "/nuvem-pasta").c_str());
                if (l.edited > 0) for (const char* n : {"/projeto.studio", "/cena.3d"}) {  // a hora em que se mexeu nele, e não a de agora: a lista fica pela mesma ordem
                    const struct timespec when[2] = {{static_cast<time_t>(l.edited), 0}, {static_cast<time_t>(l.edited), 0}};
                    ::utimensat(AT_FDCWD, (at + n).c_str(), when, 0);
                }
                if (!l.hash.empty()) list[key] = {l.version, stampOf(at), l.hash, l.core, false};
                keepList();
                safety::keeper().discard(home + "/chegar/" + l.id);
            };
            if (l.kind == Landing::Place) {
                if (!detail::there(at) && detail::there(ready)) {
                    if (detail::there(binAt(l.id))) { const std::string other = shelf.reserve(); if (!other.empty()) { ::rmdir(shelfAt(other).c_str()); std::rename(binAt(l.id).c_str(), binAt(other).c_str()); } }
                    if (std::rename(ready.c_str(), at.c_str()) == 0) { arrive(); moved = true; news.push_back({News::Arrived, l.name}); }
                }
            } else if (l.kind == Landing::Replace) {
                const auto e = list.find(key);
                if (e != list.end() && stampOf(at) == e->second.stamp && detail::there(ready)) {
                    safety::keeper().settle(at + "/projeto.studio");
                    const std::string old = home + "/antes/" + l.id;
                    if (stampOf(at) == e->second.stamp && std::rename(at.c_str(), old.c_str()) == 0) {
                        if (std::rename(ready.c_str(), at.c_str()) == 0) { arrive(); safety::keeper().discard(old); moved = true; }
                        else std::rename(old.c_str(), at.c_str());
                    }
                }
            } else if (l.kind == Landing::Fork) {  // mudou nos dois lados: o daqui passa a ser outro projeto, e o de lá vem a seguir
                const std::string twin = shelf.reserve();
                if (!twin.empty()) {
                    safety::keeper().settle(at + "/projeto.studio");
                    list.erase(key);
                    keepList();
                    if (std::rename(at.c_str(), shelfAt(twin).c_str()) == 0) { shelf.rename(twin, lang::with(tr("% (outra versão)"), {l.name})); news.push_back({News::Forked, l.name}); moved = true; }
                }
            } else if (l.kind == Landing::Trash) {
                const auto e = list.find(key);
                if (e != list.end() && stampOf(at) == e->second.stamp && shelf.discard(l.id)) { e->second.trashed = true; keepList(); news.push_back({News::Removed, l.name}); moved = true; }
            } else if (!detail::there(at) && shelf.restore(l.id)) {
                const auto e = list.find(key);
                if (e != list.end()) { e->second.trashed = false; keepList(); }
                moved = true;
            }
            soon = true;
            show();
            g.unlock();
            wake.notify_all();
            return moved;
        }

        // ---------- o que se mostra ----------
        /** Refaz o que se mostra. Chama-se com [m] fechado. */
        void show() {
            Status s;
            s.on = on; s.mobile = mobile; s.quota = status.quota; s.used = status.used; s.last = status.last;
            std::set<std::string> here;
            for (const std::string& id : detail::names(root + "/projetos")) {
                const std::string stamp = stampOf(shelfAt(id));
                if (stamp.empty() || !isId(id)) continue;
                here.insert(id);
                Item i;
                i.id = id; i.here = true;
                std::map<std::string, std::string> about;
                pstore::Project::readInfo(shelfAt(id) + "/projeto.studio", &about);
                i.name = about["name"];
                struct stat st{};
                if (::stat((shelfAt(id) + "/projeto.studio").c_str(), &st) == 0 || ::stat((shelfAt(id) + "/cena.3d").c_str(), &st) == 0) i.changed = static_cast<int64_t>(st.st_mtime);
                if (const auto f = cloud.find(id); f != cloud.end()) { i.version = f->second.version; i.bytes = f->second.bytes; i.kind = f->second.kind; }
                const auto e = list.find({user, id});
                if (user.empty()) i.mark = Mark::None;
                else if (const auto n = now.find(id); n != now.end()) { i.mark = n->second.first; i.part = n->second.second; }
                else if (e != list.end() && e->second.stamp == stamp) i.mark = Mark::Kept;
                else if (e == list.end() && others(id)) i.mark = Mark::Other;
                else if (const auto w = trouble.find(id); w != trouble.end()) i.mark = w->second;
                else i.mark = Mark::Waiting;
                s.full = s.full || i.mark == Mark::Full;
                s.items.push_back(std::move(i));
            }
            for (const auto& [id, f] : cloud) {
                if (here.count(id)) continue;
                Item i;
                i.id = id; i.name = f.name; i.folder = f.folder; i.kind = f.kind; i.cover = f.cover; i.bytes = f.bytes; i.changed = f.changed; i.deleted = f.deleted; i.version = f.version;
                const auto n = now.find(id);
                i.mark = n != now.end() ? n->second.first : trouble.count(id) ? trouble[id] : Mark::Away;
                if (n != now.end()) i.part = n->second.second;
                s.items.push_back(std::move(i));
            }
            std::sort(s.items.begin(), s.items.end(), [](const Item& a, const Item& b) { return (a.deleted > 0) != (b.deleted > 0) ? b.deleted > 0 : a.changed != b.changed ? a.changed > b.changed : a.id > b.id; });
            s.phase = user.empty() ? Phase::Out : !on ? Phase::Off : !now.empty() ? Phase::Working : phase;
            status = std::move(s);
            ++look;
        }
        Phase phase = Phase::Idle;
        bool others(const std::string& id) const { for (const auto& [k, e] : list) if (k.second == id && k.first != user) return true; return false; }

        // ---------- o outro fio ----------
        struct Shift { unsigned turn; std::string user, token; };
        bool halted(const Shift& s) const { std::lock_guard<std::mutex> g(m); return quit || turn != s.turn || !on; }
        void tell(const std::string& id, Mark k, float part) {
            std::lock_guard<std::mutex> g(m);
            const bool first = !now.count(id);
            now[id] = {k, part};
            if (first) { show(); return; }
            for (Item& i : status.items) if (i.id == id) { i.mark = k; i.part = part; }  // o resto não mudou: não se volta a ler a estante por cada pedaço
            ++look;
        }
        void hush(const std::string& id) { std::lock_guard<std::mutex> g(m); now.erase(id); show(); }

        void loop() {
            std::map<std::string, std::pair<std::string, int64_t>> moving;  // desde quando cada pasta está como está
            std::map<std::string, int64_t> sent;                            // quando se enviou pela última vez, com ele aberto
            std::unique_lock<std::mutex> g(m);
            while (!quit) {
                const int64_t t = clock();
                const bool due = soon || retry || t - asked >= kLook || t < asked;
                if (user.empty() || !on || token.empty()) { phase = Phase::Idle; busy = false; show(); wake.wait_for(g, std::chrono::seconds(user.empty() || !on ? 30 : 2)); continue; }
                if (t < wait && !soon) { busy = false; wake.wait_for(g, std::chrono::seconds(1)); continue; }
                const Shift s{turn, user, token};
                const bool may = allowed;
                const auto rede = net;
                // enquanto o fio do ecrã não arruma o que chegou, não se decide nada: o que se visse da estante já não batia certo com a lista
                if (settling || !landings.empty()) { busy = false; wake.wait_for(g, std::chrono::milliseconds(50)); continue; }
                // o que há na estante e o que diz a lista, vistos ao mesmo tempo
                std::map<std::string, std::string> here;
                for (const std::string& id : detail::names(root + "/projetos")) if (isId(id)) if (const std::string st = stampOf(shelfAt(id)); !st.empty()) here[id] = st;
                const std::map<Key, Entry> known = list;
                g.unlock();
                const Net wire = rede ? rede() : Net::Free;
                g.lock();
                if (quit || turn != s.turn) continue;
                std::vector<std::string> ripe;  // por enviar, e quietos há tempo que chegue
                bool rest = true;               // não há nada por enviar
                for (const auto& [id, st] : here) {
                    auto& mv = moving[id];
                    if (mv.first != st) mv = {st, t};
                    const auto e = list.find({user, id});
                    if ((e == list.end() && others(id)) || (e != list.end() && e->second.stamp == st && !e->second.trashed)) continue;
                    if (const auto w = where.find(id); trouble.count(id) && w != where.end() && w->second == st) {
                        if (trouble[id] == Mark::Full || trouble[id] == Mark::Broken) continue;
                    } else trouble.erase(id);
                    rest = false;
                    if (id == open && held.count(id)) continue;
                    const int64_t still = t - mv.second;
                    if (id == open ? still >= kOpenQuiet || t - sent[id] >= kOpenMost : still >= kQuiet || still < 0) ripe.push_back(id);
                }
                bool gone = false;  // há coisas apagadas aqui que a nuvem ainda não sabe
                for (const auto& [k, e] : list) gone = gone || (k.first == user && !e.trashed && !here.count(k.second));
                settled = rest && !gone && seen && landings.empty();
                if (!due && ripe.empty() && !gone && wanted.empty() && olds.empty() && errands.empty()) { busy = false; phase = Phase::Idle; if (rest && seen && status.last != asked) { status.last = asked; } show(); wake.wait_for(g, std::chrono::seconds(rest ? 15 : 1)); continue; }
                if (wire == Net::None || (wire == Net::Metered && !mobile && !may)) {
                    phase = wire == Net::None ? Phase::NoNet : Phase::Wifi;
                    soon = false; busy = false; wait = t + 5;
                    show();
                    wake.wait_for(g, std::chrono::seconds(5));
                    continue;
                }
                busy = true; soon = false;
                g.unlock();
                const Went w = round(s, here, known, ripe, &sent);
                g.lock();
                now.clear();
                if (turn != s.turn) { busy = false; continue; }
                retry = w != Went::Ok && w != Went::Halt;  // o que não chegou ao fim volta a tentar-se, cada vez com mais espaço
                if (w == Went::Ok) { tries = 0; wait = 0; phase = Phase::Idle; allowed = false; }
                else if (w == Went::Halt) wait = 0;
                else if (w == Went::Again && ++tries < 4) wait = 0;
                else {
                    ++tries;
                    wait = clock() + std::min<int64_t>(300, int64_t{w == Went::Slow ? 60 : 4} << std::min(tries - 1, 6));
                    phase = w == Went::NoNet && tries < 3 ? Phase::NoNet : Phase::Failed;
                    if (w == Went::Out) token.clear();  // a sessão já não serve: espera-se por outra
                }
                busy = false;
                show();
            }
        }

        /** Um pedido ao armazém. Uma rede de telemóvel falha a toda a hora: tenta-se mais duas vezes antes de desistir. */
        Reply fetch(const Shift& s, const Ask& a) {
            Reply r;
            for (int k = 0; k < 3; ++k) {
                if (k) { std::unique_lock<std::mutex> g(m); wake.wait_for(g, std::chrono::milliseconds(400 * k), [&] { return quit || turn != s.turn; }); }
                if (halted(s)) return {};
                r = carry(a);
                if (r.code == 200 || (r.code >= 400 && r.code < 500)) break;
            }
            return r;
        }
        /** Chama a função do servidor. */
        Went fn(const Shift& s, const std::string& body, json::Value* out) {
            const Bytes b(body.begin(), body.end());
            Ask a{"POST", door, {{"Authorization", "Bearer " + s.token}, {"apikey", STUDIO_ACCOUNTS_KEY}, {"Content-Type", "application/json"}}, &b};
            const Reply r = carry(a);
            *out = {};
            if (!r.body.empty()) json::Parser(reinterpret_cast<const char*>(r.body.data()), r.body.size()).parse(out);
            switch (r.code) {
                case 200: return out->kind == json::Value::Object ? Went::Ok : Went::Bad;
                case 0: return Went::NoNet;
                case 401: return Went::Out;
                case 409: return Went::Changed;
                case 412: return Went::Again;
                case 429: return Went::Slow;
                case 507: return Went::Full;
                default: return Went::Bad;
            }
        }
        /** Faz [n] trabalhos, quatro de cada vez; pára no primeiro que não dê. */
        static Went each(size_t n, const std::function<Went(size_t)>& work) {
            std::atomic<size_t> next{0};
            std::atomic<int> end{static_cast<int>(Went::Ok)};
            const auto run = [&] { for (size_t i; end == static_cast<int>(Went::Ok) && (i = next++) < n;) if (const Went w = work(i); w != Went::Ok) end = static_cast<int>(w); };
            std::vector<std::thread> more;
            for (size_t k = 1; k < std::min<size_t>(4, n); ++k) more.emplace_back(run);
            run();
            for (std::thread& t : more) t.join();
            return static_cast<Went>(end.load());
        }
        static std::string list_(const std::vector<Piece>& p, size_t from, size_t to) { std::string s = "["; for (size_t i = from; i < to; ++i) s += (i > from ? ",\"" : "\"") + p[i].hash + "\""; return s + "]"; }
        static std::string quoted(const std::string& s) {
            std::string o = "\"";
            for (const char c : s) { const unsigned char u = static_cast<unsigned char>(c); if (c == '"' || c == '\\') { o += '\\'; o += c; } else o += u < 0x20 ? ' ' : c; }
            return o + "\"";
        }

        /** Uma volta inteira: as novidades, o que a pessoa pediu, o que mudou aqui e o que mudou lá. */
        Went round(const Shift& s, const std::map<std::string, std::string>& here, std::map<Key, Entry> known, const std::vector<std::string>& ripe, std::map<std::string, int64_t>* sent) {
            if (Went w = ask(s); w != Went::Ok) return w;
            Went worst = Went::Ok;
            const auto stuck = [&](const std::string& id, Went w) {  // um projeto que não dá não pára os outros; a rede ou a sessão param
                if (w == Went::Ok || w == Went::Changed) return false;
                if (w == Went::NoNet || w == Went::Out || w == Went::Slow || w == Went::Halt) { worst = w; if (w == Went::NoNet || w == Went::Slow) fail(id, Mark::Failed, here); return true; }
                if (worst == Went::Ok) worst = w == Went::Again ? w : w == Went::Full ? Went::Ok : Went::Bad;
                if (w == Went::Bad) fail(id, Mark::Failed, here);
                return false;
            };
            // recados
            std::vector<Errand> jobs;
            std::vector<std::pair<std::string, int>> past;
            { std::lock_guard<std::mutex> g(m); jobs = errands; past = olds; }
            for (const Errand& e : jobs) {
                json::Value v;
                int base = 0;
                { std::lock_guard<std::mutex> g(m); if (const auto f = cloud.find(e.id); f != cloud.end()) base = f->second.version; }
                const std::string who = e.id.empty() ? std::string() : ",\"project\":\"" + e.id + "\"";
                const Went w = !e.id.empty() && !isId(e.id) ? Went::Ok : fn(s, e.kind == Errand::Remove ? "{\"do\":\"apagar\"" + who + ",\"base\":" + std::to_string(base) + "}" : e.kind == Errand::Revive ? "{\"do\":\"recuperar\"" + who + "}" : e.kind == Errand::Empty ? "{\"do\":\"esvaziar\"" + who + "}" : "{\"do\":\"versoes\"" + who + "}", &v);
                if (w == Went::NoNet || w == Went::Out || w == Went::Slow) return w;
                std::lock_guard<std::mutex> g(m);
                errands.erase(errands.begin());
                if (e.kind == Errand::History && w == Went::Ok) { auto& h = history[e.id]; h.clear(); for (size_t i = 0; i < v["versions"].size(); ++i) { const json::Value& x = v["versions"].at(i); h.push_back({static_cast<int>(x["n"].index()), static_cast<uint64_t>(std::max<int64_t>(0, x["bytes"].index())), x["made"].index()}); } }
                show();
            }
            if (!jobs.empty()) if (Went w = ask(s); w != Went::Ok) return w;
            for (const auto& [id, n] : past) {
                const Went w = bring(s, id, n);
                if (w == Went::NoNet || w == Went::Out || w == Went::Slow || w == Went::Halt) return w;
                std::lock_guard<std::mutex> g(m);
                olds.erase(olds.begin());
            }

            std::map<std::string, Far> far;
            std::set<std::string> want;
            std::string opened;
            bool all = false;
            { std::lock_guard<std::mutex> g(m); far = cloud; want = wanted; opened = open; all = everything; }

            // o que se apagou aqui
            std::vector<std::string> lost;
            for (const auto& [k, e] : known) {
                if (k.first != s.user || here.count(k.second) || detail::there(shelfAt(k.second))) continue;
                const auto f = far.find(k.second);
                const bool bin = detail::there(binAt(k.second));
                if (e.trashed) {
                    if (f == far.end()) forget(s, k.second);                                                                  // já saiu de vez dos dois lados
                    else if (!f->second.deleted) { if (bin) land({Landing::Back, k.second, s.user, {}, {}, 0, f->second.name}); else forget(s, k.second); }  // outro aparelho recuperou-o
                    else if (!bin) forget(s, k.second);
                    continue;
                }
                lost.push_back(k.second);
            }
            size_t vanished = 0;
            for (const std::string& id : lost) if (!detail::there(binAt(id))) ++vanished;
            const bool wiped = vanished >= 3 && here.empty();  // desapareceram todos de uma vez: não foi a pessoa que os apagou. Voltam da nuvem
            for (const std::string& id : lost) {
                if (halted(s)) return Went::Halt;
                if (detail::there(shelfAt(id))) continue;  // voltou entretanto
                const auto f = far.find(id);
                if (wiped || f == far.end()) { forget(s, id); continue; }
                if (f->second.version != known[{s.user, id}].version) { forget(s, id); continue; }  // mudou noutro sítio depois do que aqui se apagou: fica
                json::Value v;
                const Went w = f->second.deleted ? Went::Ok : fn(s, "{\"do\":\"apagar\",\"project\":\"" + id + "\",\"base\":" + std::to_string(f->second.version) + "}", &v);
                if (w != Went::Ok) { if (stuck(id, w)) return worst; continue; }
                std::lock_guard<std::mutex> g(m);
                if (const auto e = list.find({s.user, id}); e != list.end()) { if (detail::there(binAt(id))) e->second.trashed = true; else list.erase(e); }
                if (const auto c = cloud.find(id); c != cloud.end() && !c->second.deleted) { c->second.deleted = clock(); far[id].deleted = c->second.deleted; }
                keepList(); show();
            }

            // o que está nos dois lados, e o que só está aqui; primeiro o que se mexeu há menos tempo
            std::vector<std::pair<int64_t, std::string>> order;
            for (const auto& [id, st] : here) { struct stat q{}; order.emplace_back(::stat((shelfAt(id) + "/projeto.studio").c_str(), &q) == 0 ? -static_cast<int64_t>(q.st_mtime) : 0, id); }
            std::sort(order.begin(), order.end());
            for (const auto& [age, id] : order) {
                (void)age;
                if (halted(s)) return Went::Halt;
                const std::string& st = here.at(id);
                const auto e = known.find({s.user, id});
                const auto f = far.find(id);
                const bool same = e != known.end() && e->second.stamp == st, ready = std::find(ripe.begin(), ripe.end(), id) != ripe.end();
                if (e == known.end()) { std::lock_guard<std::mutex> g(m); if (others(id)) continue; }
                if (e != known.end() && e->second.trashed) {  // estava apagado e a pessoa recuperou-o aqui
                    json::Value v;
                    if (f != far.end() && f->second.deleted) if (const Went w = fn(s, "{\"do\":\"recuperar\",\"project\":\"" + id + "\"}", &v); w == Went::NoNet || w == Went::Out || w == Went::Slow) return w;
                    std::lock_guard<std::mutex> g(m);
                    if (const auto x = list.find({s.user, id}); x != list.end()) x->second.trashed = false;
                    if (const auto x = cloud.find(id); x != cloud.end()) x->second.deleted = 0;
                    keepList(); soon = true;
                    continue;
                }
                if (same) {
                    if (f == far.end()) { forget(s, id); std::lock_guard<std::mutex> g(m); soon = true; }               // já não está lá (esvaziou-se): volta a guardar-se
                    else if (f->second.deleted) { if (id != opened) land({Landing::Trash, id, s.user, {}, {}, 0, f->second.name}); }        // apagado noutro aparelho, e aqui não mudou
                    else if (f->second.version != e->second.version && id != opened) { if (const Went w = bring(s, id, 0); stuck(id, w)) return worst; }
                    continue;
                }
                if (!ready) continue;
                if (id == opened && f != far.end() && f->second.version != (e == known.end() ? 0 : e->second.version)) { std::lock_guard<std::mutex> g(m); held.insert(id); continue; }
                const Went w = send(s, id, st, e == known.end() ? Entry{} : e->second, f == far.end() ? nullptr : &f->second);
                (*sent)[id] = clock();
                if (w == Went::Full) fail(id, Mark::Full, here);
                if (stuck(id, w)) return worst;
            }

            // o que só está na nuvem, do mais novo para o mais velho
            std::vector<std::pair<int64_t, std::string>> away;
            for (const auto& [id, f] : far) if (!f.deleted && !here.count(id) && std::find(lost.begin(), lost.end(), id) == lost.end()) if (const auto e = known.find({s.user, id}); e == known.end() || !e->second.trashed) away.emplace_back(want.count(id) ? INT64_MIN : -f.changed, id);
            std::sort(away.begin(), away.end());
            for (const auto& [age, id] : away) {
                (void)age;
                if (halted(s)) return Went::Halt;
                const int64_t left = room();
                if (left >= 0 && static_cast<uint64_t>(left) < far[id].bytes * 5 / 2 + kSpare) { if (want.count(id) || all) fail(id, Mark::Failed, here); continue; }  // não cabe neste telemóvel: fica na nuvem, à vista
                const Went w = bring(s, id, 0);
                { std::lock_guard<std::mutex> g(m); wanted.erase(id); }
                if (stuck(id, w)) return worst;
            }
            { std::lock_guard<std::mutex> g(m); everything = false; wanted.clear(); if (worst == Went::Ok) status.last = asked; }
            return worst;
        }
        void land(Landing l) { std::lock_guard<std::mutex> g(m); for (const Landing& x : landings) if (x.id == l.id) return; landings.push_back(std::move(l)); ++look; }
        void forget(const Shift& s, const std::string& id) { std::lock_guard<std::mutex> g(m); list.erase({s.user, id}); keepList(); }
        void fail(const std::string& id, Mark k, const std::map<std::string, std::string>& here) { std::lock_guard<std::mutex> g(m); trouble[id] = k; const auto h = here.find(id); where[id] = h == here.end() ? std::string() : h->second; show(); }

        /** O que há na conta. */
        Went ask(const Shift& s) {
            json::Value v;
            if (const Went w = fn(s, "{\"do\":\"estado\"}", &v); w != Went::Ok) return w;
            std::map<std::string, Far> all;
            const json::Value& p = v["projects"];
            if (p.kind != json::Value::List || v["quota"].index() < 0 || v["used"].index() < 0) return Went::Bad;
            for (size_t i = 0; i < p.size(); ++i) {
                const json::Value& x = p.at(i);
                Far f;
                const std::string id = x["id"].str();
                f.name = x["card"]["name"].str(); f.folder = x["card"]["folder"].str(); f.kind = x["card"]["kind"].str(); f.cover = x["card"]["cover"].str(); f.hash = x["manifest"].str();
                f.version = static_cast<int>(x["version"].index()); f.bytes = static_cast<uint64_t>(std::max<int64_t>(0, x["bytes"].index())); f.changed = x["card"]["edited"].index(); if (f.changed <= 0 || f.changed > clock()) f.changed = x["changed"].index(); f.deleted = std::max<int64_t>(0, x["deleted"].index());
                if (isId(id) && f.version > 0) all[id] = std::move(f);
            }
            std::lock_guard<std::mutex> g(m);
            if (turn != s.turn) return Went::Halt;
            const bool roomier = static_cast<uint64_t>(v["quota"].index()) != status.quota || static_cast<uint64_t>(v["used"].index()) < status.used;
            if (roomier) { for (auto it = trouble.begin(); it != trouble.end();) { if (it->second == Mark::Full) { it = trouble.erase(it); soon = true; } else ++it; } }  // há mais espaço: volta a tentar-se
            cloud = std::move(all);
            status.quota = static_cast<uint64_t>(v["quota"].index()); status.used = static_cast<uint64_t>(v["used"].index());
            seen = true; asked = clock();
            show();
            return Went::Ok;
        }

        /** Leva um projeto. [had]: o que se sabia dele; [far]: o que lá está agora. */
        Went send(const Shift& s, const std::string& id, const std::string& stamp, const Entry& had, const Far* far) {
            struct Done { Core* c; const std::string& id; ~Done() { c->hush(id); } } done{this, id};
            tell(id, Mark::Sending, 0);
            Pack p;
            const std::string room = home + "/partir/" + id;
            if (!p.build(shelfAt(id), room, root + "/pastas", [&] { return halted(s); })) {
                safety::clear(room);
                if (halted(s)) return Went::Halt;
                std::lock_guard<std::mutex> g(m);
                if (stampOf(shelfAt(id)) == stamp) { trouble[id] = Mark::Broken; where[id] = stamp; }  // não se lê inteiro: abre-se e recupera-se na app, e então vai
                return Went::Changed;
            }
            struct Clear { const std::string& at; ~Clear() { safety::clear(at); } } clear{room};
            const std::string core = p.manifest.core();
            const auto keep = [&](int version) { std::lock_guard<std::mutex> g(m); if (turn != s.turn) return; list[{s.user, id}] = {version, stamp, p.self().hash, core, false}; trouble.erase(id); keepList(); };
            if (far && !far->deleted && far->hash == p.self().hash) { keep(far->version); return Went::Ok; }  // é igual ao que lá está
            if (!had.hash.empty() && far && had.hash == p.self().hash && far->version == had.version && !far->deleted) { keep(had.version); return Went::Ok; }  // mexeu-se e ficou na mesma
            if (!had.core.empty() && far && had.core == core && (far->version != had.version || far->deleted)) {  // aqui só se abriu e fechou: vale o que lá está, e não fica "outra versão"
                keep(had.version);
                std::lock_guard<std::mutex> g(m);
                soon = true;
                return Went::Ok;
            }
            if (far && far->version != had.version) { land({Landing::Fork, id, s.user, {}, {}, 0, called(id)}); return Went::Changed; }
            const std::vector<Piece> all = p.all();
            json::Value v;
            if (const Went w = fn(s, "{\"do\":\"faltam\",\"pieces\":" + list_(all, 0, std::min<size_t>(all.size(), 8000)) + "}", &v); w != Went::Ok) return w;
            const std::string have = v["have"].str();
            std::vector<Piece> miss;
            uint64_t left = 0;
            for (size_t i = 0; i < all.size(); ++i) if (i >= have.size() || have[i] != '1') { miss.push_back(all[i]); left += all[i].size; }
            const uint64_t whole = std::max<uint64_t>(1, left);
            std::atomic<uint64_t> gone{0};
            for (size_t i = 0; i < miss.size();) {
                size_t j = i;
                uint64_t some = 0;
                while (j < miss.size() && j - i < 32 && some < (16u << 20)) some += miss[j++].size;
                left -= some;
                std::string sizes = "[";
                for (size_t k = i; k < j; ++k) sizes += (k > i ? "," : "") + std::to_string(miss[k].size);
                const std::string names = list_(miss, i, j);
                if (const Went w = fn(s, "{\"do\":\"enviar\",\"project\":\"" + id + "\",\"pieces\":" + names + ",\"sizes\":" + sizes + "],\"more\":" + std::to_string(left) + "}", &v); w != Went::Ok) return w;
                const json::Value to = v["pieces"];
                if (to.size() != j - i) return Went::Bad;
                const Went w = each(j - i, [&](size_t k) {
                    if (halted(s)) return Went::Halt;
                    const std::string url = to.at(k)["put"].str();
                    const Piece& q = miss[i + k];
                    if (!url.empty()) {
                        Bytes b;
                        if (!trusted(url)) return Went::Bad;
                        if (!p.bytes(q.hash, &b)) return Went::Again;  // o ficheiro mudou enquanto se enviava
                        const Reply r = fetch(s, {"PUT", url, {{"Content-Type", "application/octet-stream"}}, &b});
                        if (r.code != 200) return r.code == 403 ? Went::Again : Went::NoNet;
                    }
                    gone += q.size;
                    tell(id, Mark::Sending, static_cast<float>(static_cast<double>(gone.load()) / static_cast<double>(whole)));
                    return Went::Ok;
                });
                if (w != Went::Ok) return w;
                if (const Went x = fn(s, "{\"do\":\"chegou\",\"pieces\":" + names + "}", &v); x != Went::Ok) return x;
                if (v["have"].str() != std::string(j - i, '1')) return Went::Again;
                { std::lock_guard<std::mutex> g(m); tries = 0; }  // está a andar: um corte mais à frente não conta como mais uma falha
                i = j;
            }
            const auto& info = p.manifest.info;
            const auto get = [&](const char* k) { const auto it = info.find(k); return it == info.end() ? std::string() : it->second; };
            const auto num = [&](const char* k) { return std::to_string(std::max(0, std::atoi(get(k).c_str()))); };
            const File* cover = p.manifest.find("capa.img");
            const std::string sector = get("sector");
            std::string card = "{\"name\":" + quoted(get("name").substr(0, 120)) + ",\"kind\":\"" + (p.manifest.find("cena.3d") ? "3d" : sector == "video" ? "video" : sector == "photo" ? "photo" : "2d") + "\",\"w\":" + num("w") + ",\"h\":" + num("h") + ",\"fps\":" + num("fps") + ",\"frames\":" + num("frames");
            if (!get("folder").empty()) card += ",\"folder\":" + quoted(get("folder").substr(0, 120));
            if (cover && cover->parts.size() == 1) card += ",\"cover\":\"" + cover->parts[0].hash + "\"";
            struct stat st{};
            const int64_t edited = ::stat((shelfAt(id) + "/projeto.studio").c_str(), &st) == 0 || ::stat((shelfAt(id) + "/cena.3d").c_str(), &st) == 0 ? static_cast<int64_t>(st.st_mtime) : 0;
            if (edited > 0) card += ",\"edited\":" + std::to_string(edited);
            card += "}";
            std::vector<Piece> body(all.begin(), all.end() - 1);
            if (halted(s)) return Went::Halt;
            const Went w = fn(s, "{\"do\":\"guardar\",\"project\":\"" + id + "\",\"base\":" + std::to_string(far ? far->version : 0) + ",\"manifest\":\"" + p.self().hash + "\",\"pieces\":" + list_(body, 0, body.size()) + ",\"card\":" + card + "}", &v);
            if (w == Went::Changed) { std::lock_guard<std::mutex> g(m); soon = true; return Went::Changed; }  // alguém guardou primeiro: vê-se outra vez, e ficam os dois
            if (w != Went::Ok) return w;
            keep(static_cast<int>(v["version"].index()));
            std::lock_guard<std::mutex> g(m);
            Far& f = cloud[id];
            f.version = static_cast<int>(v["version"].index()); f.name = get("name"); f.hash = p.self().hash; f.deleted = 0; f.changed = edited > 0 ? edited : clock();
            f.bytes = 0;
            for (const Piece& q : all) f.bytes += q.size;
            if (v["used"].index() >= 0) status.used = static_cast<uint64_t>(v["used"].index());
            history.erase(id);
            return Went::Ok;
        }
        std::string called(const std::string& id) const { std::map<std::string, std::string> about; pstore::Project::readInfo(shelfAt(id) + "/projeto.studio", &about); return about["name"]; }

        /** Traz um projeto para <nuvem>/chegar/<id>/pronto, e deixa-o à espera do fio do ecrã. [old]: uma versão anterior, que fica como projeto novo. */
        Went bring(const Shift& s, const std::string& id, int old) {
            json::Value v;
            if (const Went w = fn(s, "{\"do\":\"trazer\",\"project\":\"" + id + "\",\"version\":" + std::to_string(old) + "}", &v); w != Went::Ok) return w;
            std::string to = id;
            if (old > 0) {  // um id novo, que ninguém tem
                char t[40];
                do std::snprintf(t, sizeof t, "p%llx-%04x", static_cast<unsigned long long>(std::time(nullptr)), pfile::freshLineage() & 0xFFFFu); while (detail::there(shelfAt(t)) || detail::there(binAt(t)));
                to = t;
            }
            struct Done { Core* c; const std::string& id; ~Done() { c->hush(id); } } done{this, id};
            { std::lock_guard<std::mutex> g(m); trouble.erase(id); }
            tell(id, Mark::Coming, 0);
            const std::string at = home + "/chegar/" + to, pieces = at + "/pedacos", ready = at + "/pronto";
            ::mkdir(at.c_str(), 0700);
            ::mkdir(pieces.c_str(), 0700);
            const std::string hash = v["hash"].str(), url = v["get"].str();
            const int version = static_cast<int>(v["version"].index());
            Bytes b, raw;
            if (!isHash(hash) || !trusted(url) || version < 1) return Went::Bad;
            const Reply r = fetch(s, {"GET", url, {}, nullptr});
            if (r.code != 200) return r.code >= 400 && r.code < 500 ? Went::Again : Went::NoNet;
            Manifest man;
            if (r.body.size() > kSize || nameOf(r.body) != hash || !unpack(r.body, &raw) || !man.read(std::string(raw.begin(), raw.end()))) return Went::Bad;
            std::vector<Piece> miss;
            std::set<std::string> seen;
            uint64_t whole = 0;
            for (const File& f : man.files) for (const Piece& q : f.parts) { if (!seen.insert(q.hash).second) continue; whole += q.size; miss.push_back(q); }
            // o que já veio numa tentativa anterior, e o que já cá está do que o projeto era
            const auto got = [&](const Piece& q) { struct stat st{}; return ::stat((pieces + "/" + q.hash).c_str(), &st) == 0 && static_cast<uint64_t>(st.st_size) == q.size; };
            if (detail::there(shelfAt(id))) {
                Pack mine;
                const std::string room = home + "/partir/" + id;
                if (mine.build(shelfAt(id), room, root + "/pastas", [&] { return halted(s); })) for (const Piece& q : miss) if (!got(q) && mine.bytes(q.hash, &b) && b.size() == q.size) detail::write(pieces + "/" + q.hash, b.data(), b.size(), false);
                safety::clear(room);
            }
            uint64_t have = 0;
            miss.erase(std::remove_if(miss.begin(), miss.end(), [&](const Piece& q) { if (!got(q)) return false; have += q.size; return true; }), miss.end());
            std::atomic<uint64_t> come{have};
            for (size_t i = 0; i < miss.size();) {
                const size_t j = std::min(miss.size(), i + 32);
                if (const Went w = fn(s, "{\"do\":\"pecas\",\"pieces\":" + list_(miss, i, j) + "}", &v); w != Went::Ok) return w;
                const json::Value from = v["pieces"];
                if (from.size() != j - i) return Went::Bad;
                const Went w = each(j - i, [&](size_t k) {
                    if (halted(s)) return Went::Halt;
                    const Piece& q = miss[i + k];
                    const std::string link = from.at(k)["get"].str();
                    if (!trusted(link)) return Went::Bad;
                    const Reply x = fetch(s, {"GET", link, {}, nullptr});
                    if (x.code != 200) return x.code >= 400 && x.code < 500 ? Went::Again : Went::NoNet;
                    if (x.body.size() != q.size || nameOf(x.body) != q.hash) return Went::NoNet;  // cortado a meio, ou trocado pelo caminho: pede-se outra vez
                    if (!detail::write(pieces + "/" + q.hash, x.body.data(), x.body.size(), false)) return Went::Bad;
                    come += q.size;
                    tell(id, Mark::Coming, static_cast<float>(static_cast<double>(come.load()) / static_cast<double>(std::max<uint64_t>(1, whole))));
                    return Went::Ok;
                });
                if (w != Went::Ok) return w;
                i = j;
            }
            std::string err;
            if (!rebuild(man, pieces, ready, &err)) { safety::clear(ready); return Went::Bad; }
            std::map<std::string, std::string> info = man.info;
            const std::string group = info.count("folder") ? info["folder"] : std::string();
            info.erase("folder");
            info["id"] = to;
            std::string name = info.count("name") ? info["name"] : std::string();
            if (old > 0) {
                std::time_t made = static_cast<std::time_t>(clock());
                { std::lock_guard<std::mutex> g(m); for (const Version& x : history[id]) if (x.n == old) made = static_cast<std::time_t>(x.made); }
                std::tm d{};
                ::localtime_r(&made, &d);
                char day[32];
                std::snprintf(day, sizeof day, "%02d/%02d %02d:%02d", d.tm_mday, d.tm_mon + 1, d.tm_hour, d.tm_min);
                name = lang::with(tr("% (versão de %)"), {name, day});
                info["name"] = name;
            }
            if (!pstore::Project::saveInfo(ready + "/projeto.studio", info)) return Went::Bad;
            if (!group.empty()) detail::write(ready + "/nuvem-pasta", group.data(), group.size());
            safety::clear(pieces);
            int64_t edited = 0;
            if (old == 0) { std::lock_guard<std::mutex> g(m); if (const auto f = cloud.find(id); f != cloud.end()) edited = f->second.changed; }
            land({old == 0 && detail::there(shelfAt(id)) ? Landing::Replace : Landing::Place, to, s.user, old > 0 ? std::string() : hash, {}, version, name, edited, man.core()});
            return Went::Ok;
        }
        /** Um manifesto: não se sabe de antemão o tamanho por comprimir, só que não passa do de um pedaço. */
        static bool unpack(const Bytes& b, Bytes* out) {
            out->clear();
            if (b.size() < 2) return false;
            if (b[0] == 0) { out->assign(b.begin() + 1, b.end()); return true; }
            return b[0] == 1 && png::detail::inflate(b.data() + 1, b.size() - 1, *out, kRaw) && !out->empty();
        }
    };

    std::shared_ptr<Core> c_;
    std::thread worker_;
};

}  // namespace studio::cloud
