// A língua da aplicação: a do telemóvel, ou a que a pessoa escolher nas definições. O texto do código é o português, dentro de tr("…");
// studio_words.hpp tem as outras línguas. O que a pessoa escreveu (nomes de projetos, camadas, sons) nunca passa por aqui.
#pragma once
#include <cstring>
#include <initializer_list>
#include <string>
#include <string_view>
#include <unordered_map>

#include "studio_words.hpp"

namespace studio::lang {

enum Tongue : int { kAuto = -1, kPortuguese = 0, kEnglish, kSpanish };
constexpr const char* kCodes[kTongues] = {"pt", "en", "es"};
constexpr const char* kTongueNames[kTongues] = {"Português", "English", "Español"};  // cada uma na sua: encontra-se sempre a nossa

/** A língua de um telemóvel com o código [code] ("pt", "es-MX"). Uma que ainda não se fala: inglês. */
inline int spoken(std::string_view code) {
    for (int i = 0; i < kTongues; ++i) if (code.substr(0, 2) == kCodes[i]) return i;
    return kEnglish;
}

/** O que está escolhido e o que o telemóvel usa. Só a linha da interface muda isto. */
struct State { int chosen = kAuto, device = kPortuguese; };
inline State& state() { static State s; return s; }
inline int now() { const State& s = state(); return s.chosen >= 0 && s.chosen < kTongues ? s.chosen : s.device; }

namespace detail {
inline const std::unordered_map<std::string_view, const Word*>& book() {
    static const std::unordered_map<std::string_view, const Word*> b = [] {
        std::unordered_map<std::string_view, const Word*> m;
        m.reserve(sizeof kWords / sizeof *kWords);
        for (const Word& w : kWords) m.emplace(w.in[0], &w);
        return m;
    }();
    return b;
}
}  // namespace detail

inline bool knows(std::string_view text) { return detail::book().count(text) > 0; }
/** O texto na língua de agora; um que não esteja na tabela fica como está. */
inline const char* tr(const char* text) {
    const int l = now();
    if (l == kPortuguese || !text) return text;
    const auto it = detail::book().find(text);
    return it == detail::book().end() ? text : it->second->in[l];
}
/** Porque falhou alguma coisa; as razões muito técnicas dizem-se só como "ficheiro ilegível". */
inline std::string reason(const std::string& why) { return now() == kPortuguese ? why : tr(knows(why) ? why.c_str() : "ficheiro ilegível"); }

/** Põe [parts] no lugar dos '%' de [text], por ordem. */
inline std::string with(const char* text, std::initializer_list<std::string> parts) {
    std::string out;
    auto p = parts.begin();
    for (const char* c = text; *c; ++c) if (*c == '%' && p != parts.end()) out += *p++; else out += *c;
    return out;
}
inline std::string with(const char* text, long long n) { return with(text, {std::to_string(n)}); }

}  // namespace studio::lang

namespace studio { using lang::tr; }
