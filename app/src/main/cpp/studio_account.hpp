// A conta e o Pro. Entra-se com um código que chega ao email ou com o Google; o Pro é da conta, e quem diz se ela o tem é o servidor
// (servidor/conta), que pergunta à loja. A app só acredita numa autorização assinada por ele (Ed25519, studio_seal.hpp), com prazo e presa a esta
// instalação: um ficheiro mexido, uma autorização copiada de outro sítio, uma assinatura feita à mão ou o relógio atrasado não abrem nada.
// Sem internet, a última autorização vale até acabar (14 dias); com internet renova-se uma vez por dia. Não há nenhum segredo dentro da app.
// A sessão é para sempre, como nas outras apps: só acaba se a pessoa sair, apagar a conta ou desinstalar, ou se o servidor a recusar. Sem rede, um
// servidor em baixo ou uma renovação cortada a meio nunca a apagam; a sessão nova grava-se no disco (sessao) logo que chega, antes de mais nada.
#pragma once
#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include <unistd.h>

#include "studio_json.hpp"
#include "studio_pro.hpp"
#include "studio_seal.hpp"

namespace studio::pro {

/** A chave pública do servidor. A que assina nasceu lá e nunca saiu. */
constexpr uint8_t kSigner[32] = {0x4d, 0x42, 0x0e, 0xc7, 0x22, 0x20, 0x45, 0xee, 0x0c, 0xcf, 0x8b, 0xea, 0x91, 0xdc, 0xd0, 0x25,
                                 0x18, 0x73, 0x37, 0x37, 0xa8, 0x4b, 0x40, 0x4b, 0x87, 0x10, 0x26, 0x1f, 0x47, 0xf3, 0x69, 0xa8};
/** Para onde o Google manda de volta, depois de a pessoa escolher a conta (AndroidManifest.xml). */
constexpr const char* kComeBack = "animationstudio://entrar";

/** O que a autorização diz: de que conta é, onde vale, que plano, quando se deu e quando acaba. */
struct Pass { std::string user, device, kind; int64_t t = 0, e = 0; };

/** Lê uma autorização: o texto (JSON em base64), um ponto e a assinatura desse texto. false = não é do servidor ou não se percebe. */
inline bool readPass(const std::string& s, const uint8_t key[32], Pass* out) {
    if (s.empty() || s.size() > 2048) return false;
    const size_t dot = s.find('.');
    if (dot == std::string::npos || s.find('.', dot + 1) != std::string::npos) return false;
    const std::string text = s.substr(0, dot);
    std::vector<uint8_t> sig, body;
    if (!seal::unbase64(s.substr(dot + 1), &sig) || sig.size() != 64) return false;
    if (!seal::verify(key, reinterpret_cast<const uint8_t*>(text.data()), text.size(), sig.data())) return false;
    if (!seal::unbase64(text, &body)) return false;
    json::Value v;
    if (!json::Parser(reinterpret_cast<const char*>(body.data()), body.size()).parse(&v) || v.kind != json::Value::Object || v["v"].index() != 1) return false;
    Pass p;
    p.user = v["u"].str(); p.device = v["d"].str(); p.kind = v["k"].str();
    p.t = v["t"].index(); p.e = v["e"].index();
    if (p.user.empty() || p.device.size() != 64 || (p.kind != "mensal" && p.kind != "vitalicio") || p.t <= 0 || p.e <= p.t) return false;
    *out = std::move(p);
    return true;
}

/** Um email que se pode mandar como está: sem espaços, aspas nem nada estranho, com um @ e um ponto depois dele. */
inline std::string cleanEmail(const std::string& s) {
    std::string e;
    for (const char c : s) if (!std::isspace(static_cast<unsigned char>(c))) e += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    const size_t at = e.find('@');
    if (e.size() < 6 || e.size() > 120 || at == std::string::npos || at == 0 || e.find('@', at + 1) != std::string::npos) return {};
    const size_t dot = e.find('.', at);
    if (dot == std::string::npos || dot == at + 1 || dot + 1 >= e.size() || e.back() == '.') return {};
    for (const char c : e) if (!std::isalnum(static_cast<unsigned char>(c)) && std::string("@._%+-").find(c) == std::string::npos) return {};
    return e;
}

enum class News : int { None, On, Off, In, Sent, Wrong, BadEmail, NoNet, Later, Slow, Shared, Out, Ended, Gone, Google, Nothing };

class Account {
public:
    /** O que uma conta nova traz: a chave do servidor e esta instalação (os testes põem as deles). */
    struct Defaults { const uint8_t* key = kSigner; std::string device; };
    static Defaults& defaults() { static Defaults d; return d; }

