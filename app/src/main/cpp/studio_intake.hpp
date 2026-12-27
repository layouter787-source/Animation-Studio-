// O que fazer com uma imagem, uma sequência ou um vídeo que se importa: que formato tem, quantos frames dá, que imagem do vídeo se vê em
// cada frame e onde fica na folha. Só contas; quem lê os ficheiros é outro.
#pragma once
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace studio::intake {

/** Para onde serve este tamanho, dito como as pessoas o conhecem. */
inline const char* formatName(int w, int h) {
    if (w < 1 || h < 1) return "Livre";
    static constexpr struct { float ratio; const char* name; } kAll[] = {
        {9.f / 16.f, "TikTok, Reels e Shorts"}, {16.f / 9.f, "YouTube"}, {1.f, "Quadrado"}, {4.f / 5.f, "Publicação do Instagram"},
        {4.f / 3.f, "Clássico 4:3"}, {3.f / 4.f, "Retrato 3:4"}, {21.f / 9.f, "Cinema"}};
    const float r = static_cast<float>(w) / h;
    for (const auto& f : kAll) if (std::fabs(r / f.ratio - 1.f) < 0.02f) return f.name;
    return "Livre";
}

/** A folha para uma imagem deste tamanho: igual, com lados pares (os vídeos só os aceitam assim) e nunca acima de [most]. */
inline std::pair<int, int> sheetFor(int w, int h, int most = 3840) {
    const double k = std::min(1.0, static_cast<double>(most) / std::max(1, std::max(w, h)));
    const auto even = [&](int v) { return std::max(2, 2 * static_cast<int>(std::lround(v * k / 2))); };
    return {even(w), even(h)};
}

/** Quanto dura cada imagem, em geral: a do meio entre todas as distâncias, para uma falha não enganar. 0 = não se sabe. */
inline double stepUs(const std::vector<int64_t>& times) {
    std::vector<int64_t> d;
    for (size_t i = 1; i < times.size(); ++i) if (times[i] > times[i - 1]) d.push_back(times[i] - times[i - 1]);
    if (d.empty()) return 0;
    std::sort(d.begin(), d.end());
    // os tempos vêm arredondados (33333, 33334, 33333): a média das que andam perto da do meio
    const int64_t mid = d[d.size() / 2];
    double sum = 0; int n = 0;
    for (const int64_t v : d) if (std::llabs(v - mid) * 10 <= mid) { sum += static_cast<double>(v); ++n; }
    return sum / n;
}

/** Frames por segundo do projeto para um vídeo: 29,97 dá 30, 23,976 dá 24. */
inline int fpsFor(const std::vector<int64_t>& times) {
    const double step = stepUs(times);
    return step <= 0 ? 24 : std::max(1, std::min(60, static_cast<int>(std::lround(1e6 / step))));
}

/**
 * Que imagem do vídeo se vê em cada frame. [times]: o instante de cada imagem (us, por ordem de se verem). Nem todos os vídeos andam certos:
 * os de telemóvel abrandam com pouca luz. Por isso conta o instante e não a ordem, e o vídeo dura o mesmo em qualquer velocidade.
 */
inline std::vector<int> framesOf(const std::vector<int64_t>& times, int fps) {
    std::vector<int> out;
    if (times.empty() || fps < 1) return out;
    double step = stepUs(times);
    if (step <= 0) step = 1e6 / fps;
    const double start = static_cast<double>(times.front()), whole = static_cast<double>(times.back()) - start + step;
    // um vídeo de 29,97 num projeto de 30 é a mesma coisa: imagem a imagem, sem repetir nem saltar nenhuma
    const double rate = 1e6 / step;
    const bool same = std::fabs(rate / fps - 1.0) < 0.002;
    const double tick = same ? step : 1e6 / fps;
    const long n = std::max(1l, std::lround(whole / tick));
    out.reserve(static_cast<size_t>(n));
    size_t at = 0;
    for (long k = 0; k < n; ++k) {
        const double t = start + (k + 0.5) * tick;  // a meio do frame: os arredondamentos dos tempos não mudam a escolha
        while (at + 1 < times.size() && static_cast<double>(times[at + 1]) <= t) ++at;
        out.push_back(static_cast<int>(at));
    }
    return out;
}

/** Onde fica na folha, sem deformar. [fill]: tapa a folha toda (corta o que sobra); senão cabe inteira. */
struct Spot { float scale = 1.f, x = 0.f, y = 0.f; };
inline Spot spotFor(int w, int h, int sheetW, int sheetH, bool fill = false) {
    Spot s;
    if (w < 1 || h < 1) return s;
    const float a = static_cast<float>(sheetW) / w, b = static_cast<float>(sheetH) / h;
    s.scale = fill ? std::max(a, b) : std::min(a, b);
    s.x = (sheetW - w * s.scale) * 0.5f;
    s.y = (sheetH - h * s.scale) * 0.5f;
    return s;
}

/** Ficheiros numerados do mesmo nome ("cena_001.png", "cena_002.png"). [frames]: que ficheiro se vê em cada frame. */
struct Sequence { std::string name; std::vector<int> files, frames; int missing = 0; };

/** Junta em sequências o que se escolheu. Um número que falta segura a imagem anterior; um salto grande não é falha, é outra numeração. */
inline std::vector<Sequence> sequences(const std::vector<std::string>& names) {
    std::map<std::pair<std::string, std::string>, std::vector<std::pair<int64_t, int>>> groups;
    std::vector<std::pair<std::string, std::string>> order;
    for (size_t i = 0; i < names.size(); ++i) {
        const std::string& n = names[i];
        const size_t dot = n.rfind('.');
        const size_t end = dot == std::string::npos || dot == 0 ? n.size() : dot;
        size_t from = end;
        while (from > 0 && end - from < 15 && std::isdigit(static_cast<unsigned char>(n[from - 1]))) --from;
        std::string ext = n.substr(end);
        for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        // sem número no fim, cada ficheiro é o seu
        const std::pair<std::string, std::string> key = from == end ? std::make_pair("\1" + n, ext) : std::make_pair(n.substr(0, from), ext);
        if (!groups.count(key)) order.push_back(key);
        groups[key].push_back({from == end ? 0 : std::stoll(n.substr(from, end - from)), static_cast<int>(i)});
    }
    std::vector<Sequence> out;
    for (const auto& key : order) {
        auto& g = groups[key];
        std::stable_sort(g.begin(), g.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        Sequence s;
        s.name = key.first[0] == '\1' ? key.first.substr(1, key.first.size() - 1 - key.second.size()) : key.first;
        while (!s.name.empty() && std::string(" _-.(").find(s.name.back()) != std::string::npos) s.name.pop_back();
        const int64_t span = g.back().first - g.front().first + 1;
        const bool holes = span <= static_cast<int64_t>(g.size()) * 2;  // com mais buracos do que imagens não é uma sequência com falhas
        for (size_t i = 0; i < g.size(); ++i) {
            const int64_t skipped = i && holes ? std::max<int64_t>(0, g[i].first - g[i - 1].first - 1) : 0;
            for (int64_t k = 0; k < skipped; ++k) s.frames.push_back(g[i - 1].second);
            s.missing += static_cast<int>(skipped);
            s.files.push_back(g[i].second);
            s.frames.push_back(g[i].second);
        }
        out.push_back(std::move(s));
    }
    return out;
}

}  // namespace studio::intake
