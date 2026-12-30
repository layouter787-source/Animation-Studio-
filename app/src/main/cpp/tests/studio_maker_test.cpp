// A cena 3D: desfazer, materiais, gravar e recuperar, e sair em GLB e voltar a entrar igual pelo leitor dos cenários.
#include <filesystem>
#include <cstdio>
#include <cstdlib>
#include "studio_glbout.hpp"
#include "studio_maker.hpp"
#include "studio_stills.hpp"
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

    // a animação: guarda-se, desfaz-se, e sai em GLB a mexer como aqui
    {
        Scene m;
        m.things.push_back(thing(m, solid::cube(), "Cubo"));
        m.things.push_back(thing(m, solid::ball(), "Bola"));
        m.things.push_back(thing(m, solid::cube(), "Parado"));
        m.things[2].hidden = true;
        m.fps = 24; m.length = 48;
        OK(!m.animated());
        { Builder q; world::World w = q.make(m)->world; animate(m, q.who(), &w); OK(w.clips.empty() && q.who().size() == 2); }
        Place p;
        key3d::mark(m.things[0].keys, 0, p);
        p.at = {3, 1, 0}; p.size = {2, 2, 2}; p.turn = key3d::about({0, 1, 0}, key3d::kWhole);
        key3d::mark(m.things[0].keys, 40, p, {0, 1, 0}, key3d::kWhole);
        m.things[0].keys[0].ease = motion::SpeedUp;
        key3d::mark(m.things[1].keys, 0, Place{});
        p = Place{}; p.at = {0, 5, 0};
        key3d::mark(m.things[1].keys, 24, p);
        m.things[1].keys[0].ease = motion::Cut;
        key3d::put(m.sights, key3d::Sight{0, {0, 1, 0}, 0.2f, 0.3f, 6.f, motion::Smooth});
        key3d::put(m.sights, key3d::Sight{48, {1, 1, 0}, 1.4f, 0.1f, 9.f, motion::Smooth});
        OK(m.animated() && m.last() == 48);
        Scene r;
        OK(decode(encode(m, {}), &r, nullptr) && encode(r, {}) == encode(m, {}) && r.things[0].keys.size() == 2 && r.things[0].keys[1].rounds == 1 && r.sights.size() == 2 && r.length == 48);
        Builder q;
        const auto still = q.make(r);
        OK(still->reach > 3.f);  // a luz chega a todo o caminho
        world::World w = still->world;
        animate(r, q.who(), &w);
        const scenery::Opened o = scenery::open(glb::write(w));
        OK(o.ready && std::fabs(o.ready->length - 2.f) < 1e-3f && o.ready->lens >= 0 && o.ready->world.clips.size() == 1);
        for (int f = 0; f <= 480; ++f) {
            const float at = static_cast<float>(f) / 10.f;
            const auto pose = o.ready->world.pose(at / 24.f);
            for (size_t i = 0; i < 2; ++i) {
                if (i == 1 && at > 23.f && at < 24.f) continue;  // o salto
                const Mat want = key3d::at(r.things[i].keys, at).matrix();
                for (const Vec v : {Vec{0, 0, 0}, Vec{1, 0, 0}, Vec{0, 1, 1}}) OK(solid::length(want.point(v) - pose[i].point(v)) < 0.03f);
            }
            const key3d::Sight e = key3d::at(r.sights, at);
            OK(solid::length(pose[2].point({0, 0, 0}) - maker::seat(e.to, e.turn, e.tilt, e.far).point({0, 0, 0})) < 0.02f);
        }
        // outra cadência, no mesmo tempo
        pace(&r, 12);
        OK(r.length == 24 && r.things[0].keys[1].at == 20 && r.sights[1].at == 24 && r.fps == 12);
        // apoiar no chão leva a animação toda
        Bench t;
        t.open(r);
        OK(t.edit([&](Scene& s) { ground(&s, &s.things[1]); return true; }) && std::fabs(t.scene().things[1].keys[1].place.at.y - 5.5f) < 0.01f);
        t.pose(12);
        OK(std::fabs(t.scene().things[1].place.at.y - 5.5f) < 0.01f && t.undo() && std::fabs(t.scene().things[1].keys[1].place.at.y - 5.f) < 0.01f);
        // presos: o antebraço vai com o braço, e nada muda de sítio ao prender nem ao soltar
        {
            Scene a = m;
            a.things.push_back(thing(a, solid::cube(), "Mão"));
            const int64_t arm = a.things[0].id, fore = a.things[1].id, hand = a.things[3].id;
            a.things[3].place.at = {1, 6, 2};
            const auto same = [](const Place& p, const Place& q) { return solid::length(p.at - q.at) < 1e-3f && solid::length(p.size - q.size) < 1e-3f && std::fabs(p.turn.x * q.turn.x + p.turn.y * q.turn.y + p.turn.z * q.turn.z + p.turn.w * q.turn.w) > 0.9999f; };
            const Scene free = a;
            OK(a.attach(fore, arm) && a.attach(hand, fore) && !a.attach(arm, hand) && !a.attach(arm, arm) && a.under(a.things[3], arm) && a.moves(a.things[3]));
            for (const size_t i : {0, 1}) for (const auto& k : free.things[i].keys) OK(same(a.where(a.things[i], static_cast<float>(k.at)), free.where(free.things[i], static_cast<float>(k.at))));
            a.pose(20);
            OK(same(a.things[3].place, a.where(a.things[3], 20)) && !same(a.things[3].place, free.things[3].place));
            Scene c;
            OK(decode(encode(a, {}), &c, nullptr) && encode(c, {}) != encode(a, {}) && c.things[3].parent == fore);  // abre-se no princípio
            c.pose(20);
            OK(same(c.things[3].place, a.things[3].place) && encode(c, {}) == encode(a, {}));
            // no ficheiro que sai, cada um vai onde aqui se vê
            c.pose(0);
            Builder q3;
            world::World w3 = q3.make(c)->world;
            animate(c, q3.who(), &w3);
            const scenery::Opened o3 = scenery::open(glb::write(w3));
            OK(o3.ready);
            for (int f = 0; f <= 48; ++f) { const auto pose = o3.ready->world.pose(static_cast<float>(f) / 24.f); for (size_t i = 0; i < q3.who().size(); ++i) OK(solid::length(pose[i].point({1, 1, 0}) - c.where(*c.find(q3.who()[i]), static_cast<float>(f)).matrix().point({1, 1, 0})) < 0.03f); }
            // mudar o ponto de apoio não mexe em nada do que se vê
            const auto look = [&](const Scene& s, float f) { std::vector<Vec> v; for (const Thing& t : s.things) for (const Vec& p : t.mesh->at) v.push_back(s.where(t, f).matrix().point(p)); return v; };
            Scene d = c;
            pivot(&d, &d.things[1], {0.3f, 0.2f, 0.7f});
            OK(solid::length(d.things[1].place.at - Vec{0.3f, 0.2f, 0.7f}) < 1e-4f);
            for (const auto& k : d.things[1].keys) { const auto u = look(c, static_cast<float>(k.at)), v = look(d, static_cast<float>(k.at)); for (size_t i = 0; i < u.size(); ++i) OK(solid::length(u[i] - v[i]) < 2e-3f); }
            // apagar o do meio: a mão fica onde estava, presa ao braço
            const Place was = c.things[3].place;
            c.erase({fore});
            OK(c.things.size() == 3 && c.things[2].parent == arm && same(c.things[2].place, was) && same(c.where(c.things[2], 0), was));
            OK(c.attach(hand, 0) && same(c.where(c.things[2], 0), was) && !c.moves(c.things[2]));
            // unir quem está preso
            Scene e = a;
            e.pose(0);
            OK(unite(&e, {arm, fore}) == arm && e.things.size() == 3 && e.find(hand)->parent == arm && same(e.find(hand)->place, a.where(*a.find(hand), 0)));
        }
        const std::vector<uint8_t> whole = encode(m, {});
        for (size_t n = 20; n < whole.size(); n += 3) {
            std::vector<uint8_t> bent = whole;
            bent[n] ^= 0xFF;
            const uint32_t sum = maker::detail::mark(bent.data() + 20, bent.size() - 20);
            for (size_t k = 0; k < 4; ++k) bent[16 + k] = static_cast<uint8_t>(sum >> (8 * k));
            Scene z;
            if (decode(bent, &z, nullptr)) OK(z.fps >= 1 && z.length >= z.last() && z.length <= key3d::kLongest);
        }
    }
    {   // os materiais com textura e a luz: guardam-se, saem no ficheiro, e voltam iguais; uma cena antiga continua a abrir
        for (int k = 1; k < fabric::kKinds; ++k) {
            const fabric::Set f = fabric::make(k, 64);
            OK(f.color && f.color->rgba.size() == 64 * 64 * 4 && f.bump && f.finish);
            // sem emenda: de uma beira para a outra não muda mais do que lá dentro
            long in = 0, over = 0;
            const auto at = [&](int x, int y) { return static_cast<int>(f.color->rgba[static_cast<size_t>(y * 64 + x) * 4]); };
            for (int y = 0; y < 64; ++y) { over += std::abs(at(63, y) - at(0, y)); long most = 0; for (int x = 0; x < 63; ++x) most = std::max<long>(most, std::abs(at(x, y) - at(x + 1, y))); in += most; }
            OK(over <= in);
        }
        Scene a;
        Paint stone; stone.skin = fabric::Stone; stone.size = 30;
        Paint lamp; lamp.color = 0xFF6020; lamp.glow = 100;
        solid::Mesh one = solid::cube(), two = solid::cube();
        const int ps = a.paint(stone), pl = a.paint(lamp);
        for (auto& f : one.faces) f.paint = ps;
        for (auto& f : two.faces) f.paint = pl;
        { Thing t; t.id = a.next++; t.name = "Pedra"; t.mesh = std::make_shared<const solid::Mesh>(one); a.things.push_back(t); }
        { Thing t; t.id = a.next++; t.name = "Lampada"; t.mesh = std::make_shared<const solid::Mesh>(two); a.things.push_back(t); }
        a.things[1].place.at = {3, 0, 0}; a.things[0].place.size = {2, 1, 1};
        a.mood = 2; a.sky = a.cinema = true;
        Scene b;
        OK(decode(encode(a, {}), &b, nullptr) && b.paints == a.paints && b.mood == 2 && b.sky && b.cinema);
        Builder build;
        const auto r = build.make(a);
        OK(r->images.size() == 3 && r->images[0] == build.make(b)->images[0] && r->lamps.size() == 1 && r->world.materials[static_cast<size_t>(ps)].wrap > 0);
        std::vector<std::vector<uint8_t>> png;
        for (const auto& i : r->images) { stills::Png w; png.push_back(w.encode(i->rgba.data(), i->w, i->h, false)); }
        const scenery::Opened o = scenery::open(glb::write(r->world, png));
        OK(o.ready && o.ready->world.mood == 2 && o.ready->world.sky && o.ready->world.cinema && o.ready->lamps.size() == 1 && o.ready->images.size() == 3);
        for (size_t i = 0; i < 3; ++i) OK(o.ready->images[i] && o.ready->images[i]->rgba == r->images[i]->rgba && o.ready->world.pictures[i].plain == (i > 0));
        const world::Part& p = o.ready->world.meshes[0]->parts[0];
        OK(std::fabs(o.ready->world.materials[static_cast<size_t>(p.material)].wrap - fabric::span(30)) < 1e-5f && p.uv.size() == p.at.size());
        float wide = 0;  // esticada para o dobro, a textura repete-se o dobro
        for (const auto& u : p.uv) for (const auto& v : p.uv) wide = std::max(wide, std::fabs(u[0] - v[0]));
        OK(std::fabs(wide - 2.f / fabric::span(30)) < 1e-3f);
    }
    {   // uma imagem do telemóvel numa peça
        png::Image i;  // o dobro de larga, vermelha à esquerda, azul à direita, e com um buraco no meio
        i.w = 64; i.h = 32; i.rgba.assign(64 * 32 * 4, 255);
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 64; ++x) { uint8_t* q = &i.rgba[static_cast<size_t>(y * 64 + x) * 4]; q[0] = x < 32 ? 250 : 10; q[1] = 0; q[2] = x < 32 ? 10 : 250; q[3] = x >= 24 && x < 40 ? 0 : 255; }
        stills::Png w;
        const std::vector<uint8_t> file = w.encode(i.rgba.data(), 64, 32, true);
        const auto art = print::open(file);
        OK(art && art->clear && art->file == file && art->image.w == 64 && !print::open({1, 2, 3}) && !print::open({}));
        {   // uma grande guarda-se já pequena, e não muda de cor
            png::Image big; big.w = 1500; big.h = 700; big.rgba.assign(1500 * 700 * 4, 200);
            for (size_t k = 3; k < big.rgba.size(); k += 4) big.rgba[k] = 255;
            stills::Png q;
            const auto less = print::open(q.encode(big.rgba.data(), 1500, 700, false));
            OK(less && less->image.w == 1024 && less->image.h == 477 && !less->clear && less->image.rgba[4000] == 200 && print::open(less->file)->image.w == 1024);
        }
        const auto scene = [&](const print::Print& p, solid::Mesh m, Vec size = {1, 1, 1}) {
            Scene s; Paint c; c.color = 0x00FF00; c.print = p; c.print.art = art;
            const int n = s.paint(c);
            for (auto& f : m.faces) f.paint = n;
            Thing t; t.id = s.next++; t.name = "Peça"; t.place.size = size; t.mesh = std::make_shared<const solid::Mesh>(std::move(m)); s.things.push_back(t);
            return s;
        };
        const auto part = [](const scenery::Ready& r) { return r.world.meshes[0]->parts[0]; };
        const auto wide = [](const world::Part& p, int k) { float a = 1e9f, z = -1e9f; for (const auto& u : p.uv) { a = std::min(a, u[static_cast<size_t>(k)]); z = std::max(z, u[static_cast<size_t>(k)]); } return z - a; };
        Builder b;
        for (int way = 0; way < print::kWays; ++way) for (int edge = 0; edge < print::kEdges; ++edge) for (const auto& m : {solid::cube(), solid::cylinder(24), solid::ball(24, 12), solid::torus(32, 12)}) {
            print::Print p; p.way = way; p.edge = edge; p.turn = 30; p.deep = 50; p.size = 40;
            const auto r = b.make(scene(p, m, {2, 1, 0.5f}));
            const world::Part q = part(*r);
            OK(q.uv.size() == q.at.size() && q.normal.size() == q.at.size() && r->images.size() == 2);
            for (const auto& u : q.uv) OK(std::isfinite(u[0]) && std::isfinite(u[1]));
            for (const uint32_t k : q.index) OK(k < q.at.size());
        }
        {   // num cubo, uma imagem tapa cada lado; esticado para o dobro, não estica com ele
            const auto one = part(*b.make(scene({}, solid::cube()))), two = part(*b.make(scene({}, solid::cube(), {2, 1, 1})));
            OK(std::fabs(wide(one, 1) - 1.f) < 1e-4f && std::fabs(wide(one, 0) - 0.5f) < 1e-4f && std::fabs(wide(two, 0) - 0.5f) < 1e-4f && std::fabs(wide(two, 1) - 0.5f) < 0.51f);
            print::Print p; p.size = 25;  // quatro vezes mais pequena
            OK(std::fabs(wide(part(*b.make(scene(p, solid::cube()))), 1) - 4.f) < 1e-3f);
        }
        {   // enrolada, dá a volta um número certo de vezes: não há emenda, e nenhuma face a atravessa
            for (const int size : {50, 43, 31, 20}) {
                print::Print p; p.way = print::Roll; p.size = size;
                const world::Part q = part(*b.make(scene(p, solid::cylinder(24))));
                for (size_t k = 0; k < q.index.size(); k += 3) { const float u0 = q.uv[q.index[k]][0], u1 = q.uv[q.index[k + 1]][0], u2 = q.uv[q.index[k + 2]][0]; OK(std::max({u0, u1, u2}) - std::min({u0, u1, u2}) < 1.f + 16.f / 20.f); }
                std::map<std::array<int, 3>, std::vector<float>> same;
                for (size_t k = 0; k < q.at.size(); ++k) if (std::fabs(q.normal[k].y) < 0.5f) same[{static_cast<int>(std::lround(q.at[k].x * 1e4f)), static_cast<int>(std::lround(q.at[k].y * 1e4f)), static_cast<int>(std::lround(q.at[k].z * 1e4f))}].push_back(q.uv[k][0]);
                for (const auto& at : same) for (const float u : at.second) OK(std::fabs(std::remainder(u - at.second[0], 1.f)) < 1e-3f);
            }
        }
        {   // a cor da peça vê-se pelo buraco e à volta, e só nesses casos conta
            Scene s = scene({}, solid::cube());
            const auto r = b.make(s);
            const png::Image& c = *r->images[0];
            const auto at = [](const png::Image& q, int x, int y) { const uint8_t* o = &q.rgba[static_cast<size_t>(y * q.w + x) * 4]; return static_cast<uint32_t>(o[0]) << 16 | static_cast<uint32_t>(o[1]) << 8 | o[2]; };
            OK(at(c, 2, 5) == 0xFA000A && at(c, 32, 5) == 0x00FF00 && at(c, 60, 5) == 0x0A00FA && r->images[0] == b.make(s)->images[0]);
            print::Print p; p.edge = print::Once;
            const auto o = b.make(scene(p, solid::cube()));
            OK(at(*o->images[0], 0, 0) == 0x00FF00 && o->images[0]->w > 64 && !o->world.pictures[0].repeatX);
            p.edge = print::Mirror;
            const auto m = b.make(scene(p, solid::cube()));
            OK(m->images[0]->w == 128 && at(*m->images[0], 127, 3) == 0xFA000A && at(*m->images[0], 64, 3) == 0x0A00FA);
        }
        {   // só se volta a pôr quando muda o sítio dela: o relevo não mexe na peça
            Scene s = scene({}, solid::cube());
            const auto one = b.make(s)->world.meshes[0];
            for (Paint& p : s.paints) p.print.deep = 60;
            OK(b.make(s)->world.meshes[0] == one);
            for (Paint& p : s.paints) p.print.x = 20;
            const auto two = b.make(s)->world.meshes[0];
            OK(two != one && b.make(s)->world.meshes[0] == two);
            s.things[0].place.size = {3, 1, 1};
            OK(b.make(s)->world.meshes[0] != two);
        }
        {   // guarda-se uma vez só, volta igual, e um ficheiro cortado não rebenta
            print::Print p; p.way = print::Globe; p.edge = print::Once; p.size = 61; p.turn = -90; p.x = 12; p.y = -40; p.deep = 70;
            Scene s = scene(p, solid::cube()), z;
            Paint more = s.paints.back(); more.color = 0x112233; s.paint(more);
            const std::vector<uint8_t> v = encode(s, {});
            OK(v.size() < file.size() * 2 + 2000 && decode(v, &z, nullptr) && z.paints.size() == s.paints.size());
            for (size_t k = 0; k < s.paints.size(); ++k) {
                Paint a = z.paints[k];
                OK(!a.print.art == !s.paints[k].print.art && (!a.print.art || (a.print.art->file == file && a.print.art == z.paints.back().print.art)));
                a.print.art = s.paints[k].print.art;
                OK(a == s.paints[k]);
            }
            for (size_t k = 20; k < v.size(); k += 7) {
                std::vector<uint8_t> cut(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(k));
                const uint32_t n = static_cast<uint32_t>(k - 20), sum = detail::mark(cut.data() + 20, n);
                for (int q = 0; q < 4; ++q) { cut[static_cast<size_t>(12 + q)] = static_cast<uint8_t>(n >> (8 * q)); cut[static_cast<size_t>(16 + q)] = static_cast<uint8_t>(sum >> (8 * q)); }
                Scene y;
                decode(cut, &y, nullptr);
            }
            // e sai no ficheiro GLB com a imagem, o sítio dela, e sem se repetir
            const auto r = b.make(s);
            std::vector<std::vector<uint8_t>> png;
            for (const auto& q : r->images) { stills::Png e; png.push_back(e.encode(q->rgba.data(), q->w, q->h, false)); }
            const scenery::Opened o = scenery::open(glb::write(r->world, png));
            OK(o.ready && o.ready->images[0]->rgba == r->images[0]->rgba && !o.ready->world.pictures[0].repeatX && o.ready->world.meshes[0]->parts[0].uv == part(*r).uv);
        }
    }
    std::filesystem::remove_all(dir);
    std::puts("studio_maker_test OK");
}
