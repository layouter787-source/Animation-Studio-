// O Pro é da conta da pessoa: quem diz se ela o tem é o servidor, e a app só acredita numa autorização assinada por ele (studio_account.hpp).
// Aqui fica o que todos perguntam: pro::on(), o que é do Pro, e as peças para falar com a internet sem parar o ecrã.
#pragma once
#include <atomic>
#include <ctime>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <future>
#include <string>
#include <thread>
#include <utility>
#include <vector>

// Vêm do CMakeLists.txt.
#ifndef STUDIO_SHOP
#define STUDIO_SHOP 1  // 0 = a versão para a Google Play: nela não há nada para comprar, nem navegador
#endif
// A compra passa toda por aqui, para se poder mudar de loja sem mexer nos ecrãs: a página do pagamento vem do nosso servidor, e só se abre
// se for de um destes sítios; o servidor é que diz se está pago. STUDIO_PRO_API (opcional) é a loja a quem se pergunta diretamente, enquanto a
// página está aberta, se o pagamento já passou; vazio = pergunta-se ao nosso servidor de poucos em poucos segundos.
#ifndef STUDIO_PRO_API
#define STUDIO_PRO_API "https://sandbox-api.polar.sh"
#endif
#ifndef STUDIO_STORE_PAGES
#define STUDIO_STORE_PAGES "polar.sh paddle.com paddle.io"  // os sítios (e os subdomínios deles) das páginas de pagamento
#endif
#ifndef STUDIO_STORE_TRIAL
#define STUDIO_STORE_TRIAL 1  // 1 = a loja de testes, onde nada se paga a sério
#endif
#ifndef STUDIO_ACCOUNTS
#define STUDIO_ACCOUNTS "https://okrutfbrtqizigzjszzv.supabase.co"           // as contas
#define STUDIO_ACCOUNTS_KEY "sb_publishable_lL7xKtx4pu_RRJFwJT88aw_oz4dbor3"  // a chave pública delas (pode estar à vista; não abre nenhuma tabela)
#endif

namespace studio::pro {

constexpr bool kShop = STUDIO_SHOP != 0;
/** É a loja de testes, onde nada se paga a sério? */
inline bool trial() { return STUDIO_STORE_TRIAL != 0; }
/** Pergunta-se diretamente à loja se o pagamento passou? */
inline bool storeAsked() { return STUDIO_PRO_API[0] != 0; }
/** [host] (já em minúsculas) é uma página de pagamento da loja? As do banco e do cartão não são, e nelas não se lê nada. */
inline bool storePage(const std::string& host) {
    if (host.empty()) return false;
    const std::string all = STUDIO_STORE_PAGES;
    for (size_t a = 0; a < all.size();) {
        const size_t b = std::min(all.find(' ', a), all.size());
        const std::string d = all.substr(a, b - a);
        if (!d.empty() && (host == d || (host.size() > d.size() + 1 && host.compare(host.size() - d.size(), d.size(), d) == 0 && host[host.size() - d.size() - 1] == '.'))) return true;
        a = b + 1;
    }
    return false;
}

inline std::atomic<bool>& flag() { static std::atomic<bool> f{false}; return f; }
/** O único sítio que diz se a pessoa tem o Pro. */
inline bool on() { return flag().load(std::memory_order_relaxed); }

/** O que só há no Pro, pela ordem da montra. Tudo o resto é de toda a gente. */
enum Tool : int { Bones, Mesh, Camera, Solid, Video, Voice, Export, kTools };
/** Está-se numa lição: a folha de treino não se guarda, e por isso nela não há nada fechado. */
inline std::atomic<bool>& lesson() { static std::atomic<bool> f{false}; return f; }
/** Pode-se usar o que é do Pro? Pergunta-se ao entrar numa ferramenta; abrir, tocar e exportar em vídeo o que já está feito não se pergunta. */
inline bool may() { return on() || lesson().load(std::memory_order_relaxed); }

/** Uma resposta da internet; code 0 = não se chegou lá. */
struct Reply { int code = 0; std::string body{}, to{}; };
using Heads = std::vector<std::pair<std::string, std::string>>;
/** Pede [url] (com [body] em JSON, se não for nulo), sem seguir para outra página: o endereço dela vem em Reply::to. Espera: chama-se de outro fio.
 *  Com um corpo é POST; um cabeçalho ":method" (como no HTTP/2) pede outro, por exemplo PUT. */
using Send = std::function<Reply(const std::string& url, const std::string* body, const Heads& heads)>;

/** Faz [work] noutro fio. Fechar a app a meio não fica à espera da internet, como ficaria com std::async. */
template <class F> auto later(F work) -> std::future<decltype(work())> {
    std::packaged_task<decltype(work())()> t(std::move(work));
    auto f = t.get_future();
    std::thread(std::move(t)).detach();
    return f;
}

/** "2026-12-29T09:46:42.893Z" em segundos; 0 = não se percebe. */
inline int64_t when(const std::string& s) {
    std::tm t{};
    if (std::sscanf(s.c_str(), "%d-%d-%dT%d:%d:%d", &t.tm_year, &t.tm_mon, &t.tm_mday, &t.tm_hour, &t.tm_min, &t.tm_sec) != 6) return 0;
    t.tm_year -= 1900; t.tm_mon -= 1;
    return static_cast<int64_t>(::timegm(&t));
}

}  // namespace studio::pro
