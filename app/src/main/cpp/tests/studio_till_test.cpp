// O Pro de ponta a ponta com um servidor, uma loja e um navegador a fingir: criar conta e confirmar o email, entrar com a senha ou com o Google,
// esquecer a senha (pelo código e pelo link do email), escolher, pagar, ficar com o Pro na conta; os recibos, sair, apagar a conta; e o que pode correr mal (sem internet, página que não é da loja, fechar a meio).
// Nenhum ecrã tem chaves para escrever nem fala de onde a app está instalada. [letras] [pasta das imagens]
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <map>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "ffmpeg_clip.hpp"
#include "seal_cases.hpp"
#include "../studio_home.hpp"

using namespace studio;
using counter::Act;
using counter::Counter;
using Stage = Counter::Stage;

namespace {
int bad = 0;
#define OK(c) do { if (!(c)) { std::printf("FALHOU linha %d: %s\n", __LINE__, #c); ++bad; } } while (0)
const std::string kBase = "https://contas.teste";
const std::string kCheckout = "https://sandbox.polar.sh/checkout/polar_c_segredo?theme=dark";

/** O servidor das contas e a loja, ao mesmo tempo. */
struct Server {
    std::mutex m;
    bool net = true, pro = false, broken = false, refunded = false;
    std::string status = "open", to = kCheckout, access, refresh, challenge, lastBuy, mail;
    std::map<std::string, std::string> passwords, codes, links;  // email → senha; email → código; link → email
    std::set<std::string> confirmed;
    int sessions = 0, looks = 0;
    std::map<std::string, std::string> meta;  // user_metadata (nome, foto, picture)
    std::string face;                          // perfis/<id>/foto.jpg
    int faceGets = 0, googleGets = 0;
    std::string data() const {
        std::string o = "{";
        for (const auto& [k, v] : meta) o += std::string(o.size() > 1 ? "," : "") + "\"" + k + "\":" + pro::quoted(v);
        return o + "}";
    }
    std::string session(const std::string& email) {
        ++sessions;
        mail = email;
        access = "A" + std::to_string(sessions); refresh = "R" + std::to_string(sessions);
        return "{\"access_token\":\"" + access + "\",\"refresh_token\":\"" + refresh + "\",\"expires_in\":3600,\"user\":{\"id\":\"" + cases::kUser + "\",\"email\":\"" + email + "\",\"user_metadata\":" + data() + "}}";
    }
    pro::Reply operator()(const std::string& url, const std::string* body, const pro::Heads& heads) {
        std::lock_guard<std::mutex> g(m);
        if (!net) return {};
        if (broken) return {500, "{}", ""};
        std::string bearer;
        for (const auto& [n, v] : heads) if (n == "Authorization") bearer = v.substr(7);
        json::Value v;
        if (body) json::Parser(body->data(), body->size()).parse(&v);
        if (url.find("/v1/checkouts/client/polar_c_segredo") != std::string::npos) { ++looks; return {200, "{\"status\":\"" + status + "\"}", ""}; }
        const std::string e = v["email"].str(), pw = v["password"].str();
        const std::string back = "?redirect_to=animationstudio%3A%2F%2Fentrar";
        if (url == kBase + "/auth/v1/signup" + back) {
            if (confirmed.count(e)) return {200, "{\"id\":\"x\"}", ""};
            passwords[e] = pw; codes[e] = "22223333"; links["link-signup"] = e;
            return {200, "{\"id\":\"x\",\"email\":\"" + e + "\"}", ""};
        }
        if (url == kBase + "/auth/v1/resend" + back) { codes[e] = "33334444"; return {200, "{}", ""}; }
        if (url == kBase + "/auth/v1/recover" + back) { if (passwords.count(e)) { codes[e] = "44445555"; links["link-recovery"] = e; } return {200, "{}", ""}; }
        if (url == kBase + "/auth/v1/token?grant_type=password") {
            if (!passwords.count(e) || passwords[e] != pw) return {400, "{\"error_code\":\"invalid_credentials\"}", ""};
            if (!confirmed.count(e)) return {400, "{\"error_code\":\"email_not_confirmed\"}", ""};
            return {200, session(e), ""};
        }
        if (url == kBase + "/auth/v1/verify") {
            if (!codes.count(e) || v["token"].str() != codes[e]) return {403, "{\"error_code\":\"otp_expired\"}", ""};
            codes.erase(e); confirmed.insert(e);
            return {200, session(e), ""};
        }
        std::string method = body ? "POST" : "GET", type;
        for (const auto& [n, x] : heads) { if (n == ":method") method = x; if (n == "Content-Type") type = x; }
        // a foto do perfil, como o balde "perfis": só a própria pessoa, só JPEG, até 256 KB
        const std::string mine = std::string(cases::kUser) + "/foto.jpg";
        if (url == kBase + "/storage/v1/object/perfis/" + mine && method == "POST") {
            if (bearer != access) return {400, "{\"statusCode\":\"403\"}", ""};
            if (type != "image/jpeg") return {415, "{}", ""};
            if (body->size() > 262144) return {413, "{}", ""};
            face = *body;
            return {200, "{\"Key\":\"perfis/" + mine + "\"}", ""};
        }
        if (url == kBase + "/storage/v1/object/authenticated/perfis/" + mine) { ++faceGets; if (bearer != access || face.empty()) return {400, "{}", ""}; return {200, face, ""}; }
        if (url == kBase + "/storage/v1/object/perfis" && method == "DELETE") { if (bearer != access) return {400, "{}", ""}; face.clear(); return {200, "[]", ""}; }
        if (url.rfind("https://lh3.googleusercontent.com/", 0) == 0) { ++googleGets; return {200, std::string("\xFF\xD8google"), ""}; }
        if (url == kBase + "/auth/v1/user" && body && v["data"].kind == json::Value::Object) {
            if (method != "PUT" || bearer != access) return {401, "{}", ""};
            for (const char* k : {"nome", "foto"}) if (const std::string x = v["data"][k].str(); !x.empty()) meta[k] = x;
            return {200, "{\"id\":\"" + std::string(cases::kUser) + "\",\"user_metadata\":" + data() + "}", ""};
        }
        if (url == kBase + "/auth/v1/user") {
            bool put = false;
            for (const auto& [n, x] : heads) if (n == ":method" && x == "PUT") put = true;
            if (!put || bearer != access) return {401, "{}", ""};
            if (passwords[mail] == pw) return {422, "{\"error_code\":\"same_password\"}", ""};
            passwords[mail] = pw;
            return {200, "{}", ""};
        }
        if (url == kBase + "/auth/v1/token?grant_type=refresh_token") { if (v["refresh_token"].str() != refresh) return {400, "{}", ""}; return {200, session("pessoa@exemplo.com"), ""}; }
        if (url == kBase + "/auth/v1/token?grant_type=pkce") {
            const std::string ver = v["code_verifier"].str();
            if (const auto l = links.find(v["auth_code"].str()); l != links.end()) { const std::string who = l->second; links.erase(l); confirmed.insert(who); return {200, session(who), ""}; }
            const auto h = seal::sha256(reinterpret_cast<const uint8_t*>(ver.data()), ver.size());
            if (seal::base64url(h.data(), h.size()) != challenge) return {400, "{}", ""};
            return {200, session("pessoa@gmail.com"), ""};
        }
        if (url == kBase + "/auth/v1/logout") { access.clear(); return {204, "", ""}; }
        if (url != kBase + "/functions/v1/conta") return {404, "{}", ""};
        if (bearer.empty() || bearer != access) return {401, "{\"error\":\"entrar\"}", ""};
        const std::string what = v["do"].str();
        if (what == "plano") return {200, pro ? "{\"pro\":true,\"kind\":\"vitalicio\",\"ends\":null,\"pass\":\"" + std::string(cases::kPassTests) + "\"}" : "{\"pro\":false}", ""};
        if (what == "comprar" && refunded) return {403, "{\"error\":\"reembolsos\"}", ""};
        if (what == "comprar") { lastBuy = *body; return {200, "{\"url\":\"" + to + "\",\"secret\":\"polar_c_segredo\"}", ""}; }
        if (what == "recibos") return {200, "{\"url\":\"https://sandbox.polar.sh/amatch/portal?customer_session_token=x\"}", ""};
        if (what == "apagar") { access.clear(); refresh.clear(); pro = false; passwords.erase(mail); confirmed.erase(mail); return {200, "{\"gone\":true}", ""}; }
        return {400, "{}", ""};
    }
};
struct Glass : counter::Browser {
    View v;
    ui::Box at;
    int opened = 0, backs = 0;
    bool upright = false;
    void open(const std::string& url, const ui::Box& b, uint32_t, bool up) override { v = {}; v.on = true; v.url = url; at = b; upright = up; ++opened; }
    void place(const ui::Box& b) override { at = b; }
    void shut() override { v = {}; }
    void back() override { ++backs; v.behind = false; }
    void reload() override {}
    View look() override { return v; }
};
std::string shots;
int64_t t = 1000;
const std::string kPw = "uma senha boa", kPw2 = "outra senha boa", kPw3 = "a terceira senha";
void ppm(home::Home& h, int w, int tall, const char* name) {
    if (shots.empty()) return;
    std::vector<uint8_t> px(static_cast<size_t>(w) * tall * 4);
    h.draw(px.data(), w * 4);
    std::ofstream f(shots + name + ".ppm", std::ios::binary);
    f << "P6\n" << w << " " << tall << "\n255\n";
    for (size_t i = 0; i < px.size(); i += 4) f.write(reinterpret_cast<const char*>(&px[i]), 3);
}
}  // namespace

