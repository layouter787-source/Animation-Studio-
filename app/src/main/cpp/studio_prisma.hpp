// Lê os projetos do Prisma 3D (.prisma). O formato não está documentado: o que aqui está aprendeu-se a ler um projeto verdadeiro, só com formas,
// cores e texturas. Animações, ossos, luzes e câmaras desses ficheiros ainda não se leem.
#pragma once
#include <map>
#include <string>

#include "studio_json.hpp"
#include "studio_mesh3d.hpp"
#include "studio_world.hpp"
#include "studio_zip.hpp"

namespace studio::prisma {

/** Os ficheiros de dentro: valores à maneira do JSON, mas em binário. */
class Pack {
public:
    Pack(const uint8_t* d, size_t n) : p_(d), end_(d + n) {}
    bool read(json::Value* out) { return value(out, 0) && p_ == end_; }
private:
    static constexpr size_t kMost = 40000000;  // valores num ficheiro
    bool big(size_t n, uint64_t* v) { if (static_cast<size_t>(end_ - p_) < n) return false; *v = 0; while (n--) *v = *v << 8 | *p_++; return true; }
    bool number(json::Value* o, double v) { o->kind = json::Value::Number; o->number = std::isfinite(v) ? v : 0; return true; }
    bool text(json::Value* o, uint64_t n) { if (static_cast<uint64_t>(end_ - p_) < n) return false; o->kind = json::Value::Text; o->text.assign(reinterpret_cast<const char*>(p_), static_cast<size_t>(n)); p_ += n; return true; }
    bool list(json::Value* o, uint64_t n, int deep) {
        if (n > static_cast<uint64_t>(end_ - p_) || (made_ += static_cast<size_t>(n)) > kMost) return false;
        o->kind = json::Value::List;
        o->items.resize(static_cast<size_t>(n));
        for (json::Value& v : o->items) if (!value(&v, deep + 1)) return false;
        return true;
    }
    bool map(json::Value* o, uint64_t n, int deep) {
        if (n * 2 > static_cast<uint64_t>(end_ - p_) || (made_ += static_cast<size_t>(n)) > kMost) return false;
        o->kind = json::Value::Object;
        for (; n > 0; --n) {
            json::Value k, v;
            if (!value(&k, deep + 1) || !value(&v, deep + 1)) return false;
            o->names.push_back(k.str());
            o->items.push_back(std::move(v));
        }
        return true;
    }
    bool value(json::Value* o, int deep) {
        if (deep > 40 || p_ >= end_) return false;
        const uint8_t c = *p_++;
        uint64_t n = 0;
        if (c < 0x80) return number(o, c);
        if (c < 0x90) return map(o, c & 15, deep);
        if (c < 0xA0) return list(o, c & 15, deep);
        if (c < 0xC0) return text(o, c & 31);
        if (c >= 0xE0) return number(o, static_cast<int8_t>(c));
        if (c == 0xC0) { o->kind = json::Value::Null; return true; }
        if (c == 0xC2 || c == 0xC3) { o->kind = json::Value::Bool; o->number = c & 1; return true; }
        if (c >= 0xC4 && c <= 0xC6) return big(size_t{1} << (c - 0xC4), &n) && text(o, n);
        if (c == 0xCA) { if (!big(4, &n)) return false; const uint32_t b = static_cast<uint32_t>(n); float f; std::memcpy(&f, &b, 4); return number(o, static_cast<double>(f)); }
        if (c == 0xCB) { if (!big(8, &n)) return false; double d; std::memcpy(&d, &n, 8); return number(o, d); }
        if (c >= 0xCC && c <= 0xCF) return big(size_t{1} << (c - 0xCC), &n) && number(o, static_cast<double>(n));
        if (c >= 0xD0 && c <= 0xD3) { const int b = 8 << (c - 0xD0); return big(static_cast<size_t>(b / 8), &n) && number(o, static_cast<double>(static_cast<int64_t>(n << (64 - b)) >> (64 - b))); }
        if (c >= 0xD9 && c <= 0xDB) return big(size_t{1} << (c - 0xD9), &n) && text(o, n);
        if (c == 0xDC || c == 0xDD) return big(c == 0xDC ? 2 : 4, &n) && list(o, n, deep);
        if (c == 0xDE || c == 0xDF) return big(c == 0xDE ? 2 : 4, &n) && map(o, n, deep);
        return false;
    }
    const uint8_t *p_, *end_;
    size_t made_ = 0;
};

inline bool unpack(const std::vector<uint8_t>& f, json::Value* v) { return f.size() > 4 && f[0] == 0x14 && f[1] == 0xD3 && f[2] == 0x82 && f[3] == 0x18 && Pack(f.data() + 4, f.size() - 4).read(v); }

/** O campo [name] de [fields] = [[campo, valor, tipo], ...]; os que são JSON vêm em texto. */
inline std::string field(const json::Value& fields, const char* name) {
    for (size_t i = 0; i < fields.size(); ++i) if (fields.at(i).at(0).str() == name) return fields.at(i).at(1).str();
    return {};
}
inline json::Value inside(const json::Value& fields, const char* name) { json::Value v; const std::string s = field(fields, name); return json::parse(s.data(), s.size(), &v) ? v : json::Value(); }
inline const json::Value& component(const json::Value& object, const char* name) {
    static const json::Value none;
    const json::Value& all = object.at(2);
    for (size_t i = 0; i < all.size(); ++i) if (all.at(i).at(0).str() == name) return all.at(i).at(1);
    return none;
}
inline float decimal(const std::string& s, float other) { char* e = nullptr; const float v = std::strtof(s.c_str(), &e); return e == s.c_str() || !std::isfinite(v) ? other : v; }

inline world::Loaded read(zip::Archive& zip) {
    using world::Trouble;
    using world::Vec;
    const auto find = [&](const std::string& end) -> const zip::Entry* {
        for (const zip::Entry& e : zip.list()) if (e.name.size() >= end.size() && e.name.compare(e.name.size() - end.size(), end.size(), end) == 0) return &e;
        return nullptr;
    };
    std::vector<uint8_t> file;
    json::Value project;
    const zip::Entry* const main = find(".proj");
    if (!main || !zip.read(*main, &file) || !unpack(file, &project)) return {nullptr, Trouble::Broken};
    auto w = std::make_shared<world::World>();
    std::map<std::string, int> pictures, materials;
    const auto plain = [&] { world::Material m; m.name = "default"; m.color = {world::light(0.8f), world::light(0.8f), world::light(0.8f), 1}; m.bothSides = true; w->materials.push_back(m); };
    plain();
    const json::Value& paints = project.at(2);
    for (size_t i = 0; i < paints.size(); ++i) {
        const json::Value& f = paints.at(i).at(2);
        const json::Value c = inside(f, "color");
        world::Material m;
        m.name = paints.at(i).at(1).str();
        m.color = {world::light(c["r"].real(1)), world::light(c["g"].real(1)), world::light(c["b"].real(1)), std::max(0.f, std::min(1.f, c["a"].real(1) * decimal(field(f, "alpha"), 1)))};
        m.glass = m.color[3] < 1;
        m.bothSides = field(f, "cullMode") != "Back";
        std::string image = field(f, "texture");
        if (image.compare(0, 2, "./") == 0) image.erase(0, 1);
        if (!image.empty()) {
            const auto had = pictures.find(image);
            if (had != pictures.end()) m.picture = had->second;
            else if (const zip::Entry* e = find(image)) {
                world::Picture p;
                if (zip.read(*e, &p.file)) { m.picture = pictures[image] = static_cast<int>(w->pictures.size()); w->pictures.push_back(std::move(p)); }
            }
        }
        materials[paints.at(i).at(0).str()] = static_cast<int>(w->materials.size());
        w->materials.push_back(m);
    }
    size_t corners = 0;
    const json::Value& objects = project.at(1);
    for (size_t i = 0; i < objects.size(); ++i) {
        const json::Value& o = objects.at(i);
        const json::Value& shown = component(o, "PMeshRenderer");
        if (!shown) continue;
        const zip::Entry* const e = find("content/" + o.at(0).str() + ".pobject");
        json::Value body;
        if (!e || !zip.read(*e, &file) || !unpack(file, &body)) continue;
        // é de mão esquerda: espelha-se o Z de tudo, e as faces passam a dar a volta ao contrário
        const json::Value& place = component(o, "PTransform");
        const json::Value at = inside(place, "localPosition"), turn = inside(place, "localEulerAnglesHint"), size = inside(place, "localScale");
        world::Node n;
        n.name = o.at(1).str();
        n.place.at = {at["x"].real(), at["y"].real(), -at["z"].real()};
        n.place.size = {size["x"].real(1), size["y"].real(1), size["z"].real(1)};
        const auto spin = [](float x, float y, float z, float degrees) { const float a = degrees * 0.0087266463f, s = std::sin(a); return world::Mat(world::Place{{}, {x * s, y * s, z * s, std::cos(a)}, {1, 1, 1}}.matrix()); };
        n.place.turn = world::placeOf(spin(0, 1, 0, -turn["y"].real()) * spin(1, 0, 0, -turn["x"].real()) * spin(0, 0, 1, turn["z"].real())).turn;
        const json::Value ids = inside(shown, "materials")["ids"];
        world::Mesh mesh;
        for (size_t k = 0; k < body.at(2).size(); ++k) {
            const json::Value& m = body.at(2).at(k);
            const json::Value &whose = m.at(1), &count = m.at(2), &corner = m.at(4), &uv = m.at(5), &vertex = m.at(8);
            const json::Value& cut = m.at(7);
            std::map<int64_t, world::Part> parts;
            size_t first = 0, next = 0;
            for (size_t f = 0; f < count.size(); ++f) {
                const int64_t sides = count.at(f).index();
                if (sides < 0 || first + static_cast<size_t>(sides) > corner.size()) return {nullptr, Trouble::Broken};
                world::Part& p = parts[whose.at(f).index()];
                const uint32_t base = static_cast<uint32_t>(p.at.size());
                if ((corners += static_cast<size_t>(sides)) > world::kMostVertices) return {nullptr, Trouble::Huge};
                for (size_t c = first; c < first + static_cast<size_t>(sides); ++c) {
                    const int64_t v = corner.at(c).index();
                    if (v < 0 || static_cast<size_t>(v) >= vertex.size()) return {nullptr, Trouble::Broken};
                    const json::Value& q = vertex.at(static_cast<size_t>(v));
                    p.at.push_back({q.at(0).real(), q.at(1).real(), -q.at(2).real()});
                    p.uv.push_back({uv.at(c).at(0).real(), 1 - uv.at(c).at(1).real()});
                }
                for (size_t t = 0; t + 2 < static_cast<size_t>(sides); ++t, next += 3) {
                    uint32_t q[3] = {0, static_cast<uint32_t>(t) + 1, static_cast<uint32_t>(t) + 2};
                    if (next + 3 <= cut.size()) for (size_t c = 0; c < 3; ++c) { const int64_t v = cut.at(next + c).index(); if (v < 0 || v >= sides) return {nullptr, Trouble::Broken}; q[c] = static_cast<uint32_t>(v); }
                    p.index.insert(p.index.end(), {base + q[0], base + q[2], base + q[1]});
                }
                first += static_cast<size_t>(sides);
            }
            for (auto& p : parts) {
                if (p.second.index.empty()) continue;
                const auto it = materials.find(p.first < 0 ? std::string() : ids.at(static_cast<size_t>(p.first)).str());
                p.second.material = it == materials.end() ? 0 : it->second;
                world::facet(p.second);
                mesh.parts.push_back(std::move(p.second));
            }
        }
        if (mesh.parts.empty()) continue;
        n.mesh = static_cast<int>(w->meshes.size());
        w->meshes.push_back(std::make_shared<const world::Mesh>(std::move(mesh)));
        w->nodes.push_back(n);
    }
    if (!w->triangles()) return {nullptr, Trouble::Empty};
    if (w->triangles() > world::kMostTriangles) return {nullptr, Trouble::Huge};
    return {std::move(w), Trouble::None};
}

}  // namespace studio::prisma
