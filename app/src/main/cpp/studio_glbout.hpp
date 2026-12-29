// Escreve um cenário (studio_world.hpp) num ficheiro GLB, o formato que as outras apps de 3D também leem. É por aqui que uma cena feita na app entra num
// projeto 2D, e que se exporta. Formas, cores, materiais, câmaras e animação; o que se modela aqui ainda não traz imagens nem ossos.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "studio_world.hpp"

namespace studio::glb {

namespace detail {
inline std::string number(float v) { char b[32]; std::snprintf(b, sizeof b, "%.9g", static_cast<double>(v)); for (char& c : b) if (c == ',') c = '.'; return b; }
template <class T> std::string list(const T& v) { std::string s = "["; bool first = true; for (const float x : v) { if (!first) s += ','; s += number(x); first = false; } return s + "]"; }
inline std::string text(const std::string& s) {
    std::string o = "\"";
    for (const char c : s) {
        if (c == '"' || c == '\\') { o += '\\'; o += c; }
        else if (static_cast<unsigned char>(c) < 0x20) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", static_cast<unsigned>(static_cast<unsigned char>(c))); o += b; }
        else o += c;
    }
    return o + "\"";
}
inline void u32(std::vector<uint8_t>& v, uint32_t x) { for (int i = 0; i < 4; ++i) v.push_back(static_cast<uint8_t>(x >> (8 * i))); }
}  // namespace detail

inline std::vector<uint8_t> write(const world::World& w) {
    using detail::number;
    std::vector<uint8_t> bin;
    std::string views, access, meshes, nodes, roots, paints;
    int count = 0;
    const auto more = [](std::string& s, const std::string& x) { if (!s.empty()) s += ','; s += x; };
    /** Junta uma lista ao fim dos números; devolve o número dela. */
    const auto put = [&](const void* p, size_t bytes, size_t many, const char* type, int kind, int target, const std::string& extra) {
        const size_t at = bin.size();
        bin.resize(at + bytes);
        if (bytes) std::memcpy(&bin[at], p, bytes);
        more(views, "{\"buffer\":0,\"byteOffset\":" + std::to_string(at) + ",\"byteLength\":" + std::to_string(bytes) + (target ? ",\"target\":" + std::to_string(target) : std::string()) + "}");
        more(access, "{\"bufferView\":" + std::to_string(count) + ",\"componentType\":" + std::to_string(kind) + ",\"count\":" + std::to_string(many) + ",\"type\":\"" + type + "\"" + extra + "}");
        return count++;
    };
    for (const world::Material& m : w.materials) {
        more(paints, std::string("{\"pbrMetallicRoughness\":{\"baseColorFactor\":") + detail::list(m.color) + ",\"metallicFactor\":" + number(m.metal) + ",\"roughnessFactor\":" + number(m.rough) + "},\"emissiveFactor\":" + detail::list(m.glow) +
                         (m.glass ? ",\"alphaMode\":\"BLEND\"" : "") + (m.bothSides ? ",\"doubleSided\":true" : "") + "}");
    }
    for (const auto& one : w.meshes) {
        const world::Mesh& mesh = *one;
        std::string parts;
        for (const world::Part& p : mesh.parts) {
            world::Vec lo = p.at[0], hi = lo;
            for (const world::Vec& v : p.at) { lo = {std::min(lo.x, v.x), std::min(lo.y, v.y), std::min(lo.z, v.z)}; hi = {std::max(hi.x, v.x), std::max(hi.y, v.y), std::max(hi.z, v.z)}; }
            const int at = put(p.at.data(), p.at.size() * 12, p.at.size(), "VEC3", 5126, 34962, ",\"min\":" + detail::list(std::vector<float>{lo.x, lo.y, lo.z}) + ",\"max\":" + detail::list(std::vector<float>{hi.x, hi.y, hi.z}));
            const int normal = p.normal.size() == p.at.size() ? put(p.normal.data(), p.normal.size() * 12, p.normal.size(), "VEC3", 5126, 34962, "") : -1;
            const int index = put(p.index.data(), p.index.size() * 4, p.index.size(), "SCALAR", 5125, 34963, "");
            more(parts, "{\"attributes\":{\"POSITION\":" + std::to_string(at) + (normal >= 0 ? ",\"NORMAL\":" + std::to_string(normal) : "") + "},\"indices\":" + std::to_string(index) + (p.material >= 0 ? ",\"material\":" + std::to_string(p.material) : "") + "}");
        }
        more(meshes, "{\"name\":" + detail::text(mesh.name) + ",\"primitives\":[" + parts + "]}");
    }
    for (size_t i = 0; i < w.nodes.size(); ++i) {
        const world::Node& n = w.nodes[i];
        std::string kids;
        for (size_t k = 0; k < w.nodes.size(); ++k) if (w.nodes[k].parent == static_cast<int>(i)) more(kids, std::to_string(k));
        const world::Turn t = world::unit(n.place.turn);
        more(nodes, "{\"name\":" + detail::text(n.name) + ",\"translation\":" + detail::list(std::vector<float>{n.place.at.x, n.place.at.y, n.place.at.z}) + ",\"rotation\":" + detail::list(std::vector<float>{t.x, t.y, t.z, t.w}) + ",\"scale\":" +
                        detail::list(std::vector<float>{n.place.size.x, n.place.size.y, n.place.size.z}) + (n.mesh >= 0 ? ",\"mesh\":" + std::to_string(n.mesh) : "") + (n.lens >= 0 ? ",\"camera\":" + std::to_string(n.lens) : "") + (kids.empty() ? "" : ",\"children\":[" + kids + "]") + "}");
        if (n.parent < 0) more(roots, std::to_string(i));
    }
    std::string lenses, clips;
    for (const world::Lens& l : w.lenses) more(lenses, "{\"type\":\"perspective\",\"perspective\":{\"yfov\":" + number(l.yfov) + ",\"znear\":" + number(l.near) + (l.far > l.near ? ",\"zfar\":" + number(l.far) : "") + "}}");
    for (const world::Clip& c : w.clips) {
        std::string samplers, channels;
        int n = 0, times = -1;
        const std::vector<float>* last = nullptr;
        for (const world::Track& t : c.tracks) {
            if (t.times.empty() || t.node < 0) continue;
            if (!last || *last != t.times) times = put(t.times.data(), t.times.size() * 4, t.times.size(), "SCALAR", 5126, 0, ",\"min\":[" + number(t.times.front()) + "],\"max\":[" + number(t.times.back()) + "]");
            last = &t.times;
            const size_t each = t.what == world::Track::Turned ? 4 : 3;
            std::vector<float> v;
            for (const auto& i : t.values) v.insert(v.end(), i.begin(), i.begin() + static_cast<std::ptrdiff_t>(each));
            const int to = put(v.data(), v.size() * 4, t.values.size(), each == 4 ? "VEC4" : "VEC3", 5126, 0, "");
            more(samplers, "{\"input\":" + std::to_string(times) + ",\"output\":" + std::to_string(to) + ",\"interpolation\":\"" + (t.how == world::Track::Step ? "STEP" : t.how == world::Track::Curve ? "CUBICSPLINE" : "LINEAR") + "\"}");
            more(channels, "{\"sampler\":" + std::to_string(n++) + ",\"target\":{\"node\":" + std::to_string(t.node) + ",\"path\":\"" + (t.what == world::Track::At ? "translation" : t.what == world::Track::Turned ? "rotation" : "scale") + "\"}}");
        }
        if (n) more(clips, "{\"name\":" + detail::text(c.name) + ",\"samplers\":[" + samplers + "],\"channels\":[" + channels + "]}");
    }
    std::string json = "{\"asset\":{\"version\":\"2.0\",\"generator\":\"Animation Studio\"},\"scene\":0,\"scenes\":[{" + (roots.empty() ? std::string() : "\"nodes\":[" + roots + "]") + "}]";
    const auto list = [&](const char* name, const std::string& s) { if (!s.empty()) json += std::string(",\"") + name + "\":[" + s + "]"; };
    list("nodes", nodes); list("meshes", meshes); list("materials", paints); list("cameras", lenses); list("animations", clips); list("accessors", access); list("bufferViews", views);
    if (!bin.empty()) json += ",\"buffers\":[{\"byteLength\":" + std::to_string(bin.size()) + "}]";
    json += "}";
    while (json.size() % 4) json += ' ';
    while (bin.size() % 4) bin.push_back(0);
    std::vector<uint8_t> out{'g', 'l', 'T', 'F'};
    detail::u32(out, 2);
    detail::u32(out, static_cast<uint32_t>(20 + json.size() + (bin.empty() ? 0 : 8 + bin.size())));
    detail::u32(out, static_cast<uint32_t>(json.size()));
    detail::u32(out, 0x4E4F534Au);
    out.insert(out.end(), json.begin(), json.end());
    if (!bin.empty()) { detail::u32(out, static_cast<uint32_t>(bin.size())); detail::u32(out, 0x004E4942u); out.insert(out.end(), bin.begin(), bin.end()); }
    return out;
}

}  // namespace studio::glb
