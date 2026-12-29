// Para os testes das ferramentas do Pro: a pessoa tem-no.
#pragma once
#include <cstdio>
#include <ctime>
#include <string>
#include "studio_pro.hpp"
/** Põe na pasta da app uma licença acabada de confirmar. */
inline void proOn(const std::string& root) {
    if (std::FILE* f = std::fopen((root + "/pro.txt").c_str(), "wb")) { std::fprintf(f, "ASPRO-TESTE - %lld 0 1\n", static_cast<long long>(std::time(nullptr))); std::fclose(f); }
    studio::pro::flag() = true;
}
