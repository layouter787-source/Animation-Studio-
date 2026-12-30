// Uma cena 3D para fora da app, no formato que se escolher: GLB e GLTF levam tudo (formas, cores, texturas, luz, câmaras e animação); OBJ leva as formas, as
// cores e as texturas, tal como estão neste momento; STL leva só as formas, para imprimir em 3D.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "studio_glbout.hpp"
#include "studio_world.hpp"
#include "studio_zip.hpp"

namespace studio::modelout {

enum class Kind : int { Glb, Gltf, Obj, Stl };
constexpr int kKinds = 4;
struct Info { const char* name; const char* what; const char* end; };  // [end]: o que se guarda; o OBJ vai num ZIP, com as cores e as imagens ao lado
inline constexpr Info kInfo[kKinds] = {
    {"GLB", "Tudo, num só ficheiro", ".glb"},
    {"GLTF", "Tudo, em ficheiro de texto", ".gltf"},
    {"OBJ", "Formas, cores e texturas", ".zip"},
    {"STL", "Só a forma, para imprimir em 3D", ".stl"},
};

/** Onde está cada nó, já com os de cima. */
inline std::vector<world::Mat> places(const world::World& w) {
    std::vector<world::Mat> out(w.nodes.size());
    std::vector<char> done(w.nodes.size(), 0);
    for (size_t i = 0; i < w.nodes.size(); ++i) {
        std::vector<size_t> up;
        for (int k = static_cast<int>(i); k >= 0 && !done[static_cast<size_t>(k)] && up.size() <= w.nodes.size(); k = w.nodes[static_cast<size_t>(k)].parent) up.push_back(static_cast<size_t>(k));
        for (size_t k = up.size(); k-- > 0;) {
            const world::Node& n = w.nodes[up[k]];
            out[up[k]] = n.parent >= 0 ? out[static_cast<size_t>(n.parent)] * n.place.matrix() : n.place.matrix();
            done[up[k]] = 1;
        }
    }
    return out;
}
inline bool turned(const world::Mat& m) {  // virada do avesso (espelhada): os triângulos têm de se dar a volta
    return world::dot(world::cross({m.m[0], m.m[1], m.m[2]}, {m.m[4], m.m[5], m.m[6]}), {m.m[8], m.m[9], m.m[10]}) < 0;
}

inline std::vector<uint8_t> stl(const world::World& w) {
    std::vector<uint8_t> out(84, 0);
    std::memcpy(out.data(), "Animation Studio", 16);
    const std::vector<world::Mat> at = places(w);
    uint32_t many = 0;
    const auto put = [&](world::Vec v) { const float f[3] = {v.x, -v.z, v.y}; uint8_t b[12]; std::memcpy(b, f, 12); out.insert(out.end(), b, b + 12); };  // no STL o que está para cima é o Z
    for (size_t i = 0; i < w.nodes.size(); ++i) if (w.nodes[i].mesh >= 0) for (const world::Part& p : w.meshes[static_cast<size_t>(w.nodes[i].mesh)]->parts) {
        const bool back = turned(at[i]);
        for (size_t t = 0; t + 2 < p.index.size(); t += 3) {
            const world::Vec a = at[i].point(p.at[p.index[t]]), b = at[i].point(p.at[p.index[t + (back ? 2 : 1)]]), c = at[i].point(p.at[p.index[t + (back ? 1 : 2)]]);
            const world::Vec n = world::cross(b - a, c - a);
            if (world::dot(n, n) <= 0.f) continue;
            put(world::unit(n)); put(a); put(b); put(c);
            out.push_back(0); out.push_back(0);
            ++many;
        }
    }
    std::memcpy(&out[80], &many, 4);
    return many ? out : std::vector<uint8_t>{};
}

/** O OBJ e o que vai ao lado dele: (nome, conteúdo). O primeiro é o OBJ. */
inline std::vector<std::pair<std::string, std::vector<uint8_t>>> obj(const world::World& w, const std::vector<std::vector<uint8_t>>& images) {
    std::string o = "# Animation Studio\nmtllib cena.mtl\n", m = "# Animation Studio\n";
    const auto num = [](std::string& s, float v) { s += ' '; s += glb::detail::number(v); };
    const auto srgb = [](float v) { v = std::max(0.f, std::min(1.f, v)); return v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(v, 1.f / 2.4f) - 0.055f; };
    for (size_t i = 0; i < w.materials.size(); ++i) {
        const world::Material& a = w.materials[i];
        m += "\nnewmtl m" + std::to_string(i) + "\nKd";
        for (size_t k = 0; k < 3; ++k) num(m, srgb(a.color[k]));
        m += "\nKe";
        for (size_t k = 0; k < 3; ++k) num(m, srgb(a.glow[k]));
        const float shine = 0.04f + 0.96f * a.metal;
        m += "\nKs"; for (int k = 0; k < 3; ++k) num(m, shine);
        m += "\nNs"; num(m, 1000.f * (1.f - a.rough) * (1.f - a.rough));
        m += "\nd"; num(m, a.glass ? a.color[3] : 1.f);
        m += "\nillum 2\nPr"; num(m, a.rough); m += "\nPm"; num(m, a.metal); m += '\n';
        if (a.picture >= 0 && static_cast<size_t>(a.picture) < images.size()) m += "map_Kd imagem" + std::to_string(a.picture) + ".png\n";
    }
    const std::vector<world::Mat> at = places(w);
    size_t points = 0, seats = 0, normals = 0, faces = 0;
    for (size_t i = 0; i < w.nodes.size(); ++i) if (w.nodes[i].mesh >= 0) {
        const world::Mesh& mesh = *w.meshes[static_cast<size_t>(w.nodes[i].mesh)];
        const bool back = turned(at[i]);
        std::string name = w.nodes[i].name.empty() ? "peca" + std::to_string(i + 1) : w.nodes[i].name;
        for (char& c : name) if (static_cast<unsigned char>(c) <= ' ') c = '_';
        o += "\no " + name + '\n';
        for (const world::Part& own : mesh.parts) {
            const float wrap = own.material >= 0 ? w.materials[static_cast<size_t>(own.material)].wrap : 0.f;
            const world::Vec size = w.nodes[i].place.size;
            const bool wrapped = wrap > 0 && !images.empty() && own.normal.size() == own.at.size() && size.x * size.y * size.z != 0.f;
            const world::Part open = wrapped ? glb::unfold(own, size, wrap) : world::Part{};
            const world::Part& p = wrapped ? open : own;
            const bool lit = p.normal.size() == p.at.size(), laid = p.uv.size() == p.at.size();
            for (const world::Vec& v : p.at) { const world::Vec q = at[i].point(v); o += 'v'; num(o, q.x); num(o, q.y); num(o, q.z); o += '\n'; }
            if (laid) for (const auto& v : p.uv) { o += "vt"; num(o, v[0]); num(o, 1.f - v[1]); o += '\n'; }
            if (lit) for (const world::Vec& v : p.normal) { const world::Vec q = at[i].face(v); o += "vn"; num(o, q.x); num(o, q.y); num(o, q.z); o += '\n'; }
            if (p.material >= 0) o += "usemtl m" + std::to_string(p.material) + '\n';
            for (size_t t = 0; t + 2 < p.index.size(); t += 3) {
                o += 'f';
                for (const size_t c : {size_t{0}, size_t{back ? 2u : 1u}, size_t{back ? 1u : 2u}}) {
                    const size_t k = p.index[t + c];
                    o += ' ' + std::to_string(points + k + 1);
                    if (laid || lit) o += '/';
                    if (laid) o += std::to_string(seats + k + 1);
                    if (lit) o += '/' + std::to_string(normals + k + 1);
                }
                o += '\n';
                ++faces;
            }
            points += p.at.size(); if (laid) seats += p.at.size(); if (lit) normals += p.at.size();
        }
    }
    if (!faces) return {};
    std::vector<std::pair<std::string, std::vector<uint8_t>>> out{{"cena.obj", {o.begin(), o.end()}}, {"cena.mtl", {m.begin(), m.end()}}};
    for (size_t i = 0; i < images.size(); ++i) out.push_back({"imagem" + std::to_string(i) + ".png", images[i]});
    return out;
}

/** Escreve a cena em [path]. false = não coube, ou não há nada para levar. */
inline bool save(const world::World& w, const std::vector<std::vector<uint8_t>>& images, Kind kind, const std::string& path) {
    zip::Writer z;
    if (kind == Kind::Obj) {
        const auto all = obj(w, images);
        if (all.empty() || !z.open(path)) return false;
        for (const auto& f : all) if (!z.begin(f.first) || !z.write(f.second.data(), f.second.size()) || !z.end()) return false;
        return z.finish();
    }
    const std::vector<uint8_t> file = kind == Kind::Stl ? stl(w) : glb::write(w, images, kind == Kind::Gltf);
    std::FILE* const f = file.empty() ? nullptr : std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const bool ok = std::fwrite(file.data(), 1, file.size(), f) == file.size();
    if (std::fclose(f) == 0 && ok) return true;
    std::remove(path.c_str());
    return false;
}

}  // namespace studio::modelout
