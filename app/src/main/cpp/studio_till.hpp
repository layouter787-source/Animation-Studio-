// Uma compra: pede à loja a página do pagamento, segue-a por trás (já se pagou?) e, no fim, vai buscar a chave. Quem mostra a página é o navegador
// (studio_shopfront.hpp); aqui não há nada do Android. Só se usam endereços públicos e o passe que a própria loja dá a quem acabou de pagar.
#pragma once
#include <cctype>
#include <cstdint>
#include <functional>
#include <future>
#include <string>
#include <utility>

#include "studio_json.hpp"
#include "studio_pro.hpp"

namespace studio::pro {

/** Pede [url], com um passe ou sem ele, sem seguir para outra página: o endereço dela vem em Reply::to. */
using Get = std::function<Reply(const std::string& url, const std::string& pass)>;

/** O sítio de um endereço seguro; vazio se não for https. */
inline std::string hostOf(const std::string& url) {
    if (url.compare(0, 8, "https://") != 0) return {};
    std::string h = url.substr(8, url.find_first_of("/?#", 8) - std::min<size_t>(8, url.size()));
    if (h.find('@') != std::string::npos) return {};
    h = h.substr(0, h.find(':'));
    for (char& c : h) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return h;
}
/** É uma página da própria loja? As do banco e do cartão não são, e nelas não se lê nada. */
inline bool ours(const std::string& host) { return host == "polar.sh" || (host.size() > 9 && host.compare(host.size() - 9, 9, ".polar.sh") == 0); }

class Till {
public:
    /** O pedido ainda vai a caminho? (Os testes esperam por ele em vez de contarem o tempo.) */
    bool pending() const { return job_.valid() && job_.wait_for(std::chrono::seconds(0)) != std::future_status::ready; }
    enum class Stage : int { Idle, Asking, Open, NoNet, Later };
    static constexpr int64_t kLook = 3000, kFetch = 1500;

    Get get;

    Stage stage() const { return stage_; }
    /** A página do pagamento, quando já se sabe. */
    const std::string& url() const { return url_; }
    /** O cartão já foi aceite e a loja está a acabar; e já está mesmo pago. */
    bool sure() const { return sure_ || paid_; }
    bool paid() const { return paid_; }
    /** A chave comprada; lê-se uma vez. */
    std::string takeKey() { return std::exchange(key_, {}); }
    /** O pagamento não passou; lê-se uma vez. */
    bool takeFailed() { return std::exchange(failed_, false); }

    void start(const std::string& link) {
        stop();
        link_ = link;
        ask();
    }
    void retry() { if (stage_ == Stage::NoNet || stage_ == Stage::Later) ask(); }
    /** Desiste-se desta compra. O que já estava a caminho deixa de contar. */
    void stop() {
        job_ = {};
        kind_ = 0;
        stage_ = Stage::Idle;
        url_.clear(); secret_.clear(); pass_.clear(); key_.clear();
        sure_ = paid_ = failed_ = done_ = false;
        next_ = 0;
    }
    /** Onde está o navegador, e o texto que traz: no fim da compra o endereço dá um passe para se ver a chave. */
    void seen(const std::string& url, const std::string& text) {
        if (stage_ != Stage::Open || done_ || !ours(hostOf(url))) return;
        if (const std::string k = keyIn(text); !k.empty()) { found(k); return; }
        if (!pass_.empty()) return;
        static const std::string kName = "customer_session_token=";
        const size_t at = url.find(kName);
        if (at == std::string::npos) return;
        const size_t a = at + kName.size();
        const std::string p = url.substr(a, url.find_first_of("&#", a) - a);
        for (const char c : p) if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_' && c != '-') return;
        pass_ = p;
        sure_ = true;
        next_ = 0;
    }
    /** Uma vez por volta. true = mudou alguma coisa. */
    bool tick(int64_t tMs) {
        if (job_.valid()) {
            if (job_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return false;
            const Reply r = job_.get();
            next_ = tMs + (pass_.empty() ? kLook : kFetch);
            return settle(r);
        }
        if (stage_ != Stage::Open || done_ || tMs < next_ || !get) return false;
        if (!pass_.empty()) { kind_ = 3; job_ = later([g = get, p = pass_] { return g(STUDIO_PRO_API "/v1/customer-portal/license-keys/?limit=100", p); }); }
        else if (!secret_.empty() && !paid_) { kind_ = 2; job_ = later([g = get, s = secret_] { return g(STUDIO_PRO_API "/v1/checkouts/client/" + s, {}); }); }
        return false;
    }

private:
    void ask() {
        if (!get) { stage_ = Stage::NoNet; return; }
        stage_ = Stage::Asking;
        kind_ = 1;
        job_ = later([g = get, l = link_] { return g(l, {}); });
    }
    void found(const std::string& k) { key_ = k; done_ = paid_ = true; }
    bool settle(const Reply& r) {
        const int kind = std::exchange(kind_, 0);
        if (kind == 1) {
            static const std::string kPath = "/checkout/";
            const size_t at = r.to.find(kPath);
            if (r.code == 0) stage_ = Stage::NoNet;
            else if (r.code < 300 || r.code >= 400 || !ours(hostOf(r.to)) || at == std::string::npos) stage_ = Stage::Later;
            else {
                url_ = r.to;
                const size_t a = at + kPath.size();
                secret_ = url_.substr(a, url_.find_first_of("/?#", a) - a);
                stage_ = Stage::Open;
            }
            return true;
        }
        json::Value v;
        if (r.code != 200 || !json::Parser(r.body.data(), r.body.size()).parse(&v)) {
            if (kind == 3 && r.code == 401) pass_.clear();  // o passe acabou: a chave também vai por email
            return false;
        }
        if (kind == 2) {
            const std::string s = v["status"].str();
            const bool was = sure_, had = paid_;
            if (s == "failed" && !failedOnce_) { failed_ = failedOnce_ = true; sure_ = false; return true; }
            if (s != "failed") failedOnce_ = false;
            sure_ = s == "confirmed" || s == "succeeded" || !pass_.empty();
            paid_ = s == "succeeded";
            return was != sure_ || had != paid_;
        }
        const json::Value& all = v["items"];
        std::string best, when;
        for (size_t i = 0; i < all.size(); ++i) {  // quem já tinha comprado antes tem mais do que uma: vale a última
            const json::Value& k = all.at(i);
            const std::string key = keyIn(k["key"].str());
            if (key.empty() || k["status"].str() != "granted" || k["created_at"].str() < when) continue;
            best = key; when = k["created_at"].str();
        }
        if (best.empty()) return false;
        found(best);
        return true;
    }

    std::string link_, url_, secret_, pass_, key_;
    Stage stage_ = Stage::Idle;
    bool sure_ = false, paid_ = false, failed_ = false, failedOnce_ = false, done_ = false;
    int kind_ = 0;
    int64_t next_ = 0;
    std::future<Reply> job_;
};

}  // namespace studio::pro
