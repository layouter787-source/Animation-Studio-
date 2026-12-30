// Escreve um cenário (studio_world.hpp) num ficheiro GLB, o formato que as outras apps de 3D também leem. É por aqui que uma cena feita na app entra num
// projeto 2D, e que se exporta. Formas, cores, materiais com textura, luz, câmaras e animação; o que se modela aqui não traz ossos.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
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
inline std::string base64(const std::vector<uint8_t>& d) {
    static constexpr char kSet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string o;
    o.reserve(d.size() / 3 * 4 + 4);
    for (size_t i = 0; i < d.size(); i += 3) {
        const uint32_t v = static_cast<uint32_t>(d[i]) << 16 | (i + 1 < d.size() ? static_cast<uint32_t>(d[i + 1]) << 8 : 0u) | (i + 2 < d.size() ? d[i + 2] : 0u);
        o += kSet[v >> 18]; o += kSet[v >> 12 & 63]; o += i + 1 < d.size() ? kSet[v >> 6 & 63] : '='; o += i + 2 < d.size() ? kSet[v & 63] : '=';
    }
    return o;
}
inline void u32(std::vector<uint8_t>& v, uint32_t x) { for (int i = 0; i < 4; ++i) v.push_back(static_cast<uint8_t>(x >> (8 * i))); }
}  // namespace detail

