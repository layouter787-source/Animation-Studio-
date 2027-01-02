// A conta e o Pro. Entra-se com email e senha ou com o Google; o Pro é da conta, e quem diz se ela o tem é o servidor
// (servidor/conta), que pergunta à loja. A app só acredita numa autorização assinada por ele (Ed25519, studio_seal.hpp), com prazo e presa a esta
// instalação: um ficheiro mexido, uma autorização copiada de outro sítio, uma assinatura feita à mão ou o relógio atrasado não abrem nada.
// Sem internet, a última autorização vale até acabar (14 dias); com internet renova-se uma vez por dia. Não há nenhum segredo dentro da app.
// A sessão é para sempre, como nas outras apps: só acaba se a pessoa sair, apagar a conta ou desinstalar, ou se o servidor a recusar. Sem rede, um
// servidor em baixo ou uma renovação cortada a meio nunca a apagam; a sessão nova grava-se no disco (sessao) logo que chega, antes de mais nada.
// A senha nunca se guarda: vai uma vez ao servidor de contas (Supabase) e esquece-se. Criar conta e recuperar a senha mandam um email com um
// código e um link; o link volta à app por animationstudio://entrar e só vale com o segredo que ficou guardado aqui (PKCE), como o do Google.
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
/** Para onde o Google e os links dos emails mandam de volta (AndroidManifest.xml). */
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
    if (p.user.empty() || p.device.size() != 64 || (p.kind != "mensal" && p.kind != "anual" && p.kind != "vitalicio") || p.t <= 0 || p.e <= p.t) return false;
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

/** A senha mais curta que a app aceita (o servidor pede pelo menos 6). */
constexpr size_t kShortest = 8;

/** Um texto dentro de aspas em JSON: a senha pode ter qualquer letra. */
inline std::string quoted(const std::string& s) {
    std::string o = "\"";
    for (const char c : s) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (c == '"' || c == '\\') { o += '\\'; o += c; }
        else if (u < 0x20) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", u); o += b; }
        else o += c;
    }
    return o + "\"";
}

/** Uma senha que se pode mandar: o comprimento certo e só letras que se escrevem (contam-se as letras, não os bytes). */
inline bool goodPassword(const std::string& p) {
    size_t n = 0;
    for (const char c : p) { if ((static_cast<unsigned char>(c) & 0xC0) != 0x80) ++n; if (static_cast<unsigned char>(c) < 0x20) return false; }
    return n >= kShortest && p.size() <= 72;  // o servidor só lê os primeiros 72 bytes
}

enum class News : int { None, On, Off, In, Sent, Wrong, BadEmail, NoNet, Later, Slow, Shared, Out, Ended, Gone, Google, Nothing,
                        Denied, Unconfirmed, Confirmed, Taken, Weak, Same, Changed, Recover, Link, Refunded, Named, Pictured, Unpictured, BigPicture };

