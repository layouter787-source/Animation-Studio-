// Os cenários 3D no filme: todos os formatos dão o mesmo cubo, a câmara deles é a das folhas desenhadas, a pintura, tê-los prontos noutro fio, e ficheiros estragados.
#include <cstdio>
#include <random>

#include "studio_scenery.hpp"
#include "studio_space.hpp"
#include "world_case.hpp"

using namespace studio;
using world::Vec;

static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALHA linha %d: %s\n", __LINE__, #c); ++fails; } } while (0)

using Bytes = std::vector<uint8_t>;
static Bytes of(const std::string& s) { return Bytes(s.begin(), s.end()); }
static Bytes unb64(const char* s) { Bytes o; gltf::base64(s, std::strlen(s), &o); return o; }
static const std::string kTmp = "/tmp/studio_scenery_test";
static Bytes slurp(const std::string& path) { Bytes o; if (FILE* f = std::fopen(path.c_str(), "rb")) { int c; while ((c = std::fgetc(f)) != EOF) o.push_back(static_cast<uint8_t>(c)); std::fclose(f); } return o; }
static void spill(const std::string& path, const Bytes& b) { if (FILE* f = std::fopen(path.c_str(), "wb")) { if (!b.empty()) std::fwrite(b.data(), 1, b.size(), f); std::fclose(f); } }
static Bytes zipped(const std::vector<std::pair<std::string, Bytes>>& files) {
    zip::Writer w;
    CHECK(w.open(kTmp + ".zip"));
    for (const auto& f : files) CHECK(w.begin(f.first) && w.write(f.second.data(), f.second.size()) && w.end());
    CHECK(w.finish());
    return slurp(kTmp + ".zip");
}

// Um cubo de 2 de lado, com uma face (a da frente, +Z) encarnada e as outras azuis.
static const float kAt[8][3] = {{-1, -1, -1}, {1, -1, -1}, {1, 1, -1}, {-1, 1, -1}, {-1, -1, 1}, {1, -1, 1}, {1, 1, 1}, {-1, 1, 1}};
static const int kFace[6][4] = {{4, 5, 6, 7}, {1, 0, 3, 2}, {5, 1, 2, 6}, {0, 4, 7, 3}, {7, 6, 2, 3}, {0, 1, 5, 4}};
static std::string cubeObj() {
    std::string s = "# um cubo\nmtllib cubo.mtl\n";
    for (const auto& a : kAt) s += "v " + std::to_string(a[0]) + " " + std::to_string(a[1]) + " " + std::to_string(a[2]) + "\n";
    for (int f = 0; f < 6; ++f) { s += f == 0 ? "usemtl frente\nf" : f == 1 ? "usemtl resto\nf" : "f"; for (const int i : kFace[f]) s += " " + std::to_string(f & 1 ? i - 8 : i + 1); s += "\n"; }
    return s;
}
static const char* const kMtl = "newmtl frente\nKd 0.8 0 0\nnewmtl resto\nKd 0 0 0.8\n";
/** O STL tem o Z para cima: o Y daqui é o Z de lá, e o Z daqui é o -Y de lá. */
static Bytes cubeStl() {
    Bytes o(80, ' ');
    const auto put = [&](const void* p, size_t n) { const uint8_t* b = static_cast<const uint8_t*>(p); o.insert(o.end(), b, b + n); };
    const uint32_t n = 12; put(&n, 4);
    for (const auto& f : kFace) for (int t = 0; t < 2; ++t) {
        const float none[3] = {0, 0, 0}; put(none, 12);
        for (const int k : {0, t + 1, t + 2}) { const float* a = kAt[f[k]]; const float v[3] = {a[0], -a[2], a[1]}; put(v, 12); }
        const uint16_t end = 0; put(&end, 2);
    }
    return o;
}
/** O Prisma guarda tudo em MessagePack. */
struct Say {
    Bytes o{0x14, 0xD3, 0x82, 0x18};
    void list(size_t n) { o.push_back(0xDC); o.push_back(static_cast<uint8_t>(n >> 8)); o.push_back(static_cast<uint8_t>(n)); }
    void num(int v) { o.push_back(0xD2); for (int k = 24; k >= 0; k -= 8) o.push_back(static_cast<uint8_t>(static_cast<uint32_t>(v) >> k)); }
    void real(float v) { uint32_t u; std::memcpy(&u, &v, 4); o.push_back(0xCA); for (int k = 24; k >= 0; k -= 8) o.push_back(static_cast<uint8_t>(u >> k)); }
    void text(const std::string& s) { o.push_back(0xDA); o.push_back(static_cast<uint8_t>(s.size() >> 8)); o.push_back(static_cast<uint8_t>(s.size())); o.insert(o.end(), s.begin(), s.end()); }
    void field(const char* n, const std::string& v) { list(3); text(n); text(v); num(0); }
};
static Bytes cubePrisma() {
    Say p, b;
    p.list(3); p.num(1);
    p.list(1); p.list(3); p.text("aa"); p.text("Cubo"); p.list(2);
    p.list(2); p.text("PTransform"); p.list(3); p.field("localPosition", "{\"x\":0,\"y\":0,\"z\":0}"); p.field("localEulerAnglesHint", "{\"x\":0,\"y\":180,\"z\":0}"); p.field("localScale", "{\"x\":2,\"y\":2,\"z\":2}");
    p.list(2); p.text("PMeshRenderer"); p.list(1); p.field("materials", "{\"ids\":[\"m1\",\"m2\"]}");
    p.list(2);
    for (const auto& m : {std::pair<const char*, const char*>{"m1", "{\"r\":0.90633,\"g\":0,\"b\":0,\"a\":1}"}, {"m2", "{\"r\":0,\"g\":0,\"b\":0.90633,\"a\":1}"}}) { p.list(3); p.text(m.first); p.text(m.first); p.list(1); p.field("color", m.second); }
    // rodado meia volta e com o Z ao contrário: a face da frente está em -X.. do modelo deles é a do +Z deles
    b.list(3); b.num(1); b.num(0); b.list(1); b.list(9);
    b.num(0);
    b.list(6); for (int f = 0; f < 6; ++f) b.num(f ? 1 : 0);
    b.list(6); for (int f = 0; f < 6; ++f) b.num(4);
    b.num(0);
    b.list(24); for (const auto& f : kFace) for (int k = 3; k >= 0; --k) b.num(f[k]);
    b.list(24); for (int i = 0; i < 24; ++i) { b.list(2); b.real(0); b.real(0); }
    b.num(0);
    b.list(0);
    b.list(8); for (const auto& a : kAt) { b.list(3); b.real(-a[0] / 2); b.real(a[1] / 2); b.real(a[2] / 2); }
    return zipped({{".meta", of("nada")}, {"cubo/cubo.proj", p.o}, {"cubo/content/aa.pobject", b.o}});
}

