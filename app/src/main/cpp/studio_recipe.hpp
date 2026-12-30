// O que se pediu para uma voz: os botões, até onde vão, e as vozes prontas. Só números: quem faz as contas é o studio_vocal.hpp.
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <utility>
#include <vector>

namespace studio::vocal {

/** Os botões. Gravam-se por esta ordem: um novo entra no fim. */
enum Knob : int {
    Clean, Rumble, Gate, DeEss, Squeeze, Level,       // limpar
    Bass, Body, Middle, Presence, Air,                // tom
    Pitch, Throat, Robot,                             // voz
    Echo, EchoTime, Reverb, Room, Chorus, Flanger, Drive, Narrow, Ring,  // efeitos
    kKnobs
};
struct Range { const char* name; int16_t least, most, rest; };
constexpr Range kRange[kKnobs] = {
    {"Tirar ruído", 0, 100, 0}, {"Tirar graves", 0, 100, 0}, {"Calar pausas", 0, 100, 0}, {"Suavizar os S", 0, 100, 0}, {"Igualar", 0, 100, 0}, {"Volume certo", 0, 1, 0},
    {"Graves", -100, 100, 0}, {"Corpo", -100, 100, 0}, {"Médios", -100, 100, 0}, {"Presença", -100, 100, 0}, {"Brilho", -100, 100, 0},
    {"Tom", -120, 120, 0}, {"Garganta", -100, 100, 0}, {"Robô", 0, 100, 0},
    {"Eco", 0, 100, 0}, {"Tempo do eco", 0, 100, 45}, {"Sala", 0, 100, 0}, {"Tamanho da sala", 0, 100, 50}, {"Coro", 0, 100, 0}, {"Avião", 0, 100, 0}, {"Sujar", 0, 100, 0}, {"Telefone", 0, 100, 0}, {"Metal", 0, 100, 0},
};
struct Recipe {
    std::array<int16_t, kKnobs> v{};
    Recipe() { for (size_t i = 0; i < v.size(); ++i) v[i] = kRange[i].rest; }
    int16_t& operator[](int k) { return v[static_cast<size_t>(k)]; }
    int16_t operator[](int k) const { return v[static_cast<size_t>(k)]; }
    float part(int k) const { return static_cast<float>(v[static_cast<size_t>(k)]) / static_cast<float>(kRange[k].most); }
    bool operator==(const Recipe& o) const { return v == o.v; }
    bool operator!=(const Recipe& o) const { return v != o.v; }
    bool operator<(const Recipe& o) const { return v < o.v; }
    /** Muda alguma coisa no som? O tempo do eco e o tamanho da sala, sozinhos, não. */
    bool any() const { for (int i = 0; i < kKnobs; ++i) if (i != EchoTime && i != Room && v[static_cast<size_t>(i)] != kRange[i].rest) return true; return false; }
    void tame() { for (int i = 0; i < kKnobs; ++i) v[static_cast<size_t>(i)] = std::max(kRange[i].least, std::min(kRange[i].most, v[static_cast<size_t>(i)])); }
};
/** As vozes prontas. Também por ordem fixa. */
struct Ready { const char* name; std::vector<std::pair<int, int>> set; };
inline const std::vector<Ready>& ready() {
    static const std::vector<Ready> all = {
        {"Original", {}},
        {"Limpa", {{Clean, 70}, {Rumble, 45}, {Gate, 20}, {DeEss, 30}, {Squeeze, 35}, {Level, 1}}},
        {"Estúdio", {{Clean, 85}, {Rumble, 55}, {Gate, 25}, {DeEss, 45}, {Squeeze, 55}, {Level, 1}, {Body, -12}, {Presence, 22}, {Air, 25}}},
        {"Narrador", {{Clean, 80}, {Rumble, 30}, {DeEss, 40}, {Gate, 20}, {Squeeze, 65}, {Level, 1}, {Bass, 30}, {Middle, -12}, {Presence, 15}, {Pitch, -10}, {Throat, -14}}},
        {"Voz grossa", {{Clean, 60}, {Rumble, 25}, {Gate, 20}, {Squeeze, 40}, {Level, 1}, {Pitch, -40}, {Throat, -38}, {Bass, 15}}},
        {"Voz fina", {{Clean, 60}, {Rumble, 50}, {Gate, 20}, {Squeeze, 40}, {Level, 1}, {Pitch, 50}, {Throat, 34}}},
        {"Criança", {{Clean, 60}, {Rumble, 60}, {Gate, 20}, {Squeeze, 40}, {Level, 1}, {Pitch, 75}, {Throat, 62}}},
        {"Esquilo", {{Clean, 60}, {Rumble, 70}, {Gate, 20}, {Squeeze, 40}, {Level, 1}, {Pitch, 120}, {Throat, 100}}},
        {"Gigante", {{Clean, 60}, {Gate, 20}, {Squeeze, 50}, {Level, 1}, {Pitch, -80}, {Throat, -80}, {Bass, 30}, {Reverb, 14}, {Room, 60}}},
        {"Monstro", {{Clean, 60}, {Gate, 20}, {Squeeze, 60}, {Level, 1}, {Pitch, -110}, {Throat, -62}, {Drive, 42}, {Bass, 25}, {Chorus, 30}, {Reverb, 16}, {Room, 70}}},
        {"Robô", {{Clean, 60}, {Gate, 20}, {Squeeze, 60}, {Level, 1}, {Robot, 100}, {Presence, 25}, {Flanger, 25}}},
        {"Extraterrestre", {{Clean, 60}, {Gate, 20}, {Squeeze, 50}, {Level, 1}, {Pitch, 40}, {Throat, -45}, {Ring, 45}, {Flanger, 45}}},
        {"Telefone", {{Clean, 60}, {Gate, 20}, {Squeeze, 70}, {Level, 1}, {Narrow, 100}, {Drive, 18}}},
        {"Rádio antigo", {{Clean, 60}, {Gate, 20}, {Squeeze, 80}, {Level, 1}, {Narrow, 70}, {Drive, 45}, {Middle, 30}}},
        {"Megafone", {{Clean, 60}, {Gate, 20}, {Squeeze, 90}, {Level, 1}, {Narrow, 85}, {Drive, 75}, {Echo, 14}, {EchoTime, 20}}},
        {"Caverna", {{Clean, 70}, {Rumble, 40}, {Gate, 20}, {Squeeze, 35}, {Level, 1}, {Echo, 34}, {EchoTime, 55}, {Reverb, 45}, {Room, 85}}},
        {"Catedral", {{Clean, 75}, {Rumble, 45}, {Gate, 20}, {Squeeze, 30}, {Level, 1}, {Reverb, 60}, {Room, 100}}},
        {"Casa de banho", {{Clean, 70}, {Rumble, 45}, {Gate, 20}, {Squeeze, 30}, {Level, 1}, {Reverb, 42}, {Room, 8}, {Presence, 15}}},
        {"Fantasma", {{Clean, 70}, {Gate, 20}, {Squeeze, 40}, {Level, 1}, {Pitch, 20}, {Throat, 25}, {Chorus, 70}, {Reverb, 70}, {Room, 90}, {Echo, 25}, {EchoTime, 70}, {Bass, -60}}},
        {"Várias vozes", {{Clean, 65}, {Rumble, 40}, {Gate, 20}, {Squeeze, 40}, {Level, 1}, {Chorus, 85}, {Reverb, 14}, {Room, 35}}},
    };
    return all;
}
inline Recipe recipeOf(int i) { Recipe r; if (i >= 0 && i < static_cast<int>(ready().size())) for (const auto& [k, x] : ready()[static_cast<size_t>(i)].set) r[k] = static_cast<int16_t>(x); return r; }

}  // namespace studio::vocal