    static constexpr int64_t kRenew = 6 * 3600;  // pergunta-se ao servidor de 6 em 6 horas, com a app aberta e internet
    static constexpr int64_t kAgain = 15 * 60;   // depois de uma falha
    static constexpr int64_t kSlack = 86400;     // quanto o relógio pode andar para trás sem desconfiar

    Send send;
    std::function<int64_t()> clock = [] { return static_cast<int64_t>(std::time(nullptr)); };
    std::string device;  // sha256 desta instalação, em hexadecimal (studio_android.cpp); vazio = o de defaults()
    std::string name;    // o modelo do telemóvel, só para a pessoa se orientar
    const uint8_t* key = nullptr;  // nulo = a de defaults()
    std::string base = STUDIO_ACCOUNTS, apikey = STUDIO_ACCOUNTS_KEY;

    struct Checkout { std::string url, secret; bool already = false; };

    void open(const std::string& path) {
        path_ = path;
        {
            std::lock_guard<std::mutex> g(disk_->m);
            disk_->path = path.empty() ? std::string() : path + ".sessao";
        }
        me_ = {};
        if (std::FILE* f = std::fopen(path.c_str(), "rb")) {
            char line[4200];
            while (std::fgets(line, sizeof line, f)) {
                std::string s = line;
                while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
                const size_t sp = s.find(' ');
                if (sp == std::string::npos) continue;
                const std::string n = s.substr(0, sp), v = s.substr(sp + 1);
                if (!plain(v)) continue;
                if (n == "user") me_.user = v; else if (n == "email") me_.email = v; else if (n == "access") me_.access = v;
                else if (n == "refresh") me_.refresh = v; else if (n == "pass") me_.pass = v; else if (n == "verifier") me_.verifier = v;
                else if (n == "asked") me_.asked = v;
                else if (n == "until") me_.until = std::atoll(v.c_str()); else if (n == "seen") me_.seen = std::atoll(v.c_str());
                else if (n == "checked") me_.checked = std::atoll(v.c_str()); else if (n == "ends") me_.ends = std::atoll(v.c_str());
            }
            std::fclose(f);
        }
        if (!path.empty()) if (std::FILE* f = std::fopen((path + ".sessao").c_str(), "rb")) {  // a sessão mais nova (pode ter chegado e a app fechou-se logo)
            char line[4200];
            Me s;
            while (std::fgets(line, sizeof line, f)) {
                std::string l = line;
                while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
                const size_t sp = l.find(' ');
                if (sp == std::string::npos || !plain(l.substr(sp + 1))) continue;
                const std::string n = l.substr(0, sp), v = l.substr(sp + 1);
                if (n == "user") s.user = v; else if (n == "email") s.email = v; else if (n == "access") s.access = v; else if (n == "refresh") s.refresh = v;
                else if (n == "until") s.until = std::atoll(v.c_str());
            }
            std::fclose(f);
            if (!s.refresh.empty() && !s.user.empty()) { me_.user = s.user; me_.email = s.email.empty() ? me_.email : s.email; me_.access = s.access; me_.refresh = s.refresh; me_.until = s.until; }
        }
        reread();
        judge();
    }

