// A licença Pro: uma chave que se compra na loja do dono e se ativa aqui. Só se fala com os endpoints públicos de clientes da Polar: não há nenhum
// segredo dentro da app. O estado fica no telemóvel e vale sem internet; de vez em quando confirma-se. Pergunta-se sempre por pro::on().
#pragma once
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <functional>
#include <future>
#include <string>
#include <thread>
#include <utility>

#include "studio_json.hpp"

// Vêm do CMakeLists.txt. A loja a sério precisa do seu próprio número de organização e das suas ligações.
#ifndef STUDIO_SHOP
#define STUDIO_SHOP 1  // 0 = a versão para a Google Play: nela não há nada para comprar, nem navegador
#endif
#ifndef STUDIO_PRO_API
#define STUDIO_PRO_API "https://sandbox-api.polar.sh"
#define STUDIO_PRO_ORG "5ef809e9-3b2e-4f99-aff2-6af66c988594"
#define STUDIO_PRO_MONTH "https://sandbox-api.polar.sh/v1/checkout-links/polar_cl_QP6gevjuUbTSGTvU1tqfBcdOzfqnfCwgwZZWH3h3Bhq/redirect"
#define STUDIO_PRO_LIFE "https://sandbox-api.polar.sh/v1/checkout-links/polar_cl_WqRIrevFBRsQ6tChrLrYaea87GRM4jMIpyXKf40Gy13/redirect"
#define STUDIO_PRO_PORTAL "https://sandbox.polar.sh/amatch/portal"  // onde quem comprou vê os recibos e cancela o mensal
#endif

namespace studio::pro {

constexpr bool kShop = STUDIO_SHOP != 0;
/** É a loja de testes, onde nada se paga a sério? */
inline bool trial() { return std::string(STUDIO_PRO_API).find("sandbox") != std::string::npos; }

inline std::atomic<bool>& flag() { static std::atomic<bool> f{false}; return f; }
/** O único sítio que diz se a pessoa tem o Pro. */
inline bool on() { return flag().load(std::memory_order_relaxed); }

/** O que só há no Pro, pela ordem da montra. Tudo o resto é de toda a gente. */
enum Tool : int { Bones, Mesh, Camera, Solid, Video, Voice, Export, kTools };
/** Está-se numa lição: a folha de treino não se guarda, e por isso nela não há nada fechado. */
inline std::atomic<bool>& lesson() { static std::atomic<bool> f{false}; return f; }
/** Pode-se usar o que é do Pro? Pergunta-se ao entrar numa ferramenta; abrir, tocar e exportar em vídeo o que já está feito não se pergunta. */
inline bool may() { return on() || lesson().load(std::memory_order_relaxed); }

/** A primeira chave que houver num texto qualquer (colado, ou de uma página); vazio = nenhuma. */
inline std::string keyIn(const std::string& text) {
    static const std::string kHead = "ASPRO-";
    std::string up = text;
    for (char& c : up) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    for (size_t at = up.find(kHead); at != std::string::npos; at = up.find(kHead, at + 1)) {
        size_t p = at + kHead.size();
        bool ok = true;
        for (const int many : {8, 4, 4, 4, 12}) {
            if (many != 8) { ok = ok && p < up.size() && up[p] == '-'; ++p; }
            for (int i = 0; i < many; ++i, ++p) ok = ok && p < up.size() && std::isxdigit(static_cast<unsigned char>(up[p]));
        }
        if (ok && (p >= up.size() || !std::isalnum(static_cast<unsigned char>(up[p])))) return up.substr(at, p - at);
    }
    return {};
}

/** Uma resposta da internet; code 0 = não se chegou lá. */
struct Reply { int code = 0; std::string body{}, to{}; };
/** Manda [body] (JSON) para [url], e espera. Corre noutro fio. */
using Post = std::function<Reply(const std::string& url, const std::string& body)>;

/** Faz [work] noutro fio. Fechar a app a meio não fica à espera da internet, como ficaria com std::async. */
template <class F> auto later(F work) -> std::future<decltype(work())> {
    std::packaged_task<decltype(work())()> t(std::move(work));
    auto f = t.get_future();
    std::thread(std::move(t)).detach();
    return f;
}

enum class News : int { None, On, Off, Unknown, Revoked, Expired, Full, NoNet, Later };

struct Licence {
    std::string key, seat;  // a chave, e o lugar que este telemóvel ocupa nela
    int64_t checked = 0;    // quando se confirmou pela última vez
    int64_t until = 0;      // quando acaba; 0 = não acaba
    bool good = false;
};

/** "2026-12-29T09:46:42.893Z" em segundos; 0 = não se percebe. */
inline int64_t when(const std::string& s) {
    std::tm t{};
    if (std::sscanf(s.c_str(), "%d-%d-%dT%d:%d:%d", &t.tm_year, &t.tm_mon, &t.tm_mday, &t.tm_hour, &t.tm_min, &t.tm_sec) != 6) return 0;
    t.tm_year -= 1900; t.tm_mon -= 1;
    return static_cast<int64_t>(::timegm(&t));
}

class Keeper {
public:
    static constexpr int64_t kEvery = 3 * 86400, kGrace = 30 * 86400, kAgain = 3600;  // confirma-se de 3 em 3 dias; sem internet vale 30

