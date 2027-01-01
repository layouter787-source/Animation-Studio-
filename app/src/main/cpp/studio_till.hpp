// Uma compra: a conta pede ao servidor a página do pagamento (studio_account.hpp), o navegador mostra-a (studio_shopfront.hpp) e aqui segue-se
// por trás se já se pagou; quando a loja diz que sim, pergunta-se outra vez à conta, que traz o Pro assinado. Não há chaves: o Pro é da conta.
#pragma once
#include <cctype>
#include <chrono>
#include <cstdint>
#include <functional>
#include <future>
#include <string>
#include <utility>

#include "studio_account.hpp"
#include "studio_json.hpp"
#include "studio_pro.hpp"

namespace studio::pro {

/** Pede [url], sem nada que identifique a pessoa (só a página pública do pagamento). */
using Get = std::function<Reply(const std::string& url)>;

/** O sítio de um endereço seguro; vazio se não for https. */
inline std::string hostOf(const std::string& url) {
    if (url.compare(0, 8, "https://") != 0) return {};
    std::string h = url.substr(8, url.find_first_of("/?#", 8) - std::min<size_t>(8, url.size()));
    if (h.find('@') != std::string::npos) return {};
    h = h.substr(0, h.find(':'));
    for (char& c : h) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return h;
}
/** É uma página da própria loja? (A lista está em studio_pro.hpp.) */
inline bool ours(const std::string& host) { return storePage(host); }

class Till {
public:
    enum class Stage : int { Idle, Asking, Open, NoNet, Later };
    static constexpr int64_t kLook = 3000, kFetch = 1500;

    Account* account = nullptr;
    Get get;

    Stage stage() const { return stage_; }
    /** A página do pagamento, quando já se sabe. */
    const std::string& url() const { return url_; }
    /** O cartão já foi aceite e a loja está a acabar; e já está mesmo pago. */
    bool sure() const { return sure_ || paid_; }
    bool paid() const { return paid_; }
    /** O pagamento não passou; lê-se uma vez. */
    bool takeFailed() { return std::exchange(failed_, false); }
    /** O pedido à loja ainda vai a caminho? (Os testes esperam por ele.) */
    bool pending() const { return job_.valid() && job_.wait_for(std::chrono::seconds(0)) != std::future_status::ready; }

    /** [plan]: "mensal" ou "vitalicio"; [lang]: a língua da página. */
    void start(const std::string& plan, const std::string& lang, bool dark) {
        stop();
        plan_ = plan; lang_ = lang; dark_ = dark;
        stage_ = Stage::Asking;
    }
    void retry() { if (stage_ == Stage::NoNet || stage_ == Stage::Later) { asked_ = false; stage_ = Stage::Asking; } }
    /** Desiste-se desta compra. O que já estava a caminho deixa de contar. */
    void stop() {
        job_ = {};
        stage_ = Stage::Idle;
        url_.clear(); secret_.clear();
        sure_ = paid_ = failed_ = asked_ = false;
        next_ = 0;
    }
    /** O que a conta disse enquanto se pedia a página. */
    void told(News n) {
        if (stage_ != Stage::Asking || !asked_) return;
        if (n == News::NoNet) stage_ = Stage::NoNet;
        else if (n == News::Later || n == News::Slow || n == News::Shared || n == News::Ended) stage_ = Stage::Later;
    }
    /** Uma vez por volta. true = mudou alguma coisa. */
    bool tick(int64_t tMs) {
        if (stage_ == Stage::Asking) {
            if (!account) { stage_ = Stage::NoNet; return true; }
            if (!asked_) { if (!account->working()) { asked_ = account->buy(plan_, lang_, dark_); if (!asked_) { stage_ = Stage::NoNet; return true; } } return false; }
            const Account::Checkout k = account->takeCheckout();
            if (k.already) { paid_ = true; next_ = 0; stage_ = Stage::Open; return true; }  // já era seu: basta trazer o Pro
            if (k.url.empty() || !ours(hostOf(k.url))) return false;
            url_ = k.url; secret_ = k.secret;
            stage_ = Stage::Open;
            return true;
        }
        if (stage_ != Stage::Open) return false;
        if (job_.valid()) {
            if (job_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return false;
            const Reply r = job_.get();
            next_ = tMs + kLook;
            return settle(r);
        }
        if (tMs < next_) return false;
        if (paid_) {  // pago: a conta pergunta ao servidor, que pergunta à loja e assina
            if (account && !account->working() && !on()) { account->check(true); next_ = tMs + kFetch; }
            return false;
        }
        if (!storeAsked()) {  // a loja não responde à app: o servidor pergunta-lhe e traz o Pro quando estiver pago
            if (account && !account->working() && !on()) account->check(true);
            next_ = tMs + kLook;
            return false;
        }
        if (!secret_.empty() && get && clean(secret_)) job_ = later([g = get, s = secret_] { return g(STUDIO_PRO_API "/v1/checkouts/client/" + s); });
        return false;
    }

private:
    static bool clean(const std::string& s) {
        if (s.empty() || s.size() > 120) return false;
        for (const char c : s) if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_' && c != '-') return false;
        return true;
    }
    bool settle(const Reply& r) {
        json::Value v;
        if (r.code != 200 || !json::Parser(r.body.data(), r.body.size()).parse(&v)) return false;
        const std::string s = v["status"].str();
        const bool was = sure_, had = paid_;
        if (s == "failed" && !failedOnce_) { failed_ = failedOnce_ = true; sure_ = false; return true; }
        if (s != "failed") failedOnce_ = false;
        sure_ = s == "confirmed" || s == "succeeded";
        paid_ = s == "succeeded";
        if (paid_ && !had) next_ = 0;
        return was != sure_ || had != paid_;
    }

    std::string plan_, lang_, url_, secret_;
    bool dark_ = false, asked_ = false, sure_ = false, paid_ = false, failed_ = false, failedOnce_ = false;
    Stage stage_ = Stage::Idle;
    int64_t next_ = 0;
    std::future<Reply> job_;
};

}  // namespace studio::pro
