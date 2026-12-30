// Lê um cenário em glTF 2.0, num só ficheiro (.glb) ou com os outros ao lado (.gltf), para studio_world.hpp. O ficheiro vem de fora: todos os números
// que ele traz são conferidos antes de se lerem.
#pragma once
#include <cstring>
#include <functional>

#include "studio_json.hpp"
#include "studio_world.hpp"

namespace studio::gltf {

/** Traz um ficheiro que está ao lado do cenário (o nome vem tal como lá está escrito). */
using Beside = std::function<bool(const std::string& name, std::vector<uint8_t>* file)>;

inline bool base64(const char* p, size_t n, std::vector<uint8_t>* out) {
    uint32_t v = 0;
    int bits = 0;
    out->reserve(n / 4 * 3);
    for (size_t i = 0; i < n && p[i] != '='; ++i) {
        const char c = p[i];
        const int d = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
        if (d < 0) return false;
        v = (v << 6) | static_cast<uint32_t>(d);
        if ((bits += 6) >= 8) { bits -= 8; out->push_back(static_cast<uint8_t>(v >> bits)); }
    }
    return true;
}

class Reader {
public:
    Reader(const uint8_t* data, size_t n, Beside beside) : data_(data), n_(n), beside_(std::move(beside)) {}
    world::Loaded read() {
        auto w = std::make_shared<world::World>();
        w_ = w.get();
        if (!open() || !buffers() || !pictures() || !materials() || !meshes() || !nodes() || !clips()) return {nullptr, trouble_ == world::Trouble::None ? world::Trouble::Broken : trouble_};
        if (!w->triangles()) return {nullptr, world::Trouble::Empty};
        if (w->triangles() > world::kMostTriangles) return {nullptr, world::Trouble::Huge};  // muitas vezes a mesma peça também pesa
        return {w, world::Trouble::None};
    }

private:
    using Value = json::Value;
    static constexpr size_t kMostNodes = 100000;
    bool stop(world::Trouble t) { trouble_ = t; return false; }
    static uint32_t u32(const uint8_t* p) { return p[0] | static_cast<uint32_t>(p[1]) << 8 | static_cast<uint32_t>(p[2]) << 16 | static_cast<uint32_t>(p[3]) << 24; }

