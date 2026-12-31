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
#ifndef STUDIO_PRO_API
#define STUDIO_PRO_API "https://sandbox-api.polar.sh"  // a loja: só para ver se um pagamento já passou
#endif
#ifndef STUDIO_ACCOUNTS
#define STUDIO_ACCOUNTS "https://okrutfbrtqizigzjszzv.supabase.co"           // as contas
#define STUDIO_ACCOUNTS_KEY "sb_publishable_lL7xKtx4pu_RRJFwJT88aw_oz4dbor3"  // a chave pública delas (pode estar à vista; não abre nenhuma tabela)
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
