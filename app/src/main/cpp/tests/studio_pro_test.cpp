// A conta e o Pro, com um servidor a fingir (as autorizações vêm assinadas por uma chave só de testes, tests/seal_cases.py): criar conta e confirmar o
// email (código e link), entrar com email e senha e com o Google, recuperar a senha, renovar, ficar sem internet, sair, apagar. E os ataques do lado da app: o ficheiro mexido, a autorização copiada para outra
// instalação, assinada por outra chave ou feita à mão, de outra conta, acabada, vinda do futuro, o relógio atrasado depois de acabar, lixo no ficheiro.
#include <atomic>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>
#include <thread>
#include <unistd.h>
#include "seal_cases.hpp"
#include "studio_account.hpp"
using namespace studio;
using pro::News;
#define OK(x) do { if (!(x)) { std::printf("falhou na linha %d: %s\n", __LINE__, #x); return 1; } } while (0)

namespace {
const std::string kBase = "https://contas.teste";
/** O servidor a fingir: as contas do Supabase e a função "conta". */
struct Server {
    bool net = true;
    struct User { std::string password; bool confirmed = false; };
    std::map<std::string, User> users;          // as contas do servidor de contas
    std::map<std::string, std::pair<std::string, std::string>> codes;  // email → (para quê, código)
    std::map<std::string, std::pair<std::string, std::string>> links;  // o código de um link → (segredo pedido, email)
    bool confirm = true;                         // a confirmação do email ligada no servidor
    std::string lastPassword;                    // a senha que chegou no último pedido, já lida do JSON
    std::string access = "", refresh = "", challenge = "";
    std::string user = cases::kUser;
    int sessions = 0;
    std::string plan = "pro";  // "pro", "free", "409", "500", "401"
    std::string pass = cases::kPassGood;
    std::string checkoutUrl = "https://sandbox.polar.sh/checkout/polar_c_abc";
    bool refreshFails = false, alwaysNo = false;
    std::atomic<bool> slow{false};
    int refreshCode = 0;  // um erro que não é "não" (servidor em baixo)
    int calls = 0;
    std::string lastBody;
    bool keyless = false;
    bool refunded = false;  // a conta já foi reembolsada duas vezes