    Post post;
    std::function<int64_t()> clock = [] { return static_cast<int64_t>(std::time(nullptr)); };

    void open(const std::string& path) {
        path_ = path;
        mine_ = {};
        if (std::FILE* f = std::fopen(path.c_str(), "rb")) {
            char key[96] = "", seat[96] = "";
            long long checked = 0, until = 0;
            int good = 0;
            if (std::fscanf(f, "%95s %95s %lld %lld %d", key, seat, &checked, &until, &good) == 5) mine_ = {key, seat[0] == '-' ? "" : seat, checked, until, good == 1};
            std::fclose(f);
        }
        judge();
    }
    const Licence& licence() const { return mine_; }
    bool working() const { return job_.valid(); }
    /** O pedido ainda vai a caminho? (Os testes esperam por ele em vez de contarem o tempo.) */
    bool pending() const { return job_.valid() && job_.wait_for(std::chrono::seconds(0)) != std::future_status::ready; }
    /** Há uma chave guardada, mas há tempo de mais que não se confirma? */
    bool stale() const { return mine_.good && !on() && !ended(); }
    /** O que se passou; lê-se uma vez. */
    News take() { return std::exchange(news_, News::None); }

    /** Ativa a chave neste telemóvel. Não gasta outro lugar se já cá está. */
    bool activate(const std::string& text) {
        const std::string key = keyIn(text);
        if (key.empty()) { news_ = News::Unknown; return false; }
        if (working() || !post) { if (!working()) news_ = News::NoNet; return false; }
        const std::string seat = key == mine_.key ? mine_.seat : "";
        asked_ = true;
        job_ = later([p = post, key, seat] {
            Answer a = check(p, key, seat);
            if (a.news == News::Unknown && !seat.empty()) a = check(p, key, {});  // o lugar foi libertado noutro sítio
            else if (!seat.empty()) return a;
            if (a.news != News::On || !a.seats) return a;
            const Reply r = p(at("activate"), "{\"key\":\"" + key + "\",\"organization_id\":\"" STUDIO_PRO_ORG "\",\"label\":\"Animation Studio (Android)\"}");
            if (r.code == 403) { a.news = News::Full; return a; }
            json::Value v;
            if (r.code != 200 || !json::Parser(r.body.data(), r.body.size()).parse(&v) || v["id"].str().empty()) { a.news = r.code == 0 ? News::NoNet : r.code == 404 ? News::Unknown : News::Later; return a; }
            a.is.seat = v["id"].str();
            return a;
        });
        return true;
    }
    /** Liberta o lugar deste telemóvel, para se usar noutro. */
    bool release() {
        if (working() || !post || mine_.key.empty()) return false;
        asked_ = true;
        job_ = later([p = post, was = mine_] {
            Answer a;
            a.is = was;
            if (!was.seat.empty()) {
                const Reply r = p(at("deactivate"), body(was.key, was.seat));
                if (r.code != 204 && r.code != 200 && r.code != 404) { a.news = r.code == 0 ? News::NoNet : News::Later; return a; }
            }
            a.news = News::Off;
            return a;
        });
        return true;
    }
    /** Uma vez por volta. true = mudou alguma coisa. */
    bool tick() {
        const bool was = on();
        judge();
        if (job_.valid()) {
            if (job_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return was != on();
            settle(job_.get());
            return true;
        }
        const int64_t now = clock();
        if (post && mine_.good && (now - mine_.checked >= kEvery || now < mine_.checked) && (now >= next_ || next_ - now > kAgain)) {
            next_ = now + kAgain;
            asked_ = false;
            job_ = later([p = post, k = mine_.key, s = mine_.seat] { return check(p, k, s); });
        }
        return was != on();
    }

private:
    struct Answer { News news = News::None; Licence is; bool seats = false; };

    static std::string at(const char* what) { return std::string(STUDIO_PRO_API "/v1/customer-portal/license-keys/") + what; }
    static std::string body(const std::string& key, const std::string& seat) {
        return "{\"key\":\"" + key + "\",\"organization_id\":\"" STUDIO_PRO_ORG "\"" + (seat.empty() ? "" : ",\"activation_id\":\"" + seat + "\"") + "}";
    }
    /** Pergunta como está a chave. Só se dá por má quando é a própria loja a dizê-lo. */
    static Answer check(const Post& p, const std::string& key, const std::string& seat) {
        Answer a;
        a.is.key = key; a.is.seat = seat;
        const Reply r = p(at("validate"), body(key, seat));
        json::Value v;
        const bool read = json::Parser(r.body.data(), r.body.size()).parse(&v) && v.kind == json::Value::Object;
        if (r.code == 0) a.news = News::NoNet;
        else if (r.code == 404 && read && v["error"].str() == "ResourceNotFound") a.news = News::Unknown;
        else if (r.code != 200 || !read || v["status"].str().empty()) a.news = News::Later;
        else {
            a.is.until = when(v["expires_at"].str());
            a.seats = v["limit_activations"].num() > 0;
            a.news = v["status"].str() == "granted" ? News::On : News::Revoked;
        }
        return a;
    }
    bool ended() const { return mine_.until > 0 && clock() >= mine_.until; }
    void judge() {
        const int64_t now = clock();
        flag() = mine_.good && !ended() && now - mine_.checked < kGrace;
    }
    void settle(Answer a) {
        const bool mine = a.is.key == mine_.key;
        if (mine && a.news == News::Unknown) a.news = News::Revoked;  // já valeu: a loja responde "não existe" a uma chave cancelada, acabada ou retirada daqui
        if (a.news == News::On && a.is.until > 0 && clock() >= a.is.until) a.news = News::Expired;
        if (a.news == News::On) { mine_ = a.is; mine_.good = true; mine_.checked = clock(); save(); }
        else if (a.news == News::Off) { mine_ = {}; if (!path_.empty()) std::remove(path_.c_str()); }
        else if (mine && (a.news == News::Unknown || a.news == News::Revoked || a.news == News::Expired || a.news == News::Full)) { mine_.good = false; save(); }  // o lugar fica: se a chave voltar a valer, não gasta outro
        if (asked_ || (mine && !mine_.good)) news_ = a.news;  // uma confirmação que correu bem, ou sem rede, não se anuncia
        judge();
    }
    void save() const {
        if (path_.empty()) return;
        const std::string part = path_ + ".novo";
        std::FILE* f = std::fopen(part.c_str(), "wb");
        if (!f) return;
        const bool ok = std::fprintf(f, "%s %s %lld %lld %d\n", mine_.key.c_str(), mine_.seat.empty() ? "-" : mine_.seat.c_str(), static_cast<long long>(mine_.checked), static_cast<long long>(mine_.until), mine_.good ? 1 : 0) > 0;
        if (std::fclose(f) == 0 && ok) std::rename(part.c_str(), path_.c_str());
    }

    std::string path_;
    Licence mine_;
    News news_ = News::None;
    bool asked_ = false;   // foi a pessoa que pediu
    int64_t next_ = 0;
    std::future<Answer> job_;
};

}  // namespace studio::pro