/** Uma peça embrulhada em texturas, com um lugar na imagem para cada ponto, que é como as outras apps a sabem ler. */
inline world::Part unfold(const world::Part& p, world::Vec size, float wrap) {
    world::Part o;
    o.material = p.material;
    const world::Vec k = size * (1.f / wrap);
    std::map<std::pair<uint32_t, int>, uint32_t> had;
    for (size_t t = 0; t + 2 < p.index.size(); t += 3) {
        const world::Vec a = p.at[p.index[t]], n = world::cross(p.at[p.index[t + 1]] - a, p.at[p.index[t + 2]] - a);
        int side = 0;
        world::wrapped(a, {n.x / k.x, n.y / k.y, n.z / k.z}, &side);
        for (size_t c = 0; c < 3; ++c) {
            const uint32_t i = p.index[t + c];
            const auto it = had.emplace(std::make_pair(i, side), static_cast<uint32_t>(o.at.size()));
            if (it.second) {
                const world::Vec q{p.at[i].x * k.x, p.at[i].y * k.y, p.at[i].z * k.z};
                int same = 0;
                o.at.push_back(p.at[i]); o.normal.push_back(p.normal[i]);
                o.uv.push_back(world::wrapped(q, {side == 0 ? 1.f : 0.f, side == 1 ? 1.f : 0.f, side == 2 ? 1.f : 0.f}, &same));
            }
            o.index.push_back(it.first->second);
        }
    }
    return o;
}
/** [images]: a par de w.pictures, já em PNG. [text]: em .gltf, que é o mesmo num só ficheiro de texto. */
inline std::vector<uint8_t> write(const world::World& w, const std::vector<std::vector<uint8_t>>& images = {}, bool text = false) {
    using detail::number;
    std::vector<uint8_t> bin;
    std::string views, access, meshes, nodes, roots, paints, pictures, textures;
    int count = 0, view = 0;  // quantas listas há, e quantos pedaços
    const auto more = [](std::string& s, const std::string& x) { if (!s.empty()) s += ','; s += x; };
    /** Junta uma lista ao fim dos números; devolve o número dela. */
    const auto put = [&](const void* p, size_t bytes, size_t many, const char* type, int kind, int target, const std::string& extra) {
        const size_t at = bin.size();
        bin.resize(at + bytes);
        if (bytes) std::memcpy(&bin[at], p, bytes);
        more(views, "{\"buffer\":0,\"byteOffset\":" + std::to_string(at) + ",\"byteLength\":" + std::to_string(bytes) + (target ? ",\"target\":" + std::to_string(target) : std::string()) + "}");
        more(access, "{\"bufferView\":" + std::to_string(view++) + ",\"componentType\":" + std::to_string(kind) + ",\"count\":" + std::to_string(many) + ",\"type\":\"" + type + "\"" + extra + "}");
        return count++;
    };
    size_t which = 0;
    bool edged = false;  // alguma acaba na beira em vez de se repetir?
    for (const std::vector<uint8_t>& i : images) {
        const bool ends = which < w.pictures.size() && !w.pictures[which].repeatX;
        ++which; edged = edged || ends;
        const size_t at = bin.size();
        bin.insert(bin.end(), i.begin(), i.end());
        while (bin.size() % 4) bin.push_back(0);
        more(views, "{\"buffer\":0,\"byteOffset\":" + std::to_string(at) + ",\"byteLength\":" + std::to_string(i.size()) + "}");
        more(textures, "{\"source\":" + std::to_string(view) + (ends ? ",\"sampler\":0" : "") + "}");
        more(pictures, "{\"mimeType\":\"image/png\",\"bufferView\":" + std::to_string(view++) + "}");
    }
    const auto image = [&](const char* name, int i) { return i >= 0 && static_cast<size_t>(i) < images.size() ? std::string(",\"") + name + "\":{\"index\":" + std::to_string(i) + "}" : std::string(); };
    for (const world::Material& m : w.materials) {
        more(paints, std::string("{\"pbrMetallicRoughness\":{\"baseColorFactor\":") + detail::list(m.color) + ",\"metallicFactor\":" + number(m.metal) + ",\"roughnessFactor\":" + number(m.rough) + image("baseColorTexture", m.picture) + image("metallicRoughnessTexture", m.finish) + "}" + image("normalTexture", m.bump) +
                         (m.wrap > 0 ? ",\"extras\":{\"wrap\":" + number(m.wrap) + (m.smoke ? ",\"smoke\":true" : "") + "}" : "") + ",\"emissiveFactor\":" + detail::list(m.glow) +
                         (m.glass ? ",\"alphaMode\":\"BLEND\"" : "") + (m.bothSides ? ",\"doubleSided\":true" : "") + "}");
    }
    size_t number_ = 0;
    for (const auto& one : w.meshes) {
        world::Vec size{1, 1, 1};
        for (const world::Node& n : w.nodes) if (n.mesh == static_cast<int>(number_)) { size = n.place.size; break; }
        ++number_;
        const world::Mesh& mesh = *one;
        std::string parts;
        for (const world::Part& own : mesh.parts) {
            const float wrap = own.material >= 0 ? w.materials[static_cast<size_t>(own.material)].wrap : 0.f;
            const bool wrapped = wrap > 0 && !images.empty() && own.normal.size() == own.at.size() && size.x * size.y * size.z != 0.f;
            const world::Part open = wrapped ? unfold(own, size, wrap) : world::Part{};
            const world::Part& p = wrapped ? open : own;
            world::Vec lo = p.at[0], hi = lo;
            for (const world::Vec& v : p.at) { lo = {std::min(lo.x, v.x), std::min(lo.y, v.y), std::min(lo.z, v.z)}; hi = {std::max(hi.x, v.x), std::max(hi.y, v.y), std::max(hi.z, v.z)}; }
            const int at = put(p.at.data(), p.at.size() * 12, p.at.size(), "VEC3", 5126, 34962, ",\"min\":" + detail::list(std::vector<float>{lo.x, lo.y, lo.z}) + ",\"max\":" + detail::list(std::vector<float>{hi.x, hi.y, hi.z}));
            const int normal = p.normal.size() == p.at.size() ? put(p.normal.data(), p.normal.size() * 12, p.normal.size(), "VEC3", 5126, 34962, "") : -1;
            const int uv = p.uv.empty() ? -1 : put(p.uv.data(), p.uv.size() * 8, p.uv.size(), "VEC2", 5126, 34962, "");
            const int index = put(p.index.data(), p.index.size() * 4, p.index.size(), "SCALAR", 5125, 34963, "");
            more(parts, "{\"attributes\":{\"POSITION\":" + std::to_string(at) + (normal >= 0 ? ",\"NORMAL\":" + std::to_string(normal) : "") + (uv >= 0 ? ",\"TEXCOORD_0\":" + std::to_string(uv) : "") + "},\"indices\":" + std::to_string(index) + (p.material >= 0 ? ",\"material\":" + std::to_string(p.material) : "") + "}");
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
    std::string json = "{\"asset\":{\"version\":\"2.0\",\"generator\":\"Animation Studio\"},\"scene\":0,\"scenes\":[{" + (roots.empty() ? std::string() : "\"nodes\":[" + roots + "],") + "\"extras\":{\"mood\":" + std::to_string(w.mood) + ",\"sky\":" + (w.sky ? "1" : "0") + ",\"lamps\":" + (w.lamps ? "1" : "0") + ",\"cinema\":" + (w.cinema ? "1" : "0") + "}}]";
    const auto list = [&](const char* name, const std::string& s) { if (!s.empty()) json += std::string(",\"") + name + "\":[" + s + "]"; };
    list("nodes", nodes); list("meshes", meshes); list("materials", paints); list("textures", textures); list("samplers", edged ? "{\"wrapS\":33071,\"wrapT\":33071}" : ""); list("images", pictures); list("cameras", lenses); list("animations", clips); list("accessors", access); list("bufferViews", views);
    if (!bin.empty()) json += ",\"buffers\":[{\"byteLength\":" + std::to_string(bin.size()) + (text ? ",\"uri\":\"data:application/octet-stream;base64," + detail::base64(bin) + "\"" : "") + "}]";
    json += "}";
    if (text) return {json.begin(), json.end()};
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
