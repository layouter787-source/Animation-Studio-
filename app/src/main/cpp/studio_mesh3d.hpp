// Lê cenários 3D em OBJ (com as cores do MTL ao lado) e em STL. Só têm formas: não mexem nem trazem câmara.
#pragma once
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <tuple>

#include "studio_gltf.hpp"
#include "studio_world.hpp"

namespace studio::world {

/** Uma cor de ecrã (0 a 1) em luz. */
inline float light(float v) { v = std::max(0.f, std::min(1.f, v)); return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f); }

namespace detail {
/** As linhas de um texto, já em palavras. Uma barra no fim da linha continua na seguinte. */
class Lines {
public:
    Lines(const uint8_t* d, size_t n) : p_(reinterpret_cast<const char*>(d)), end_(p_ + n) {}
    bool next() {
        if (p_ >= end_) return false;
        words_.clear();
        for (bool more = true; more && p_ < end_;) {
            const char* e = static_cast<const char*>(std::memchr(p_, '\n', static_cast<size_t>(end_ - p_)));
            if (!e) e = end_;
            const char* z = e;
            while (z > p_ && blank(z[-1])) --z;
            more = z > p_ && z[-1] == '\\';
            if (more) --z;
            for (const char* q = p_; q < z;) {
                while (q < z && blank(*q)) ++q;
                const char* s = q;
                while (q < z && !blank(*q)) ++q;
                if (q > s) words_.push_back({s, static_cast<size_t>(q - s)});
            }
            line_ = {p_, static_cast<size_t>(z - p_)};
            p_ = e < end_ ? e + 1 : end_;
        }
        return true;
    }
    size_t size() const { return words_.size(); }
    bool is(const char* s) const { return !words_.empty() && words_[0].second == std::strlen(s) && std::memcmp(words_[0].first, s, words_[0].second) == 0; }
    std::string word(size_t i) const { return i < words_.size() ? std::string(words_[i].first, words_[i].second) : std::string(); }
    /** O resto da linha, a contar da palavra [i]: os nomes podem ter espaços. */
    std::string rest(size_t i) const { return i < words_.size() ? std::string(words_[i].first, static_cast<size_t>(words_.back().first + words_.back().second - words_[i].first)) : std::string(); }
    float num(size_t i, float other = 0) const {
        if (i >= words_.size() || words_[i].second > 60) return other;
        char b[64];
        std::memcpy(b, words_[i].first, words_[i].second);
        b[words_[i].second] = 0;
        char* e = nullptr;
        const float v = std::strtof(b, &e);
        return e == b || !std::isfinite(v) ? other : v;
    }
private:
    static bool blank(char c) { return c == ' ' || c == '\t' || c == '\r'; }
    const char *p_, *end_;
    std::vector<std::pair<const char*, size_t>> words_;
    std::pair<const char*, size_t> line_;
};
/** Um cenário com uma só coisa. */
inline Loaded alone(std::shared_ptr<World> w, Mesh mesh, const Place& place = {}) {
    mesh.parts.erase(std::remove_if(mesh.parts.begin(), mesh.parts.end(), [](const Part& p) { return p.index.empty(); }), mesh.parts.end());
    for (Part& p : mesh.parts) facet(p);
    w->meshes.push_back(std::make_shared<const world::Mesh>(std::move(mesh)));
    Node o;
    o.mesh = 0;
    o.place = place;
    w->nodes.push_back(o);
    if (!w->triangles()) return {nullptr, Trouble::Empty};
    if (w->triangles() > kMostTriangles) return {nullptr, Trouble::Huge};
    return {std::move(w), Trouble::None};
}
}  // namespace detail