/** Quantas letras pode ter o nome da pessoa. */
inline constexpr int kNameLetters = 40;
/** A foto do perfil: um JPEG quadrado deste lado, no máximo deste peso (o servidor recusa acima de 256 KB). */
inline constexpr int kFaceSide = 256;
inline constexpr size_t kFaceBytes = 256 * 1024;
/** O nome tal como se mostra: sem letras de controlo nem espaços a mais, e no máximo kNameLetters letras (UTF-8 inteiro). */
inline std::string cleanName(const std::string& s) {
    std::string o;
    int letters = 0;
    bool space = false;
    for (size_t i = 0; i < s.size();) {
        const unsigned char u = static_cast<unsigned char>(s[i]);
        const size_t n = u < 0x80 ? 1 : (u >> 5) == 6 ? 2 : (u >> 4) == 14 ? 3 : (u >> 3) == 30 ? 4 : 0;
        if (n == 0 || i + n > s.size()) { ++i; continue; }  // bocado partido: fora
        bool ok = true;
        for (size_t k = 1; k < n; ++k) ok = ok && (static_cast<unsigned char>(s[i + k]) & 0xC0) == 0x80;
        if (!ok) { ++i; continue; }
        if (n == 1 && (u < 0x20 || u == 0x7F)) { i += 1; continue; }
        if (n == 1 && u == ' ') { space = !o.empty(); i += 1; continue; }
        if (letters >= kNameLetters) break;
        if (space) { o += ' '; ++letters; space = false; if (letters >= kNameLetters) break; }
        o.append(s, i, n);
        ++letters;
        i += n;
    }
    return o;
}
/** O nome no ficheiro da conta, que só leva letras simples: em hexadecimal. */
inline std::string hexName(const std::string& s) {
    static const char* d = "0123456789abcdef";
    std::string o;
    for (const char c : s) { o += d[static_cast<unsigned char>(c) >> 4]; o += d[static_cast<unsigned char>(c) & 15]; }
    return o;
}
inline std::string unhexName(const std::string& h) {
    std::string o;
    const auto v = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; };
    for (size_t i = 0; i + 1 < h.size(); i += 2) { const int a = v(h[i]), b = v(h[i + 1]); if (a < 0 || b < 0) return {}; o += static_cast<char>(a * 16 + b); }
    return cleanName(o);
}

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
                else if (n == "refresh") me_.refresh = v; else if (n == "pass") me_.pass = v;
                else if (n == "asked") me_.asked = v; else if (n == "waiting") me_.waiting = v; else if (n == "recover") me_.recover = v == "1";
                else if (n == "key") { const size_t c = v.find(':'); if (c != std::string::npos && me_.keys.size() < kKeys) me_.keys.emplace_back(v.substr(0, c), v.substr(c + 1)); }
                else if (n == "until") me_.until = std::atoll(v.c_str()); else if (n == "seen") me_.seen = std::atoll(v.c_str());
                else if (n == "checked") me_.checked = std::atoll(v.c_str()); else if (n == "ends") me_.ends = std::atoll(v.c_str());
                else if (n == "nome") me_.name = unhexName(v);
                else if (n == "foto") me_.photo = v; else if (n == "google") me_.picture = v; else if (n == "retrato") me_.faceTag = v;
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
                else if (n == "until") s.until = std::atoll(v.c_str()); else if (n == "nome") s.name = unhexName(v);
                else if (n == "foto") s.photo = v; else if (n == "google") s.picture = v;
            }
            std::fclose(f);
            if (!s.refresh.empty() && !s.user.empty()) { me_.user = s.user; me_.email = s.email.empty() ? me_.email : s.email; me_.access = s.access; me_.refresh = s.refresh; me_.until = s.until; if (!s.name.empty()) me_.name = s.name; me_.photo = s.photo; me_.picture = s.picture; }
        }
        face_.clear();  // a foto guardada da última vez
        if (!me_.faceTag.empty()) if (std::FILE* f = std::fopen((path + ".foto").c_str(), "rb")) {
            char buf[8192];
            size_t n;
            while ((n = std::fread(buf, 1, sizeof buf, f)) > 0 && face_.size() <= 4 * kFaceBytes) face_.append(buf, n);
            std::fclose(f);
            if (face_.size() > 4 * kFaceBytes) face_.clear();
        }
        if (face_.empty()) me_.faceTag.clear();
        ++faceSerial_;
        reread();
        judge();
    }

    bool signedIn() const { return !me_.refresh.empty() && !me_.user.empty(); }
    const std::string& email() const { return me_.email; }
    /** O nome que a pessoa escolheu; sem ele, o que o Google deu; pode estar vazio. Vale também no site (user_metadata.nome). */
    const std::string& person() const { return me_.name; }
    /** Quem entrou (o id da conta no servidor); vazio sem sessão. Para a nuvem. No fio do ecrã. */
    const std::string& user() const { return me_.user; }
    /** A chave de acesso para pedir ao servidor em nome da conta, se ainda valer mais de um minuto; senão pede a renovação (como check())
     *  e devolve vazio: pergunta-se outra vez daí a pouco. No fio do ecrã. */
    std::string bearer() {
        if (!signedIn()) return {};
        if (me_.until - clock() > 60 && !me_.access.empty()) return me_.access;
        if (!working()) check();
        return {};
    }
    /** O email para onde se mandou o código, à espera dele. */
    const std::string& asked() const { return me_.asked; }
    /** "mensal" ou "anual" (ou "vitalicio", de quem o comprou nos testes), com o Pro; vazio sem ele. */
    const std::string& kind() const { return on() ? pass_.kind : none(); }
    /** Quando acaba o mensal que se cancelou; 0 = continua. */
    int64_t ends() const { return on() ? me_.ends : 0; }
    bool working() const { return job_.valid(); }
    /** A fazer uma coisa que a pessoa pediu (e não só de fundo, como a foto ou o plano): o que ela pedir agora tem de esperar. */
    bool busy() const { return working() && !quiet_; }
    /** Acabou de entrar e o plano ainda vem a caminho. */
    bool settling() const { return planNext_ || settling_; }
    /** O pedido ainda vai a caminho? (Os testes esperam por ele em vez de contarem o tempo.) */
    bool pending() const { return job_.valid() && job_.wait_for(std::chrono::seconds(0)) != std::future_status::ready; }
    /** O que se passou; lê-se uma vez. */
    News take() { return std::exchange(news_, News::None); }
    Checkout takeCheckout() { return std::exchange(checkout_, Checkout{}); }
    std::string takeLink() { return std::exchange(link_, {}); }

    /** Entra com email e senha. */
    bool signIn(const std::string& email, const std::string& password) {
        const std::string e = cleanEmail(email);
        if (e.empty()) { news_ = News::BadEmail; return false; }
        if (password.empty()) { news_ = News::Denied; return false; }
        return start(Kind::Enter, [e, b = "{\"email\":\"" + e + "\",\"password\":" + quoted(password) + "}"](Ctx& c) {
            Out o;
            const Reply r = c.call(c.base + "/auth/v1/token?grant_type=password", b, {});
            if (r.code == 200 && session(r, &c.me, c.now)) { o.fresh = true; c.keep(); return o; }  // o plano vem a seguir (settle): entrar não espera por ele
            const std::string why = trouble(r);
            o.text = e;
            o.news = r.code == 429 ? News::Slow : why == "email_not_confirmed" ? News::Unconfirmed : r.code >= 400 && r.code < 500 ? News::Denied : lost(r);
            return o;
        });
    }
    /** Cria a conta. Com a confirmação do email ligada no servidor, chega um email (News::Sent); sem ela, entra logo. */
    bool signUp(const std::string& email, const std::string& password) {
        const std::string e = cleanEmail(email);
        if (e.empty()) { news_ = News::BadEmail; return false; }
        if (!goodPassword(password)) { news_ = News::Weak; return false; }
        const std::string ch = challenge("signup");
        return start(Kind::Join, [e, b = "{\"email\":\"" + e + "\",\"password\":" + quoted(password) + ",\"code_challenge\":\"" + ch + "\",\"code_challenge_method\":\"s256\"}"](Ctx& c) {
            Out o;
            o.text = e;
            const Reply r = c.call(c.base + "/auth/v1/signup?redirect_to=" + kBackTo, b, {});
            if (r.code == 200 && session(r, &c.me, c.now)) { o.fresh = true; c.keep(); return o; }  // o plano vem a seguir (settle): entrar não espera por ele
            json::Value v;
            if (r.code == 200 && json::Parser(r.body.data(), r.body.size()).parse(&v) && v.kind == json::Value::Object) { o.news = News::Sent; return o; }
            const std::string why = trouble(r);
            o.news = r.code == 429 ? News::Slow : why == "user_already_exists" || why == "email_exists" ? News::Taken : why == "weak_password" ? News::Weak
                   : why == "email_address_invalid" || why == "validation_failed" ? News::BadEmail : lost(r);
            return o;
        });
    }
    /** Confirma o email com o código que chegou (depois de criar a conta). */
    bool confirm(const std::string& code) { return verify(code, "signup"); }
    /** Manda outra vez o email de confirmação. */
    bool resend() {
        if (me_.asked.empty() || me_.waiting != "signup") { news_ = News::BadEmail; return false; }
        return start(Kind::Again, [e = me_.asked](Ctx& c) {
            Out o;
            o.text = e;
            const Reply r = c.call(c.base + "/auth/v1/resend?redirect_to=" + kBackTo, "{\"type\":\"signup\",\"email\":\"" + e + "\"}", {});
            o.news = r.code == 200 ? News::Sent : r.code == 429 ? News::Slow : r.code >= 400 && r.code < 500 ? News::BadEmail : lost(r);
            return o;
        });
    }
    /** Esqueceu-se da senha: manda um email com um código e um link para escolher outra. */
    bool forgot(const std::string& email) {
        const std::string e = cleanEmail(email);
        if (e.empty()) { news_ = News::BadEmail; return false; }
        const std::string ch = challenge("recovery");
        return start(Kind::Forgot, [e, ch](Ctx& c) {
            Out o;
            o.text = e;
            const Reply r = c.call(c.base + "/auth/v1/recover?redirect_to=" + kBackTo,
                                   "{\"email\":\"" + e + "\",\"code_challenge\":\"" + ch + "\",\"code_challenge_method\":\"s256\"}", {});
            o.news = r.code == 200 ? News::Sent : r.code == 429 ? News::Slow : r.code >= 400 && r.code < 500 ? News::BadEmail : lost(r);
            return o;
        });
    }
    /** O código do email de recuperação e a senha nova, de uma vez. */
    bool reset(const std::string& code, const std::string& password) {
        if (!goodPassword(password)) { news_ = News::Weak; return false; }
        return verify(code, "recovery", password);
    }
    /** Muda a senha de quem já entrou (veio pelo link do email de recuperação). */
    bool setPassword(const std::string& password) {
        if (!signedIn()) return false;
        if (!goodPassword(password)) { news_ = News::Weak; return false; }
        return start(Kind::Change, [b = "{\"password\":" + quoted(password) + "}"](Ctx& c) {
            Out o;
            change(c, &o, b);
            if (o.news == News::Changed) plan(c, &o, false);
            return o;
        });
    }
    /** O email à espera de um código; e para quê: "signup" (confirmar a conta) ou "recovery" (senha nova). */
    const std::string& waiting() const { return me_.waiting; }
    /** Entrou pelo link do email de recuperação e ainda não escolheu a senha nova. */
    bool recovering() const { return signedIn() && me_.recover; }
    /** A página do Google, para abrir fora da app. Vazio = agora não. */
    std::string google() {
        if (busy()) return {};
        return base + "/auth/v1/authorize?provider=google&redirect_to=" + kBackTo + "&code_challenge=" + challenge("google") + "&code_challenge_method=s256";
    }
    /** Para a folha das contas do Google (studio_googlesheet.hpp): um segredo novo, guardado só em memória; devolve o sha256 dele em hex, que vai
     *  ao Google e volta dentro do token. Vazio = agora não. */
    std::string sheetNonce() {
        if (busy()) return {};
        std::array<uint8_t, 32> r{};
        if (std::FILE* f = std::fopen("/dev/urandom", "rb")) { if (std::fread(r.data(), 1, r.size(), f) != r.size()) r = {}; std::fclose(f); }
        if (r == std::array<uint8_t, 32>{}) { std::random_device dev; for (auto& b : r) b = static_cast<uint8_t>(dev()); }
        sheet_ = seal::base64url(r.data(), r.size());
        return seal::sha256hex(sheet_);
    }
    /** A folha devolveu o token do Google: o servidor de contas confere-o (e que traz o nosso segredo) e abre a sessão. Sem segredo pedido, não se aceita. */
    bool withGoogle(const std::string& token) {
        if (sheet_.empty() || token.empty() || token.size() > 8192) { news_ = News::Google; return false; }
        for (const char ch : token) if (!std::isalnum(static_cast<unsigned char>(ch)) && ch != '-' && ch != '_' && ch != '.') { news_ = News::Google; return false; }
        const std::string b = "{\"provider\":\"google\",\"id_token\":\"" + token + "\",\"nonce\":\"" + std::exchange(sheet_, {}) + "\"}";
        return start(Kind::Enter, [b](Ctx& c) {
            Out o;
            const Reply r = c.call(c.base + "/auth/v1/token?grant_type=id_token", b, {});
            if (r.code == 200 && session(r, &c.me, c.now)) { o.fresh = true; c.keep(); o.text = "google"; return o; }
            o.news = r.code == 429 ? News::Slow : r.code >= 400 && r.code < 500 ? News::Google : lost(r);
            return o;
        });
    }
    /** O Google ou o link de um email mandaram de volta para a app. Só vale se fomos nós que os pedimos: o segredo guardado em challenge() tem
     *  de bater certo no servidor. Um link que traga a sessão já feita (sem esse segredo) não se aceita: qualquer página podia fazê-lo. */
    bool back(const std::string& url) {
        if (url.compare(0, std::char_traits<char>::length(kComeBack), kComeBack) != 0) return false;
        const std::string code = param(url, "code"), err = param(url, "error_code"), type = param(url, "type");
        if (code.empty()) {
            // o email já ficou confirmado no servidor antes de mandar para aqui; só não se entra sem a senha
            if (err.empty() && (type == "signup" || type == "email")) { news_ = News::Confirmed; me_.waiting.clear(); save(); return false; }
            const bool google = !me_.keys.empty() && me_.keys.back().first == "google" && err.empty();
            news_ = google ? News::Google : News::Link;
            return false;
        }
        bool clean = !keys_().empty() && code.size() <= 200;
        for (const char ch : code) if (!std::isalnum(static_cast<unsigned char>(ch)) && ch != '-' && ch != '_') clean = false;
        if (!clean) { news_ = News::Link; return false; }
        const bool google = keys_().back().first == "google";
        return start(Kind::Enter, [code, keys = keys_(), google](Ctx& c) {
            Out o;
            Reply r;
            for (auto k = keys.rbegin(); k != keys.rend(); ++k) {  // o mais novo primeiro: só um deles foi o que pediu este link
                r = c.call(c.base + "/auth/v1/token?grant_type=pkce", "{\"auth_code\":\"" + code + "\",\"code_verifier\":\"" + k->second + "\"}", {});
                if (r.code == 200 && session(r, &c.me, c.now)) {
                    o.fresh = true; c.keep();
                    o.text = k->first;  // de que foi: google, signup ou recovery
                    o.recover = k->first == "recovery";  // entrou para escolher uma senha nova
                    return o;
                }
                if (r.code == 0 || r.code >= 500 || r.code == 429) break;
            }
            o.news = r.code == 429 ? News::Slow : r.code >= 400 && r.code < 500 ? (google ? News::Google : News::Link) : lost(r);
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
        quiet_ = ok;
        return ok;
    }
    /** Pede a página do pagamento ([plan]: "mensal" ou "anual"); chega por takeCheckout(). */
    bool buy(const std::string& plan, const std::string& lang, bool dark) {
        if (!signedIn() || (plan != "mensal" && plan != "anual")) return false;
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
    /** Muda o nome da conta. Fica nos dados da pessoa no servidor de contas (user_metadata.nome), onde o site também o lê; só ela o pode mudar. */
    bool rename(const std::string& wanted) {
        const std::string n = cleanName(wanted);
        if (!signedIn() || n.empty()) return false;
        return start(Kind::Name, [n](Ctx& c) {
            Out o;
            if (c.me.until - c.now < 60 && c.renew(&o) <= 0) return o;
            Heads h{{":method", "PUT"}, {"apikey", c.apikey}, {"Authorization", "Bearer " + c.me.access}};
            const std::string body = "{\"data\":{\"nome\":" + quoted(n) + "}}";
            const Reply r = c.send(c.base + "/auth/v1/user", &body, h);
            if (r.code == 200) { c.me.name = n; o.news = News::Named; c.keep(); }
            else if (r.code == 401 || r.code == 403) { if (c.renew(&o) > 0) { h[2].second = "Bearer " + c.me.access; const Reply a = c.send(c.base + "/auth/v1/user", &body, h); if (a.code == 200) { c.me.name = n; o.news = News::Named; c.keep(); } else o.news = lost(a); } }
            else o.news = r.code == 429 ? News::Slow : lost(r);
            return o;
        });
    }
    /** A foto que se mostra: a que a pessoa pôs, ou a do Google; vazia = a inicial. Os bytes são o ficheiro (JPEG ou PNG); [serial] muda quando ela muda. */
    const std::string& face() const { return face_; }
    int faceSerial() const { return faceSerial_; }
    /** Há uma foto à vista que se possa tirar. */
    bool hasFace() const { return !face_.empty(); }
    /** Põe ou troca a foto: um JPEG de kFaceSide, já recortado. Fica em perfis/<id>/foto.jpg, onde só a própria pessoa chega, e o nome dela em user_metadata.foto. */
    bool setFace(const std::string& jpeg) {
        if (!signedIn()) return false;
        if (jpeg.empty() || jpeg.size() > kFaceBytes) { news_ = News::BigPicture; return false; }
        return start(Kind::Photo, [jpeg](Ctx& c) {
            Out o;
            if (c.me.until - c.now < 60 && c.renew(&o) <= 0) return o;
            const Heads up{{"apikey", c.apikey}, {"Authorization", "Bearer " + c.me.access}, {"Content-Type", "image/jpeg"}, {"x-upsert", "true"}, {"Cache-Control", "no-cache"}};
            const Reply r = c.send(c.base + "/storage/v1/object/perfis/" + c.me.user + "/foto.jpg", &jpeg, up);
            if (r.code != 200 && r.code != 201) { o.news = r.code == 413 || r.code == 415 ? News::BigPicture : r.code == 429 ? News::Slow : lost(r); return o; }
            const std::string tag = "v" + std::to_string(static_cast<long long>(c.now));
            if (!meta(c, &o, "{\"data\":{\"foto\":\"" + tag + "\"}}")) return o;
            c.me.photo = tag; c.keep();
            o.bytes = jpeg; o.news = News::Pictured;
            return o;
        });
    }
    /** Tira a foto: apaga-a do servidor e deixa a inicial (mesmo para quem entrou com o Google: a do Google não volta sozinha). */
    bool dropFace() {
        if (!signedIn()) return false;
        return start(Kind::Photo, [](Ctx& c) {
            Out o;
            if (c.me.until - c.now < 60 && c.renew(&o) <= 0) return o;
            const Heads h{{":method", "DELETE"}, {"apikey", c.apikey}, {"Authorization", "Bearer " + c.me.access}};
            const std::string body = "{\"prefixes\":[\"" + c.me.user + "/foto.jpg\"]}";
            const Reply r = c.send(c.base + "/storage/v1/object/perfis", &body, h);
            if (r.code != 200 && r.code != 404 && r.code != 400) { o.news = r.code == 429 ? News::Slow : lost(r); return o; }
            if (!meta(c, &o, "{\"data\":{\"foto\":\"nenhuma\"}}")) return o;
            c.me.photo = "nenhuma"; c.keep();
            o.news = News::Unpictured;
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
            quiet_ = false;
            settle(job_.get());
            if (queued_) { auto q = std::move(queued_); queued_ = nullptr; q(); }  // o que a pessoa pediu enquanto se fazia uma coisa de fundo
            return true;
        }
        if (std::exchange(planNext_, false) && send && signedIn()) {  // acabou de entrar: agora o plano
            if (start(Kind::Plan, [](Ctx& c) { Out o; plan(c, &o, true); return o; })) { settling_ = true; quiet_ = true; if (!planLoud_) asked_ = false; return was != on(); }
        }
        if (send && signedIn() && !job_.valid() && wantedFace() != me_.faceTag && now >= faceNext_) {  // a foto mudou (aqui, no site ou no Google): vai buscá-la
            faceNext_ = now + 60;
            if (fetchFace()) { quiet_ = true; return was != on(); }
        }
        if (send && signedIn() && now >= next_) {
            const bool old = now - me_.checked >= kRenew || now < me_.checked - kSlack || (!pass_.user.empty() && pass_.e - now < 2 * 86400) || (!on() && !me_.pass.empty());
            if (old) { next_ = now + kAgain; asked_ = false; if (check(false)) quiet_ = true; asked_ = false; }
        }
        return was != on();
    }

private:
    enum class Kind : int { None, Enter, Join, Again, Forgot, Verify, Change, Plan, Buy, Receipts, Erase, Logout, Name, Face, Photo };
    struct Me {
        std::string user, email, access, refresh, pass, asked, waiting;
        std::string name;  // o nome da pessoa (user_metadata.nome, ou o do Google)
        std::string photo;    // user_metadata.foto: "" (usa-se a do Google), "nenhuma", ou "v<segundos>" (a nossa, em perfis/<id>/foto.jpg)
        std::string picture;  // a foto que o Google dá (só se usa quando photo está vazio)
        std::string faceTag;  // de que foto são os bytes guardados em <conta>.foto
        std::vector<std::pair<std::string, std::string>> keys;  // os segredos dos links pedidos (para quê, segredo), o mais novo no fim
        bool recover = false;
        int64_t until = 0, seen = 0, checked = 0, ends = 0;
    };
    struct Out {
        Kind kind = Kind::None;
        News news = News::None;
        bool fresh = false, gone = false;  // a sessão mudou; acabou (tem de se entrar outra vez)
        bool recover = false;              // entrou para escolher uma senha nova
        bool changed = false;              // a senha mudou
        Me me;
        bool planned = false, pro = false;  // a resposta do plano
        std::string pass, text;
        std::string bytes;  // a foto que chegou ou que se mandou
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

    static constexpr const char* kBackTo = "animationstudio%3A%2F%2Fentrar";
    static constexpr size_t kKeys = 4;  // os últimos links pedidos que ainda podem chegar
    static const std::string& none() { static const std::string s; return s; }
    /** Um segredo novo para um link ([why]: google, signup ou recovery); devolve o que vai ao servidor (o sha256 dele). Fica no disco, porque o
     *  link pode chegar depois de a app se fechar. */
    std::string challenge(const std::string& why) {
        std::array<uint8_t, 32> r{};
        if (std::FILE* f = std::fopen("/dev/urandom", "rb")) { if (std::fread(r.data(), 1, r.size(), f) != r.size()) r = {}; std::fclose(f); }
        if (r == std::array<uint8_t, 32>{}) { std::random_device dev; for (auto& b : r) b = static_cast<uint8_t>(dev()); }
        const std::string v = seal::base64url(r.data(), r.size());
        me_.keys.emplace_back(why, v);
        while (me_.keys.size() > kKeys) me_.keys.erase(me_.keys.begin());
        save();
        const auto h = seal::sha256(reinterpret_cast<const uint8_t*>(v.data()), v.size());
        return seal::base64url(h.data(), h.size());
    }
    const std::vector<std::pair<std::string, std::string>>& keys_() const { return me_.keys; }
    /** O nome do erro que o servidor de contas deu ("invalid_credentials", "email_not_confirmed"…); as versões antigas só o escrevem por extenso. */
    static std::string trouble(const Reply& r) {
        json::Value v;
        if (!json::Parser(r.body.data(), r.body.size()).parse(&v) || v.kind != json::Value::Object) return {};
        std::string c = v["error_code"].str();
        if (!c.empty()) return c;
        std::string m = v["msg"].str() + " " + v["error_description"].str() + " " + v["message"].str();
        for (char& ch : m) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (m.find("not confirmed") != std::string::npos) return "email_not_confirmed";
        if (m.find("already registered") != std::string::npos) return "user_already_exists";
        if (m.find("different from the old") != std::string::npos) return "same_password";
        if (m.find("password should") != std::string::npos) return "weak_password";
        return {};
    }
    /** Confirma um código de email ([type]: signup ou recovery); na recuperação muda logo a senha. */
    bool verify(const std::string& code, const char* type, const std::string& password = {}) {
        std::string d;
        for (const char ch : code) if (ch >= '0' && ch <= '9') d += ch;
        if (d.size() < 6 || d.size() > 10 || me_.asked.empty()) { news_ = News::Wrong; return false; }
        const std::string b = "{\"type\":\"" + std::string(type) + "\",\"email\":\"" + me_.asked + "\",\"token\":\"" + d + "\"}";
        const std::string pw = password.empty() ? std::string() : "{\"password\":" + quoted(password) + "}";
        return start(Kind::Verify, [b, pw](Ctx& c) {
            Out o;
            const Reply r = c.call(c.base + "/auth/v1/verify", b, {});
            if (r.code == 200 && session(r, &c.me, c.now)) {
                o.fresh = true; c.keep();
                if (!pw.empty()) { change(c, &o, pw); if (!o.changed) o.recover = true; }  // a senha não mudou: entrou, e escolhe outra
                return o;
            }
            o.news = r.code == 429 ? News::Slow : r.code >= 400 && r.code < 500 ? News::Wrong : lost(r);
            return o;
        });
    }
    /** Muda a senha de quem tem sessão. */
    static void change(Ctx& c, Out* o, const std::string& body) {
        if (c.me.until - c.now < 60 && c.renew(o) <= 0) return;
        Heads h{{":method", "PUT"}, {"apikey", c.apikey}, {"Authorization", "Bearer " + c.me.access}};
        const Reply r = c.send(c.base + "/auth/v1/user", &body, h);
        const std::string why = trouble(r);
        if (r.code == 200) { o->news = News::Changed; o->changed = true; return; }
        o->news = r.code == 429 ? News::Slow : why == "same_password" ? News::Same : why == "weak_password" || r.code == 422 ? News::Weak : r.code == 401 ? News::Later : lost(r);
    }
    /** Escreve a sessão num ficheiro novo, confirma-o no disco e só então troca: um corte a meio deixa a anterior inteira. */
    static void writeSession(const std::string& path, const Me& me) {
        const std::string part = path + ".novo";
        std::FILE* f = std::fopen(part.c_str(), "wb");
        if (!f) return;
        bool ok = true;
        const auto put = [&](const char* n, const std::string& v) { if (!v.empty() && plain(v)) ok = std::fprintf(f, "%s %s\n", n, v.c_str()) > 0 && ok; };
        put("user", me.user); put("email", me.email); put("access", me.access); put("refresh", me.refresh);
        put("until", std::to_string(static_cast<long long>(me.until))); put("nome", hexName(me.name));
        put("foto", me.photo); put("google", me.picture);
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
    /** Uma página da loja (https, num dos sítios de pro::storePage): só essas se abrem no navegador. */
    static bool shop(const std::string& url) {
        if (url.compare(0, 8, "https://") != 0) return false;
        std::string h = url.substr(8, url.find_first_of("/?#", 8) - 8);
        if (h.find('@') != std::string::npos || h.find(':') != std::string::npos) return false;
        for (char& c : h) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return storePage(h);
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
        const json::Value& data = v["user"]["user_metadata"];  // o que a pessoa escolheu; sem isso, o nome que o Google deu
        for (const char* k : {"nome", "full_name", "name"}) if (const std::string n = cleanName(data[k].str()); !n.empty()) { m->name = n; break; }
        const std::string foto = data["foto"].str();
        m->photo = foto == "nenhuma" || (foto.size() > 1 && foto.size() < 20 && foto[0] == 'v' && foto.find_first_not_of("0123456789", 1) == std::string::npos) ? foto : std::string();
        m->picture.clear();
        for (const char* k : {"picture", "avatar_url"}) if (const std::string u = data[k].str(); googlePicture(u)) { m->picture = u; break; }
        return true;
    }
    static News lost(const Reply& r) { return r.code == 0 ? News::NoNet : News::Later; }
    static News answer(const Reply& r) {
        if (r.code == 0) return News::NoNet;
        if (r.code == 429) return News::Slow;
        if (r.code == 409) return News::Shared;
        if (r.code == 403) {  // a função só diz 403 a uma conta que já foi reembolsada vezes de mais (servidor/conta, REFUNDS)
            json::Value v;
            if (json::Parser(r.body.data(), r.body.size()).parse(&v) && v["error"].str() == "reembolsos") return News::Refunded;
        }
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
        if (working() && quiet_ && !queued_ && send) {  // o que está a correr é de fundo (a foto, o plano): o pedido da pessoa vai logo a seguir
            queued_ = [this, k, work]() mutable { start(k, std::move(work)); };
            return true;
        }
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
    /** De que foto devia ser a que se mostra ("" = nenhuma). */
    std::string wantedFace() const {
        if (me_.photo == "nenhuma") return {};
        if (!me_.photo.empty()) return me_.photo;
        return me_.picture.empty() ? std::string() : "g" + std::to_string(std::hash<std::string>{}(me_.picture));
    }
    bool fetchFace() {
        const std::string tag = wantedFace();
        if (tag.empty()) { keepFace({}, {}); return false; }
        const std::string pic = me_.picture;
        return start(Kind::Face, [tag, pic](Ctx& c) {
            Out o;
            Reply r;
            if (tag[0] == 'v') {
                if (c.me.until - c.now < 60 && c.renew(&o) <= 0) return o;
                r = c.send(c.base + "/storage/v1/object/authenticated/perfis/" + c.me.user + "/foto.jpg", nullptr, Heads{{"apikey", c.apikey}, {"Authorization", "Bearer " + c.me.access}});
            } else r = c.send(pic, nullptr, Heads{});
            if (r.code == 200 && !r.body.empty() && r.body.size() <= 4 * kFaceBytes) { o.text = tag; o.bytes = r.body; }
            return o;
        });
    }
    /** Guarda a foto que se mostra ao lado do ficheiro da conta, para aparecer logo ao abrir, sem internet. */
    void keepFace(const std::string& tag, const std::string& bytes) {
        me_.faceTag = bytes.empty() ? std::string() : tag;
        face_ = bytes;
        ++faceSerial_;
        if (!path_.empty()) {
            if (face_.empty()) std::remove((path_ + ".foto").c_str());
            else if (std::FILE* f = std::fopen((path_ + ".foto.novo").c_str(), "wb")) {
                const bool ok = std::fwrite(face_.data(), 1, face_.size(), f) == face_.size();
                if (std::fclose(f) == 0 && ok) std::rename((path_ + ".foto.novo").c_str(), (path_ + ".foto").c_str());
            }
        }
        save();
    }
    /** Muda os dados da pessoa no servidor de contas (user_metadata); com uma sessão que passou, renova e tenta outra vez. */
    static bool meta(Ctx& c, Out* o, const std::string& body) {
        Heads h{{":method", "PUT"}, {"apikey", c.apikey}, {"Authorization", "Bearer " + c.me.access}};
        Reply r = c.send(c.base + "/auth/v1/user", &body, h);
        if ((r.code == 401 || r.code == 403) && c.renew(o) > 0) { h[2].second = "Bearer " + c.me.access; r = c.send(c.base + "/auth/v1/user", &body, h); }
        if (r.code == 200) return true;
        if (o->news == News::None) o->news = r.code == 429 ? News::Slow : lost(r);
        return false;
    }
    static bool googlePicture(const std::string& u) {  // só fotos do próprio Google, por https
        if (u.compare(0, 8, "https://") != 0 || !plain(u) || u.size() > 600) return false;
        const std::string host = u.substr(8, u.find_first_of("/?#", 8) - 8);
        const std::string end = ".googleusercontent.com";
        return host.size() > end.size() && host.compare(host.size() - end.size(), end.size(), end) == 0 && host.find_first_of("@:") == std::string::npos;
    }
    void forget() {
        const int64_t seen = me_.seen;  // o relógio mais adiantado que já se viu fica: sair e entrar não o atrasa
        me_ = {};
        face_.clear(); ++faceSerial_;
        if (!path_.empty()) std::remove((path_ + ".foto").c_str());
        me_.seen = seen;
        ++epoch_;
        queued_ = nullptr; planNext_ = settling_ = false;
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
        if (o.fresh) {
            const int64_t seen = me_.seen;
            me_.user = o.me.user; me_.email = o.me.email; me_.access = o.me.access; me_.refresh = o.me.refresh; me_.until = o.me.until; me_.seen = seen;
            if (!o.me.name.empty()) me_.name = o.me.name;
            me_.photo = o.me.photo; me_.picture = o.me.picture;
            me_.asked.clear(); me_.waiting.clear(); me_.keys.clear();  // entrou: os links que ainda andem por aí já não servem para nada
            me_.recover = o.recover;
        }
        if (o.changed) me_.recover = false;
        if (o.news == News::Named) me_.name = o.me.name;
        if (o.kind == Kind::Face && !o.text.empty()) keepFace(o.text, o.bytes);  // a foto chegou: guarda-se para a próxima vez
        if (o.kind == Kind::Photo && (o.news == News::Pictured || o.news == News::Unpictured)) { me_.photo = o.me.photo; keepFace(me_.photo, o.bytes); }
        if (o.news == News::Sent) { me_.asked = o.text; me_.waiting = o.kind == Kind::Forgot ? "recovery" : "signup"; }
        if (o.news == News::Unconfirmed && !o.text.empty()) { me_.asked = o.text; me_.waiting = "signup"; }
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
        if (o.fresh && !o.planned && (o.kind == Kind::Enter || o.kind == Kind::Join || o.kind == Kind::Verify)) {  // acabou de entrar: mostra-se logo, e o plano pergunta-se a seguir, sem prender o ecrã
            planNext_ = true;
            planLoud_ = !o.recover && !o.changed;  // a escolher a senha nova, o plano chega calado: o ecrã é o da senha
            if (n == News::None) n = News::In;
        }
        if (o.kind == Kind::Plan && std::exchange(settling_, false) && !o.planned && asked) n = News::In;  // o plano não veio agora (rede, servidor): entrou na mesma, e volta-se a perguntar mais tarde
        if (o.changed) n = News::Changed;  // a senha mudou: diz-se isso e não "entraste"
        else if (o.recover) n = o.news == News::Weak || o.news == News::Same ? o.news : News::Recover;  // entrou para escolher a senha nova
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
        put("asked", me_.asked); put("waiting", me_.waiting); put("nome", hexName(me_.name));
        put("foto", me_.photo); put("google", me_.picture); put("retrato", me_.faceTag);
        if (me_.recover) put("recover", "1");
        for (const auto& [why, v] : me_.keys) put("key", why + ":" + v);
        for (const auto& [n, v] : {std::pair<const char*, int64_t>{"until", me_.until}, {"seen", me_.seen}, {"checked", me_.checked}, {"ends", me_.ends}})
            if (v) put(n, std::to_string(static_cast<long long>(v)));
        if (std::fclose(f) == 0 && ok) std::rename(part.c_str(), path_.c_str()); else std::remove(part.c_str());
    }

    std::string path_;
    std::string face_;  // a foto que se mostra (o ficheiro)
    int faceSerial_ = 0;
    int64_t faceNext_ = 0;
    bool quiet_ = false;       // o que está a correr é de fundo: um pedido da pessoa espera por ele em vez de falhar
    bool planNext_ = false;    // acabou de entrar: falta perguntar o plano
    bool planLoud_ = true;     // e diz-se o que ele trouxer
    bool settling_ = false;    // esse plano está a caminho
    std::function<void()> queued_;
    Me me_;
    Pass pass_;
    News news_ = News::None;
    Checkout checkout_;
    std::string sheet_;  // o segredo da folha do Google à espera do token (só em memória)
    std::string link_;
    bool asked_ = false;   // foi a pessoa que pediu
    int64_t next_ = 0;
    unsigned epoch_ = 0;
    std::shared_ptr<Disk> disk_ = std::make_shared<Disk>();
    std::future<Out> job_;
};

}  // namespace studio::pro