    bool open() {
        const char* text = reinterpret_cast<const char*>(data_);
        size_t n = n_;
        if (n_ >= 20 && u32(data_) == 0x46546C67u) {  // "glTF"
            if (u32(data_ + 4) != 2) return false;
            const size_t len = u32(data_ + 12);
            if (u32(data_ + 16) != 0x4E4F534Au || len > n_ - 20) return false;
            text += 20;
            n = len;
            for (size_t at = 20 + ((len + 3) & ~size_t{3}); at + 8 <= n_;) {
                const size_t size = u32(data_ + at);
                if (size > n_ - at - 8) return false;  // cortado a meio
                if (u32(data_ + at + 4) == 0x004E4942u) { bin_ = data_ + at + 8; binSize_ = size; break; }
                at += 8 + ((size + 3) & ~size_t{3});
            }
        }
        if (!json::parse(text, n, &d_) || d_["asset"]["version"].str().compare(0, 1, "2") != 0) return false;
        const Value& need = d_["extensionsRequired"];
        for (size_t i = 0; i < need.size(); ++i) {
            const std::string& e = need.at(i).str();
            if (e == "KHR_draco_mesh_compression" || e == "EXT_meshopt_compression" || e == "KHR_texture_basisu") return stop(world::Trouble::Packed);
        }
        return true;
    }
    bool fetch(const std::string& uri, std::vector<uint8_t>* out) {
        if (uri.compare(0, 5, "data:") == 0) {
            const size_t c = uri.find(";base64,");
            return c != std::string::npos && base64(uri.data() + c + 8, uri.size() - c - 8, out);
        }
        std::string name;
        for (size_t i = 0; i < uri.size(); ++i) {  // %20 é um espaço
            const auto hex = [&](size_t k) { const char c = k < uri.size() ? uri[k] : 'x'; return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; };
            if (uri[i] == '%' && hex(i + 1) >= 0 && hex(i + 2) >= 0) { name.push_back(static_cast<char>(hex(i + 1) * 16 + hex(i + 2))); i += 2; } else name.push_back(uri[i]);
        }
        return (beside_ && beside_(name, out)) || stop(world::Trouble::Missing);
    }
    bool buffers() {
        const Value& all = d_["buffers"];
        own_.resize(all.size());
        for (size_t i = 0; i < all.size(); ++i) {
            const int64_t size = all.at(i)["byteLength"].index();
            if (size < 0) return false;
            const Value& uri = all.at(i)["uri"];
            if (uri && !fetch(uri.str(), &own_[i])) return false;
            const uint8_t* p = uri ? own_[i].data() : i == 0 ? bin_ : nullptr;
            const size_t has = uri ? own_[i].size() : i == 0 ? binSize_ : 0;
            if (has < static_cast<size_t>(size)) return false;
            buf_.push_back({p, has});
        }
        return true;
    }
    struct Span { const uint8_t* p = nullptr; size_t n = 0; };
    bool view(int64_t i, Span* s, size_t* step) const {
        const Value& v = d_["bufferViews"].at(static_cast<size_t>(i));
        const int64_t b = v["buffer"].index(), len = v["byteLength"].index(), off = v["byteOffset"] ? v["byteOffset"].index() : 0;
        if (i < 0 || b < 0 || static_cast<size_t>(b) >= buf_.size() || len < 0 || off < 0) return false;
        const Span& all = buf_[static_cast<size_t>(b)];
        if (static_cast<size_t>(off) > all.n || static_cast<size_t>(len) > all.n - static_cast<size_t>(off)) return false;
        *s = {all.p + off, static_cast<size_t>(len)};
        if (step) *step = static_cast<size_t>(std::max<int64_t>(0, v["byteStride"].index()));
        return true;
    }
    static size_t wide(int64_t type) { return type == 5120 || type == 5121 ? 1 : type == 5122 || type == 5123 ? 2 : type == 5125 || type == 5126 ? 4 : 0; }
    static double one(const uint8_t* p, int64_t type, bool whole) {
        switch (type) {
            case 5120: { const double v = static_cast<int8_t>(p[0]); return whole ? std::max(-1.0, v / 127) : v; }
            case 5121: return whole ? p[0] / 255.0 : p[0];
            case 5122: { const double v = static_cast<int16_t>(p[0] | p[1] << 8); return whole ? std::max(-1.0, v / 32767) : v; }
            case 5123: { const double v = p[0] | p[1] << 8; return whole ? v / 65535 : v; }
            case 5125: return u32(p);
            default: { const uint32_t u = u32(p); float f; std::memcpy(&f, &u, 4); return std::isfinite(f) ? f : 0; }
        }
    }
    /** Uma lista de números, [each] de cada vez; [n]: quantos grupos. */
    bool numbers(int64_t i, const char* shape, std::vector<double>* out, size_t* n) {
        const Value& a = d_["accessors"].at(static_cast<size_t>(i));
        if (i < 0 || !a || a["type"].str() != shape) return false;
        const std::string s = shape;
        const size_t each = s == "SCALAR" ? 1 : s == "VEC2" ? 2 : s == "VEC3" ? 3 : s == "VEC4" ? 4 : 16;
        const int64_t count = a["count"].index(), type = a["componentType"].index();
        const size_t w = wide(type);
        const bool whole = a["normalized"].yes();
        if (count < 0 || !w) return false;
        if (static_cast<size_t>(count) > world::kMostVertices * 4 / each) return stop(world::Trouble::Huge);
        *n = static_cast<size_t>(count);
        const auto fits = [](size_t off, size_t step, size_t many, size_t size, size_t all) { return !many || (off <= all && size <= all - off && (many == 1 || (step >= 1 && step <= all && many - 1 <= (all - off - size) / step))); };
        if (a["bufferView"]) {
            Span v;
            size_t step = 0;
            const int64_t off = a["byteOffset"] ? a["byteOffset"].index() : 0;
            if (off < 0 || !view(a["bufferView"].index(), &v, &step)) return false;
            if (!step) step = w * each;
            if (!fits(static_cast<size_t>(off), step, *n, w * each, v.n)) return false;
            out->resize(*n * each);
            for (size_t k = 0; k < *n; ++k) for (size_t c = 0; c < each; ++c) (*out)[k * each + c] = one(v.p + off + k * step + c * w, type, whole);
        } else out->assign(*n * each, 0);
        const Value& sparse = a["sparse"];
        if (!sparse) return true;
        // só alguns é que mudam
        const Value &si = sparse["indices"], &sv = sparse["values"];
        const int64_t many = sparse["count"].index(), it = si["componentType"].index(), io = si["byteOffset"] ? si["byteOffset"].index() : 0, vo = sv["byteOffset"] ? sv["byteOffset"].index() : 0;
        Span at, val;
        if (many < 0 || many > count || !wide(it) || it == 5126 || io < 0 || vo < 0 || !view(si["bufferView"].index(), &at, nullptr) || !view(sv["bufferView"].index(), &val, nullptr)) return false;
        if (!fits(static_cast<size_t>(io), wide(it), static_cast<size_t>(many), wide(it), at.n) || !fits(static_cast<size_t>(vo), w * each, static_cast<size_t>(many), w * each, val.n)) return false;
        for (size_t k = 0; k < static_cast<size_t>(many); ++k) {
            const double to = one(at.p + io + k * wide(it), it, false);
            if (to < 0 || to >= static_cast<double>(*n)) return false;
            for (size_t c = 0; c < each; ++c) (*out)[static_cast<size_t>(to) * each + c] = one(val.p + vo + (k * each + c) * w, type, whole);
        }
        return true;
    }

