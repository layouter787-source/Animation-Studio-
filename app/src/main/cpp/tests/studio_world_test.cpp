// Os cenários 3D: ler glTF e pôr cada coisa no seu sítio, comparado com o que o Blender diz; e ficheiros estragados, que nunca podem deitar a app abaixo.
#include <cstdio>
#include <map>
#include <random>

#include "studio_gltf.hpp"
#include "world_case.hpp"

using namespace studio;
using world::Vec;

static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

static std::vector<uint8_t> bytes(const char* b64) { std::vector<uint8_t> o; gltf::base64(b64, std::strlen(b64), &o); return o; }
static world::Loaded read(const std::string& s) { return gltf::read(reinterpret_cast<const uint8_t*>(s.data()), s.size()); }
static float far(Vec a, Vec b) { const Vec d = a - b; return std::sqrt(world::dot(d, d)); }
static std::string b64(const std::vector<uint8_t>& in) {
    static const char* k = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string o;
    for (size_t i = 0; i < in.size(); i += 3) {
        const uint32_t v = static_cast<uint32_t>(in[i]) << 16 | (i + 1 < in.size() ? in[i + 1] : 0u) << 8 | (i + 2 < in.size() ? in[i + 2] : 0u);
        for (int j = 0; j < 4; ++j) o.push_back(i + static_cast<size_t>(j) > in.size() ? '=' : k[(v >> (18 - 6 * j)) & 63]);
    }
    return o;
}
template <class T> static void put(std::vector<uint8_t>* o, std::initializer_list<T> v) { for (const T x : v) { const size_t n = o->size(); o->resize(n + sizeof x); std::memcpy(&(*o)[n], &x, sizeof x); } }

