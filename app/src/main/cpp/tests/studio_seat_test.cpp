// Desenhos dentro de um cenário 3D: onde ficam, o que os tapa, e como se guardam.
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "studio_maker.hpp"
#include "studio_seat.hpp"
#include "world_case.hpp"

using namespace studio;
#define CHECK(x) do { if (!(x)) { std::printf("FALHOU %s:%d %s\n", __FILE__, __LINE__, #x); std::exit(1); } } while (0)

int main() {
    std::vector<uint8_t> glb;
    gltf::base64(world_case::kGlb, std::strlen(world_case::kGlb), &glb);
    const auto r = scenery::open(glb).ready;
    CHECK(r);
    const int W = 160, H = 90;
    scenery::Shot now;
    now.fw = W; now.fh = H; now.turn = 0.4f; now.tilt = -0.2f; now.place = Xform::around(80, 45, 1.3f, 0.2f);
    film::Seat s;
    s.on = true; s.turn = now.turn; s.tilt = now.tilt; s.at = now.place;
    // visto como quando lá foi posto não sai do sítio, esteja à distância que estiver
    for (const int32_t depth : {-100, -40, 0, 70, 100}) {
        const seat::Plane p = seat::planeOf(*r, s, depth, now);
        for (const float x : {0.f, 80.f, 160.f}) for (const float y : {0.f, 90.f}) { float a, b; p.seen.apply(x, y, &a, &b); CHECK(std::hypot(a - x, b - y) < 0.02f); }
        // e os pontos dela, vistos pela lente do cenário, calham no mesmo sítio, visto de onde for
        scenery::Shot side = now;
        side.turn += 0.5f; side.place = Xform::around(80, 45, 1.1f, -0.1f);
        const seat::Plane q = seat::planeOf(*r, s, depth, side);
        const scenery::View v = scenery::view(*r, side);
        const world::Mat to = scenery::lens(v, side, W, H, 0.01f, 1000.f) * v.back;
        for (const float x : {20.f, 90.f}) for (const float y : {10.f, 70.f}) {
            const world::Vec e = q.at(x, y);
            const float w = to.m[3] * e.x + to.m[7] * e.y + to.m[11] * e.z + to.m[15], X = to.m[0] * e.x + to.m[4] * e.y + to.m[8] * e.z + to.m[12], Y = to.m[1] * e.x + to.m[5] * e.y + to.m[9] * e.z + to.m[13];
            float a, b;
            q.seen.apply(x, y, &a, &b);
            CHECK(w > 0.f && std::hypot((X / w * 0.5f + 0.5f) * W - a, (Y / w * 0.5f + 0.5f) * H - b) < 0.05f);
        }
    }
    // à frente vê-se inteiro; quanto mais para o fundo, mais coisas o tapam
    const std::vector<uint8_t> alone = scenery::paint(*r, now, W, H);
    std::vector<uint8_t> red(static_cast<size_t>(W * H) * 4);
    for (size_t i = 0; i < red.size(); i += 4) { red[i] = red[i + 3] = 255; }
    const auto shown = [&](int32_t depth) {
        const seat::Plane p = seat::planeOf(*r, s, depth, now);
        scenery::Pin pin;
        pin.at[0] = p.at(0, 0); pin.at[1] = p.at(W, 0); pin.at[2] = p.at(0, H); pin.at[3] = p.at(W, H);
        pin.deep = p.deep; pin.px = red.data(); pin.w = W; pin.h = H;
        const std::vector<uint8_t> px = scenery::paint(*r, now, W, H, {pin});
        int n = 0;
        for (size_t i = 0; i < px.size(); i += 4) n += px[i] > 250 && px[i + 1] < 3 && px[i + 2] < 3;
        return n;
    };
    const int front = shown(-100), middle = shown(0), back = shown(100);
    int solid = 0;
    for (size_t i = 3; i < alone.size(); i += 4) solid += alone[i] > 250;
    std::printf("à frente %d, a meio %d, ao fundo %d de %d (cenário: %d)\n", front, middle, back, W * H, solid);
    CHECK(front > W * H * 98 / 100 && back < front - solid / 2 && middle <= front && middle >= back);
    // guarda-se e volta igual; sem nenhum lá dentro o ficheiro é o de sempre
    film::Film f;
    f.lanes.resize(1);
    film::Piece a; a.id = 1; a.kind = film::World; a.source = 9; a.length = 48000;
    film::Piece b; b.id = 2; b.kind = film::Picture; b.source = 3; b.length = 48000;
    f.lanes[0].pieces = {a};
    f.lanes.insert(f.lanes.begin() + 1, film::Lane{});
    f.lanes[1].pieces = {b};
    CHECK(film::encode(f)[0] == 5);
    f.lanes[1].pieces[0].seat = s; f.lanes[1].pieces[0].seat.world = 1; f.lanes[1].pieces[0].seat.us = 77; f.lanes[1].pieces[0].seat.at.flip = true; f.lanes[1].pieces[0].depth = 30;
    const std::vector<uint8_t> bytes = film::encode(f);
    film::Film g;
    CHECK(bytes[0] == 7 && film::decode(bytes, &g) && film::encode(g) == bytes && g.lanes[1].pieces[0].seat == f.lanes[1].pieces[0].seat && !g.lanes[0].pieces[0].seat.on);
    std::vector<uint8_t> cut = bytes;
    for (size_t n = 0; n < bytes.size(); n += 3) { cut.resize(n); film::Film x; film::decode(cut, &x); cut = bytes; }
    // sem o cenário, vê-se como os outros
    Bend way;
    CHECK(!seat::seenAt(film::Film{}, g.lanes[1].pieces[0], 0, 160, 90, &way));
    {   // posta num chão, fica com os pés nele: nem enterrada nem a pairar
        maker::Scene m;
        maker::Thing t; t.id = m.next++; t.place.size = {40, 0.002f, 40}; t.place.at = {0, -0.001f, 0};
        solid::Mesh box = solid::cube(); const int ink = m.paint({}); for (auto& f : box.faces) f.paint = ink;
        t.mesh = std::make_shared<const solid::Mesh>(box); m.things.push_back(t);
        maker::Builder build;
        const auto floor = build.make(m);
        film::Seat on; on.on = true; on.tilt = -0.4f;
        scenery::Shot at; at.fw = W; at.fh = H; at.tilt = on.tilt;
        const scenery::View v = scenery::view(*floor, at);
        const world::Vec eye = world::inverse(v.back).point({0, 0, 0});
        CHECK(eye.y > 1.f);
        int seen = 0;
        for (const float y : {50.f, 60.f, 75.f, 88.f}) for (const float x : {60.f, 80.f, 110.f}) {
            int32_t depth = 7;
            if (!seat::standing(*floor, on, x, y, W, H, &depth)) { CHECK(depth == 7); continue; }
            ++seen;
            const world::Vec foot = seat::planeOf(*floor, on, depth, at).at(x, y);
            CHECK(std::abs(depth) < 100 && foot.y > -0.003f && foot.y < 0.02f * floor->reach);
        }
        std::printf("no chão: %d\n", seen);
        CHECK(seen >= 6);
        int32_t none = 7;
        CHECK(!seat::standing(*floor, on, 80, -400, W, H, &none) && none == 7);  // só céu
    }
    std::printf("studio_seat_test OK\n");
}