    bool pictures() {
        // uma imagem que falta não estraga o cenário: fica só com a cor
        const Value &tex = d_["textures"], &img = d_["images"], &how = d_["samplers"];
        for (size_t i = 0; i < tex.size(); ++i) {
            world::Picture p;
            const int64_t from = tex.at(i)["source"].index();
            const Value& m = img.at(static_cast<size_t>(std::max<int64_t>(0, from)));
            Span s;
            if (from >= 0 && m["bufferView"]) { if (view(m["bufferView"].index(), &s, nullptr)) p.file.assign(s.p, s.p + s.n); }
            else if (from >= 0 && m["uri"] && !fetch(m["uri"].str(), &p.file)) p.file.clear();
            trouble_ = world::Trouble::None;
            const Value& q = how.at(static_cast<size_t>(std::max<int64_t>(0, tex.at(i)["sampler"].index())));
            p.smooth = q["magFilter"].index() != 9728;
            p.repeatX = q["wrapS"].index() != 33071;
            p.repeatY = q["wrapT"].index() != 33071;
            w_->pictures.push_back(std::move(p));
        }
        return true;
    }
    bool materials() {
        const Value& all = d_["materials"];
        for (size_t i = 0; i < all.size(); ++i) {
            const Value &m = all.at(i), &pbr = m["pbrMetallicRoughness"], &old = m["extensions"]["KHR_materials_pbrSpecularGlossiness"];
            const Value &c = old ? old["diffuseFactor"] : pbr["baseColorFactor"], &t = old ? old["diffuseTexture"] : pbr["baseColorTexture"];
            world::Material o;
            o.name = m["name"].str();
            for (size_t k = 0; k < 4; ++k) o.color[k] = std::max(0.f, std::min(1.f, c.at(k).real(1)));
            for (size_t k = 0; k < 3; ++k) o.glow[k] = std::max(0.f, std::min(1.f, m["emissiveFactor"].at(k).real(0)));
            const auto image = [&](const Value& v) {
                const int64_t p = v["index"].index();
                return p >= 0 && static_cast<size_t>(p) < w_->pictures.size() && !w_->pictures[static_cast<size_t>(p)].file.empty() ? static_cast<int>(p) : -1;
            };
            const auto numbers = [&](const Value& v) {  // por cima do mesmo desenho da cor
                const int p = v["texCoord"].index() > 0 ? -1 : image(v);
                if (p >= 0) w_->pictures[static_cast<size_t>(p)].plain = true;
                return p;
            };
            const auto part = [](const Value& v, float none) { return std::max(0.f, std::min(1.f, v.real(none))); };
            o.picture = image(t);
            if (old) o.rough = old["specularGlossinessTexture"] ? 0.5f : 1.f - part(old["glossinessFactor"], 1);
            else {
                o.metal = part(pbr["metallicFactor"], 1);
                o.rough = part(pbr["roughnessFactor"], 1);
                o.finish = numbers(pbr["metallicRoughnessTexture"]);
            }
            o.bump = numbers(m["normalTexture"]);
            o.bumpy = std::max(-8.f, std::min(8.f, m["normalTexture"]["scale"].real(1)));
            o.shade = numbers(m["occlusionTexture"]);
            o.corners = part(m["occlusionTexture"]["strength"], 1);
            if (!(m["emissiveTexture"]["texCoord"].index() > 0)) o.lamp = image(m["emissiveTexture"]);
            if (const Value& more = m["extensions"]["KHR_materials_emissive_strength"]) for (float& g : o.glow) g *= std::max(0.f, std::min(64.f, more["emissiveStrength"].real(1)));
            o.bothSides = m["doubleSided"].yes();
            o.wrap = std::max(0.f, std::min(1e4f, m["extras"]["wrap"].real(0)));  // o que esta app escreve (studio_glbout.hpp)
            o.smoke = m["extras"]["smoke"].yes();
            o.flat = static_cast<bool>(m["extensions"]["KHR_materials_unlit"]);
            o.glass = m["alphaMode"].str() == "BLEND";
            if (const float clear = part(m["extensions"]["KHR_materials_transmission"]["transmissionFactor"], 0); clear > 0.f) { o.glass = true; o.color[3] *= 1.f - 0.85f * clear; }
            if (m["alphaMode"].str() == "MASK") o.cut = m["alphaCutoff"].real(0.5f);
            w_->materials.push_back(std::move(o));
        }
        return true;
    }
    template <size_t N, class T> static void split(const std::vector<double>& in, std::vector<std::array<T, N>>* out) {
        out->resize(in.size() / N);
        for (size_t i = 0; i < out->size(); ++i) for (size_t k = 0; k < N; ++k) (*out)[i][k] = static_cast<T>(in[i * N + k]);
    }
    static void split(const std::vector<double>& in, std::vector<world::Vec>* out) {
        out->resize(in.size() / 3);
        for (size_t i = 0; i < out->size(); ++i) (*out)[i] = {static_cast<float>(in[i * 3]), static_cast<float>(in[i * 3 + 1]), static_cast<float>(in[i * 3 + 2])};
    }
    bool meshes() {
        const Value& all = d_["meshes"];
        size_t triangles = 0, vertices = 0;
        for (size_t i = 0; i < all.size(); ++i) {
            world::Mesh mesh;
            mesh.name = all.at(i)["name"].str();
            const Value& parts = all.at(i)["primitives"];
            for (size_t k = 0; k < parts.size(); ++k) {
                const Value &p = parts.at(k), &a = p["attributes"];
                const int64_t mode = p["mode"] ? p["mode"].index() : 4;
                if (mode < 4 || !a["POSITION"]) continue;  // pontos e linhas soltas não são um sólido
                world::Part o;
                std::vector<double> v;
                size_t n = 0, m = 0;
                if (!numbers(a["POSITION"].index(), "VEC3", &v, &n)) return false;
                split(v, &o.at);
                if (!n) continue;
                if (a["NORMAL"]) { if (!numbers(a["NORMAL"].index(), "VEC3", &v, &m) || m != n) return false; split(v, &o.normal); }
                if (a["TEXCOORD_0"]) { if (!numbers(a["TEXCOORD_0"].index(), "VEC2", &v, &m) || m != n) return false; split(v, &o.uv); }
                if (const int64_t c = a["COLOR_0"].index(); c >= 0) {
                    const bool four = d_["accessors"].at(static_cast<size_t>(c))["type"].str() == "VEC4";
                    if (!numbers(c, four ? "VEC4" : "VEC3", &v, &m) || m != n) return false;
                    o.tint.resize(n);
                    for (size_t q = 0; q < n; ++q) for (size_t e = 0; e < 4; ++e) o.tint[q][e] = e < 3 || four ? static_cast<float>(v[q * (four ? 4 : 3) + e]) : 1.f;
                }
                if (a["JOINTS_0"] && a["WEIGHTS_0"]) {
                    if (!numbers(a["JOINTS_0"].index(), "VEC4", &v, &m) || m != n) return false;
                    for (const double j : v) if (j < 0 || j > 65535) return false;
                    split(v, &o.bone);
                    if (!numbers(a["WEIGHTS_0"].index(), "VEC4", &v, &m) || m != n) return false;
                    split(v, &o.weight);
                    for (std::array<float, 4>& q : o.weight) {
                        float s = 0;
                        for (float& e : q) s += e = std::max(0.f, e);
                        if (s > 0) for (float& e : q) e /= s; else q = {1, 0, 0, 0};
                    }
                }
                std::vector<uint32_t> line;
                if (p["indices"]) {
                    if (!numbers(p["indices"].index(), "SCALAR", &v, &m)) return false;
                    line.resize(m);
                    for (size_t q = 0; q < m; ++q) { if (v[q] < 0 || v[q] >= static_cast<double>(n)) return false; line[q] = static_cast<uint32_t>(v[q]); }
                } else { line.resize(n); for (size_t q = 0; q < n; ++q) line[q] = static_cast<uint32_t>(q); }
                if (mode == 4) { line.resize(line.size() / 3 * 3); o.index = std::move(line); }
                else for (size_t q = 2; q < line.size(); ++q) {  // em fita (5) ou em leque (6)
                    if (mode == 6) o.index.insert(o.index.end(), {line[0], line[q - 1], line[q]});
                    else if (q & 1) o.index.insert(o.index.end(), {line[q - 1], line[q - 2], line[q]});
                    else o.index.insert(o.index.end(), {line[q - 2], line[q - 1], line[q]});
                }
                const int64_t mat = p["material"].index();
                o.material = mat >= 0 && static_cast<size_t>(mat) < w_->materials.size() ? static_cast<int>(mat) : -1;
                world::facet(o);
                triangles += o.index.size() / 3;
                vertices += o.at.size();
                if (triangles > world::kMostTriangles || vertices > world::kMostVertices) return stop(world::Trouble::Huge);
                if (!o.index.empty()) mesh.parts.push_back(std::move(o));
            }
            w_->meshes.push_back(std::make_shared<const world::Mesh>(std::move(mesh)));
        }
        return true;
    }
    bool nodes() {
        const Value &all = d_["nodes"], &scenes = d_["scenes"];
        if (all.size() > kMostNodes) return stop(world::Trouble::Huge);
        // quem contém quem: uma coisa só pode estar dentro de uma outra, e nunca dentro de si
        std::vector<int> in(all.size(), -1), new_(all.size(), -1);
        for (size_t i = 0; i < all.size(); ++i) for (size_t k = 0; k < all.at(i)["children"].size(); ++k) {
            const int64_t c = all.at(i)["children"].at(k).index();
            if (c < 0 || static_cast<size_t>(c) >= all.size() || in[static_cast<size_t>(c)] >= 0) return false;
            in[static_cast<size_t>(c)] = static_cast<int>(i);
        }
        std::vector<size_t> line;
        const Value& scene = scenes.at(static_cast<size_t>(std::max<int64_t>(0, d_["scene"].index())));
        const Value& own = scene["extras"];  // a luz de uma cena feita aqui (studio_glbout.hpp)
        w_->mood = static_cast<int>(std::max(0.f, std::min(100.f, own["mood"].real(0))));
        w_->sky = own["sky"].real(0) > 0; w_->lamps = own["lamps"].real(0) > 0; w_->cinema = own["cinema"].real(0) > 0;
        std::set<size_t> had;
        if (scene) for (size_t k = 0; k < scene["nodes"].size(); ++k) {
            const int64_t r = scene["nodes"].at(k).index();
            if (r < 0 || static_cast<size_t>(r) >= all.size() || in[static_cast<size_t>(r)] >= 0) return false;
            if (had.insert(static_cast<size_t>(r)).second) line.push_back(static_cast<size_t>(r));
        } else for (size_t i = 0; i < all.size(); ++i) if (in[i] < 0) line.push_back(i);
        for (size_t q = 0; q < line.size(); ++q) for (size_t k = 0; k < all.at(line[q])["children"].size(); ++k) line.push_back(static_cast<size_t>(all.at(line[q])["children"].at(k).index()));
        for (size_t q = 0; q < line.size(); ++q) new_[line[q]] = static_cast<int>(q);
        // os ossos podem estar fora da cena
        const Value& skins = d_["skins"];
        for (size_t i = 0; i < skins.size(); ++i) {
            world::Bones b;
            const Value& j = skins.at(i)["joints"];
            for (size_t k = 0; k < j.size(); ++k) {
                const int64_t n = j.at(k).index();
                if (n < 0 || static_cast<size_t>(n) >= all.size()) return false;
                std::vector<size_t> up;
                for (int64_t o = n; o >= 0 && new_[static_cast<size_t>(o)] < 0; o = in[static_cast<size_t>(o)]) { up.push_back(static_cast<size_t>(o)); if (up.size() > all.size()) return false; }
                for (size_t u = up.size(); u-- > 0;) { new_[up[u]] = static_cast<int>(line.size()); line.push_back(up[u]); }
                b.nodes.push_back(new_[static_cast<size_t>(n)]);
            }
            b.rest.resize(b.nodes.size());
            if (skins.at(i)["inverseBindMatrices"]) {
                std::vector<double> v;
                size_t n = 0;
                if (!numbers(skins.at(i)["inverseBindMatrices"].index(), "MAT4", &v, &n) || n < b.rest.size()) return false;
                for (size_t k = 0; k < b.rest.size(); ++k) for (size_t c = 0; c < 16; ++c) b.rest[k].m[c] = static_cast<float>(v[k * 16 + c]);
            }
            w_->bones.push_back(std::move(b));
        }
        const Value& lenses = d_["cameras"];
        for (size_t i = 0; i < lenses.size(); ++i) {
            const Value &c = lenses.at(i), &p = c["perspective"], &o = c["orthographic"];
            world::Lens l;
            l.yfov = std::max(0.01f, std::min(3.1f, p["yfov"].real(0.8f)));
            l.near = std::max(1e-4f, (p ? p : o)["znear"].real(0.05f));
            l.far = std::max(0.f, (p ? p : o)["zfar"].real(0));
            if (o) l.high = std::max(1e-4f, o["ymag"].real(1));
            w_->lenses.push_back(l);
        }
        for (const size_t i : line) {
            const Value& n = all.at(i);
            world::Node o;
            o.name = n["name"].str();
            o.parent = in[i] < 0 ? -1 : new_[static_cast<size_t>(in[i])];
            const auto known = [](const Value& v, size_t many) { const int64_t k = v.index(); return k >= 0 && static_cast<size_t>(k) < many ? static_cast<int>(k) : -1; };
            o.mesh = known(n["mesh"], w_->meshes.size());
            o.bones = known(n["skin"], w_->bones.size());
            o.lens = known(n["camera"], w_->lenses.size());
            if (n["matrix"].size() == 16) { world::Mat m; for (size_t k = 0; k < 16; ++k) m.m[k] = n["matrix"].at(k).real(); o.place = world::placeOf(m); }
            else {
                const Value &t = n["translation"], &r = n["rotation"], &s = n["scale"];
                o.place.at = {t.at(0).real(), t.at(1).real(), t.at(2).real()};
                if (r) o.place.turn = world::unit(world::Turn{r.at(0).real(), r.at(1).real(), r.at(2).real(), r.at(3).real(1)});
                o.place.size = {s.at(0).real(1), s.at(1).real(1), s.at(2).real(1)};
            }
            if (o.mesh >= 0 && o.bones >= 0) {
                const size_t many = w_->bones[static_cast<size_t>(o.bones)].nodes.size();
                for (const world::Part& p : w_->meshes[static_cast<size_t>(o.mesh)]->parts) for (const auto& b : p.bone) for (const uint16_t k : b) if (k >= many) return false;
            }
            w_->nodes.push_back(std::move(o));
        }
        new_id_ = std::move(new_);
        return true;
    }
    bool clips() {
        const Value& all = d_["animations"];
        for (size_t i = 0; i < all.size(); ++i) {
            const Value &c = all.at(i), &channels = c["channels"], &samplers = c["samplers"];
            world::Clip o;
            o.name = c["name"].str();
            for (size_t k = 0; k < channels.size(); ++k) {
                const Value& h = channels.at(k);
                const int64_t node = h["target"]["node"].index(), from = h["sampler"].index();
                const std::string& path = h["target"]["path"].str();
                if (node < 0 || static_cast<size_t>(node) >= new_id_.size() || new_id_[static_cast<size_t>(node)] < 0 || from < 0) continue;
                world::Track t;
                t.node = new_id_[static_cast<size_t>(node)];
                if (path == "translation") t.what = world::Track::At; else if (path == "rotation") t.what = world::Track::Turned; else if (path == "scale") t.what = world::Track::Sized; else continue;
                const Value& s = samplers.at(static_cast<size_t>(from));
                const std::string& how = s["interpolation"].str();
                t.how = how == "STEP" ? world::Track::Step : how == "CUBICSPLINE" ? world::Track::Curve : world::Track::Line;
                std::vector<double> v;
                size_t n = 0, m = 0;
                if (!numbers(s["input"].index(), "SCALAR", &v, &n)) return false;
                if (!n) continue;
                t.times.resize(n);
                for (size_t q = 0; q < n; ++q) { t.times[q] = static_cast<float>(v[q]); if (q && t.times[q] < t.times[q - 1]) return false; }
                const size_t each = t.what == world::Track::Turned ? 4 : 3;
                if (!numbers(s["output"].index(), each == 4 ? "VEC4" : "VEC3", &v, &m) || m < n * (t.how == world::Track::Curve ? 3 : 1)) return false;
                t.values.resize(m);
                for (size_t q = 0; q < m; ++q) for (size_t e = 0; e < 4; ++e) t.values[q][e] = e < each ? static_cast<float>(v[q * each + e]) : 0.f;
                o.length = std::max(o.length, t.times.back());
                o.tracks.push_back(std::move(t));
            }
            if (!o.tracks.empty()) w_->clips.push_back(std::move(o));
        }
        return true;
    }

    const uint8_t* data_;
    size_t n_;
    Beside beside_;
    Value d_;
    const uint8_t* bin_ = nullptr;
    size_t binSize_ = 0;
    std::vector<std::vector<uint8_t>> own_;
    std::vector<Span> buf_;
    std::vector<int> new_id_;
    world::World* w_ = nullptr;
    world::Trouble trouble_ = world::Trouble::None;
};

inline world::Loaded read(const uint8_t* data, size_t n, Beside beside = nullptr) { return Reader(data, n, std::move(beside)).read(); }

}  // namespace studio::gltf
