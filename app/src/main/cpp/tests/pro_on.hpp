// Para os testes das ferramentas do Pro: a pessoa tem-no. Uma conta com uma autorização assinada pela chave de testes (tests/seal_cases.py),
// que só estes testes conhecem: a app a sério só aceita a do servidor.
#pragma once
#include <cstdio>
#include <string>
#include "seal_cases.hpp"
#include "studio_account.hpp"
/** Põe na pasta da app uma conta com o Pro, e faz das contas que se abrirem a seguir as desta instalação de testes. */
inline void proOn(const std::string& root) {
    studio::pro::Account::defaults().key = cases::kTestKey;
    studio::pro::Account::defaults().device = cases::kPhone;
    if (std::FILE* f = std::fopen((root + "/conta.txt").c_str(), "wb")) {
        std::fprintf(f, "user %s\nemail pessoa@exemplo.com\naccess A\nrefresh R\npass %s\n", cases::kUser, cases::kPassTests);
        std::fclose(f);
    }
    studio::pro::flag() = true;
}