    std::string mailOf;  // de quem é a sessão que está aberta
    std::string sessionJson(const std::string& email) {
        ++sessions;
        mailOf = email;
        access = "A" + std::to_string(sessions);
        refresh = "R" + std::to_string(sessions);
        return "{\"access_token\":\"" + access + "\",\"refresh_token\":\"" + refresh + "\",\"expires_in\":3600,\"user\":{\"id\":\"" + user + "\",\"email\":\"" + email + "\"}}";
    }
    pro::Reply operator()(const std::string& url, const std::string* body, const pro::Heads& heads) {
        ++calls;
        pro::Reply r;
        if (!net) return r;
        std::string key, bearer;
        for (const auto& [n, v] : heads) { if (n == "apikey") key = v; if (n == "Authorization") bearer = v.substr(7); }
        if (key.empty()) { keyless = true; r.code = 401; return r; }
        const std::string b = body ? *body : "";
        lastBody = b;
        json::Value v;
        json::Parser(b.data(), b.size()).parse(&v);
        std::string method = body ? "POST" : "GET";
        for (const auto& [n, x] : heads) if (n == ":method") method = x;
        const std::string email = v["email"].str(), pw = v["password"].str();
        if (v["password"].kind == json::Value::Text) lastPassword = pw;
        const auto error = [&](int code, const char* name) { r.code = code; r.body = std::string("{\"code\":") + std::to_string(code) + ",\"error_code\":\"" + name + "\",\"msg\":\"x\"}"; return r; };
        if (url == kBase + "/auth/v1/signup?redirect_to=animationstudio%3A%2F%2Fentrar") {
            if (pw.size() < 6) return error(422, "weak_password");
            auto u = users.find(email);
            if (!confirm) {
                if (u != users.end()) return error(422, "user_already_exists");
                users[email] = {pw, true};
                r.code = 200; r.body = sessionJson(email); return r;
            }
            if (u == users.end() || !u->second.confirmed) { users[email] = {pw, false}; codes[email] = {"signup", "22223333"}; links["link-signup"] = {v["code_challenge"].str(), email}; }
            r.code = 200; r.body = "{\"id\":\"" + user + "\",\"email\":\"" + email + "\",\"confirmation_sent_at\":\"2026-12-31T00:00:00Z\"}"; return r;
        }
        if (url == kBase + "/auth/v1/token?grant_type=password") {
            const auto u = users.find(email);
            if (u == users.end() || u->second.password != pw) return error(400, "invalid_credentials");
            if (!u->second.confirmed) return error(400, "email_not_confirmed");
            r.code = 200; r.body = sessionJson(email); return r;
        }
        if (url == kBase + "/auth/v1/resend?redirect_to=animationstudio%3A%2F%2Fentrar") { codes[email] = {"signup", "33334444"}; r.code = 200; r.body = "{}"; return r; }
        if (url == kBase + "/auth/v1/recover?redirect_to=animationstudio%3A%2F%2Fentrar") {
            if (users.count(email)) { codes[email] = {"recovery", "44445555"}; links["link-recovery"] = {v["code_challenge"].str(), email}; }
            r.code = 200; r.body = "{}"; return r;  // nunca diz se a conta existe
        }
        if (url == kBase + "/auth/v1/verify") {
            const auto c = codes.find(email);
            if (c == codes.end() || c->second.first != v["type"].str() || c->second.second != v["token"].str()) return error(403, "otp_expired");
            codes.erase(c);
            users[email].confirmed = true;
            r.code = 200; r.body = sessionJson(email); return r;
        }
        if (url == kBase + "/auth/v1/user") {
            if (method != "PUT" || bearer != access) { r.code = 401; r.body = "{}"; return r; }
            if (pw.size() < 6) return error(422, "weak_password");
            if (users[mailOf].password == pw) return error(422, "same_password");
            users[mailOf].password = pw;
            r.code = 200; r.body = "{\"id\":\"" + user + "\"}"; return r;
        }
        if (url == kBase + "/auth/v1/token?grant_type=refresh_token") {
            while (slow) std::this_thread::sleep_for(std::chrono::milliseconds(1));
            if (refreshCode) { r.code = refreshCode; r.body = "{}"; return r; }
            if (refreshFails || v["refresh_token"].str() != refresh) { r.code = 400; r.body = "{}"; return r; }
            r.code = 200; r.body = sessionJson("pessoa@exemplo.com"); return r;
        }
        if (url == kBase + "/auth/v1/token?grant_type=pkce") {
            const std::string ver = v["code_verifier"].str(), code = v["auth_code"].str();
            const auto h = seal::sha256(reinterpret_cast<const uint8_t*>(ver.data()), ver.size());
            const std::string sum = seal::base64url(h.data(), h.size());
            if (const auto l = links.find(code); l != links.end()) {
                if (sum != l->second.first) return error(400, "bad_code_verifier");
                const std::string e = l->second.second;
                links.erase(l);
                users[e].confirmed = true;
                r.code = 200; r.body = sessionJson(e); return r;
            }
            if (code != "codigo-do-google" || sum != challenge) { r.code = 400; r.body = "{}"; return r; }
            r.code = 200; r.body = sessionJson("pessoa@gmail.com"); return r;
        }
        if (url == kBase + "/auth/v1/logout") { access.clear(); refresh.clear(); r.code = 204; return r; }
        if (url == kBase + "/functions/v1/conta") {
            if (alwaysNo || bearer.empty() || bearer != access) { r.code = 401; r.body = "{\"error\":\"entrar\"}"; return r; }
            const std::string what = v["do"].str();
            if (what == "plano") {
                if (v["device"].str().size() != 64) { r.code = 400; return r; }
                if (plan == "409") { r.code = 409; r.body = "{\"error\":\"partilhada\"}"; return r; }
                if (plan == "500") { r.code = 500; r.body = "{\"error\":\"servidor\"}"; return r; }
                r.code = 200;
                r.body = plan == "free" ? "{\"pro\":false,\"email\":\"x\"}" : "{\"pro\":true,\"kind\":\"mensal\",\"ends\":null,\"email\":\"x\",\"pass\":\"" + pass + "\"}";
                return r;
            }
            if (what == "comprar" && refunded) { r.code = 403; r.body = "{\"error\":\"reembolsos\"}"; return r; }
            if (what == "comprar") { r.code = 200; r.body = plan == "pro" && v["plan"].str() == "mensal" && pass == "ja" ? "{\"pro\":true}" : "{\"url\":\"" + checkoutUrl + "\",\"secret\":\"polar_c_abc\"}"; return r; }
            if (what == "recibos") { r.code = 200; r.body = "{\"url\":\"https://sandbox.polar.sh/amatch/portal?customer_session_token=x\"}"; return r; }
            if (what == "apagar") { access.clear(); refresh.clear(); r.code = 200; r.body = "{\"gone\":true}"; return r; }
            r.code = 400;
            return r;
        }
        r.code = 404;
        return r;
    }
};

int64_t clockNow = cases::kT0 + 3600;
Server server;

void make(pro::Account& a, const std::string& file, const char* phone = cases::kPhone) {
    a.send = [](const std::string& u, const std::string* b, const pro::Heads& h) { return server(u, b, h); };
    a.clock = [] { return clockNow; };
    a.device = phone;
    a.name = "Telemovel \"teste\"";
    a.key = cases::kTestKey;
    a.base = kBase;
    a.apikey = "chave-publica";
    a.open(file);
}
/** Espera pelo pedido e lê a novidade. */
News wait(pro::Account& a) {
    for (int i = 0; i < 4000 && a.pending(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    a.tick();
    News n = a.take();
    // ao entrar a sessão chega primeiro e o plano a seguir, noutro pedido: o que fica é o que o plano disser (se disser alguma coisa)
    for (int k = 0; k < 3 && a.settling(); ++k) {
        a.tick();
        for (int i = 0; i < 4000 && a.pending(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        a.tick();
        if (const News m = a.take(); m != News::None) n = m;
    }
    return n;
}
std::string read(const std::string& f) { std::ifstream in(f); std::stringstream s; s << in.rdbuf(); return s.str(); }
void write(const std::string& f, const std::string& s) { std::ofstream(f) << s; }
bool onWith(const std::string& file, const char* phone = cases::kPhone) { pro::Account b; make(b, file, phone); return pro::on(); }
// uma senha com tudo o que pode partir um pedido: aspas, barra, acentos
const std::string kPw = "Uma \"senha\" \\ com ção 1", kPw2 = "outra-senha-boa", kPw3 = "terceira senha";
const std::string kMail = "pessoa@exemplo.com";
/** Entra com email e senha. */
News signIn(pro::Account& b, const std::string& pw = kPw) { return b.signIn(kMail, pw) ? wait(b) : b.take(); }
}  // namespace

int main() {
    char dir[] = "/tmp/conta-XXXXXX";
    OK(::mkdtemp(dir));
    const std::string file = std::string(dir) + "/conta.txt";

    // ---------- criar conta, confirmar o email e entrar com a senha ----------
    pro::Account a;
    make(a, file);
    OK(!a.signedIn() && !pro::on());
    OK(!a.signUp("nao-e-email", kPw) && a.take() == News::BadEmail);
    OK(!a.signUp("a@b", kPw) && a.take() == News::BadEmail);
    OK(!a.signUp("x\"@y.com", kPw) && a.take() == News::BadEmail);
    OK(!a.signUp(kMail, "curta") && a.take() == News::Weak);  // menos de 8
    OK(!a.signUp(kMail, "ção-çã") && a.take() == News::Weak);  // 6 letras, mais bytes: contam-se as letras
    OK(!a.signIn(kMail, "") && a.take() == News::Denied);
    OK(a.signUp("  Pessoa@Exemplo.com ", kPw) && wait(a) == News::Sent && a.asked() == kMail && a.waiting() == "signup" && !a.signedIn());
    OK(server.lastPassword == kPw);  // a senha chegou inteira, com as aspas e a barra
    OK(!server.keyless);
    OK(read(file).find("senha") == std::string::npos && read(file).find("Uma") == std::string::npos);  // a senha nunca se guarda
    OK(signIn(a) == News::Unconfirmed && !a.signedIn() && a.waiting() == "signup");  // falta confirmar
    OK(a.resend() && wait(a) == News::Sent);
    OK(a.confirm("1111 1111") && wait(a) == News::Wrong && !a.signedIn());
    OK(!a.confirm("12") && a.take() == News::Wrong);
    OK(a.confirm("3333 4444") && wait(a) == News::On && a.signedIn() && pro::on() && a.kind() == "mensal" && a.email() == kMail);
    OK(server.lastBody.find("Telemovel teste") != std::string::npos);  // o nome vai limpo
    OK(a.asked().empty() && a.waiting().empty());
    // o ficheiro guarda a autorização: sem internet continua
    server.net = false;
    OK(onWith(file));
    OK(read(file).find("33334444") == std::string::npos && read(file).find("senha") == std::string::npos);  // nem o código nem a senha
    clockNow += 2 * 86400;  // passou o dia: tenta renovar, sem rede, e não diz nada
    OK(wait(a) == News::None && pro::on());
    clockNow = cases::kT0 + 14 * 86400 - 60;
    a.tick();
    OK(pro::on());
    clockNow = cases::kT0 + 14 * 86400;  // acabou: fecha-se
    a.tick();
    OK(!pro::on() && a.signedIn());
    // com internet outra vez renova-se sozinha
    server.net = true;
    server.pass = cases::kPassLife;
    clockNow = cases::kT0 + 14 * 86400 + 1000;
    for (int i = 0; i < 3 && !pro::on(); ++i) wait(a);
    OK(pro::on() && a.kind() == "vitalicio");

    // ---------- ataques: cada um num ficheiro feito à medida ----------
    server.net = false;
    const auto craft = [&](const std::string& pass, const std::string& user = cases::kUser, long long seen = 0) {
        std::remove((file + ".sessao").c_str());
        write(file, "user " + user + "\nemail pessoa@exemplo.com\naccess AX\nrefresh RX\npass " + pass + (seen ? "\nseen " + std::to_string(seen) : "") + "\n");
    };
    clockNow = cases::kT0 + 2 * 86400;
    craft(cases::kPassLife); OK(onWith(file));
    // 1. a autorização copiada para outra instalação
    OK(!onWith(file, cases::kOtherPhone));
    // 2. o texto da autorização mexido (outro prazo), com a assinatura antiga
    {
        const std::string p = cases::kPassLife;
        std::vector<uint8_t> body;
        OK(seal::unbase64(p.substr(0, p.find('.')), &body));
        std::string j(body.begin(), body.end());
        const size_t at = j.find("\"e\":");
        OK(at != std::string::npos);
        j.replace(at, j.find('}', at) - at, "\"e\":4102444800");
        craft(seal::base64url(reinterpret_cast<const uint8_t*>(j.data()), j.size()) + p.substr(p.find('.')));
        OK(!onWith(file));
    }
    // 3. a assinatura mudada numa letra
    for (const size_t at : {size_t(0), size_t(10), size_t(40), size_t(85)}) {
        std::string p = cases::kPassLife;
        char& c = p[p.find('.') + 1 + at];
        c = c == 'A' ? 'B' : 'A';
        craft(p);
        OK(!onWith(file));
    }
    // 4. assinada por outra chave (por quem não é o servidor)
    craft(cases::kPassOtherKey); OK(!onWith(file));
    // 5. de outra instalação, de versão desconhecida, acabada, vinda do futuro (relógio atrasado mais de um dia)
    craft(cases::kPassOtherPhone); OK(!onWith(file));
    craft(cases::kPassVersion); OK(!onWith(file));
    craft(cases::kPassOld); OK(!onWith(file));
    clockNow = cases::kT0 + 3600;
    craft(cases::kPassFuture); OK(!onWith(file));
    clockNow = cases::kT0 + 2 * 86400;
    // 6. de outra conta
    craft(cases::kPassLife, "00000000-0000-0000-0000-000000000000"); OK(!onWith(file));
    // 7. sem sessão (só a autorização), ou lixo no lugar dela
    std::remove((file + ".sessao").c_str());
    write(file, std::string("user ") + cases::kUser + "\npass " + cases::kPassLife + "\n"); OK(!onWith(file));
    for (const std::string& junk : {std::string("."), std::string(".."), std::string("a.b.c"), std::string(5000, 'A') + "." + std::string(86, 'A'), std::string("e30.") + std::string(86, '_')}) {
        craft(junk); OK(!onWith(file));
    }
    // 8. um ficheiro estragado não deixa a app em baixo
    std::remove((file + ".sessao").c_str());
    write(file, std::string(100000, 'x') + "\npass \"\n" + std::string("\0\0\0", 3) + "\nuser\n");
    OK(!onWith(file));
    craft(cases::kPassLife); OK(onWith(file));
    // 9. o relógio atrasado depois de acabar não volta a abrir
    clockNow = cases::kT0 + 30 * 86400;
    {
        pro::Account b;
        make(b, file);
        b.tick();
        OK(!pro::on());
        clockNow = cases::kT0 + 3 * 86400;  // dentro do prazo outra vez, mas o relógio já esteve no dia 30
        b.tick();
        OK(!pro::on());
        OK(!onWith(file));  // e isso ficou no ficheiro
        for (int i = 0; i < 4000 && b.pending(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));  // um pedido que ficou a meio não vem baralhar o seguinte
    }
    // um relógio que andou para a frente por engano endireita-se com a hora do servidor
    server.net = true;
    server.access = "AX";
    server.refresh = "RX";
    server.pass = cases::kPassFuture;  // dada no dia 5
    clockNow = cases::kT0 + 5 * 86400 + 60;
    {
        pro::Account b;
        make(b, file);
        OK(!pro::on());
        for (int i = 0; i < 3 && !pro::on(); ++i) wait(b);
        OK(pro::on());
    }
    // 10. o servidor responde com uma autorização falsa (alguém no meio): não se guarda
    {
        pro::Account b;
        make(b, file);
        OK(pro::on());
        server.pass = cases::kPassOtherKey;
        OK(b.check(true) && wait(b) == News::Later && pro::on());
        server.pass = cases::kPassOtherPhone;
        OK(b.check(true) && wait(b) == News::Later && pro::on());
        OK(read(file).find(cases::kPassFuture) != std::string::npos);
    }

    // ---------- o servidor ----------
    clockNow = cases::kT0 + 5 * 86400 + 120;
    {
        pro::Account b;
        make(b, file);
        OK(pro::on());
        server.plan = "500";
        OK(b.check(true) && wait(b) == News::Later && pro::on());  // um erro não tira o Pro
        server.plan = "409";
        OK(b.check(true) && wait(b) == News::Shared);
        server.plan = "free";  // cancelou e acabou
        OK(b.check(true) && wait(b) == News::Off && !pro::on() && b.signedIn());
        OK(read(file).find("pass ") == std::string::npos);
        server.plan = "pro";
        server.pass = cases::kPassFuture;
        // a sessão do servidor acabou (401): renova-se e repete-se, sem a pessoa dar por isso
        server.access = "outra";
        OK(b.check(true) && wait(b) == News::On && pro::on());
        // a renovação também já não vale: tem de se entrar outra vez
        server.access = "outra";
        server.refreshFails = true;
        OK(b.check(true) && wait(b) == News::Ended && !pro::on() && !b.signedIn());
        server.refreshFails = false;
    }

    // ---------- entrar com o Google ----------
    {
        pro::Account b;
        make(b, file);
        OK(!b.signedIn());
        OK(!b.back("animationstudio://entrar?code=codigo-do-google"));  // ninguém pediu: não se aceita
        const std::string link = b.google();
        OK(link.compare(0, kBase.size(), kBase) == 0 && link.find("provider=google") != std::string::npos && link.find("code_challenge_method=s256") != std::string::npos);
        const size_t at = link.find("code_challenge=") + 15;
        server.challenge = link.substr(at, link.find('&', at) - at);
        OK(read(file).find("key google:") != std::string::npos);  // sobrevive a fechar a app enquanto se escolhe a conta
        pro::Account c;
        make(c, file);
        OK(!c.back("https://outro.sitio/entrar?code=codigo-do-google"));
        OK(!c.back("animationstudio://entrar?code=co\"digo"));
        OK(c.back("animationstudio://entrar?code=codigo-do-google") && wait(c) == News::On && pro::on() && c.email() == "pessoa@gmail.com");
        OK(!c.back("animationstudio://entrar?code=codigo-do-google"));  // só uma vez
        // a pessoa desistiu no Google
        c.signOut();
        OK(c.take() == News::Out && !pro::on() && !c.signedIn());
        wait(c);
        OK(!c.google().empty() && !c.back("animationstudio://entrar?error=access_denied") && c.take() == News::Google);
        // um código de outra pessoa (com outro segredo) não entra
        c.google();
        OK(c.back("animationstudio://entrar?code=codigo-de-outro") && wait(c) == News::Google && !c.signedIn());
    }

    // ---------- comprar, recibos, sair e apagar ----------
    {
        pro::Account b;
        make(b, file);
        OK(signIn(b, "errada-123") == News::Denied && !b.signedIn());
        OK(signIn(b) == News::On);
        OK(!b.buy("vitalicio", "pt-PT", true));  // a compra única já não se vende
        OK(b.buy("anual", "pt-PT", true) && wait(b) == News::None);
        pro::Account::Checkout k = b.takeCheckout();
        OK(k.url == server.checkoutUrl && k.secret == "polar_c_abc" && !k.already);
        server.checkoutUrl = "https://polar.sh.ladrao.com/checkout/x";  // uma página que não é da loja não se abre
        OK(b.buy("anual", "pt-PT", true) && wait(b) == News::Later && b.takeCheckout().url.empty());
        server.checkoutUrl = "http://sandbox.polar.sh/checkout/x";
        OK(b.buy("anual", "pt-PT", true) && wait(b) == News::Later && b.takeCheckout().url.empty());
        server.refunded = true;  // dois reembolsos: a loja já não vende a esta conta, e diz-se porquê
        OK(b.buy("anual", "pt-PT", true) && wait(b) == News::Refunded && b.takeCheckout().url.empty() && b.signedIn());
        server.refunded = false;
        OK(b.receipts() && wait(b) == News::None && b.takeLink().find("https://sandbox.polar.sh/") == 0);
        OK(b.erase() && wait(b) == News::Gone && !pro::on() && !b.signedIn());
        OK(read(file).find("refresh") == std::string::npos);
        OK(!b.check());
    }
    // ---------- a sessão é para sempre ----------
    server.net = true;
    server.plan = "pro";
    server.pass = cases::kPassFuture;
    clockNow = cases::kT0 + 5 * 86400 + 600;
    {
        pro::Account b;
        make(b, file);
        server.users[kMail] = {kPw, true};  // a conta foi apagada acima: volta a existir
        OK(signIn(b) == News::On);
    }
    // fechar a app, reiniciar o telemóvel, atualizar o APK: o mesmo ficheiro, a mesma conta, sem entrar outra vez
    for (int i = 0; i < 3; ++i) { pro::Account b; make(b, file); OK(b.signedIn() && pro::on()); }
    // a renovação foi cortada a meio: o servidor já deu a sessão nova, mas a app fechou-se antes de a usar. A nova já está no disco.
    {
        pro::Account b;
        make(b, file);
        server.access = "velha";  // obriga a renovar
        OK(b.check(true));
        for (int i = 0; i < 4000 && b.pending(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        // sem tick(): a app fechou-se aqui
    }
    {
        pro::Account b;
        make(b, file);
        OK(b.signedIn());
        OK(read(file + ".sessao").find("refresh " + server.refresh) != std::string::npos);  // a que o servidor deu por último
        server.access = "velha";
        OK(b.check(true) && wait(b) == News::On && b.signedIn());  // e renova-se com ela
    }
    // sem internet, ou com o servidor em baixo, ao renovar: a sessão fica
    for (const int how : {0, 500, 502, 429}) {
        pro::Account b;
        make(b, file);
        server.access = "velha";
        server.net = how != 0;
        server.refreshCode = how;
        b.check(true);
        wait(b);
        OK(b.signedIn());
        pro::Account c;
        make(c, file);
        OK(c.signedIn());
        server.refreshCode = 0;
        server.net = true;
    }
    // a função diz "entrar" duas vezes seguidas (já com a sessão renovada): não se apaga a sessão por isso
    {
        pro::Account b;
        make(b, file);
        server.alwaysNo = true;
        OK(b.check(true) && wait(b) == News::Later && b.signedIn());
        server.alwaysNo = false;
    }
    // meses sem abrir a app e sem internet: o Pro acaba com o prazo, mas a sessão não; com internet volta tudo sozinho
    {
        server.net = false;
        clockNow = cases::kT0 + 200 * 86400;
        pro::Account b;
        make(b, file);
        b.tick();
        OK(!pro::on() && b.signedIn());
        wait(b);
        OK(b.signedIn());
        server.net = true;
        server.pass = cases::kPassTests;  // dada em 2023, até 2100
        clockNow = cases::kT0 + 200 * 86400 + 2 * pro::Account::kAgain;
        for (int i = 0; i < 3 && !pro::on(); ++i) wait(b);
        OK(pro::on() && b.signedIn());
        // e abrir o ecrã do Pro pergunta ao servidor sem dizer nada
        const int calls = server.calls;
        OK(b.look() && wait(b) == News::None && server.calls > calls);
    }
    // sair a meio de uma renovação: a sessão que chega depois não ressuscita
    {
        pro::Account b;
        make(b, file);
        server.access = "velha";
        server.slow = true;
        OK(b.check(true));
        b.signOut();
        server.slow = false;
        for (int i = 0; i < 4000 && b.pending(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        b.tick();
        OK(!b.signedIn());
        pro::Account c;
        make(c, file);
        OK(!c.signedIn() && !pro::on());
    }
    // a sessão recusada pelo próprio servidor (saiu noutro sítio, conta apagada): só aí se pede para entrar outra vez
    {
        pro::Account b;
        make(b, file);
        OK(signIn(b) == News::On);
        server.access = "velha";
        server.refreshFails = true;
        OK(b.check(true) && wait(b) == News::Ended && !b.signedIn());
        server.refreshFails = false;
        pro::Account c;
        make(c, file);
        OK(!c.signedIn());
    }
    // sem internet nada se pode pedir, e diz-se porquê
    server.net = false;
    {
        pro::Account b;
        make(b, file);
        OK(signIn(b) == News::NoNet);
        OK(b.forgot(kMail) ? wait(b) == News::NoNet : b.take() == News::NoNet);
    }
    server.net = true;

    // ---------- esqueceu-se da senha: o código do email ----------
    clockNow = cases::kT0 + 200 * 86400 + 3 * pro::Account::kAgain;
    server.pass = cases::kPassTests;
    {
        pro::Account b;
        make(b, file);
        OK(b.forgot("Pessoa@exemplo.com") && wait(b) == News::Sent && b.asked() == kMail && b.waiting() == "recovery");
        OK(!b.reset("44445555", "curta") && b.take() == News::Weak);
        OK(b.reset("0000 0000", kPw2) && wait(b) == News::Wrong && !b.signedIn());
        OK(b.reset("4444 5555", kPw) && wait(b) == News::Same && b.signedIn() && b.recovering());  // a mesma de antes: entrou, e escolhe outra
        OK(b.setPassword(kPw2) && wait(b) == News::Changed && !b.recovering() && pro::on());
        OK(server.users[kMail].password == kPw2 && read(file).find(kPw2) == std::string::npos);
        b.signOut();
        wait(b);
        OK(signIn(b) == News::Denied && signIn(b, kPw2) == News::On);
        // uma conta que não existe: a resposta é a mesma (não se diz quem tem conta)
        OK(b.forgot("ninguem@exemplo.com") && wait(b) == News::Sent);
    }
    // ---------- esqueceu-se da senha: o link do email, aberto depois de fechar a app ----------
    {
        pro::Account b;
        make(b, file);
        b.signOut();
        wait(b);
        OK(b.forgot(kMail) && wait(b) == News::Sent);
        OK(b.signUp("nova@exemplo.com", kPw) && wait(b) == News::Sent);  // entretanto pediu outro link: os dois valem
        pro::Account c;
        make(c, file);
        OK(c.back("animationstudio://entrar?code=link-recovery") && wait(c) == News::Recover && c.signedIn() && c.recovering() && c.email() == kMail);
        pro::Account d;  // fechou-se a app antes de escolher: continua por escolher
        make(d, file);
        OK(d.recovering());
        OK(!d.setPassword("curta") && d.take() == News::Weak);
        OK(d.setPassword(kPw3) && wait(d) == News::Changed && !d.recovering());
        OK(server.users[kMail].password == kPw3);
        // um link de outro pedido (sem o segredo que ficou aqui) não entra
        d.signOut();
        wait(d);
        server.links["link-de-outro"] = {"outro-segredo", kMail};
        d.forgot(kMail);
        wait(d);
        OK(d.back("animationstudio://entrar?code=link-de-outro") && wait(d) == News::Link && !d.signedIn());
        // um link que já passou do prazo, ou que traz a sessão feita (qualquer página o podia fazer): não se entra
        OK(!d.back("animationstudio://entrar?error=access_denied&error_code=otp_expired") && d.take() == News::Link);
        OK(!d.back("animationstudio://entrar#access_token=" + server.access + "&refresh_token=x&type=recovery") && !d.signedIn());
        d.take();
        // o link de confirmação aberto noutro sítio: a conta ficou confirmada; entra-se com a senha
        OK(!d.back("animationstudio://entrar#access_token=x&refresh_token=y&type=signup") && d.take() == News::Confirmed && !d.signedIn());
    }
    // ---------- criar conta: o link do email ----------
    {
        server.users.erase("outra@exemplo.com");
        pro::Account b;
        make(b, file);
        OK(b.signUp("outra@exemplo.com", kPw) && wait(b) == News::Sent);
        OK(b.back("animationstudio://entrar?code=link-signup") && wait(b) == News::On && b.signedIn() && b.email() == "outra@exemplo.com");
        OK(server.users["outra@exemplo.com"].confirmed);
        // sem a confirmação ligada no servidor entra logo; e um email que já tem conta diz-se
        b.signOut();
        wait(b);
        server.confirm = false;
        OK(b.signUp("sem-confirmar@exemplo.com", kPw) && wait(b) == News::On && b.signedIn());
        b.signOut();
        wait(b);
        OK(b.signUp(kMail, kPw) && wait(b) == News::Taken && !b.signedIn());
        server.confirm = true;
    }
    // entrar não espera pelo plano: a sessão mostra-se logo que é válida, e o plano pergunta-se a seguir; com a função da conta em baixo
    // entra-se na mesma, e a foto ou o plano a correr por trás não fazem falhar o que a pessoa pede
    {
        pro::Account b;
        make(b, file + ".depressa");
        server.plan = "500";
        OK(b.signIn("sem-confirmar@exemplo.com", kPw));  // uma conta de cima, já confirmada
        for (int i = 0; i < 4000 && b.pending(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        b.tick();
        OK(b.take() == News::In && b.signedIn() && b.settling() && !pro::on());  // já entrou, antes de o plano chegar
        b.tick();  // o plano começa, de fundo
        OK(b.settling() && b.working() && !b.busy());
        OK(b.check(true));  // o que a pessoa pede espera por ele em vez de falhar
        for (int k = 0; k < 4 && b.working(); ++k) { for (int i = 0; i < 4000 && b.pending(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1)); b.tick(); }
        OK(b.signedIn() && !b.settling() && !pro::on());  // o plano não veio: continua dentro
        server.plan = "pro";
        OK(b.check(true) && wait(b) == News::On && pro::on());
        b.signOut();
        wait(b);
    }
    std::printf("conta: tudo certo\n");
    return 0;
}
