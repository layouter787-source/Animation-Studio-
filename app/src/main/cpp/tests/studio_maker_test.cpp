// A cena 3D: desfazer, materiais, gravar e recuperar, e sair em GLB e voltar a entrar igual pelo leitor dos cenários.
#include <filesystem>
#include <cstdio>
#include <cstdlib>
#include "studio_glbout.hpp"
#include "studio_maker.hpp"
using namespace studio;
using namespace studio::maker;
#define OK(x) do { if (!(x)) { std::printf("falhou na linha %d: %s\n", __LINE__, #x); return 1; } } while (0)
static Thing thing(Scene& s, Mesh m, const char* name) { Thing t; t.id = s.next++; t.name = name; t.mesh = std::make_shared<const Mesh>(std::move(m)); return t; }
int main() {
    Bench b;
    OK(!b.canUndo() && b.scene().things.empty());
    b.edit([](Scene& s) { s.things.push_back(thing(s, solid::cube(), "Cubo \"A\"")); return true; });
    b.edit([](Scene& s) { Thing t = thing(s, solid::ball(), "Bola"); t.place.at = {2, 1, -1}; t.place.turn = world::unit(world::Turn{0, 0.4f, 0, 1}); t.soft = 1; t.mirror = 1; s.things.push_back(t); return true; });
    const auto cube = b.scene().things[0].mesh;
    for (int i = 1; i < 6; ++i) b.preview([&](Scene& s) { s.things[0].place.at.x = static_cast<float>(i); return true; });
    b.end(true);
    OK(b.scene().things[0].place.at.x == 5 && b.scene().things[0].mesh == cube);
    OK(b.undo() && b.scene().things[0].place.at.x == 0 && b.redo() && b.scene().things[0].place.at.x == 5);
    b.preview([](Scene& s) { s.things.clear(); return true; });
    b.end(false);
    OK(b.scene().things.size() == 2 && !b.edit([](Scene&) { return false; }) && b.scene().things.size() == 2);
    // um material novo numa face; o que ninguém usa sai
    b.edit([](Scene& s) {
        Mesh m = *s.things[0].mesh;
        s.paint(Paint{0x00FF00, 0, 0, 0, 0});
        m.faces[2].paint = s.paint(Paint{0xFF0000, 100, 10, 50, 40});
        s.things[0].mesh = std::make_shared<const Mesh>(std::move(m));
        return true;
    });
    OK(b.scene().paints.size() == 2 && b.scene().of(b.scene().things[0].mesh->faces[2].paint).color == 0xFF0000);

    char dir[] = "/tmp/maker-XXXXXX";
    OK(::mkdtemp(dir));
    const std::string path = std::string(dir) + "/cena.3d";
    Eye eye;
    eye.turn = 1.5f; eye.flat = true;
    OK(writeSafe(path, encode(b.scene(), eye)));
    Scene s;
    Eye e;
    OK(load(path, &s, &e) && encode(s, e) == encode(b.scene(), eye) && e.flat && s.next == b.scene().next);
    OK(!s.things[1].hidden && s.things[1].soft == 1 && s.things[1].mirror == 1 && s.things[0].name == "Cubo \"A\"");
    // estragada: vale a anterior
    std::vector<uint8_t> v = readAll(path);
    Scene more = s;
    more.things.pop_back();
    OK(writeSafe(path, encode(more, e)) && load(path, &s, &e) && s.things.size() == 1);
    std::vector<uint8_t> bad = readAll(path);
    bad[bad.size() / 2] ^= 0x40;
    if (std::FILE* f = std::fopen((path + ".mau").c_str(), "wb")) { std::fwrite(bad.data(), 1, bad.size(), f); std::fclose(f); }
    std::rename((path + ".mau").c_str(), path.c_str());
    OK(load(path, &s, &e) && s.things.size() == 2);
    // nenhum corte nem byte trocado rebenta
    for (size_t n = 0; n < v.size(); n += 7) { Scene q; OK(!decode(std::vector<uint8_t>(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(n)), &q, nullptr)); }
    for (size_t n = 20; n < v.size(); n += 3) {
        std::vector<uint8_t> w = v;
        w[n] ^= 0xFF;
        const uint32_t sum = maker::detail::mark(w.data() + 20, w.size() - 20);
        for (size_t k = 0; k < 4; ++k) w[16 + k] = static_cast<uint8_t>(sum >> (8 * k));
        Scene q;
        if (decode(w, &q, nullptr)) for (const Thing& t : q.things) OK(solid::sound(*t.mesh));
    }

    // para fora e de volta
    Builder make;
    const auto ready = make.make(s);
    OK(ready->world.nodes.size() == 2 && ready->world.meshes[0]->parts.size() == 2);
    const scenery::Opened back = scenery::open(glb::write(ready->world));
    OK(back.ready && back.ready->world.triangles() == ready->world.triangles() && back.ready->world.materials.size() == 2);
    const world::Material& red = back.ready->world.materials[1];
    OK(red.glass && red.metal == 1.f && red.bothSides && std::fabs(red.color[0] - 1.f) < 1e-4f && std::fabs(red.glow[0] - 0.5f) < 1e-4f);
    const auto x = ready->world.box(ready->world.pose(0)), y = back.ready->world.box(back.ready->world.pose(0));
    OK(solid::length(x.low - y.low) < 1e-4f && solid::length(x.high - y.high) < 1e-4f && std::fabs(back.ready->reach - ready->reach) < 1e-4f);
    scenery::Shot shot;
    shot.fw = 160; shot.fh = 90;
    OK(scenery::paint(*back.ready, shot, 160, 90) == scenery::paint(*ready, shot, 160, 90));
    OK(!scenery::open(glb::write(world::World{})).ready);  // uma cena vazia não é um cenário
    // a luz: um cubo tem esquinas vivas, uma bola não
    const world::Mesh hard = drawn(solid::cube(), true), ball = drawn(solid::ball(), true);
    for (size_t i = 0; i < hard.parts[0].at.size(); ++i) { const Vec n = hard.parts[0].normal[i]; OK(std::max({std::fabs(n.x), std::fabs(n.y), std::fabs(n.z)}) > 0.999f); }
    for (size_t i = 0; i < ball.parts[0].at.size(); ++i) OK(world::dot(ball.parts[0].normal[i], world::unit(ball.parts[0].at[i])) > 0.99f);
    std::filesystem::remove_all(dir);
    std::puts("studio_maker_test OK");
}
