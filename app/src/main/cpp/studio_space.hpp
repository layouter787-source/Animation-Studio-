// Um cenário 3D que outra app mandou para esta, lido e pronto a entrar no filme.
#pragma once
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "studio_media.hpp"
#include "studio_scenery.hpp"

namespace studio::media {

class Space : public Reel {
public:
    std::vector<uint8_t> file;
    scenery::Opened opened;
    bool space() const override { return true; }
    bool load(size_t, Loaded*) override { return false; }

    /** Abre [path], se for um cenário (mesmo que depois não se consiga ler: [opened] diz porquê). Nulo = é outra coisa. */
    static std::shared_ptr<Space> open(const std::string& path, const std::string& called) {
        std::unique_ptr<std::FILE, int (*)(std::FILE*)> f(std::fopen(path.c_str(), "rb"), &std::fclose);
        if (!f) return nullptr;
        std::fseek(f.get(), 0, SEEK_END);
        const long n = std::ftell(f.get());
        std::rewind(f.get());
        std::vector<uint8_t> head(static_cast<size_t>(std::max(0l, std::min(n, 4096l))));
        if (n < 16 || std::fread(head.data(), 1, head.size(), f.get()) != head.size() || !is(path, head, static_cast<uint64_t>(n))) return nullptr;
        auto s = std::make_shared<Space>();
        s->name = called;
        if (static_cast<uint64_t>(n) > scenery::kMost) { s->opened.trouble = world::Trouble::Huge; return s; }
        std::rewind(f.get());
        s->file.resize(static_cast<size_t>(n));
        if (std::fread(s->file.data(), 1, s->file.size(), f.get()) != s->file.size()) { s->opened.trouble = world::Trouble::Broken; return s; }
        s->opened = scenery::open(s->file);
        return s;
    }

private:
    static bool is(const std::string& path, const std::vector<uint8_t>& h, uint64_t whole) {
        if (!std::memcmp(h.data(), "glTF", 4)) return true;
        if (h[1] == 'K' && h[2] == 3 && h[3] == 4) {
            if (h[0] != 'P') return true;  // Prisma
            zip::Archive z;
            if (!z.open(path)) return false;
            for (const zip::Entry& e : z.list()) for (const char* kind : {".glb", ".gltf", ".obj", ".stl", ".prisma", ".proj"}) if (scenery::ends(scenery::lower(e.name), kind)) return true;
            return false;
        }
        if (h.size() >= 84) { uint32_t c; std::memcpy(&c, &h[80], 4); if (c > 0 && whole == 84 + uint64_t{c} * 50) return true; }
        for (const uint8_t c : h) if (c < 9) return false;  // o resto é texto
        const std::string s(h.begin(), h.end());
        const size_t at = s.find_first_not_of("\xEF\xBB\xBF \t\r\n");
        return at != std::string::npos && (s[at] == '{' ? s.find("\"") != std::string::npos : s.compare(at, 5, "solid") == 0 || s.compare(at, 1, "#") == 0 || s.compare(at, 2, "v ") == 0 || s.compare(at, 2, "o ") == 0 || s.compare(at, 2, "g ") == 0 || s.compare(at, 6, "mtllib") == 0);
    }
};

}  // namespace studio::media