int main(int argc, char** argv) {
    ffclip::fromEnvironment();
    char dir[] = "/tmp/till-XXXXXX";
    OK(::mkdtemp(dir));
    const std::string root = dir;
    if (argc > 2) shots = std::string(argv[2]) + "/";

    OK(pro::hostOf("https://Sandbox.Polar.sh/checkout?x") == "sandbox.polar.sh" && pro::hostOf("https://polar.sh") == "polar.sh" && pro::hostOf("http://polar.sh/").empty() && pro::hostOf("").empty());
    OK(pro::hostOf("https://polar.sh:443/a") == "polar.sh" && pro::hostOf("https://polar.sh@mau.com/").empty());
    OK(pro::ours("sandbox-pay.paddle.io") && pro::ours("paddle.com") && !pro::ours("xpaddle.io") && !pro::ours("paddle.io.mau.com"));
    OK(pro::ours("polar.sh") && pro::ours("sandbox.polar.sh") && !pro::ours("notpolar.sh") && !pro::ours("polar.sh.mau.com") && !pro::ours(""));
    {   // nada sobre onde a app está instalada, nem chaves para escrever (o dono: "ficam muito medíocres")
        std::ifstream in("studio_counter.hpp");
        std::stringstream all;
        all << in.rdbuf();
        const std::string s = all.str();
        OK(!s.empty() && s.find("aparelho") == std::string::npos && s.find("neste telemóvel") == std::string::npos && s.find("chave\"") == std::string::npos && s.find("ASPRO") == std::string::npos);
    }

    const int W = 1640, H = 720;
    font::Font f;
    f.load(argc > 1 ? argv[1] : "/system/fonts/Roboto-Regular.ttf");
    shelf::Shelf shelf(root + "/projetos");
    home::Home h(shelf, f);
    Server s;
    Glass glass;
    pro::Account k;
    k.send = [&s](const std::string& u, const std::string* b, const pro::Heads& hd) { return s(u, b, hd); };
    k.device = cases::kPhone;
    k.key = cases::kTestKey;
    k.base = kBase;
    k.open(root + "/conta.txt");
    h.density = 2.f;
    Counter& c = h.pro();
    c.account = &k;
    c.till.get = [&s](const std::string& u) { return s(u, nullptr, {}); };
    c.browser = &glass;
    bool pasted = false;
    c.paste = [&] { pasted = true; };
    std::string outside;
    c.outside = [&](const std::string& u) { outside = u; };
    h.layout(W, H);

    const auto run = [&](int64_t ms) {  // como em studio_desk.hpp
        for (const int64_t end = t + ms; t < end;) {
            t += 100;
            k.tick();
            if (const pro::News n = k.take(); n != pro::News::None) h.told(n, t);
            h.tick(t);
            for (int i = 0; i < 20000 && (k.pending() || c.till.pending()); ++i) std::this_thread::sleep_for(std::chrono::microseconds(100));
        }
    };
    const auto tap = [&](Act a, int i = 0) {
        const ui::Box z = c.boxOf(a, i);
        if (z.w <= 0) return false;
        h.touch(app::Down, 1, z.x + z.w * 0.5f, z.y + z.h * 0.5f, t);
        h.touch(app::Up, 1, z.x + z.w * 0.5f, z.y + z.h * 0.5f, t += 30);
        return true;
    };
    // a Conta, nas Definições: entrar, sair e apagar a conta vivem lá (pedido do dono em 01/01/2027)
    const auto option = [&](settings::Btn b, int i = 0) {
        const ui::Box z = h.options().boxOf(b, i);
        if (h.page() != home::Page::Settings || z.w <= 0) return false;
        h.touch(app::Down, 1, z.x + z.w * 0.5f, z.y + z.h * 0.5f, t);
        h.touch(app::Up, 1, z.x + z.w * 0.5f, z.y + z.h * 0.5f, t += 30);
        return true;
    };
    const auto toAccount = [&] {
        for (int i = 0; i < 6 && h.page() != home::Page::Projects; ++i) h.back();
        const ui::Box z = h.boxOf(home::Btn::Settings);
        h.touch(app::Down, 1, z.x + z.w * 0.5f, z.y + z.h * 0.5f, t);
        h.touch(app::Up, 1, z.x + z.w * 0.5f, z.y + z.h * 0.5f, t += 30);
        return option(settings::Btn::Part, static_cast<int>(settings::Part::Account));
    };
    // segurar até encher (apagar a conta): a meio pode desenhar-se o botão a encher
    const auto hold = [&](settings::Btn b, int ms, const char* shot) {
        const ui::Box z = h.options().boxOf(b);
        if (z.w <= 0) return false;
        h.touch(app::Down, 1, z.x + z.w * 0.5f, z.y + z.h * 0.5f, t);
        run(ms / 2);
        if (shot) ppm(h, W, H, shot);
        run(ms - ms / 2);
        h.touch(app::Up, 1, z.x + z.w * 0.5f, z.y + z.h * 0.5f, t += 30);
        return true;
    };
    const auto enter = [&] { const ui::Box z = h.boxOf(home::Btn::Pro); h.touch(app::Down, 1, z.x + 9, z.y + 9, t); h.touch(app::Up, 1, z.x + 9, z.y + 9, t += 30); };
    const auto apart = [&](int w, int tall) {  // nada fora do ecrã nem por cima de outra coisa
        const std::vector<counter::Zone> z = c.zones();
        for (size_t i = 0; i < z.size(); ++i) {
            const ui::Box& a = z[i].box;
            if (a.x < 0 || a.y < 0 || a.x + a.w > w + 0.5f || a.y + a.h > tall + 0.5f) { std::printf("fora: %d\n", static_cast<int>(z[i].hit.a)); return false; }
            for (size_t j = i + 1; j < z.size(); ++j)
                if (z[j].hit.a != Act::Clear && z[j].hit.a != Act::Reveal && a.x < z[j].box.x + z[j].box.w && z[j].box.x < a.x + a.w && a.y < z[j].box.y + z[j].box.h && z[j].box.y < a.y + a.h) {
                    std::printf("por cima: %d e %d\n", static_cast<int>(z[i].hit.a), static_cast<int>(z[j].hit.a));
                    return false;
                }
        }
        return true;
    };
    const auto type = [&](Act field, const std::string& text) {
        if (!tap(field) || !h.typing()) return false;
        h.typing()->clear();
        h.typing()->receive(text, text.size(), false);
        h.endTyping();
        return !h.typing();
    };

    enter();
    OK(h.page() == home::Page::Pro && c.stage() == Stage::Offer && c.plan() == 0 && apart(W, H));
    OK(c.boxOf(Act::Login).w <= 0 && c.boxOf(Act::SignOut).w <= 0);  // a conta já não está no Pro: lá só os preços e a compra
    run(700);
    ppm(h, W, H, "till_oferta");
    // a montra: anda sozinha, e um toque num frame mostra essa ferramenta
    for (int i = 0; i < showcase::kFeatures; ++i) {
        OK(tap(Act::Show, i));
        const auto look = [&] { std::vector<uint8_t> px(static_cast<size_t>(W) * H * 4); h.draw(px.data(), W * 4); return px; };
        run(600);
        const auto a = look();
        run(700);
        OK(a != look());
    }
    OK(h.lively());

    // continuar sem conta: entra-se primeiro, e segue-se sozinho para o pagamento
    OK(tap(Act::Plan, 1) && c.plan() == 1 && tap(Act::Buy) && c.stage() == Stage::Start && apart(W, H));
    OK(c.boxOf(Act::Google).w > 0 && c.boxOf(Act::Mail).w > 0 && c.boxOf(Act::Join).w > 0 && c.boxOf(Act::Send).w <= 0);
    run(600);
    ppm(h, W, H, "till_comecar");
    OK(tap(Act::Mail) && c.stage() == Stage::Login && apart(W, H));
    OK(c.boxOf(Act::Google).w <= 0 && c.boxOf(Act::Send).w > 0 && c.boxOf(Act::Password).w > 0 && c.boxOf(Act::Forgot).w > 0 && c.boxOf(Act::Join).w > 0);
    run(600);
    ppm(h, W, H, "till_entrar");
    // ainda não há conta: cria-se
    OK(type(Act::Email, "Pessoa@Exemplo.com") && type(Act::Password, kPw) && c.stage() == Stage::Login);  // as duas preenchidas: tenta entrar
    run(700);
    OK(!k.signedIn() && !c.note().empty() && c.stage() == Stage::Login);  // não há conta com este email
    OK(tap(Act::Join) && c.stage() == Stage::Join && apart(W, H));
    OK(type(Act::Email, "pessoa@exemplo") && tap(Act::Send) && c.stage() == Stage::Join && !c.note().empty());
    ppm(h, W, H, "till_email_errado");
    OK(type(Act::Email, "Pessoa@Exemplo.com") && type(Act::Password, "curta") && tap(Act::Send) && c.stage() == Stage::Join && !c.note().empty());
    OK(tap(Act::Reveal));
    ppm(h, W, H, "till_criar");
    OK(tap(Act::Password) && h.typing() && h.typing()->secret && h.typing()->shown);  // o teclado da senha, com o olho aberto
    OK(h.typing()->seen() == "curta");
    OK(tap(Act::Reveal) && h.typing() && !h.typing()->shown && h.typing()->seen().find("curta") == std::string::npos);
    h.endTyping();
    OK(type(Act::Password, kPw));  // já chega: cria a conta
    run(700);
    OK(c.stage() == Stage::Check && k.asked() == "pessoa@exemplo.com" && k.waiting() == "signup" && apart(W, H));
    ppm(h, W, H, "till_confirmar");
    OK(tap(Act::Paste) && pasted);
    c.pasted("ola");
    OK(!c.note().empty() && c.stage() == Stage::Check);
    OK(type(Act::Code, "11112222"));
    run(700);
    OK(c.stage() == Stage::Check && !k.signedIn() && !c.note().empty());
    ppm(h, W, H, "till_codigo_errado");
    OK(tap(Act::Confirmed)); run(700);  // "já confirmei": ainda não
    OK(c.stage() == Stage::Check && !k.signedIn() && !c.note().empty());
    OK(tap(Act::Again)); run(700);  // pede outro
    c.pasted("O teu código: 3333 4444");
    run(1400);
    OK(k.signedIn() && c.stage() == Stage::Pay && glass.opened == 1 && glass.upright && glass.v.url == kCheckout);
    OK(s.lastBuy.find("\"plan\":\"mensal\"") != std::string::npos && s.lastBuy.find("\"lang\":\"pt-PT\"") != std::string::npos);
    OK(glass.at.x == 0 && glass.at.y == 104 && glass.at.w == W && glass.at.h == H - 104);
    glass.v.ready = true; glass.v.load = 100;
    run(200);
    ppm(h, W, H, "till_pagina");

    // o botão de voltar: primeiro as páginas de dentro, depois sai-se
    glass.v.behind = true; run(200);
    OK(apart(W, H) && c.boxOf(Act::Behind).w > 0 && h.back() && glass.backs == 1 && c.stage() == Stage::Pay);
    run(200);
    OK(h.back() && c.stage() == Stage::Offer && !glass.v.on);
    OK(c.boxOf(Act::SignOut).w <= 0 && c.boxOf(Act::Login).w <= 0 && apart(W, H));  // já se entrou: sair é nas Definições
    ppm(h, W, H, "till_oferta_com_conta");
    // uma conta reembolsada duas vezes já não compra: diz-se, sem página nem "tentar outra vez"
    s.refunded = true;
    OK(tap(Act::Buy)); run(400);
    OK(c.stage() == Stage::Offer && !c.note().empty() && c.boxOf(Act::Retry).w <= 0 && !glass.v.on);
    ppm(h, W, H, "till_reembolsos");
    s.refunded = false;
    // fechada pelo próprio telemóvel
    OK(tap(Act::Plan, 0) && tap(Act::Buy)); run(400);
    OK(glass.opened == 2 && s.lastBuy.find("\"plan\":\"anual\"") != std::string::npos);
    glass.v = {}; run(200);
    OK(c.stage() == Stage::Offer);

    // sem internet, ou com o servidor avariado: diz-se, e tenta-se outra vez
    s.net = false;
    OK(tap(Act::Buy) && c.stage() == Stage::Pay);
    h.layout(H, W);
    run(600);
    OK(c.boxOf(Act::Retry).w > 0 && glass.opened == 2 && apart(H, W));
    ppm(h, H, W, "till_semrede");
    s.net = true; s.broken = true;
    OK(tap(Act::Retry)); run(600);
    OK(c.boxOf(Act::Retry).w > 0);
    s.broken = false; s.to = "https://mau.com/checkout/x";  // só se abre uma página da loja
    OK(tap(Act::Retry)); run(600);
    OK(c.boxOf(Act::Retry).w > 0 && glass.opened == 2);
    s.to = kCheckout;
    OK(tap(Act::Retry)); run(600);
    OK(glass.opened == 3 && glass.v.url == kCheckout);
    h.layout(W, H);
    run(100);

    // paga-se: o cartão falha uma vez, passa à segunda, e a conta traz o Pro assinado
    s.status = "failed"; run(4000);
    OK(c.stage() == Stage::Pay && !c.till.sure());
    s.status = "confirmed"; run(4000);
    OK(c.till.sure() && !c.till.paid() && c.stage() == Stage::Pay);
    s.status = "succeeded"; run(4000);
    OK(c.till.paid() && !pro::on());
    glass.v.ready = true; glass.v.load = 100; run(200);
    ppm(h, W, H, "till_pago");
    s.pro = true;
    for (int i = 0; i < 40 && !pro::on(); ++i) run(100);
    run(200);
    OK(pro::on() && c.stage() == Stage::Mine && !glass.v.on && k.kind() == "vitalicio" && apart(W, H));
    ppm(h, W, H, "till_festa");
    run(900);
    ppm(h, W, H, "till_tens");

    // os recibos, dentro da app
    // o cartão do plano abre "Gerir plano": o vitalício só tem os recibos; voltar fecha o painel sem sair do Pro
    OK(c.boxOf(Act::Manage).w <= 0 && tap(Act::Handle) && c.boxOf(Act::Manage).w > 0 && c.boxOf(Act::Manage, 1).w <= 0);
    run(600); ppm(h, W, H, "till_gerir");
    OK(c.back() && c.stage() == Stage::Mine && c.boxOf(Act::Manage).w <= 0 && tap(Act::Handle));
    OK(tap(Act::Manage)); run(400);
    OK(c.stage() == Stage::Desk && glass.v.url.find("https://sandbox.polar.sh/amatch/portal") == 0);
    OK(tap(Act::Shut) && c.stage() == Stage::Mine);

    // sair, na Conta das Definições: o Pro fecha-se logo, e volta ao entrar outra vez (agora com o Google, também a partir da Conta)
    OK(toAccount() && h.options().boxOf(settings::Btn::SignOut).w > 0 && h.options().boxOf(settings::Btn::Erase).w > 0);
    ppm(h, W, H, "till_conta");
    {   // o nome e a foto do perfil (no telemóvel o JPEG abre-o o Android; aqui basta ver que é um JPEG)
        photo::others() = [](const uint8_t* d, size_t n, png::Image* img) {
            if (n < 2 || d[0] != 0xFF || d[1] != 0xD8) return false;
            img->w = img->h = 16; img->rgba.assign(16 * 16 * 4, 200);
            return true;
        };
        OK(k.rename("Ana Sousa")); run(300);
        OK(k.person() == "Ana Sousa" && s.meta["nome"] == "Ana Sousa");
        // sem foto, tocar na roda vai à galeria; aqui entrega-se a imagem ao recorte, como a galeria faria
        OK(!k.hasFace() && h.options().boxOf(settings::Btn::Face).w > 0);
        png::Image img;
        img.w = 600; img.h = 400; img.rgba.resize(600 * 400 * 4);
        for (int y = 0; y < 400; ++y) for (int x = 0; x < 600; ++x) { uint8_t* q = &img.rgba[(static_cast<size_t>(y) * 600 + x) * 4]; q[0] = static_cast<uint8_t>(x * 255 / 600); q[1] = static_cast<uint8_t>(y * 255 / 400); q[2] = 180; q[3] = 255; }
        h.options().crop(img);
        OK(h.options().cropping() && h.options().cropper().side() == 400.f);
        // dois dedos aproximam: a roda fica sempre cheia de imagem
        const ui::Box cb = h.options().boxOf(settings::Btn::UseFace);
        h.touch(app::Down, 1, W * 0.4f, H * 0.45f, t); h.touch(app::Down, 2, W * 0.6f, H * 0.45f, t += 20);
        h.touch(app::Move, 2, W * 0.7f, H * 0.45f, t += 20); h.touch(app::Up, 2, W * 0.7f, H * 0.45f, t += 20); h.touch(app::Up, 1, W * 0.4f, H * 0.45f, t += 20);
        OK(h.options().cropper().side() < 400.f);
        ppm(h, W, H, "till_recortar");
        const std::string jpeg = h.options().cropper().jpeg();
        OK(jpeg.size() > 100 && jpeg.size() <= pro::kFaceBytes && static_cast<uint8_t>(jpeg[0]) == 0xFF && static_cast<uint8_t>(jpeg[1]) == 0xD8);
        OK(cb.w > 0 && option(settings::Btn::UseFace)); run(500);
        OK(!h.options().cropping() && s.face == jpeg && s.meta["foto"].rfind("v", 0) == 0 && k.hasFace() && k.face() == jpeg);
        ppm(h, W, H, "till_com_foto");
        // com foto, a roda abre o menu: tirá-la
        OK(option(settings::Btn::Face) && h.options().boxOf(settings::Btn::Unface).w > 0);
        ppm(h, W, H, "till_foto_menu");
        OK(option(settings::Btn::Unface)); run(500);
        OK(s.face.empty() && s.meta["foto"] == "nenhuma" && !k.hasFace());
        // uma foto grande de mais nem sai do telemóvel
        OK(!k.setFace(std::string(pro::kFaceBytes + 1, 'x')) && k.take() == pro::News::BigPicture);
        // quem entrou com o Google começa com a foto do Google; a que a pessoa tirou não volta sozinha
        s.meta.erase("foto"); s.meta["picture"] = "https://lh3.googleusercontent.com/a/foto=s96-c";
        const auto was = k.clock;
        k.clock = [] { return static_cast<int64_t>(std::time(nullptr)) + 4000; };  // a sessão passou: renova-se, e traz os dados novos
        OK(k.check(true)); run(600);
        for (int i = 0; i < 3 && !k.hasFace(); ++i) run(300);
        k.clock = was;
        OK(s.googleGets >= 1 && k.hasFace() && k.face() == "\xFF\xD8google");
        // a foto fica guardada: abrir outra vez mostra-a logo, sem perguntar
        pro::Account again;
        again.open(root + "/conta.txt");
        OK(again.face() == k.face());
        photo::others() = nullptr;
    }
    OK(option(settings::Btn::SignOut)); run(700);
    OK(!pro::on() && !k.signedIn() && h.page() == home::Page::Settings && h.options().boxOf(settings::Btn::Google).w > 0);
    ppm(h, W, H, "till_conta_fora");
    OK(option(settings::Btn::Google) && h.page() == home::Page::Pro && outside.find(kBase + "/auth/v1/authorize?provider=google") == 0);
    {
        const size_t at = outside.find("code_challenge=") + 15;
        s.challenge = outside.substr(at, outside.find('&', at) - at);
    }
    OK(k.back("animationstudio://entrar?code=codigo-do-google")); run(600);
    OK(pro::on() && h.page() == home::Page::Settings && h.options().part() == settings::Part::Account && k.email() == "pessoa@gmail.com");  // entrou: volta à Conta

    // apagar a conta: à parte de sair, com o que se perde escrito, e só segurando até encher
    OK(option(settings::Btn::Erase) && h.options().boxOf(settings::Btn::Sure).w > 0 && h.options().boxOf(settings::Btn::Pro).w <= 0);
    ppm(h, W, H, "till_apagar_pergunta");
    OK(option(settings::Btn::Sure)); run(200);  // um toque não apaga
    OK(k.signedIn());
    OK(hold(settings::Btn::Sure, 900, "till_apagar")); run(300);
    OK(k.signedIn());  // largou antes de encher
    OK(option(settings::Btn::Keep) && h.options().boxOf(settings::Btn::Sure).w <= 0);  // Cancelar fecha a pergunta
    OK(option(settings::Btn::Erase) && hold(settings::Btn::Sure, 2400, nullptr)); run(500);
    OK(!k.signedIn() && !pro::on() && h.page() == home::Page::Settings);
    run(4500);
    OK(h.back() && h.page() == home::Page::Projects);
    enter();
    OK(c.stage() == Stage::Offer);

    // pagou e fechou antes de o Pro chegar (outra conta nova, confirmada pelo link do email)
    OK(tap(Act::Buy) && tap(Act::Join) && type(Act::Email, "pessoa@exemplo.com") && type(Act::Password, kPw)); run(700);
    OK(c.stage() == Stage::Check);
    OK(k.back("animationstudio://entrar?code=link-signup")); run(600);
    OK(c.stage() == Stage::Pay);
    s.status = "succeeded"; s.pro = false; run(4000);
    OK(c.till.paid() && tap(Act::Shut) && c.stage() == Stage::Offer && !c.note().empty() && !pro::on());
    s.pro = true;
    for (int i = 0; i < 30 && !pro::on(); ++i) { k.check(true); run(200); }
    OK(pro::on());
    run(600);
    OK(h.back() && h.page() == home::Page::Projects);

    // esqueceu-se da senha: o código do email
    k.signOut(); run(700);
    enter();
    OK(tap(Act::Buy) && tap(Act::Mail) && tap(Act::Forgot) && c.stage() == Stage::Forgot && apart(W, H));
    ppm(h, W, H, "till_esqueci");
    OK(type(Act::Email, "pessoa@exemplo.com")); run(700);
    OK(c.stage() == Stage::Reset && k.waiting() == "recovery" && c.boxOf(Act::Code).w > 0 && c.boxOf(Act::Password).w > 0 && apart(W, H));
    ppm(h, W, H, "till_senha_nova");
    OK(type(Act::Code, "4444 5555") && c.stage() == Stage::Reset);  // falta a senha
    OK(type(Act::Password, kPw2)); run(600);
    OK(k.signedIn() && pro::on() && !k.recovering() && c.stage() == Stage::Mine && !c.note().empty() && s.passwords["pessoa@exemplo.com"] == kPw2);
    // e pelo link do email, que volta à app quando ela está nos projetos
    k.signOut(); run(700);
    c.open();
    OK(c.stage() == Stage::Offer && tap(Act::Buy) && tap(Act::Mail) && tap(Act::Forgot) && type(Act::Email, "pessoa@exemplo.com")); run(700);
    OK(c.stage() == Stage::Reset && h.back() && c.stage() == Stage::Login && h.back() && c.stage() == Stage::Start && h.back() && h.back() && h.page() == home::Page::Projects);
    OK(k.back("animationstudio://entrar?code=link-recovery")); run(600);
    OK(h.page() == home::Page::Pro && c.stage() == Stage::Reset && k.recovering() && c.boxOf(Act::Code).w <= 0 && c.boxOf(Act::Password).w > 0 && apart(W, H));
    ppm(h, W, H, "till_link");
    OK(type(Act::Password, kPw3)); run(600);
    OK(!k.recovering() && pro::on() && c.stage() == Stage::Mine && s.passwords["pessoa@exemplo.com"] == kPw3);
    OK(h.back() && h.page() == home::Page::Projects);

    // a versão para a Google Play: entra-se, mas não há nada para comprar
    c.browser = nullptr;
    k.signOut(); run(700);
    enter();
    OK(c.stage() == Stage::Start && c.boxOf(Act::Buy).w <= 0 && apart(W, H) && h.back() && h.page() == home::Page::Projects);
    enter();
    OK(tap(Act::Mail));
    s.pro = false;
    OK(type(Act::Email, "pessoa@exemplo.com") && type(Act::Password, kPw3)); run(1000);  // entra, e o ecrã espera pelo plano, que vem num segundo pedido
    OK(k.signedIn() && c.stage() == Stage::Offer && c.boxOf(Act::Buy).w <= 0 && c.boxOf(Act::SignOut).w <= 0 && apart(W, H));
    ppm(h, W, H, "till_play");
    s.pro = true;
    for (int i = 0; i < 30 && !pro::on(); ++i) { k.check(true); run(200); }
    c.open();
    OK(pro::on() && c.stage() == Stage::Mine && c.boxOf(Act::Handle).w <= 0 && apart(W, H));
    // outros ecrãs: pequeno e tablet
    c.browser = &glass;
    for (const auto& z : {std::make_pair(1280, 720), std::make_pair(2560, 1600), std::make_pair(2400, 1080), std::make_pair(720, 1640)}) {
        h.density = z.first == 2400 ? 2.75f : 2.f;
        h.layout(z.first, z.second);
        c.open();
        OK(c.stage() == Stage::Mine && apart(z.first, z.second));
        k.signOut(); run(700);
        c.open();
        OK(c.stage() == Stage::Offer && apart(z.first, z.second));
        if (z.first == 1280) ppm(h, 1280, 720, "till_pequeno");
        OK(tap(Act::Buy) && c.stage() == Stage::Start && apart(z.first, z.second) && tap(Act::Mail) && c.stage() == Stage::Login && apart(z.first, z.second));
        for (const Act a : {Act::Join, Act::Forgot}) OK(tap(a) && c.stage() != Stage::Login && apart(z.first, z.second) && h.back() && c.stage() == Stage::Login);
        OK(type(Act::Email, "pessoa@exemplo.com") && type(Act::Password, kPw3)); run(600);
        OK(pro::on());
    }
    std::printf(bad ? "%d falhas\n" : "OK\n", bad);
    return bad ? 1 : 0;
}