    bool signedIn() const { return !me_.refresh.empty() && !me_.user.empty(); }
    const std::string& email() const { return me_.email; }
    /** O email para onde se mandou o código, à espera dele. */
    const std::string& asked() const { return me_.asked; }
    /** "mensal" ou "vitalicio", com o Pro; vazio sem ele. */
    const std::string& kind() const { return on() ? pass_.kind : none(); }
    /** Quando acaba o mensal que se cancelou; 0 = continua. */
    int64_t ends() const { return on() ? me_.ends : 0; }
    bool working() const { return job_.valid(); }
    /** O pedido ainda vai a caminho? (Os testes esperam por ele em vez de contarem o tempo.) */
    bool pending() const { return job_.valid() && job_.wait_for(std::chrono::seconds(0)) != std::future_status::ready; }
    /** O que se passou; lê-se uma vez. */
    News take() { return std::exchange(news_, News::None); }
    Checkout takeCheckout() { return std::exchange(checkout_, Checkout{}); }
    std::string takeLink() { return std::exchange(link_, {}); }

    /** Manda um código para [email]. */
    bool askCode(const std::string& email) {
        const std::string e = cleanEmail(email);
        if (e.empty()) { news_ = News::BadEmail; return false; }
        return start(Kind::Code, [e](Ctx& c) {
            Out o;
            o.reply = c.call(c.base + "/auth/v1/otp", "{\"email\":\"" + e + "\",\"create_user\":true}", {});
            o.text = e;
            o.news = o.reply.code == 200 ? News::Sent : o.reply.code == 429 ? News::Slow : o.reply.code == 400 || o.reply.code == 422 ? News::BadEmail : lost(o.reply);
            return o;
        });
    }
    /** Entra com o código que chegou ao email. */
    bool enter(const std::string& code) {
        std::string d;
        for (const char ch : code) if (ch >= '0' && ch <= '9') d += ch;
        if (d.size() < 6 || d.size() > 10 || me_.asked.empty()) { news_ = News::Wrong; return false; }
        return start(Kind::Enter, [d, e = me_.asked](Ctx& c) {
            Out o;
            const Reply r = c.call(c.base + "/auth/v1/verify", "{\"type\":\"email\",\"email\":\"" + e + "\",\"token\":\"" + d + "\"}", {});
            if (r.code == 200 && session(r, &c.me, c.now)) { o.fresh = true; c.keep(); plan(c, &o, true); return o; }
            o.news = r.code == 429 ? News::Slow : r.code >= 400 && r.code < 500 ? News::Wrong : lost(r);
            return o;
        });
    }
    /** A página do Google, para abrir fora da app. Vazio = agora não. */
    std::string google() {
        if (working()) return {};
        std::array<uint8_t, 32> r{};
        if (std::FILE* f = std::fopen("/dev/urandom", "rb")) { if (std::fread(r.data(), 1, r.size(), f) != r.size()) r = {}; std::fclose(f); }
        if (r == std::array<uint8_t, 32>{}) { std::random_device dev; for (auto& b : r) b = static_cast<uint8_t>(dev()); }
        me_.verifier = seal::base64url(r.data(), r.size());
        save();
        const auto h = seal::sha256(reinterpret_cast<const uint8_t*>(me_.verifier.data()), me_.verifier.size());
        return base + "/auth/v1/authorize?provider=google&redirect_to=animationstudio%3A%2F%2Fentrar&code_challenge=" + seal::base64url(h.data(), h.size()) +
               "&code_challenge_method=s256";
    }
    /** O Google mandou de volta para a app. Só vale se fomos nós que o abrimos (o segredo guardado em google() tem de bater certo no servidor). */
    bool back(const std::string& url) {
        if (url.compare(0, std::char_traits<char>::length(kComeBack), kComeBack) != 0 || me_.verifier.empty()) return false;
        const std::string code = param(url, "code");
        if (code.empty()) { me_.verifier.clear(); save(); news_ = News::Google; return false; }
        for (const char ch : code) if (!std::isalnum(static_cast<unsigned char>(ch)) && ch != '-' && ch != '_') { news_ = News::Google; return false; }
        if (code.size() > 200) { news_ = News::Google; return false; }
        const std::string v = std::exchange(me_.verifier, {});
        save();
        return start(Kind::Enter, [code, v](Ctx& c) {
            Out o;
            const Reply r = c.call(c.base + "/auth/v1/token?grant_type=pkce", "{\"auth_code\":\"" + code + "\",\"code_verifier\":\"" + v + "\"}", {});
            if (r.code == 200 && session(r, &c.me, c.now)) { o.fresh = true; c.keep(); plan(c, &o, true); return o; }
            o.news = r.code == 429 ? News::Slow : r.code >= 400 && r.code < 500 ? News::Google : lost(r);
            return o;
        });
    }
    /** Pergunta ao servidor como está o plano. [now]: acabou-se de pagar, não serve o que ele sabia há minutos. */
    bool check(bool now = false) {
        if (!signedIn()) return false;
        return start(Kind::Plan, [now](Ctx& c) { Out o; plan(c, &o, now); return o; });
    }
    /** Pergunta ao servidor sem dizer nada à pessoa (ao abrir o ecrã do Pro): o plano e o email voltam sozinhos. */
    bool look() {
        if (!signedIn() || working() || !send) return false;
        const bool ok = check(false);
        asked_ = false;
        return ok;
    }
    /** Pede a página do pagamento ([plan]: "mensal" ou "vitalicio"); chega por takeCheckout(). */
    bool buy(const std::string& plan, const std::string& lang, bool dark) {
        if (!signedIn() || (plan != "mensal" && plan != "vitalicio")) return false;
        return start(Kind::Buy, [plan, lang, dark](Ctx& c) {
            Out o;
            const Reply r = c.fn("{\"do\":\"comprar\",\"plan\":\"" + plan + "\",\"lang\":\"" + lang + "\",\"dark\":" + (dark ? "true" : "false") + "}", &o);
            json::Value v;
            if (r.code == 200 && json::Parser(r.body.data(), r.body.size()).parse(&v)) {
                if (v["pro"].yes()) { o.checkout.already = true; plan_(c, &o); return o; }
                o.checkout.url = v["url"].str(); o.checkout.secret = v["secret"].str();
                if (!shop(o.checkout.url)) { o.checkout = {}; o.news = News::Later; }
                return o;
            }
            o.news = o.news != News::None ? o.news : answer(r);
            return o;
        });
    }
    /** A página onde se veem os recibos e se cancela o mensal; chega por takeLink(). */
    bool receipts() {
        if (!signedIn()) return false;
        return start(Kind::Receipts, [](Ctx& c) {
            Out o;
            const Reply r = c.fn("{\"do\":\"recibos\"}", &o);
            json::Value v;
            if (r.code == 200 && json::Parser(r.body.data(), r.body.size()).parse(&v) && shop(v["url"].str())) o.text = v["url"].str();
            else o.news = o.news != News::None ? o.news : r.code == 404 ? News::Nothing : answer(r);
            return o;
        });
    }
    /** Sai da conta aqui. O Pro fecha-se logo; volta ao entrar outra vez. */
    void signOut() {
        const std::string access = me_.access;
        forget();
        news_ = News::Out;
        if (!send || access.empty()) return;
        job_ = later([s = send, b = base, k = apikey, access] {  // avisa o servidor; se não chegar, a sessão acaba sozinha
            s(b + "/auth/v1/logout", nullptr, Heads{{"apikey", k}, {"Authorization", "Bearer " + access}});
            Out o;
            o.kind = Kind::Logout;
            return o;
        });
    }
    /** Apaga a conta (e cancela o mensal, se o houver). */
    bool erase() {
        if (!signedIn()) return false;
        return start(Kind::Erase, [](Ctx& c) {
            Out o;
            const Reply r = c.fn("{\"do\":\"apagar\"}", &o);
            json::Value v;
            if (r.code == 200 && json::Parser(r.body.data(), r.body.size()).parse(&v) && v["gone"].yes()) o.news = News::Gone;
            else if (o.news == News::None) o.news = answer(r);
            return o;
        });
    }