static float far(Vec a, Vec b) { const Vec d = a - b; return std::sqrt(world::dot(d, d)); }

int main() {
    const Bytes obj = of(cubeObj()), mtl = of(kMtl), glb = unb64(world_case::kGlb);
    const scenery::Opened plain = scenery::open(obj);
    CHECK(plain.ready);  // sem o .mtl abre-se na mesma, sem cores
    const auto cube = scenery::open(zipped({{"__MACOSX/a/cubo.obj", of("lixo")}, {"a/cubo.obj", obj}, {"a/Cubo.MTL", mtl}})).ready;
    Bytes prisma = cubePrisma();
    const auto brand = scenery::open(prisma).ready;
    prisma[0] = 0x60;  // é como a app deles o deixa
    CHECK(scenery::open(prisma).ready);
    const auto solid = scenery::open(cubeStl()).ready;
    std::string words = "solid cubo\n";
    for (const auto& f : kFace) for (int t = 0; t < 2; ++t) { words += "facet normal 0 0 0\nouter loop\n"; for (const int k : {0, t + 1, t + 2}) { const float* a = kAt[f[k]]; words += "vertex " + std::to_string(a[0]) + " " + std::to_string(-a[2]) + " " + std::to_string(a[1]) + "\n"; } words += "endloop\nendfacet\n"; }
    const auto written = scenery::open(of(words + "endsolid\n")).ready;
    CHECK(cube && brand && solid && written);
    if (fails) return 1;

    scenery::Shot s;
    s.fw = 320; s.fh = 180;
    {   // o mesmo cubo em todos: tamanho, lugar, e o que se vê
        const Bytes want = scenery::paint(*cube, s, 320, 180);
        for (const auto& r : {cube, brand, solid, written, plain.ready}) {
            CHECK(r->world.triangles() == 12 && far(r->middle, {0, 0, 0}) < 1e-4f && std::fabs(r->reach - std::sqrt(3.f)) < 1e-3f && r->length == 0.f && r->lens < 0);
            const Bytes got = scenery::paint(*r, s, 320, 180);
            size_t apart = 0, color = 0;
            for (size_t i = 0; i < got.size(); i += 4) { apart += std::abs(got[i + 3] - want[i + 3]) > 8; for (size_t k = 0; k < 3; ++k) color += std::abs(got[i + k] - want[i + k]) > 6; }
            CHECK(apart < 20);
            if (r == cube || r == brand) CHECK(color < 60);
        }
        size_t red = 0, blue = 0, none = 0;
        for (size_t i = 0; i < want.size(); i += 4) { none += want[i + 3] == 0; red += want[i] > 100 && want[i + 2] < 60; blue += want[i + 2] > 100 && want[i] < 60; }
        CHECK(red > 2000 && blue > 2000 && none > 20000);
        CHECK(want[3] == 0 && want[want.size() - 1] == 0);
        // rodar meia volta esconde a face encarnada; uma volta inteira deixa tudo igual
        scenery::Shot b = s;
        b.turn = 3.1415927f;
        const Bytes back = scenery::paint(*cube, b, 320, 180);
        red = 0;
        for (size_t i = 0; i < back.size(); i += 4) red += back[i] > 60 && back[i + 2] < 30;
        CHECK(red < 30);
        b.turn = 6.2831853f;
        const Bytes round = scenery::paint(*cube, b, 320, 180);
        size_t off = 0;
        for (size_t i = 0; i < round.size(); ++i) off += std::abs(round[i] - want[i]) > 8;
        CHECK(off < 100);
    }
    {   // o sol faz sombra: por baixo de uma caixa no ar o chão escurece, um vidro não a faz, e longe dela o chão fica igual
        const auto floor = [](bool box, bool glass) {
            scenery::Ready r;
            world::Part ground;
            ground.at = {{-3, 0, 3}, {3, 0, 3}, {3, 0, -3}, {-3, 0, -3}};
            ground.normal.assign(4, {0, 1, 0});
            ground.index = {0, 1, 2, 0, 2, 3};
            ground.material = 0;
            world::Part lid = ground;
            for (Vec& p : lid.at) p = p * 0.25f + Vec{0, 1.2f, 0};
            lid.material = 1;
            r.world.materials.resize(2);
            r.world.materials[1].glass = glass;
            r.world.materials[1].color = {1, 0, 0, glass ? 0.3f : 1.f};
            r.world.meshes = {std::make_shared<const world::Mesh>(world::Mesh{"chao", {ground}}), std::make_shared<const world::Mesh>(world::Mesh{"tampa", {lid}})};
            r.world.nodes.resize(box ? 2 : 1);
            for (size_t i = 0; i < r.world.nodes.size(); ++i) r.world.nodes[i].mesh = static_cast<int>(i);
            r.middle = {0, 0.3f, 0}; r.reach = 4.3f;
            scenery::Shot q; q.fw = 320; q.fh = 180; q.tilt = -0.7f; q.turn = 3.1415927f;
            return scenery::paint(r, q, 320, 180);
        };
        const Bytes empty = floor(false, false), box = floor(true, false), glass = floor(true, true);
        size_t dark = 0, dim = 0, same = 0;
        for (size_t i = 0; i < box.size(); i += 4) {
            const auto grey = [&](const Bytes& b) { return b[i + 3] == 255 && std::abs(b[i] - b[i + 2]) < 40; };
            if (!grey(empty)) continue;
            dark += grey(box) && box[i] + 25 < empty[i];
            dim += grey(glass) && glass[i] + 25 < empty[i];
            same += box[i] == empty[i];
        }
        std::printf("sombra: %zu escuros, %zu com vidro, %zu iguais\n", dark, dim, same);
        CHECK(dark > 300 && dim == 0 && same > 8000);
    }
    {   // andar por dentro: sai-se do sítio na medida do cenário, e virar a cabeça não anda nem entorta
        const auto scene = scenery::open(glb).ready;
        CHECK(scene);
        scenery::Shot q;
        q.fw = 1280; q.fh = 720; q.turn = 0.4f; q.tilt = 0.2f;
        const Vec from = scenery::view(*scene, q).eye;
        q.walk.x = 0.5f; q.walk.z = -0.25f;
        const Vec to = scenery::view(*scene, q).eye;
        CHECK(std::fabs(to.x - from.x - 0.5f * scene->reach) < 1e-3f * scene->reach && std::fabs(to.z - from.z + 0.25f * scene->reach) < 1e-3f * scene->reach && std::fabs(to.y - from.y) < 1e-3f * scene->reach);
        const world::Mat a = world::inverse(scenery::view(*scene, q).back);
        q.walk.yaw = 1.2f; q.walk.pitch = 0.3f;
        const world::Mat b = world::inverse(scenery::view(*scene, q).back);
        for (const int i : {12, 13, 14}) CHECK(std::fabs(a.m[static_cast<size_t>(i)] - b.m[static_cast<size_t>(i)]) < 1e-3f * scene->reach);
        CHECK(std::fabs(a.m[1] - b.m[1]) < 1e-3f);  // a direita da imagem não sobe nem desce
        scenery::Shot out;
        out.fw = 1280; out.fh = 720;
        const float slow = scenery::pace(*scene, scenery::view(*scene, q));
        out.walk.z = 20;
        CHECK(slow >= 0.004f && slow <= 0.45f && scenery::pace(*scene, scenery::view(*scene, out)) == 0.45f);  // ao longe corre-se
        CHECK(b.m[9] < a.m[9]);                      // e olhou-se para cima
    }
    {   // a câmara: uma folha no plano dela e o ponto do cenário que lá está andam sempre juntos
        const auto scene = scenery::open(glb).ready;
        CHECK(scene && scene->lens >= 0 && scene->length > 0.9f);
        std::mt19937 rnd(3);
        const auto any = [&](float a, float b) { return a + (b - a) * static_cast<float>(rnd() % 10000) / 10000.f; };
        float worst = 0.f;
        for (const auto& r : {cube, scene}) for (int i = 0; i < 400; ++i) {
            scenery::Shot q;
            q.fw = 1280; q.fh = 720; q.time = any(0, 3); q.turn = any(-3, 3); q.tilt = any(-1, 1);
            const scenery::View v0 = scenery::view(*r, q);
            const Vec c = v0.back.point(r->middle);
            const float deep = -c.z > r->reach * 0.05f ? -c.z : 0.f;
            if (deep <= 0.f || q.turn != 0.f) { q.turn = q.tilt = 0.f; }  // o plano mede-se antes de rodar
            const scenery::View v = scenery::view(*r, q);
            const float plane = -v.back.point(r->middle).z, unit = 360.f / std::tan(v.yfov * 0.5f) / plane;
            if (plane < r->reach * 0.06f) continue;
            const float px = any(0, 1280), py = any(0, 720);
            const Vec on = world::inverse(v.back).point({(px - 640) / unit, -(py - 360) / unit, -plane});
            q.place = Xform::around(any(300, 900), any(200, 500), any(0.4f, 2.5f), any(-3, 3), i & 1);
            q.place.ox += any(-200, 200); q.place.oy += any(-200, 200);
            q.frame = Xform::around(100, 50, any(0.3f, 2), any(-1, 1), i & 2);
            const world::Mat m = scenery::lens(scenery::view(*r, q), q, 640, 360, 0.01f, 1000.f) * scenery::view(*r, q).back;
            const float w = m.m[3] * on.x + m.m[7] * on.y + m.m[11] * on.z + m.m[15];
            const float x = ((m.m[0] * on.x + m.m[4] * on.y + m.m[8] * on.z + m.m[12]) / w + 1) * 320, y = ((m.m[1] * on.x + m.m[5] * on.y + m.m[9] * on.z + m.m[13]) / w + 1) * 180;
            float wx, wy;
            q.place.apply(px, py, &wx, &wy); q.frame.apply(wx, wy, &wx, &wy);
            worst = std::max(worst, std::hypot(x - wx, y - wy));
        }
        std::printf("folha e cenário: afastam-se no máximo %.4f px\n", worst);
        CHECK(worst < 0.1f);
        // a animação mexe-se, e recomeça quando acaba
        scenery::Shot a = s, b = s, c = s;
        b.time = scene->length * 0.5f; c.time = scene->length * 2;
        const Bytes p = scenery::paint(*scene, a, 320, 180), q = scenery::paint(*scene, b, 320, 180), z = scenery::paint(*scene, c, 320, 180);
        size_t moved = 0, again = 0;
        for (size_t i = 0; i < p.size(); ++i) { moved += std::abs(p[i] - q[i]) > 30; again += std::abs(p[i] - z[i]) > 30; }
        CHECK(moved > 500 && again < 50);
        CHECK(scene->face.size() == size_t{scenery::Ready::kFaceW} * scenery::Ready::kFaceH * 4 && scene->face[3] == 255);
    }
    {   // o que não dá diz porquê
        CHECK(scenery::open(of("isto é um texto qualquer, sem nada de 3D")).trouble != world::Trouble::None);
        CHECK(scenery::open({}).trouble == world::Trouble::Broken);
        CHECK(scenery::open(zipped({{"a.txt", of("nada")}})).trouble == world::Trouble::Empty);
        CHECK(scenery::open(of("{\"asset\":{\"version\":\"2.0\"},\"buffers\":[{\"uri\":\"longe.bin\",\"byteLength\":36}],\"bufferViews\":[{\"buffer\":0,\"byteLength\":36}],\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"}],\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0}}]}],\"nodes\":[{\"mesh\":0}],\"scenes\":[{\"nodes\":[0]}]}")).trouble == world::Trouble::Missing);
    }
    {   // o que chega de outra app: só é nosso o que é 3D
        const auto as = [&](const Bytes& b) { spill(kTmp + ".x", b); return media::Space::open(kTmp + ".x", "nome"); };
        for (const Bytes& b : {obj, glb, cubeStl(), prisma, of(words), zipped({{"a/cubo.obj", obj}})}) { const auto r = as(b); CHECK(r && r->opened.ready && r->space() && r->file == b); }
        CHECK(!as(zipped({{"1.png", of("x")}, {"2.png", of("y")}})) && !as(of("\x89PNG\r\n\x1a\n0000000000000000")) && !as(of(std::string("\0\0\0\x18" "ftypmp42\0\0\0\0mp42isom", 24))) && !as(of("Uma carta para a avó, que mora longe.")) && !as({}));
        const auto bad = as(of("glTF e mais nada, que isto não é"));
        CHECK(bad && !bad->opened.ready);
    }
    {   // noutro fio: pede-se, chega, e fica guardado; o que não se lê não se volta a pedir
        scenery::Cabinet c;
        int reads = 0;
        c.project = 7;
        c.read = [&](int64_t f, Bytes* o) { ++reads; if (f == 9) return false; *o = f == 8 ? of("estragado, estragado") : obj; return true; };
        bool late = false;
        CHECK(!c.look(1, &late) && late);
        const auto one = c.exact(1);
        late = false;
        CHECK(one && c.look(1, &late) == one && !late && reads == 1 && c.news() == 1);
        CHECK(!c.exact(8) && !c.exact(9) && !c.look(9, &late) && !late && reads == 3);
        c.put(20, one);
        CHECK(c.look(20, &late) == one && reads == 3);
        for (int64_t f = 30; f < 36; ++f) CHECK(c.exact(f));
        c.project = 8;
        CHECK(!c.look(35, &late) && late);  // noutro projeto o mesmo número é outra coisa
        for (int64_t f = 40; f < 60; ++f) c.look(f, &late);  // e fechar a meio não fica preso
        c.clear();
    }
    {   // cortados e trocados: ou se leem, ou se recusam
        std::mt19937 r(11);
        const Bytes pack = zipped({{"a/cubo.obj", obj}, {"a/cubo.mtl", mtl}});
        size_t opened = 0;
        for (const Bytes& good : {obj, cubeStl(), of(words), prisma, pack}) {
            for (size_t n = 0; n < good.size(); n += 13) (void)scenery::parse(good.data(), n);
            for (int i = 0; i < 1500; ++i) {
                Bytes bad = good;
                for (int k = 0; k < 1 + i % 4; ++k) bad[r() % bad.size()] = static_cast<uint8_t>(i & 1 ? '0' + r() % 10 : r());
                const world::Loaded l = scenery::parse(bad.data(), bad.size());
                if (l.world) { ++opened; (void)l.world->box(l.world->pose(0)); }
                if (i % 50 == 0) if (const auto o = scenery::open(bad).ready) (void)scenery::paint(*o, s, 32, 18);
            }
        }
        std::printf("7500 ficheiros estragados: %zu ainda se leem\n", opened);
    }
    std::remove((kTmp + ".zip").c_str()); std::remove((kTmp + ".x").c_str());
    if (!fails) std::puts("studio_scenery_test OK");
    return fails ? 1 : 0;
}