inline Loaded readObj(const uint8_t* data, size_t n, const gltf::Beside& beside = {}) {
    auto w = std::make_shared<World>();
    std::vector<Vec> at, normal;
    std::vector<std::array<float, 4>> tint;
    std::vector<std::array<float, 2>> uv;
    std::map<std::string, int> named;
    using Corner = std::tuple<int, int, int>;
    struct Building { Part part; std::map<Corner, uint32_t> seen; bool bare = false, painted = false; };
    std::map<int, Building> all;
    int now = -1;
    size_t corners = 0;
    bool colored = false;
    const auto paint = [&](const std::string& file) {
        std::vector<uint8_t> d;
        if (!beside || !beside(file, &d)) return;  // sem as cores ainda se vê a forma
        detail::Lines L(d.data(), d.size());
        Material *m = nullptr, *told = nullptr;  // [told]: já disse a rugosidade, e a maneira antiga não conta
        std::map<std::string, int> pictures;
        while (L.next()) {
            if (L.is("newmtl")) {
                named[L.rest(1)] = static_cast<int>(w->materials.size());
                w->materials.emplace_back();
                m = &w->materials.back();
                told = nullptr;
                m->name = L.rest(1);
                m->bothSides = true;  // o OBJ não diz para que lado se vê
                m->color = {light(0.8f), light(0.8f), light(0.8f), 1};
            } else if (!m) continue;
            else if (L.is("Kd")) for (size_t i = 0; i < 3; ++i) m->color[i] = std::max(0.f, std::min(1.f, L.num(i + 1, m->color[i])));
            else if (L.is("Ke")) for (size_t i = 0; i < 3; ++i) m->glow[i] = std::max(0.f, L.num(i + 1));
            else if (L.is("Pm")) m->metal = std::max(0.f, std::min(1.f, L.num(1)));
            else if (L.is("Pr")) { m->rough = std::max(0.f, std::min(1.f, L.num(1, 0.75f))); told = m; }
            else if (L.is("Ns") && told != m) m->rough = std::max(0.1f, std::sqrt(2.f / (std::max(0.f, L.num(1)) + 2.f)));
            else if (L.is("d") || L.is("Tr")) { const float v = std::max(0.f, std::min(1.f, L.num(L.size() - 1, 1))); m->color[3] = L.is("d") ? v : 1 - v; m->glass = m->color[3] < 1; }
            else if (L.is("map_Kd")) {
                size_t i = 1;  // as opções vêm antes do nome
                while (i + 1 < L.size() && L.word(i)[0] == '-') { ++i; while (i + 1 < L.size() && (L.word(i) == "on" || L.word(i) == "off" || L.word(i).find_first_not_of("0123456789.-+e") == std::string::npos)) ++i; }
                std::string name = L.rest(i);
                std::replace(name.begin(), name.end(), '\\', '/');
                const auto had = pictures.find(name);
                if (had != pictures.end()) m->picture = had->second;
                else {
                    Picture p;
                    if (!beside(name, &p.file) && !beside(name.substr(name.rfind('/') + 1), &p.file)) continue;
                    m->picture = pictures[name] = static_cast<int>(w->pictures.size());
                    w->pictures.push_back(std::move(p));
                }
                m->color = {1, 1, 1, m->color[3]};
            }
        }
    };
    detail::Lines L(data, n);
    const auto pick = [](const char*& p, size_t have) {  // conta a partir de 1, ou do fim se for negativo; -1 = não há
        char* e = nullptr;
        const long v = std::strtol(p, &e, 10);
        if (e == p) return -1;
        p = e;
        const long i = v > 0 ? v - 1 : static_cast<long>(have) + v;
        return i >= 0 && i < static_cast<long>(have) ? static_cast<int>(i) : -2;
    };
    while (L.next()) {
        if (L.is("v")) {
            if (at.size() >= kMostVertices) return {nullptr, Trouble::Huge};
            at.push_back({L.num(1), L.num(2), L.num(3)});
            const bool c = L.size() >= 7;
            colored = colored || c;
            tint.push_back({c ? light(L.num(4)) : 1, c ? light(L.num(5)) : 1, c ? light(L.num(6)) : 1, 1});
        } else if (L.is("vt")) { if (uv.size() >= kMostVertices) return {nullptr, Trouble::Huge}; uv.push_back({L.num(1), 1 - L.num(2)}); }
        else if (L.is("vn")) { if (normal.size() >= kMostVertices) return {nullptr, Trouble::Huge}; normal.push_back(unit(Vec{L.num(1), L.num(2), L.num(3)})); }
        else if (L.is("mtllib")) paint(L.rest(1));
        else if (L.is("usemtl")) { const auto it = named.find(L.rest(1)); now = it == named.end() ? -1 : it->second; }
        else if (L.is("f")) {
            Building& b = all[now];
            b.part.material = now;
            std::vector<uint32_t> face;
            for (size_t i = 1; i < L.size(); ++i) {
                const std::string s = L.word(i);
                const char* p = s.c_str();
                const int v = pick(p, at.size());
                int t = -1, q = -1;
                if (*p == '/') { ++p; if (*p != '/') t = pick(p, uv.size()); if (*p == '/') { ++p; q = pick(p, normal.size()); } }
                if (v < 0 || t < -1 || q < -1) return {nullptr, Trouble::Broken};
                const auto put = b.seen.emplace(Corner{v, t, q}, static_cast<uint32_t>(b.part.at.size()));
                if (put.second) {
                    if (++corners > kMostVertices) return {nullptr, Trouble::Huge};
                    b.part.at.push_back(at[static_cast<size_t>(v)]);
                    b.part.tint.push_back(tint[static_cast<size_t>(v)]);
                    b.part.uv.push_back(t < 0 ? std::array<float, 2>{0, 0} : uv[static_cast<size_t>(t)]);
                    b.part.normal.push_back(q < 0 ? Vec{} : normal[static_cast<size_t>(q)]);
                    b.bare = b.bare || q < 0;
                    b.painted = b.painted || t >= 0;
                }
                face.push_back(put.first->second);
            }
            for (size_t i = 2; i < face.size(); ++i) b.part.index.insert(b.part.index.end(), {face[0], face[i - 1], face[i]});
        }
    }
    if (w->materials.empty() || all.count(-1)) {  // o que não tem cor
        Material m;
        m.color = {light(0.8f), light(0.8f), light(0.8f), 1};
        m.bothSides = true;
        if (colored) m.color = {1, 1, 1, 1};
        w->materials.push_back(m);
    }
    Mesh mesh;
    for (auto& b : all) {
        if (b.first < 0) b.second.part.material = static_cast<int>(w->materials.size()) - 1;
        if (b.second.bare) b.second.part.normal.clear();
        if (!b.second.painted) b.second.part.uv.clear();
        if (!colored) b.second.part.tint.clear();
        mesh.parts.push_back(std::move(b.second.part));
    }
    return detail::alone(std::move(w), std::move(mesh));
}

