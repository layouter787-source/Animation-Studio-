#pragma once
/**
 * As listas de pincéis que são da pessoa: os usados há pouco e os guardados com um tamanho e uma opacidade seus. E a pesquisa por
 * nome, que não liga a acentos nem a maiúsculas. Só contas e texto; quem desenha é studio_ui.hpp.
 */
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

#include "studio_library.hpp"
#include "studio_tune.hpp"

namespace studio::brushlist {

constexpr size_t kRecents = 12, kMine = 40;

/** Texto em minúsculas e sem acentos (UTF-8, letras latinas). */
inline std::string fold(const std::string& s) {
    static constexpr const char* kLatin = "aaaaaaaceeeeiiiidnooooo*ouuuuypsaaaaaaaceeeeiiiidnooooo/ouuuuypy";  // U+00C0 a U+00FF
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c == 0xC3 && i + 1 < s.size()) out += kLatin[static_cast<unsigned char>(s[++i]) & 63];
        else if (c >= 'A' && c <= 'Z') out += static_cast<char>(c + 32);
        else out += static_cast<char>(c);
    }
    return out;
}

/** Todas as palavras de [query] aparecem no nome ou na categoria. Uma pesquisa vazia aceita tudo. */
inline bool matches(const std::string& name, const std::string& category, const std::string& query) {
    const std::string in = fold(name) + ' ' + fold(category), q = fold(query);
    for (size_t at = 0; at < q.size();) {
        const size_t end = std::min(q.find(' ', at), q.size());
        if (end > at && in.find(q.substr(at, end - at)) == std::string::npos) return false;
        at = end + 1;
    }
    return true;
}

/** Um pincel guardado: qual é (vazio = o de base) e os números da pessoa. */
struct Mine {
    std::string id;
    float width = 0, opacity = 1;
    bool operator==(const Mine& o) const { return id == o.id && width == o.width && opacity == o.opacity; }
};

/** As listas de uma ferramenta (a caneta e a borracha têm cada uma as suas), da mais recente para a mais antiga. */
struct Lists {
    std::vector<std::string> recent;
    std::vector<Mine> mine;
    std::map<std::string, tune::Ref> tunes;  // os pincéis afinados pela pessoa

    tune::Ref tuneOf(const std::string& id) const { const auto it = tunes.find(id); return it == tunes.end() ? nullptr : it->second; }

    void used(const std::string& id) {
        recent.erase(std::remove(recent.begin(), recent.end(), id), recent.end());
        recent.insert(recent.begin(), id);
        if (recent.size() > kRecents) recent.resize(kRecents);
    }
    /** false se já lá estava igual. */
    bool keep(const Mine& m) {
        if (std::find(mine.begin(), mine.end(), m) != mine.end()) return false;
        mine.insert(mine.begin(), m);
        if (mine.size() > kMine) mine.resize(kMine);
        return true;
    }
    void remove(size_t i) { if (i < mine.size()) mine.erase(mine.begin() + static_cast<std::ptrdiff_t>(i)); }
};

/** Grava as listas da caneta e da borracha. Escreve ao lado e troca no fim: se faltar a luz a meio, fica o ficheiro antigo. */
inline bool save(const std::string& path, const Lists& pen, const Lists& rubber) {
    const std::string part = path + ".novo";
    std::FILE* f = std::fopen(part.c_str(), "w");
    if (!f) return false;
    auto name = [](const std::string& id) { return id.empty() ? "-" : id.c_str(); };
    for (const Lists* l : {&pen, &rubber}) {
        const int e = l == &rubber ? 1 : 0;
        for (const std::string& id : l->recent) std::fprintf(f, "u %d %s 0 0\n", e, name(id));
        for (const Mine& m : l->mine) std::fprintf(f, "m %d %s %.1f %.2f\n", e, name(m.id), static_cast<double>(m.width), static_cast<double>(m.opacity));
        for (const auto& t : l->tunes) {
            std::fprintf(f, "t %d %s 0 0", e, name(t.first));
            for (const float v : t.second->v) std::fprintf(f, " %.4g", static_cast<double>(v));
            std::fprintf(f, "\n");
        }
    }
    const bool ok = std::fflush(f) == 0 && !std::ferror(f);
    std::fclose(f);
    return ok && std::rename(part.c_str(), path.c_str()) == 0;
}

/** Lê as listas; salta linhas estragadas e pincéis que esta versão não conhece. */
inline void load(const std::string& path, Lists* pen, Lists* rubber) {
    *pen = Lists{}; *rubber = Lists{};
    std::FILE* f = std::fopen(path.c_str(), "r");
    if (!f) return;
    char line[512];
    while (std::fgets(line, sizeof line, f)) {
        char kind = 0, id[64] = "";
        int e = 0;
        float w = 0, o = 0;
        int read = 0;
        if (std::sscanf(line, "%c %d %63s %f %f%n", &kind, &e, id, &w, &o, &read) != 5) continue;
        const std::string real = std::string(id) == "-" ? std::string() : id;
        const library::Brush* b = library::find(real.c_str());
        if (!real.empty() && (!b || (b->category == library::ERASER) != (e == 1))) continue;
        Lists& l = e == 1 ? *rubber : *pen;
        if (kind == 'u' && l.recent.size() < kRecents && std::find(l.recent.begin(), l.recent.end(), real) == l.recent.end()) l.recent.push_back(real);
        if (kind == 't') {
            auto t = std::make_shared<tune::Tune>();
            const char* at = line + read;
            for (int i = 0; i < tune::kCount; ++i) {
                char* end = nullptr;
                const float v = std::strtof(at, &end);
                if (end == at) break;
                t->set(i, v);
                at = end;
            }
            l.tunes[real] = std::move(t);
        }
        if (kind == 'm' && l.mine.size() < kMine && w > 0.f && w <= 1000.f && o > 0.f && o <= 1.f) l.mine.push_back({real, w, o});
    }
    std::fclose(f);
}

}  // namespace studio::brushlist