int main() {
    {   // o texto
        json::Value v;
        const std::string s = "{\"a\":[1,-2.5e1,true,null],\"b\":{\"c\":\"x\\u00e7\\ud83d\\ude00\\n\"}}  ";
        CHECK(json::parse(s.data(), s.size(), &v) && v["a"].at(1).num() == -25 && v["a"].at(2).yes() && !v["a"].at(3) && !v["a"].at(9) && v["b"]["c"].str() == "xç😀\n" && !v["b"]["d"]["e"]);
        for (const char* bad : {"", "{", "[1,]", "{\"a\" 1}", "[1 2]", "\"\\q\"", "01x", "[1]]", "nul", "\"\\ud800\"", "1e999"}) CHECK(!json::parse(bad, std::strlen(bad), &v));
        const std::string deep(100000, '[');
        CHECK(!json::parse(deep.data(), deep.size(), &v));
    }
    const std::vector<uint8_t> glb = bytes(world_case::kGlb), truth = bytes(world_case::kTruth);
    const world::Loaded got = gltf::read(glb.data(), glb.size());
    CHECK(got.world && got.trouble == world::Trouble::None);
    if (!got.world) return 1;
    const world::World& w = *got.world;
    {   // cada vértice, em cada instante, onde o Blender o tem: movimento, rotação, um dentro do outro, escalas desiguais e ossos
        json::Value d;
        CHECK(json::parse(reinterpret_cast<const char*>(truth.data()), truth.size(), &d));
        CHECK(w.clips.size() == 2 && w.together().size() == 2 && std::fabs(w.length() - 1.f) < 0.05f);
        const float first = [&] { float t = 1e9f; for (const world::Clip& c : w.clips) for (const world::Track& k : c.tracks) t = std::min(t, k.times.front()); return t; }();
        float worst = 0;
        size_t seen = 0;
        for (const int f : {1, 7, 13, 19, 25}) {
            const std::vector<world::Mat> pose = w.pose(first + static_cast<float>(f - 1) / 24.f);
            const json::Value& now = d[std::to_string(f).c_str()];
            for (const world::Node& o : w.nodes) {
                if (o.mesh < 0) continue;
                const json::Value& all = now[o.name.c_str()];
                std::vector<Vec> want, have;
                for (size_t i = 0; i < all.size(); ++i) want.push_back({all.at(i).at(0).real(), all.at(i).at(1).real(), all.at(i).at(2).real()});
                for (const world::Part& p : w.meshes[static_cast<size_t>(o.mesh)]->parts) { const std::vector<Vec> v = w.points(o, p, pose); have.insert(have.end(), v.begin(), v.end()); }
                CHECK(!want.empty() && !have.empty());
                const auto nearest = [](Vec a, const std::vector<Vec>& in) { float n = 1e9f; for (const Vec b : in) n = std::min(n, far(a, b)); return n; };
                for (const Vec v : have) worst = std::max(worst, nearest(v, want));
                for (const Vec v : want) worst = std::max(worst, nearest(v, have));
                ++seen;
            }
        }
        std::printf("contra o Blender: %zu peças, pior distância %.6f\n", seen, static_cast<double>(worst));
        CHECK(seen == 20 && worst < 1e-3f);
        // a câmara
        const auto cam = std::find_if(w.nodes.begin(), w.nodes.end(), [](const world::Node& o) { return o.lens >= 0; });
        CHECK(cam != w.nodes.end());
        const Vec at = w.pose(0)[static_cast<size_t>(cam - w.nodes.begin())].point({});
        const json::Value& c = d["camera"];
        CHECK(far(at, {c["pos"].at(0).real(), c["pos"].at(1).real(), c["pos"].at(2).real()}) < 1e-4f && std::fabs(w.lenses[static_cast<size_t>(cam->lens)].yfov - c["yfov"].real()) < 1e-3f);
        // a textura e as cores
        const auto floor = std::find_if(w.materials.begin(), w.materials.end(), [](const world::Material& m) { return m.name == "Chao"; });
        CHECK(floor != w.materials.end() && floor->picture == 0 && w.pictures[0].file.size() > 8 && w.pictures[0].file[1] == 'P');
        CHECK(std::any_of(w.materials.begin(), w.materials.end(), [](const world::Material& m) { return m.name == "Azul" && m.picture < 0 && std::fabs(m.color[2] - 0.9f) < 1e-4f; }));
        const world::World::Box b = w.box(w.pose(first));
        CHECK(!b.empty() && std::fabs(b.low.x + 5) < 1e-3f && std::fabs(b.high.z - 5) < 1e-3f);
        // as faces ficam viradas para fora, mesmo com escalas desiguais
        for (const world::Node& o : w.nodes) if (o.name == "Pai") {
            const world::Mat m = w.pose(first)[static_cast<size_t>(&o - w.nodes.data())];
            for (const world::Part& p : w.meshes[static_cast<size_t>(o.mesh)]->parts) for (size_t i = 0; i < p.index.size(); i += 3) {
                const Vec q = m.point(p.at[p.index[i]]), r = m.point(p.at[p.index[i + 1]]), s = m.point(p.at[p.index[i + 2]]);
                CHECK(world::dot(world::unit(world::cross(r - q, s - q)), m.face(p.normal[p.index[i]])) > 0.999f);
            }
        }
    }
    {   // matrizes: o lugar tira-se e volta a pôr-se; o contrário desfaz
        std::mt19937 r(3);
        std::uniform_real_distribution<float> u(-2.f, 2.f);
        for (int i = 0; i < 2000; ++i) {
            world::Place p;
            p.at = {u(r), u(r), u(r)};
            p.turn = world::unit(world::Turn{u(r), u(r), u(r), u(r)});
            p.size = {(i & 1 ? -1.f : 1.f) * (0.2f + std::fabs(u(r))), 0.2f + std::fabs(u(r)), 0.2f + std::fabs(u(r))};
            const world::Mat m = p.matrix(), n = world::placeOf(m).matrix();
            const Vec v{u(r), u(r), u(r)};
            CHECK(far(m.point(v), n.point(v)) < 1e-3f && far(world::inverse(m).point(m.point(v)), v) < 1e-2f);
        }
    }
    {   // um .gltf escrito à mão: tudo dentro do texto, com fita, leque, cor por vértice, valores apertados, só alguns mudados, matriz e curva
        std::vector<uint8_t> b;
        put<float>(&b, {0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 1, 0});          // 0: 4 cantos
        put<uint8_t>(&b, {255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 0});  // 48: cores
        put<uint16_t>(&b, {3, 0});                                      // 64: qual muda, e enchimento
        put<float>(&b, {2, 2, 0});                                      // 68: para onde
        put<float>(&b, {0, 1});                                         // 80: tempos
        put<float>(&b, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0, 0});  // 88: curva
        const std::string head = "{\"asset\":{\"version\":\"2.0\"},\"buffers\":[{\"byteLength\":" + std::to_string(b.size()) + ",\"uri\":\"data:application/octet-stream;base64," + b64(b) + "\"}],";
        const auto file = [&](const std::string& mode, const std::string& more) {
            return head + "\"bufferViews\":[{\"buffer\":0,\"byteLength\":48},{\"buffer\":0,\"byteOffset\":48,\"byteLength\":16},{\"buffer\":0,\"byteOffset\":64,\"byteLength\":4},{\"buffer\":0,\"byteOffset\":68,\"byteLength\":12},"
                "{\"buffer\":0,\"byteOffset\":80,\"byteLength\":8},{\"buffer\":0,\"byteOffset\":88,\"byteLength\":72}],"
                "\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":4,\"type\":\"VEC3\",\"sparse\":{\"count\":1,\"indices\":{\"bufferView\":2,\"componentType\":5123},\"values\":{\"bufferView\":3}}},"
                "{\"bufferView\":1,\"componentType\":5121,\"normalized\":true,\"count\":4,\"type\":\"VEC4\"},{\"bufferView\":4,\"componentType\":5126,\"count\":2,\"type\":\"SCALAR\"},{\"bufferView\":5,\"componentType\":5126,\"count\":6,\"type\":\"VEC3\"}],"
                "\"meshes\":[{\"primitives\":[{\"mode\":" + mode + ",\"attributes\":{\"POSITION\":0,\"COLOR_0\":1}}]}]," + more + "}";
        };
        const std::string nodes = "\"nodes\":[{\"mesh\":0,\"matrix\":[2,0,0,0,0,2,0,0,0,0,2,0,5,0,0,1]},{\"children\":[0]}],\"animations\":[{\"channels\":[{\"sampler\":0,\"target\":{\"node\":1,\"path\":\"translation\"}}],\"samplers\":[{\"input\":2,\"output\":3,\"interpolation\":\"CUBICSPLINE\"}]}]";
        const world::Loaded strip = read(file("5", nodes)), fan = read(file("6", nodes));
        CHECK(strip.world && fan.world && strip.world->triangles() == 2 && fan.world->triangles() == 2);
        if (strip.world) {
            const world::World& s = *strip.world;
            const world::Part& p = s.meshes[0]->parts[0];
            CHECK(p.normal.size() == 6 && p.normal[0].z > 0.99f && p.normal[5].z > 0.99f && p.tint[1][1] == 1 && p.tint[0][0] == 1);
            const size_t me = s.nodes[0].mesh >= 0 ? 0 : 1;
            CHECK(far(s.pose(0)[me].point({2, 2, 0}), {9, 4, 0}) < 1e-5f && far(s.pose(0.5f)[me].point({0, 0, 0}), {7, 0, 0}) < 1e-5f && far(s.pose(9)[me].point({0, 0, 0}), {9, 0, 0}) < 1e-5f);
            CHECK(std::any_of(p.at.begin(), p.at.end(), [](Vec v) { return v.x == 2 && v.y == 2; }));
        }
        {   // PBR: os números, as imagens que são números e as que são cores, e o que falta fica como o glTF manda
            const std::string pics = "\"nodes\":[{\"mesh\":0}],\"images\":[{\"uri\":\"data:image/png;base64,AAAA\"}],\"textures\":[{\"source\":0},{\"source\":0},{\"source\":0},{\"source\":0},{\"source\":0}],";
            const world::Loaded m = read(file("5", pics + "\"materials\":[{\"pbrMetallicRoughness\":{\"baseColorTexture\":{\"index\":0},\"metallicRoughnessTexture\":{\"index\":1},\"metallicFactor\":0.25,\"roughnessFactor\":0.5},"
                "\"normalTexture\":{\"index\":2,\"scale\":2},\"occlusionTexture\":{\"index\":3,\"strength\":0.5},\"emissiveTexture\":{\"index\":4},\"emissiveFactor\":[1,0.5,0],\"extensions\":{\"KHR_materials_emissive_strength\":{\"emissiveStrength\":4}}},"
                "{},{\"normalTexture\":{\"index\":77},\"extensions\":{\"KHR_materials_transmission\":{\"transmissionFactor\":1}}},{\"extensions\":{\"KHR_materials_pbrSpecularGlossiness\":{\"glossinessFactor\":0.75}}}]"));
            CHECK(m.world && m.world->materials.size() == 4);
            if (m.world && m.world->materials.size() == 4) {
                const auto& k = m.world->materials;
                CHECK(k[0].picture == 0 && k[0].finish == 1 && k[0].bump == 2 && k[0].shade == 3 && k[0].lamp == 4 && k[0].metal == 0.25f && k[0].rough == 0.5f && k[0].bumpy == 2.f && k[0].corners == 0.5f && k[0].glow[0] == 4.f && k[0].glow[1] == 2.f);
                CHECK(!m.world->pictures[0].plain && m.world->pictures[1].plain && m.world->pictures[2].plain && m.world->pictures[3].plain && !m.world->pictures[4].plain);
                CHECK(k[1].metal == 1.f && k[1].rough == 1.f && k[1].finish < 0 && k[1].bump < 0 && !k[1].glass);
                CHECK(k[2].bump < 0 && k[2].glass && k[2].color[3] < 0.2f);
                CHECK(k[3].metal == 0.f && k[3].rough == 0.25f);
            }
        }
        // o que não pode ser
        CHECK(read(file("5", "\"nodes\":[{\"mesh\":0,\"children\":[1]},{\"children\":[0]}]")).trouble != world::Trouble::None);   // um dentro do outro, em roda
        CHECK(!read(file("5", "\"nodes\":[{\"children\":[0]}]")).world);
        CHECK(read(file("5", "\"nodes\":[{}]")).trouble == world::Trouble::Empty);
        CHECK(read(file("5", nodes + ",\"extensionsRequired\":[\"KHR_draco_mesh_compression\"]")).trouble == world::Trouble::Packed);
        const std::string away = "{\"asset\":{\"version\":\"2.0\"},\"buffers\":[{\"byteLength\":4,\"uri\":\"um%20lado.bin\"}]}";
        CHECK(read(away).trouble == world::Trouble::Missing);
        std::string asked;
        gltf::read(reinterpret_cast<const uint8_t*>(away.data()), away.size(), [&](const std::string& n, std::vector<uint8_t>* o) { asked = n; o->assign(4, 0); return true; });
        CHECK(asked == "um lado.bin");
    }
    {   // animações do mesmo boneco não se misturam
        world::World m;
        m.nodes.resize(2);
        for (const int n : {0, 0, 1}) { world::Clip c; world::Track t; t.node = n; t.times = {0}; t.values = {{1, 0, 0, 0}}; c.tracks.push_back(t); m.clips.push_back(c); }
        CHECK(m.together() == (std::vector<int>{0, 2}) && m.together(1) == (std::vector<int>{1, 2}));
    }
    {   // cortado em qualquer sítio, ou com bytes trocados: ou se lê, ou se recusa
        std::mt19937 r(7);
        size_t opened = 0;
        for (size_t n = 0; n < glb.size(); n += 97) opened += gltf::read(std::vector<uint8_t>(glb.begin(), glb.begin() + static_cast<std::ptrdiff_t>(n)).data(), n).world != nullptr;
        CHECK(opened == 0);
        const size_t text = 20 + (glb[12] | static_cast<size_t>(glb[13]) << 8);
        for (int i = 0; i < 3000; ++i) {
            std::vector<uint8_t> bad = glb;
            for (int k = 0; k < 1 + i % 4; ++k) bad[r() % (i & 1 ? text : bad.size())] = static_cast<uint8_t>(i & 2 ? '0' + r() % 10 : r());
            const world::Loaded l = gltf::read(bad.data(), bad.size());
            if (l.world) { ++opened; (void)l.world->box(l.world->pose(0.5f)); }
        }
        std::printf("3000 ficheiros estragados: %zu ainda se leem\n", opened);
    }
    if (!fails) std::puts("studio_world_test OK");
    return fails ? 1 : 0;
}