inline bool isBinaryStl(const uint8_t* d, size_t n) { if (n < 84) return false; uint32_t c; std::memcpy(&c, d + 80, 4); return c > 0 && n == 84 + uint64_t{c} * 50; }
inline Loaded readStl(const uint8_t* data, size_t n) {
    auto w = std::make_shared<World>();
    Part p;
    if (isBinaryStl(data, n)) {
        const size_t count = (n - 84) / 50;
        if (count > kMostTriangles) return {nullptr, Trouble::Huge};
        for (size_t i = 0; i < count; ++i) for (size_t k = 0; k < 3; ++k) {
            float v[3];
            std::memcpy(v, data + 84 + i * 50 + 12 + k * 12, 12);
            for (const float x : v) if (!std::isfinite(x)) return {nullptr, Trouble::Broken};
            p.at.push_back({v[0], v[1], v[2]});
        }
    } else {
        detail::Lines L(data, n);
        while (L.next()) if (L.is("vertex")) { if (p.at.size() >= kMostTriangles * 3) return {nullptr, Trouble::Huge}; p.at.push_back({L.num(1), L.num(2), L.num(3)}); }
        p.at.resize(p.at.size() / 3 * 3);
    }
    for (size_t i = 0; i < p.at.size(); ++i) p.index.push_back(static_cast<uint32_t>(i));
    p.material = 0;
    Material m;
    m.color = {light(0.8f), light(0.8f), light(0.8f), 1};
    m.bothSides = true;
    w->materials.push_back(m);
    Mesh mesh;
    mesh.parts.push_back(std::move(p));
    Place up;
    up.turn = {-0.70710678f, 0, 0, 0.70710678f};  // no STL o que está para cima é o Z
    return detail::alone(std::move(w), std::move(mesh), up);
}

}  // namespace studio::world