    /** Uma vez por volta. true = mudou alguma coisa que se vê. */
    bool tick() {
        const bool was = on();
        const int64_t now = clock();
        if (now > me_.seen + 3600) { me_.seen = now; save(); }
        judge();
        if (job_.valid()) {
            if (job_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return was != on();
            settle(job_.get());
            return true;
        }
        if (send && signedIn() && now >= next_) {
            const bool old = now - me_.checked >= kRenew || now < me_.checked - kSlack || (!pass_.user.empty() && pass_.e - now < 2 * 86400) || (!on() && !me_.pass.empty());
            if (old) { next_ = now + kAgain; asked_ = false; check(false); asked_ = false; }
        }
        return was != on();
    }

private:
    enum class Kind : int { None, Code, Enter, Plan, Buy, Receipts, Erase, Logout };
    struct Me {
        std::string user, email, access, refresh, pass, verifier, asked;
        int64_t until = 0, seen = 0, checked = 0, ends = 0;
    };
    struct Out {
        Kind kind = Kind::None;
        News news = News::None;
        bool fresh = false, gone = false;  // a sessão mudou; acabou (tem de se entrar outra vez)
        Me me;
        bool planned = false, pro = false;  // a resposta do plano
        std::string pass, text;
        int64_t ends = 0;
        Checkout checkout;
        Reply reply;
        unsigned epoch = 0;
    };
    /** O que um pedido leva para o outro fio: uma cópia, para nunca se mexer no que o ecrã está a ler. */
    /** O ficheiro da sessão, partilhado com os pedidos: quem recebe uma sessão nova grava-a logo, mesmo noutro fio. */
    struct Disk { std::mutex m; unsigned epoch = 0; std::string path; };
    struct Ctx {
        Send send;
        std::string base, apikey, device, name;
        Me me;
        int64_t now = 0;
        std::shared_ptr<Disk> disk;
        unsigned epoch = 0;
        /** Grava a sessão que acabou de chegar. Se se saiu da conta entretanto, não a ressuscita. */
        void keep() const {
            if (!disk) return;
            std::lock_guard<std::mutex> g(disk->m);
            if (disk->epoch != epoch || disk->path.empty()) return;
            writeSession(disk->path, me);
        }
        Reply call(const std::string& url, const std::string& body, const std::string& bearer) const {
            Heads h{{"apikey", apikey}};
            if (!bearer.empty()) h.emplace_back("Authorization", "Bearer " + bearer);
            return send(url, &body, h);
        }
        /** Renova a sessão: 1 renovou; 0 não se chegou lá; -1 acabou. */
        int renew(Out* o) {
            const Reply r = call(base + "/auth/v1/token?grant_type=refresh_token", "{\"refresh_token\":\"" + me.refresh + "\"}", {});
            if (r.code == 200 && session(r, &me, now)) { o->fresh = true; keep(); return 1; }
            if (r.code == 400 || r.code == 401 || r.code == 403) { o->gone = true; o->news = News::Ended; return -1; }
            o->news = r.code == 0 ? News::NoNet : News::Later;
            return 0;
        }
        /** Chama a função do servidor com a sessão; renova-a se for preciso. */
        Reply fn(const std::string& body, Out* o) {
            if (me.until - now < 60 && renew(o) <= 0) return {};
            Reply r = call(base + "/functions/v1/conta", body, me.access);
            if (r.code == 401) {
                if (renew(o) <= 0) return {};
                r = call(base + "/functions/v1/conta", body, me.access);
                if (r.code == 401) { o->news = News::Later; return {}; }  // a sessão acabou de se renovar: um segundo "não" não é razão para a apagar
            }
            return r;
        }
    };

    static const std::string& none() { static const std::string s; return s; }
    /** Escreve a sessão num ficheiro novo, confirma-o no disco e só então troca: um corte a meio deixa a anterior inteira. */
    static void writeSession(const std::string& path, const Me& me) {
        const std::string part = path + ".novo";
        std::FILE* f = std::fopen(part.c_str(), "wb");
        if (!f) return;
        bool ok = true;
        const auto put = [&](const char* n, const std::string& v) { if (!v.empty() && plain(v)) ok = std::fprintf(f, "%s %s\n", n, v.c_str()) > 0 && ok; };
        put("user", me.user); put("email", me.email); put("access", me.access); put("refresh", me.refresh);
        put("until", std::to_string(static_cast<long long>(me.until)));
        ok = std::fflush(f) == 0 && ::fsync(::fileno(f)) == 0 && ok;
        if (std::fclose(f) == 0 && ok) std::rename(part.c_str(), path.c_str()); else std::remove(part.c_str());
    }
    const uint8_t* signer() const { return key ? key : defaults().key; }
    const std::string& here() const { return device.empty() ? defaults().device : device; }
    /** Só letras que não partem o ficheiro (uma linha "nome valor"). */
    static bool plain(const std::string& s) {
        if (s.size() > 4096) return false;
        for (const char c : s) if (static_cast<unsigned char>(c) <= ' ' || c == '"' || c == '\\' || static_cast<unsigned char>(c) >= 127) return false;
        return true;
    }
    static std::string param(const std::string& url, const char* name) {
        const std::string key = std::string(name) + "=";
        for (size_t at = url.find_first_of("?#"); at != std::string::npos; at = url.find_first_of("&#", at + 1)) {
            if (url.compare(at + 1, key.size(), key) == 0) { const size_t a = at + 1 + key.size(); return url.substr(a, url.find_first_of("&#", a) - a); }
        }
        return {};
    }
    /** Uma página da loja (https, polar.sh): só essas se abrem no navegador. */
    static bool shop(const std::string& url) {
        if (url.compare(0, 8, "https://") != 0) return false;
        std::string h = url.substr(8, url.find_first_of("/?#", 8) - 8);
        if (h.find('@') != std::string::npos || h.find(':') != std::string::npos) return false;
        for (char& c : h) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return h == "polar.sh" || (h.size() > 9 && h.compare(h.size() - 9, 9, ".polar.sh") == 0);
    }
    static bool session(const Reply& r, Me* m, int64_t now) {
        json::Value v;
        if (!json::Parser(r.body.data(), r.body.size()).parse(&v)) return false;
        const std::string a = v["access_token"].str(), f = v["refresh_token"].str(), id = v["user"]["id"].str(), e = v["user"]["email"].str();
        const int64_t in = v["expires_in"].index();
        if (a.empty() || f.empty() || id.empty() || !plain(a) || !plain(f) || !plain(id) || in <= 0) return false;
        m->access = a; m->refresh = f; m->user = id; m->until = now + std::min<int64_t>(in, 86400);
        std::string low;
        for (const char c : e) low += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        m->email = plain(low) ? low : std::string();
        return true;
    }
    static News lost(const Reply& r) { return r.code == 0 ? News::NoNet : News::Later; }
    static News answer(const Reply& r) {
        if (r.code == 0) return News::NoNet;
        if (r.code == 429) return News::Slow;
        if (r.code == 409) return News::Shared;
        return News::Later;
    }
    /** O pedido do plano; a autorização confere-se em settle(), no fio do ecrã. */
    static void plan(Ctx& c, Out* o, bool now) {
        const Reply r = c.fn("{\"do\":\"plano\",\"device\":\"" + c.device + "\",\"name\":\"" + c.name + "\",\"now\":" + (now ? "true" : "false") + "}", o);
        json::Value v;
        if (r.code == 200 && json::Parser(r.body.data(), r.body.size()).parse(&v) && v["pro"].kind == json::Value::Bool) {
            o->planned = true;
            o->pro = v["pro"].yes();
            o->pass = v["pass"].str();
            o->ends = when(v["ends"].str());
            return;
        }
        if (o->news == News::None) o->news = answer(r);
    }
    static void plan_(Ctx& c, Out* o) { plan(c, o, true); }

    template <class F> bool start(Kind k, F work) {
        if (working() || !send) { if (!working()) news_ = News::NoNet; return false; }
        asked_ = true;
        Ctx c{send, base, apikey, here(), nameSafe(), me_, clock(), disk_, epoch_};
        job_ = later([c, k, work, e = epoch_]() mutable { Out o = work(c); o.kind = k; o.me = c.me; o.epoch = e; return o; });
        return true;
    }
    std::string nameSafe() const {
        std::string s;
        for (const char c : name) if (std::isalnum(static_cast<unsigned char>(c)) || c == ' ' || c == '.' || c == '-' || c == '_') s += c;
        return s.substr(0, 60);
    }
    void forget() {
        const int64_t seen = me_.seen;  // o relógio mais adiantado que já se viu fica: sair e entrar não o atrasa
        me_ = {};
        me_.seen = seen;
        ++epoch_;
        {
            std::lock_guard<std::mutex> g(disk_->m);
            disk_->epoch = epoch_;
            if (!disk_->path.empty()) std::remove(disk_->path.c_str());
        }
        save();
        reread();
        judge();
    }
    void settle(Out o) {
        if (o.kind == Kind::Logout || o.epoch != epoch_) return;  // saiu-se entretanto: o que vinha já não conta
        const bool asked = std::exchange(asked_, false);
        if (o.gone || o.news == News::Gone) { const News n = o.news == News::Gone ? News::Gone : News::Ended; forget(); news_ = n; return; }
        if (o.fresh) { const int64_t seen = me_.seen; me_.user = o.me.user; me_.email = o.me.email; me_.access = o.me.access; me_.refresh = o.me.refresh; me_.until = o.me.until; me_.seen = seen; me_.asked.clear(); }
        if (o.kind == Kind::Code && o.news == News::Sent) me_.asked = o.text;
        if (o.kind == Kind::Receipts && !o.text.empty()) link_ = o.text;
        if (o.kind == Kind::Buy) checkout_ = o.checkout;
        News n = o.news;
        if (o.planned) {
            const bool was = on();
            me_.checked = clock();
            next_ = 0;
            Pass p;
            if (!o.pro) { me_.pass.clear(); me_.ends = 0; n = was ? News::Off : News::In; }
            else if (readPass(o.pass, signer(), &p) && p.device == here() && p.user == me_.user) {
                me_.pass = o.pass;
                me_.ends = o.ends;
                me_.seen = p.t;  // a hora do servidor: endireita um relógio que andou para a frente por engano
                n = News::On;
            } else n = News::Later;  // uma resposta que não vem assinada pelo servidor não muda nada
            if (n == News::On && was && !asked) n = News::None;
            if (n == News::In && !asked) n = News::None;
        }
        save();
        reread();
        judge();
        if (asked || n == News::Off || n == News::Ended || n == News::Shared) news_ = n;  // uma renovação que correu bem, ou sem rede, não se anuncia
        else if (o.planned && n == News::Later && on()) news_ = News::None;
    }
    /** Lê outra vez a autorização guardada (a assinatura confere-se uma vez, não em cada imagem). */
    void reread() {
        pass_ = {};
        Pass p;
        if (!me_.pass.empty() && readPass(me_.pass, signer(), &p)) pass_ = p;
    }
    void judge() {
        const int64_t now = clock();
        flag() = !pass_.user.empty() && signedIn() && pass_.user == me_.user && !here().empty() && pass_.device == here() && now < pass_.e &&
                 pass_.t <= now + kSlack && now + kSlack >= me_.seen;
    }
    void save() const {
        if (path_.empty()) return;
        const std::string part = path_ + ".novo";
        std::FILE* f = std::fopen(part.c_str(), "wb");
        if (!f) return;
        bool ok = true;
        const auto put = [&](const char* n, const std::string& v) { if (!v.empty() && plain(v)) ok = std::fprintf(f, "%s %s\n", n, v.c_str()) > 0 && ok; };
        put("user", me_.user); put("email", me_.email); put("access", me_.access); put("refresh", me_.refresh); put("pass", me_.pass);
        put("verifier", me_.verifier); put("asked", me_.asked);
        for (const auto& [n, v] : {std::pair<const char*, int64_t>{"until", me_.until}, {"seen", me_.seen}, {"checked", me_.checked}, {"ends", me_.ends}})
            if (v) put(n, std::to_string(static_cast<long long>(v)));
        if (std::fclose(f) == 0 && ok) std::rename(part.c_str(), path_.c_str()); else std::remove(part.c_str());
    }

    std::string path_;
    Me me_;
    Pass pass_;
    News news_ = News::None;
    Checkout checkout_;
    std::string link_;
    bool asked_ = false;   // foi a pessoa que pediu
    int64_t next_ = 0;
    unsigned epoch_ = 0;
    std::shared_ptr<Disk> disk_ = std::make_shared<Disk>();
    std::future<Out> job_;
};

}  // namespace studio::pro
